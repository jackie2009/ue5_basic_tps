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

	if (MakeArrayView(JewelrySlots).Contains(ItemSlot))
	{
		// 首饰战纹池 = 技能符文（符文强化） + 首饰通用战纹，按权重无放回抽取，同件不重复。
		TArray<const FWarRuneEntry*> Pool;
		Pool.Reserve(SkillRunes.Num() + GeneralWarRunes.Num());
		for (const FWarRuneEntry& Rune : SkillRunes)
		{
			if (!Rune.RuneID.IsNone() && Rune.Weight > 0.f) Pool.Add(&Rune);
		}
		for (const FWarRuneEntry& Rune : GeneralWarRunes)
		{
			if (!Rune.RuneID.IsNone() && Rune.Weight > 0.f) Pool.Add(&Rune);
		}

		const int32 Count = FMath::Min(Item.Quality, static_cast<int32>(EItemQuality::Unique));
		for (int32 PickIndex = 0; PickIndex < Count; ++PickIndex)
		{
			float TotalWeight = 0.f;
			const FWarRuneEntry* Selected = nullptr;
			for (const FWarRuneEntry* Rune : Pool)
			{
				if (Item.PassiveIDs.Contains(Rune->RuneID)) continue;
				TotalWeight += Rune->Weight;
				if (Rng.FRand() * TotalWeight < Rune->Weight) Selected = Rune;
			}
			if (!Selected) break;
			Item.PassiveIDs.Add(Selected->RuneID);
		}
		return;
	}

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

	// 槽位 0（右键：重击）
	{
		FSkillSlotCatalog& Slot = SlotCatalogs.AddDefaulted_GetRef();
		Slot.KeyCapLabel = FText::FromString(TEXT("右键"));
		Slot.SlotTitle = FText::FromString(TEXT("重击"));

		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100004;
			E.DisplayNameOverride = FText::FromString(TEXT("重击"));
			E.Tier = 1;
			E.UnlockLevel = 1;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100011;
			E.DisplayNameOverride = FText::FromString(TEXT("旋风斩"));
			E.Tier = 2;
			E.UnlockLevel = 4;
		}
	}

	// 槽位 1（Q：突袭）
	{
		FSkillSlotCatalog& Slot = SlotCatalogs.AddDefaulted_GetRef();
		Slot.KeyCapLabel = FText::FromString(TEXT("Q"));
		Slot.SlotTitle = FText::FromString(TEXT("突袭"));

		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100001;
			E.DisplayNameOverride = FText::FromString(TEXT("盾牌冲锋"));
			E.Tier = 1;
			E.UnlockLevel = 1;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100010;
			E.DisplayNameOverride = FText::FromString(TEXT("跳斩"));
			E.Tier = 2;
			E.UnlockLevel = 3;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 200010;
			E.DisplayNameOverride = FText::FromString(TEXT("盾牌投掷"));
			E.Tier = 3;
			E.UnlockLevel = 6;
		}
	}

	// 槽位 2（E：律令）
	{
		FSkillSlotCatalog& Slot = SlotCatalogs.AddDefaulted_GetRef();
		Slot.KeyCapLabel = FText::FromString(TEXT("E"));
		Slot.SlotTitle = FText::FromString(TEXT("律令"));

		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100012;
			E.DisplayNameOverride = FText::FromString(TEXT("惩戒律令"));
			E.Tier = 1;
			E.UnlockLevel = 2;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100014;
			E.DisplayNameOverride = FText::FromString(TEXT("裁决律令"));
			E.Tier = 2;
			E.UnlockLevel = 7;
		}
	}

	// 槽位 3（R：终极技）
	{
		FSkillSlotCatalog& Slot = SlotCatalogs.AddDefaulted_GetRef();
		Slot.KeyCapLabel = FText::FromString(TEXT("R"));
		Slot.SlotTitle = FText::FromString(TEXT("终极技"));

		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100013;
			E.DisplayNameOverride = FText::FromString(TEXT("神圣护盾"));
			E.Tier = 1;
			E.UnlockLevel = 5;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100015;
			E.DisplayNameOverride = FText::FromString(TEXT("风暴战旗"));
			E.Tier = 2;
			E.UnlockLevel = 8;
		}
		{
			FSkillUnlockEntry& E = Slot.Skills.AddDefaulted_GetRef();
			E.SkillID = 100016;
			E.DisplayNameOverride = FText::FromString(TEXT("祝福战旗"));
			E.Tier = 3;
			E.UnlockLevel = 9;
		}
	}
}

const FWarRuneEntry* USkillSystemConfigDataAsset::FindRune(FName RuneID) const
{
	if (const FWarRuneEntry* Found = FindSkillRune(RuneID))
	{
		return Found;
	}
	return FindGeneralWarRune(RuneID);
}

const FWarRuneEntry* USkillSystemConfigDataAsset::FindSkillRune(FName RuneID) const
{
	return SkillRunes.FindByPredicate([RuneID](const FWarRuneEntry& R) { return R.RuneID == RuneID; });
}

const FWarRuneEntry* USkillSystemConfigDataAsset::FindGeneralWarRune(FName RuneID) const
{
	return GeneralWarRunes.FindByPredicate([RuneID](const FWarRuneEntry& R) { return R.RuneID == RuneID; });
}

void USkillSystemConfigDataAsset::GetSkillRunesForSkill(int32 SkillID, TArray<const FWarRuneEntry*>& OutRunes) const
{
	OutRunes.Reset();
	if (SkillID <= 0)
	{
		return;
	}
	for (const FWarRuneEntry& Rune : SkillRunes)
	{
		if (Rune.SkillID == SkillID && !Rune.RuneID.IsNone())
		{
			OutRunes.Add(&Rune);
		}
	}
	OutRunes.Sort([](const FWarRuneEntry& A, const FWarRuneEntry& B)
	{
		if (A.UnlockLevel != B.UnlockLevel) return A.UnlockLevel < B.UnlockLevel;
		return A.RuneID.LexicalLess(B.RuneID);
	});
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
