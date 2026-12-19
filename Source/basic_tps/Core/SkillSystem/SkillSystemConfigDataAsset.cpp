#include "SkillSystemConfigDataAsset.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"

const FEquipmentPassive* USkillSystemConfigDataAsset::FindEquipmentPassive(FName ID) const
{
	return EquipmentPassives.FindByPredicate([ID](const FEquipmentPassive& Entry) { return Entry.ID == ID; });
}

namespace
{
	bool IsEligiblePassive(const FEquipmentPassive& Entry, EEquipSlot ItemSlot, bool bSuperior)
	{
		if (Entry.ID.IsNone() || !Entry.SkillClass || Entry.bSuperior != bSuperior || !Entry.Slots.Contains(ItemSlot)) return false;
		switch (ItemSlot)
		{
		case EEquipSlot::MainHand: return Entry.Trigger == EEquipmentTrigger::WeaponAttack || Entry.Trigger == EEquipmentTrigger::Hit;
		case EEquipSlot::SubHand: return Entry.Trigger == EEquipmentTrigger::ShieldAttack;
		case EEquipSlot::Body: return Entry.Trigger == EEquipmentTrigger::TakeHit;
		case EEquipSlot::Feet: return Entry.Trigger == EEquipmentTrigger::Jump;
		default: return false;
		}
	}
}

const FEquipmentPassive* USkillSystemConfigDataAsset::GetPassiveForSlot(EEquipSlot ItemSlot, const FItemInstance& Item) const
{
	if (Item.Quality < static_cast<int32>(EItemQuality::Magic) || Item.PassiveIDs.IsEmpty()) return nullptr;
	const FEquipmentPassive* Entry = FindEquipmentPassive(Item.PassiveIDs[0]);
	return Entry && IsEligiblePassive(*Entry, ItemSlot, Item.Quality >= static_cast<int32>(EItemQuality::Unique)) ? Entry : nullptr;
}

void USkillSystemConfigDataAsset::RollEquipmentPassives(EEquipSlot ItemSlot, FItemInstance& Item, FRandomStream& Rng) const
{
	Item.PassiveIDs.Reset();
	const bool bJewelry = MakeArrayView(JewelrySlots).Contains(ItemSlot);
	if (Item.Quality < static_cast<int32>(EItemQuality::Magic)) return;
	if (Item.Quality == static_cast<int32>(EItemQuality::Magic) && Rng.FRand() >= (bJewelry ? 0.40f : 0.35f)) return;

	FName Selected;
	if (bJewelry)
	{
		float TotalWeight = 0.f;
		TArray<const FWarRuneEntry*, TInlineAllocator<16>> Candidates;
		for (const FWarRuneEntry& Rune : GeneralWarRunes)
		{
			if (!Rune.IsGeneralWarRune() || Rune.RuneID.IsNone() || Rune.Weight <= 0.f) continue;
			Candidates.Add(&Rune);
			TotalWeight += Rune.Weight;
		}
		if (Candidates.IsEmpty()) return;
		float Ticket = Rng.FRand() * TotalWeight;
		for (const FWarRuneEntry* Candidate : Candidates)
		{
			Selected = Candidate->RuneID;
			Ticket -= Candidate->Weight;
			if (Ticket < 0.f) break;
		}
	}
	else
	{
		int32 Count = 0;
		for (const FEquipmentPassive& Entry : EquipmentPassives)
		{
			if (!IsEligiblePassive(Entry, ItemSlot, Item.Quality >= static_cast<int32>(EItemQuality::Unique))) continue;
			++Count;
			if (Rng.RandRange(1, Count) == 1) Selected = Entry.ID;
		}
	}
	if (!Selected.IsNone()) Item.PassiveIDs.Add(Selected);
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
		Slot.bFieldCooldownRecovery = true;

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
		Slot.bFieldCooldownRecovery = true;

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
