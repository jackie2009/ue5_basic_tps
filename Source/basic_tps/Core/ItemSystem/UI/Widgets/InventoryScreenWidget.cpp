#include "Widgets/InventoryScreenWidget.h"

#include "Components/Border.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Data/ItemDatabaseSubsystem.h"
#include "Framework/Application/SlateApplication.h"
#include "Inventory/InventoryGridComponent.h"
#include "Logic/InventoryInteraction.h"
#include "Widgets/BagPanelWidget.h"
#include "Widgets/CharacterStatsPanelWidget.h"
#include "Widgets/EquipPanelWidget.h"
#include "Widgets/InventoryGridWidget.h"
#include "Widgets/ItemIconWidget.h"
#include "basic_tps/Core/Loot/LootPickupActor.h"
#include "basic_tps/Core/Loot/LootWorldSubsystem.h"

namespace InventoryTooltipStyle
{
	void SetLine(UTextBlock* Field, const FString& Value)
	{
		if (!Field) return;
		Field->SetText(FText::FromString(Value));
		Field->SetVisibility(Value.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	constexpr float CursorOffset = 20.f;
	constexpr float ScreenEdge = 8.f;
	const TCHAR* HintText = TEXT("左键   拿取或交换          右键   穿戴或卸下          携带物品点击面板外   丢弃          F / 点击地面名称   拾取          Esc   返回");
}

void UInventoryScreenWidget::Setup(UInventoryGridComponent* InBag, UEquipmentComponent* InEquipment)
{
	Bag = InBag;
	Equipment = InEquipment;
	if (!Interaction)
	{
		Interaction = NewObject<UInventoryInteraction>(this);
		Interaction->OnCarryChanged.AddUObject(this, &UInventoryScreenWidget::HandleCarryChanged);
		Interaction->OnHoveredChanged.AddUObject(this, &UInventoryScreenWidget::HandleHoveredChanged);
	}
	Interaction->Initialize(Bag, Equipment);
	Apply();
}

void UInventoryScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Visible); // 遮住游戏画面的点击，避免误触发攻击
	if (ItemInfoText) ItemInfoText->SetText(FText::FromString(GetHintText()));
	Apply();
}

FString UInventoryScreenWidget::GetHintText() const
{
	return InventoryTooltipStyle::HintText;
}

void UInventoryScreenWidget::UpdateTooltipPosition(const FGeometry& MyGeometry)
{
	using namespace InventoryTooltipStyle;
	if (!ItemInfoBackground) return;
	const bool bShow = bTooltipHasItem && !(Interaction && Interaction->IsCarrying()) && FSlateApplication::IsInitialized();
	ItemInfoBackground->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	UCanvasPanelSlot* CS = Cast<UCanvasPanelSlot>(ItemInfoBackground->Slot);
	if (!bShow || !CS) return;

	// 默认放在鼠标右下；右边放不下翻到左边，下边放不下往上推
	const FVector2D CursorPos = MyGeometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos());
	const FVector2D Screen = MyGeometry.GetLocalSize();
	const FVector2D Size = ItemInfoBackground->GetDesiredSize();
	FVector2D Pos = CursorPos + FVector2D(CursorOffset, CursorOffset);
	if (Pos.X + Size.X > Screen.X - ScreenEdge)
	{
		Pos.X = CursorPos.X - CursorOffset - Size.X;
	}
	if (Pos.Y + Size.Y > Screen.Y - ScreenEdge)
	{
		Pos.Y = Screen.Y - ScreenEdge - Size.Y;
	}
	Pos.X = FMath::Max(ScreenEdge, Pos.X);
	Pos.Y = FMath::Max(ScreenEdge, Pos.Y);
	CS->SetPosition(Pos);
}

void UInventoryScreenWidget::NativeDestruct()
{
	ClearGroundLootHover(false);
	if (Interaction)
	{
		Interaction->CancelCarry();
		// 背包满放不回去时，掉到地上，不会凭空消失
		if (Interaction->IsCarrying())
		{
			DropCarriedToGround();
		}
	}
	Super::NativeDestruct();
}

void UInventoryScreenWidget::Apply()
{
	if (!Interaction) return;
	if (EquipPanel) EquipPanel->Setup(Equipment, Interaction);
	if (BagPanel) BagPanel->Setup(Bag, Interaction);
	if (StatsPanel) StatsPanel->Setup(Equipment);
	HandleCarryChanged();
	HandleHoveredChanged(Interaction->GetHovered());
}

float UInventoryScreenWidget::GetCellSize() const
{
	return (BagPanel && BagPanel->Grid) ? BagPanel->Grid->CellSize : 48.f;
}

void UInventoryScreenWidget::HandleCarryChanged()
{
	if (!CarryIcon || !Interaction) return;
	const bool bCarrying = Interaction->IsCarrying();
	CarryIcon->SetItem(Interaction->GetCarried());
	CarryIcon->SetVisibility(bCarrying ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (bCarrying && Bag)
	{
		const FIntPoint Size = Bag->GetItemSize(Interaction->GetCarried());
		if (UCanvasPanelSlot* CS = Cast<UCanvasPanelSlot>(CarryIcon->Slot))
		{
			CS->SetSize(FVector2D(Size.X, Size.Y) * GetCellSize());
		}
	}
}

void UInventoryScreenWidget::HandleHoveredChanged(const FItemInstance& Item)
{
	using namespace InventoryTooltipStyle;
	bTooltipHasItem = false;
	SetLine(TipPrice, FString());
	SetLine(TipTradeNote, FString());

	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(this);
	FItemTooltipData Data;
	if (!DB || !Item.IsValid() || !DB->BuildItemTooltip(Item, Data))
	{
		return;
	}

	SetLine(TipItemName, Data.Name);
	if (TipItemName) TipItemName->SetColorAndOpacity(FSlateColor(Data.NameColor));
	SetLine(TipItemType, Data.Subtitle);
	SetLine(TipBaseStats, FString::Join(Data.BaseLines, TEXT("\n")));
	SetLine(TipAffixes, FString::Join(Data.AffixLines, TEXT("\n")));
	SetLine(TipDescription, Data.Desc);
	bTooltipHasItem = true;
}

void UInventoryScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (FSlateApplication::IsInitialized())
	{
		UpdateGroundLootHover(FSlateApplication::Get().GetCursorPos());
	}
	UpdateTooltipPosition(MyGeometry);
	if (!CarryIcon || !Interaction || !Interaction->IsCarrying() || !FSlateApplication::IsInitialized()) return;

	// 跟随鼠标，物品中心对准指针
	if (UCanvasPanelSlot* CS = Cast<UCanvasPanelSlot>(CarryIcon->Slot))
	{
		const FVector2D Local = MyGeometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos());
		CS->SetPosition(Local - CS->GetSize() * 0.5f);
	}
}

bool UInventoryScreenWidget::IsOverPanel(const FVector2D& ScreenPos) const
{
	const UWidget* Panels[] = { EquipPanel, BagPanel, StatsPanel };
	for (const UWidget* Panel : Panels)
	{
		if (Panel && Panel->IsVisible() && Panel->GetCachedGeometry().IsUnderLocation(ScreenPos))
		{
			return true;
		}
	}
	return false;
}

bool UInventoryScreenWidget::DropCarriedToGround()
{
	if (!Interaction || !Interaction->IsCarrying()) return false;
	APawn* Pawn = GetOwningPlayerPawn();
	ULootWorldSubsystem* LootWorld = ULootWorldSubsystem::Get(this);
	if (!Pawn || !LootWorld) return false;
	const FItemInstance Item = Interaction->TakeCarried();
	if (!LootWorld->DropItemOnGround(Item, Pawn))
	{
		// 生成失败就放回背包，不能让东西凭空消失
		if (Interaction->GetBag() && Interaction->GetBag()->AddItem(Item) < 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("ItemSystem: 丢地上失败且背包已满，物品 %d 丢失"), Item.BaseID);
		}
		return false;
	}
	return true;
}

void UInventoryScreenWidget::ClearGroundLootHover(bool bClearTooltip)
{
	const bool bHadGroundHover = HoveredGroundPickup.IsValid();
	HoveredGroundPickup.Reset();
	if (ULootWorldSubsystem* LootWorld = ULootWorldSubsystem::Get(this))
	{
		if (LootWorld->GetHoveredPickup() != nullptr)
		{
			LootWorld->SetHoveredPickup(nullptr);
		}
	}
	ResetCursor();
	if (bClearTooltip && bHadGroundHover && !(Interaction && Interaction->GetHovered().IsValid()))
	{
		HandleHoveredChanged(FItemInstance());
	}
}

void UInventoryScreenWidget::UpdateGroundLootHover(const FVector2D& ScreenPos)
{
	if (IsOverPanel(ScreenPos) || (Interaction && Interaction->IsCarrying()))
	{
		ClearGroundLootHover(true);
		return;
	}

	ULootWorldSubsystem* LootWorld = ULootWorldSubsystem::Get(this);
	ALootPickupActor* Target = LootWorld ? LootWorld->FindPickupByLabelAt(ScreenPos) : nullptr;
	if (!Target)
	{
		ClearGroundLootHover(true);
		return;
	}

	if (HoveredGroundPickup.Get() != Target)
	{
		HoveredGroundPickup = Target;
		LootWorld->SetHoveredPickup(Target);
		const FLootDropResult& Result = Target->GetDropResult();
		HandleHoveredChanged((!Result.bIsGold && Result.Item.IsValid()) ? Result.Item : FItemInstance());
	}
	SetCursor(EMouseCursor::Hand);
}

FReply UInventoryScreenWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FVector2D ScreenPos = InMouseEvent.GetScreenSpacePosition();
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && !IsOverPanel(ScreenPos))
	{
		if (Interaction && Interaction->IsCarrying())
		{
			// 拿着物品点在面板外：丢到地上
			DropCarriedToGround();
		}
		else if (ULootWorldSubsystem* LootWorld = ULootWorldSubsystem::Get(this))
		{
			if (ALootPickupActor* Pickup = LootWorld->FindPickupByLabelAt(ScreenPos))
			{
				if (APawn* Pawn = GetOwningPlayerPawn())
				{
					Pickup->TryPickupBy(Pawn);
				}
				UpdateGroundLootHover(ScreenPos);
			}
		}
	}
	// 吞掉面板外的点击，不让它传到游戏（攻击等）
	return FReply::Handled();
}
