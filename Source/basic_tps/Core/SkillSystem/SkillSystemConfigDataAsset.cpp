#include "SkillSystemConfigDataAsset.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"

const FEquipmentPassive* USkillSystemConfigDataAsset::FindEquipmentPassive(FName ID) const
{
	return EquipmentPassives.FindByPredicate([ID](const FEquipmentPassive& Entry) { return Entry.ID == ID; });
}

void USkillSystemConfigDataAsset::RollEquipmentPassives(EEquipSlot ItemSlot, FItemInstance& Item, FRandomStream& Rng) const
{
	Item.PassiveIDs.Reset();
	if (Item.Quality < static_cast<int32>(EItemQuality::Magic)) return;

	TArray<FName, TInlineAllocator<8>> Common, Superior;
	for (const FEquipmentPassive& Entry : EquipmentPassives)
	{
		if (Entry.ID.IsNone() || !Entry.SkillClass || !Entry.Slots.Contains(ItemSlot)) continue;
		(Entry.bSuperior ? Superior : Common).AddUnique(Entry.ID);
	}
	const auto Pick = [&Item, &Rng](auto& Pool)
	{
		if (Pool.IsEmpty()) return;
		const int32 Index = Rng.RandRange(0, Pool.Num() - 1);
		Item.PassiveIDs.AddUnique(Pool[Index]);
		Pool.RemoveAtSwap(Index);
	};
	if (Item.Quality >= static_cast<int32>(EItemQuality::Rare)) Pick(Superior);
	Pick(Common);
	if (Item.Quality >= static_cast<int32>(EItemQuality::Unique)) Pick(Common);
}

USkillSystemConfigDataAsset::USkillSystemConfigDataAsset()
{
	PopulateDefaults();
}

void USkillSystemConfigDataAsset::PopulateDefaults()
{
	SlotCatalogs.Reset();

	// 槽位 0（键位 右键）
	{
		FSkillSlotCatalog& Slot = SlotCatalogs.AddDefaulted_GetRef();
		Slot.KeyCapLabel = FText::FromString(TEXT("右键"));
		Slot.SlotTitle = FText::FromString(TEXT("重击 · 战术"));

		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100004; // 重击
			E.DisplayNameOverride = FText::FromString(TEXT("重击"));
			E.DescriptionOverride = FText::FromString(TEXT("消耗 1 点怒气，高举武器全力下劈造成 300% 纯物理伤害（不触发元素效果）。"));
			E.Tier = 1;
			E.bUnlockedByDefault = true;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100011; // 旋风斩
			E.DisplayNameOverride = FText::FromString(TEXT("旋风斩"));
			E.DescriptionOverride = FText::FromString(TEXT("按住持续旋转，每 0.5 秒对身边敌人造成 60% 武器伤害（带武器元素），每下消耗 8 体力，打中获得 0.1 怒气；松开或体力进入无力区时收招。"));
			E.Tier = 2;
			E.bUnlockedByDefault = false;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 200008; // 火球
			E.DisplayNameOverride = FText::FromString(TEXT("火球术"));
			E.DescriptionOverride = FText::FromString(TEXT("朝前方释放一枚炽烈火球，对命中目标造成火焰伤害并有机会触发灼烧。"));
			E.Tier = 2;
			E.bUnlockedByDefault = false;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 200006; // 标记
			E.DisplayNameOverride = FText::FromString(TEXT("猎杀标记"));
			E.DescriptionOverride = FText::FromString(TEXT("锁定并标记敌方目标，使其在持续时间内更易遭受致命打击。"));
			E.Tier = 3;
			E.bUnlockedByDefault = false;
		}
	}

	// 槽位 1（当前默认展示键位文案：Q）
	{
		FSkillSlotCatalog& Slot = SlotCatalogs.AddDefaulted_GetRef();
		Slot.KeyCapLabel = FText::FromString(TEXT("Q"));
		Slot.SlotTitle = FText::FromString(TEXT("突进 · 先手"));

		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100001; // 盾牌冲锋
			E.DisplayNameOverride = FText::FromString(TEXT("盾牌冲锋"));
			E.DescriptionOverride = FText::FromString(TEXT("举盾向前猛烈冲撞，击退并重创前方敌人。"));
			E.Tier = 1;
			E.bUnlockedByDefault = true;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100010; // 跳斩（替换原疾风突进 200004）
			E.DisplayNameOverride = FText::FromString(TEXT("跳斩"));
			E.DescriptionOverride = FText::FromString(TEXT("跳向准星落点（最远 10 米，也可以跳向空地撤离），滞空时不受伤害，落地对周围敌人造成 200% 武器伤害，打中获得 0.5 怒气。只耗体力。"));
			E.Tier = 2;
			E.bUnlockedByDefault = false;
		}
	}

	// 槽位 2（当前默认展示键位文案：E）
	{
		FSkillSlotCatalog& Slot = SlotCatalogs.AddDefaulted_GetRef();
		Slot.KeyCapLabel = FText::FromString(TEXT("E"));
		Slot.SlotTitle = FText::FromString(TEXT("投掷 · 远程"));

		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 200010; // 盾牌投掷
			E.DisplayNameOverride = FText::FromString(TEXT("盾牌投掷"));
			E.DescriptionOverride = FText::FromString(TEXT("将盾牌全力掷出打击远处的敌人。"));
			E.Tier = 1;
			E.bUnlockedByDefault = false;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 200001; // 投掷冰弹
			E.DisplayNameOverride = FText::FromString(TEXT("投掷冰弹"));
			E.DescriptionOverride = FText::FromString(TEXT("掷出凝聚寒霜的冰弹，对目标造成冰霜伤害并施加减速与冻结威胁。"));
			E.Tier = 2;
			E.bUnlockedByDefault = false;
		}
	}

	// 槽位 3（当前默认展示键位文案：R）
	{
		FSkillSlotCatalog& Slot = SlotCatalogs.AddDefaulted_GetRef();
		Slot.KeyCapLabel = FText::FromString(TEXT("R"));
		Slot.SlotTitle = FText::FromString(TEXT("防护 · 秘术"));

		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 200002; // 寒冰盾
			E.DisplayNameOverride = FText::FromString(TEXT("寒冰护盾"));
			E.DescriptionOverride = FText::FromString(TEXT("唤起寒冰护壁包裹自身，抵御袭来的致命伤害并震慑近身之敌。"));
			E.Tier = 1;
			E.bUnlockedByDefault = false;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 200005; // 被动-雷电
			E.DisplayNameOverride = FText::FromString(TEXT("雷霆灌注"));
			E.DescriptionOverride = FText::FromString(TEXT("引导雷电之力附着战斗姿态，使攻击伴随落雷打击。"));
			E.Tier = 2;
			E.bUnlockedByDefault = false;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 200007; // 被动-雷电链
			E.DisplayNameOverride = FText::FromString(TEXT("连锁闪电"));
			E.DescriptionOverride = FText::FromString(TEXT("高阶雷电秘术，触发的电弧会在周围多名敌人之间跳跃传导。"));
			E.Tier = 3;
			E.PrerequisiteSkillID = 200005;
			E.bUnlockedByDefault = false;
		}
	}

	// 永久技能经验转技能点（累计 1,500 / 3,500 / 6,000 / 9,000 / 13,000 / 18,000 / 24,000 / 30,500：打通第一章学完 8 个技能；之后每点 ×1.06，用来升槽位精通）
	ExpThresholdsPerPoint = { 1500, 2000, 2500, 3000, 4000, 5000, 6000, 6500 };
	OverflowGrowthMultiplier = 1.06f;
	StartingSkillPoints = 0;

	// 局内战纹：现在只有 1-1 一关，按一关约 3,000 经验出约 8 次（比原来学技能的 5 次快）；做第二关时再调
	RuneExpThresholds = { 200, 250, 300, 350, 400, 450, 500, 550, 650, 750, 900, 1050 };
	RuneOverflowGrowthMultiplier = 1.15f;
}

int32 USkillSystemConfigDataAsset::GetRuneExpRequired(int32 PickIndex) const
{
	if (RuneExpThresholds.Num() == 0)
	{
		return 1000;
	}
	if (PickIndex < RuneExpThresholds.Num())
	{
		return FMath::Max(1, RuneExpThresholds[FMath::Max(0, PickIndex)]);
	}
	const int32 LastBase = FMath::Max(1, RuneExpThresholds.Last());
	const int32 ExtraSteps = PickIndex - (RuneExpThresholds.Num() - 1);
	const double Scaled = static_cast<double>(LastBase) * FMath::Pow(static_cast<double>(FMath::Max(1.0f, RuneOverflowGrowthMultiplier)), static_cast<double>(ExtraSteps));
	return FMath::Clamp(static_cast<int32>(FMath::RoundToDouble(Scaled)), 1, MAX_int32 / 2);
}

const FWarRuneEntry* USkillSystemConfigDataAsset::FindRune(FName RuneID) const
{
	return WarRunes.FindByPredicate([RuneID](const FWarRuneEntry& R) { return R.RuneID == RuneID; });
}

int32 USkillSystemConfigDataAsset::GetExpRequiredForPointIndex(int32 PointIndex) const
{
	if (PointIndex < 0)
	{
		return 1;
	}
	if (ExpThresholdsPerPoint.Num() == 0)
	{
		return 500;
	}
	if (PointIndex < ExpThresholdsPerPoint.Num())
	{
		return FMath::Max(1, ExpThresholdsPerPoint[PointIndex]);
	}

	const int32 LastBase = FMath::Max(1, ExpThresholdsPerPoint.Last());
	const int32 ExtraSteps = PointIndex - (ExpThresholdsPerPoint.Num() - 1);
	const float Growth = FMath::Max(1.0f, OverflowGrowthMultiplier);
	const double Scaled = static_cast<double>(LastBase) * FMath::Pow(static_cast<double>(Growth), static_cast<double>(ExtraSteps));
	return FMath::Clamp(static_cast<int32>(FMath::RoundToDouble(Scaled)), 1, MAX_int32 / 2);
}

float USkillSystemConfigDataAsset::GetMasteryDamageMultiplier(int32 MasteryLevel) const
{
	return 1.0f + FMath::Max(0, MasteryLevel) * FMath::Max(0.0f, MasteryDamagePercentPerLevel) / 100.0f;
}

float USkillSystemConfigDataAsset::GetMasteryCooldownMultiplier(int32 MasteryLevel) const
{
	const float Reduce = FMath::Max(0, MasteryLevel) * FMath::Max(0.0f, MasteryCooldownPercentPerLevel) / 100.0f;
	return FMath::Clamp(1.0f - Reduce, 0.4f, 1.0f);
}

const FSkillSlotCatalog* USkillSystemConfigDataAsset::FindSlotCatalog(int32 SlotIndex) const
{
	return SlotCatalogs.IsValidIndex(SlotIndex) ? &SlotCatalogs[SlotIndex] : nullptr;
}

const FSkillUnlockEntry* USkillSystemConfigDataAsset::FindSkillEntry(int32 SkillID, int32* OutSlotIndex) const
{
	if (SkillID <= 0)
	{
		return nullptr;
	}
	for (int32 SlotIdx = 0; SlotIdx < SlotCatalogs.Num(); ++SlotIdx)
	{
		const FSkillSlotCatalog& Slot = SlotCatalogs[SlotIdx];
		for (const FSkillUnlockEntry& Entry : Slot.Skills)
		{
			if (Entry.SkillID == SkillID)
			{
				if (OutSlotIndex)
				{
					*OutSlotIndex = SlotIdx;
				}
				return &Entry;
			}
		}
	}
	return nullptr;
}
