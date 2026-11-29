// Fill out your copyright notice in the Description page of Project Settings.
#include "CombatCalculator.h"

#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Data/CombatTypes.h"
 
#include "basic_tps/Core/TableData/SkillBaseVo.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "basic_tps/Core/Character/BuffComponent.h"
#include "basic_tps/Core/Character/CombatComponent.h"
#include "basic_tps/Core/Character/CombatStatusComponent.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Effect/BuffLogicBase.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "basic_tps/Core/Targeting/CombatTargetRegistry.h"
#include "basic_tps/Core/Targeting/CombatTargetableComponent.h"
#include "Engine/World.h"

// 伤害公式见《游戏设计/04_战斗属性与伤害公式_概念设计.md》第六节：
// 物理 =（武器伤害随机 + 攻击力随机 + 技能固定伤害）× 技能倍率 ×（1 + 子类型% + 物理%）
// 元素 =（附加该元素伤害 + 技能自带该元素伤害）× 技能倍率 ×（1 + 该元素% + 元素%）
// 整体 × 暴击系数（1.5 + 暴击伤害%）× 体力区倍率 × 中毒倍率（后两者乘积不低于 0.5）
// 物理吃护甲：护甲 ÷（护甲 + K），K = 4 + 7 × 区域等级；元素吃抗性（上限 75%）

namespace CombatCalcInternal
{
	static int32 GetAttr(const ACombatCharacter* Character, int32 AttributeID)
	{
		return (Character && Character->CharacterDataComp) ? Character->CharacterDataComp->GetAttr(AttributeID) : 0;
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

	static int32 ElementHarmAttr(int32 Element)
	{
		switch (Element)
		{
		case DamageElementEnum::Fire: return AttributeEnum::FireHarm;
		case DamageElementEnum::Ice: return AttributeEnum::IceHarm;
		default: return AttributeEnum::LightningHarm;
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

	static void GrantKillRewards(ACombatCharacter* Attacker)
	{
		if (!IsValid(Attacker) || !Attacker->IsAlive()) return;
		const int32 LifeOnKill = GetAttr(Attacker, AttributeEnum::LifeOnKill);
		if (LifeOnKill > 0)
		{
			Attacker->CharacterDataComp->AddCurrentHP(LifeOnKill);
		}
	}

	/** 闪电连锁：从被命中的敌人跳到附近敌人，每跳衰减；连锁伤害是附加伤害 */
	static void TriggerLightningChain(ACombatCharacter* Attacker, ACombatCharacter* Origin, float LightningDealt)
	{
		if (!IsValid(Attacker) || !IsValid(Origin) || LightningDealt <= 0.0f) return;
		const UCombatStatusComponent* Tuning = Attacker->StatusComp;
		const int32 Jumps = Tuning ? Tuning->ChainJumps : 2;
		const float Decay = FMath::Clamp(Tuning ? Tuning->ChainDecayPercent : 30.0f, 0.0f, 100.0f) / 100.0f;
		const float Radius = Tuning ? Tuning->ChainRadius : 600.0f;
		if (Jumps <= 0 || Radius <= 0.0f) return;

		UWorld* World = Origin->GetWorld();
		const UCombatTargetRegistry* Registry = World ? World->GetSubsystem<UCombatTargetRegistry>() : nullptr;
		if (!Registry) return;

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
		const float OriginResist = UCombatCalculator::GetEffectiveResist(Origin, DamageElementEnum::Lightning);
		const float RawLightning = LightningDealt / FMath::Max(0.25f, 1.0f - OriginResist / 100.0f);

		float JumpScale = 1.0f;
		for (int32 i = 0; i < FMath::Min(Jumps, Candidates.Num()); ++i)
		{
			JumpScale *= (1.0f - Decay);
			UCombatCalculator::ApplyExtraDamage(Attacker, Candidates[i].Value, DamageElementEnum::Lightning, RawLightning * JumpScale);
		}
	}
}

FCombatResult UCombatCalculator::DamagePipeline(ACombatCharacter* Attacker, ACombatCharacter* Defencer, const FEffectContext &  EffectContext)
{
    auto  & SkillVo= *EffectContext.SkillBaseVo;
    float  WeightAfterFadeoff=1.0f;
    
    if (EffectContext.SkillLogic!=nullptr&&EffectContext.SkillLogic->bEnableFalloff)
    {
        WeightAfterFadeoff=EffectContext.SkillLogic->CalWeightAfterFalloff(EffectContext.distanceToEffect/100.0f);
    }

    FCombatResult Result; // 创建结果对象
    if (!Attacker) return Result;
    Result.Attacker=Attacker;
    Result.Victim=Defencer;
    Result.SkillVo=&SkillVo;
    // 阶段 0 技能合法性检查 不是伤害类技能不走伤害流水线
    int32 SkillEffectType = SkillVo.EffectType;
    bool bIsHarmSkill = SkillEffectType > 0;
    bool isPureBuffEffect = !bIsHarmSkill;
    // 技能表：Power[0] = 技能倍率 %（不填按 100%），Power[1] = 技能自带固定伤害
    Result.SkillMultiplier = SkillVo.Power.Num() > 0 ? FMath::Max(0, SkillVo.Power[0]) / 100.0f : 1.0f;
    Result.SkillBaseHarm = SkillVo.Power.Num() > 1 ? SkillVo.Power[1] : 0;
    Result.WeightAfterFadeoff=WeightAfterFadeoff;
    // 设置 基础伤害 与创建buff 等具体逻辑蓝图执行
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
    PreDamageProcess(Result);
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
 
    // 阶段 IV：伤害结果修正 (暴击、体力区、中毒、格挡；之后是技能/Buff 的增伤、减伤、护盾抵扣)
    AdjustFinalDamage(Result); 
    // 设置   具体逻辑蓝图 伤害结果修正
    if (Result.Attacker&&EffectContext.SkillLogic!=nullptr)
    {
        EffectContext.SkillLogic->AdjustFinalDamage_Ref(Result);
    }
    if (IsValid(Result.Attacker) && IsValid(Result.Attacker->BuffComp))
    {
        Result.Attacker->BuffComp->AdjustFinalDamage(Result);
    }
    if (IsValid(Result.Victim) && IsValid(Result.Victim->BuffComp))
    {
        Result.Victim->BuffComp->AdjustFinalDamage(Result);
    }

    // 距离衰减；有伤害时最低 1 点
    if (Result.FinalDamage > 0)
    {
        Result.FinalDamage = FMath::Max(1, FMath::RoundToInt32(Result.FinalDamage * WeightAfterFadeoff));
    }
    Result.DamageBeforeCommit = Result.FinalDamage;

    // 阶段 V：伤害应用与分流 (Damage Application)
    // 执行：实际扣除 HP；扣血后 FinalDamage 被截到目标剩余血量，等于真实伤害
    const bool bVictimAliveBeforeHit = IsValid(Result.Victim) && Result.Victim->IsAlive();
    CommitActualDamage(Result);

    //阶段 VI：后置反馈与副作用：怒气、命中/击杀回血、元素状态、闪电连锁、中毒 (Post-Process & Feedback)
    PostDamageProcess(Result, bVictimAliveBeforeHit);
    // 设置   具体逻辑蓝图 后置反馈与副作用
    if (Result.Attacker&&EffectContext.SkillLogic!=nullptr)
    {
        EffectContext.SkillLogic->PostDamageProcess_Ref(Result);
    }
    if (IsValid(Result.Attacker) && IsValid(Result.Attacker->BuffComp))
    {
        Result.Attacker->BuffComp->PostDamageProcess(Result);
    }
    if (IsValid(Result.Victim) && IsValid(Result.Victim->BuffComp))
    {
        Result.Victim->BuffComp->PostDamageProcess(Result);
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
    const float Mult = Result.SkillMultiplier;

    // 区域等级：取这次交战中怪物的等级（英雄没有等级）
    const ACombatCharacter* LevelSource = IsHero(Attacker) ? Victim : Attacker;
    Result.EncounterLevel = (LevelSource && LevelSource->CharacterDataComp) ? FMath::Max(1, LevelSource->CharacterDataComp->Level) : 1;

    // 1. 物理部分（物理技能才有）：AttackPoint = 减免前物理伤害
    Result.AttackPoint = 0;
    Result.PhysType = 0;
    if (Attacker && Attacker->CharacterDataComp && SkillEffectTypeEnum::IsPhysical(EffectType))
    {
        const UCharacterDataComponent* AD = Attacker->CharacterDataComp;
        const int32 WeaponMin = FMath::Max(0, AD->WeaponDamageMin);
        const int32 WeaponMax = FMath::Max(WeaponMin, AD->WeaponDamageMax);
        const int32 AttackMin = FMath::Max(0, AD->GetAttr(AttributeEnum::AttackLow));
        const int32 AttackMax = FMath::Max(AttackMin, AD->GetAttr(AttributeEnum::AttackHigh));
        const float Base = FMath::RandRange(WeaponMin, WeaponMax) + FMath::RandRange(AttackMin, AttackMax) + Result.SkillBaseHarm;

        if (EffectType == SkillEffectTypeEnum::PhysicalBlunt) Result.PhysType = static_cast<int32>(EWeaponPhysType::Blunt);
        else if (EffectType == SkillEffectTypeEnum::PhysicalSharp) Result.PhysType = static_cast<int32>(EWeaponPhysType::Sharp);
        else Result.PhysType = AD->WeaponPhysType;

        int32 BonusPct = AD->GetAttr(AttributeEnum::PhysicalHarm);
        if (Result.PhysType == static_cast<int32>(EWeaponPhysType::Blunt)) BonusPct += AD->GetAttr(AttributeEnum::BluntHarm);
        else if (Result.PhysType == static_cast<int32>(EWeaponPhysType::Sharp)) BonusPct += AD->GetAttr(AttributeEnum::SharpHarm);

        Result.AttackPoint = FMath::Max(0, FMath::RoundToInt32(Base * Mult * FMath::Max(0.0f, 1.0f + BonusPct / 100.0f)));
    }

    // 2. 元素部分：物理技能带上装备的附加元素伤害；元素技能只算本元素（装备附加 + 技能自带）
    const int32 SkillElement = SkillEffectTypeEnum::ToElementIndex(EffectType);
    const bool bPhysicalSkill = SkillEffectTypeEnum::IsPhysical(EffectType);
    float ElementRaw[DamageElementEnum::Count] = { 0.0f, 0.0f, 0.0f };
    for (int32 E = 0; E < DamageElementEnum::Count; ++E)
    {
        float Flat = 0.0f;
        if (bPhysicalSkill)
        {
            Flat = GetAttr(Attacker, ElementAddAttr(E));
        }
        else if (E == SkillElement)
        {
            Flat = GetAttr(Attacker, ElementAddAttr(E)) + Result.SkillBaseHarm;
        }
        if (Flat > 0.0f)
        {
            const int32 BonusPct = GetAttr(Attacker, ElementHarmAttr(E)) + GetAttr(Attacker, AttributeEnum::ElementHarm);
            ElementRaw[E] = Flat * Mult * FMath::Max(0.0f, 1.0f + BonusPct / 100.0f);
        }
    }
    Result.FireRaw = ElementRaw[DamageElementEnum::Fire];
    Result.IceRaw = ElementRaw[DamageElementEnum::Ice];
    Result.LightningRaw = ElementRaw[DamageElementEnum::Lightning];

    // 3. 受击方：护甲（DefencePoint）与三抗
    Result.DefencePoint = GetAttr(Victim, AttributeEnum::Defence);
    Result.FireResist = GetEffectiveResist(Victim, DamageElementEnum::Fire);
    Result.IceResist = GetEffectiveResist(Victim, DamageElementEnum::Ice);
    Result.LightningResist = GetEffectiveResist(Victim, DamageElementEnum::Lightning);
}

void UCombatCalculator::PreDamageProcess(FCombatResult& Result)
{
    using namespace CombatCalcInternal;
    // 命中由玩家操作决定，没有命中/闪避判定
    if (Result.Attacker)
    {
        Result.bIsCritical = (FMath::FRand() * 100.f) < GetAttr(Result.Attacker, AttributeEnum::Critical);
    }
    // 格挡只对英雄受击生效：怪物不随机格挡英雄的攻击
    Result.bIsBlock = false;
    if (Result.Victim && IsHero(Result.Victim))
    {
        Result.bIsBlock = (FMath::FRand() * 100.f) < GetAttr(Result.Victim, AttributeEnum::Block);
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

    // 物理：护甲 ÷（护甲 + K），K = 4 + 7 × 区域等级
    const float Armor = FMath::Max(0, Result.DefencePoint);
    const float ArmorReduction = Armor / (Armor + GetArmorK(Result.EncounterLevel));
    Result.PhysicalDamage = FMath::Max(0, Result.AttackPoint) * (1.0f - ArmorReduction);

    // 元素：×（1 − 抗性/100），抗性最多算 75%（预处理阶段可能被修改，这里再限制一次）
    auto ResistScale = [](float Resist) { return 1.0f - FMath::Clamp(Resist, -100.0f, 75.0f) / 100.0f; };
    Result.FireDamage = FMath::Max(0.0f, Result.FireRaw) * ResistScale(Result.FireResist);
    Result.IceDamage = FMath::Max(0.0f, Result.IceRaw) * ResistScale(Result.IceResist);
    Result.LightningDamage = FMath::Max(0.0f, Result.LightningRaw) * ResistScale(Result.LightningResist);

    Result.DamageValue = Result.PhysicalDamage + Result.FireDamage + Result.IceDamage + Result.LightningDamage;
    Result.Damage = Result.FinalDamage = Result.DamageValue > 0.0f ? FMath::Max(1, FMath::RoundToInt32(Result.DamageValue)) : 0;
}

void UCombatCalculator::AdjustFinalDamage(FCombatResult& Result)
{
    using namespace CombatCalcInternal;
    if (Result.bIsDeathBlow)  //斩杀 结果固定不需要修正
    {
        Result.Damage=Result.FinalDamage=Result.Victim->CharacterDataComp->GetCurrentHP();
        Result.DamageValue = Result.FinalDamage;
        return;
    }

    // 兼容只设置了 FinalDamage 的调用（例如测试或蓝图直接构造的结果）
    if (Result.DamageValue <= 0.0f && Result.FinalDamage > 0)
    {
        Result.DamageValue = Result.FinalDamage;
    }

    float Multiplier = 1.0f;

    // 1. 暴击：1.5 + 暴击伤害%
    if (Result.bIsCritical) 
    {
        Multiplier *= 1.5f + GetAttr(Result.Attacker, AttributeEnum::CriticalDamage) / 100.0f;
    }

    // 2. 输出倍率：英雄体力区倍率（疲劳约七成 / 普通 100% / 活力额外奖励）× 中毒倍率，两者乘积不低于 0.5
    float Output = 1.0f;
    if (const AHeroCharacter* HeroAttacker = Cast<AHeroCharacter>(Result.Attacker))
    {
        Output *= HeroAttacker->GetCurrentAttackDamageMultiplier();
    }
    if (Result.Attacker && Result.Attacker->StatusComp)
    {
        Output *= Result.Attacker->StatusComp->GetOutputMultiplier();
    }
    if (Output < 1.0f)
    {
        Output = FMath::Max(Output, MinOutputMultiplier);
    }
    Multiplier *= Output;

    // 3. 格挡（只有英雄受击时会触发）：伤害降为 25%
    if (Result.bIsBlock) 
    {
        Multiplier *= 0.25f;
    }

    Result.DamageValue *= Multiplier;
    Result.FinalDamage = Result.DamageValue > 0.0f ? FMath::Max(1, FMath::RoundToInt32(Result.DamageValue)) : 0;
}

void UCombatCalculator::CommitActualDamage( FCombatResult& Result)
{
    if (Result.Victim)
    {
        Result.Victim->CombatComp->HandleHurt(Result);
    }
}

void UCombatCalculator::PostDamageProcess( FCombatResult& Result, bool bVictimAliveBeforeHit)
{
    using namespace CombatCalcInternal;
    ACombatCharacter* Attacker = Result.Attacker;
    ACombatCharacter* Victim = Result.Victim;
    if (!IsValid(Attacker) || !IsValid(Victim) || Victim == Attacker || Result.bIsMiss || Result.bIsExtraDamage) return;
    if (!bVictimAliveBeforeHit || Result.FinalDamage <= 0) return;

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
        GrantKillRewards(Attacker);
    }

    // 3. 元素状态：按各部分在核心公式里的占比，把扣血前的最终伤害分给火、冰、电
    const float CoreTotal = Result.PhysicalDamage + Result.FireDamage + Result.IceDamage + Result.LightningDamage;
    if (CoreTotal > 0.0f)
    {
        const float Scale = Result.DamageBeforeCommit / CoreTotal;
        if (Victim->IsAlive() && Victim->StatusComp)
        {
            if (Result.FireDamage > 0.0f)
            {
                Victim->StatusComp->ApplyBurn(Attacker, Result.FireDamage * Scale);
            }
            if (Result.IceDamage > 0.0f)
            {
                Victim->StatusComp->ApplyChill();
            }
        }
        if (Result.LightningDamage > 0.0f)
        {
            TriggerLightningChain(Attacker, Victim, Result.LightningDamage * Scale);
        }
    }

    // 4. 中毒：攻击方“命中施毒几率%”（主要是怪物）
    const int32 PoisonChance = GetAttr(Attacker, AttributeEnum::PoisonOnHit);
    if (PoisonChance > 0 && Victim->IsAlive() && Victim->StatusComp && (FMath::FRand() * 100.f) < PoisonChance)
    {
        Victim->StatusComp->ApplyPoison();
    }
}

int32 UCombatCalculator::ApplyExtraDamage(ACombatCharacter* Attacker, ACombatCharacter* Victim, int32 Element, float RawDamage)
{
    using namespace CombatCalcInternal;
    if (!IsValid(Victim) || !Victim->IsAlive() || RawDamage <= 0.0f) return 0;

    float Damage = RawDamage;
    if (Element >= 0 && Element < DamageElementEnum::Count)
    {
        Damage *= 1.0f - GetEffectiveResist(Victim, Element) / 100.0f;
    }

    FCombatResult Extra;
    Extra.Attacker = IsValid(Attacker) ? Attacker : nullptr;
    Extra.Victim = Victim;
    Extra.bIsExtraDamage = true;
    Extra.DamageValue = Damage;
    Extra.Damage = Extra.FinalDamage = FMath::Max(1, FMath::RoundToInt32(Damage));
    Extra.DamageBeforeCommit = Extra.FinalDamage;
    CommitActualDamage(Extra);

    // 附加伤害打死目标也算击杀（击杀回血），但不回命中血、不产怒气、不再触发状态
    if (!Victim->IsAlive())
    {
        GrantKillRewards(Extra.Attacker);
    }
    return Extra.FinalDamage;
}
