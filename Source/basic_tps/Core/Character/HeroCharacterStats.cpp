// 英雄属性面板数据（背包界面左侧）。只负责把当前数值整理成文字，不改任何战斗逻辑。

#include "HeroCharacter.h"

#include "basic_tps/Core/Character/BuffComponent.h"
#include "basic_tps/Core/CharacterLevel/CharacterLevelSubsystem.h"
#include "basic_tps/Core/Effect/BuffLogicBase.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Data/CombatTypes.h"
#include "basic_tps/Core/Utils/CombatCalculator.h"

namespace HeroStatsInternal
{
	/** Emphasis：0 普通，1 数值为 0（灰显），2 需要注意 */
	constexpr uint8 EmNormal = 0;
	constexpr uint8 EmZero = 1;
	constexpr uint8 EmAlert = 2;

	FString Signed(int32 Value)
	{
		return FString::Printf(TEXT("%s%d"), Value > 0 ? TEXT("+") : TEXT(""), Value);
	}

	void AddFlat(TArray<FCharacterStatLine>& Lines, const TCHAR* Name, int32 Value)
	{
		Lines.Emplace(Name, Signed(Value), Value == 0 ? EmZero : EmNormal);
	}

	void AddPct(TArray<FCharacterStatLine>& Lines, const TCHAR* Name, int32 Value)
	{
		Lines.Emplace(Name, Signed(Value) + TEXT("%"), Value == 0 ? EmZero : EmNormal);
	}

	const TCHAR* ZoneName(EStaminaZone Zone)
	{
		switch (Zone)
		{
		case EStaminaZone::Exhausted: return TEXT("无力区");
		case EStaminaZone::Fatigued: return TEXT("疲劳区");
		case EStaminaZone::Normal: return TEXT("普通区");
		case EStaminaZone::Vigorous: return TEXT("活力区");
		default: return TEXT("—");
		}
	}

	const TCHAR* PhysTypeName(int32 PhysType)
	{
		return PhysType == static_cast<int32>(EWeaponPhysType::Blunt) ? TEXT("钝器")
			: (PhysType == static_cast<int32>(EWeaponPhysType::Sharp) ? TEXT("锐器") : TEXT("无类型"));
	}

	/** 护甲对某区域等级的减伤率 % */
	float ArmorReductionPct(int32 Armor, int32 EncounterLevel)
	{
		const float A = FMath::Max(0, Armor);
		return A / (A + UCombatCalculator::GetArmorK(EncounterLevel)) * 100.0f;
	}
}

void AHeroCharacter::GetCharacterStatSections(TArray<FCharacterStatSection>& OutSections)
{
	using namespace HeroStatsInternal;
	OutSections.Reset();
	UCharacterDataComponent* D = CharacterDataComp;
	if (!IsValid(D)) return;
	auto Attr = [D](int32 ID) { return D->GetAttr(ID); };

	// ---------------- 状态
	{
		FCharacterStatSection& S = OutSections.AddDefaulted_GetRef();
		S.Title = TEXT("状态");
		if (const UCharacterLevelSubsystem* LevelSub = UCharacterLevelSubsystem::GetForActor(this))
		{
			int32 CurExp = 0;
			int32 ReqExp = 0;
			float Pct = 0.0f;
			bool bMaxLv = false;
			LevelSub->GetLevelExpProgress(CurExp, ReqExp, Pct, bMaxLv);
			const FString LevelText = bMaxLv
				? FString::Printf(TEXT("Lv.%d（已满级）"), LevelSub->GetCurrentLevel())
				: FString::Printf(TEXT("Lv.%d（%d / %d）"), LevelSub->GetCurrentLevel(), CurExp, ReqExp);
			S.Lines.Emplace(TEXT("等级"), LevelText);
		}
		S.Lines.Emplace(TEXT("生命"), FString::Printf(TEXT("%d / %d"), D->GetCurrentHP(), D->GetMaxHP()));
		S.Lines.Emplace(TEXT("体力"), FString::Printf(TEXT("%d / %d"), FMath::FloorToInt(GetCurrentStaminaFloat()), GetTotalStaminaMax()));

		const EStaminaZone Zone = GetCurrentStaminaZone();
		const float ZoneMult = GetAttackDamageMultiplierForZone(Zone);
		S.Lines.Emplace(TEXT("体力区"), FString::Printf(TEXT("%s（伤害 ×%.2f）"), ZoneName(Zone), ZoneMult),
			Zone == EStaminaZone::Exhausted || Zone == EStaminaZone::Fatigued ? EmAlert : EmNormal);

		S.Lines.Emplace(TEXT("怒气"), FString::Printf(TEXT("%.1f / %d（可用 %d 层）"), GetCurrentRage(), GetMaxRageCharges(), GetAvailableRageCharges()));

		// 身上的 Buff（元素状态、中毒都是蓝图 Buff），显示类名去掉 BP_BFLG_ 前缀
		FString BuffText;
		if (IsValid(BuffComp))
		{
			for (const TObjectPtr<UBuffLogicBase>& Buff : BuffComp->GetBuffList())
			{
				if (!Buff || Buff->bHiddenInStats) continue;
				FString Name = Buff->GetClass()->GetName();
				Name.RemoveFromStart(TEXT("BP_BFLG_"));
				Name.RemoveFromEnd(TEXT("_C"));
				if (Buff->bModifyDamageProcess && Buff->Value > 0)
				{
					Name += FString::Printf(TEXT("（%d）"), Buff->Value);
				}
				BuffText += Name + TEXT(" ");
			}
		}
		BuffText.TrimEndInline();
		S.Lines.Emplace(TEXT("Buff"), BuffText.IsEmpty() ? FString(TEXT("无")) : BuffText, BuffText.IsEmpty() ? EmZero : EmAlert);
	}

	// ---------------- 输出
	{
		FCharacterStatSection& S = OutSections.AddDefaulted_GetRef();
		S.Title = TEXT("输出");
		// 装备上的“物理伤害%”“元素伤害%”已折算进下面的数值，不单独列出：
		// 攻击力 =（武器伤害 + 攻击力属性）×（1 + 物理伤害%），即技能 100% 时的伤害（未算暴击、体力区、护甲）
		// 火焰 / 冰霜 / 闪电 = 附加该元素伤害 ×（1 + 元素伤害%）
		const int32 WMin = FMath::Max(0, D->WeaponDamageMin), WMax = FMath::Max(0, D->WeaponDamageMax);
		const int32 AtkLow = FMath::Max(0, Attr(AttributeEnum::AttackLow)), AtkHigh = FMath::Max(0, Attr(AttributeEnum::AttackHigh));
		const float PhysScale = FMath::Max(0.0f, 1.0f + Attr(AttributeEnum::PhysicalHarm) / 100.0f);
		const int32 DamageMin = FMath::RoundToInt((WMin + AtkLow) * PhysScale);
		const int32 DamageMax = FMath::RoundToInt((WMax + AtkHigh) * PhysScale);
		S.Lines.Emplace(TEXT("攻击力"), FString::Printf(TEXT("%d-%d"), DamageMin, DamageMax), DamageMax > 0 ? EmNormal : EmZero);
		S.Lines.Emplace(TEXT("武器"), WMax > 0 ? FString::Printf(TEXT("%d-%d（%s）"), WMin, WMax, PhysTypeName(D->WeaponPhysType)) : FString(TEXT("未装备")),
			WMax > 0 ? EmNormal : EmZero);
		AddPct(S.Lines, TEXT("暴击率"), Attr(AttributeEnum::Critical));
		AddPct(S.Lines, TEXT("破甲"), FMath::Clamp(Attr(AttributeEnum::ArmorPenetration), 0, 100));
		S.Lines.Emplace(TEXT("暴击伤害"), FString::Printf(TEXT("%d%%"), 150 + Attr(AttributeEnum::CriticalDamage)));

		const float ElementScale = FMath::Max(0.0f, 1.0f + Attr(AttributeEnum::ElementHarm) / 100.0f);
		auto AddElement = [&](const TCHAR* Name, int32 FlatAttr)
		{
			const int32 Value = FMath::RoundToInt(FMath::Max(0, Attr(FlatAttr)) * ElementScale);
			S.Lines.Emplace(Name, FString::Printf(TEXT("%d"), Value), Value == 0 ? EmZero : EmNormal);
		};
		AddElement(TEXT("灼烧伤害"), AttributeEnum::ElementFire);
		AddElement(TEXT("冰霜伤害"), AttributeEnum::ElementIce);
		AddElement(TEXT("闪电伤害"), AttributeEnum::ElementLightning);
		AddFlat(S.Lines, TEXT("硬直力"), Attr(AttributeEnum::Stagger));
		AddPct(S.Lines, TEXT("命中施毒几率"), Attr(AttributeEnum::PoisonOnHit));
	}

	// ---------------- 防御
	{
		FCharacterStatSection& S = OutSections.AddDefaulted_GetRef();
		S.Title = TEXT("防御");
		const int32 Armor = Attr(AttributeEnum::Defence);
		AddFlat(S.Lines, TEXT("护甲"), Armor);
		S.Lines.Emplace(TEXT("护甲减伤 1/10/20级"),
			FString::Printf(TEXT("%.0f%% / %.0f%% / %.0f%%"), ArmorReductionPct(Armor, 1), ArmorReductionPct(Armor, 10), ArmorReductionPct(Armor, 20)),
			Armor > 0 ? EmNormal : EmZero);
		AddPct(S.Lines, TEXT("格挡几率"), Attr(AttributeEnum::Block));

		const int32 AllResist = Attr(AttributeEnum::AllResist);
		auto AddResist = [&](const TCHAR* Name, int32 ResistAttr, int32 Element)
		{
			const int32 Raw = Attr(ResistAttr) + AllResist;
			const int32 Effective = FMath::RoundToInt(UCombatCalculator::GetEffectiveResist(this, Element));
			FString Value = FString::Printf(TEXT("%d%%"), Effective);
			if (Raw > Effective) Value += FString::Printf(TEXT("（溢出 %d）"), Raw - Effective);
			S.Lines.Emplace(Name, Value, Raw < 0 ? EmAlert : (Raw == 0 ? EmZero : EmNormal));
		};
		AddResist(TEXT("火焰抗性"), AttributeEnum::FireDefence, DamageElementEnum::Fire);
		AddResist(TEXT("冰霜抗性"), AttributeEnum::IceDefence, DamageElementEnum::Ice);
		AddResist(TEXT("闪电抗性"), AttributeEnum::LightningDefence, DamageElementEnum::Lightning);
		AddPct(S.Lines, TEXT("全元素抗性（已计入）"), AllResist);
		AddPct(S.Lines, TEXT("状态抵抗"), Attr(AttributeEnum::StatusResist));
	}

	// ---------------- 续航
	{
		FCharacterStatSection& S = OutSections.AddDefaulted_GetRef();
		S.Title = TEXT("续航");
		AddFlat(S.Lines, TEXT("命中回血"), Attr(AttributeEnum::LifeOnHit));
		AddFlat(S.Lines, TEXT("击杀回血"), Attr(AttributeEnum::LifeOnKill));
	}

	// ---------------- 体力与怒气
	{
		FCharacterStatSection& S = OutSections.AddDefaulted_GetRef();
		S.Title = TEXT("体力与怒气");
		const int32 ConVal = Attr(AttributeEnum::Constitution);
		S.Lines.Emplace(TEXT("体质"),
			ConVal > 0 ? FString::Printf(TEXT("+%d（正常区 +%d）"), ConVal, ConVal) : FString(TEXT("0")),
			ConVal == 0 ? EmZero : EmNormal);
		S.Lines.Emplace(TEXT("体力恢复"), FString::Printf(TEXT("%.1f / 秒"), GetEffectiveStaminaRegenRate()));
		AddPct(S.Lines, TEXT("体力恢复速度"), Attr(AttributeEnum::StaminaRegenPercent));
		const int32 AttackCost = GetAdjustedAttackStaminaCost(DefaultAttackStaminaCost);
		S.Lines.Emplace(TEXT("普攻体力消耗"), FString::Printf(TEXT("%d（基础 %d）"), AttackCost, DefaultAttackStaminaCost),
			AttackCost == DefaultAttackStaminaCost ? EmZero : EmNormal);
		const int32 JumpCost = GetAdjustedJumpStaminaCost();
		S.Lines.Emplace(TEXT("跳跃体力消耗"), FString::Printf(TEXT("%d（基础 %d）"), JumpCost, JumpStaminaCost),
			JumpCost == JumpStaminaCost ? EmZero : EmNormal);
		S.Lines.Emplace(TEXT("无力区 / 疲劳区"), FString::Printf(TEXT("%d / %d"),
			GetStaminaZoneCapacity(EStaminaZone::Exhausted), GetStaminaZoneCapacity(EStaminaZone::Fatigued)));
		S.Lines.Emplace(TEXT("普通区 / 活力区"), FString::Printf(TEXT("%d / %d"),
			GetStaminaZoneCapacity(EStaminaZone::Normal), GetStaminaZoneCapacity(EStaminaZone::Vigorous)));
		AddFlat(S.Lines, TEXT("活力区容量加成"), Attr(AttributeEnum::VigorousCapacity));
		AddFlat(S.Lines, TEXT("无力区缩减"), Attr(AttributeEnum::ExhaustedCapacityReduce));
		AddPct(S.Lines, TEXT("疲劳惩罚减轻"), Attr(AttributeEnum::FatiguePenaltyReduce));
		AddPct(S.Lines, TEXT("怒气获取"), Attr(AttributeEnum::RageGainPercent));
		AddFlat(S.Lines, TEXT("怒气上限"), Attr(AttributeEnum::RageMax));
	}

	// ---------------- 刷宝
	{
		FCharacterStatSection& S = OutSections.AddDefaulted_GetRef();
		S.Title = TEXT("刷宝");
		AddPct(S.Lines, TEXT("金币获取"), Attr(AttributeEnum::MoreMoney));
		AddPct(S.Lines, TEXT("魔法物品找寻"), Attr(AttributeEnum::MagicFind));
	}
}
