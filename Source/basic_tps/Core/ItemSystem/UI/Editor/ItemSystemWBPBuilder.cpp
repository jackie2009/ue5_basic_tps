#include "ItemSystemWBPBuilder.h"

#if WITH_EDITOR
#include "AssetImportTask.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/PanelWidget.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Factories/TextureFactory.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Subsystem/ItemSystemUISettings.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"
#include "Widgets/BagPanelWidget.h"
#include "Widgets/CharacterStatsPanelWidget.h"
#include "Widgets/EquipPanelWidget.h"
#include "Widgets/EquipSlotWidget.h"
#include "Widgets/InventoryGridWidget.h"
#include "Widgets/InventoryScreenWidget.h"
#include "Widgets/ItemIconWidget.h"
#include "Widgets/ShopPanelWidget.h"
#include "Widgets/ShopScreenWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogItemSystemWBPBuilder, Log, All);

namespace ItemWBPBuilderInternal
{
	const FLinearColor PanelBgFallback(0.03f, 0.025f, 0.02f, 0.94f);
	const FLinearColor Gold(0.89f, 0.76f, 0.44f, 1.f);
	const FLinearColor Parchment(0.85f, 0.79f, 0.64f, 1.f);
	const FLinearColor Ink(0.03f, 0.02f, 0.01f, 1.f);
	const FLinearColor SilhouetteTint(0.85f, 0.75f, 0.55f, 0.22f);

	constexpr float EquipCell = 40.f;
	constexpr float DollWidth = 432.f;
	constexpr float DollHeight = 256.f;
	constexpr float ScreenMargin = 36.f;
	constexpr float StatsColumnWidth = 320.f;

	static bool SaveAsset(UObject* Asset)
	{
		if (!Asset) return false;
		UPackage* Pkg = Asset->GetOutermost();
		Pkg->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(Asset);
		const FString Filename = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(Pkg, Asset, *Filename, Args);
	}

	static TMap<FString, UTexture2D*> ImportAllUITextures()
	{
		TMap<FString, UTexture2D*> Out;
		const FString SrcDir = FPaths::Combine(FPaths::ProjectDir(), TEXT("SourceArt/UI/Inventory"));
		const FString DestPath = TEXT("/Game/UI/Inventory/Textures");

		TArray<FString> PngFiles;
		IFileManager::Get().FindFiles(PngFiles, *FPaths::Combine(SrcDir, TEXT("*.png")), true, false);

		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		for (const FString& FileName : PngFiles)
		{
			const FString BaseName = FPaths::GetBaseFilename(FileName); // e.g. UI_Panel
			const FString AssetName = TEXT("T_") + BaseName;
			const FString FullAssetPath = FString::Printf(TEXT("%s/%s.%s"), *DestPath, *AssetName, *AssetName);

			UAssetImportTask* Task = NewObject<UAssetImportTask>();
			Task->Filename = FPaths::Combine(SrcDir, FileName);
			Task->DestinationPath = DestPath;
			Task->DestinationName = AssetName;
			Task->bAutomated = true;
			Task->bReplaceExisting = true;
			Task->bSave = false;

			UTextureFactory* TexFactory = NewObject<UTextureFactory>();
			TexFactory->LODGroup = TEXTUREGROUP_UI;
			TexFactory->CompressionSettings = TC_EditorIcon;
			TexFactory->MipGenSettings = TMGS_NoMipmaps;
			Task->Factory = TexFactory;

			AssetTools.ImportAssetTasks({ Task });

			UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *FullAssetPath);
			if (Tex)
			{
				Tex->LODGroup = TEXTUREGROUP_UI;
				Tex->CompressionSettings = TC_EditorIcon;
				Tex->MipGenSettings = TMGS_NoMipmaps;
				Tex->SRGB = true;
				Tex->UpdateResource();
				SaveAsset(Tex);
				Out.Add(BaseName, Tex);
			}
			else
			{
				UE_LOG(LogItemSystemWBPBuilder, Warning, TEXT("Failed to import UI texture: %s"), *FileName);
			}
		}
		return Out;
	}

	static bool MakeBoxBrush(UTexture2D* Tex, float MarginPx, float DrawCorner, FSlateBrush& Out)
	{
		if (!Tex) return false;
		int32 TexW = Tex->GetSizeX();
		int32 TexH = Tex->GetSizeY();
		if (TexW <= 0 || TexH <= 0)
		{
			const FIntPoint Imported = Tex->GetImportedSize();
			TexW = Imported.X;
			TexH = Imported.Y;
		}
		if (TexW <= 0 || TexH <= 0)
		{
			TexW = Tex->Source.GetSizeX();
			TexH = Tex->Source.GetSizeY();
		}
		if (TexW <= 0 || TexH <= 0)
		{
			UE_LOG(LogItemSystemWBPBuilder, Error, TEXT("MakeBoxBrush failed: texture %s has 0 dimensions"), *Tex->GetName());
			return false;
		}
		const float W = static_cast<float>(TexW);
		const float H = static_cast<float>(TexH);
		const float Scale = DrawCorner / MarginPx;
		Out = FSlateBrush();
		Out.SetResourceObject(Tex);
		Out.DrawAs = ESlateBrushDrawType::Box;
		Out.Margin = FMargin(MarginPx / W, MarginPx / H);
		Out.ImageSize = FVector2D(W * Scale, H * Scale);
		return true;
	}

	static bool MakeImageBrush(UTexture2D* Tex, const FVector2D& Size, FSlateBrush& Out, ESlateBrushTileType::Type Tiling = ESlateBrushTileType::NoTile)
	{
		if (!Tex) return false;
		Out = FSlateBrush();
		Out.SetResourceObject(Tex);
		Out.DrawAs = ESlateBrushDrawType::Image;
		Out.ImageSize = Size;
		Out.Tiling = Tiling;
		return true;
	}

	static FSlateFontInfo MakeSerializableFont(int32 Size, bool bBold, bool bOutline)
	{
		// 使用持久化引擎字体资产 /Engine/EngineFonts/Roboto（含完整中文 Fallback），确保序列化进 WBP 后不会丢失字体变方框
		static UObject* RobotoFont = LoadObject<UObject>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
		FSlateFontInfo Font(RobotoFont, Size, bBold ? FName(TEXT("Bold")) : FName(TEXT("Regular")));
		if (bOutline)
		{
			Font.OutlineSettings.OutlineSize = 2;
			Font.OutlineSettings.OutlineColor = Ink;
		}
		return Font;
	}

	static UTextBlock* MakeText(UWidgetTree* Tree, FName Name, const FString& Str, int32 Size, const FLinearColor& Color,
		bool bBold = false, bool bOutline = false, bool bVar = false)
	{
		UTextBlock* T = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		T->bIsVariable = bVar;
		T->SetText(FText::FromString(Str));
		T->SetFont(MakeSerializableFont(Size, bBold, bOutline));
		T->SetColorAndOpacity(FSlateColor(Color));
		T->SetShadowOffset(FVector2D(1.f, 1.f));
		T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.75f));
		return T;
	}

	static UWidget* MakeDivider(const TMap<FString, UTexture2D*>& TexMap, UWidgetTree* Tree)
	{
		USizeBox* Box = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DividerBox"));
		Box->SetHeightOverride(16.f);
		FSlateBrush Brush;
		UTexture2D* DivTex = TexMap.FindRef(TEXT("UI_Divider"));
		if (MakeImageBrush(DivTex, FVector2D(512.f, 20.f), Brush))
		{
			UImage* Img = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DividerImage"));
			Img->SetBrush(Brush);
			Img->SetVisibility(ESlateVisibility::HitTestInvisible);
			Box->SetContent(Img);
		}
		return Box;
	}

	static UVerticalBox* MakeFramedPanel(const TMap<FString, UTexture2D*>& TexMap, UWidgetTree* Tree, const FString& Title,
		bool bTitleIsVariable, UWidget*& OutRoot)
	{
		UOverlay* Root = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("PanelRoot"));

		UBorder* Bg = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
		FSlateBrush PanelBrush;
		if (MakeBoxBrush(TexMap.FindRef(TEXT("UI_Panel")), 48.f, 48.f, PanelBrush))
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

		USizeBox* BannerBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BannerBox"));
		BannerBox->SetWidthOverride(220.f);
		BannerBox->SetHeightOverride(44.f);
		UOverlay* BannerLayers = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("BannerLayers"));
		BannerBox->SetContent(BannerLayers);
		if (UTexture2D* BannerTex = TexMap.FindRef(TEXT("UI_Banner")))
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

		UTextBlock* TitleWidget = MakeText(Tree, TEXT("TitleText"), Title, 17, Gold, true, true, bTitleIsVariable);
		if (UOverlaySlot* OS = BannerLayers->AddChildToOverlay(TitleWidget))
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

	static UWidgetBlueprint* CreateFreshWidgetBlueprint(const FString& AssetName, UClass* ParentClass)
	{
		const FString PackageName = FString::Printf(TEXT("/Game/UI/Inventory/%s"), *AssetName);
		UPackage* Pkg = CreatePackage(*PackageName);
		if (UObject* Existing = FindObject<UObject>(Pkg, *AssetName))
		{
			Existing->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}

		UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = ParentClass;
		UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(
			Factory->FactoryCreateNew(UWidgetBlueprint::StaticClass(), Pkg, *AssetName, RF_Public | RF_Standalone, nullptr, GWarn));
		if (WBP && WBP->WidgetTree)
		{
			WBP->WidgetTree->RootWidget = nullptr;
		}
		return WBP;
	}

	static bool CompileAndSaveWBP(UWidgetBlueprint* WBP)
	{
		if (!WBP) return false;
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
		FKismetEditorUtilities::CompileBlueprint(WBP, EBlueprintCompileOptions::SkipGarbageCollection);
		if (WBP->Status == BS_Error)
		{
			UE_LOG(LogItemSystemWBPBuilder, Error, TEXT("WidgetBlueprint %s compiled with ERRORS!"), *WBP->GetName());
			return false;
		}
		return SaveAsset(WBP);
	}
}
#endif

bool UItemSystemWBPBuilder::BuildAllInventoryWidgetBlueprints()
{
#if WITH_EDITOR
	using namespace ItemWBPBuilderInternal;

	const TMap<FString, UTexture2D*> TexMap = ImportAllUITextures();
	UE_LOG(LogItemSystemWBPBuilder, Log, TEXT("Imported %d UI textures to /Game/UI/Inventory/Textures"), TexMap.Num());

	// 1. WBP_ItemIcon (UItemIconWidget)
	UWidgetBlueprint* WBP_ItemIcon = CreateFreshWidgetBlueprint(TEXT("WBP_ItemIcon"), UItemIconWidget::StaticClass());
	if (!WBP_ItemIcon) return false;
	{
		UWidgetTree* Tree = WBP_ItemIcon->WidgetTree;
		UBorder* Frame = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Frame"));
		Frame->bIsVariable = true;
		Frame->SetBrushColor(FLinearColor::Transparent);
		Frame->SetPadding(FMargin(2.f));
		Frame->SetHorizontalAlignment(HAlign_Fill);
		Frame->SetVerticalAlignment(VAlign_Fill);

		UImage* Icon = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Icon"));
		Icon->bIsVariable = true;
		Frame->SetContent(Icon);

		Tree->RootWidget = Frame;
		if (!CompileAndSaveWBP(WBP_ItemIcon)) return false;
	}

	// 2. WBP_InventoryGrid (UInventoryGridWidget)
	UWidgetBlueprint* WBP_InventoryGrid = CreateFreshWidgetBlueprint(TEXT("WBP_InventoryGrid"), UInventoryGridWidget::StaticClass());
	if (!WBP_InventoryGrid) return false;
	{
		UWidgetTree* Tree = WBP_InventoryGrid->WidgetTree;
		USizeBox* GridSizeBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("GridSizeBox"));
		GridSizeBox->bIsVariable = true;
		UOverlay* Layers = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("GridLayers"));
		GridSizeBox->SetContent(Layers);

		// 只提供贴图。运行时按格子逐张铺，不能在这里平铺：Slate 平铺按贴图像素，和 CellSize 对不齐。
		FSlateBrush CellBrush;
		if (MakeImageBrush(TexMap.FindRef(TEXT("UI_Cell")), FVector2D(48.f, 48.f), CellBrush, ESlateBrushTileType::NoTile))
		{
			UImage* CellBg = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("CellBackground"));
			CellBg->SetBrush(CellBrush);
			CellBg->SetVisibility(ESlateVisibility::Collapsed);
			if (UOverlaySlot* OS = Layers->AddChildToOverlay(CellBg))
			{
				OS->SetHorizontalAlignment(HAlign_Fill);
				OS->SetVerticalAlignment(VAlign_Fill);
			}
		}

		UCanvasPanel* GridCanvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("GridCanvas"));
		GridCanvas->bIsVariable = true;
		if (UOverlaySlot* OS = Layers->AddChildToOverlay(GridCanvas))
		{
			OS->SetHorizontalAlignment(HAlign_Fill);
			OS->SetVerticalAlignment(VAlign_Fill);
		}
		Tree->RootWidget = GridSizeBox;

		if (!CompileAndSaveWBP(WBP_InventoryGrid)) return false;
		if (UInventoryGridWidget* CDO = Cast<UInventoryGridWidget>(WBP_InventoryGrid->GeneratedClass->GetDefaultObject()))
		{
			CDO->ItemWidgetClass = WBP_ItemIcon->GeneratedClass.Get();
			CDO->CellSize = 48.f;
			CDO->CellColor = FLinearColor::Transparent;
			CDO->FreeColor = FLinearColor(0.25f, 0.55f, 1.f, 0.40f);
			CDO->SwapColor = FLinearColor(1.f, 0.82f, 0.25f, 0.45f);
			CDO->BlockedColor = FLinearColor(0.9f, 0.15f, 0.1f, 0.45f);
			if (!CompileAndSaveWBP(WBP_InventoryGrid)) return false;
		}
	}

	// 3. WBP_BagPanel (UBagPanelWidget)
	UWidgetBlueprint* WBP_BagPanel = CreateFreshWidgetBlueprint(TEXT("WBP_BagPanel"), UBagPanelWidget::StaticClass());
	if (!WBP_BagPanel) return false;
	{
		UWidgetTree* Tree = WBP_BagPanel->WidgetTree;
		UWidget* Root = nullptr;
		UVerticalBox* VBox = MakeFramedPanel(TexMap, Tree, TEXT("背  包"), true, Root);

		UInventoryGridWidget* Grid = Tree->ConstructWidget<UInventoryGridWidget>(WBP_InventoryGrid->GeneratedClass.Get(), TEXT("Grid"));
		Grid->bIsVariable = true;
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(Grid))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
		}

		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(MakeDivider(TexMap, Tree)))
		{
			VS->SetPadding(FMargin(0.f, 12.f, 0.f, 4.f));
		}

		UTextBlock* GoldText = MakeText(Tree, TEXT("GoldText"), TEXT("金币: 0"), 13, Gold, true, true, true);
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(GoldText))
		{
			VS->SetHorizontalAlignment(HAlign_Right);
		}

		Tree->RootWidget = Root;
		if (!CompileAndSaveWBP(WBP_BagPanel)) return false;
	}

	// 4. WBP_EquipSlot (UEquipSlotWidget)
	UWidgetBlueprint* WBP_EquipSlot = CreateFreshWidgetBlueprint(TEXT("WBP_EquipSlot"), UEquipSlotWidget::StaticClass());
	if (!WBP_EquipSlot) return false;
	{
		UWidgetTree* Tree = WBP_EquipSlot->WidgetTree;
		UBorder* Frame = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Frame"));
		Frame->bIsVariable = true;
		FSlateBrush SlotBrush;
		if (MakeBoxBrush(TexMap.FindRef(TEXT("UI_Slot")), 20.f, 18.f, SlotBrush))
		{
			Frame->SetBrush(SlotBrush);
		}
		Frame->SetBrushColor(FLinearColor(0.86f, 0.86f, 0.86f, 1.f));
		Frame->SetPadding(FMargin(6.f));
		Frame->SetHorizontalAlignment(HAlign_Fill);
		Frame->SetVerticalAlignment(VAlign_Fill);

		UOverlay* Overlay = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay"));
		Frame->SetContent(Overlay);

		UScaleBox* Scale = Tree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("PlaceholderScale"));
		Scale->SetStretch(EStretch::ScaleToFit);
		Scale->SetVisibility(ESlateVisibility::HitTestInvisible);
		UImage* Placeholder = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Placeholder"));
		Placeholder->bIsVariable = true;
		Placeholder->SetColorAndOpacity(SilhouetteTint);
		Scale->SetContent(Placeholder);
		if (UOverlaySlot* OS = Overlay->AddChildToOverlay(Scale))
		{
			OS->SetHorizontalAlignment(HAlign_Fill);
			OS->SetVerticalAlignment(VAlign_Fill);
			OS->SetPadding(FMargin(4.f));
		}

		UTextBlock* Label = MakeText(Tree, TEXT("Label"), TEXT(""), 11, FLinearColor(0.5f, 0.46f, 0.38f, 1.f), false, false, true);
		Label->SetVisibility(ESlateVisibility::Collapsed);
		if (UOverlaySlot* OS = Overlay->AddChildToOverlay(Label))
		{
			OS->SetHorizontalAlignment(HAlign_Center);
			OS->SetVerticalAlignment(VAlign_Center);
		}

		UScaleBox* IconScale = Tree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("IconScale"));
		IconScale->SetStretch(EStretch::ScaleToFit);
		IconScale->SetStretchDirection(EStretchDirection::Both);
		IconScale->SetVisibility(ESlateVisibility::HitTestInvisible);
		UImage* Icon = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Icon"));
		Icon->bIsVariable = true;
		Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
		IconScale->SetContent(Icon);
		if (UOverlaySlot* OS = Overlay->AddChildToOverlay(IconScale))
		{
			OS->SetHorizontalAlignment(HAlign_Fill);
			OS->SetVerticalAlignment(VAlign_Fill);
		}

		Tree->RootWidget = Frame;
		if (!CompileAndSaveWBP(WBP_EquipSlot)) return false;
		if (UEquipSlotWidget* CDO = Cast<UEquipSlotWidget>(WBP_EquipSlot->GeneratedClass->GetDefaultObject()))
		{
			CDO->NormalColor = FLinearColor(0.86f, 0.86f, 0.86f, 1.f);
			CDO->HoverColor = FLinearColor(1.f, 0.94f, 0.78f, 1.f);
			CDO->CanDropColor = FLinearColor(0.55f, 1.f, 0.55f, 1.f);
			CDO->QualityTintStrength = 0.55f;
			CDO->SilhouetteTint = SilhouetteTint;
			if (!CompileAndSaveWBP(WBP_EquipSlot)) return false;
		}
	}

	// 5. WBP_EquipPanel (UEquipPanelWidget)
	UWidgetBlueprint* WBP_EquipPanel = CreateFreshWidgetBlueprint(TEXT("WBP_EquipPanel"), UEquipPanelWidget::StaticClass());
	if (!WBP_EquipPanel) return false;
	{
		UWidgetTree* Tree = WBP_EquipPanel->WidgetTree;
		UWidget* Root = nullptr;
		UVerticalBox* VBox = MakeFramedPanel(TexMap, Tree, TEXT("装  备"), false, Root);

		USizeBox* DollBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DollBox"));
		DollBox->SetWidthOverride(DollWidth);
		DollBox->SetHeightOverride(DollHeight);
		UCanvasPanel* Doll = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Doll"));
		DollBox->SetContent(Doll);
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(DollBox))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
		}

		auto AddSlot = [&](const TCHAR* Name, EEquipSlot SlotType, const TCHAR* SilKey, float X, float Y, int32 CW, int32 CH)
		{
			UEquipSlotWidget* W = Tree->ConstructWidget<UEquipSlotWidget>(WBP_EquipSlot->GeneratedClass.Get(), FName(Name));
			W->bIsVariable = true;
			W->EquipSlot = SlotType;
			W->SilhouetteTexture = TexMap.FindRef(SilKey);
			if (UCanvasPanelSlot* CS = Doll->AddChildToCanvas(W))
			{
				CS->SetPosition(FVector2D(X, Y));
				CS->SetSize(FVector2D(CW * EquipCell, CH * EquipCell));
			}
		};

		AddSlot(TEXT("Slot_MainHand"), EEquipSlot::MainHand, TEXT("UI_Sil_Weapon"), 0, 48, 2, 4);
		AddSlot(TEXT("Slot_Neck"),     EEquipSlot::Neck,     TEXT("UI_Sil_Amulet"), 108, 20, 1, 1);
		AddSlot(TEXT("Slot_Wrist"),    EEquipSlot::Wrist,    TEXT("UI_Sil_Gloves"), 88, 104, 2, 2);
		AddSlot(TEXT("Slot_Head"),     EEquipSlot::Head,     TEXT("UI_Sil_Helm"),   176, 0, 2, 2);
		AddSlot(TEXT("Slot_Body"),     EEquipSlot::Body,     TEXT("UI_Sil_Armor"),  176, 88, 2, 3);
		AddSlot(TEXT("Slot_Belt"),     EEquipSlot::Belt,     TEXT("UI_Sil_Belt"),   176, 216, 2, 1);
		AddSlot(TEXT("Slot_Finger1"),  EEquipSlot::Finger1,  TEXT("UI_Sil_Ring"),   264, 20, 1, 1);
		AddSlot(TEXT("Slot_Finger2"),  EEquipSlot::Finger2,  TEXT("UI_Sil_Ring"),   304, 20, 1, 1);
		AddSlot(TEXT("Slot_Feet"),     EEquipSlot::Feet,     TEXT("UI_Sil_Boots"),  264, 104, 2, 2);
		AddSlot(TEXT("Slot_SubHand"),  EEquipSlot::SubHand,  TEXT("UI_Sil_Shield"), 352, 48, 2, 4);

		Tree->RootWidget = Root;
		if (!CompileAndSaveWBP(WBP_EquipPanel)) return false;
	}

	// 6. WBP_CharacterStatsPanel (UCharacterStatsPanelWidget)
	UWidgetBlueprint* WBP_StatsPanel = CreateFreshWidgetBlueprint(TEXT("WBP_CharacterStatsPanel"), UCharacterStatsPanelWidget::StaticClass());
	if (!WBP_StatsPanel) return false;
	{
		UWidgetTree* Tree = WBP_StatsPanel->WidgetTree;
		UWidget* Root = nullptr;
		UVerticalBox* VBox = MakeFramedPanel(TexMap, Tree, TEXT("角  色"), false, Root);

		USizeBox* MaxHeight = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("MaxHeight"));
		MaxHeight->SetMaxDesiredHeight(860.f);
		VBox->AddChildToVerticalBox(MaxHeight);

		UScrollBox* Scroll = Tree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("Scroll"));
		Scroll->SetScrollBarVisibility(ESlateVisibility::Visible);
		Scroll->SetAlwaysShowScrollbar(false);
		MaxHeight->SetContent(Scroll);

		UHorizontalBox* Columns = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Columns"));
		Scroll->AddChild(Columns);

		auto AddColumn = [&](const TCHAR* BoxName, const TCHAR* ColName, float LeftPad)
		{
			USizeBox* ColBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), FName(BoxName));
			ColBox->SetWidthOverride(StatsColumnWidth);
			UVerticalBox* Col = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), FName(ColName));
			Col->bIsVariable = true;
			ColBox->SetContent(Col);
			if (UHorizontalBoxSlot* HS = Columns->AddChildToHorizontalBox(ColBox))
			{
				HS->SetVerticalAlignment(VAlign_Top);
				HS->SetPadding(FMargin(LeftPad, 0.f, 0.f, 0.f));
			}
		};
		AddColumn(TEXT("Column1SizeBox"), TEXT("SectionsBox"), 0.f);
		AddColumn(TEXT("Column2SizeBox"), TEXT("SectionsBox2"), 16.f);

		Tree->RootWidget = Root;
		if (!CompileAndSaveWBP(WBP_StatsPanel)) return false;
		if (UCharacterStatsPanelWidget* CDO = Cast<UCharacterStatsPanelWidget>(WBP_StatsPanel->GeneratedClass->GetDefaultObject()))
		{
			FSlateBrush BoxBrush;
			if (MakeBoxBrush(TexMap.FindRef(TEXT("UI_Tooltip")), 24.f, 16.f, BoxBrush))
			{
				CDO->SectionBrush = BoxBrush;
			}
			CDO->TitleFont = MakeSerializableFont(12, true, false);
			CDO->TitleFont.OutlineSettings.OutlineSize = 1;
			CDO->TitleFont.OutlineSettings.OutlineColor = Ink;
			CDO->LineFont = MakeSerializableFont(10, false, false);
			CDO->TitleColor = Gold;
			if (!CompileAndSaveWBP(WBP_StatsPanel)) return false;
		}
	}

	// 7. WBP_InventoryScreen (UInventoryScreenWidget)
	UWidgetBlueprint* WBP_Screen = CreateFreshWidgetBlueprint(TEXT("WBP_InventoryScreen"), UInventoryScreenWidget::StaticClass());
	if (!WBP_Screen) return false;
	{
		UWidgetTree* Tree = WBP_Screen->WidgetTree;
		UCanvasPanel* Root = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));

		FSlateBrush VignetteBrush;
		if (MakeImageBrush(TexMap.FindRef(TEXT("UI_Vignette")), FVector2D(256.f, 256.f), VignetteBrush))
		{
			UImage* Vignette = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Vignette"));
			Vignette->SetBrush(VignetteBrush);
			Vignette->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(Vignette))
			{
				CS->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
				CS->SetOffsets(FMargin(0.f));
			}
		}

		UCharacterStatsPanelWidget* StatsPanel = Tree->ConstructWidget<UCharacterStatsPanelWidget>(WBP_StatsPanel->GeneratedClass.Get(), TEXT("StatsPanel"));
		StatsPanel->bIsVariable = true;
		if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(StatsPanel))
		{
			CS->SetAnchors(FAnchors(0.f, 0.5f));
			CS->SetAlignment(FVector2D(0.f, 0.5f));
			CS->SetPosition(FVector2D(ScreenMargin, 0.f));
			CS->SetAutoSize(true);
		}

		UVerticalBox* RightColumn = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RightColumn"));
		if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(RightColumn))
		{
			CS->SetAnchors(FAnchors(1.f, 0.5f));
			CS->SetAlignment(FVector2D(1.f, 0.5f));
			CS->SetPosition(FVector2D(-ScreenMargin, 0.f));
			CS->SetAutoSize(true);
		}

		UEquipPanelWidget* EquipPanel = Tree->ConstructWidget<UEquipPanelWidget>(WBP_EquipPanel->GeneratedClass.Get(), TEXT("EquipPanel"));
		EquipPanel->bIsVariable = true;
		if (UVerticalBoxSlot* VS = RightColumn->AddChildToVerticalBox(EquipPanel))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));
		}

		UBagPanelWidget* BagPanel = Tree->ConstructWidget<UBagPanelWidget>(WBP_BagPanel->GeneratedClass.Get(), TEXT("BagPanel"));
		BagPanel->bIsVariable = true;
		if (UVerticalBoxSlot* VS = RightColumn->AddChildToVerticalBox(BagPanel))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
		}

		UBorder* InfoBg = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ItemInfoBackground"));
		FSlateBrush TipBrush;
		if (MakeBoxBrush(TexMap.FindRef(TEXT("UI_Tooltip")), 24.f, 20.f, TipBrush))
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
		UTextBlock* ItemInfoText = MakeText(Tree, TEXT("ItemInfoText"), TEXT(""), 12, Parchment, false, false, true);
		InfoBg->SetContent(ItemInfoText);
		if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(InfoBg))
		{
			CS->SetAnchors(FAnchors(0.5f, 1.f));
			CS->SetAlignment(FVector2D(0.5f, 1.f));
			CS->SetPosition(FVector2D(110.f, -ScreenMargin));
			CS->SetAutoSize(true);
		}

		UItemIconWidget* CarryIcon = Tree->ConstructWidget<UItemIconWidget>(WBP_ItemIcon->GeneratedClass.Get(), TEXT("CarryIcon"));
		CarryIcon->bIsVariable = true;
		CarryIcon->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(CarryIcon))
		{
			CS->SetZOrder(100);
		}

		Tree->RootWidget = Root;
		if (!CompileAndSaveWBP(WBP_Screen)) return false;
	}

	UE_LOG(LogItemSystemWBPBuilder, Log, TEXT("Successfully built all 7 official Inventory WBP assets under /Game/UI/Inventory/!"));
	return true;
#else
	return false;
#endif
}

bool UItemSystemWBPBuilder::BuildShopWidgetBlueprints()
{
#if WITH_EDITOR
	using namespace ItemWBPBuilderInternal;

	// 用已经导入的 UI 贴图（不重新导入，免得覆盖手调过的贴图设置）
	TMap<FString, UTexture2D*> TexMap;
	for (const TCHAR* Name : { TEXT("UI_Panel"), TEXT("UI_Banner"), TEXT("UI_Divider"), TEXT("UI_Tooltip") })
	{
		const FString Path = FString::Printf(TEXT("/Game/UI/Inventory/Textures/T_%s.T_%s"), Name, Name);
		if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *Path))
		{
			TexMap.Add(Name, Tex);
		}
	}

	UWidgetBlueprint* WBP_Grid = LoadObject<UWidgetBlueprint>(nullptr, TEXT("/Game/UI/Inventory/WBP_InventoryGrid.WBP_InventoryGrid"));
	UWidgetBlueprint* WBP_InvScreen = LoadObject<UWidgetBlueprint>(nullptr, TEXT("/Game/UI/Inventory/WBP_InventoryScreen.WBP_InventoryScreen"));
	if (!WBP_Grid || !WBP_InvScreen)
	{
		UE_LOG(LogItemSystemWBPBuilder, Error, TEXT("BuildShop: 找不到 WBP_InventoryGrid / WBP_InventoryScreen，先生成背包界面"));
		return false;
	}

	// 1. WBP_ShopPanel：和背包面板同款框，标题是商人名字；说明行 + 货架网格 + 分隔线 + 买卖结果
	UWidgetBlueprint* WBP_ShopPanel = CreateFreshWidgetBlueprint(TEXT("WBP_ShopPanel"), UShopPanelWidget::StaticClass());
	if (!WBP_ShopPanel) return false;
	{
		UWidgetTree* Tree = WBP_ShopPanel->WidgetTree;
		UWidget* Root = nullptr;
		UVerticalBox* VBox = MakeFramedPanel(TexMap, Tree, TEXT("商  人"), true, Root);

		UTextBlock* Info = MakeText(Tree, TEXT("InfoText"), TEXT(""), 12, Parchment, false, false, true);
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(Info))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
		}

		UInventoryGridWidget* Grid = Tree->ConstructWidget<UInventoryGridWidget>(WBP_Grid->GeneratedClass.Get(), TEXT("Grid"));
		Grid->bIsVariable = true;
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(Grid))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
		}

		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(MakeDivider(TexMap, Tree)))
		{
			VS->SetPadding(FMargin(0.f, 12.f, 0.f, 4.f));
		}

		UTextBlock* Message = MakeText(Tree, TEXT("MessageText"), TEXT(""), 13, Gold, true, true, true);
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(Message))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
		}

		Tree->RootWidget = Root;
		if (!CompileAndSaveWBP(WBP_ShopPanel)) return false;
	}

	// 2. WBP_ShopScreen：复制当前的 WBP_InventoryScreen（保留手调过的布局），把左边的 StatsPanel 换成 ShopPanel，父类改成 UShopScreenWidget
	const FString ScreenPath = TEXT("/Game/UI/Inventory/WBP_ShopScreen.WBP_ShopScreen");
	UWidgetBlueprint* WBP_ShopScreen = LoadObject<UWidgetBlueprint>(nullptr, *ScreenPath);
	if (!WBP_ShopScreen)
	{
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		WBP_ShopScreen = Cast<UWidgetBlueprint>(AssetTools.DuplicateAsset(TEXT("WBP_ShopScreen"), TEXT("/Game/UI/Inventory"), WBP_InvScreen));
	}
	if (!WBP_ShopScreen || !WBP_ShopScreen->WidgetTree)
	{
		UE_LOG(LogItemSystemWBPBuilder, Error, TEXT("BuildShop: 复制 WBP_ShopScreen 失败"));
		return false;
	}
	{
		UWidgetTree* Tree = WBP_ShopScreen->WidgetTree;
		if (WBP_ShopScreen->ParentClass != UShopScreenWidget::StaticClass())
		{
			WBP_ShopScreen->ParentClass = UShopScreenWidget::StaticClass();
			FBlueprintEditorUtils::RefreshAllNodes(WBP_ShopScreen);
		}

		// 已有的 ShopPanel（重复执行时）先拿掉，按 StatsPanel 或旧 ShopPanel 的位置重建
		UWidget* Old = Tree->FindWidget(TEXT("StatsPanel"));
		if (!Old) Old = Tree->FindWidget(TEXT("ShopPanel"));
		UPanelWidget* Parent = Old ? Old->GetParent() : Cast<UPanelWidget>(Tree->RootWidget);
		if (!Parent)
		{
			UE_LOG(LogItemSystemWBPBuilder, Error, TEXT("BuildShop: WBP_ShopScreen 没有可放商人栏的父控件"));
			return false;
		}

		FAnchorData Layout;
		bool bAutoSize = true;
		int32 ZOrder = 0;
		bool bHasLayout = false;
		int32 ChildIndex = INDEX_NONE;
		if (Old)
		{
			if (const UCanvasPanelSlot* OldSlot = Cast<UCanvasPanelSlot>(Old->Slot))
			{
				Layout = OldSlot->GetLayout();
				bAutoSize = OldSlot->GetAutoSize();
				ZOrder = OldSlot->GetZOrder();
				bHasLayout = true;
			}
			ChildIndex = Parent->GetChildIndex(Old);
			Parent->RemoveChild(Old);
			Tree->RemoveWidget(Old);
		}

		UShopPanelWidget* ShopPanel = Tree->ConstructWidget<UShopPanelWidget>(WBP_ShopPanel->GeneratedClass.Get(), TEXT("ShopPanel"));
		ShopPanel->bIsVariable = true;
		if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(Parent))
		{
			UCanvasPanelSlot* CS = Canvas->AddChildToCanvas(ShopPanel);
			if (bHasLayout)
			{
				CS->SetLayout(Layout);
				CS->SetZOrder(ZOrder);
			}
			else
			{
				CS->SetAnchors(FAnchors(0.f, 0.5f));
				CS->SetAlignment(FVector2D(0.f, 0.5f));
				CS->SetPosition(FVector2D(ScreenMargin, 0.f));
			}
			CS->SetAutoSize(bAutoSize);
		}
		else if (ChildIndex != INDEX_NONE)
		{
			Parent->InsertChildAt(ChildIndex, ShopPanel);
		}
		else
		{
			Parent->AddChild(ShopPanel);
		}

		if (!CompileAndSaveWBP(WBP_ShopScreen)) return false;
	}

	UE_LOG(LogItemSystemWBPBuilder, Log, TEXT("Built WBP_ShopPanel + WBP_ShopScreen under /Game/UI/Inventory/"));
	return true;
#else
	return false;
#endif
}

bool UItemSystemWBPBuilder::VerifyAllInventoryWidgetBlueprints()
{
#if WITH_EDITOR
	const UItemSystemUISettings* Settings = GetDefault<UItemSystemUISettings>();
	if (!Settings)
	{
		UE_LOG(LogItemSystemWBPBuilder, Error, TEXT("Verify failed: UItemSystemUISettings::Get() is null"));
		return false;
	}

	UClass* ScreenClass = Settings->ScreenWidgetClass.LoadSynchronous();
	if (!ScreenClass || !ScreenClass->IsChildOf(UInventoryScreenWidget::StaticClass()))
	{
		UE_LOG(LogItemSystemWBPBuilder, Error, TEXT("Verify failed: ScreenWidgetClass '%s' failed to load or is not UInventoryScreenWidget"),
			*Settings->ScreenWidgetClass.ToString());
		return false;
	}

	UWorld* TempWorld = UWorld::CreateWorld(EWorldType::GamePreview, false);
	if (!TempWorld)
	{
		UE_LOG(LogItemSystemWBPBuilder, Error, TEXT("Verify failed: could not create temp world"));
		return false;
	}

	bool bAllOk = true;
	auto RequirePtr = [&bAllOk](const UObject* Ptr, const TCHAR* Label) -> bool
	{
		if (!Ptr)
		{
			UE_LOG(LogItemSystemWBPBuilder, Error, TEXT("Verify failed: null %s"), Label);
			bAllOk = false;
			return false;
		}
		return true;
	};

	UInventoryScreenWidget* Screen = CreateWidget<UInventoryScreenWidget>(TempWorld, ScreenClass);
	if (!Screen)
	{
		UE_LOG(LogItemSystemWBPBuilder, Error, TEXT("Verify failed: CreateWidget returned null for %s"), *ScreenClass->GetName());
		TempWorld->DestroyWorld(false);
		return false;
	}

	// Build Slate widget tree when Slate is initialized (e.g. Editor / AutomationTest)
	if (FSlateApplication::IsInitialized())
	{
		Screen->TakeWidget();
	}

	RequirePtr(Screen->StatsPanel, TEXT("WBP_InventoryScreen.StatsPanel"));
	RequirePtr(Screen->EquipPanel, TEXT("WBP_InventoryScreen.EquipPanel"));
	RequirePtr(Screen->BagPanel, TEXT("WBP_InventoryScreen.BagPanel"));
	RequirePtr(Screen->ItemInfoText, TEXT("WBP_InventoryScreen.ItemInfoText"));
	RequirePtr(Screen->CarryIcon, TEXT("WBP_InventoryScreen.CarryIcon"));

	if (Screen->StatsPanel)
	{
		RequirePtr(Screen->StatsPanel->SectionsBox, TEXT("WBP_CharacterStatsPanel.SectionsBox"));
		RequirePtr(Screen->StatsPanel->SectionsBox2, TEXT("WBP_CharacterStatsPanel.SectionsBox2"));
		RequirePtr(Screen->StatsPanel->SectionBrush.GetResourceObject(), TEXT("WBP_CharacterStatsPanel.SectionBrush.ResourceObject"));
		if (UBorder* PanelBg = Cast<UBorder>(Screen->StatsPanel->GetWidgetFromName(TEXT("Background"))))
		{
			RequirePtr(PanelBg->Background.GetResourceObject(), TEXT("WBP_CharacterStatsPanel.Background.ResourceObject"));
		}
		if (UTextBlock* Title = Cast<UTextBlock>(Screen->StatsPanel->GetWidgetFromName(TEXT("TitleText"))))
		{
			RequirePtr(Title->GetFont().FontObject, TEXT("WBP_CharacterStatsPanel.TitleText.FontObject"));
		}
	}

	if (Screen->BagPanel)
	{
		RequirePtr(Screen->BagPanel->Grid, TEXT("WBP_BagPanel.Grid"));
		RequirePtr(Screen->BagPanel->TitleText, TEXT("WBP_BagPanel.TitleText"));
		RequirePtr(Screen->BagPanel->GoldText, TEXT("WBP_BagPanel.GoldText"));
		if (Screen->BagPanel->TitleText)
		{
			RequirePtr(Screen->BagPanel->TitleText->GetFont().FontObject, TEXT("WBP_BagPanel.TitleText.FontObject"));
		}
		if (Screen->BagPanel->GoldText)
		{
			RequirePtr(Screen->BagPanel->GoldText->GetFont().FontObject, TEXT("WBP_BagPanel.GoldText.FontObject"));
		}
		if (UBorder* PanelBg = Cast<UBorder>(Screen->BagPanel->GetWidgetFromName(TEXT("Background"))))
		{
			RequirePtr(PanelBg->Background.GetResourceObject(), TEXT("WBP_BagPanel.Background.ResourceObject"));
		}
		if (Screen->BagPanel->Grid)
		{
			RequirePtr(Screen->BagPanel->Grid->GridCanvas, TEXT("WBP_InventoryGrid.GridCanvas"));
			RequirePtr(Screen->BagPanel->Grid->GridSizeBox, TEXT("WBP_InventoryGrid.GridSizeBox"));
			RequirePtr(Screen->BagPanel->Grid->ItemWidgetClass.Get(), TEXT("WBP_InventoryGrid.ItemWidgetClass"));
		}
	}

	if (Screen->EquipPanel)
	{
		if (UBorder* PanelBg = Cast<UBorder>(Screen->EquipPanel->GetWidgetFromName(TEXT("Background"))))
		{
			RequirePtr(PanelBg->Background.GetResourceObject(), TEXT("WBP_EquipPanel.Background.ResourceObject"));
		}
		const TPair<const TCHAR*, UEquipSlotWidget*> Slots[] = {
			{ TEXT("Slot_Head"), Screen->EquipPanel->Slot_Head },
			{ TEXT("Slot_Neck"), Screen->EquipPanel->Slot_Neck },
			{ TEXT("Slot_MainHand"), Screen->EquipPanel->Slot_MainHand },
			{ TEXT("Slot_Body"), Screen->EquipPanel->Slot_Body },
			{ TEXT("Slot_SubHand"), Screen->EquipPanel->Slot_SubHand },
			{ TEXT("Slot_Wrist"), Screen->EquipPanel->Slot_Wrist },
			{ TEXT("Slot_Finger1"), Screen->EquipPanel->Slot_Finger1 },
			{ TEXT("Slot_Belt"), Screen->EquipPanel->Slot_Belt },
			{ TEXT("Slot_Finger2"), Screen->EquipPanel->Slot_Finger2 },
			{ TEXT("Slot_Feet"), Screen->EquipPanel->Slot_Feet }
		};
		for (const auto& Pair : Slots)
		{
			if (RequirePtr(Pair.Value, Pair.Key))
			{
				RequirePtr(Pair.Value->Frame, *FString::Printf(TEXT("%s.Frame"), Pair.Key));
				if (Pair.Value->Frame)
				{
					RequirePtr(Pair.Value->Frame->Background.GetResourceObject(), *FString::Printf(TEXT("%s.Frame.Background.ResourceObject"), Pair.Key));
				}
				RequirePtr(Pair.Value->Icon, *FString::Printf(TEXT("%s.Icon"), Pair.Key));
				RequirePtr(Pair.Value->Placeholder, *FString::Printf(TEXT("%s.Placeholder"), Pair.Key));
				RequirePtr(Pair.Value->SilhouetteTexture, *FString::Printf(TEXT("%s.SilhouetteTexture"), Pair.Key));
			}
		}
	}

	if (Screen->ItemInfoText)
	{
		RequirePtr(Screen->ItemInfoText->GetFont().FontObject, TEXT("WBP_InventoryScreen.ItemInfoText.FontObject"));
	}
	if (UBorder* TipBg = Cast<UBorder>(Screen->GetWidgetFromName(TEXT("ItemInfoBackground"))))
	{
		RequirePtr(TipBg->Background.GetResourceObject(), TEXT("WBP_InventoryScreen.ItemInfoBackground.ResourceObject"));
	}

	if (Screen->CarryIcon)
	{
		RequirePtr(Screen->CarryIcon->Icon, TEXT("WBP_ItemIcon.Icon"));
		RequirePtr(Screen->CarryIcon->Frame, TEXT("WBP_ItemIcon.Frame"));
	}

	TempWorld->DestroyWorld(false);

	if (bAllOk)
	{
		UE_LOG(LogItemSystemWBPBuilder, Display, TEXT("ALL_WBP_RUNTIME_BINDWIDGETS_VERIFIED_OK (%s)"), *ScreenClass->GetPathName());
	}
	return bAllOk;
#else
	return false;
#endif
}

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FItemSystemWBPVerificationTest,
	"BasicTPS.ItemSystem.WBP",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemSystemWBPVerificationTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("All 7 official Inventory WBPs load, instantiate, and bind every BindWidget cleanly"),
		UItemSystemWBPBuilder::VerifyAllInventoryWidgetBlueprints());
	return true;
}
#endif
