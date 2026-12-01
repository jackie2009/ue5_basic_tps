#include "Stats/EquipmentStatsLibrary.h"

#include "Data/ItemDatabaseSubsystem.h"
#include "Equipment/EquipmentComponent.h"

namespace EquipmentStatsInternal
{
	/** 只作用于所在装备的百分比属性，不累加到全局属性里 */
	static bool IsLocalPercentAttr(int32 AttrID)
	{
		return AttrID == static_cast<int32>(EItemAffixAttr::WeaponDamagePercent)
			|| AttrID == static_cast<int32>(EItemAffixAttr::DefencePercent)
			|| AttrID == static_cast<int32>(EItemAffixAttr::BlockPercent);
	}
}

EEquipSlot UEquipmentStatsLibrary::FindActiveWeaponSlot(const UEquipmentComponent* Equipment)
{
	return (Equipment && Equipment->GetItem(EEquipSlot::MainHand).IsValid()) ? EEquipSlot::MainHand : EEquipSlot::None;
}

FEquipmentStatSummary UEquipmentStatsLibrary::Summarize(const UEquipmentComponent* Equipment)
{
	using namespace EquipmentStatsInternal;

	FEquipmentStatSummary S;
	const UItemDatabaseSubsystem* DB = Equipment ? UItemDatabaseSubsystem::Get(Equipment) : nullptr;
	if (!DB) return S;

	S.ActiveWeaponSlot = FindActiveWeaponSlot(Equipment);

	auto Add = [&S](int32 AttrID, int32 Value)
	{
		if (S.Attributes.IsValidIndex(AttrID))
		{
			S.Attributes[AttrID] += Value;
		}
	};

	const TArray<FItemInstance>& Slots = Equipment->GetAllSlots();
	for (int32 SlotIndex = 0; SlotIndex < Slots.Num(); ++SlotIndex)
	{
		const FItemInstance& Item = Slots[SlotIndex];
		const FItemBaseRow* Row = Item.IsValid() ? DB->Find(Item.BaseID) : nullptr;
		if (!Row) continue;

		// 1. 随机词缀与固定额外属性（Key = EquipType * 1000 + AttrID）
		for (const TPair<int32, int32>& Pair : Item.DynamicAttributes)
		{
			const int32 AttrID = Pair.Key % 1000;
			if (!IsLocalPercentAttr(AttrID))
			{
				Add(AttrID, Pair.Value);
			}
		}

		// 2. 底材防御 ×（1 + 防御强化%）
		if (Row->Ac != 0)
		{
			const int32 DefPct = Item.GetDynamicAttr(Row->EquipType, static_cast<int32>(EItemAffixAttr::DefencePercent));
			Add(static_cast<int32>(EItemAffixAttr::Defence), FMath::RoundToInt(Row->Ac * (1.0f + DefPct / 100.0f)));
		}

		// 3. 底材格挡 ×（1 + 格挡强化%）
		if (Row->Block != 0)
		{
			const int32 BlockPct = Item.GetDynamicAttr(Row->EquipType, static_cast<int32>(EItemAffixAttr::BlockPercent));
			Add(static_cast<int32>(EItemAffixAttr::Block), FMath::RoundToInt(Row->Block * (1.0f + BlockPct / 100.0f)));
		}

		// 4. 底材攻击：武器 → 武器伤害（乘武器伤害强化%）；其他部位 → 攻击力
		if (Row->IsWeapon())
		{
			const int32 WeaponPct = Item.GetDynamicAttr(Row->EquipType, static_cast<int32>(EItemAffixAttr::WeaponDamagePercent));
			const float Scale = 1.0f + WeaponPct / 100.0f;
			S.WeaponDamageMin = FMath::RoundToInt(Row->Dc * Scale);
			S.WeaponDamageMax = FMath::Max(S.WeaponDamageMin, FMath::RoundToInt(Row->Dc2 * Scale));
			S.WeaponPhysType = Row->PhysType;
		}
		else if (Row->Dc != 0 || Row->Dc2 != 0)
		{
			Add(static_cast<int32>(EItemAffixAttr::AttackLow), Row->Dc);
			Add(static_cast<int32>(EItemAffixAttr::AttackHigh), Row->Dc2);
		}
	}
	return S;
}
