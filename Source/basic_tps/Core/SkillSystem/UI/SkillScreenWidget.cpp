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
	bPickMode = Subsystem->HasPendingPick();
	const ESlateVisibility NormalOnly = bPickMode ? ESlateVisibility::Collapsed : ESlateVisibility::Visible;
	if (SlotTabsBox) SlotTabsBox->SetVisibility(NormalOnly);
	if (CloseButton) CloseButton->SetVisibility(NormalOnly);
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
		AvailablePointsText->SetText(FText::FromString(bPickMode
			? FString::Printf(TEXT("三选一：还可以选 %d 次"), AvailPts)
			: FString::Printf(TEXT("已掌握技能：%d"), Subsystem->GetMasteredSkillCount())));
		AvailablePointsText->SetColorAndOpacity(FSlateColor(
			bPickMode ? FLinearColor(0.98f, 0.84f, 0.36f, 1.0f) : FLinearColor(0.78f, 0.73f, 0.62f, 1.0f)));
	}
	if (TotalExpText)
	{
		TotalExpText->SetText(FText::FromString(FString::Printf(
			TEXT("本局技能经验：%lld   ·   距下一次三选一：%d / %d   ·   回营地清空"), TotalExp, StepExp, NextReq)));
	}
	if (ExpProgressBar)
	{
		ExpProgressBar->SetPercent(Pct);
	}
	if (FooterHintText)
	{
		FooterHintText->SetText(FText::FromString(bPickMode
			? TEXT("选一个技能后继续战斗   ·   首次选中掌握，再次选中升级（最高 5 级）")
			: TEXT("[K] / [Esc] 关闭   ·   每得 1 点技能点弹出三选一   ·   已掌握的同槽技能可随时切换装备   ·   回营地清空")));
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
		SelectedSlotHeaderText->SetText(FText::FromString(bPickMode
			? FString(TEXT("三选一：选一个技能掌握或升级"))
			: FString::Printf(TEXT("槽位 %d [%s] 可选技能  ·  %s"),
				SelectedSlotIndex + 1, *SlotDisplayLabel(SelectedSlotIndex), *SlotTitle)));
	}

	if (!SkillListBox)
	{
		return;
	}

	SkillListBox->ClearChildren();
	SpawnedCards.Reset();

	TArray<FSkillNodeViewState> States;
	if (bPickMode)
	{
		for (const int32 ChoiceID : Subsystem->GetPickChoices())
		{
			FSkillNodeViewState Choice;
			if (Subsystem->BuildSkillViewState(ChoiceID, Choice, true))
			{
				States.Add(MoveTemp(Choice));
			}
		}
	}
	else
	{
		States = Subsystem->BuildSlotSkillStates(SelectedSlotIndex);
	}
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
		const int32 EquippedID = bPickMode ? 0 : Subsystem->GetEquippedSkill(SelectedSlotIndex);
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
		Card->SetSkillState(S, S.SkillID == SelectedSkillID, bPickMode);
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
	if (SelectedSkillID <= 0 || !Subsystem->BuildSkillViewState(SelectedSkillID, State, bPickMode))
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

	const FString SlotLabel = SlotDisplayLabel(State.SlotIndex);
	const FLinearColor Gold(0.95f, 0.82f, 0.44f, 1.0f);
	const FLinearColor Parchment(0.85f, 0.80f, 0.68f, 1.0f);
	const FLinearColor Green(0.58f, 0.92f, 0.56f, 1.0f);

	if (DetailSkillNameText)
	{
		DetailSkillNameText->SetText(State.DisplayName);
	}
	if (DetailTierText)
	{
		DetailTierText->SetText(FText::FromString(FString::Printf(
			TEXT("归属：槽位 %d [%s]   ·   等级：%s"), State.SlotIndex + 1, *SlotLabel,
			State.Level > 0 ? *FString::Printf(TEXT("Lv%d / %d"), State.Level, State.MaxLevel) : TEXT("未掌握"))));
	}
	if (DetailMetaText)
	{
		const FString CdStr = State.CooldownSeconds > 0.0f
			? FString::Printf(TEXT("%.1f 秒"), State.CooldownSeconds)
			: TEXT("无 / 被动");
		DetailMetaText->SetText(FText::FromString(FString::Printf(
			TEXT("Lv%d   |   冷却：%s   |   怒气消耗：%d   |   体力消耗：%d"), State.ShownLevel, *CdStr, State.RageCost, State.StaminaCost)));
	}
	if (DetailDescText)
	{
		DetailDescText->SetText(State.Description);
	}
	if (DetailCostText)
	{
		FString CostLine;
		if (bPickMode)
		{
			CostLine = (State.Level == 0)
				? FString(TEXT("选中后掌握（Lv1）"))
				: FString::Printf(TEXT("选中后升级：Lv%d → Lv%d"), State.Level, State.ShownLevel);
		}
		else
		{
			CostLine = (State.Level > 0)
				? FString::Printf(TEXT("已掌握 Lv%d / %d"), State.Level, State.MaxLevel)
				: FString(TEXT("未掌握：升级时三选一抽到即可掌握，再次抽到升级"));
		}
		if (State.PrerequisiteSkillID > 0 && State.Level == 0)
		{
			CostLine += FString::Printf(TEXT("   ·   需先掌握：%s"), *State.PrerequisiteName.ToString());
		}
		DetailCostText->SetText(FText::FromString(CostLine));
	}
	if (DetailHintText)
	{
		FString Hint;
		FLinearColor Color = Parchment;
		if (bPickMode)
		{
			const int32 EquippedID = Subsystem->GetEquippedSkill(State.SlotIndex);
			Hint = (State.Level == 0 && EquippedID > 0)
				? FString::Printf(TEXT("[%s] 槽已装备 %s，掌握后可按 K 切换。"), *SlotLabel, *Subsystem->GetEquippedSkillDisplayName(State.SlotIndex))
				: FString(TEXT("选好后游戏继续。"));
			Color = Green;
		}
		else if (State.bIsEquipped)
		{
			Hint = FString::Printf(TEXT("当前已装备在槽位 %d [%s]，战斗中即可释放。"), State.SlotIndex + 1, *SlotLabel);
			Color = Gold;
		}
		else if (State.bIsUnlocked)
		{
			Hint = FString::Printf(TEXT("点击下方按钮可切换装备到槽位 %d [%s]。"), State.SlotIndex + 1, *SlotLabel);
		}
		DetailHintText->SetText(FText::FromString(Hint));
		DetailHintText->SetColorAndOpacity(FSlateColor(Color));
	}

	if (DetailActionButton && DetailActionButtonText)
	{
		if (bPickMode)
		{
			DetailActionButtonText->SetText(FText::FromString(State.Level == 0
				? FString(TEXT("掌握"))
				: FString::Printf(TEXT("升级到 Lv%d"), State.ShownLevel)));
			DetailActionButton->SetIsEnabled(true);
		}
		else if (State.bIsEquipped)
		{
			DetailActionButtonText->SetText(FText::FromString(FString::Printf(TEXT("已装备在 [%s]"), *SlotLabel)));
			DetailActionButton->SetIsEnabled(false);
		}
		else if (State.bIsUnlocked)
		{
			DetailActionButtonText->SetText(FText::FromString(FString::Printf(TEXT("装备到 [%s]"), *SlotLabel)));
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
	if (bPickMode)
	{
		SelectedSkillID = 0;
		Subsystem->PickSkill(SkillID);
	}
	else if (Subsystem->IsSkillUnlocked(SkillID))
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
