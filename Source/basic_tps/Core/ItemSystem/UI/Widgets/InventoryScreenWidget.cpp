#include "Widgets/InventoryScreenWidget.h"

#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Data/ItemDatabaseSubsystem.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Inventory/InventoryGridComponent.h"
#include "Logic/InventoryInteraction.h"
#include "Widgets/BagPanelWidget.h"
#include "Widgets/CharacterStatsPanelWidget.h"
#include "Widgets/EquipPanelWidget.h"
#include "Widgets/InventoryGridWidget.h"
#include "Widgets/ItemIconWidget.h"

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
	ApplyCenterClearVignette();
	Apply();
}

void UInventoryScreenWidget::ApplyCenterClearVignette()
{
	UImage* Vignette = Cast<UImage>(GetWidgetFromName(TEXT("Vignette")));
	if (!Vignette) return;

	constexpr int32 N = 256;
	// 屏幕中心约 70% 宽高完全透明，只在四边淡入暗角。左右面板自己有底，不受影响。
	constexpr float ClearUntil = 0.70f;
	constexpr float FadeEnd = 1.05f;
	constexpr float EdgeAlpha = 200.f;

	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(N * N);
	for (int32 Y = 0; Y < N; ++Y)
	{
		const float Ny = (static_cast<float>(Y) + 0.5f) / static_cast<float>(N) * 2.f - 1.f;
		for (int32 X = 0; X < N; ++X)
		{
			const float Nx = (static_cast<float>(X) + 0.5f) / static_cast<float>(N) * 2.f - 1.f;
			const float D = FMath::Max(FMath::Abs(Nx), FMath::Abs(Ny));
			const float T = FMath::SmoothStep(ClearUntil, FadeEnd, D);
			const uint8 A = static_cast<uint8>(FMath::RoundToInt(T * EdgeAlpha));
			Pixels[Y * N + X] = FColor(0, 0, 0, A);
		}
	}

	const TConstArrayView64<uint8> Bytes(
		reinterpret_cast<const uint8*>(Pixels.GetData()),
		static_cast<int64>(Pixels.Num()) * sizeof(FColor));
	CenterClearVignette = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8, TEXT("InventoryCenterClearVignette"), Bytes);
	if (!CenterClearVignette) return;

	CenterClearVignette->SRGB = true;
	CenterClearVignette->Filter = TF_Bilinear;
	CenterClearVignette->AddressX = TA_Clamp;
	CenterClearVignette->AddressY = TA_Clamp;
	CenterClearVignette->NeverStream = true;

	FSlateBrush Brush = Vignette->GetBrush();
	Brush.SetResourceObject(CenterClearVignette);
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.Tiling = ESlateBrushTileType::NoTile;
	Brush.ImageSize = FVector2D(N, N);
	Vignette->SetBrush(Brush);
	Vignette->SetColorAndOpacity(FLinearColor::White);
}

void UInventoryScreenWidget::NativeDestruct()
{
	if (Interaction)
	{
		Interaction->CancelCarry();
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
	if (!ItemInfoText) return;
	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(this);
	const FItemBaseRow* Row = (DB && Item.IsValid()) ? DB->Find(Item.BaseID) : nullptr;
	if (!Row)
	{
		ItemInfoText->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.85f, 0.85f, 1.f)));
		ItemInfoText->SetText(FText::FromString(TEXT("左键：拿起 / 放下 / 交换    右键：快速穿戴 / 卸下    F：拾取地面掉落    I / Esc：关闭")));
		return;
	}

	ItemInfoText->SetColorAndOpacity(FSlateColor(UItemDatabaseSubsystem::GetQualityColor(Item.Quality)));
	ItemInfoText->SetText(FText::FromString(DB->FormatItemTooltip(Item)));
}

void UInventoryScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!CarryIcon || !Interaction || !Interaction->IsCarrying() || !FSlateApplication::IsInitialized()) return;

	// 跟随鼠标，物品中心对准指针
	if (UCanvasPanelSlot* CS = Cast<UCanvasPanelSlot>(CarryIcon->Slot))
	{
		const FVector2D Local = MyGeometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos());
		CS->SetPosition(Local - CS->GetSize() * 0.5f);
	}
}

FReply UInventoryScreenWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// 吞掉面板外的点击，不让它传到游戏（攻击等）
	return FReply::Handled();
}
