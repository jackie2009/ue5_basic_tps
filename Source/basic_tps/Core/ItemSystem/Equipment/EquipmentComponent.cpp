#include "Equipment/EquipmentComponent.h"

#include "Data/ItemDatabaseSubsystem.h"
#include "GameFramework/Controller.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillSystemConfigDataAsset.h"

UEquipmentComponent::UEquipmentComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Slots.SetNum(static_cast<int32>(EEquipSlot::MAX));
}

bool UEquipmentComponent::CanEquipToSlot(int32 EquipType, EEquipSlot Slot)
{
	if (EquipType <= 0 || Slot == EEquipSlot::None || Slot == EEquipSlot::MAX) return false;
	if (EquipType == static_cast<int32>(EEquipSlot::Finger1))
	{
		return Slot == EEquipSlot::Finger1 || Slot == EEquipSlot::Finger2;
	}
	return EquipType == static_cast<int32>(Slot);
}

int32 UEquipmentComponent::GetEquipType(const FItemInstance& Item) const
{
	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(this);
	const FItemBaseRow* Row = DB ? DB->Find(Item.BaseID) : nullptr;
	return Row ? Row->EquipType : 0;
}

bool UEquipmentComponent::IsTwoHandedItem(const FItemInstance& Item) const
{
	if (!Item.IsValid()) return false;
	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(this);
	const FItemBaseRow* Row = DB ? DB->Find(Item.BaseID) : nullptr;
	return Row && Row->IsTwoHandedWeapon();
}

bool UEquipmentComponent::IsMainHandTwoHanded() const
{
	return IsTwoHandedItem(GetItem(EEquipSlot::MainHand));
}

EEquipSlot UEquipmentComponent::GetConflictingSlot(const FItemInstance& Item, EEquipSlot TargetSlot) const
{
	if (!Item.IsValid()) return EEquipSlot::None;
	if (TargetSlot == EEquipSlot::MainHand && IsTwoHandedItem(Item) && GetItem(EEquipSlot::SubHand).IsValid())
	{
		return EEquipSlot::SubHand;
	}
	if (TargetSlot == EEquipSlot::SubHand && IsMainHandTwoHanded())
	{
		return EEquipSlot::MainHand;
	}
	return EEquipSlot::None;
}

EEquipSlot UEquipmentComponent::ResolveSlot(const FItemInstance& Item) const
{
	const int32 Type = GetEquipType(Item);
	if (Type <= 0 || Type >= static_cast<int32>(EEquipSlot::MAX)) return EEquipSlot::None;
	if (Type == static_cast<int32>(EEquipSlot::Finger1))
	{
		if (!GetItem(EEquipSlot::Finger1).IsValid()) return EEquipSlot::Finger1;
		if (!GetItem(EEquipSlot::Finger2).IsValid()) return EEquipSlot::Finger2;
		return EEquipSlot::Finger1;
	}
	return static_cast<EEquipSlot>(Type);
}

bool UEquipmentComponent::Equip(const FItemInstance& Item, EEquipSlot Slot, FItemInstance& OutReplaced)
{
	OutReplaced.Reset();
	if (!Item.IsValid() || !CanEquipToSlot(GetEquipType(Item), Slot)) return false;
	const int32 Index = static_cast<int32>(Slot);
	OutReplaced = Slots[Index];
	Slots[Index] = Item;
	OnEquipmentChanged.Broadcast();
	return true;
}

bool UEquipmentComponent::Unequip(EEquipSlot Slot, FItemInstance& OutItem)
{
	OutItem.Reset();
	const int32 Index = static_cast<int32>(Slot);
	if (!Slots.IsValidIndex(Index) || !Slots[Index].IsValid()) return false;
	OutItem = Slots[Index];
	Slots[Index].Reset();
	OnEquipmentChanged.Broadcast();
	return true;
}

FItemInstance UEquipmentComponent::GetItem(EEquipSlot Slot) const
{
	const int32 Index = static_cast<int32>(Slot);
	return Slots.IsValidIndex(Index) ? Slots[Index] : FItemInstance();
}

void UEquipmentComponent::MarkHitSourceUsed(const UObject* Source)
{
	if (!Source) return;
	UsedHitSources.RemoveAll([](const TWeakObjectPtr<const UObject>& Entry) { return !Entry.IsValid(); });
	constexpr int32 MaxTrackedSources = 32;
	if (UsedHitSources.Num() >= MaxTrackedSources)
	{
		UsedHitSources.RemoveAt(0);
	}
	UsedHitSources.Add(Source);
}

bool UEquipmentComponent::IsHitSourceUsed(const UObject* Source) const
{
	if (!Source) return false;
	for (const TWeakObjectPtr<const UObject>& Entry : UsedHitSources)
	{
		if (Entry.Get() == Source) return true;
	}
	return false;
}

void UEquipmentComponent::NotifyCastStarted(AHeroCharacter* Hero, const UObject* Source)
{
	if (!Source || !IsValid(Hero) || !Hero->GetController()) return;
	if (UEquipmentComponent* Gear = Hero->GetController()->FindComponentByClass<UEquipmentComponent>())
	{
		Gear->UsedHitSources.RemoveAll([Source](const TWeakObjectPtr<const UObject>& Entry) { return !Entry.IsValid() || Entry.Get() == Source; });
	}
}

void UEquipmentComponent::TriggerPassives(AHeroCharacter* Hero, EEquipmentTrigger Event, ACombatCharacter* Other, const UObject* HitSource, bool bGuaranteed)
{
	if (!IsValid(Hero) || !Hero->IsAlive() || !Hero->GetController() || !Hero->GetWorld()) return;
	UEquipmentComponent* Gear = Hero->GetController()->FindComponentByClass<UEquipmentComponent>();
	if (!Gear) return;
	if (Event == EEquipmentTrigger::WeaponAttack && !Gear->Slots[static_cast<int32>(EEquipSlot::MainHand)].IsValid()) return;
	if (Event == EEquipmentTrigger::Block && !Gear->Slots[static_cast<int32>(EEquipSlot::SubHand)].IsValid()) return;
	if (Event == EEquipmentTrigger::Hit && HitSource)
	{
		// 同一次出招只判定一次“命中目标”
		if (Gear->IsHitSourceUsed(HitSource)) return;
		Gear->MarkHitSourceUsed(HitSource);
	}

	const USkillProgressionSubsystem* Sub = USkillProgressionSubsystem::GetForActor(Hero);
	const USkillSystemConfigDataAsset* Config = Sub ? Sub->GetConfig() : nullptr;
	if (!Config) return;
	const double Now = Hero->GetWorld()->GetTimeSeconds();
	TArray<TSubclassOf<USkillLogicBase>, TInlineAllocator<4>> Pending;
	const float ChanceScale = 1.f + Sub->EquippedBonus(TEXT("ProcChancePercent")) / 100.f;
	const float CooldownScale = FMath::Max(0.f, 1.f - Sub->EquippedBonus(TEXT("ProcCooldownReduction")) / 100.f);
	for (const EEquipSlot ItemSlot : {EEquipSlot::MainHand, EEquipSlot::SubHand, EEquipSlot::Body, EEquipSlot::Feet})
	{
		const auto& Item = Gear->Slots[static_cast<int32>(ItemSlot)];
		const auto* Entry = Item.IsValid() ? Config->GetPassiveForSlot(ItemSlot, Item) : nullptr;
		if (!Entry || Entry->Trigger != Event || Entry->SkillClass->HasAnyClassFlags(CLASS_Abstract)) continue;
		if (Gear->PassiveReadyTimes.FindRef(Entry->ID) > Now) continue;
		if (!bGuaranteed && FMath::FRand() * 100.f >= Entry->Chance * ChanceScale) continue;
		Gear->PassiveReadyTimes.Add(Entry->ID, Now + Entry->Cooldown * CooldownScale);
		Pending.Add(Entry->SkillClass);
	}

	// 独立上下文只接收自身标签的战纹，保留主动技能的施放状态。
	for (TSubclassOf<USkillLogicBase> SkillClass : Pending)
	{
		USkillLogicBase* Logic = NewObject<USkillLogicBase>(Hero, SkillClass);
		// 被动自己打出的伤害不再触发“命中目标”被动
		Gear->MarkHitSourceUsed(Logic);
		Logic->bEquipmentCast = true;
		Sub->ApplyCastRunes(*Logic);
		FEffectContext Context{};
		Context.Instigator = Hero;
		Context.TargetActor = IsValid(Other) ? Other : nullptr;
		Context.SkillLogic = Logic;
		Logic->Init(Hero, Hero->SkillComp, Context);
		Logic->ExecuteOnStart();
	}
}
