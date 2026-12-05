#include "SkillScreenWidget.h"

#include "SkillNodeCardWidget.h"
#include "SkillSlotTabWidget.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillSystemConfigDataAsset.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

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
	const int32 AvailPts = Subsystem->GetAvailableSkillPoints();
	const int64 TotalExp = Subsystem->GetTotalSkillExp();
	int32 StepExp = 0;
	int32 NextReq = 1;
	float Pct = 0.0f;
	Subsystem->GetNextPointExpProgress(StepExp, NextReq, Pct);

	if (AvailablePointsText)
	{
		AvailablePointsText->SetText(FText::FromString(FString::Printf(TEXT("可用技能点：%d"), AvailPts)));
		AvailablePointsText->SetColorAndOpacity(FSlateColor(
			AvailPts > 0 ? FLinearColor(0.98f, 0.84f, 0.36f, 1.0f) : FLinearColor(0.78f, 0.73f, 0.62f, 1.0f)));
	}
	if (TotalExpText)
	{
		TotalExpText->SetText(FText::FromString(FString::Printf(
			TEXT("总技能经验：%lld   ·   距下一点技能点：%d / %d"), TotalExp, StepExp, NextReq)));
	}
	if (ExpProgressBar)
	{
		ExpProgressBar->SetPercent(Pct);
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
		SelectedSlotHeaderText->SetText(FText::FromString(
			FString::Printf(TEXT("槽位 %d [%s] 可选技能  ·  %s"),
				SelectedSlotIndex + 1, *SlotDisplayLabel(SelectedSlotIndex), *SlotTitle)));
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

	static const TCHAR* TierNames[] = { TEXT("基础"), TEXT("进阶"), TEXT("高阶"), TEXT("精通") };
	const TCHAR* TierStr = TierNames[FMath::Clamp(State.Tier - 1, 0, 3)];
	const FString SlotLabel = SlotDisplayLabel(State.SlotIndex);

	if (DetailSkillNameText)
	{
		DetailSkillNameText->SetText(State.DisplayName);
	}
	if (DetailTierText)
	{
		DetailTierText->SetText(FText::FromString(FString::Printf(
			TEXT("归属：槽位 %d [%s]   ·   阶位：%s   ·   仅学习激活（无升级）"),
			State.SlotIndex + 1, *SlotLabel, TierStr)));
	}
	if (DetailMetaText)
	{
		const FString CdStr = State.CooldownSeconds > 0.0f
			? FString::Printf(TEXT("%.1f 秒"), State.CooldownSeconds)
			: TEXT("无 / 被动");
		DetailMetaText->SetText(FText::FromString(FString::Printf(
			TEXT("冷却：%s   |   怒气消耗：%d   |   体力消耗：%d"), *CdStr, State.RageCost, State.StaminaCost)));
	}
	if (DetailDescText)
	{
		DetailDescText->SetText(State.Description);
	}
	if (DetailCostText)
	{
		FString CostLine;
		if (State.bIsUnlocked)
		{
			CostLine = TEXT("学习状态：已永久激活（无需升级）");
		}
		else
		{
			CostLine = FString::Printf(TEXT("学习消耗：%d 点技能点"), State.PointCost);
			if (State.RequiredClearedRegion > 0)
			{
				CostLine += FString::Printf(TEXT("   ·   前置条件：通关区域 %d"), State.RequiredClearedRegion);
			}
			if (State.PrerequisiteSkillID > 0)
			{
				CostLine += FString::Printf(TEXT("   ·   前置技能：%s"), *State.PrerequisiteName.ToString());
			}
		}
		DetailCostText->SetText(FText::FromString(CostLine));
	}
	if (DetailHintText)
	{
		if (State.bIsEquipped)
		{
			DetailHintText->SetText(FText::FromString(FString::Printf(
				TEXT("当前已装备在槽位 %d [%s]，战斗中即可释放。"), State.SlotIndex + 1, *SlotLabel)));
			DetailHintText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.82f, 0.44f, 1.0f)));
		}
		else if (State.bIsUnlocked)
		{
			DetailHintText->SetText(FText::FromString(FString::Printf(
				TEXT("该技能已激活，点击下方按钮可免费切换装备到槽位 %d [%s]。"), State.SlotIndex + 1, *SlotLabel)));
			DetailHintText->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.80f, 0.68f, 1.0f)));
		}
		else if (State.bCanLearn)
		{
			DetailHintText->SetText(FText::FromString(TEXT("条件已满足，点击下方按钮即可学习并激活该技能。")));
			DetailHintText->SetColorAndOpacity(FSlateColor(FLinearColor(0.58f, 0.92f, 0.56f, 1.0f)));
		}
		else
		{
			DetailHintText->SetText(State.LockReason);
			DetailHintText->SetColorAndOpacity(FSlateColor(FLinearColor(0.86f, 0.44f, 0.36f, 1.0f)));
		}
	}

	if (DetailActionButton && DetailActionButtonText)
	{
		if (State.bIsEquipped)
		{
			DetailActionButtonText->SetText(FText::FromString(FString::Printf(TEXT("已装备在 [%s]"), *SlotLabel)));
			DetailActionButton->SetIsEnabled(false);
		}
		else if (State.bIsUnlocked)
		{
			DetailActionButtonText->SetText(FText::FromString(FString::Printf(TEXT("装备到 [%s]"), *SlotLabel)));
			DetailActionButton->SetIsEnabled(true);
		}
		else if (State.bCanLearn)
		{
			DetailActionButtonText->SetText(FText::FromString(FString::Printf(TEXT("学习并激活（消耗 %d 点）"), State.PointCost)));
			DetailActionButton->SetIsEnabled(true);
		}
		else
		{
			const FString ReasonStr = State.LockReason.IsEmpty()
				? FString::Printf(TEXT("未满足条件（需 %d 点）"), State.PointCost)
				: FString::Printf(TEXT("%s（需 %d 点）"), *State.LockReason.ToString(), State.PointCost);
			DetailActionButtonText->SetText(FText::FromString(ReasonStr));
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
	if (!Subsystem->IsSkillUnlocked(SkillID))
	{
		Subsystem->LearnSkill(SkillID);
	}
	else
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
