#include "SkillSystemAssetBuilder.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify_PlaySound.h"
#include "Animation/AnimNotifies/AnimNotifyState_DisableRootMotion.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Blueprint/WidgetTree.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Blueprint.h"
#include "Engine/DataTable.h"
#include "Factories/AnimMontageFactory.h"
#include "Factories/BlueprintFactory.h"
#include "Sound/SoundBase.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Data/CombatTypes.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "basic_tps/Core/NotifyState/ANS_CombatActionLock.h"
#include "basic_tps/Core/NotifyState/CombatGameplayTags.h"
#include "basic_tps/Core/TableData/SkillBaseVo.h"
#include "basic_tps/Core/Utils/CombatCalculator.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Styling/SlateTypes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Character/MonsterCharacter.h"
#include "basic_tps/Core/CharacterLevel/CharacterLevelSubsystem.h"
#include "basic_tps/Core/Data/MonsterDataComponent.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillSystemConfigDataAsset.h"
#include "basic_tps/Core/SkillSystem/SkillSystemSettings.h"
#include "basic_tps/Core/SkillSystem/UI/SkillNodeCardWidget.h"
#include "basic_tps/Core/SkillSystem/UI/SkillRuneCardWidget.h"
#include "basic_tps/Core/SkillSystem/UI/SkillScreenWidget.h"
#include "basic_tps/Core/SkillSystem/UI/SkillSlotTabWidget.h"
#include "basic_tps/Core/CharacterLevel/CharacterLevelRow.h"
#include "basic_tps/Core/TableData/MonsterBaseVo.h"
#include "basic_tps/Core/UI/CombatHUDWidget.h"
#include "basic_tps/Core/UI/CombatHUDSkillSlotWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkillSystemBuilder, Log, All);

namespace SkillWBPBuilderInternal
{
	const FLinearColor Gold(0.92f, 0.78f, 0.44f, 1.0f);
	const FLinearColor Parchment(0.88f, 0.83f, 0.70f, 1.0f);
	const FLinearColor SubText(0.66f, 0.61f, 0.50f, 1.0f);
	const FLinearColor Ink(0.03f, 0.02f, 0.01f, 1.0f);
	const FLinearColor PanelBgFallback(0.04f, 0.035f, 0.028f, 0.96f);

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

	static UTexture2D* LoadUITex(const TCHAR* AssetPath)
	{
		return LoadObject<UTexture2D>(nullptr, AssetPath);
	}

	static bool MakeBoxBrush(UTexture2D* Tex, float MarginPx, float DrawCorner, FSlateBrush& Out)
	{
		if (!Tex) return false;
		int32 TexW = Tex->GetSizeX();
		int32 TexH = Tex->GetSizeY();
		if (TexW <= 0 || TexH <= 0)
		{
			const FIntPoint Imp = Tex->GetImportedSize();
			TexW = Imp.X;
			TexH = Imp.Y;
		}
		if (TexW <= 0 || TexH <= 0)
		{
			TexW = Tex->Source.GetSizeX();
			TexH = Tex->Source.GetSizeY();
		}
		if (TexW <= 0 || TexH <= 0) return false;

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

	static bool MakeImageBrush(UTexture2D* Tex, const FVector2D& Size, FSlateBrush& Out)
	{
		if (!Tex) return false;
		Out = FSlateBrush();
		Out.SetResourceObject(Tex);
		Out.DrawAs = ESlateBrushDrawType::Image;
		Out.ImageSize = Size;
		return true;
	}

	static FSlateFontInfo MakeRobotoFont(int32 Size, bool bBold, bool bOutline)
	{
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
		bool bBold = false, bool bOutline = false, bool bVar = false, bool bAutoWrap = false)
	{
		UTextBlock* T = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		T->bIsVariable = bVar;
		T->SetText(FText::FromString(Str));
		T->SetFont(MakeRobotoFont(Size, bBold, bOutline));
		T->SetColorAndOpacity(FSlateColor(Color));
		T->SetShadowOffset(FVector2D(1.0f, 1.0f));
		T->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.80f));
		T->SetAutoWrapText(bAutoWrap);
		return T;
	}

	static void StyleMedievalButton(UButton* Btn, UTexture2D* SlotTex, bool bTransparentHitArea = false)
	{
		FButtonStyle Style = Btn->GetStyle();
		if (bTransparentHitArea)
		{
			FSlateBrush Empty;
			Empty.DrawAs = ESlateBrushDrawType::NoDrawType;
			Style.Normal = Empty;
			Style.Hovered = Empty;
			Style.Pressed = Empty;
			Style.Disabled = Empty;
			Style.NormalPadding = FMargin(0.0f);
			Style.PressedPadding = FMargin(0.0f);
		}
		else
		{
			FSlateBrush NormalBrush;
			if (!MakeBoxBrush(SlotTex, 20.0f, 14.0f, NormalBrush))
			{
				NormalBrush.DrawAs = ESlateBrushDrawType::Box;
			}
			NormalBrush.TintColor = FSlateColor(FLinearColor(0.75f, 0.62f, 0.36f, 1.0f));

			FSlateBrush HoverBrush = NormalBrush;
			HoverBrush.TintColor = FSlateColor(FLinearColor(1.0f, 0.88f, 0.56f, 1.0f));

			FSlateBrush PressBrush = NormalBrush;
			PressBrush.TintColor = FSlateColor(FLinearColor(0.58f, 0.46f, 0.24f, 1.0f));

			FSlateBrush DisabledBrush = NormalBrush;
			DisabledBrush.TintColor = FSlateColor(FLinearColor(0.32f, 0.30f, 0.28f, 0.80f));

			Style.Normal = NormalBrush;
			Style.Hovered = HoverBrush;
			Style.Pressed = PressBrush;
			Style.Disabled = DisabledBrush;
			Style.NormalPadding = FMargin(10.0f, 6.0f);
			Style.PressedPadding = FMargin(10.0f, 7.0f, 10.0f, 5.0f);
		}
		Btn->SetStyle(Style);
	}

	static UWidgetBlueprint* CreateFreshWBP(const FString& AssetName, UClass* ParentClass)
	{
		const FString PackageName = FString::Printf(TEXT("/Game/UI/Skill/%s"), *AssetName);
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

	static void RegisterAllWidgetGuids(UWidgetBlueprint* WBP)
	{
		if (!WBP || !WBP->WidgetTree) return;
		TArray<UWidget*> AllWidgets;
		WBP->WidgetTree->GetAllWidgets(AllWidgets);
		for (UWidget* W : AllWidgets)
		{
			if (W && !WBP->WidgetVariableNameToGuidMap.Contains(W->GetFName()))
			{
				WBP->OnVariableAdded(W->GetFName());
			}
		}
	}

	static bool CompileAndSaveWBP(UWidgetBlueprint* WBP)
	{
		if (!WBP) return false;
		RegisterAllWidgetGuids(WBP);
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
		FKismetEditorUtilities::CompileBlueprint(WBP, EBlueprintCompileOptions::SkipGarbageCollection);
		if (WBP->Status == BS_Error)
		{
			UE_LOG(LogSkillSystemBuilder, Error, TEXT("WidgetBlueprint %s compiled with ERRORS!"), *WBP->GetName());
			return false;
		}
		return SaveAsset(WBP);
	}
}
#endif

bool USkillSystemAssetBuilder::BuildAllSkillSystemAssets()
{
#if WITH_EDITOR
	using namespace SkillWBPBuilderInternal;

	// 1. 生成/刷新 /Game/Data/Skill/DA_SkillSystemConfig
	{
		const FString PkgName = TEXT("/Game/Data/Skill/DA_SkillSystemConfig");
		UPackage* Pkg = CreatePackage(*PkgName);
		USkillSystemConfigDataAsset* ConfigAsset = FindObject<USkillSystemConfigDataAsset>(Pkg, TEXT("DA_SkillSystemConfig"));
		if (!ConfigAsset)
		{
			ConfigAsset = NewObject<USkillSystemConfigDataAsset>(Pkg, TEXT("DA_SkillSystemConfig"), RF_Public | RF_Standalone);
		}
		ConfigAsset->PopulateDefaults();
		if (!SaveAsset(ConfigAsset))
		{
			UE_LOG(LogSkillSystemBuilder, Error, TEXT("Failed to save DA_SkillSystemConfig"));
			return false;
		}
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("Saved /Game/Data/Skill/DA_SkillSystemConfig"));
	}

	UTexture2D* TexPanel    = LoadUITex(TEXT("/Game/UI/Inventory/Textures/T_UI_Panel.T_UI_Panel"));
	UTexture2D* TexBanner   = LoadUITex(TEXT("/Game/UI/Inventory/Textures/T_UI_Banner.T_UI_Banner"));
	UTexture2D* TexDivider  = LoadUITex(TEXT("/Game/UI/Inventory/Textures/T_UI_Divider.T_UI_Divider"));
	UTexture2D* TexSlot     = LoadUITex(TEXT("/Game/UI/Inventory/Textures/T_UI_Slot.T_UI_Slot"));
	UTexture2D* TexTooltip  = LoadUITex(TEXT("/Game/UI/Inventory/Textures/T_UI_Tooltip.T_UI_Tooltip"));
	UTexture2D* TexVignette = LoadUITex(TEXT("/Game/UI/Inventory/Textures/T_UI_Vignette.T_UI_Vignette"));
	UTexture2D* TexKeycap   = LoadUITex(TEXT("/Game/UI/HUD/Control_Hints_Keycap.Control_Hints_Keycap"));

	// 2. WBP_SkillSlotTab (USkillSlotTabWidget)
	UWidgetBlueprint* WBP_SlotTab = CreateFreshWBP(TEXT("WBP_SkillSlotTab"), USkillSlotTabWidget::StaticClass());
	if (!WBP_SlotTab) return false;
	{
		UWidgetTree* Tree = WBP_SlotTab->WidgetTree;
		UBorder* RootBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RootBorder"));
		RootBorder->bIsVariable = true;
		FSlateBrush TipBrush;
		if (MakeBoxBrush(TexTooltip, 24.0f, 16.0f, TipBrush))
		{
			RootBorder->SetBrush(TipBrush);
		}
		RootBorder->SetBrushColor(FLinearColor(0.76f, 0.72f, 0.66f, 1.0f));
		RootBorder->SetPadding(FMargin(14.0f, 10.0f));

		UButton* SelectBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SelectButton"));
		SelectBtn->bIsVariable = true;
		StyleMedievalButton(SelectBtn, TexSlot, true);
		RootBorder->SetContent(SelectBtn);

		UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TabRow"));
		SelectBtn->SetContent(Row);

		// 左侧键帽徽章
		USizeBox* KeyBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("KeyCapBox"));
		KeyBox->SetWidthOverride(58.0f);
		KeyBox->SetHeightOverride(44.0f);
		UBorder* KeyBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("KeyCapBorder"));
		FSlateBrush KeyBrush;
		if (MakeBoxBrush(TexKeycap ? TexKeycap : TexSlot, 16.0f, 12.0f, KeyBrush))
		{
			KeyBorder->SetBrush(KeyBrush);
			KeyBorder->SetBrushColor(FLinearColor::White);
		}
		KeyBorder->SetHorizontalAlignment(HAlign_Center);
		KeyBorder->SetVerticalAlignment(VAlign_Center);
		UTextBlock* KeyCapText = MakeText(Tree, TEXT("KeyCapText"), TEXT("Q"), 15, Gold, true, true, true);
		KeyCapText->SetJustification(ETextJustify::Center);
		KeyBorder->SetContent(KeyCapText);
		KeyBox->SetContent(KeyBorder);
		if (UHorizontalBoxSlot* HS = Row->AddChildToHorizontalBox(KeyBox))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(0.0f, 0.0f, 12.0f, 0.0f));
		}

		// 右侧文字信息
		UVerticalBox* InfoCol = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("InfoCol"));
		if (UHorizontalBoxSlot* HS = Row->AddChildToHorizontalBox(InfoCol))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			HS->SetVerticalAlignment(VAlign_Center);
		}

		UHorizontalBox* TopLine = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TopLine"));
		UTextBlock* SlotTitleText = MakeText(Tree, TEXT("SlotTitleText"), TEXT("突进 · 先手"), 11, SubText, false, false, true);
		if (UHorizontalBoxSlot* HS = TopLine->AddChildToHorizontalBox(SlotTitleText))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
		UTextBlock* UnlockCountText = MakeText(Tree, TEXT("UnlockCountText"), TEXT("已学 1 / 2"), 10, SubText, false, false, true);
		TopLine->AddChildToHorizontalBox(UnlockCountText);
		InfoCol->AddChildToVerticalBox(TopLine);

		UTextBlock* EquippedSkillText = MakeText(Tree, TEXT("EquippedSkillText"), TEXT("跳斩"), 14, Gold, true, true, true);
		if (UVerticalBoxSlot* VS = InfoCol->AddChildToVerticalBox(EquippedSkillText))
		{
			VS->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
		}

		Tree->RootWidget = RootBorder;
		if (!CompileAndSaveWBP(WBP_SlotTab)) return false;
	}

	// 3. WBP_SkillNodeCard (USkillNodeCardWidget)
	UWidgetBlueprint* WBP_NodeCard = CreateFreshWBP(TEXT("WBP_SkillNodeCard"), USkillNodeCardWidget::StaticClass());
	if (!WBP_NodeCard) return false;
	{
		UWidgetTree* Tree = WBP_NodeCard->WidgetTree;
		UBorder* CardBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CardBorder"));
		CardBorder->bIsVariable = true;
		FSlateBrush CardBrush;
		if (MakeBoxBrush(TexTooltip, 24.0f, 16.0f, CardBrush))
		{
			CardBorder->SetBrush(CardBrush);
		}
		CardBorder->SetBrushColor(FLinearColor(0.80f, 0.77f, 0.72f, 1.0f));
		CardBorder->SetPadding(FMargin(14.0f, 10.0f));

		UHorizontalBox* OuterRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("OuterRow"));
		CardBorder->SetContent(OuterRow);

		// 左侧主体点击区（选中查看详情）
		UButton* CardButton = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CardButton"));
		CardButton->bIsVariable = true;
		StyleMedievalButton(CardButton, TexSlot, true);
		if (UHorizontalBoxSlot* HS = OuterRow->AddChildToHorizontalBox(CardButton))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			HS->SetVerticalAlignment(VAlign_Center);
		}

		UHorizontalBox* LeftContent = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("LeftContent"));
		CardButton->SetContent(LeftContent);

		// 技能图标框
		USizeBox* IconSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("IconSizeBox"));
		IconSize->SetWidthOverride(56.0f);
		IconSize->SetHeightOverride(56.0f);
		UBorder* IconBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("IconBorder"));
		IconBorder->bIsVariable = true;
		FSlateBrush SlotBrush;
		if (MakeBoxBrush(TexSlot, 20.0f, 16.0f, SlotBrush))
		{
			IconBorder->SetBrush(SlotBrush);
		}
		IconBorder->SetBrushColor(FLinearColor(0.86f, 0.86f, 0.86f, 1.0f));
		IconBorder->SetPadding(FMargin(5.0f));

		UOverlay* IconOverlay = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("IconOverlay"));
		IconBorder->SetContent(IconOverlay);

		UImage* IconImage = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("IconImage"));
		IconImage->bIsVariable = true;
		IconImage->SetVisibility(ESlateVisibility::Collapsed);
		if (UOverlaySlot* OS = IconOverlay->AddChildToOverlay(IconImage))
		{
			OS->SetHorizontalAlignment(HAlign_Fill);
			OS->SetVerticalAlignment(VAlign_Fill);
		}
		UTextBlock* IconFallbackText = MakeText(Tree, TEXT("IconFallbackText"), TEXT("盾"), 20, Gold, true, true, true);
		IconFallbackText->SetJustification(ETextJustify::Center);
		if (UOverlaySlot* OS = IconOverlay->AddChildToOverlay(IconFallbackText))
		{
			OS->SetHorizontalAlignment(HAlign_Center);
			OS->SetVerticalAlignment(VAlign_Center);
		}
		IconSize->SetContent(IconBorder);
		if (UHorizontalBoxSlot* HS = LeftContent->AddChildToHorizontalBox(IconSize))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(0.0f, 0.0f, 14.0f, 0.0f));
		}

		// 中间文字区
		UVerticalBox* TextCol = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TextCol"));
		if (UHorizontalBoxSlot* HS = LeftContent->AddChildToHorizontalBox(TextCol))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			HS->SetVerticalAlignment(VAlign_Center);
		}

		UHorizontalBox* NameRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("NameRow"));
		UTextBlock* SkillNameText = MakeText(Tree, TEXT("SkillNameText"), TEXT("跳斩"), 15, Parchment, true, true, true);
		NameRow->AddChildToHorizontalBox(SkillNameText);
		UTextBlock* TierText = MakeText(Tree, TEXT("TierText"), TEXT("[基础]"), 11, SubText, false, false, true);
		if (UHorizontalBoxSlot* HS = NameRow->AddChildToHorizontalBox(TierText))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
		}
		TextCol->AddChildToVerticalBox(NameRow);

		UTextBlock* MetaText = MakeText(Tree, TEXT("MetaText"), TEXT("冷却 0.5秒  ·  怒气 1  ·  体力 3"), 11, SubText, false, false, true);
		if (UVerticalBoxSlot* VS = TextCol->AddChildToVerticalBox(MetaText))
		{
			VS->SetPadding(FMargin(0.0f, 3.0f, 0.0f, 3.0f));
		}

		UTextBlock* StatusText = MakeText(Tree, TEXT("StatusText"), TEXT("当前已装备"), 11, Gold, true, false, true);
		TextCol->AddChildToVerticalBox(StatusText);

		// 右侧快捷操作按钮（学习 / 装备 / 使用中）
		USizeBox* BtnSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ActionBtnSize"));
		BtnSize->SetWidthOverride(112.0f);
		BtnSize->SetHeightOverride(38.0f);
		UButton* ActionButton = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ActionButton"));
		ActionButton->bIsVariable = true;
		StyleMedievalButton(ActionButton, TexSlot, false);
		UTextBlock* ActionButtonText = MakeText(Tree, TEXT("ActionButtonText"), TEXT("学习 (1点)"), 12, Parchment, true, true, true);
		ActionButtonText->SetJustification(ETextJustify::Center);
		ActionButton->SetContent(ActionButtonText);
		BtnSize->SetContent(ActionButton);
		if (UHorizontalBoxSlot* HS = OuterRow->AddChildToHorizontalBox(BtnSize))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(12.0f, 0.0f, 0.0f, 0.0f));
		}

		Tree->RootWidget = CardBorder;
		if (!CompileAndSaveWBP(WBP_NodeCard)) return false;
	}

	// 4. WBP_SkillScreen (USkillScreenWidget)
	UWidgetBlueprint* WBP_Screen = CreateFreshWBP(TEXT("WBP_SkillScreen"), USkillScreenWidget::StaticClass());
	if (!WBP_Screen) return false;
	{
		UWidgetTree* Tree = WBP_Screen->WidgetTree;
		UCanvasPanel* Root = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));

		// 全屏暗角
		FSlateBrush VigBrush;
		if (MakeImageBrush(TexVignette, FVector2D(256.0f, 256.0f), VigBrush))
		{
			UImage* Vig = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Vignette"));
			Vig->SetBrush(VigBrush);
			Vig->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(Vig))
			{
				CS->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
				CS->SetOffsets(FMargin(0.0f));
			}
		}

		// 中央主面板容器（1060 x 720）
		USizeBox* FrameSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("MainPanelSizeBox"));
		FrameSize->SetWidthOverride(1080.0f);
		FrameSize->SetHeightOverride(720.0f);
		if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(FrameSize))
		{
			CS->SetAnchors(FAnchors(0.5f, 0.5f));
			CS->SetAlignment(FVector2D(0.5f, 0.5f));
			CS->SetPosition(FVector2D(0.0f, 0.0f));
			CS->SetAutoSize(true);
		}

		UOverlay* PanelOverlay = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("PanelOverlay"));
		FrameSize->SetContent(PanelOverlay);

		UBorder* PanelBg = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
		FSlateBrush PanelBrush;
		if (MakeBoxBrush(TexPanel, 48.0f, 48.0f, PanelBrush))
		{
			PanelBg->SetBrush(PanelBrush);
			PanelBg->SetBrushColor(FLinearColor::White);
		}
		else
		{
			PanelBg->SetBrushColor(PanelBgFallback);
		}
		PanelBg->SetPadding(FMargin(44.0f, 52.0f, 44.0f, 34.0f));
		if (UOverlaySlot* OS = PanelOverlay->AddChildToOverlay(PanelBg))
		{
			OS->SetPadding(FMargin(0.0f, 18.0f, 0.0f, 0.0f));
			OS->SetHorizontalAlignment(HAlign_Fill);
			OS->SetVerticalAlignment(VAlign_Fill);
		}

		// 顶部红色旗标标题（技  能）
		USizeBox* BannerBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BannerBox"));
		BannerBox->SetWidthOverride(240.0f);
		BannerBox->SetHeightOverride(46.0f);
		UOverlay* BannerLayers = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("BannerLayers"));
		BannerBox->SetContent(BannerLayers);
		if (TexBanner)
		{
			FSlateBrush BannerBrush;
			BannerBrush.SetResourceObject(TexBanner);
			BannerBrush.DrawAs = ESlateBrushDrawType::Box;
			BannerBrush.Margin = FMargin(40.0f / 512.0f, 0.0f, 40.0f / 512.0f, 0.0f);
			BannerBrush.ImageSize = FVector2D(313.0f, 46.0f);
			UImage* BannerImg = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("BannerImage"));
			BannerImg->SetBrush(BannerBrush);
			BannerImg->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UOverlaySlot* OS = BannerLayers->AddChildToOverlay(BannerImg))
			{
				OS->SetHorizontalAlignment(HAlign_Fill);
				OS->SetVerticalAlignment(VAlign_Fill);
			}
		}
		UTextBlock* TitleText = MakeText(Tree, TEXT("TitleText"), TEXT("技  能"), 18, Gold, true, true, false);
		if (UOverlaySlot* OS = BannerLayers->AddChildToOverlay(TitleText))
		{
			OS->SetHorizontalAlignment(HAlign_Center);
			OS->SetVerticalAlignment(VAlign_Center);
			OS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 3.0f));
		}
		if (UOverlaySlot* OS = PanelOverlay->AddChildToOverlay(BannerBox))
		{
			OS->SetHorizontalAlignment(HAlign_Center);
			OS->SetVerticalAlignment(VAlign_Top);
		}

		// 面板主体纵向布局
		UVerticalBox* MainVBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MainVBox"));
		PanelBg->SetContent(MainVBox);

		// ---- 第 1 栏：顶部技能点 + 总经验进度条 + 关闭按钮 ----
		UHorizontalBox* HeaderRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HeaderRow"));
		if (UVerticalBoxSlot* VS = MainVBox->AddChildToVerticalBox(HeaderRow))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		}

		UTextBlock* AvailablePointsText = MakeText(Tree, TEXT("AvailablePointsText"), TEXT("可用技能点：0"), 17, Gold, true, true, true);
		if (UHorizontalBoxSlot* HS = HeaderRow->AddChildToHorizontalBox(AvailablePointsText))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(0.0f, 0.0f, 24.0f, 0.0f));
		}

		UVerticalBox* ExpCol = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ExpCol"));
		if (UHorizontalBoxSlot* HS = HeaderRow->AddChildToHorizontalBox(ExpCol))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			HS->SetVerticalAlignment(VAlign_Center);
		}
		UTextBlock* TotalExpText = MakeText(Tree, TEXT("TotalExpText"), TEXT("总技能经验：0   ·   距下一点技能点：0 / 400"), 12, Parchment, false, false, true);
		ExpCol->AddChildToVerticalBox(TotalExpText);

		USizeBox* BarSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ExpBarSize"));
		BarSize->SetHeightOverride(10.0f);
		UProgressBar* ExpBar = Tree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("ExpProgressBar"));
		ExpBar->bIsVariable = true;
		ExpBar->SetPercent(0.0f);
		ExpBar->SetFillColorAndOpacity(FLinearColor(0.88f, 0.68f, 0.24f, 1.0f));
		BarSize->SetContent(ExpBar);
		if (UVerticalBoxSlot* VS = ExpCol->AddChildToVerticalBox(BarSize))
		{
			VS->SetPadding(FMargin(0.0f, 5.0f, 0.0f, 0.0f));
		}

		USizeBox* CloseBtnSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CloseBtnSize"));
		CloseBtnSize->SetWidthOverride(76.0f);
		CloseBtnSize->SetHeightOverride(34.0f);
		UButton* CloseBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CloseButton"));
		CloseBtn->bIsVariable = true;
		StyleMedievalButton(CloseBtn, TexSlot, false);
		UTextBlock* CloseText = MakeText(Tree, TEXT("CloseButtonText"), TEXT("关闭"), 12, Parchment, true, true, false);
		CloseText->SetJustification(ETextJustify::Center);
		CloseBtn->SetContent(CloseText);
		CloseBtnSize->SetContent(CloseBtn);
		if (UHorizontalBoxSlot* HS = HeaderRow->AddChildToHorizontalBox(CloseBtnSize))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(20.0f, 0.0f, 0.0f, 0.0f));
		}

		// ---- 第 2 栏：动态技能槽位标签容器（由 DA_SkillSystemConfig::SlotCatalogs 数组驱动） ----
		UHorizontalBox* SlotTabsBox = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SlotTabsBox"));
		SlotTabsBox->bIsVariable = true;
		if (UVerticalBoxSlot* VS = MainVBox->AddChildToVerticalBox(SlotTabsBox))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
		}

		// 分隔线
		{
			USizeBox* DivBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DividerBox"));
			DivBox->SetHeightOverride(16.0f);
			FSlateBrush DivBrush;
			if (MakeImageBrush(TexDivider, FVector2D(512.0f, 20.0f), DivBrush))
			{
				UImage* DivImg = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DividerImage"));
				DivImg->SetBrush(DivBrush);
				DivImg->SetVisibility(ESlateVisibility::HitTestInvisible);
				DivBox->SetContent(DivImg);
			}
			if (UVerticalBoxSlot* VS = MainVBox->AddChildToVerticalBox(DivBox))
			{
				VS->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 10.0f));
			}
		}

		// ---- 第 3 栏：下半区左右分栏（左：当前键位技能池列表；右：技能详情与学习/装备操作） ----
		UHorizontalBox* BodyRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("BodyRow"));
		if (UVerticalBoxSlot* VS = MainVBox->AddChildToVerticalBox(BodyRow))
		{
			VS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetVerticalAlignment(VAlign_Fill);
		}

		// 左列：该键位可选技能列表
		UVerticalBox* LeftCol = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LeftSkillListCol"));
		if (UHorizontalBoxSlot* HS = BodyRow->AddChildToHorizontalBox(LeftCol))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			HS->SetPadding(FMargin(0.0f, 0.0f, 18.0f, 0.0f));
		}

		UTextBlock* SelectedSlotHeaderText = MakeText(Tree, TEXT("SelectedSlotHeaderText"), TEXT("[Q] 键位可选技能"), 14, Gold, true, true, true);
		if (UVerticalBoxSlot* VS = LeftCol->AddChildToVerticalBox(SelectedSlotHeaderText))
		{
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
		}

		UScrollBox* SkillScroll = Tree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("SkillListScroll"));
		SkillScroll->SetAlwaysShowScrollbar(false);
		if (UVerticalBoxSlot* VS = LeftCol->AddChildToVerticalBox(SkillScroll))
		{
			VS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}

		UVerticalBox* SkillListBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SkillListBox"));
		SkillListBox->bIsVariable = true;
		SkillScroll->AddChild(SkillListBox);

		// 右列：技能详情与学习/装备区（360px 宽，使用 UI_Tooltip 九宫格框）
		USizeBox* DetailSizeBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DetailSizeBox"));
		DetailSizeBox->SetWidthOverride(360.0f);
		if (UHorizontalBoxSlot* HS = BodyRow->AddChildToHorizontalBox(DetailSizeBox))
		{
			HS->SetVerticalAlignment(VAlign_Fill);
		}

		UBorder* DetailBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DetailBackground"));
		FSlateBrush DetailBrush;
		if (MakeBoxBrush(TexTooltip, 24.0f, 18.0f, DetailBrush))
		{
			DetailBorder->SetBrush(DetailBrush);
			DetailBorder->SetBrushColor(FLinearColor::White);
		}
		else
		{
			DetailBorder->SetBrushColor(PanelBgFallback);
		}
		DetailBorder->SetPadding(FMargin(22.0f, 18.0f));
		DetailSizeBox->SetContent(DetailBorder);

		UVerticalBox* DetailVBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DetailVBox"));
		DetailBorder->SetContent(DetailVBox);

		UTextBlock* DetailSkillNameText = MakeText(Tree, TEXT("DetailSkillNameText"), TEXT("跳斩"), 18, Gold, true, true, true);
		DetailVBox->AddChildToVerticalBox(DetailSkillNameText);

		UTextBlock* DetailTierText = MakeText(Tree, TEXT("DetailTierText"), TEXT("归属键位：[Q]  ·  阶位：基础  ·  仅学习激活（无升级）"), 11, SubText, false, false, true, true);
		if (UVerticalBoxSlot* VS = DetailVBox->AddChildToVerticalBox(DetailTierText))
		{
			VS->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 10.0f));
		}

		UTextBlock* DetailMetaText = MakeText(Tree, TEXT("DetailMetaText"), TEXT("冷却：0.5秒 | 怒气：1 | 体力：3"), 12, Parchment, true, false, true, true);
		if (UVerticalBoxSlot* VS = DetailVBox->AddChildToVerticalBox(DetailMetaText))
		{
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		}

		UTextBlock* DetailDescText = MakeText(Tree, TEXT("DetailDescText"), TEXT("技能说明"), 13, Parchment, false, false, true, true);
		if (UVerticalBoxSlot* VS = DetailVBox->AddChildToVerticalBox(DetailDescText))
		{
			VS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		}

		UTextBlock* DetailCostText = MakeText(Tree, TEXT("DetailCostText"), TEXT("学习消耗：1 点技能点"), 12, Gold, true, false, true, true);
		if (UVerticalBoxSlot* VS = DetailVBox->AddChildToVerticalBox(DetailCostText))
		{
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
		}

		UTextBlock* DetailHintText = MakeText(Tree, TEXT("DetailHintText"), TEXT(""), 11, SubText, false, false, true, true);
		if (UVerticalBoxSlot* VS = DetailVBox->AddChildToVerticalBox(DetailHintText))
		{
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
		}

		USizeBox* DetailBtnSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DetailActionBtnSize"));
		DetailBtnSize->SetHeightOverride(44.0f);
		UButton* DetailActionBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("DetailActionButton"));
		DetailActionBtn->bIsVariable = true;
		StyleMedievalButton(DetailActionBtn, TexSlot, false);
		UTextBlock* DetailActionBtnText = MakeText(Tree, TEXT("DetailActionButtonText"), TEXT("学习并激活"), 14, Gold, true, true, true);
		DetailActionBtnText->SetJustification(ETextJustify::Center);
		DetailActionBtn->SetContent(DetailActionBtnText);
		DetailBtnSize->SetContent(DetailActionBtn);
		DetailVBox->AddChildToVerticalBox(DetailBtnSize);

		// 底部说明条
		UTextBlock* FooterHint = MakeText(Tree, TEXT("FooterHintText"),
			TEXT("[K] / [Esc] 关闭   ·   击杀怪物获得总技能经验并自动转化为技能点   ·   已学技能仅需激活，无升级，可随时在所属键位免费切换"),
			11, SubText, false, false, false);
		FooterHint->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* VS = MainVBox->AddChildToVerticalBox(FooterHint))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.0f, 12.0f, 0.0f, 0.0f));
		}

		Tree->RootWidget = Root;
		if (!CompileAndSaveWBP(WBP_Screen)) return false;
		if (USkillScreenWidget* CDO = Cast<USkillScreenWidget>(WBP_Screen->GeneratedClass->GetDefaultObject()))
		{
			CDO->SkillSlotTabClass = WBP_SlotTab->GeneratedClass.Get();
			CDO->SkillNodeCardClass = WBP_NodeCard->GeneratedClass.Get();
			if (!CompileAndSaveWBP(WBP_Screen)) return false;
		}
	}

	UE_LOG(LogSkillSystemBuilder, Display, TEXT("Successfully built DA_SkillSystemConfig and all 3 Skill WBP assets!"));
	return true;
#else
	return false;
#endif
}

bool USkillSystemAssetBuilder::BuildCharacterLevelAndSkillV5Assets()
{
#if WITH_EDITOR
	using namespace SkillWBPBuilderInternal;

	auto FindAnyTextFont = [](UWidgetTree* InTree, int32 FallbackSize) -> FSlateFontInfo
	{
		if (InTree)
		{
			TArray<UWidget*> AllWidgets;
			InTree->GetAllWidgets(AllWidgets);
			for (UWidget* W : AllWidgets)
			{
				if (const UTextBlock* TB = Cast<UTextBlock>(W))
				{
					const FSlateFontInfo ExistingFont = TB->GetFont();
					if (ExistingFont.HasValidFont())
					{
						return ExistingFont;
					}
				}
			}
		}
		return MakeRobotoFont(FallbackSize, false, false);
	};

	// 1. 创建 / 更新 /Game/TableData/DT_CharacterLevel
	{
		const FString PkgName = TEXT("/Game/TableData/DT_CharacterLevel");
		UPackage* Pkg = CreatePackage(*PkgName);
		UDataTable* Table = FindObject<UDataTable>(Pkg, TEXT("DT_CharacterLevel"));
		if (!Table)
		{
			Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/TableData/DT_CharacterLevel.DT_CharacterLevel"));
		}
		if (!Table)
		{
			Table = NewObject<UDataTable>(Pkg, TEXT("DT_CharacterLevel"), RF_Public | RF_Standalone);
			Table->RowStruct = FCharacterLevelRow::StaticStruct();
		}
		if (!Table)
		{
			UE_LOG(LogSkillSystemBuilder, Error, TEXT("创建 DT_CharacterLevel 失败"));
			return false;
		}
		Table->Modify();
		Table->EmptyTable();
		const TArray<FCharacterLevelRow> DefaultRows = UCharacterLevelSubsystem::BuildDefaultLevelRows();
		for (const FCharacterLevelRow& Row : DefaultRows)
		{
			const FName RowName(*FString::Printf(TEXT("Lv%02d"), Row.Level));
			Table->AddRow(RowName, Row);
		}
		if (!SaveAsset(Table))
		{
			UE_LOG(LogSkillSystemBuilder, Error, TEXT("保存 DT_CharacterLevel 失败"));
			return false;
		}
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("已保存 DT_CharacterLevel（%d 行）"), DefaultRows.Num());
	}

	// 2. 更新 DA_SkillSystemConfig 中 8 个技能的解锁等级与专属图标（/Game/UI/Menu/Art/T_*）
	if (USkillSystemConfigDataAsset* ConfigAsset = LoadObject<USkillSystemConfigDataAsset>(nullptr,
		TEXT("/Game/Data/Skill/DA_SkillSystemConfig.DA_SkillSystemConfig")))
	{
		static const TMap<int32, int32> UnlockLevelMap = {
			{ 100004, 1 }, // 重击
			{ 100011, 4 }, // 旋风斩
			{ 100010, 1 }, // 跳斩
			{ 200010, 13 }, // 投掷飞斧
			{ 100012, 2 }, // 惩戒律令
			{ 100014, 7 }, // 裁决律令
			{ 100013, 5 }, // 神圣护盾
			{ 100015, 8 }, // 风暴战旗
		};
		static const TMap<int32, const TCHAR*> IconPathMap = {
			{ 100004, TEXT("/Game/UI/Menu/Art/T_HeavyBlow.T_HeavyBlow") },
			{ 100011, TEXT("/Game/UI/Menu/Art/T_Cyclone.T_Cyclone") },
			{ 100010, TEXT("/Game/UI/Menu/Art/T_Leap.T_Leap") },
			{ 200010, TEXT("/Game/UI/Skill/Art/T_Skill_ThrowingAxe.T_Skill_ThrowingAxe") },
			{ 100012, TEXT("/Game/UI/Menu/Art/T_Edict.T_Edict") },
			{ 100014, TEXT("/Game/UI/Menu/Art/T_Judgement.T_Judgement") },
			{ 100013, TEXT("/Game/UI/Menu/Art/T_Ward.T_Ward") },
			{ 100015, TEXT("/Game/UI/Menu/Art/T_Tempest.T_Tempest") },
		};
		ConfigAsset->Modify();
		for (FSkillSlotCatalog& Catalog : ConfigAsset->SlotCatalogs)
		{
			for (FSkillUnlockEntry& Entry : Catalog.Skills)
			{
				if (const int32* Lv = UnlockLevelMap.Find(Entry.SkillID))
				{
					Entry.UnlockLevel = *Lv;
				}
				if (const TCHAR* const* IconPath = IconPathMap.Find(Entry.SkillID))
				{
					if (Entry.Icon.IsNull())
					{
						Entry.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(*IconPath));
					}
				}
			}
		}
		SaveAsset(ConfigAsset);
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("已更新 DA_SkillSystemConfig 技能解锁等级与图标"));
	}

	// 公共暗黑3 风格样式工具（沿用 /Game/UI/Menu/Art/ 暗青 + 鎏金视觉体系）
	UTexture2D* TexShroud     = LoadUITex(TEXT("/Game/UI/Menu/Art/T_Shroud.T_Shroud"));
	UTexture2D* TexPlate      = LoadUITex(TEXT("/Game/UI/Menu/Art/T_Plate.T_Plate"));
	UTexture2D* TexSection    = LoadUITex(TEXT("/Game/UI/Menu/Art/T_Section.T_Section"));
	UTexture2D* TexTile       = LoadUITex(TEXT("/Game/UI/Menu/Art/T_Tile.T_Tile"));
	UTexture2D* TexSocketWell = LoadUITex(TEXT("/Game/UI/Menu/Art/T_SocketWell.T_SocketWell"));
	UTexture2D* TexDivider    = LoadUITex(TEXT("/Game/UI/Inventory/Textures/T_UI_Divider.T_UI_Divider"));

	const FLinearColor D3Gold(0.94f, 0.76f, 0.45f, 1.0f);
	const FLinearColor D3Parchment(0.91f, 0.924f, 0.88f, 1.0f);
	const FLinearColor D3Jade(0.336f, 0.822f, 0.79f, 1.0f);
	const FLinearColor D3Muted(0.48f, 0.56f, 0.58f, 1.0f);
	const FLinearColor D3PanelBg(0.036f, 0.062f, 0.072f, 0.96f);
	const FLinearColor D3SectionBg(0.028f, 0.052f, 0.062f, 0.88f);
	const FLinearColor D3CardBg(0.062f, 0.110f, 0.126f, 0.92f);

	auto MakeObsidianBoxBrush = [](UTexture2D* Tex, float MarginRatio, const FLinearColor& FallbackTint) -> FSlateBrush
	{
		FSlateBrush B;
		if (Tex)
		{
			B.SetResourceObject(Tex);
			B.DrawAs = ESlateBrushDrawType::Box;
			B.Margin = FMargin(MarginRatio);
			B.TintColor = FSlateColor(FLinearColor::White);
		}
		else
		{
			B.DrawAs = ESlateBrushDrawType::RoundedBox;
			B.OutlineSettings.CornerRadii = FVector4(6.0f, 6.0f, 6.0f, 6.0f);
			B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			B.OutlineSettings.Width = 1.0f;
			B.OutlineSettings.Color = FSlateColor(FLinearColor(0.55f, 0.46f, 0.28f, 0.45f));
			B.TintColor = FSlateColor(FallbackTint);
		}
		return B;
	};

	auto MakeCardButtonStyle = [](bool bAccentGold) -> FButtonStyle
	{
		FButtonStyle S;
		FSlateBrush NormalB, HoverB, PressB, DisB;
		if (bAccentGold)
		{
			NormalB.DrawAs = ESlateBrushDrawType::RoundedBox;
			NormalB.OutlineSettings.CornerRadii = FVector4(5.0f, 5.0f, 5.0f, 5.0f);
			NormalB.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			NormalB.OutlineSettings.Width = 1.5f;
			NormalB.OutlineSettings.Color = FSlateColor(FLinearColor(0.94f, 0.76f, 0.45f, 0.85f));
			NormalB.TintColor = FSlateColor(FLinearColor(0.20f, 0.16f, 0.08f, 0.95f));

			HoverB = NormalB;
			HoverB.TintColor = FSlateColor(FLinearColor(0.30f, 0.23f, 0.11f, 0.98f));

			PressB = NormalB;
			PressB.TintColor = FSlateColor(FLinearColor(0.15f, 0.12f, 0.06f, 0.98f));

			DisB = NormalB;
			DisB.OutlineSettings.Color = FSlateColor(FLinearColor(0.35f, 0.42f, 0.44f, 0.40f));
			DisB.TintColor = FSlateColor(FLinearColor(0.06f, 0.08f, 0.09f, 0.72f));
		}
		else
		{
			NormalB.DrawAs = ESlateBrushDrawType::NoDrawType;
			HoverB.DrawAs = ESlateBrushDrawType::RoundedBox;
			HoverB.OutlineSettings.CornerRadii = FVector4(5.0f, 5.0f, 5.0f, 5.0f);
			HoverB.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			HoverB.OutlineSettings.Width = 1.0f;
			HoverB.OutlineSettings.Color = FSlateColor(FLinearColor(0.94f, 0.76f, 0.45f, 0.48f));
			HoverB.TintColor = FSlateColor(FLinearColor(0.94f, 0.76f, 0.45f, 0.09f));

			PressB = HoverB;
			PressB.TintColor = FSlateColor(FLinearColor(0.94f, 0.76f, 0.45f, 0.17f));
			DisB.DrawAs = ESlateBrushDrawType::NoDrawType;
		}
		S.SetNormal(NormalB);
		S.SetHovered(HoverB);
		S.SetPressed(PressB);
		S.SetDisabled(DisB);
		S.SetNormalPadding(FMargin(0.0f));
		S.SetPressedPadding(FMargin(0.0f));
		return S;
	};

	auto MakeSubtleButtonStyle = []() -> FButtonStyle
	{
		FButtonStyle S;
		FSlateBrush N;
		N.DrawAs = ESlateBrushDrawType::RoundedBox;
		N.OutlineSettings.CornerRadii = FVector4(5.0f, 5.0f, 5.0f, 5.0f);
		N.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		N.OutlineSettings.Width = 1.0f;
		N.OutlineSettings.Color = FSlateColor(FLinearColor(0.46f, 0.56f, 0.58f, 0.45f));
		N.TintColor = FSlateColor(FLinearColor(0.065f, 0.11f, 0.125f, 0.90f));
		FSlateBrush H = N;
		H.OutlineSettings.Color = FSlateColor(FLinearColor(0.94f, 0.76f, 0.45f, 0.75f));
		H.TintColor = FSlateColor(FLinearColor(0.11f, 0.18f, 0.20f, 0.96f));
		FSlateBrush P = N;
		P.TintColor = FSlateColor(FLinearColor(0.045f, 0.08f, 0.095f, 0.96f));
		S.SetNormal(N);
		S.SetHovered(H);
		S.SetPressed(P);
		S.SetDisabled(N);
		S.SetNormalPadding(FMargin(0.0f));
		S.SetPressedPadding(FMargin(0.0f));
		return S;
	};

	auto LoadOrResetWBP = [](const TCHAR* AssetName, UClass* ParentClass) -> UWidgetBlueprint*
	{
		const FString FullPath = FString::Printf(TEXT("/Game/UI/Skill/%s.%s"), AssetName, AssetName);
		UWidgetBlueprint* WBP = LoadObject<UWidgetBlueprint>(nullptr, *FullPath);
		if (!WBP)
		{
			WBP = CreateFreshWBP(AssetName, ParentClass);
		}
		if (!WBP || !WBP->WidgetTree)
		{
			return nullptr;
		}
		WBP->Modify();
		if (WBP->ParentClass != ParentClass)
		{
			WBP->ParentClass = ParentClass;
		}
		TArray<UWidget*> OldWidgets;
		WBP->WidgetTree->GetAllWidgets(OldWidgets);
		WBP->WidgetTree->RootWidget = nullptr;
		for (UWidget* Old : OldWidgets)
		{
			if (Old)
			{
				WBP->OnVariableRemoved(Old->GetFName());
				WBP->WidgetTree->RemoveWidget(Old);
				Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			}
		}
		WBP->WidgetVariableNameToGuidMap.Reset();
		return WBP;
	};

	auto BindVar = [](UWidgetBlueprint* WBP, UWidget* W)
	{
		if (WBP && W)
		{
			W->bIsVariable = true;
			WBP->OnVariableAdded(W->GetFName());
		}
	};

	auto AddText = [&BindVar](UWidgetBlueprint* WBP, FName Name, const FString& Str, int32 Size, const FLinearColor& Color,
		bool bBold = false, bool bOutline = false, bool bVar = false, bool bAutoWrap = false) -> UTextBlock*
	{
		UTextBlock* T = WBP->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		T->SetText(FText::FromString(Str));
		T->SetFont(MakeRobotoFont(Size, bBold, bOutline));
		T->SetColorAndOpacity(FSlateColor(Color));
		T->SetAutoWrapText(bAutoWrap);
		T->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (bVar)
		{
			BindVar(WBP, T);
		}
		return T;
	};

	// 3A. 重建 WBP_SkillSlotTab（暗黑3 总览页大卡片：左键 / 右键 / Q / E / R）
	UWidgetBlueprint* WBP_SlotTab = LoadOrResetWBP(TEXT("WBP_SkillSlotTab"), USkillSlotTabWidget::StaticClass());
	if (!WBP_SlotTab) return false;
	{
		UWidgetTree* Tree = WBP_SlotTab->WidgetTree;
		UBorder* RootBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RootBorder"));
		BindVar(WBP_SlotTab, RootBorder);
		RootBorder->SetBrush(MakeObsidianBoxBrush(TexTile, 0.18f, D3CardBg));
		RootBorder->SetBrushColor(D3CardBg);
		RootBorder->SetPadding(FMargin(4.0f));

		UButton* SelectBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SelectButton"));
		BindVar(WBP_SlotTab, SelectBtn);
		SelectBtn->SetStyle(MakeCardButtonStyle(false));
		RootBorder->SetContent(SelectBtn);

		UBorder* InnerPad = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InnerPad"));
		InnerPad->SetBrushColor(FLinearColor::Transparent);
		InnerPad->SetPadding(FMargin(16.0f, 14.0f));
		SelectBtn->SetContent(InnerPad);

		UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("OverviewRow"));
		InnerPad->SetContent(Row);

		// 左侧 68x68 大技能图标框
		USizeBox* IconSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("IconSizeBox"));
		IconSize->SetWidthOverride(68.0f);
		IconSize->SetHeightOverride(68.0f);
		UBorder* IconBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("IconBorder"));
		BindVar(WBP_SlotTab, IconBorder);
		IconBorder->SetBrush(MakeObsidianBoxBrush(TexSocketWell, 0.2f, D3SectionBg));
		IconBorder->SetBrushColor(FLinearColor(0.76f, 0.65f, 0.38f, 0.42f));
		IconBorder->SetPadding(FMargin(6.0f));
		UOverlay* IconOv = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("IconOverlay"));
		IconBorder->SetContent(IconOv);

		UImage* IconImg = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("IconImage"));
		BindVar(WBP_SlotTab, IconImg);
		IconImg->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UOverlaySlot* OS = IconOv->AddChildToOverlay(IconImg))
		{
			OS->SetHorizontalAlignment(HAlign_Fill);
			OS->SetVerticalAlignment(VAlign_Fill);
		}
		UTextBlock* IconFallback = AddText(WBP_SlotTab, TEXT("IconFallbackText"), TEXT("技"), 22, D3Gold, true, true, true);
		IconFallback->SetJustification(ETextJustify::Center);
		if (UOverlaySlot* OS = IconOv->AddChildToOverlay(IconFallback))
		{
			OS->SetHorizontalAlignment(HAlign_Center);
			OS->SetVerticalAlignment(VAlign_Center);
		}
		IconSize->SetContent(IconBorder);
		if (UHorizontalBoxSlot* HS = Row->AddChildToHorizontalBox(IconSize))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));
		}

		// 右侧文字三行（顶：键帽 + 主题 + 更换提示；中：大号技能名；底：所选符文）
		UVerticalBox* InfoCol = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("InfoCol"));
		if (UHorizontalBoxSlot* HS = Row->AddChildToHorizontalBox(InfoCol))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			HS->SetVerticalAlignment(VAlign_Center);
		}

		UHorizontalBox* TopLine = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TopLine"));
		UTextBlock* KeyCap = AddText(WBP_SlotTab, TEXT("KeyCapText"), TEXT("Q"), 12, D3Gold, true, true, true);
		if (UHorizontalBoxSlot* HS = TopLine->AddChildToHorizontalBox(KeyCap))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
		}
		UTextBlock* SlotTitle = AddText(WBP_SlotTab, TEXT("SlotTitleText"), TEXT("突袭"), 11, D3Muted, false, false, true);
		if (UHorizontalBoxSlot* HS = TopLine->AddChildToHorizontalBox(SlotTitle))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			HS->SetVerticalAlignment(VAlign_Center);
		}
		UTextBlock* ChangeHint = AddText(WBP_SlotTab, TEXT("ChangeHintText"), TEXT("2 / 3  更换 ›"), 11, D3Gold, false, false, true);
		if (UHorizontalBoxSlot* HS = TopLine->AddChildToHorizontalBox(ChangeHint))
		{
			HS->SetVerticalAlignment(VAlign_Center);
		}
		InfoCol->AddChildToVerticalBox(TopLine);

		UTextBlock* SkillName = AddText(WBP_SlotTab, TEXT("EquippedSkillText"), TEXT("跳斩"), 17, D3Parchment, true, true, true);
		if (UVerticalBoxSlot* VS = InfoCol->AddChildToVerticalBox(SkillName))
		{
			VS->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 4.0f));
		}

		UTextBlock* RuneLine = AddText(WBP_SlotTab, TEXT("UnlockCountText"), TEXT("◆ 崩岳"), 12, D3Gold, false, false, true);
		InfoCol->AddChildToVerticalBox(RuneLine);

		Tree->RootWidget = RootBorder;
		if (!CompileAndSaveWBP(WBP_SlotTab)) return false;
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("已重建暗黑3 风格 WBP_SkillSlotTab"));
	}

	// 3B. 重建 WBP_SkillNodeCard（暗黑3 选技页横向大图标技能卡）
	UWidgetBlueprint* WBP_NodeCard = LoadOrResetWBP(TEXT("WBP_SkillNodeCard"), USkillNodeCardWidget::StaticClass());
	if (!WBP_NodeCard) return false;
	{
		UWidgetTree* Tree = WBP_NodeCard->WidgetTree;
		UBorder* CardBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CardBorder"));
		BindVar(WBP_NodeCard, CardBorder);
		CardBorder->SetBrush(MakeObsidianBoxBrush(TexTile, 0.18f, D3CardBg));
		CardBorder->SetBrushColor(D3CardBg);
		CardBorder->SetPadding(FMargin(4.0f));

		UButton* CardBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CardButton"));
		BindVar(WBP_NodeCard, CardBtn);
		CardBtn->SetStyle(MakeCardButtonStyle(false));
		CardBorder->SetContent(CardBtn);

		UVerticalBox* Col = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TileCol"));
		CardBtn->SetContent(Col);

		USizeBox* IconSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("IconSizeBox"));
		IconSize->SetWidthOverride(58.0f);
		IconSize->SetHeightOverride(58.0f);
		UBorder* IconBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("IconBorder"));
		BindVar(WBP_NodeCard, IconBorder);
		IconBorder->SetBrush(MakeObsidianBoxBrush(TexSocketWell, 0.2f, D3SectionBg));
		IconBorder->SetBrushColor(FLinearColor(0.52f, 0.75f, 0.72f, 0.24f));
		IconBorder->SetPadding(FMargin(5.0f));
		UOverlay* IconOv = Tree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("IconOverlay"));
		IconBorder->SetContent(IconOv);

		UImage* IconImg = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("IconImage"));
		BindVar(WBP_NodeCard, IconImg);
		IconImg->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UOverlaySlot* OS = IconOv->AddChildToOverlay(IconImg))
		{
			OS->SetHorizontalAlignment(HAlign_Fill);
			OS->SetVerticalAlignment(VAlign_Fill);
		}
		UTextBlock* IconFallback = AddText(WBP_NodeCard, TEXT("IconFallbackText"), TEXT("技"), 20, D3Gold, true, true, true);
		IconFallback->SetJustification(ETextJustify::Center);
		if (UOverlaySlot* OS = IconOv->AddChildToOverlay(IconFallback))
		{
			OS->SetHorizontalAlignment(HAlign_Center);
			OS->SetVerticalAlignment(VAlign_Center);
		}
		IconSize->SetContent(IconBorder);
		if (UVerticalBoxSlot* VS = Col->AddChildToVerticalBox(IconSize))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 6.0f));
		}

		UTextBlock* NameTxt = AddText(WBP_NodeCard, TEXT("SkillNameText"), TEXT("跳斩"), 15, D3Parchment, true, true, true);
		NameTxt->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* VS = Col->AddChildToVerticalBox(NameTxt))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
		}

		UTextBlock* TierTxt = AddText(WBP_NodeCard, TEXT("TierText"), TEXT("当前已装备"), 11, D3Jade, false, false, true);
		TierTxt->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* VS = Col->AddChildToVerticalBox(TierTxt))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.0f, 3.0f, 0.0f, 2.0f));
		}

		UTextBlock* MetaTxt = AddText(WBP_NodeCard, TEXT("MetaText"), TEXT("◆ 地震"), 11, D3Gold, false, false, true);
		MetaTxt->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* VS = Col->AddChildToVerticalBox(MetaTxt))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
		}

		Tree->RootWidget = CardBorder;
		if (!CompileAndSaveWBP(WBP_NodeCard)) return false;
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("已重建暗黑3 风格 WBP_SkillNodeCard"));
	}

	// 3C. 重建 WBP_SkillRuneCard（暗黑3 选技页横向紧凑符文卡）
	UWidgetBlueprint* WBP_RuneCard = LoadOrResetWBP(TEXT("WBP_SkillRuneCard"), USkillRuneCardWidget::StaticClass());
	if (!WBP_RuneCard) return false;
	{
		UWidgetTree* Tree = WBP_RuneCard->WidgetTree;
		UBorder* CardBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CardBorder"));
		BindVar(WBP_RuneCard, CardBorder);
		CardBorder->SetBrush(MakeObsidianBoxBrush(TexTile, 0.18f, D3CardBg));
		CardBorder->SetBrushColor(D3CardBg);
		CardBorder->SetPadding(FMargin(4.0f));

		UButton* SelectBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SelectButton"));
		BindVar(WBP_RuneCard, SelectBtn);
		SelectBtn->SetStyle(MakeCardButtonStyle(false));
		CardBorder->SetContent(SelectBtn);

		UVerticalBox* VBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RuneCol"));
		SelectBtn->SetContent(VBox);

		UTextBlock* GlyphTxt = AddText(WBP_RuneCard, TEXT("RuneGlyphText"), TEXT("◆"), 18, D3Gold, true, true, true);
		GlyphTxt->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(GlyphTxt))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 4.0f));
		}

		UTextBlock* NameTxt = AddText(WBP_RuneCard, TEXT("RuneNameText"), TEXT("震地余波"), 13, D3Parchment, true, true, true);
		NameTxt->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(NameTxt))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
		}

		UTextBlock* StatusTxt = AddText(WBP_RuneCard, TEXT("StatusText"), TEXT("Lv.3 解锁"), 11, D3Muted, false, false, true);
		StatusTxt->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(StatusTxt))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 8.0f));
		}

		Tree->RootWidget = CardBorder;
		if (!CompileAndSaveWBP(WBP_RuneCard)) return false;
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("已重建暗黑3 风格 WBP_SkillRuneCard"));
	}

	// 4. 重建 WBP_SkillScreen（暗黑3 双视图舒展排版：Page 0 技能总览 / Page 1 选技与符文）
	UWidgetBlueprint* WBP_Screen = LoadOrResetWBP(TEXT("WBP_SkillScreen"), USkillScreenWidget::StaticClass());
	if (!WBP_Screen) return false;
	{
		UWidgetTree* Tree = WBP_Screen->WidgetTree;
		UCanvasPanel* Root = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));

		// 全屏暗角遮罩
		if (TexShroud)
		{
			UImage* Vig = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Vignette"));
			FSlateBrush B;
			B.SetResourceObject(TexShroud);
			B.DrawAs = ESlateBrushDrawType::Image;
			Vig->SetBrush(B);
			Vig->SetColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.92f));
			Vig->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(Vig))
			{
				CS->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
				CS->SetOffsets(FMargin(0.0f));
			}
		}

		// 居中大画布 1120 × 720（整体下移 28px 给顶部 WBP_GameMenuTabBar 留足空间）
		USizeBox* FrameSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("MainPanelSizeBox"));
		FrameSize->SetWidthOverride(1120.0f);
		FrameSize->SetHeightOverride(720.0f);
		if (UCanvasPanelSlot* CS = Root->AddChildToCanvas(FrameSize))
		{
			CS->SetAnchors(FAnchors(0.5f, 0.5f));
			CS->SetAlignment(FVector2D(0.5f, 0.5f));
			CS->SetPosition(FVector2D(0.0f, 28.0f));
			CS->SetAutoSize(true);
		}

		UBorder* PanelBg = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Background"));
		PanelBg->SetBrush(MakeObsidianBoxBrush(TexPlate, 0.14f, D3PanelBg));
		PanelBg->SetBrushColor(FLinearColor(0.85f, 0.92f, 0.94f, 0.97f));
		PanelBg->SetPadding(FMargin(38.0f, 26.0f, 38.0f, 22.0f));
		FrameSize->SetContent(PanelBg);

		UVerticalBox* MainVBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MainVBox"));
		PanelBg->SetContent(MainVBox);

		// ---- 顶部公共栏：等级徽章 + 细长经验条 + 关闭 ----
		UHorizontalBox* HeaderRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HeaderRow"));
		if (UVerticalBoxSlot* VS = MainVBox->AddChildToVerticalBox(HeaderRow))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		}

		UTextBlock* LvText = AddText(WBP_Screen, TEXT("AvailablePointsText"), TEXT("Lv.1"), 20, D3Gold, true, true, true);
		if (UHorizontalBoxSlot* HS = HeaderRow->AddChildToHorizontalBox(LvText))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(0.0f, 0.0f, 20.0f, 0.0f));
		}

		UVerticalBox* ExpCol = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ExpCol"));
		if (UHorizontalBoxSlot* HS = HeaderRow->AddChildToHorizontalBox(ExpCol))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			HS->SetVerticalAlignment(VAlign_Center);
		}
		UTextBlock* ExpText = AddText(WBP_Screen, TEXT("TotalExpText"), TEXT("经验   0 / 1500"), 11, D3Parchment, false, false, true);
		ExpCol->AddChildToVerticalBox(ExpText);

		USizeBox* BarSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ExpBarSize"));
		BarSize->SetHeightOverride(7.0f);
		UProgressBar* ExpBar = Tree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("ExpProgressBar"));
		BindVar(WBP_Screen, ExpBar);
		ExpBar->SetPercent(0.0f);
		ExpBar->SetFillColorAndOpacity(FLinearColor(0.92f, 0.72f, 0.30f, 1.0f));
		BarSize->SetContent(ExpBar);
		if (UVerticalBoxSlot* VS = ExpCol->AddChildToVerticalBox(BarSize))
		{
			VS->SetPadding(FMargin(0.0f, 5.0f, 0.0f, 0.0f));
		}

		USizeBox* CloseSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CloseBtnSize"));
		CloseSize->SetWidthOverride(72.0f);
		CloseSize->SetHeightOverride(32.0f);
		UButton* CloseBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CloseButton"));
		BindVar(WBP_Screen, CloseBtn);
		CloseBtn->SetStyle(MakeSubtleButtonStyle());
		UTextBlock* CloseTxt = AddText(WBP_Screen, TEXT("CloseButtonText"), TEXT("关闭"), 12, D3Parchment, true, false, false);
		CloseTxt->SetJustification(ETextJustify::Center);
		CloseBtn->SetContent(CloseTxt);
		CloseSize->SetContent(CloseBtn);
		if (UHorizontalBoxSlot* HS = HeaderRow->AddChildToHorizontalBox(CloseSize))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(20.0f, 0.0f, 0.0f, 0.0f));
		}

		// 分隔线
		{
			USizeBox* DivBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DividerBox"));
			DivBox->SetHeightOverride(10.0f);
			if (TexDivider)
			{
				UImage* DivImg = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DividerImage"));
				FSlateBrush DB;
				DB.SetResourceObject(TexDivider);
				DB.DrawAs = ESlateBrushDrawType::Image;
				DivImg->SetBrush(DB);
				DivImg->SetColorAndOpacity(FLinearColor(0.85f, 0.72f, 0.44f, 0.55f));
				DivImg->SetVisibility(ESlateVisibility::HitTestInvisible);
				DivBox->SetContent(DivImg);
			}
			if (UVerticalBoxSlot* VS = MainVBox->AddChildToVerticalBox(DivBox))
			{
				VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
			}
		}

		// ---- 双视图切换器（0 = 总览页，1 = 选技与符文页） ----
		UWidgetSwitcher* Switcher = Tree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("ViewSwitcher"));
		BindVar(WBP_Screen, Switcher);
		if (UVerticalBoxSlot* VS = MainVBox->AddChildToVerticalBox(Switcher))
		{
			VS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetVerticalAlignment(VAlign_Fill);
		}

		// ==================== Page 0：暗黑3 技能总览页 ====================
		UVerticalBox* OverviewPage = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OverviewPage"));
		Switcher->AddChild(OverviewPage);

		UTextBlock* MouseHeader = AddText(WBP_Screen, TEXT("MouseSectionHeader"), TEXT("鼠标技能"), 13, D3Gold, true, true, false);
		if (UVerticalBoxSlot* VS = OverviewPage->AddChildToVerticalBox(MouseHeader))
		{
			VS->SetPadding(FMargin(2.0f, 0.0f, 0.0f, 10.0f));
		}

		USizeBox* MouseRowSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("MouseRowSize"));
		MouseRowSize->SetHeightOverride(146.0f);
		UHorizontalBox* MouseSlotsBox = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MouseSlotsBox"));
		BindVar(WBP_Screen, MouseSlotsBox);
		MouseRowSize->SetContent(MouseSlotsBox);
		if (UVerticalBoxSlot* VS = OverviewPage->AddChildToVerticalBox(MouseRowSize))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 22.0f));
		}

		UTextBlock* ActionHeader = AddText(WBP_Screen, TEXT("ActionSectionHeader"), TEXT("动作技能"), 13, D3Gold, true, true, false);
		if (UVerticalBoxSlot* VS = OverviewPage->AddChildToVerticalBox(ActionHeader))
		{
			VS->SetPadding(FMargin(2.0f, 0.0f, 0.0f, 10.0f));
		}

		USizeBox* ActionRowSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ActionRowSize"));
		ActionRowSize->SetHeightOverride(146.0f);
		UHorizontalBox* ActionSlotsBox = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ActionSlotsBox"));
		BindVar(WBP_Screen, ActionSlotsBox);
		ActionRowSize->SetContent(ActionSlotsBox);
		if (UVerticalBoxSlot* VS = OverviewPage->AddChildToVerticalBox(ActionRowSize))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 22.0f));
		}

		// 底部：当前首饰战纹通栏
		UBorder* JewelryBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("JewelryRunesBorder"));
		JewelryBorder->SetBrush(MakeObsidianBoxBrush(TexSection, 0.16f, D3SectionBg));
		JewelryBorder->SetBrushColor(D3SectionBg);
		JewelryBorder->SetPadding(FMargin(20.0f, 14.0f));
		if (UVerticalBoxSlot* VS = OverviewPage->AddChildToVerticalBox(JewelryBorder))
		{
			VS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			VS->SetHorizontalAlignment(HAlign_Fill);
		}
		UVerticalBox* JewelryVBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("JewelryRunesVBox"));
		JewelryBorder->SetContent(JewelryVBox);
		UTextBlock* JewelryHeader = AddText(WBP_Screen, TEXT("JewelryRunesHeader"), TEXT("当前首饰战纹（戒指 · 项链）"), 12, D3Gold, true, false, false);
		if (UVerticalBoxSlot* VS = JewelryVBox->AddChildToVerticalBox(JewelryHeader))
		{
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		}
		UTextBlock* JewelrySummary = AddText(WBP_Screen, TEXT("JewelryRunesSummaryText"), TEXT("尚未佩戴附带战纹的首饰"), 12, D3Muted, false, false, true, true);
		JewelryVBox->AddChildToVerticalBox(JewelrySummary);

		// ==================== Page 1：暗黑3 槽位选技与符文页 ====================
		UVerticalBox* PickerPage = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PickerPage"));
		Switcher->AddChild(PickerPage);

		// 顶部槽位导航栏：‹ 返回总览　　‹ [Q] 突袭 ›
		UHorizontalBox* PickerNavRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("PickerNavRow"));
		if (UVerticalBoxSlot* VS = PickerPage->AddChildToVerticalBox(PickerNavRow))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
		}

		USizeBox* BackSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BackBtnSize"));
		BackSize->SetWidthOverride(112.0f);
		BackSize->SetHeightOverride(34.0f);
		UButton* BackBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("BackButton"));
		BindVar(WBP_Screen, BackBtn);
		BackBtn->SetStyle(MakeSubtleButtonStyle());
		UTextBlock* BackTxt = AddText(WBP_Screen, TEXT("BackButtonText"), TEXT("‹  返回总览"), 12, D3Parchment, true, false, false);
		BackTxt->SetJustification(ETextJustify::Center);
		BackBtn->SetContent(BackTxt);
		BackSize->SetContent(BackBtn);
		if (UHorizontalBoxSlot* HS = PickerNavRow->AddChildToHorizontalBox(BackSize))
		{
			HS->SetVerticalAlignment(VAlign_Center);
		}

		USpacer* NavSpacerL = Tree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("NavSpacerL"));
		if (UHorizontalBoxSlot* HS = PickerNavRow->AddChildToHorizontalBox(NavSpacerL))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}

		USizeBox* PrevSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PrevSlotSize"));
		PrevSize->SetWidthOverride(36.0f);
		PrevSize->SetHeightOverride(34.0f);
		UButton* PrevBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("PrevSlotButton"));
		BindVar(WBP_Screen, PrevBtn);
		PrevBtn->SetStyle(MakeSubtleButtonStyle());
		UTextBlock* PrevTxt = AddText(WBP_Screen, TEXT("PrevSlotText"), TEXT("‹"), 18, D3Gold, true, false, false);
		PrevTxt->SetJustification(ETextJustify::Center);
		PrevBtn->SetContent(PrevTxt);
		PrevSize->SetContent(PrevBtn);
		if (UHorizontalBoxSlot* HS = PickerNavRow->AddChildToHorizontalBox(PrevSize))
		{
			HS->SetVerticalAlignment(VAlign_Center);
		}

		UTextBlock* SlotHeader = AddText(WBP_Screen, TEXT("SelectedSlotHeaderText"), TEXT("[ Q ]   突袭"), 18, D3Gold, true, true, true);
		SlotHeader->SetJustification(ETextJustify::Center);
		if (UHorizontalBoxSlot* HS = PickerNavRow->AddChildToHorizontalBox(SlotHeader))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(22.0f, 0.0f));
		}

		USizeBox* NextSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("NextSlotSize"));
		NextSize->SetWidthOverride(36.0f);
		NextSize->SetHeightOverride(34.0f);
		UButton* NextBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("NextSlotButton"));
		BindVar(WBP_Screen, NextBtn);
		NextBtn->SetStyle(MakeSubtleButtonStyle());
		UTextBlock* NextTxt = AddText(WBP_Screen, TEXT("NextSlotText"), TEXT("›"), 18, D3Gold, true, false, false);
		NextTxt->SetJustification(ETextJustify::Center);
		NextBtn->SetContent(NextTxt);
		NextSize->SetContent(NextBtn);
		if (UHorizontalBoxSlot* HS = PickerNavRow->AddChildToHorizontalBox(NextSize))
		{
			HS->SetVerticalAlignment(VAlign_Center);
		}

		USpacer* NavSpacerR = Tree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("NavSpacerR"));
		if (UHorizontalBoxSlot* HS = PickerNavRow->AddChildToHorizontalBox(NavSpacerR))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
		USpacer* NavRightBalance = Tree->ConstructWidget<USpacer>(USpacer::StaticClass(), TEXT("NavRightBalance"));
		NavRightBalance->SetSize(FVector2D(112.0f, 1.0f));
		PickerNavRow->AddChildToHorizontalBox(NavRightBalance);

		// 第 1 区：横向大图标技能条
		USizeBox* SkillStripSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SkillStripSize"));
		SkillStripSize->SetHeightOverride(132.0f);
		UHorizontalBox* SkillStripBox = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SkillStripBox"));
		BindVar(WBP_Screen, SkillStripBox);
		SkillStripSize->SetContent(SkillStripBox);
		if (UVerticalBoxSlot* VS = PickerPage->AddChildToVerticalBox(SkillStripSize))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
		}

		// 第 2 区：整宽技能说明板
		UBorder* DetailBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("DetailBackground"));
		DetailBorder->SetBrush(MakeObsidianBoxBrush(TexSection, 0.16f, D3SectionBg));
		DetailBorder->SetBrushColor(D3SectionBg);
		DetailBorder->SetPadding(FMargin(20.0f, 12.0f));
		if (UVerticalBoxSlot* VS = PickerPage->AddChildToVerticalBox(DetailBorder))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
		}
		UVerticalBox* DetailVBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("DetailVBox"));
		DetailBorder->SetContent(DetailVBox);

		UHorizontalBox* DetailTopRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("DetailTopRow"));
		DetailVBox->AddChildToVerticalBox(DetailTopRow);

		USizeBox* DIconSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DetailIconSize"));
		DIconSize->SetWidthOverride(26.0f);
		DIconSize->SetHeightOverride(26.0f);
		UImage* DIcon = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("DetailIcon"));
		BindVar(WBP_Screen, DIcon);
		DIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
		DIconSize->SetContent(DIcon);
		if (UHorizontalBoxSlot* HS = DetailTopRow->AddChildToHorizontalBox(DIconSize))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
		}

		UTextBlock* DName = AddText(WBP_Screen, TEXT("DetailSkillNameText"), TEXT("跳斩"), 17, D3Gold, true, true, true);
		if (UHorizontalBoxSlot* HS = DetailTopRow->AddChildToHorizontalBox(DName))
		{
			HS->SetVerticalAlignment(VAlign_Center);
		}
		UTextBlock* DTier = AddText(WBP_Screen, TEXT("DetailTierText"), TEXT("当前已装备"), 12, D3Jade, false, false, true);
		if (UHorizontalBoxSlot* HS = DetailTopRow->AddChildToHorizontalBox(DTier))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(14.0f, 0.0f, 0.0f, 0.0f));
		}
		UTextBlock* DMeta = AddText(WBP_Screen, TEXT("DetailMetaText"), TEXT("冷却 8 秒"), 12, D3Parchment, false, false, true);
		if (UHorizontalBoxSlot* HS = DetailTopRow->AddChildToHorizontalBox(DMeta))
		{
			HS->SetVerticalAlignment(VAlign_Center);
		}

		UTextBlock* DDesc = AddText(WBP_Screen, TEXT("DetailDescText"), TEXT("技能说明"), 13, D3Parchment, false, false, true, true);
		if (UVerticalBoxSlot* VS = DetailVBox->AddChildToVerticalBox(DDesc))
		{
			VS->SetPadding(FMargin(0.0f, 7.0f, 0.0f, 0.0f));
		}

		// 第 3 区：横向技能符文条 + 整宽符文说明板
		UTextBlock* RuneHeader = AddText(WBP_Screen, TEXT("RuneSectionHeaderText"), TEXT("技能符文（选 1 个，首饰战纹可强化）"), 12, D3Gold, true, false, true);
		if (UVerticalBoxSlot* VS = PickerPage->AddChildToVerticalBox(RuneHeader))
		{
			VS->SetPadding(FMargin(2.0f, 0.0f, 0.0f, 8.0f));
		}

		USizeBox* RuneStripSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RuneStripSize"));
		RuneStripSize->SetHeightOverride(92.0f);
		UHorizontalBox* RuneStripBox = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("RuneStripBox"));
		BindVar(WBP_Screen, RuneStripBox);
		RuneStripSize->SetContent(RuneStripBox);
		if (UVerticalBoxSlot* VS = PickerPage->AddChildToVerticalBox(RuneStripSize))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
		}

		UBorder* RuneDetailBorder = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RuneDetailBackground"));
		RuneDetailBorder->SetBrush(MakeObsidianBoxBrush(TexSection, 0.16f, D3SectionBg));
		RuneDetailBorder->SetBrushColor(D3SectionBg);
		RuneDetailBorder->SetPadding(FMargin(20.0f, 10.0f));
		if (UVerticalBoxSlot* VS = PickerPage->AddChildToVerticalBox(RuneDetailBorder))
		{
			VS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			VS->SetHorizontalAlignment(HAlign_Fill);
		}
		UVerticalBox* RuneDetailVBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RuneDetailVBox"));
		RuneDetailBorder->SetContent(RuneDetailVBox);
		UTextBlock* RuneDName = AddText(WBP_Screen, TEXT("RuneDetailNameText"), TEXT("无符文（原版）"), 13, D3Gold, true, false, true);
		RuneDetailVBox->AddChildToVerticalBox(RuneDName);
		UTextBlock* RuneDDesc = AddText(WBP_Screen, TEXT("RuneDetailDescText"), TEXT("使用技能原始效果。"), 12, D3Parchment, false, false, true, true);
		if (UVerticalBoxSlot* VS = RuneDetailVBox->AddChildToVerticalBox(RuneDDesc))
		{
			VS->SetPadding(FMargin(0.0f, 5.0f, 0.0f, 0.0f));
		}

		// 底部操作条：解锁/提示 + 居中「确认」「取消」按钮
		UTextBlock* DCost = AddText(WBP_Screen, TEXT("DetailCostText"), TEXT(""), 12, D3Gold, true, false, true, true);
		DCost->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* VS = PickerPage->AddChildToVerticalBox(DCost))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
		}
		UTextBlock* DHint = AddText(WBP_Screen, TEXT("DetailHintText"), TEXT(""), 11, D3Muted, false, false, true, true);
		DHint->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* VS = PickerPage->AddChildToVerticalBox(DHint))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 0.0f));
		}

		UHorizontalBox* ActionRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("PickerActionRow"));
		if (UVerticalBoxSlot* VS = PickerPage->AddChildToVerticalBox(ActionRow))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.0f, 10.0f, 0.0f, 0.0f));
		}

		USizeBox* AcceptSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("AcceptBtnSize"));
		AcceptSize->SetWidthOverride(156.0f);
		AcceptSize->SetHeightOverride(38.0f);
		UButton* AcceptBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("DetailActionButton"));
		BindVar(WBP_Screen, AcceptBtn);
		AcceptBtn->SetStyle(MakeCardButtonStyle(true));
		UTextBlock* AcceptTxt = AddText(WBP_Screen, TEXT("DetailActionButtonText"), TEXT("确认"), 14, D3Gold, true, true, true);
		AcceptTxt->SetJustification(ETextJustify::Center);
		AcceptBtn->SetContent(AcceptTxt);
		AcceptSize->SetContent(AcceptBtn);
		if (UHorizontalBoxSlot* HS = ActionRow->AddChildToHorizontalBox(AcceptSize))
		{
			HS->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));
		}

		USizeBox* CancelSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CancelBtnSize"));
		CancelSize->SetWidthOverride(118.0f);
		CancelSize->SetHeightOverride(38.0f);
		UButton* CancelBtn = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CancelPickerButton"));
		BindVar(WBP_Screen, CancelBtn);
		CancelBtn->SetStyle(MakeSubtleButtonStyle());
		UTextBlock* CancelTxt = AddText(WBP_Screen, TEXT("CancelPickerText"), TEXT("取消"), 13, D3Parchment, true, false, false);
		CancelTxt->SetJustification(ETextJustify::Center);
		CancelBtn->SetContent(CancelTxt);
		CancelSize->SetContent(CancelBtn);
		ActionRow->AddChildToHorizontalBox(CancelSize);

		// 底部公共提示行
		UTextBlock* FooterHint = AddText(WBP_Screen, TEXT("FooterHintText"), TEXT("点击任意技能槽位更换技能与符文"), 11, D3Muted, false, false, true);
		FooterHint->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* VS = MainVBox->AddChildToVerticalBox(FooterHint))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.0f, 10.0f, 0.0f, 0.0f));
		}

		Tree->RootWidget = Root;
		RegisterAllWidgetGuids(WBP_Screen);
		FKismetEditorUtilities::CompileBlueprint(WBP_Screen, EBlueprintCompileOptions::SkipGarbageCollection);
		if (USkillScreenWidget* CDO = WBP_Screen->GeneratedClass ? Cast<USkillScreenWidget>(WBP_Screen->GeneratedClass->GetDefaultObject()) : nullptr)
		{
			CDO->SkillSlotTabClass = WBP_SlotTab->GeneratedClass;
			CDO->SkillNodeCardClass = WBP_NodeCard->GeneratedClass;
		}
		if (!CompileAndSaveWBP(WBP_Screen))
		{
			return false;
		}
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("已重建暗黑3 风格双视图 WBP_SkillScreen"));
	}

	// 5. 无损更新 /Game/UI/WBP_CombatCharater：新增 ExpLevelText 与顶部轻量升级横幅 LevelUpBannerBorder
	if (UWidgetBlueprint* WBP_HUD = LoadObject<UWidgetBlueprint>(nullptr, TEXT("/Game/UI/WBP_CombatCharater.WBP_CombatCharater")))
	{
		WBP_HUD->Modify();
		UWidgetTree* Tree = WBP_HUD->WidgetTree;
		if (Tree)
		{
			FSlateFontInfo HudFont = FindAnyTextFont(Tree, 14);

			if (!Tree->FindWidget(TEXT("ExpLevelText")))
			{
				if (UWidget* ExpContainer = Tree->FindWidget(TEXT("ExpBarContainer")))
				{
					if (UCanvasPanel* ExpParentCanvas = Cast<UCanvasPanel>(ExpContainer->GetParent()))
					{
						UTextBlock* LvText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ExpLevelText"));
						LvText->bIsVariable = true;
						FSlateFontInfo LvFont = HudFont;
						LvFont.Size = 13;
						LvFont.OutlineSettings.OutlineSize = 2;
						LvFont.OutlineSettings.OutlineColor = Ink;
						LvText->SetFont(LvFont);
						LvText->SetColorAndOpacity(FSlateColor(Gold));
						LvText->SetText(FText::FromString(TEXT("Lv.1")));
						LvText->SetVisibility(ESlateVisibility::HitTestInvisible);
						WBP_HUD->OnVariableAdded(LvText->GetFName());

						if (UCanvasPanelSlot* LvSlot = ExpParentCanvas->AddChildToCanvas(LvText))
						{
							if (const UCanvasPanelSlot* ExpSlot = Cast<UCanvasPanelSlot>(ExpContainer->Slot))
							{
								LvSlot->SetAnchors(ExpSlot->GetAnchors());
								LvSlot->SetAlignment(FVector2D(0.0f, 1.0f));
								const FVector2D ExpPos = ExpSlot->GetPosition();
								const FVector2D ExpSize = ExpSlot->GetSize();
								const FVector2D ExpAlign = ExpSlot->GetAlignment();
								const float LeftX = ExpPos.X - ExpSize.X * ExpAlign.X;
								const float TopY = ExpPos.Y - ExpSize.Y * ExpAlign.Y;
								LvSlot->SetPosition(FVector2D(LeftX, TopY - 4.0f));
								LvSlot->SetAutoSize(true);
							}
							else
							{
								LvSlot->SetAnchors(FAnchors(0.5f, 1.0f));
								LvSlot->SetAlignment(FVector2D(0.5f, 1.0f));
								LvSlot->SetPosition(FVector2D(0.0f, -26.0f));
								LvSlot->SetAutoSize(true);
							}
						}
					}
				}
			}

			if (!Tree->FindWidget(TEXT("LevelUpBannerBorder")))
			{
				if (UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(Tree->RootWidget))
				{
					UBorder* Banner = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LevelUpBannerBorder"));
					Banner->bIsVariable = true;
					Banner->SetBrushColor(FLinearColor(0.06f, 0.05f, 0.04f, 0.86f));
					Banner->SetPadding(FMargin(28.0f, 12.0f));
					Banner->SetVisibility(ESlateVisibility::Collapsed);

					UVerticalBox* BannerVBox = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LevelUpBannerVBox"));
					Banner->SetContent(BannerVBox);

					UTextBlock* Title = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LevelUpTitleText"));
					Title->bIsVariable = true;
					FSlateFontInfo TitleFont = HudFont;
					TitleFont.Size = 22;
					TitleFont.OutlineSettings.OutlineSize = 2;
					TitleFont.OutlineSettings.OutlineColor = Ink;
					Title->SetFont(TitleFont);
					Title->SetColorAndOpacity(FSlateColor(Gold));
					Title->SetJustification(ETextJustify::Center);
					Title->SetText(FText::FromString(TEXT("等级提升   Lv.2")));
					if (UVerticalBoxSlot* TS = BannerVBox->AddChildToVerticalBox(Title))
					{
						TS->SetHorizontalAlignment(HAlign_Center);
					}

					UTextBlock* Details = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LevelUpDetailsText"));
					Details->bIsVariable = true;
					FSlateFontInfo DetFont = HudFont;
					DetFont.Size = 14;
					DetFont.OutlineSettings.OutlineSize = 1;
					DetFont.OutlineSettings.OutlineColor = Ink;
					Details->SetFont(DetFont);
					Details->SetColorAndOpacity(FSlateColor(Parchment));
					Details->SetJustification(ETextJustify::Center);
					Details->SetAutoWrapText(true);
					Details->SetText(FText::FromString(TEXT("生命 +15")));
					if (UVerticalBoxSlot* DS = BannerVBox->AddChildToVerticalBox(Details))
					{
						DS->SetHorizontalAlignment(HAlign_Center);
						DS->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
					}

					WBP_HUD->OnVariableAdded(Banner->GetFName());
					WBP_HUD->OnVariableAdded(BannerVBox->GetFName());
					WBP_HUD->OnVariableAdded(Title->GetFName());
					WBP_HUD->OnVariableAdded(Details->GetFName());

					if (UCanvasPanelSlot* BS = RootCanvas->AddChildToCanvas(Banner))
					{
						BS->SetAnchors(FAnchors(0.5f, 0.17f));
						BS->SetAlignment(FVector2D(0.5f, 0.5f));
						BS->SetPosition(FVector2D(0.0f, 0.0f));
						BS->SetAutoSize(true);
					}
				}
			}
		}

		if (!CompileAndSaveWBP(WBP_HUD))
		{
			return false;
		}
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("已无损更新 WBP_CombatCharater"));
	}

	// 6. 无损更新 /Game/UI/HUD/WBP_HUD_SkillSlot：新增可选 RuneLabelText
	if (UWidgetBlueprint* WBP_Slot = LoadObject<UWidgetBlueprint>(nullptr, TEXT("/Game/UI/HUD/WBP_HUD_SkillSlot.WBP_HUD_SkillSlot")))
	{
		WBP_Slot->Modify();
		UWidgetTree* Tree = WBP_Slot->WidgetTree;
		if (Tree && !Tree->FindWidget(TEXT("RuneLabelText")))
		{
			if (UTextBlock* Label = Cast<UTextBlock>(Tree->FindWidget(TEXT("LabelText"))))
			{
				UTextBlock* RuneTxt = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("RuneLabelText"));
				RuneTxt->bIsVariable = true;
				FSlateFontInfo RFont = Label->GetFont();
				RFont.Size = FMath::Clamp(RFont.Size - 2, 9, 11);
				RuneTxt->SetFont(RFont);
				RuneTxt->SetColorAndOpacity(FSlateColor(Gold));
				RuneTxt->SetJustification(ETextJustify::Center);
				RuneTxt->SetVisibility(ESlateVisibility::Collapsed);
				WBP_Slot->OnVariableAdded(RuneTxt->GetFName());

				if (UVerticalBox* VBox = Cast<UVerticalBox>(Label->GetParent()))
				{
					const int32 Idx = VBox->GetChildIndex(Label);
					if (UVerticalBoxSlot* VS = Cast<UVerticalBoxSlot>(VBox->InsertChildAt(Idx + 1, RuneTxt)))
					{
						VS->SetHorizontalAlignment(HAlign_Center);
					}
				}
				else if (UHorizontalBox* HBox = Cast<UHorizontalBox>(Label->GetParent()))
				{
					if (UHorizontalBoxSlot* HS = HBox->AddChildToHorizontalBox(RuneTxt))
					{
						HS->SetVerticalAlignment(VAlign_Center);
						HS->SetPadding(FMargin(4.0f, 0.0f, 0.0f, 0.0f));
					}
				}
			}
		}
		if (!CompileAndSaveWBP(WBP_Slot))
		{
			return false;
		}
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("已无损更新 WBP_HUD_SkillSlot"));
	}

	return true;
#else
	return false;
#endif
}

bool USkillSystemAssetBuilder::VerifySkillSystemWBPAssets()
{
#if WITH_EDITOR
	const USkillSystemSettings* Settings = GetDefault<USkillSystemSettings>();
	if (!Settings) return false;

	USkillSystemConfigDataAsset* Config = Settings->SkillConfigAsset.LoadSynchronous();
	if (!Config || Config->SlotCatalogs.Num() != 4)
	{
		UE_LOG(LogSkillSystemBuilder, Error, TEXT("DA_SkillSystemConfig failed to load or does not have 4 slots"));
		return false;
	}

	UClass* ScreenClass = Settings->SkillScreenWidgetClass.LoadSynchronous();
	if (!ScreenClass || !ScreenClass->IsChildOf(USkillScreenWidget::StaticClass()))
	{
		UE_LOG(LogSkillSystemBuilder, Error, TEXT("WBP_SkillScreen failed to load"));
		return false;
	}

	UWorld* TempWorld = UWorld::CreateWorld(EWorldType::GamePreview, false);
	if (!TempWorld) return false;

	bool bOk = true;
	auto Require = [&bOk](const UObject* Obj, const TCHAR* Name) -> bool
	{
		if (!Obj)
		{
			UE_LOG(LogSkillSystemBuilder, Error, TEXT("Verify failed: null %s"), Name);
			bOk = false;
			return false;
		}
		return true;
	};

	USkillScreenWidget* Screen = CreateWidget<USkillScreenWidget>(TempWorld, ScreenClass);
	if (!Require(Screen, TEXT("WBP_SkillScreen")))
	{
		TempWorld->DestroyWorld(false);
		return false;
	}

	if (FSlateApplication::IsInitialized())
	{
		Screen->TakeWidget();
	}

	Require(Screen->SkillSlotTabClass.Get(), TEXT("WBP_SkillScreen.SkillSlotTabClass"));
	Require(Screen->SkillNodeCardClass.Get(), TEXT("WBP_SkillScreen.SkillNodeCardClass"));
	Require(Screen->AvailablePointsText, TEXT("WBP_SkillScreen.AvailablePointsText"));
	Require(Screen->SlotTabsBox, TEXT("WBP_SkillScreen.SlotTabsBox"));
	Require(Screen->SkillStripBox, TEXT("WBP_SkillScreen.SkillStripBox"));
	Require(Screen->DetailSkillNameText, TEXT("WBP_SkillScreen.DetailSkillNameText"));
	Require(Screen->DetailDescText, TEXT("WBP_SkillScreen.DetailDescText"));
	Require(Screen->DetailActionButton, TEXT("WBP_SkillScreen.DetailActionButton"));
	Require(Screen->DetailActionButtonText, TEXT("WBP_SkillScreen.DetailActionButtonText"));

	// 验证子蓝图 WBP_SkillSlotTab
	if (Screen->SkillSlotTabClass)
	{
		USkillSlotTabWidget* Tab = CreateWidget<USkillSlotTabWidget>(TempWorld, Screen->SkillSlotTabClass);
		if (Require(Tab, TEXT("WBP_SkillSlotTab instance")))
		{
			if (FSlateApplication::IsInitialized())
			{
				Tab->TakeWidget();
			}
			Require(Tab->SelectButton, TEXT("WBP_SkillSlotTab.SelectButton"));
			Require(Tab->KeyCapText, TEXT("WBP_SkillSlotTab.KeyCapText"));
			Require(Tab->SlotTitleText, TEXT("WBP_SkillSlotTab.SlotTitleText"));
		}
	}

	if (Screen->AvailablePointsText)
	{
		Require(Screen->AvailablePointsText->GetFont().FontObject, TEXT("WBP_SkillScreen.AvailablePointsText.FontObject"));
	}

	// 验证子蓝图 WBP_SkillNodeCard 的 BindWidget 与字体
	if (Screen->SkillNodeCardClass)
	{
		USkillNodeCardWidget* Card = CreateWidget<USkillNodeCardWidget>(TempWorld, Screen->SkillNodeCardClass);
		if (Require(Card, TEXT("WBP_SkillNodeCard instance")))
		{
			if (FSlateApplication::IsInitialized())
			{
				Card->TakeWidget();
			}
			Require(Card->CardBorder, TEXT("WBP_SkillNodeCard.CardBorder"));
			Require(Card->IconBorder, TEXT("WBP_SkillNodeCard.IconBorder"));
			Require(Card->SkillNameText, TEXT("WBP_SkillNodeCard.SkillNameText"));
			if (Card->SkillNameText)
			{
				Require(Card->SkillNameText->GetFont().FontObject, TEXT("WBP_SkillNodeCard.SkillNameText.FontObject"));
			}
		}
	}

	TempWorld->DestroyWorld(false);
	if (bOk)
	{
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("ALL_SKILL_WBP_ASSETS_VERIFIED_OK"));
	}
	return bOk;
#else
	return false;
#endif
}

void USkillSystemAssetBuilder::InspectNormalAttackReference()
{
#if WITH_EDITOR
	// 1. Inspect SSH_Attack_01_Seq_Montage notifies in full C++ detail
	if (UAnimMontage* M1 = LoadObject<UAnimMontage>(nullptr,
		TEXT("/Game/EssentialSwordShieldAnimationPack/Animation/Sequence/SSH/Attack/SSH_Attack_01_Seq_Montage.SSH_Attack_01_Seq_Montage")))
	{
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("=== SSH_Attack_01_Seq_Montage (Len=%.3fs, BlendIn=%.3f, BlendOut=%.3f, Notifies=%d) ==="),
			M1->GetPlayLength(), M1->BlendIn.GetBlendTime(), M1->BlendOut.GetBlendTime(), M1->Notifies.Num());
		for (int32 i = 0; i < M1->Notifies.Num(); ++i)
		{
			const FAnimNotifyEvent& E = M1->Notifies[i];
			const float StartT = E.GetTriggerTime();
			const float EndT = E.GetEndTriggerTime();
			FString Extra;
			if (const UANS_CombatActionLock* Lock = Cast<UANS_CombatActionLock>(E.NotifyStateClass))
			{
				Extra = FString::Printf(TEXT("LockTag=%s"), *Lock->LockTag.ToString());
			}
			else if (const UAnimNotify_PlaySound* SoundN = Cast<UAnimNotify_PlaySound>(E.Notify))
			{
				Extra = FString::Printf(TEXT("Sound=%s Vol=%.2f Pitch=%.2f"),
					SoundN->Sound ? *SoundN->Sound->GetPathName() : TEXT("None"),
					SoundN->VolumeMultiplier, SoundN->PitchMultiplier);
			}
			else if (E.NotifyStateClass)
			{
				Extra = FString::Printf(TEXT("StateClass=%s"), *E.NotifyStateClass->GetClass()->GetPathName());
			}
			else if (E.Notify)
			{
				Extra = FString::Printf(TEXT("NotifyClass=%s"), *E.Notify->GetClass()->GetPathName());
			}
			UE_LOG(LogSkillSystemBuilder, Display, TEXT("  [%d] Track=%d Name=%s Start=%.3fs End=%.3fs Dur=%.3fs | %s"),
				i, E.TrackIndex, *E.NotifyName.ToString(), StartT, EndT, E.GetDuration(), *Extra);
		}
	}

	// 2. Inspect BP_SKLG_Sword_Attack Ubergraph nodes
	if (UBlueprint* BP = LoadObject<UBlueprint>(nullptr,
		TEXT("/Game/TableDataExtra/WeaponVisualCollections/Mannequins_Weapons/BP_SKLG_Sword_Attack.BP_SKLG_Sword_Attack")))
	{
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("=== BP_SKLG_Sword_Attack Graphs (%d uber, %d func) ==="),
			BP->UbergraphPages.Num(), BP->FunctionGraphs.Num());
		auto DumpGraph = [](UEdGraph* G)
		{
			if (!G) return;
			UE_LOG(LogSkillSystemBuilder, Display, TEXT("  Graph '%s' (%d nodes):"), *G->GetName(), G->Nodes.Num());
			for (UEdGraphNode* Node : G->Nodes)
			{
				if (!Node) continue;
				UE_LOG(LogSkillSystemBuilder, Display, TEXT("    Node [%s] Title='%s'"),
					*Node->GetClass()->GetName(), *Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString().Replace(TEXT("\n"), TEXT(" / ")));
			}
		};
		for (UEdGraph* G : BP->UbergraphPages) DumpGraph(G);
		for (UEdGraph* G : BP->FunctionGraphs) DumpGraph(G);
	}

	// 3. Measure component-space hand_r velocity across SSH_Attack_15_Seq
	if (UAnimSequence* Seq15 = LoadObject<UAnimSequence>(nullptr,
		TEXT("/Game/EssentialSwordShieldAnimationPack/Animation/Sequence/SSH/Attack/SSH_Attack_15_Seq.SSH_Attack_15_Seq")))
	{
		USkeleton* Skel = Seq15->GetSkeleton();
		const FReferenceSkeleton& RefSkel = Skel->GetReferenceSkeleton();
		const int32 HandIdx = RefSkel.FindBoneIndex(TEXT("hand_r"));
		TArray<int32> Chain;
		for (int32 Idx = HandIdx; Idx != INDEX_NONE; Idx = RefSkel.GetParentIndex(Idx))
		{
			Chain.Insert(Idx, 0);
		}

		auto EvalHandCS = [&](double Time) -> FVector
		{
			FTransform CS = FTransform::Identity;
			for (int32 BoneIdx : Chain)
			{
				FTransform Local;
				FAnimExtractContext Ctx(Time, false);
				Seq15->GetBoneTransform(Local, FSkeletonPoseBoneIndex(BoneIdx), Ctx, false);
				// Exclude root translation so we measure swing speed relative to character body
				if (BoneIdx == 0)
				{
					Local.SetTranslation(FVector::ZeroVector);
				}
				CS = Local * CS;
			}
			return CS.GetLocation();
		};

		UE_LOG(LogSkillSystemBuilder, Display, TEXT("=== SSH_Attack_15_Seq hand_r Component-Space Speed (Len=%.3fs) ==="), Seq15->GetPlayLength());
		FVector PrevPos = EvalHandCS(0.0);
		const double Step = 0.05;
		for (double T = Step; T <= Seq15->GetPlayLength() + 1e-4; T += Step)
		{
			const FVector Pos = EvalHandCS(FMath::Min<double>(T, Seq15->GetPlayLength()));
			const double Speed = FVector::Dist(Pos, PrevPos) / Step;
			if (Speed > 120.0 || FMath::IsNearlyEqual(FMath::Fmod(T, 0.2), 0.0, 0.02))
			{
				UE_LOG(LogSkillSystemBuilder, Display, TEXT("  t=%.2fs | hand_r_CS_speed=%.1f cm/s | pos=(%.1f, %.1f, %.1f)"),
					T, Speed, Pos.X, Pos.Y, Pos.Z);
			}
			PrevPos = Pos;
		}
	}
#endif
}

bool USkillSystemAssetBuilder::BuildHeavyStrikeSkillAssets()
{
#if WITH_EDITOR
	using namespace SkillWBPBuilderInternal;

	// 1. 加载源动画 SSH_Attack_15_Seq 并创建/更新 SSH_Attack_15_Seq_Montage
	UAnimSequence* Seq15 = LoadObject<UAnimSequence>(nullptr,
		TEXT("/Game/EssentialSwordShieldAnimationPack/Animation/Sequence/SSH/Attack/SSH_Attack_15_Seq.SSH_Attack_15_Seq"));
	if (!Seq15 || !Seq15->GetSkeleton())
	{
		UE_LOG(LogSkillSystemBuilder, Error, TEXT("Failed to load SSH_Attack_15_Seq or its skeleton"));
		return false;
	}

	const FString MontagePkgName = TEXT("/Game/EssentialSwordShieldAnimationPack/Animation/Sequence/SSH/Attack/SSH_Attack_15_Seq_Montage");
	const FString MontageAssetName = TEXT("SSH_Attack_15_Seq_Montage");
	UPackage* MontagePkg = CreatePackage(*MontagePkgName);
	UAnimMontage* Montage = FindObject<UAnimMontage>(MontagePkg, *MontageAssetName);
	if (!Montage)
	{
		UAnimMontageFactory* Factory = NewObject<UAnimMontageFactory>();
		Factory->TargetSkeleton = Seq15->GetSkeleton();
		Factory->SourceAnimation = Seq15;
		Montage = Cast<UAnimMontage>(Factory->FactoryCreateNew(
			UAnimMontage::StaticClass(), MontagePkg, *MontageAssetName, RF_Public | RF_Standalone, nullptr, GWarn));
	}
	if (!Montage)
	{
		UE_LOG(LogSkillSystemBuilder, Error, TEXT("Failed to create SSH_Attack_15_Seq_Montage"));
		return false;
	}

	Montage->Modify();
	Montage->BlendIn.SetBlendTime(0.12f);
	Montage->BlendOut.SetBlendTime(0.25f);
	if (Montage->SlotAnimTracks.Num() > 0)
	{
		Montage->SlotAnimTracks[0].SlotName = FName(TEXT("DefaultSlot"));
	}

	// 确保 4 条通知轨（与 SSH_Attack_01_Seq_Montage 轨道排布一致：0=LockSkill, 1=DisableRootMotion, 2=LockMove, 3=Sound+WeaponTrace）
	while (Montage->AnimNotifyTracks.Num() < 4)
	{
		FAnimNotifyTrack NewTrack;
		NewTrack.TrackName = FName(*FString::Printf(TEXT("%d"), Montage->AnimNotifyTracks.Num() + 1));
		NewTrack.TrackColor = FLinearColor::White;
		Montage->AnimNotifyTracks.Add(NewTrack);
	}
	Montage->Notifies.Reset();

	auto AddNotifyState = [&](int32 TrackIdx, FName NotifyName, UAnimNotifyState* StateObj, float StartTime, float Duration)
	{
		FAnimNotifyEvent Event;
		Event.Guid = FGuid::NewGuid();
		Event.TrackIndex = TrackIdx;
		Event.NotifyName = NotifyName;
		Event.Notify = nullptr;
		Event.NotifyStateClass = StateObj;
		Event.Link(Montage, StartTime);
		Event.TriggerTimeOffset = (StartTime <= KINDA_SMALL_NUMBER) ? 0.0001f : 0.0f;
		Event.SetDuration(Duration);
		Event.EndLink.Link(Montage, StartTime + Duration);
		Event.EndTriggerTimeOffset = (StartTime + Duration >= Montage->GetPlayLength() - 0.001f) ? -0.0001f : 0.0f;
		Montage->Notifies.Add(Event);
	};

	auto AddNotify = [&](int32 TrackIdx, FName NotifyName, UAnimNotify* NotifyObj, float TriggerTime)
	{
		FAnimNotifyEvent Event;
		Event.Guid = FGuid::NewGuid();
		Event.TrackIndex = TrackIdx;
		Event.NotifyName = NotifyName;
		Event.Notify = NotifyObj;
		Event.NotifyStateClass = nullptr;
		Event.Link(Montage, TriggerTime);
		Event.TriggerTimeOffset = 0.0f;
		Event.SetDuration(0.0f);
		Montage->Notifies.Add(Event);
	};

	// Track 0: 技能锁 (0.00s ~ 1.45s)
	UANS_CombatActionLock* LockSkill = NewObject<UANS_CombatActionLock>(Montage, NAME_None, RF_Transactional);
	LockSkill->LockTag = FCombatTags::State_LockSkill;
	AddNotifyState(0, TEXT("ANS_CombatActionLock"), LockSkill, 0.0f, 1.45f);

	// Track 2: 移动锁 (0.00s ~ 1.25s)
	UANS_CombatActionLock* LockMove = NewObject<UANS_CombatActionLock>(Montage, NAME_None, RF_Transactional);
	LockMove->LockTag = FCombatTags::State_LockMove;
	AddNotifyState(2, TEXT("ANS_CombatActionLock"), LockMove, 0.0f, 1.25f);

	// Track 3: 重剑挥砍音效 (0.64s，在高速下劈前 0.10s 触发，降调 0.78 增强厚重打击感)
	if (USoundBase* SwingSound = LoadObject<USoundBase>(nullptr,
		TEXT("/Game/Mediveal_Fight_Sounds_HD_Remake/Cues/Light_Sword_Swing_1_Cue.Light_Sword_Swing_1_Cue")))
	{
		UAnimNotify_PlaySound* SoundNotify = NewObject<UAnimNotify_PlaySound>(Montage, NAME_None, RF_Transactional);
		SoundNotify->Sound = SwingSound;
		SoundNotify->VolumeMultiplier = 1.15f;
		SoundNotify->PitchMultiplier = 0.78f;
		AddNotify(3, TEXT("PlaySound"), SoundNotify, 0.64f);
	}

	// Track 3: 武器命中检测窗口 (0.74s ~ 0.88s，精准覆盖 hand_r 组件空间 2693 cm/s 下劈峰值帧)
	UClass* WeaponTraceClass = LoadClass<UAnimNotifyState>(nullptr,
		TEXT("/Game/AnimNotifies/ANS_WeaponTrace.ANS_WeaponTrace_C"));
	if (!WeaponTraceClass)
	{
		UE_LOG(LogSkillSystemBuilder, Error, TEXT("Failed to load /Game/AnimNotifies/ANS_WeaponTrace.ANS_WeaponTrace_C"));
		return false;
	}
	UAnimNotifyState* WeaponTraceState = NewObject<UAnimNotifyState>(Montage, WeaponTraceClass, NAME_None, RF_Transactional);
	AddNotifyState(3, TEXT("ANS_WeaponTrace"), WeaponTraceState, 0.74f, 0.14f);

	// Track 1: 禁用收剑阶段根运动 (1.05s ~ 3.00s)
	UAnimNotifyState_DisableRootMotion* DisableRM = NewObject<UAnimNotifyState_DisableRootMotion>(Montage, NAME_None, RF_Transactional);
	AddNotifyState(1, TEXT("DisableRootMotion"), DisableRM, 1.05f, FMath::Max(0.1f, Montage->GetPlayLength() - 1.05f));

	Montage->RefreshCacheData();
	Montage->PostEditChange();
	if (!SaveAsset(Montage))
	{
		UE_LOG(LogSkillSystemBuilder, Error, TEXT("Failed to save SSH_Attack_15_Seq_Montage"));
		return false;
	}
	UE_LOG(LogSkillSystemBuilder, Display, TEXT("Saved %s (%d notifies)"), *Montage->GetPathName(), Montage->Notifies.Num());

	// 2. 创建/更新 /Game/TableDataExtra/Skills/BP_SKLG_HeavyStrike（参考普通攻击：300% 伤害，不计算装备元素，不处理元素状态）
	const FString BPPkgName = TEXT("/Game/TableDataExtra/Skills/BP_SKLG_HeavyStrike");
	const FString BPAssetName = TEXT("BP_SKLG_HeavyStrike");
	UPackage* BPPkg = CreatePackage(*BPPkgName);
	UBlueprint* HeavyBP = FindObject<UBlueprint>(BPPkg, *BPAssetName);
	if (!HeavyBP)
	{
		UBlueprintFactory* BPFactory = NewObject<UBlueprintFactory>();
		BPFactory->ParentClass = USkillLogicBase::StaticClass();
		HeavyBP = Cast<UBlueprint>(BPFactory->FactoryCreateNew(
			UBlueprint::StaticClass(), BPPkg, *BPAssetName, RF_Public | RF_Standalone, nullptr, GWarn));
	}
	if (!HeavyBP)
	{
		UE_LOG(LogSkillSystemBuilder, Error, TEXT("Failed to create BP_SKLG_HeavyStrike"));
		return false;
	}

	FKismetEditorUtilities::CompileBlueprint(HeavyBP, EBlueprintCompileOptions::SkipGarbageCollection);
	if (USkillLogicBase* CDO = HeavyBP->GeneratedClass ? Cast<USkillLogicBase>(HeavyBP->GeneratedClass->GetDefaultObject()) : nullptr)
	{
		CDO->DamagePercent = 300;        // 300% 伤害
		CDO->BaseHarm = 0;               // 与普通攻击一致，无固定附加伤害
		CDO->bUseGearElements = false;   // 不带装备元素伤害，也不在 PostDamageProcess 处理任何元素效果
		CDO->SkillMontage = Montage;     // SSH_Attack_15_Seq_Montage
		CDO->MagicEffectEmitterClass = nullptr;
		CDO->MagicEffectClassList.Reset();
		FBlueprintEditorUtils::MarkBlueprintAsModified(HeavyBP);
		FKismetEditorUtilities::CompileBlueprint(HeavyBP, EBlueprintCompileOptions::SkipGarbageCollection);
	}
	if (HeavyBP->Status == BS_Error || !SaveAsset(HeavyBP))
	{
		UE_LOG(LogSkillSystemBuilder, Error, TEXT("Failed to compile or save BP_SKLG_HeavyStrike"));
		return false;
	}
	UE_LOG(LogSkillSystemBuilder, Display, TEXT("Saved %s (DamagePercent=300, bUseGearElements=false)"), *HeavyBP->GetPathName());

	// 3. 在 /Game/TableData/SkillBaseVo 注册重击技能行 (RowName=HeavyStrike, ID=100004)
	if (UDataTable* SkillTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/TableData/SkillBaseVo.SkillBaseVo")))
	{
		SkillTable->Modify();
		FSkillBaseVo HeavyRow;
		HeavyRow.ID = 100004;
		HeavyRow.MagName = TEXT("重击");
		HeavyRow.skillVisualDataID = TEXT("BP_SKLG_HeavyStrike");
		HeavyRow.level = 1;
		HeavyRow.effectLevel = 1;
		HeavyRow.TargetType = 0;       // 敌方
		HeavyRow.GroupTargets = 0;
		HeavyRow.allowMiss = 0;
		HeavyRow.EffectType = 1;       // 物理进攻技能
		HeavyRow.Spell = 15;           // 体力消耗 15（普攻为 10）
		HeavyRow.needLevel = 1;
		HeavyRow.needExp = 0;
		HeavyRow.distanceTarget = 250;
		HeavyRow.CD = 1500;            // 1.5 秒冷却
		HeavyRow.MaxCharges = 1;
		HeavyRow.icon = TEXT("");
		HeavyRow.desc = TEXT("消耗 1 点怒气，高举武器全力下劈造成 300% 纯物理伤害（不触发元素效果）。");
		SkillTable->AddRow(FName(TEXT("HeavyStrike")), HeavyRow);
		SkillTable->MarkPackageDirty();
		if (!SaveAsset(SkillTable))
		{
			UE_LOG(LogSkillSystemBuilder, Error, TEXT("Failed to save SkillBaseVo"));
			return false;
		}
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("Added HeavyStrike (ID=100004) to SkillBaseVo"));
	}
	else
	{
		UE_LOG(LogSkillSystemBuilder, Error, TEXT("Failed to load /Game/TableData/SkillBaseVo"));
		return false;
	}

	// 4. 同步刷新 /Game/Data/Skill/DA_SkillSystemConfig（将 100004 重击放入右键 1 阶技能位）
	if (USkillSystemConfigDataAsset* ConfigAsset = LoadObject<USkillSystemConfigDataAsset>(nullptr,
		TEXT("/Game/Data/Skill/DA_SkillSystemConfig.DA_SkillSystemConfig")))
	{
		ConfigAsset->Modify();
		ConfigAsset->PopulateDefaults();
		if (!SaveAsset(ConfigAsset))
		{
			UE_LOG(LogSkillSystemBuilder, Error, TEXT("Failed to re-save DA_SkillSystemConfig"));
			return false;
		}
		UE_LOG(LogSkillSystemBuilder, Display, TEXT("Updated DA_SkillSystemConfig with HeavyStrike (100004) in RMB slot"));
	}

	return true;
#else
	return false;
#endif
}

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSkillSystemWBPVerificationTest,
	"BasicTPS.SkillSystem.WBP",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillSystemWBPVerificationTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("DA_SkillSystemConfig and all 3 Skill WBPs bind cleanly with brushes and Chinese Roboto fonts"),
		USkillSystemAssetBuilder::VerifySkillSystemWBPAssets());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FSkillSystemProgressionTest,
	"BasicTPS.SkillSystem.ProgressionAndLoadout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkillSystemProgressionTest::RunTest(const FString& Parameters)
{
	ULocalPlayer* TestLocalPlayer = NewObject<ULocalPlayer>(GEngine);
	UCharacterLevelSubsystem* LevelSub = NewObject<UCharacterLevelSubsystem>(TestLocalPlayer);
	USkillProgressionSubsystem* Sub = NewObject<USkillProgressionSubsystem>(TestLocalPlayer);

	// 1. 验证角色逐级表升级、溢出与累计血量 / 体质
	LevelSub->OverrideLevelRowsForTest(UCharacterLevelSubsystem::BuildDefaultLevelRows());
	TestEqual(TEXT("Initial level is 1"), LevelSub->GetCurrentLevel(), 1);
	TestEqual(TEXT("Initial bonus HP is 0"), LevelSub->GetLevelBonusHP(), 0);
	TestEqual(TEXT("Initial bonus Constitution is 0"), LevelSub->GetLevelBonusConstitution(), 0);

	TestEqual(TEXT("1499 XP not enough for Lv.2"), LevelSub->AddExp(1499), 0);
	TestEqual(TEXT("1 more XP reaches Lv.2"), LevelSub->AddExp(1), 1);
	TestEqual(TEXT("Lv.2 reached"), LevelSub->GetCurrentLevel(), 2);
	TestEqual(TEXT("Lv.2 bonus HP is 15"), LevelSub->GetLevelBonusHP(), 15);
	TestEqual(TEXT("Lv.2 bonus Constitution is 0"), LevelSub->GetLevelBonusConstitution(), 0);

	// 一次加 2000 经验升到 Lv.3（体质 +2）
	TestEqual(TEXT("2000 XP reaches Lv.3"), LevelSub->AddExp(2000), 1);
	TestEqual(TEXT("Lv.3 bonus HP is 25"), LevelSub->GetLevelBonusHP(), 25);
	TestEqual(TEXT("Lv.3 bonus Constitution is 2"), LevelSub->GetLevelBonusConstitution(), 2);

	// 2. 验证技能点、前置人物等级与技能 5 级后花点学习、单选激活的符文
	USkillSystemConfigDataAsset* Config = NewObject<USkillSystemConfigDataAsset>(GetTransientPackage());
	Config->PopulateDefaults();
	Config->MaxSkillLevel = 10;
	Config->RuneUnlockSkillLevel = 5;
	{
		FWarRuneEntry& R1 = Config->SkillRunes.AddDefaulted_GetRef();
		R1.RuneID = TEXT("TestHeavyWave");
		R1.DisplayName = FText::FromString(TEXT("测试余波"));
		R1.SkillID = 100004;
		R1.BonusLv1.Add(TEXT("AftershockPercent"), 50.0f);
	}
	{
		FWarRuneEntry& R2 = Config->SkillRunes.AddDefaulted_GetRef();
		R2.RuneID = TEXT("TestHeavyOpen");
		R2.DisplayName = FText::FromString(TEXT("测试破招"));
		R2.SkillID = 100004;
		R2.BonusLv1.Add(TEXT("BonusPercent"), 45.0f);
	}
	{
		FWarRuneEntry& General = Config->GeneralWarRunes.AddDefaulted_GetRef();
		General.RuneID = TEXT("TestOpening");
		General.DisplayName = FText::FromString(TEXT("测试乘隙"));
		General.SkillID = 0;
		General.SlotIndex = -1;
		General.BonusLv1.Add(TEXT("BonusPercent"), 25.0f);
		General.BonusLv2.Add(TEXT("BonusPercent"), 45.0f);
	}
	Sub->OverrideConfigForTest(Config);

	TestTrue(TEXT("No skills granted at creation"), Sub->GetSkillLevels().IsEmpty());
	for (int32 SlotIndex = 0; SlotIndex < Config->GetSlotCount(); ++SlotIndex)
	{
		TestEqual(TEXT("New character starts with empty slots"), Sub->GetEquippedSkill(SlotIndex), 0);
	}
	TestFalse(TEXT("Lv.4 Whirlwind not learned at start"), Sub->IsSkillUnlocked(100011));
	TestFalse(TEXT("Cannot equip unlearned Whirlwind"), Sub->EquipSkillToSlot(0, 100011));
	TestEqual(TEXT("Available skill points at Lv.1 is 0"), Sub->GetAvailableSkillPoints(), 0);

	// 调试加 1 点也不允许 1 级人物提前学 4 级旋风斩
	Sub->AddDebugSkillPoints(1);
	TestFalse(TEXT("Lv.1 hero cannot learn Lv.4 Whirlwind even with skill point"), Sub->LearnOrUpgradeSkill(100011));

	TestTrue(TEXT("Learn first skill"), Sub->LearnOrUpgradeSkill(100004));
	TestEqual(TEXT("First skill costs one point"), Sub->GetAvailableSkillPoints(), 0);
	TestEqual(TEXT("First skill fills empty slot"), Sub->GetEquippedSkill(0), 100004);

	// 技能 4 级不能学符文；5 级花 1 点学习并自动激活
	Sub->AddDebugSkillPoints(6);
	for (int32 Lv = 2; Lv <= 4; ++Lv)
	{
		Sub->LearnOrUpgradeSkill(100004);
	}
	TestEqual(TEXT("HeavyStrike is Lv.4"), Sub->GetSkillLevel(100004), 4);
	TestFalse(TEXT("Cannot learn rune at skill Lv.4"), Sub->LearnSkillRune(TEXT("TestHeavyWave")));
	TestTrue(TEXT("Upgrade HeavyStrike to Lv.5"), Sub->LearnOrUpgradeSkill(100004));
	const int32 PointsBeforeRune = Sub->GetAvailableSkillPoints();
	TestTrue(TEXT("Learn rune1 at skill Lv.5"), Sub->LearnSkillRune(TEXT("TestHeavyWave")));
	TestEqual(TEXT("Rune costs one point"), Sub->GetAvailableSkillPoints(), PointsBeforeRune - 1);
	TestEqual(TEXT("Learned rune becomes active"), Sub->GetActiveSkillRune(100004), FName(TEXT("TestHeavyWave")));
	TestFalse(TEXT("Cannot learn the same rune twice"), Sub->LearnSkillRune(TEXT("TestHeavyWave")));
	TestFalse(TEXT("Cannot activate an unlearned rune"), Sub->ActivateSkillRune(TEXT("TestHeavyOpen")));

	// 学第二个符文后只有一个生效，已学符文免费切换
	TestTrue(TEXT("Learn rune2"), Sub->LearnSkillRune(TEXT("TestHeavyOpen")));
	const int32 PointsAfterRunes = Sub->GetAvailableSkillPoints();
	{
		TArray<TPair<const FWarRuneEntry*, int32>> Active;
		Sub->CollectActiveRunes(100004, 0, Active);
		TestEqual(TEXT("Only one skill rune active"), Active.Num(), 1);
		TestTrue(TEXT("Rune2 is the active one"), Active.Num() == 1 && Active[0].Key->RuneID == TEXT("TestHeavyOpen"));
	}
	TestTrue(TEXT("Switch back to rune1"), Sub->ActivateSkillRune(TEXT("TestHeavyWave")));
	TestEqual(TEXT("Switching is free"), Sub->GetAvailableSkillPoints(), PointsAfterRunes);
	TestEqual(TEXT("Rune1 active after switch"), Sub->GetActiveSkillRune(100004), FName(TEXT("TestHeavyWave")));

	// 首饰战纹独立叠加
	TestFalse(TEXT("Jewelry cannot empower a skill rune"), Sub->DebugSetWarRune(TEXT("TestHeavyWave"), 1));
	TestTrue(TEXT("Enable general war rune"), Sub->DebugSetWarRune(TEXT("TestOpening"), 2));
	{
		TArray<TPair<const FWarRuneEntry*, int32>> Active;
		Sub->CollectActiveRunes(100004, 0, Active);
		TestEqual(TEXT("2 active runes (1 skill + 1 jewelry)"), Active.Num(), 2);
	}

	// 重置清理
	Sub->ResetProgression();
	TestFalse(TEXT("Reset clears debug war rune"), Sub->HasJewelryWarRune(TEXT("TestOpening")));
	TestTrue(TEXT("Reset clears learned skills"), Sub->GetSkillLevels().IsEmpty());
	TestTrue(TEXT("Reset clears learned runes"), Sub->GetLearnedSkillRunes().IsEmpty());
	TestEqual(TEXT("Reset clears debug skill points"), Sub->GetAvailableSkillPoints(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FHeavyStrikeSkillTest,
	"BasicTPS.SkillSystem.HeavyStrike",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeavyStrikeSkillTest::RunTest(const FString& Parameters)
{
	// 1. 验证蒙太奇 SSH_Attack_15_Seq_Montage 及 5 个通知
	UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr,
		TEXT("/Game/EssentialSwordShieldAnimationPack/Animation/Sequence/SSH/Attack/SSH_Attack_15_Seq_Montage.SSH_Attack_15_Seq_Montage"));
	TestNotNull(TEXT("SSH_Attack_15_Seq_Montage exists"), Montage);
	if (!Montage) return false;
	TestTrue(TEXT("Montage length ~3.0s"), FMath::IsNearlyEqual(Montage->GetPlayLength(), 3.0f, 0.05f));

	bool bHasLockSkill = false, bHasLockMove = false, bHasWeaponTrace = false, bHasDisableRM = false, bHasSound = false;
	for (const FAnimNotifyEvent& E : Montage->Notifies)
	{
		if (const UANS_CombatActionLock* Lock = Cast<UANS_CombatActionLock>(E.NotifyStateClass))
		{
			if (Lock->LockTag == FCombatTags::State_LockSkill) bHasLockSkill = true;
			if (Lock->LockTag == FCombatTags::State_LockMove)  bHasLockMove = true;
		}
		else if (E.NotifyStateClass && E.NotifyStateClass->GetClass()->GetName().Contains(TEXT("ANS_WeaponTrace")))
		{
			bHasWeaponTrace = true;
			TestTrue(TEXT("ANS_WeaponTrace starts near 0.74s"), FMath::IsNearlyEqual(E.GetTriggerTime(), 0.74f, 0.05f));
		}
		else if (Cast<UAnimNotifyState_DisableRootMotion>(E.NotifyStateClass))
		{
			bHasDisableRM = true;
		}
		else if (Cast<UAnimNotify_PlaySound>(E.Notify))
		{
			bHasSound = true;
		}
	}
	TestTrue(TEXT("Has State_LockSkill notify"), bHasLockSkill);
	TestTrue(TEXT("Has State_LockMove notify"), bHasLockMove);
	TestTrue(TEXT("Has ANS_WeaponTrace notify"), bHasWeaponTrace);
	TestTrue(TEXT("Has DisableRootMotion notify"), bHasDisableRM);
	TestTrue(TEXT("Has Swing PlaySound notify"), bHasSound);

	// 2. 验证 BP_SKLG_HeavyStrike 类默认值（300% 伤害 / 不计算装备元素 / 绑定 SSH_Attack_15_Seq_Montage）
	UClass* HeavyClass = LoadClass<USkillLogicBase>(nullptr,
		TEXT("/Game/TableDataExtra/Skills/BP_SKLG_HeavyStrike.BP_SKLG_HeavyStrike_C"));
	TestNotNull(TEXT("BP_SKLG_HeavyStrike class loads"), HeavyClass);
	if (!HeavyClass) return false;

	USkillLogicBase* HeavyCDO = Cast<USkillLogicBase>(HeavyClass->GetDefaultObject());
	TestEqual(TEXT("HeavyStrike DamagePercent == 300"), HeavyCDO->DamagePercent, 300);
	TestEqual(TEXT("HeavyStrike BaseHarm == 0"), HeavyCDO->BaseHarm, 0);
	TestFalse(TEXT("HeavyStrike disables gear elements"), HeavyCDO->bUseGearElements);
	TestEqual(TEXT("HeavyStrike uses SSH_Attack_15_Seq_Montage"), HeavyCDO->SkillMontage.Get(), Montage);

	// 3. 验证 SkillBaseVo 已登记 ID=100004 重击
	UDataTable* SkillTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/TableData/SkillBaseVo.SkillBaseVo"));
	TestNotNull(TEXT("SkillBaseVo loads"), SkillTable);
	FSkillBaseVo* HeavyRow = SkillTable ? SkillTable->FindRow<FSkillBaseVo>(FName(TEXT("HeavyStrike")), TEXT("Test")) : nullptr;
	TestNotNull(TEXT("HeavyStrike row exists in SkillBaseVo"), HeavyRow);
	if (!HeavyRow) return false;
	TestEqual(TEXT("HeavyStrike ID == 100004"), HeavyRow->ID, 100004);
	TestEqual(TEXT("HeavyStrike visual == BP_SKLG_HeavyStrike"), HeavyRow->skillVisualDataID, FString(TEXT("BP_SKLG_HeavyStrike")));
	TestEqual(TEXT("HeavyStrike EffectType == 1 (physical)"), HeavyRow->EffectType, 1);

	// 4. 实战校验：1 点怒气消耗 + 300% 纯物理伤害 + 即使英雄全身堆满火/冰/电也不产生任何元素伤害或元素状态
	UWorld* World = UWorld::CreateWorld(EWorldType::GamePreview, false);
	if (!World) return false;
	AHeroCharacter* Hero = World->SpawnActor<AHeroCharacter>();
	AMonsterCharacter* Monster = World->SpawnActor<AMonsterCharacter>();
	if (Hero && Monster && Hero->CharacterDataComp && Monster->CharacterDataComp)
	{
		Hero->CharacterDataComp->Faction = ECombatFaction::Hero;
		Monster->CharacterDataComp->Faction = ECombatFaction::Monster;

		int32 HeroAttrs[AttributeEnum::MAX];
		FMemory::Memzero(HeroAttrs, sizeof(HeroAttrs));
		HeroAttrs[AttributeEnum::HP] = 200;
		HeroAttrs[AttributeEnum::MP] = 120;
		HeroAttrs[AttributeEnum::AttackLow] = 20;
		HeroAttrs[AttributeEnum::AttackHigh] = 20;
		HeroAttrs[AttributeEnum::Critical] = 0;
		HeroAttrs[AttributeEnum::ElementFire] = 50;
		HeroAttrs[AttributeEnum::ElementIce] = 50;
		HeroAttrs[AttributeEnum::ElementLightning] = 50;
		Hero->CharacterDataComp->ApplyBaseAttributes(HeroAttrs, AttributeEnum::MAX);
		Hero->CharacterDataComp->SetCurrentHP(200);
		Hero->CharacterDataComp->SetCurrentMP(100);

		int32 MonAttrs[AttributeEnum::MAX];
		FMemory::Memzero(MonAttrs, sizeof(MonAttrs));
		MonAttrs[AttributeEnum::HP] = 500;
		MonAttrs[AttributeEnum::Defence] = 0;
		Monster->CharacterDataComp->ApplyBaseAttributes(MonAttrs, AttributeEnum::MAX);
		Monster->CharacterDataComp->SetCurrentHP(500);

		// 怒气校验：重击消耗 1 点怒气（与普攻 0 点区分）
		TestEqual(TEXT("HeavyStrike rage cost is 1"), Hero->GetSkillRageCost(100004, HeavyRow), 1);
		Hero->SetCurrentRage(0.0f);
		TestFalse(TEXT("0 rage cannot pay for HeavyStrike"), Hero->HasEnoughRage(Hero->GetSkillRageCost(100004, HeavyRow)));
		Hero->SetCurrentRage(1.0f);
		TestTrue(TEXT("1 rage pays for HeavyStrike"), Hero->HasEnoughRage(Hero->GetSkillRageCost(100004, HeavyRow)));

		// 伤害管线校验：20 固定攻击 × 300% = 60 物理伤，且忽略英雄身上的 50 火 / 50 冰 / 50 电元素伤
		USkillLogicBase* HeavyInst = NewObject<USkillLogicBase>(Hero, HeavyClass);
		FEffectContext Ctx;
		Ctx.Instigator = Hero;
		Ctx.TargetActor = Monster;
		Ctx.SkillBaseVo = HeavyRow;
		Ctx.SkillLogic = HeavyInst;

		const FCombatResult Res = UCombatCalculator::DamagePipeline(Hero, Monster, Ctx);
		TestFalse(TEXT("DamagePipeline respects bUseGearElements == false"), Res.Calc.bUseGearElements);
		TestTrue(TEXT("DamagePipeline uses 3.0x (300%) SkillMultiplier"), FMath::IsNearlyEqual(Res.Calc.SkillMultiplier, 3.0f, 1e-3f));
		TestEqual(TEXT("Pure physical 20 * 300% = 60 damage (0 element damage)"), Res.FinalDamage, 60);
		float Dur = 0.0f, Val = 0.0f;
		TestFalse(TEXT("No Burn proc"), Res.GetElementProc(EElementProc::Burn, Dur, Val));
		TestFalse(TEXT("No Chill proc"), Res.GetElementProc(EElementProc::Chill, Dur, Val));
		TestFalse(TEXT("No Lightning proc"), Res.GetElementProc(EElementProc::Lightning, Dur, Val));
	}

	World->DestroyWorld(false);
	return true;
}

#endif

bool USkillSystemAssetBuilder::BuildD2SkillTreeAssets()
{
#if WITH_EDITOR
	using namespace SkillWBPBuilderInternal;

	// ---------------- 1. 更新 DA_SkillSystemConfig ----------------
	USkillSystemConfigDataAsset* Config = LoadObject<USkillSystemConfigDataAsset>(nullptr,
		TEXT("/Game/Data/Skill/DA_SkillSystemConfig.DA_SkillSystemConfig"));
	if (!Config)
	{
		UE_LOG(LogSkillSystemBuilder, Error, TEXT("Failed to load DA_SkillSystemConfig"));
		return false;
	}
	Config->Modify();
	Config->MaxSkillLevel = 10;

	// 按默认目录重建槽位，保留资产中配置的图标、描述和符文参数。
	TArray<FSkillSlotCatalog> Catalogs = GetDefault<USkillSystemConfigDataAsset>()->SlotCatalogs;
	for (FSkillSlotCatalog& Catalog : Catalogs)
	{
		for (FSkillUnlockEntry& Entry : Catalog.Skills)
		{
			if (const FSkillUnlockEntry* Existing = Config->FindSkillEntry(Entry.SkillID))
			{
				Entry.Icon = Existing->Icon;
				Entry.DescriptionOverride = Existing->DescriptionOverride;
				Entry.DisplayNameOverride = Existing->DisplayNameOverride;
			}
		}
	}
	Config->SlotCatalogs = MoveTemp(Catalogs);
	Config->SkillRunes.RemoveAll([Config](const FWarRuneEntry& Rune)
	{
		return !Config->FindSkillEntry(Rune.SkillID);
	});
	if (!SaveAsset(Config))
	{
		UE_LOG(LogSkillSystemBuilder, Error, TEXT("Failed to save DA_SkillSystemConfig"));
		return false;
	}
	UE_LOG(LogSkillSystemBuilder, Display, TEXT("Updated DA_SkillSystemConfig: MaxSkillLevel=%d, KeptRunes=%d"), Config->MaxSkillLevel, Config->SkillRunes.Num());

	// ---------------- 2. 写入 8 个技能蓝图的适度「每级加成」 ----------------
	struct FLevelBonusSpec { const TCHAR* Path; TArray<TPair<const TCHAR*, float>> Bonus; };
	const FLevelBonusSpec BonusSpecs[] = {
		{ TEXT("/Game/TableDataExtra/Skills/BP_SKLG_HeavyStrike.BP_SKLG_HeavyStrike"), { { TEXT("DamagePercent"), 15.f }, { TEXT("BaseHarm"), 2.f } } },
		{ TEXT("/Game/TableDataExtra/Skills/Warrior/BP_SKLG_Whirlwind.BP_SKLG_Whirlwind"), { { TEXT("DamagePercent"), 5.f } } },
		{ TEXT("/Game/TableDataExtra/Skills/Warrior/BP_SKLG_LeapStrike.BP_SKLG_LeapStrike"), { { TEXT("DamagePercent"), 12.f } } },
		{ TEXT("/Game/TableDataExtra/Skills/Warrior/BP_SKLG_ThrowingAxe.BP_SKLG_ThrowingAxe"), { { TEXT("DamagePercent"), 10.f }, { TEXT("BaseHarm"), 4.f } } },
		{ TEXT("/Game/TableDataExtra/Skills/Warrior/BP_SKLG_Smite.BP_SKLG_Smite"), { { TEXT("DamagePercent"), 10.f } } },
		{ TEXT("/Game/TableDataExtra/Skills/Warrior/BP_SKLG_JudgementMark.BP_SKLG_JudgementMark"), { { TEXT("DamagePercent"), 10.f } } },
		{ TEXT("/Game/TableDataExtra/Skills/Warrior/BP_SKLG_HolyShield.BP_SKLG_HolyShield"), { { TEXT("BaseShieldAmount"), 8.f } } },
		{ TEXT("/Game/TableDataExtra/Skills/Warrior/BP_SKLG_StormBanner.BP_SKLG_StormBanner"), { { TEXT("BannerDuration"), 0.5f } } },
	};
	for (const FLevelBonusSpec& Spec : BonusSpecs)
	{
		if (UBlueprint* BP = LoadObject<UBlueprint>(nullptr, Spec.Path))
		{
			if (UClass* GenClass = BP->GeneratedClass)
			{
				if (USkillLogicBase* CDO = Cast<USkillLogicBase>(GenClass->GetDefaultObject()))
				{
					CDO->Modify();
					CDO->LevelBonus.Reset();
					for (const auto& KV : Spec.Bonus)
					{
						CDO->LevelBonus.Add(FName(KV.Key), KV.Value);
					}
					FBlueprintEditorUtils::MarkBlueprintAsModified(BP);
					FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
					SaveAsset(BP);
				}
			}
		}
	}

	// 正式界面在三个 WBP 中维护，刷新技能数据时不覆盖美术排版。
	return VerifySkillSystemWBPAssets();
#else
	return false;
#endif
}
