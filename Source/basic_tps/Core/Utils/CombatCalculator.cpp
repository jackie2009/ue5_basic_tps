// Fill out your copyright notice in the Description page of Project Settings.
#include "CombatCalculator.h"
#include "Engine/OverlapResult.h"
#include "basic_tps/Core/SkillSystem/Notifies/SkillAreaHit.h"
#include "basic_tps/Core/Effect/MagicEffect.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"

#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Data/CombatTypes.h"
 
#include "basic_tps/Core/TableData/SkillBaseVo.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "basic_tps/Core/Character/BuffComponent.h"
#include "basic_tps/Core/Character/CombatComponent.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Presentation/DamagePopUpSystem.h"
#include "basic_tps/Core/Character/MonsterCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Loot/LootWorldSubsystem.h"
#include "basic_tps/Core/CharacterLevel/CharacterLevelSubsystem.h"
#include "basic_tps/Core/Effect/BuffLogicBase.h"
#include "Equipment/EquipmentComponent.h"
#include "Equipment/EquipmentPassive.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "basic_tps/Core/NotifyState/CombatGameplayTags.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "basic_tps/Core/Targeting/CombatTargetRegistry.h"
#include "basic_tps/Core/Targeting/CombatTargetableComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "CombatElementSettings.h"
#include "CombatTestSettings.h"

// 伤害公式见《游戏设计/04_战斗属性与伤害公式_概念设计.md》第六节：
// 物理 =（武器伤害随机 + 攻击力随机 + 技能固定伤害）× 技能倍率 ×（1 + 物理伤害%）
// 元素 =（附加该元素伤害 + 技能自带该元素伤害）× 技能倍率 ×（1 + 元素伤害%）
// 火焰不进这一下的伤害：减抗后全部转成灼烧（持续 6 秒，1.5 秒一跳），详见 06 文档
// 整体 × 暴击系数（1.5 + 暴击伤害%）× 体力区倍率 × 中毒倍率（后两者乘积不低于 0.5）
// 物理吃护甲：护甲 ÷（护甲 + K），K = 4 + 7 × 区域等级；元素吃抗性（上限 75%）

namespace CombatCalcInternal
{
	static int32 GetAttr(const ACombatCharacter* Character, int32 AttributeID)
	{
		return (Character && Character->CharacterDataComp) ? Character->CharacterDataComp->GetAttr(AttributeID) : 0;
	}

	/**
	 * 这一下的总破甲（0～1）：对方护甲、格挡减伤只按 (1 − 总破甲) 生效。
	 * 角色破甲（属性 44）和技能破甲（技能逻辑“技能破甲%”）不相加，而是 (1 − 角色) × (1 − 技能) 相乘：
	 * 角色 60%、技能 40% → 剩 0.4 × 0.6 = 24%，总破甲 76%。
	 */
	static float GetArmorPenetration(const ACombatCharacter* Attacker, const USkillLogicBase* SkillLogic)
	{
		const float CharacterPen = FMath::Clamp(GetAttr(Attacker, AttributeEnum::ArmorPenetration), 0, 100) / 100.0f;
		const float SkillPen = SkillLogic ? FMath::Clamp(SkillLogic->ArmorPenetrationPercent, 0, 100) / 100.0f : 0.0f;
		return 1.0f - (1.0f - CharacterPen) * (1.0f - SkillPen);
	}

	static int32 ElementAddAttr(int32 Element)
	{
		switch (Element)
		{
		case DamageElementEnum::Fire: return AttributeEnum::ElementFire;
		case DamageElementEnum::Ice: return AttributeEnum::ElementIce;
		default: return AttributeEnum::ElementLightning;
		}
	}

	static int32 ElementResistAttr(int32 Element)
	{
		switch (Element)
		{
		case DamageElementEnum::Fire: return AttributeEnum::FireDefence;
		case DamageElementEnum::Ice: return AttributeEnum::IceDefence;
		default: return AttributeEnum::LightningDefence;
		}
	}

	static bool IsHero(const ACombatCharacter* Character)
	{
		return Character && Character->CharacterDataComp && Character->CharacterDataComp->Faction == ECombatFaction::Hero;
	}

	static void GrantKillRewards(ACombatCharacter* Attacker, ACombatCharacter* Victim)
	{
		if (!IsValid(Attacker)) return;

		if (Attacker->IsAlive())
		{
			const int32 LifeOnKill = GetAttr(Attacker, AttributeEnum::LifeOnKill);
			if (LifeOnKill > 0)
			{
				Attacker->CharacterDataComp->AddCurrentHP(LifeOnKill);
			}
		}

		// 击杀怪物掉落经验球（玩家靠近磁吸吸收后入账角色经验）
		if (IsHero(Attacker))
		{
			if (AMonsterCharacter* MonsterVictim = Cast<AMonsterCharacter>(Victim))
			{
				const int32 KillExp = MonsterVictim->ConsumeKillSkillExp();
				if (KillExp > 0)
				{
					if (ULootWorldSubsystem* LootSub = ULootWorldSubsystem::Get(MonsterVictim))
					{
						const FVector BurstOrigin = MonsterVictim->GetActorLocation() + FVector(0.0f, 0.0f, 55.0f);
						LootSub->SpawnExpOrbs(BurstOrigin, KillExp, MonsterVictim, Attacker);
					}
					else if (UCharacterLevelSubsystem* LevelSub = UCharacterLevelSubsystem::GetForActor(Attacker))
					{
						LevelSub->AddExp(KillExp);
					}
				}
			}
		}
	}

	/** 掷骰：Percent 为 0～100 */
	static bool RollPercent(float Percent)
	{
		return Percent >= 100.0f || (Percent > 0.0f && FMath::FRand() * 100.0f < Percent);
	}


	/** 受击方“状态抵抗%”缩短持续时间 */
	static float ResistedDuration(const ACombatCharacter* Victim, float Duration)
	{
		const float Resist = FMath::Clamp(GetAttr(Victim, AttributeEnum::StatusResist), 0, 100) / 100.0f;
		return FMath::Max(0.0f, Duration * (1.0f - Resist));
	}

	static void SetProc(FCombatResult& Result, EElementProc Type, float Duration, float Value)
	{
		const int32 i = static_cast<int32>(Type);
		Result.Calc.bProc[i] = true;
		Result.Calc.ProcDuration[i] = Duration;
		Result.Calc.ProcValue[i] = Value;
	}

	/**
	 * 元素状态判定：只写结果（是否触发、持续时间、Buff 的值），不施加任何状态。
	 * 技能逻辑蓝图在 PostDamageProcess 里用“元素状态判定”读结果加 Buff。
	 */
	static void EvaluateElementTriggers(FCombatResult& Result, bool bVictimAlive)
	{
		const UCombatElementSettings* Cfg = UCombatElementSettings::Get();
		const ACombatCharacter* Victim = Result.Victim;
		FCombatCalcDetail& C = Result.Calc;

		// 这一下实际打出的冰霜 / 闪电伤害：按核心公式里的占比，把扣血前的最终伤害分给物理、冰、电（火焰不在这一下里）
		const float CoreTotal = C.PhysicalDamage + C.ElementDamage[DamageElementEnum::Ice] + C.ElementDamage[DamageElementEnum::Lightning];
		const float Scale = CoreTotal > 0.0f ? C.DamageBeforeCommit / CoreTotal : 0.0f;
		const float IceDealt = C.ElementDamage[DamageElementEnum::Ice] * Scale;
		const float LightningDealt = C.ElementDamage[DamageElementEnum::Lightning] * Scale;

		// 火焰 → 灼烧（= 暗黑2的毒）：有火焰伤害就必定触发；持续时间内总伤害 = 减抗后的火焰伤害（不吃暴击、体力区、格挡）。
		// 按 Buff 周期（1.5 秒）一跳：持续时间取整到整跳，每跳扣血 = 总伤害 ÷ 跳数。
		// 每跳至少 1 点：总伤害不够分（例如 3 点）就减少跳数，提前结束（3 点 = 3 跳、1.5 秒）
		const float FireTotal = C.ElementDamage[DamageElementEnum::Fire];
		if (bVictimAlive && FireTotal > 0.0f)
		{
			const float Duration = ResistedDuration(Victim, Cfg->BurnDuration);
			if (Duration > 0.0f)
			{
				const float Interval = UBuffComponent::IntervalTickSeconds;
				const int32 Total = FMath::Max(1, FMath::RoundToInt(FireTotal));
				const int32 MaxTicks = FMath::Max(1, FMath::FloorToInt(Duration / Interval + 1e-3f));
				const int32 Ticks = FMath::Min(MaxTicks, Total);
				SetProc(Result, EElementProc::Burn, Ticks * Interval, FMath::Max(1, FMath::RoundToInt(static_cast<float>(Total) / Ticks)));
			}
		}

		// 冰霜 → 冰缓（有冰霜就必定触发）；一下冰伤达到目标最大生命一定比例时直接冻结（限速 1.0），Boss 不冻结
		if (bVictimAlive && IceDealt > 0.0f)
		{
			const bool bBoss = Victim && Victim->CharacterDataComp && Victim->CharacterDataComp->bIsBoss;
			const int32 MaxHP = (Victim && Victim->CharacterDataComp) ? FMath::Max(1, Victim->CharacterDataComp->GetMaxHP()) : 1;
			const bool bFreeze = !bBoss && IceDealt >= MaxHP * Cfg->FreezeHpPercent / 100.0f;
			const float Duration = ResistedDuration(Victim, bFreeze ? Cfg->FreezeDuration : Cfg->ChillDuration);
			if (Duration > 0.0f)
			{
				SetProc(Result, EElementProc::Chill, Duration, bFreeze ? 1.0f : Cfg->ChillSlow);
			}
		}

		// 闪电 → 连锁（有闪电就必定触发；不是受击方身上的状态，目标死了也能跳）
		if (LightningDealt > 0.0f)
		{
			SetProc(Result, EElementProc::Lightning, 0.0f, LightningDealt);
		}

		// 毒：攻击方“命中施毒几率%”，只有锐器物理命中才施毒（切开皮肉）。
		// 怪物表还没有“武器类型”列，无类型（0）的物理命中暂时也允许施毒。
		const int32 PoisonChance = GetAttr(Result.Attacker, AttributeEnum::PoisonOnHit);
		const bool bCanPoison = C.PhysicalDamage > 0.0f && C.PhysType != static_cast<int32>(EWeaponPhysType::Blunt);
		if (bVictimAlive && PoisonChance > 0 && bCanPoison && RollPercent(PoisonChance))
		{
			const float Duration = ResistedDuration(Victim, Cfg->PoisonDuration);
			if (Duration > 0.0f)
			{
				SetProc(Result, EElementProc::Poison, Duration, Cfg->PoisonOutputReduce);
			}
		}
	}
}

int32 UCombatCalculator::TriggerLightningChain(ACombatCharacter* Attacker, ACombatCharacter* Origin, float LightningDamage,
	int32 Jumps, float DecayPercent, float Radius)
{
	using namespace CombatCalcInternal;
	if (!IsValid(Attacker) || !IsValid(Origin) || LightningDamage <= 0.0f || Jumps <= 0 || Radius <= 0.0f) return 0;
	const float Decay = FMath::Clamp(DecayPercent, 0.0f, 100.0f) / 100.0f;

	UWorld* World = Origin->GetWorld();
	const UCombatTargetRegistry* Registry = World ? World->GetSubsystem<UCombatTargetRegistry>() : nullptr;
	if (!Registry) return 0;

	const ECombatFaction AttackerFaction = Attacker->CharacterDataComp ? Attacker->CharacterDataComp->Faction : ECombatFaction::Neutral;
	const FVector OriginLoc = Origin->GetActorLocation();

	TArray<TPair<float, ACombatCharacter*>> Candidates;
	for (const TWeakObjectPtr<UCombatTargetableComponent>& Weak : Registry->GetTargets())
	{
		const UCombatTargetableComponent* TargetComp = Weak.Get();
		ACombatCharacter* Candidate = TargetComp ? Cast<ACombatCharacter>(TargetComp->GetOwner()) : nullptr;
		if (!Candidate || Candidate == Origin || Candidate == Attacker || !Candidate->IsAlive() || !Candidate->CharacterDataComp) continue;
		if (Candidate->CharacterDataComp->Faction == AttackerFaction) continue;
		const float DistSq = FVector::DistSquared(OriginLoc, Candidate->GetActorLocation());
		if (DistSq <= Radius * Radius)
		{
			Candidates.Emplace(DistSq, Candidate);
		}
	}
	Candidates.Sort([](const TPair<float, ACombatCharacter*>& A, const TPair<float, ACombatCharacter*>& B) { return A.Key < B.Key; });

	// 还原成减免前的闪电伤害，再按每个连锁目标自己的闪电抗性减免
	const float OriginResist = GetEffectiveResist(Origin, DamageElementEnum::Lightning);
	const float RawLightning = LightningDamage / FMath::Max(0.25f, 1.0f - OriginResist / 100.0f);

	int32 Hits = 0;
	float JumpScale = 1.0f;
	for (int32 i = 0; i < FMath::Min(Jumps, Candidates.Num()); ++i)
	{
		JumpScale *= (1.0f - Decay);
		if (ApplyExtraDamage(Attacker, Candidates[i].Value, DamageElementEnum::Lightning, RawLightning * JumpScale) > 0)
		{
			++Hits;
		}
	}
	return Hits;
}

FCombatResult UCombatCalculator::DamagePipeline(ACombatCharacter* Attacker, ACombatCharacter* Defencer, const FEffectContext &  EffectContext)
{
    auto  & SkillVo= *EffectContext.SkillBaseVo;

    FCombatResult Result; // 创建结果对象
    if (!Attacker) return Result;
    Result.Attacker=Attacker;
    Result.Victim=Defencer;
    Result.SkillVo=&SkillVo;
    Result.SkillID=SkillVo.ID;
    Result.Calc.ArmorPenetration = CombatCalcInternal::GetArmorPenetration(Attacker,
        IsValid(EffectContext.SkillLogic) ? EffectContext.SkillLogic.Get() : nullptr);
    // 无敌（跳斩滞空等）：这一下完全落空，不扣血、不判定元素、不产怒气
    if (Defencer && Defencer->CharacterDataComp && Defencer->CharacterDataComp->ActionTags.HasTag(FCombatTags::State_Invulnerable))
    {
        Result.bIsMiss = true;
        return Result;
    }
    // 英雄被动格挡（暗黑2式）：按盾牌“格挡几率”挡下这一下，挡住全免伤；攻击方有破甲时只挡 (1 − 破甲)，剩下的照常算伤害。
    // 不可格挡的技能（Boss 冲击波等）不判定；附加伤害 / 持续伤害不走这里，本来就挡不了
    if (AHeroCharacter* HeroVictim = Cast<AHeroCharacter>(Defencer))
    {
        const USkillLogicBase* BlockCheckLogic = IsValid(EffectContext.SkillLogic) ? EffectContext.SkillLogic.Get() : nullptr;
        if (Attacker != Defencer && !(BlockCheckLogic && BlockCheckLogic->bUnblockable) && HeroVictim->RollPassiveBlock(Attacker))
        {
            Result.bIsBlock = true;
            if (Result.Calc.ArmorPenetration <= 0.0f)
            {
                // 完全挡住：不扣血、不判定元素、不产怒气，只飘“格挡”
                Result.bIsMiss = true;
                Result.Calc.DamageBeforeCommit = 1;
                UDamagePopUpSubsystem::SpawnFromCombatResult(HeroVictim, Result);
                UEquipmentComponent::TriggerPassives(HeroVictim, EEquipmentTrigger::TakeHit, Attacker);
                return Result;
            }
            Result.Calc.BlockReduction = 1.0f;
        }
    }
    // 阶段 0 技能合法性检查 不是伤害类技能不走伤害流水线
    int32 SkillEffectType = SkillVo.EffectType;
    bool bIsHarmSkill = SkillEffectType > 0;
    bool isPureBuffEffect = !bIsHarmSkill;
    // 技能倍率 / 固定伤害取技能逻辑蓝图的类默认值（没有技能逻辑按 100% + 0），蓝图在 ExecuteOnDealSigleTarget 里可以按目标覆盖
    const USkillLogicBase* Logic = IsValid(EffectContext.SkillLogic) ? EffectContext.SkillLogic.Get() : nullptr;
    Result.Calc.SkillMultiplier = Logic ? FMath::Max(0, Logic->DamagePercent) / 100.0f : 1.0f;
    Result.SkillBaseHarm = Logic ? FMath::Max(0, Logic->BaseHarm) : 0;
    // 设置 基础伤害 与创建buff 等具体逻辑蓝图执行
    // 是否带装备附加元素伤害：取技能逻辑上的勾选
    Result.Calc.bUseGearElements = IsValid(EffectContext.SkillLogic) ? EffectContext.SkillLogic->bUseGearElements : true;
    if (Result.Attacker&&IsValid(EffectContext.SkillLogic))
    {
        EffectContext.SkillLogic->CombatResult= Result;
        EffectContext.SkillLogic->ExecuteOnDealSigleTarget(EffectContext);
        Result=EffectContext.SkillLogic->CombatResult;
    }
    // 阶段 I：初始化快照 (Snapshot Acquisition)
    // 就算不产生伤害 也需要初始化创建buff
    CaptureAttributeSnapshot(Result,isPureBuffEffect);

    if (!bIsHarmSkill) return Result;

    //阶段 II：前置伤害的buff修正 忽视防御 低血量斩杀等 (Source-Side Pre-Processing)
    const float ExtraCrit = Logic && Defencer && Defencer->BuffComp && Defencer->BuffComp->HasCombatEffect(true)
        ? Logic->Bonus(TEXT("DebuffCritPercent")) : 0.f;
    PreDamageProcess(Result, ExtraCrit);
    // 设置   具体逻辑蓝图 前置伤害修正
    if (Result.Attacker&&EffectContext.SkillLogic!=nullptr)
    {
        EffectContext.SkillLogic->PreDamageProcess_Ref(Result);
    }
    if (IsValid(Result.Attacker) && IsValid(Result.Attacker->BuffComp))
    {
        Result.Attacker->BuffComp->PreDamageProcess(Result);
    }
    if (IsValid(Result.Victim) && IsValid(Result.Victim->BuffComp))
    {
        Result.Victim->BuffComp->PreDamageProcess(Result);
    }

    // 阶段 III：核心公式解算 (Mathematical Evaluation)
    // 执行：按类型分别减免（物理吃护甲 WoW 除法公式，元素吃抗性）
    // 输出：DamageValue / FinalDamage
    EvaluateCoreFormula(Result);
 
    // 阶段 IV：伤害公式与攻击方修正。受击方 Buff 在统一扣血入口处理。
    AdjustFinalDamage(Result); 
    // 设置   具体逻辑蓝图 伤害结果修正
    if (Result.Attacker&&EffectContext.SkillLogic!=nullptr)
    {
        EffectContext.SkillLogic->AdjustFinalDamage_Ref(Result);
        if (Result.FinalDamage > 0 && !Result.bIsMiss)
        {
            const auto* Source = EffectContext.SourceEffect.Get();
            const float Scale = EffectContext.SkillLogic->HitScale(Defencer, EffectContext.bCenterHit || (Source && Source->IsCentralHit(Defencer)));
            Result.Calc.DamageValue *= Scale;
            Result.FinalDamage = FMath::Max(1, FMath::RoundToInt(Result.FinalDamage * Scale));
        }
    }
    if (IsValid(Result.Attacker) && Result.Attacker != Result.Victim && IsValid(Result.Attacker->BuffComp))
    {
        Result.Attacker->BuffComp->AdjustFinalDamage(Result);
    }

    // 阶段 V：伤害应用与分流 (Damage Application)
    // 执行：实际扣除 HP；扣血后 FinalDamage 被截到目标剩余血量，等于真实伤害
    const bool bVictimAliveBeforeHit = IsValid(Result.Victim) && Result.Victim->IsAlive();
    CommitActualDamage(Result);
    const bool bKilledByHit = bVictimAliveBeforeHit && Result.FinalDamage > 0 && !Result.Victim->IsAlive();

    //阶段 VI：后置反馈与副作用：怒气、命中/击杀回血、元素状态、闪电连锁、中毒 (Post-Process & Feedback)
    PostDamageProcess(Result, bVictimAliveBeforeHit);
    // 设置   具体逻辑蓝图 后置反馈与副作用
    if (Result.Attacker&&EffectContext.SkillLogic!=nullptr)
    {
        EffectContext.SkillLogic->PostDamageProcess_Ref(Result, bKilledByHit);
    }
    if (IsValid(Result.Attacker) && IsValid(Result.Attacker->BuffComp))
    {
        Result.Attacker->BuffComp->PostDamageProcess(Result);
    }
    if (IsValid(Result.Victim) && IsValid(Result.Victim->BuffComp))
    {
        Result.Victim->BuffComp->PostDamageProcess(Result);
    }

    // 英雄打中敌人 / 被敌人打中都算战斗中（怒气脱战衰减用）
    if (Attacker != Defencer)
    {
        if (AHeroCharacter* HeroAtk = Cast<AHeroCharacter>(Attacker)) HeroAtk->NotifyCombatActivity();
        if (AHeroCharacter* HeroDef = Cast<AHeroCharacter>(Defencer)) HeroDef->NotifyCombatActivity();
    }

    // 只分发直接命中。附加伤害由 ApplyExtraDamage 结算，不会递归触发；“命中目标”同一次出招只判定一次。
    if (bVictimAliveBeforeHit && Attacker != Defencer && !Result.bIsMiss && !Result.Calc.bIsExtraDamage && Result.FinalDamage > 0)
    {
        UEquipmentComponent::TriggerPassives(Cast<AHeroCharacter>(Attacker), EEquipmentTrigger::Hit, Defencer, EffectContext.SkillLogic.Get());
        UEquipmentComponent::TriggerPassives(Cast<AHeroCharacter>(Defencer), EEquipmentTrigger::TakeHit, Attacker);
    }
    return Result;
}

void UCombatCalculator::CaptureAttributeSnapshot(FCombatResult& Result,bool bPureBuffEffect)
{
    using namespace CombatCalcInternal;
    if (bPureBuffEffect || !Result.SkillVo) return;

    const ACombatCharacter* Attacker = Result.Attacker;
    const ACombatCharacter* Victim = Result.Victim;
    const int32 EffectType = Result.SkillVo->EffectType;
    FCombatCalcDetail& C = Result.Calc;
    const float Mult = C.SkillMultiplier;

    // 区域等级：取这次交战中怪物的等级（英雄没有等级）
    const ACombatCharacter* LevelSource = IsHero(Attacker) ? Victim : Attacker;
    C.EncounterLevel = (LevelSource && LevelSource->CharacterDataComp) ? FMath::Max(1, LevelSource->CharacterDataComp->Level) : 1;

    // 1. 物理部分（物理技能才有）：AttackPoint = 减免前物理伤害
    Result.AttackPoint = 0;
    C.PhysType = 0;
    if (Attacker && Attacker->CharacterDataComp && SkillEffectTypeEnum::IsPhysical(EffectType))
    {
        const UCharacterDataComponent* AD = Attacker->CharacterDataComp;
        const int32 WeaponMin = FMath::Max(0, AD->WeaponDamageMin);
        const int32 WeaponMax = FMath::Max(WeaponMin, AD->WeaponDamageMax);
        const int32 AttackMin = FMath::Max(0, AD->GetAttr(AttributeEnum::AttackLow));
        const int32 AttackMax = FMath::Max(AttackMin, AD->GetAttr(AttributeEnum::AttackHigh));
        // 开发期默认取平均值，伤害可复现（Project Settings > Game > Combat Test）；关掉后在最小～最大之间随机
        const bool bAverage = UCombatTestSettings::Get()->bUseAverageDamage;
        const float WeaponRoll = bAverage ? (WeaponMin + WeaponMax) * 0.5f : static_cast<float>(FMath::RandRange(WeaponMin, WeaponMax));
        const float AttackRoll = bAverage ? (AttackMin + AttackMax) * 0.5f : static_cast<float>(FMath::RandRange(AttackMin, AttackMax));
        const float Base = WeaponRoll + AttackRoll + Result.SkillBaseHarm;

        if (EffectType == SkillEffectTypeEnum::PhysicalBlunt) C.PhysType = static_cast<int32>(EWeaponPhysType::Blunt);
        else if (EffectType == SkillEffectTypeEnum::PhysicalSharp) C.PhysType = static_cast<int32>(EWeaponPhysType::Sharp);
        else C.PhysType = AD->WeaponPhysType;

        // 物理增伤只有“物理伤害%”一项；钝器/锐器只是武器类型标签，不单独增伤
        const int32 BonusPct = AD->GetAttr(AttributeEnum::PhysicalHarm);

        Result.AttackPoint = FMath::Max(0, FMath::RoundToInt32(Base * Mult * FMath::Max(0.0f, 1.0f + BonusPct / 100.0f)));
    }

    // 2. 元素部分：物理技能带上装备的附加元素伤害；元素技能只算本元素（装备附加 + 技能自带）
    //    技能逻辑取消“计算装备元素伤害”时，不加装备上的附加元素伤害（元素技能只剩技能自带部分）
    const int32 SkillElement = SkillEffectTypeEnum::ToElementIndex(EffectType);
    const bool bPhysicalSkill = SkillEffectTypeEnum::IsPhysical(EffectType);
    for (int32 E = 0; E < DamageElementEnum::Count; ++E)
    {
        float Flat = 0.0f;
        const float GearFlat = C.bUseGearElements ? GetAttr(Attacker, ElementAddAttr(E)) : 0.0f;
        if (bPhysicalSkill)
        {
            Flat = GearFlat;
        }
        else if (E == SkillElement)
        {
            Flat = GearFlat + Result.SkillBaseHarm;
        }
        if (Flat > 0.0f)
        {
            // 元素增伤只有“元素伤害%”一项，火、冰、电同时加
            const int32 BonusPct = GetAttr(Attacker, AttributeEnum::ElementHarm);
            C.ElementRaw[E] = Flat * Mult * FMath::Max(0.0f, 1.0f + BonusPct / 100.0f);
        }
    }

    // 3. 受击方：护甲（DefencePoint）与三抗
    Result.DefencePoint = GetAttr(Victim, AttributeEnum::Defence);
    for (int32 E = 0; E < DamageElementEnum::Count; ++E)
    {
        C.ElementResist[E] = GetEffectiveResist(Victim, E);
    }
}

void UCombatCalculator::PreDamageProcess(FCombatResult& Result, float ExtraCrit)
{
    using namespace CombatCalcInternal;
    // 命中由玩家操作决定，没有命中/闪避判定
    if (Result.Attacker)
    {
        float Crit = GetAttr(Result.Attacker, AttributeEnum::Critical) + ExtraCrit;
        if (Cast<AHeroCharacter>(Result.Attacker) && Result.Attacker->BuffComp && Result.Attacker->BuffComp->HasCombatEffect(false))
        {
            if (const auto* Progress = USkillProgressionSubsystem::GetForActor(Result.Attacker))
                Crit += Progress->EquippedBonus(TEXT("BoonCritPercent"));
        }
        Result.bIsCritical = FMath::FRand() * 100.f < Crit;
    }
    // 英雄的被动格挡已经在流水线开头判过（被破甲穿透才会走到这里）
    if (Result.Calc.BlockReduction > 0.0f)
    {
        return;
    }
    Result.bIsBlock = false;
    // 怪物的格挡不是随机属性：举盾的怪（GuardChance > 0）只挡英雄从正面来的直接攻击，挡住后改播格挡动作
    if (AMonsterCharacter* MonsterVictim = Cast<AMonsterCharacter>(Result.Victim))
    {
        if (Cast<AHeroCharacter>(Result.Attacker) && !Result.Calc.bIsExtraDamage)
        {
            Result.bIsBlock = MonsterVictim->TryGuardAgainst(Result.Attacker);
        }
    }
    if (Result.bIsBlock)
    {
        Result.Calc.BlockReduction = 0.75f;
    }
}

float UCombatCalculator::GetArmorK(int32 EncounterLevel)
{
    return 4.0f + 7.0f * FMath::Max(1, EncounterLevel);
}

float UCombatCalculator::GetEffectiveResist(const ACombatCharacter* Victim, int32 Element)
{
    using namespace CombatCalcInternal;
    if (!Victim || Element < 0 || Element >= DamageElementEnum::Count) return 0.0f;
    const int32 Resist = GetAttr(Victim, ElementResistAttr(Element)) + GetAttr(Victim, AttributeEnum::AllResist);
    return static_cast<float>(FMath::Clamp(Resist, -100, 75));
}

void  UCombatCalculator::EvaluateCoreFormula( FCombatResult& Result)
{
    if (Result.bIsDeathBlow)return;//斩杀 结果固定不需要计算

    // 物理：护甲 ÷（护甲 + K），K = 4 + 7 × 区域等级；攻击方破甲时对方护甲只按 (1 − 破甲) 算
    FCombatCalcDetail& C = Result.Calc;
    const float Armor = FMath::Max(0, Result.DefencePoint) * (1.0f - FMath::Clamp(C.ArmorPenetration, 0.0f, 1.0f));
    const float ArmorReduction = Armor / (Armor + GetArmorK(C.EncounterLevel));
    C.PhysicalDamage = FMath::Max(0, Result.AttackPoint) * (1.0f - ArmorReduction);
    C.DamageValue = C.PhysicalDamage;

    // 元素：×（1 − 抗性/100），抗性最多算 75%。
    // 火焰不算进这一下的伤害，全部转成灼烧（后处理里判定）；冰霜、闪电算进这一下
    for (int32 E = 0; E < DamageElementEnum::Count; ++E)
    {
        C.ElementDamage[E] = FMath::Max(0.0f, C.ElementRaw[E]) * (1.0f - FMath::Clamp(C.ElementResist[E], -100.0f, 75.0f) / 100.0f);
        if (E != DamageElementEnum::Fire)
        {
            C.DamageValue += C.ElementDamage[E];
        }
    }
    Result.Damage = Result.FinalDamage = C.DamageValue > 0.0f ? FMath::Max(1, FMath::RoundToInt32(C.DamageValue)) : 0;
}

void UCombatCalculator::AdjustFinalDamage(FCombatResult& Result)
{
    using namespace CombatCalcInternal;
    if (Result.bIsDeathBlow)  //斩杀 结果固定不需要修正
    {
        Result.Damage=Result.FinalDamage=Result.Victim->CharacterDataComp->GetCurrentHP();
        Result.Calc.DamageValue = Result.FinalDamage;
        return;
    }

    // 兼容只设置了 FinalDamage 的调用（例如测试或蓝图直接构造的结果）
    if (Result.Calc.DamageValue <= 0.0f && Result.FinalDamage > 0)
    {
        Result.Calc.DamageValue = Result.FinalDamage;
    }

    float Multiplier = 1.0f;

    // 1. 暴击：1.5 + 暴击伤害%
    if (Result.bIsCritical) 
    {
        Multiplier *= 1.5f + GetAttr(Result.Attacker, AttributeEnum::CriticalDamage) / 100.0f;
    }

    // 2. 输出倍率：英雄体力区倍率（疲劳约七成 / 普通 100% / 活力额外奖励），不低于 0.5。
    //    中毒的输出降低由中毒 Buff 蓝图在 AdjustFinalDamage 钩子里处理（攻击方身上的 Buff 也会走这个钩子）。
    float Output = 1.0f;
    // 体力只管普攻和走位：体力区倍率只作用于普攻，技能伤害不受体力影响
    if (const AHeroCharacter* HeroAttacker = Cast<AHeroCharacter>(Result.Attacker))
    {
        if (HeroAttacker->IsNormalAttackSkill(Result.SkillVo))
        {
            Output *= HeroAttacker->GetCurrentAttackDamageMultiplier();
        }
    }
    if (Output < 1.0f)
    {
        Output = FMath::Max(Output, MinOutputMultiplier);
    }
    Multiplier *= Output;

    // 3. 格挡（英雄被动格挡：减 100%；举盾怪物正面格挡：减 75%），减伤再乘 (1 − 攻击方破甲)
    if (Result.bIsBlock) 
    {
        const float Reduction = Result.Calc.BlockReduction > 0.0f ? Result.Calc.BlockReduction : 0.75f;  // 蓝图直接置 bIsBlock 时按 75%
        Multiplier *= 1.0f - Reduction * (1.0f - FMath::Clamp(Result.Calc.ArmorPenetration, 0.0f, 1.0f));
    }

    // 4. 背击：英雄从怪物背后扇形内的直接命中，乘怪物的背击倍率
    Result.Calc.bBackstab = false;
    if (!Result.Calc.bIsExtraDamage && Cast<AHeroCharacter>(Result.Attacker))
    {
        if (const AMonsterCharacter* MonsterVictim = Cast<AMonsterCharacter>(Result.Victim))
        {
            if (MonsterVictim->IsAttackFromBehind(Result.Attacker))
            {
                Result.Calc.bBackstab = true;
                Multiplier *= MonsterVictim->BackstabDamageMultiplier;
            }
        }
    }

    Result.Calc.DamageValue *= Multiplier;
    Result.FinalDamage = Result.Calc.DamageValue > 0.0f ? FMath::Max(1, FMath::RoundToInt32(Result.Calc.DamageValue)) : 0;
}

void UCombatCalculator::CommitActualDamage( FCombatResult& Result)
{
    if (Result.Victim)
    {
        float Scale = 1.f;
        if (Cast<AHeroCharacter>(Result.Attacker) && Result.Attacker->BuffComp && Result.Attacker->BuffComp->HasCombatEffect(false))
        {
            if (const auto* Progress = USkillProgressionSubsystem::GetForActor(Result.Attacker))
                Scale *= 1.f + Progress->EquippedBonus(TEXT("BoonDamagePercent")) / 100.f;
        }
        if (Cast<AHeroCharacter>(Result.Victim) && Result.Victim->SkillComp && Result.Victim->SkillComp->IsInsideField())
        {
            if (const auto* Progress = USkillProgressionSubsystem::GetForActor(Result.Victim))
                Scale *= 1.f - Progress->EquippedBonus(TEXT("FieldReductionPercent")) / 100.f;
        }
        if (Result.FinalDamage > 0 && !FMath::IsNearlyEqual(Scale, 1.f))
        {
            Result.Calc.DamageValue *= Scale;
            Result.FinalDamage = FMath::Max(1, FMath::RoundToInt(Result.FinalDamage * Scale));
        }
        Result.Victim->CombatComp->HandleHurt(Result);
    }
}

void UCombatCalculator::PostDamageProcess( FCombatResult& Result, bool bVictimAliveBeforeHit)
{
    using namespace CombatCalcInternal;
    ACombatCharacter* Attacker = Result.Attacker;
    ACombatCharacter* Victim = Result.Victim;

    if (!IsValid(Attacker) || !IsValid(Victim) || Victim == Attacker || Result.bIsMiss || Result.Calc.bIsExtraDamage) return;
    if (!bVictimAliveBeforeHit) return;

    // 只有火焰的一下没有直接伤害（全部转成灼烧）：不产怒气、不回血，但照样判定灼烧
    if (Result.FinalDamage <= 0)
    {
        EvaluateElementTriggers(Result, Victim->IsAlive());
        return;
    }

    // 1. 英雄普通攻击有效命中存活目标时积累怒气（附加伤害不产怒气）
    if (AHeroCharacter* HeroAttacker = Cast<AHeroCharacter>(Attacker))
    {
        if (HeroAttacker->bGainRageOnlyOnHit && HeroAttacker->IsNormalAttackSkill(Result.SkillVo))
        {
            HeroAttacker->OnNormalAttackAccumulateRage();
        }
    }

    // 2. 命中回血、击杀回血
    if (Attacker->IsAlive())
    {
        const int32 LifeOnHit = GetAttr(Attacker, AttributeEnum::LifeOnHit);
        if (LifeOnHit > 0)
        {
            Attacker->CharacterDataComp->AddCurrentHP(LifeOnHit);
        }
    }
    if (!Victim->IsAlive())
    {
        GrantKillRewards(Attacker, Victim);
    }

    // 3. 元素状态判定（只算是否触发、持续时间、Buff 值；加 Buff 交给技能逻辑蓝图）
    EvaluateElementTriggers(Result, Victim->IsAlive());
}

int32 UCombatCalculator::ApplyExtraDamage(ACombatCharacter* Attacker, ACombatCharacter* Victim, int32 Element, float RawDamage, UObject* SourceObject, float SplashRadius)
{
    using namespace CombatCalcInternal;
    if (!IsValid(Victim) || !Victim->IsAlive() || RawDamage <= 0.0f) return 0;

    float Damage = RawDamage;
    if (auto* SourceLogic = Cast<USkillLogicBase>(SourceObject); SourceLogic && SplashRadius > 0.f && IsValid(Attacker))
    {
        const float Radius = SplashRadius * (1.f + SourceLogic->Bonus(TEXT("ImpactRadiusPercent")) / 100.f);
        const FVector Center = Victim->GetActorLocation();
        TArray<FOverlapResult> Overlaps;
        Attacker->GetWorld()->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity,
            FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Radius));
        TSet<ACombatCharacter*> Seen;
        Seen.Add(Victim);
        Damage *= SourceLogic->HitScale(Victim, true, false);
        for (const FOverlapResult& Overlap : Overlaps)
        {
            auto* Other = Cast<ACombatCharacter>(Overlap.GetActor());
            if (!IsValid(Other) || !Other->IsAlive() || Seen.Contains(Other) || !SkillAreaHit::IsHostile(Attacker, Other)) continue;
            Seen.Add(Other);
            const bool bCenter = FVector::DistSquared2D(Center, Other->GetActorLocation()) <= FMath::Square(Radius * .5f);
            ApplyExtraDamage(Attacker, Other, Element, RawDamage * SourceLogic->HitScale(Other, bCenter, false));
        }
    }
    if (const auto* Effect = Cast<AMagicEffect>(SourceObject))
    {
        auto* Logic = Effect->GetEffectContext().SkillLogic.Get();
        if (IsValid(Logic)) Damage *= Logic->HitScale(Victim, Effect->IsCentralHit(Victim), false);
    }
    if (Element >= 0 && Element < DamageElementEnum::Count)
    {
        Damage *= 1.0f - GetEffectiveResist(Victim, Element) / 100.0f;
    }

    FCombatResult Extra;
    Extra.Attacker = IsValid(Attacker) ? Attacker : nullptr;
    Extra.Victim = Victim;
    Extra.Calc.bIsExtraDamage = true;
    Extra.Calc.ExtraDamageElement = Element;
    Extra.Calc.DamageValue = Damage;
    Extra.Damage = Extra.FinalDamage = FMath::Max(1, FMath::RoundToInt32(Damage));
    CommitActualDamage(Extra);

    // 附加伤害打死目标也算击杀（击杀回血），但不回命中血、不产怒气、不再触发状态
    if (!Victim->IsAlive())
    {
        GrantKillRewards(Extra.Attacker, Victim);
    }
    return Extra.FinalDamage;
}
