#include "SkillScreenWidget.h"

#include "SkillNodeCardWidget.h"
#include "SkillSlotTabWidget.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillSystemConfigDataAsset.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/Widget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"

void USkillScreenWidget::Setup(USkillProgressionSubsystem* InSubsystem)
{
	if (Subsystem)
	{
		Subsystem->OnSkillProgressionChanged.RemoveDynamic(this, &USkillScreenWidget::HandleProgressionChanged);
	}
	Subsystem = InSubsystem;
	if (Subsystem)
	{
		Subsystem->OnSkillProgressionChanged.AddUniqueDynamic(this, &USkillScreenWidget::HandleProgressionChanged);
	}
	if (IsConstructed())
	{
		RefreshAll();
	}
}

void USkillScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (DetailActionButton)
	{
		DetailActionButton->OnClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleDetailActionClicked);
	}
	if (CloseButton)
	{
		CloseButton->OnClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleCloseClicked);
	}
	EnsureMasteryRow();

	if (Subsystem)
	{
		Subsystem->OnSkillProgressionChanged.AddUniqueDynamic(this, &USkillScreenWidget::HandleProgressionChanged);
		RefreshAll();
	}
}

void USkillScreenWidget::NativeDestruct()
{
	if (Subsystem)
	{
		Subsystem->OnSkillProgressionChanged.RemoveDynamic(this, &USkillScreenWidget::HandleProgressionChanged);
	}
	if (DetailActionButton)
	{
		DetailActionButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandleDetailActionClicked);
	}
	if (CloseButton)
	{
		CloseButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandleCloseClicked);
	}
	Super::NativeDestruct();
}

void USkillScreenWidget::SelectSlot(int32 NewSlotIndex)
{
	SelectedSlotIndex = FMath::Max(0, NewSlotIndex);
	SelectedSkillID = 0;
	RefreshAll();
}

void USkillScreenWidget::RefreshAll()
{
	if (!Subsystem)
	{
		return;
	}
	const int32 NumSlots = Subsystem->GetSlotCount();
	if (NumSlots > 0)
	{
		SelectedSlotIndex = FMath::Clamp(SelectedSlotIndex, 0, NumSlots - 1);
	}
	RefreshHeader();
	RefreshSlotTabs();
	RefreshSkillList();
	RefreshMasteryRow();
	RefreshDetailPanel();
}

void USkillScreenWidget::EnsureMasteryRow()
{
	if (MasteryRow || !WidgetTree || !SelectedSlotHeaderText)
	{
		return;
	}
	UPanelWidget* ParentPanel = SelectedSlotHeaderText->GetParent();
	if (!ParentPanel)
	{
		return;
	}
	MasteryRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MasteryRow"));
	MasteryText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("MasteryText"));
	MasteryButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("MasteryButton"));
	MasteryButtonText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("MasteryButtonText"));

	// 字体、按钮样式照抄蓝图里现有的控件，保证中文字体和整体风格一致
	FSlateFontInfo Font = SelectedSlotHeaderText->GetFont();
	Font.Size = FMath::Clamp(Font.Size - 4, 12, 16);
	MasteryText->SetFont(Font);
	MasteryText->SetColorAndOpacity(FSlateColor(FLinearColor(.94f, .74f, .39f, 1.f)));
	if (DetailActionButtonText)
	{
		FSlateFontInfo ButtonFont = DetailActionButtonText->GetFont();
		ButtonFont.Size = FMath::Clamp(ButtonFont.Size - 4, 12, 15);
		MasteryButtonText->SetFont(ButtonFont);
		MasteryButtonText->SetColorAndOpacity(DetailActionButtonText->GetColorAndOpacity());
	}
	if (DetailActionButton)
	{
		MasteryButton->SetStyle(DetailActionButton->GetStyle());
	}
	MasteryButton->SetContent(MasteryButtonText);
	MasteryButton->OnClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleMasteryClicked);

	if (UHorizontalBoxSlot* TextSlot = MasteryRow->AddChildToHorizontalBox(MasteryText))
	{
		TextSlot->SetVerticalAlignment(VAlign_Center);
		TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	if (UHorizontalBoxSlot* ButtonSlot = MasteryRow->AddChildToHorizontalBox(MasteryButton))
	{
		ButtonSlot->SetVerticalAlignment(VAlign_Center);
	}

	if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(ParentPanel))
	{
		// WBP 里技能列表区是画布：标题 0~40、分隔线 52、列表从 79 开始。精通行放在分隔线下面，列表整体下移让出位置
		constexpr float RowTop = 62.0f;
		constexpr float RowHeight = 34.0f;
		constexpr float ListShift = 44.0f;
		const UCanvasPanelSlot* HeaderSlot = Cast<UCanvasPanelSlot>(SelectedSlotHeaderText->Slot);
		const float RowWidth = HeaderSlot ? HeaderSlot->GetSize().X : 550.0f;
		if (UCanvasPanelSlot* RowSlot = Canvas->AddChildToCanvas(MasteryRow))
		{
			RowSlot->SetPosition(FVector2D(0.0f, RowTop));
			RowSlot->SetSize(FVector2D(RowWidth, RowHeight));
		}
		if (UWidget* ListScroll = WidgetTree->FindWidget(TEXT("SkillListScroll")))
		{
			if (UCanvasPanelSlot* ListSlot = Cast<UCanvasPanelSlot>(ListScroll->Slot))
			{
				const FVector2D Pos = ListSlot->GetPosition();
				const FVector2D Size = ListSlot->GetSize();
				ListSlot->SetPosition(FVector2D(Pos.X, Pos.Y + ListShift));
				ListSlot->SetSize(FVector2D(Size.X, FMath::Max(100.0f, Size.Y - ListShift)));
			}
		}
	}
	else
	{
		const int32 HeaderIndex = ParentPanel->GetChildIndex(SelectedSlotHeaderText);
		if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(ParentPanel->InsertChildAt(HeaderIndex + 1, MasteryRow)))
		{
			VSlot->SetHorizontalAlignment(HAlign_Fill);
			VSlot->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 12.0f));
		}
	}
}

void USkillScreenWidget::RefreshMasteryRow()
{
	if (!MasteryRow || !Subsystem)
	{
		return;
	}
	const int32 Level = Subsystem->GetSlotMastery(SelectedSlotIndex);
	const int32 MaxLevel = Subsystem->GetMasteryMaxLevel();
	const FString Effect = Subsystem->DescribeMastery(Level);
	FString Line = FString::Printf(TEXT("槽位精通  Lv %d / %d"), Level, MaxLevel);
	if (!Effect.IsEmpty())
	{
		Line += FString::Printf(TEXT("     %s"), *Effect);
	}
	const bool bMax = Level >= MaxLevel;
	if (bMax)
	{
		Line += TEXT("     （已满）");
	}
	MasteryText->SetText(FText::FromString(Line));
	MasteryButtonText->SetText(FText::FromString(TEXT("  +  升级（1 点）  ")));
	MasteryButton->SetVisibility(bMax ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	MasteryButton->SetIsEnabled(Subsystem->CanUpgradeSlotMastery(SelectedSlotIndex));
	MasteryButton->SetToolTipText(bMax ? FText::GetEmpty()
		: FText::FromString(FString::Printf(TEXT("下一级：%s（本槽所有技能）"), *Subsystem->DescribeMastery(Level + 1))));
}

void USkillScreenWidget::HandleMasteryClicked()
{
	if (Subsystem)
	{
		Subsystem->UpgradeSlotMastery(SelectedSlotIndex);
	}
}

void USkillScreenWidget::RefreshHeader()
{
	const int64 TotalExp = Subsystem->GetTotalSkillExp();
	int32 StepExp = 0;
	int32 NextReq = 1;
	float Pct = 0.0f;
	Subsystem->GetNextPointExpProgress(StepExp, NextReq, Pct);

	if (AvailablePointsText)
	{
		AvailablePointsText->SetText(FText::FromString(FString::Printf(TEXT("可用技能点   %d"), Subsystem->GetAvailableSkillPoints())));
	}
	if (TotalExpText)
	{
		TotalExpText->SetText(FText::FromString(FString::Printf(
			TEXT("技能经验   %lld          下一技能点   %d  /  %d"), TotalExp, StepExp, NextReq)));
	}
	if (ExpProgressBar)
	{
		ExpProgressBar->SetPercent(Pct);
	}
	if (FooterHintText)
	{
		FooterHintText->SetText(FText::FromString(
			TEXT("经验球同时积累技能点（永久）和战纹（本局，回营地清空）。学技能 1 点，槽位精通每级 1 点。\n拿到某个技能的战纹后，可在这里把同槽技能免费切换过去。")));
	}
}

void USkillScreenWidget::RefreshSlotTabs()
{
	if (!SlotTabsBox || !SkillSlotTabClass)
	{
		return;
	}

	const int32 NumSlots = Subsystem->GetSlotCount();
	if (SpawnedSlotTabs.Num() != NumSlots)
	{
		SlotTabsBox->ClearChildren();
		SpawnedSlotTabs.Reset();
		for (int32 SlotIdx = 0; SlotIdx < NumSlots; ++SlotIdx)
		{
			USkillSlotTabWidget* Tab = CreateWidget<USkillSlotTabWidget>(this, SkillSlotTabClass);
			if (!Tab) continue;
			Tab->SlotIndex = SlotIdx;
			Tab->OnTabClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleSlotTabClicked);
			if (UHorizontalBoxSlot* HS = SlotTabsBox->AddChildToHorizontalBox(Tab))
			{
				HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				HS->SetPadding(FMargin(0.0f, 0.0f, (SlotIdx + 1 < NumSlots) ? 10.0f : 0.0f, 0.0f));
			}
			SpawnedSlotTabs.Add(Tab);
		}
	}

	for (int32 SlotIdx = 0; SlotIdx < SpawnedSlotTabs.Num(); ++SlotIdx)
	{
		USkillSlotTabWidget* Tab = SpawnedSlotTabs[SlotIdx];
		if (!Tab) continue;
		const FText KeyCap = Subsystem->GetSlotKeyCapLabel(SlotIdx);
		const FText Title = Subsystem->GetSlotTitle(SlotIdx);
		const FString EquippedName = Subsystem->GetEquippedSkillDisplayName(SlotIdx);
		int32 UnlockedCount = 0;
		int32 TotalCount = 0;
		Subsystem->GetSlotUnlockCount(SlotIdx, UnlockedCount, TotalCount);
		Tab->RefreshDisplay(SlotIdx, KeyCap, Title, EquippedName, UnlockedCount, TotalCount, SelectedSlotIndex == SlotIdx,
			Subsystem->GetSlotMastery(SlotIdx));
	}
}

void USkillScreenWidget::RefreshSkillList()
{
	if (SelectedSlotHeaderText)
	{
		const FString SlotTitle = Subsystem->GetSlotTitle(SelectedSlotIndex).ToString();
		SelectedSlotHeaderText->SetText(FText::FromString(FString::Printf(TEXT("%s    /    %s"), *SlotTitle, *SlotDisplayLabel(SelectedSlotIndex))));
	}

	if (!SkillListBox)
	{
		return;
	}

	SkillListBox->ClearChildren();
	SpawnedCards.Reset();

	const TArray<FSkillNodeViewState> States = Subsystem->BuildSlotSkillStates(SelectedSlotIndex);
	if (States.Num() == 0)
	{
		SelectedSkillID = 0;
		return;
	}

	bool bSelectedValid = false;
	for (const FSkillNodeViewState& S : States)
	{
		if (S.SkillID == SelectedSkillID)
		{
			bSelectedValid = true;
			break;
		}
	}
	if (!bSelectedValid)
	{
		const int32 EquippedID = Subsystem->GetEquippedSkill(SelectedSlotIndex);
		SelectedSkillID = (EquippedID > 0) ? EquippedID : States[0].SkillID;
	}

	if (!SkillNodeCardClass)
	{
		return;
	}

	for (const FSkillNodeViewState& S : States)
	{
		USkillNodeCardWidget* Card = CreateWidget<USkillNodeCardWidget>(this, SkillNodeCardClass);
		if (!Card) continue;
		Card->SetSkillState(S, S.SkillID == SelectedSkillID);
		Card->OnCardSelected.AddUniqueDynamic(this, &USkillScreenWidget::HandleSkillCardSelected);
		Card->OnCardActionClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleSkillCardAction);
		if (UVerticalBoxSlot* VS = SkillListBox->AddChildToVerticalBox(Card))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
		}
		SpawnedCards.Add(Card);
	}
}

void USkillScreenWidget::RefreshDetailPanel()
{
	FSkillNodeViewState State;
	if (SelectedSkillID <= 0 || !Subsystem->BuildSkillViewState(SelectedSkillID, State))
	{
		if (DetailIcon) DetailIcon->SetVisibility(ESlateVisibility::Collapsed);
		if (DetailSkillNameText) DetailSkillNameText->SetText(FText::FromString(TEXT("未选择技能")));
		if (DetailTierText)      DetailTierText->SetText(FText::GetEmpty());
		if (DetailMetaText)      DetailMetaText->SetText(FText::GetEmpty());
		if (DetailDescText)      DetailDescText->SetText(FText::FromString(TEXT("请在左侧选择一个技能查看详情。")));
		if (DetailCostText)      DetailCostText->SetText(FText::GetEmpty());
		if (DetailHintText)      DetailHintText->SetText(FText::GetEmpty());
		if (DetailActionButton)  DetailActionButton->SetIsEnabled(false);
		if (DetailActionButtonText) DetailActionButtonText->SetText(FText::FromString(TEXT("—")));
		return;
	}

	const FString SlotLabel = SlotDisplayLabel(State.SlotIndex);
	if (DetailIcon)
	{
		UTexture2D* IconTexture = State.Icon.LoadSynchronous();
		DetailIcon->SetBrushFromTexture(IconTexture, false);
		DetailIcon->SetVisibility(IconTexture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (DetailSkillNameText) DetailSkillNameText->SetText(State.DisplayName);
	if (DetailTierText)
	{
		FString Rank = State.bIsUnlocked ? FString(TEXT("已学会")) : FString(TEXT("未学会"));
		if (State.MasteryLevel > 0)
		{
			Rank += FString::Printf(TEXT("     ·     槽位精通 Lv%d：%s"), State.MasteryLevel, *Subsystem->DescribeMastery(State.MasteryLevel));
		}
		DetailTierText->SetText(FText::FromString(Rank));
	}
	if (DetailMetaText)
	{
		const FString Cooldown = State.CooldownSeconds > 0.f
			? FString::Printf(TEXT("%g 秒"), State.CooldownSeconds)
			: FString(TEXT("无"));
		DetailMetaText->SetText(FText::FromString(FString::Printf(
			TEXT("冷却   %s            怒气   %d            体力   %d"), *Cooldown, State.RageCost, State.StaminaCost)));
	}
	if (DetailDescText)
	{
		FString Desc = State.Description.ToString();
		const FString Runes = Subsystem->DescribeSkillRunes(State.SkillID);
		if (!Runes.IsEmpty())
		{
			Desc += FString::Printf(TEXT("\n\n本局战纹：%s"), *Runes);
		}
		DetailDescText->SetText(FText::FromString(Desc));
	}
	if (DetailCostText)
	{
		FString Requirement;
		if (!State.bIsUnlocked)
		{
			const int32 Cost = Subsystem->GetSkillLearnCost();
			if (State.PrerequisiteSkillID > 0 && !Subsystem->IsSkillUnlocked(State.PrerequisiteSkillID))
			{
				Requirement = FString::Printf(TEXT("需先学会「%s」"), *State.PrerequisiteName.ToString());
			}
			else
			{
				Requirement = FString::Printf(TEXT("学习需要 %d 技能点（当前 %d）"), Cost, Subsystem->GetAvailableSkillPoints());
			}
		}
		DetailCostText->SetText(FText::FromString(Requirement));
	}
	if (DetailHintText)
	{
		FString Hint;
		if (State.bIsUnlocked)
		{
			if (State.bMissingRequiredShield) Hint = TEXT("需装备盾牌才能使用。");
			else if (State.bIsEquipped) Hint = FString::Printf(TEXT("按 %s 施放"), *SlotLabel);
			else Hint = FString::Printf(TEXT("装备后替换 %s 上的技能。"), *SlotLabel);
		}
		DetailHintText->SetText(FText::FromString(Hint));
	}

	if (DetailActionButton && DetailActionButtonText)
	{
		if (State.bIsEquipped)
		{
			DetailActionButtonText->SetText(FText::FromString(TEXT("已装备")));
			DetailActionButton->SetIsEnabled(false);
		}
		else if (State.bIsUnlocked)
		{
			DetailActionButtonText->SetText(FText::FromString(FString::Printf(TEXT("装备至   %s"), *SlotLabel)));
			DetailActionButton->SetIsEnabled(true);
		}
		else
		{
			DetailActionButtonText->SetText(FText::FromString(FString::Printf(TEXT("学习（%d 点）"), Subsystem->GetSkillLearnCost())));
			DetailActionButton->SetIsEnabled(State.bCanLearn);
		}
	}
}

FString USkillScreenWidget::SlotDisplayLabel(int32 SlotIndex) const
{
	return Subsystem ? Subsystem->GetSlotKeyCapLabel(SlotIndex).ToString() : FString::Printf(TEXT("槽%d"), SlotIndex + 1);
}

void USkillScreenWidget::HandleProgressionChanged()
{
	RefreshAll();
}

void USkillScreenWidget::HandleSlotTabClicked(int32 SlotIndex)
{
	SelectSlot(SlotIndex);
}

void USkillScreenWidget::HandleSkillCardSelected(int32 SkillID)
{
	SelectedSkillID = SkillID;
	RefreshSkillList();
	RefreshDetailPanel();
}

void USkillScreenWidget::HandleSkillCardAction(int32 SkillID)
{
	if (!Subsystem || SkillID <= 0)
	{
		return;
	}
	SelectedSkillID = SkillID;
	if (Subsystem->IsSkillUnlocked(SkillID))
	{
		Subsystem->EquipSkillToSlot(SelectedSlotIndex, SkillID);
	}
	else if (Subsystem->LearnSkill(SkillID))
	{
		Subsystem->EquipSkillToSlot(SelectedSlotIndex, SkillID);  // 学会就直接换上，马上能试
	}
}

void USkillScreenWidget::HandleDetailActionClicked()
{
	HandleSkillCardAction(SelectedSkillID);
}

void USkillScreenWidget::HandleCloseClicked()
{
	if (Subsystem)
	{
		Subsystem->CloseSkillScreen();
	}
}
