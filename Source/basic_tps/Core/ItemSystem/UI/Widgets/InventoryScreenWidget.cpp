#include "Widgets/InventoryScreenWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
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
#include "basic_tps/Core/Loot/LootWorldSubsystem.h"

namespace InventoryTooltipStyle
{
	const FLinearColor Subtitle(0.55f, 0.50f, 0.42f, 1.f);
	const FLinearColor BaseStat(0.90f, 0.88f, 0.82f, 1.f);
	const FLinearColor Affix(0.45f, 0.55f, 1.0f, 1.f);    // 暗黑2 魔法蓝
	const FLinearColor Desc(0.85f, 0.70f, 0.35f, 1.f);
	const FLinearColor Hint(0.62f, 0.60f, 0.55f, 1.f);
	constexpr float CursorOffset = 20.f;
	constexpr float ScreenEdge = 8.f;
	const TCHAR* HintText = TEXT("左键：拿起 / 放下 / 交换    拿着物品点界面外：丢到地上    右键：快速穿戴 / 卸下    F：拾取地面掉落    Tab / Esc：关闭");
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
	ApplyCenterClearVignette();
	SetupFloatingTooltip();
	Apply();
}

void UInventoryScreenWidget::SetupFloatingTooltip()
{
	if (TooltipBox || !ItemInfoText) return;
	UBorder* Box = Cast<UBorder>(GetWidgetFromName(TEXT("ItemInfoBackground")));
	UCanvasPanel* Root = Cast<UCanvasPanel>(GetRootWidget());
	if (!Box || !Root || !WidgetTree) return;

	// 操作说明挪到屏幕底部，单独一行
	Box->ClearChildren();
	ItemInfoText->SetText(FText::FromString(GetHintText()));
	ItemInfoText->SetColorAndOpacity(FSlateColor(InventoryTooltipStyle::Hint));
	ItemInfoText->SetAutoWrapText(false);
	ItemInfoText->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* HS = Root->AddChildToCanvas(ItemInfoText))
	{
		HS->SetAnchors(FAnchors(0.5f, 1.f));
		HS->SetAlignment(FVector2D(0.5f, 1.f));
		HS->SetPosition(FVector2D(0.f, -14.f));
		HS->SetAutoSize(true);
	}

	// 提示框跟随鼠标：左上角对齐，位置每帧算
	TooltipLines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ItemTooltipLines"));
	Box->SetContent(TooltipLines);
	Box->SetVisibility(ESlateVisibility::Collapsed);
	if (UCanvasPanelSlot* CS = Cast<UCanvasPanelSlot>(Box->Slot))
	{
		CS->SetAnchors(FAnchors(0.f, 0.f));
		CS->SetAlignment(FVector2D::ZeroVector);
		CS->SetAutoSize(true);
		CS->SetZOrder(90);
	}
	TooltipBox = Box;
}

FString UInventoryScreenWidget::GetHintText() const
{
	return InventoryTooltipStyle::HintText;
}

void UInventoryScreenWidget::AddTooltipLine(const FString& Text, const FLinearColor& Color, int32 FontSize, float TopPadding)
{
	if (!TooltipLines || Text.IsEmpty()) return;
	UTextBlock* Line = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	FSlateFontInfo Font = ItemInfoText ? ItemInfoText->GetFont() : Line->GetFont();
	Font.Size = FontSize;
	Line->SetFont(Font);
	Line->SetText(FText::FromString(Text));
	Line->SetColorAndOpacity(FSlateColor(Color));
	Line->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* VS = TooltipLines->AddChildToVerticalBox(Line))
	{
		VS->SetHorizontalAlignment(HAlign_Center);
		VS->SetPadding(FMargin(0.f, TopPadding, 0.f, 0.f));
	}
}

void UInventoryScreenWidget::UpdateTooltipPosition(const FGeometry& MyGeometry)
{
	using namespace InventoryTooltipStyle;
	if (!TooltipBox) return;
	const bool bShow = bTooltipHasItem && !(Interaction && Interaction->IsCarrying()) && FSlateApplication::IsInitialized();
	TooltipBox->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	UCanvasPanelSlot* CS = Cast<UCanvasPanelSlot>(TooltipBox->Slot);
	if (!bShow || !CS) return;

	// 默认放在鼠标右下；右边放不下翻到左边，下边放不下往上推
	const FVector2D CursorPos = MyGeometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos());
	const FVector2D Screen = MyGeometry.GetLocalSize();
	const FVector2D Size = TooltipBox->GetDesiredSize();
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
	if (!TooltipLines) return;
	TooltipLines->ClearChildren();

	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(this);
	FItemTooltipData Data;
	if (!DB || !Item.IsValid() || !DB->BuildItemTooltip(Item, Data))
	{
		return;
	}

	AddTooltipLine(Data.Name, Data.NameColor, 15, 0.f);
	AddTooltipLine(Data.Subtitle, Subtitle, 10, 2.f);
	for (int32 i = 0; i < Data.BaseLines.Num(); ++i)
	{
		AddTooltipLine(Data.BaseLines[i], BaseStat, 12, i == 0 ? 8.f : 1.f);
	}
	for (int32 i = 0; i < Data.AffixLines.Num(); ++i)
	{
		AddTooltipLine(Data.AffixLines[i], Affix, 12, i == 0 ? 8.f : 1.f);
	}
	AddTooltipLine(Data.Desc, Desc, 11, 8.f);
	bTooltipHasItem = true;
}

void UInventoryScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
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

FReply UInventoryScreenWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// 拿着物品点在面板外：丢到地上
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && Interaction && Interaction->IsCarrying()
		&& !IsOverPanel(InMouseEvent.GetScreenSpacePosition()))
	{
		DropCarriedToGround();
	}
	// 吞掉面板外的点击，不让它传到游戏（攻击等）
	return FReply::Handled();
}
