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
	RefreshDetailPanel();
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
		AvailablePointsText->SetText(FText::FromString(FString::Printf(TEXT("已掌握   %d   项"), Subsystem->GetMasteredSkillCount())));
	}
	if (TotalExpText)
	{
		TotalExpText->SetText(FText::FromString(FString::Printf(
			TEXT("本局经验   %lld          下一技能点   %d  /  %d"), TotalExp, StepExp, NextReq)));
	}
	if (ExpProgressBar)
	{
		ExpProgressBar->SetPercent(Pct);
	}
	if (FooterHintText)
	{
		FooterHintText->SetText(FText::FromString(
			TEXT("拾取经验球积累经验，升级时从三项技能中选择一项。\n重复选择可提升等级。同槽技能可随时切换，回营地后重置。")));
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
		Tab->RefreshDisplay(SlotIdx, KeyCap, Title, EquippedName, UnlockedCount, TotalCount, SelectedSlotIndex == SlotIdx);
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
		const FString Rank = State.Level > 0
			? FString::Printf(TEXT("等级   %d / %d"), State.Level, State.MaxLevel)
			: FString::Printf(TEXT("未掌握     ·     等级 %d 预览"), State.ShownLevel);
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
	if (DetailDescText) DetailDescText->SetText(State.Description);
	if (DetailCostText)
	{
		FString Requirement;
		if (!State.bIsUnlocked)
		{
			Requirement = State.PrerequisiteSkillID > 0
				? FString::Printf(TEXT("需先掌握「%s」"), *State.PrerequisiteName.ToString())
				: TEXT("在升级时选择此技能即可掌握。");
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
			DetailActionButtonText->SetText(FText::FromString(TEXT("未掌握")));
			DetailActionButton->SetIsEnabled(false);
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
