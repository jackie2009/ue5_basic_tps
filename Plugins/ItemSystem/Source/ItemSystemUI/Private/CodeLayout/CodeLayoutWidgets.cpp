#include "CodeLayout/CodeLayoutWidgets.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/GridPanel.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Data/ItemDatabaseSubsystem.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"

// 中世纪风格：贴图是插件 Content/UI/ 下的 PNG（运行时读取，与道具图标同一方式）。
// 贴图读不到时（例如在 UMG 设计器里）退回纯色，不影响功能。
namespace ItemCodeLayout
{
	const FLinearColor PanelBgFallback(0.03f, 0.025f, 0.02f, 0.94f);
	const FLinearColor Gold(0.89f, 0.76f, 0.44f, 1.f);       // 标题、金币
	const FLinearColor Parchment(0.85f, 0.79f, 0.64f, 1.f);  // 正文（羊皮纸色）
	const FLinearColor Ink(0.03f, 0.02f, 0.01f, 1.f);        // 文字描边
	const FLinearColor SilhouetteTint(0.85f, 0.75f, 0.55f, 0.22f);

	constexpr float EquipCell = 44.f;   // 装备栏一格的像素
	constexpr float DollWidth = 324.f;  // 纸娃娃区域：三列，x = 0 / 118 / 236，每列 2 格宽
	constexpr float DollHeight = 400.f;

	UTexture2D* LoadUI(const UObject* Context, const TCHAR* FileName)
	{
		UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(Context);
		return DB ? DB->GetUITexture(FString::Printf(TEXT("UI/%s.png"), FileName)) : nullptr;
	}

	/** 九宫格画刷。MarginPx：贴图上的边角像素；DrawCorner：屏幕上画出来的边角像素 */
	bool MakeBoxBrush(UTexture2D* Tex, float MarginPx, float DrawCorner, FSlateBrush& Out)
	{
		if (!Tex || Tex->GetSizeX() <= 0 || Tex->GetSizeY() <= 0) return false;
		const float W = Tex->GetSizeX(), H = Tex->GetSizeY();
		const float Scale = DrawCorner / MarginPx;
		Out = FSlateBrush();
		Out.SetResourceObject(Tex);
		Out.DrawAs = ESlateBrushDrawType::Box;
		Out.Margin = FMargin(MarginPx / W, MarginPx / H);
		Out.ImageSize = FVector2D(W * Scale, H * Scale);
		return true;
	}

	bool MakeImageBrush(UTexture2D* Tex, const FVector2D& Size, FSlateBrush& Out, ESlateBrushTileType::Type Tiling = ESlateBrushTileType::NoTile)
	{
		if (!Tex) return false;
		Out = FSlateBrush();
		Out.SetResourceObject(Tex);
		Out.DrawAs = ESlateBrushDrawType::Image;
		Out.ImageSize = Size;
		Out.Tiling = Tiling;
		return true;
	}

	UTextBlock* MakeText(UWidgetTree* Tree, FName Name, const FString& Str, int32 Size, const FLinearColor& Color,
		bool bBold = false, bool bOutline = false)
	{
		UTextBlock* T = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		T->SetText(FText::FromString(Str));
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size);
		if (bOutline)
		{
			Font.OutlineSettings.OutlineSize = 2;
			Font.OutlineSettings.OutlineColor = Ink;
		}
		T->SetFont(Font);
		T->SetColorAndOpacity(FSlateColor(Color));
		T->SetShadowOffset(FVector2D(1.f, 1.f));
		T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.75f));
		return T;
	}

	/** 横向分隔线（金线 + 中间菱形） */
	UWidget* MakeDivider(const UObject* Context, UWidgetTree* Tree)
	{
		USizeBox* Box = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Box->SetHeightOverride(16.f);
		FSlateBrush Brush;
		if (MakeImageBrush(LoadUI(Context, TEXT("UI_Divider")), FVector2D(512.f, 20.f), Brush))
		{
			UImage* Img = Tree->ConstructWidget<UImage>(UImage::StaticClass());
			Img->SetBrush(Brush);
			Img->SetVisibility(ESlateVisibility::HitTestInvisible);
			Box->SetContent(Img);
		}
		return Box;
	}

	/**
	 * 带金边铁角的面板，顶部压一条红色旗标写标题。
	 * OutRoot 给 WidgetTree->RootWidget，返回内容用的 VerticalBox。
	 */
	UVerticalBox* MakeFramedPanel(const UObject* Context, UWidgetTree* Tree, const FString& Title,
		UTextBlock*& OutTitle, UWidget*& OutRoot)
	{
		UOverlay* Root = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("PanelRoot"));

		UBorder* Bg = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
		FSlateBrush PanelBrush;
		if (MakeBoxBrush(LoadUI(Context, TEXT("UI_Panel")), 48.f, 48.f, PanelBrush))
		{
			Bg->SetBrush(PanelBrush);
			Bg->SetBrushColor(FLinearColor::White);
		}
		else
		{
			Bg->SetBrushColor(PanelBgFallback);
		}
		Bg->SetPadding(FMargin(40.f, 46.f, 40.f, 34.f));
		UVerticalBox* VBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VBox"));
		Bg->SetContent(VBox);
		if (UOverlaySlot* OS = Root->AddChildToOverlay(Bg))
		{
			OS->SetPadding(FMargin(0.f, 18.f, 0.f, 0.f));
			OS->SetHorizontalAlignment(HAlign_Fill);
			OS->SetVerticalAlignment(VAlign_Fill);
		}

		// 旗标：贴图 512x72，只在左右两端做九宫格（燕尾不被拉伸）
		USizeBox* BannerBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BannerBox"));
		BannerBox->SetWidthOverride(220.f);
		BannerBox->SetHeightOverride(44.f);
		UOverlay* BannerLayers = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("BannerLayers"));
		BannerBox->SetContent(BannerLayers);
		if (UTexture2D* BannerTex = LoadUI(Context, TEXT("UI_Banner")))
		{
			FSlateBrush BannerBrush;
			BannerBrush.SetResourceObject(BannerTex);
			BannerBrush.DrawAs = ESlateBrushDrawType::Box;
			BannerBrush.Margin = FMargin(40.f / 512.f, 0.f, 40.f / 512.f, 0.f);
			BannerBrush.ImageSize = FVector2D(313.f, 44.f);
			UImage* BannerImg = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Banner"));
			BannerImg->SetBrush(BannerBrush);
			BannerImg->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UOverlaySlot* OS = BannerLayers->AddChildToOverlay(BannerImg))
			{
				OS->SetHorizontalAlignment(HAlign_Fill);
				OS->SetVerticalAlignment(VAlign_Fill);
			}
		}
		OutTitle = MakeText(Tree, TEXT("TitleText"), Title, 17, Gold, true, true);
		if (UOverlaySlot* OS = BannerLayers->AddChildToOverlay(OutTitle))
		{
			OS->SetHorizontalAlignment(HAlign_Center);
			OS->SetVerticalAlignment(VAlign_Center);
			OS->SetPadding(FMargin(0.f, 0.f, 0.f, 3.f));
		}
		if (UOverlaySlot* OS = Root->AddChildToOverlay(BannerBox))
		{
			OS->SetHorizontalAlignment(HAlign_Center);
			OS->SetVerticalAlignment(VAlign_Top);
		}

		OutRoot = Root;
		return VBox;
	}

	const TCHAR* SilhouetteFor(EEquipSlot Slot)
	{
		switch (Slot)
		{
		case EEquipSlot::Head: return TEXT("UI_Sil_Helm");
		case EEquipSlot::Body: return TEXT("UI_Sil_Armor");
		case EEquipSlot::Wrist: return TEXT("UI_Sil_Gloves");
		case EEquipSlot::Feet: return TEXT("UI_Sil_Boots");
		case EEquipSlot::Finger1:
		case EEquipSlot::Finger2: return TEXT("UI_Sil_Ring");
		case EEquipSlot::MainHand: return TEXT("UI_Sil_Weapon");
		case EEquipSlot::Neck: return TEXT("UI_Sil_Amulet");
		case EEquipSlot::SubHand: return TEXT("UI_Sil_Shield");
		case EEquipSlot::Belt: return TEXT("UI_Sil_Belt");
		default: return nullptr;
		}
	}
}

using namespace ItemCodeLayout;

// ---------------------------------------------------------------- ItemIcon
TSharedRef<SWidget> UItemIconWidget_Code::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		Frame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Frame"));
		Frame->SetBrushColor(FLinearColor::Transparent);
		Frame->SetPadding(FMargin(2.f));
		Frame->SetHorizontalAlignment(HAlign_Fill);
		Frame->SetVerticalAlignment(VAlign_Fill);
		Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Icon"));
		Frame->SetContent(Icon);
		WidgetTree->RootWidget = Frame;
	}
	return Super::RebuildWidget();
}

// ---------------------------------------------------------------- InventoryGrid
UInventoryGridWidget_Code::UInventoryGridWidget_Code(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ItemWidgetClass = UItemIconWidget_Code::StaticClass();
}

TSharedRef<SWidget> UInventoryGridWidget_Code::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		GridSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("GridSizeBox"));
		UOverlay* Layers = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("GridLayers"));
		GridSizeBox->SetContent(Layers);

		// 格子底图：一张贴图按格子大小平铺；逻辑生成的格子只在高亮时上色
		FSlateBrush CellBrush;
		if (MakeImageBrush(LoadUI(this, TEXT("UI_Cell")), FVector2D(CellSize, CellSize), CellBrush, ESlateBrushTileType::Both))
		{
			UImage* CellBg = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("CellBackground"));
			CellBg->SetBrush(CellBrush);
			CellBg->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UOverlaySlot* OS = Layers->AddChildToOverlay(CellBg))
			{
				OS->SetHorizontalAlignment(HAlign_Fill);
				OS->SetVerticalAlignment(VAlign_Fill);
			}
			CellColor = FLinearColor::Transparent;
			FreeColor = FLinearColor(0.25f, 0.55f, 1.f, 0.40f);
			SwapColor = FLinearColor(1.f, 0.82f, 0.25f, 0.45f);
			BlockedColor = FLinearColor(0.9f, 0.15f, 0.1f, 0.45f);
		}

		GridCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("GridCanvas"));
		if (UOverlaySlot* OS = Layers->AddChildToOverlay(GridCanvas))
		{
			OS->SetHorizontalAlignment(HAlign_Fill);
			OS->SetVerticalAlignment(VAlign_Fill);
		}
		WidgetTree->RootWidget = GridSizeBox;
	}
	return Super::RebuildWidget();
}

// ---------------------------------------------------------------- BagPanel
TSharedRef<SWidget> UBagPanelWidget_Code::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UTextBlock* Title = nullptr;
		UWidget* Root = nullptr;
		UVerticalBox* VBox = MakeFramedPanel(this, WidgetTree, TEXT("背  包"), Title, Root);
		TitleText = Title;

		Grid = WidgetTree->ConstructWidget<UInventoryGridWidget>(UInventoryGridWidget_Code::StaticClass(), TEXT("Grid"));
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(Grid))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
		}

		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(MakeDivider(this, WidgetTree)))
		{
			VS->SetPadding(FMargin(0.f, 12.f, 0.f, 4.f));
		}

		GoldText = MakeText(WidgetTree, TEXT("GoldText"), TEXT(""), 13, Gold, true, true);
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(GoldText))
		{
			VS->SetHorizontalAlignment(HAlign_Right);
		}

		WidgetTree->RootWidget = Root;
	}
	return Super::RebuildWidget();
}

// ---------------------------------------------------------------- EquipSlot
TSharedRef<SWidget> UEquipSlotWidget_Code::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		Frame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Frame"));
		FSlateBrush SlotBrush;
		if (MakeBoxBrush(LoadUI(this, TEXT("UI_Slot")), 20.f, 18.f, SlotBrush))
		{
			Frame->SetBrush(SlotBrush);
			// 有贴图时颜色是“乘在贴图上的色调”：平时略暗，悬停提亮偏暖，可放入偏绿
			NormalColor = FLinearColor(0.86f, 0.86f, 0.86f, 1.f);
			HoverColor = FLinearColor(1.f, 0.94f, 0.78f, 1.f);
			CanDropColor = FLinearColor(0.55f, 1.f, 0.55f, 1.f);
			QualityTintStrength = 0.55f;
		}
		Frame->SetBrushColor(NormalColor);
		Frame->SetPadding(FMargin(6.f));
		Frame->SetHorizontalAlignment(HAlign_Fill);
		Frame->SetVerticalAlignment(VAlign_Fill);

		UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay"));
		Frame->SetContent(Overlay);

		// 空位时显示部位剪影
		const TCHAR* SilName = SilhouetteFor(EquipSlot);
		FSlateBrush SilBrush;
		if (SilName && MakeImageBrush(LoadUI(this, SilName), FVector2D(256.f, 256.f), SilBrush))
		{
			UScaleBox* Scale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("PlaceholderScale"));
			Scale->SetStretch(EStretch::ScaleToFit);
			Scale->SetVisibility(ESlateVisibility::HitTestInvisible);
			Placeholder = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Placeholder"));
			Placeholder->SetBrush(SilBrush);
			Placeholder->SetColorAndOpacity(SilhouetteTint);
			Scale->SetContent(Placeholder);
			if (UOverlaySlot* OS = Overlay->AddChildToOverlay(Scale))
			{
				OS->SetHorizontalAlignment(HAlign_Fill);
				OS->SetVerticalAlignment(VAlign_Fill);
				OS->SetPadding(FMargin(4.f));
			}
		}
		else
		{
			Label = MakeText(WidgetTree, TEXT("Label"), TEXT(""), 11, FLinearColor(0.5f, 0.46f, 0.38f, 1.f));
			if (UOverlaySlot* OS = Overlay->AddChildToOverlay(Label))
			{
				OS->SetHorizontalAlignment(HAlign_Center);
				OS->SetVerticalAlignment(VAlign_Center);
			}
		}

		Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Icon"));
		Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UOverlaySlot* OS = Overlay->AddChildToOverlay(Icon))
		{
			OS->SetHorizontalAlignment(HAlign_Fill);
			OS->SetVerticalAlignment(VAlign_Fill);
		}

		WidgetTree->RootWidget = Frame;
	}
	return Super::RebuildWidget();
}

// ---------------------------------------------------------------- EquipPanel
TSharedRef<SWidget> UEquipPanelWidget_Code::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UTextBlock* Title = nullptr;
		UWidget* Root = nullptr;
		UVerticalBox* VBox = MakeFramedPanel(this, WidgetTree, TEXT("装  备"), Title, Root);

		// 纸娃娃（暗黑2 排法，44 像素一格）：
		//          [头盔]  [项链]
		// [武器]   [衣服]   [盾牌]
		//   [戒指] [腰带] [戒指]
		// [手套]            [鞋子]
		USizeBox* DollBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DollBox"));
		DollBox->SetWidthOverride(DollWidth);
		DollBox->SetHeightOverride(DollHeight);
		UCanvasPanel* Doll = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Doll"));
		DollBox->SetContent(Doll);
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(DollBox))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
		}

		auto AddSlot = [&](TObjectPtr<UEquipSlotWidget>& Member, const TCHAR* Name, EEquipSlot SlotType, float X, float Y, int32 CW, int32 CH)
		{
			UEquipSlotWidget* W = WidgetTree->ConstructWidget<UEquipSlotWidget>(UEquipSlotWidget_Code::StaticClass(), FName(Name));
			W->EquipSlot = SlotType;
			if (UCanvasPanelSlot* CS = Doll->AddChildToCanvas(W))
			{
				CS->SetPosition(FVector2D(X, Y));
				CS->SetSize(FVector2D(CW * EquipCell, CH * EquipCell));
			}
			Member = W;
		};
		AddSlot(Slot_Head, TEXT("Slot_Head"), EEquipSlot::Head, 118, 0, 2, 2);
		AddSlot(Slot_Neck, TEXT("Slot_Neck"), EEquipSlot::Neck, 226, 22, 1, 1);
		AddSlot(Slot_MainHand, TEXT("Slot_MainHand"), EEquipSlot::MainHand, 0, 66, 2, 4);
		AddSlot(Slot_Body, TEXT("Slot_Body"), EEquipSlot::Body, 118, 104, 2, 3);
		AddSlot(Slot_SubHand, TEXT("Slot_SubHand"), EEquipSlot::SubHand, 236, 66, 2, 4);
		AddSlot(Slot_Finger1, TEXT("Slot_Finger1"), EEquipSlot::Finger1, 60, 252, 1, 1);
		AddSlot(Slot_Belt, TEXT("Slot_Belt"), EEquipSlot::Belt, 118, 252, 2, 1);
		AddSlot(Slot_Finger2, TEXT("Slot_Finger2"), EEquipSlot::Finger2, 220, 252, 1, 1);
		AddSlot(Slot_Wrist, TEXT("Slot_Wrist"), EEquipSlot::Wrist, 0, 312, 2, 2);
		AddSlot(Slot_Feet, TEXT("Slot_Feet"), EEquipSlot::Feet, 236, 312, 2, 2);

		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(MakeDivider(this, WidgetTree)))
		{
			VS->SetPadding(FMargin(0.f, 14.f, 0.f, 4.f));
		}

		StatsText = MakeText(WidgetTree, TEXT("StatsText"), TEXT(""), 13, Parchment, true, true);
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(StatsText))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
		}

		StatsGrid = WidgetTree->ConstructWidget<UGridPanel>(UGridPanel::StaticClass(), TEXT("StatsGrid"));
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(StatsGrid))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(10.f, 0.f));
		}

		WidgetTree->RootWidget = Root;
	}
	return Super::RebuildWidget();
}

// ---------------------------------------------------------------- InventoryScreen
TSharedRef<SWidget> UInventoryScreenWidget_Code::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));

		// 全屏暗角，把游戏画面压暗，突出面板
		FSlateBrush VignetteBrush;
		if (MakeImageBrush(LoadUI(this, TEXT("UI_Vignette")), FVector2D(256.f, 256.f), VignetteBrush))
		{
			UImage* Vignette = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Vignette"));
			Vignette->SetBrush(VignetteBrush);
			Vignette->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(Vignette))
			{
				CS->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
				CS->SetOffsets(FMargin(0.f));
			}
		}

		UHorizontalBox* HBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Panels"));
		if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(HBox))
		{
			CS->SetAnchors(FAnchors(0.5f, 0.5f));
			CS->SetAlignment(FVector2D(0.5f, 0.5f));
			CS->SetPosition(FVector2D(0.f, -40.f));
			CS->SetAutoSize(true);
		}

		EquipPanel = WidgetTree->ConstructWidget<UEquipPanelWidget>(UEquipPanelWidget_Code::StaticClass(), TEXT("EquipPanel"));
		if (UHorizontalBoxSlot* HS = HBox->AddChildToHorizontalBox(EquipPanel))
		{
			HS->SetVerticalAlignment(VAlign_Top);
			HS->SetPadding(FMargin(0.f, 0.f, 28.f, 0.f));
		}
		BagPanel = WidgetTree->ConstructWidget<UBagPanelWidget>(UBagPanelWidget_Code::StaticClass(), TEXT("BagPanel"));
		if (UHorizontalBoxSlot* HS = HBox->AddChildToHorizontalBox(BagPanel))
		{
			HS->SetVerticalAlignment(VAlign_Top);
		}

		// 物品说明框（羊皮纸 + 金边）
		UBorder* InfoBg = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ItemInfoBackground"));
		FSlateBrush TipBrush;
		if (MakeBoxBrush(LoadUI(this, TEXT("UI_Tooltip")), 24.f, 20.f, TipBrush))
		{
			InfoBg->SetBrush(TipBrush);
			InfoBg->SetBrushColor(FLinearColor::White);
		}
		else
		{
			InfoBg->SetBrushColor(PanelBgFallback);
		}
		InfoBg->SetPadding(FMargin(22.f, 14.f));
		InfoBg->SetVisibility(ESlateVisibility::HitTestInvisible);
		ItemInfoText = MakeText(WidgetTree, TEXT("ItemInfoText"), TEXT(""), 12, Parchment);
		InfoBg->SetContent(ItemInfoText);
		if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(InfoBg))
		{
			CS->SetAnchors(FAnchors(0.5f, 1.f));
			CS->SetAlignment(FVector2D(0.5f, 1.f));
			CS->SetPosition(FVector2D(0.f, -24.f));
			CS->SetAutoSize(true);
		}

		CarryIcon = WidgetTree->ConstructWidget<UItemIconWidget>(UItemIconWidget_Code::StaticClass(), TEXT("CarryIcon"));
		CarryIcon->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(CarryIcon))
		{
			CS->SetZOrder(100);
		}

		WidgetTree->RootWidget = Root;
	}
	return Super::RebuildWidget();
}
