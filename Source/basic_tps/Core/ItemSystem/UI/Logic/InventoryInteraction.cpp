#include "Logic/InventoryInteraction.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Equipment/EquipmentComponent.h"
#include "GameFramework/PlayerController.h"
#include "Inventory/InventoryGridComponent.h"
#include "Subsystem/ItemSystemUISubsystem.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Save/HeroSaveSubsystem.h"
#include "basic_tps/Core/Shop/ShopSubsystem.h"
#include "basic_tps/Core/World/StageFlow.h"

namespace InventoryInteractionInternal
{
	static void NotifyEquipBlocked(EEquipSlot ConflictSlot)
	{
		if (!GEngine) return;
		const TCHAR* Message = TEXT("背包空间不足，无法替换装备！");
		if (ConflictSlot == EEquipSlot::SubHand)
		{
			Message = TEXT("背包空间不足，无法卸下副手盾牌！");
		}
		else if (ConflictSlot == EEquipSlot::MainHand)
		{
			Message = TEXT("背包空间不足，无法卸下双手武器！");
		}
		GEngine->AddOnScreenDebugMessage(-1, 2.5f, FColor::Red, Message);
	}
}

void UInventoryInteraction::Initialize(UInventoryGridComponent* InBag, UEquipmentComponent* InEquipment)
{
	Bag = InBag;
	Equipment = InEquipment;
}

void UInventoryInteraction::SetCarried(const FItemInstance& Item, ECarrySource InSource, int32 InAnchor, EEquipSlot InSlot)
{
	Carried = Item;
	Source = InSource;
	SourceAnchor = InAnchor;
	SourceSlot = InSlot;
	OnCarryChanged.Broadcast();
}

void UInventoryInteraction::ClearCarried()
{
	Carried.Reset();
	Source = ECarrySource::None;
	SourceAnchor = -1;
	SourceSlot = EEquipSlot::None;
	OnCarryChanged.Broadcast();
}

bool UInventoryInteraction::PutIntoBag(const FItemInstance& Item, int32 PreferredAnchor, int32* OutPlacedAnchor)
{
	if (OutPlacedAnchor) *OutPlacedAnchor = -1;
	if (!Bag || !Item.IsValid()) return false;
	int32 Overlap = -1;
	if (PreferredAnchor >= 0 && Bag->QueryPlace(Item, PreferredAnchor, Overlap) == EInventoryPlacement::Empty)
	{
		FItemInstance Dummy;
		if (Bag->PlaceAt(Item, PreferredAnchor, Dummy))
		{
			if (OutPlacedAnchor) *OutPlacedAnchor = PreferredAnchor;
			return true;
		}
		return false;
	}
	const int32 PlacedAnchor = Bag->AddItem(Item);
	if (OutPlacedAnchor) *OutPlacedAnchor = PlacedAnchor;
	return PlacedAnchor >= 0;
}

EInventoryPlacement UInventoryInteraction::PreviewBagPlacement(int32 TargetAnchor, int32& OutOverlapAnchor) const
{
	OutOverlapAnchor = -1;
	return (Bag && IsCarrying()) ? Bag->QueryPlace(Carried, TargetAnchor, OutOverlapAnchor) : EInventoryPlacement::Blocked;
}

bool UInventoryInteraction::CanCarriedEquipTo(EEquipSlot Slot) const
{
	return Equipment && IsCarrying() && UEquipmentComponent::CanEquipToSlot(Equipment->GetEquipType(Carried), Slot);
}

void UInventoryInteraction::HandleBagLeftClick(int32 ClickedCell, int32 TargetAnchor)
{
	if (!Bag) return;
	if (!IsCarrying())
	{
		FItemInstance Item;
		int32 Anchor;
		if (Bag->PickUpAtCell(ClickedCell, Item, Anchor))
		{
			SetCarried(Item, ECarrySource::Bag, Anchor, EEquipSlot::None);
		}
		return;
	}

	FItemInstance Swapped;
	if (Bag->PlaceAt(Carried, TargetAnchor, Swapped))
	{
		if (Swapped.IsValid())
		{
			// 交换：手上换成被压住的那件，它的原位已被占用，取消时放到背包空位
			SetCarried(Swapped, ECarrySource::Bag, -1, EEquipSlot::None);
		}
		else
		{
			ClearCarried();
		}
	}
}

void UInventoryInteraction::HandleBagRightClick(int32 ClickedCell)
{
	if (!Bag || !Equipment || IsCarrying()) return;

	FItemInstance Item;
	int32 Anchor = -1;
	if (!Bag->FindItemAtCell(ClickedCell, Item, Anchor)) return;
	const EEquipSlot TargetSlot = Equipment->ResolveSlot(Item);
	if (TargetSlot == EEquipSlot::None)
	{
		// 消耗品右键使用：回城石（不回血、不刷新怪物，扣减 1 次，归零删除）
		const UShopSubsystem* Shop = UShopSubsystem::Get(Bag);
		if (!Shop || !Shop->IsHearthstoneItem(Item.BaseID)) return;

		APlayerController* PC = Cast<APlayerController>(Bag->GetOwner());
		if (!PC && Bag->GetWorld())
		{
			PC = Bag->GetWorld()->GetFirstPlayerController();
		}
		const AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
		if (!Hero || !Hero->IsAlive()) return;

		if (UStageFlowSubsystem::IsHeroNearCamp(Bag))
		{
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 2.5f, FColor(230, 195, 115), TEXT("已在营地附近，无需消耗回城石"));
			}
			return;
		}

		if (!UStageFlowSubsystem::ReturnToCampNoHeal(Bag))
		{
			return;
		}

		FItemInstance Consumed;
		int32 ConsumedAnchor = -1;
		if (Bag->PickUpAtCell(Anchor, Consumed, ConsumedAnchor))
		{
			Consumed.Count = FMath::Max(0, Consumed.Count - 1);
			if (Consumed.Count > 0)
			{
				FItemInstance DummySwapped;
				Bag->PlaceAt(Consumed, ConsumedAnchor, DummySwapped);
			}
		}
		SetHovered(FItemInstance());

		if (const UWorld* World = Bag->GetWorld())
		{
			if (UGameInstance* GI = World->GetGameInstance())
			{
				if (UHeroSaveSubsystem* SaveSub = GI->GetSubsystem<UHeroSaveSubsystem>())
				{
					SaveSub->SaveNow();
				}
			}
		}
		if (ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr)
		{
			if (UItemSystemUISubsystem* InvUI = LP->GetSubsystem<UItemSystemUISubsystem>())
			{
				InvUI->CloseInventory();
			}
		}
		return;
	}

	const EEquipSlot ConflictSlot = Equipment->GetConflictingSlot(Item, TargetSlot);
	Bag->PickUpAtCell(Anchor, Item, Anchor);

	FItemInstance ConflictItem;
	if (ConflictSlot != EEquipSlot::None)
	{
		Equipment->Unequip(ConflictSlot, ConflictItem);
	}

	FItemInstance Replaced;
	if (!Equipment->Equip(Item, TargetSlot, Replaced))
	{
		if (ConflictItem.IsValid())
		{
			FItemInstance Dummy;
			Equipment->Equip(ConflictItem, ConflictSlot, Dummy);
		}
		PutIntoBag(Item, Anchor);
		return;
	}

	int32 ReplacedAnchor = -1;
	bool bFitAll = true;
	if (Replaced.IsValid() && !PutIntoBag(Replaced, Anchor, &ReplacedAnchor))
	{
		bFitAll = false;
	}
	if (bFitAll && ConflictItem.IsValid() && !PutIntoBag(ConflictItem, -1))
	{
		bFitAll = false;
	}

	if (!bFitAll)
	{
		// 换下来的装备放不进背包：整体原子回滚（含互斥卸下的副手/双手武器）
		if (ReplacedAnchor >= 0)
		{
			FItemInstance RollbackItem;
			int32 RollbackAnchor = -1;
			Bag->PickUpAtCell(ReplacedAnchor, RollbackItem, RollbackAnchor);
		}
		FItemInstance Dummy;
		if (Replaced.IsValid())
		{
			Equipment->Equip(Replaced, TargetSlot, Dummy);
		}
		else
		{
			Equipment->Unequip(TargetSlot, Dummy);
		}
		if (ConflictItem.IsValid())
		{
			Equipment->Equip(ConflictItem, ConflictSlot, Dummy);
		}
		PutIntoBag(Item, Anchor);
		InventoryInteractionInternal::NotifyEquipBlocked(ConflictSlot);
	}
}

void UInventoryInteraction::HandleEquipLeftClick(EEquipSlot TargetSlot)
{
	if (!Equipment) return;
	if (!IsCarrying())
	{
		FItemInstance Item;
		if (Equipment->Unequip(TargetSlot, Item))
		{
			SetCarried(Item, ECarrySource::Equipment, -1, TargetSlot);
		}
		return;
	}

	if (!CanCarriedEquipTo(TargetSlot)) return;

	const EEquipSlot ConflictSlot = Equipment->GetConflictingSlot(Carried, TargetSlot);
	FItemInstance ConflictItem;
	if (ConflictSlot != EEquipSlot::None)
	{
		if (!Bag)
		{
			InventoryInteractionInternal::NotifyEquipBlocked(ConflictSlot);
			return;
		}
		const FItemInstance PendingConflict = Equipment->GetItem(ConflictSlot);
		if (PendingConflict.IsValid() && Bag->FindFirstFit(Bag->GetItemSize(PendingConflict)) < 0)
		{
			InventoryInteractionInternal::NotifyEquipBlocked(ConflictSlot);
			return;
		}
		Equipment->Unequip(ConflictSlot, ConflictItem);
	}

	FItemInstance Replaced;
	if (Equipment->Equip(Carried, TargetSlot, Replaced))
	{
		if (ConflictItem.IsValid() && !PutIntoBag(ConflictItem, -1))
		{
			// 兜底回滚：背包无法容纳互斥卸下的物品
			FItemInstance Dummy;
			if (Replaced.IsValid())
			{
				Equipment->Equip(Replaced, TargetSlot, Dummy);
			}
			else
			{
				Equipment->Unequip(TargetSlot, Dummy);
			}
			Equipment->Equip(ConflictItem, ConflictSlot, Dummy);
			InventoryInteractionInternal::NotifyEquipBlocked(ConflictSlot);
			return;
		}

		if (Replaced.IsValid())
		{
			SetCarried(Replaced, ECarrySource::Bag, -1, EEquipSlot::None);
		}
		else
		{
			ClearCarried();
		}
	}
	else if (ConflictItem.IsValid())
	{
		FItemInstance Dummy;
		Equipment->Equip(ConflictItem, ConflictSlot, Dummy);
	}
}

void UInventoryInteraction::HandleEquipRightClick(EEquipSlot Slot)
{
	if (!Equipment || !Bag || IsCarrying()) return;
	FItemInstance Item;
	if (!Equipment->Unequip(Slot, Item)) return;
	if (Bag->AddItem(Item) < 0)
	{
		FItemInstance Dummy;
		Equipment->Equip(Item, Slot, Dummy); // 背包满，放回
	}
}

FItemInstance UInventoryInteraction::TakeCarried()
{
	const FItemInstance Item = Carried;
	if (IsCarrying())
	{
		ClearCarried();
	}
	return Item;
}

void UInventoryInteraction::CancelCarry()
{
	if (!IsCarrying()) return;

	bool bReturned = false;
	if (Source == ECarrySource::Equipment && Equipment
		&& !Equipment->GetItem(SourceSlot).IsValid()
		&& Equipment->GetConflictingSlot(Carried, SourceSlot) == EEquipSlot::None)
	{
		FItemInstance Dummy;
		bReturned = Equipment->Equip(Carried, SourceSlot, Dummy);
	}
	if (!bReturned)
	{
		bReturned = PutIntoBag(Carried, Source == ECarrySource::Bag ? SourceAnchor : -1);
	}
	if (bReturned)
	{
		ClearCarried();
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("ItemSystem: 背包已满，手上的物品无法放回"));
	}
}

void UInventoryInteraction::SetHovered(const FItemInstance& Item)
{
	if (Item.InstanceId == Hovered.InstanceId) return;
	Hovered = Item;
	OnHoveredChanged.Broadcast(Hovered);
}
