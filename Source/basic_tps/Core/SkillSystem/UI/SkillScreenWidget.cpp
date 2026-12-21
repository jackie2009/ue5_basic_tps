#include "SkillScreenWidget.h"

#include "SkillNodeCardWidget.h"
#include "SkillSlotTabWidget.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Widget.h"

namespace SkillScreenStyle
{
	const FLinearColor Gold(0.92f, 0.78f, 0.44f, 1.0f);
	const FLinearColor Parchment(0.92f, 0.90f, 0.85f, 1.0f);
	const FLinearColor SubText(0.68f, 0.72f, 0.73f, 1.0f);
	const FLinearColor Muted(0.48f, 0.54f, 0.56f, 1.0f);
	const FLinearColor WarningRed(0.95f, 0.34f, 0.30f, 1.0f);
	const FLinearColor LevelMetGreen(0.25f, 0.86f, 0.38f, 1.0f);
}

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

	SelectedSlotIndex = 0;
	SelectedSkillID = 0;
	SelectedRuneID = NAME_None;

	if (DetailActionButton)
	{
		DetailActionButton->OnClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleActionClicked);
	}
	if (EquipSkillButton)
	{
		EquipSkillButton->OnClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleEquipClicked);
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
		DetailActionButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandleActionClicked);
	}
	if (EquipSkillButton)
	{
		EquipSkillButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandleEquipClicked);
	}
	if (CloseButton)
	{
		CloseButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandleCloseClicked);
	}
	Super::NativeDestruct();
}

void USkillScreenWidget::HandleProgressionChanged()
{
	RefreshAll();
}

void USkillScreenWidget::HandleTabClicked(int32 SlotIndex)
{
	if (SelectedSlotIndex == SlotIndex)
	{
		return;
	}
	SelectedSlotIndex = SlotIndex;
	SelectedSkillID = 0;
	SelectedRuneID = NAME_None;
	RefreshAll();
}

void USkillScreenWidget::HandleSkillSelected(int32 SkillID)
{
	if (SelectedSkillID == SkillID && SelectedRuneID.IsNone())
	{
		return;
	}
	SelectedSkillID = SkillID;
	SelectedRuneID = NAME_None;
	RefreshSkillColumns();
	RefreshDetailPanel();
}

void USkillScreenWidget::HandleRuneClicked(int32 SkillID, FName RuneID)
{
	if (SelectedSkillID == SkillID && SelectedRuneID == RuneID)
	{
		return;
	}
	SelectedSkillID = SkillID;
	SelectedRuneID = RuneID;
	RefreshSkillColumns();
	RefreshDetailPanel();
}

void USkillScreenWidget::HandleActionClicked()
{
	if (!Subsystem || SelectedSkillID <= 0)
	{
		return;
	}
	if (SelectedRuneID.IsNone())
	{
		Subsystem->LearnOrUpgradeSkill(SelectedSkillID);
	}
	else if (Subsystem->IsSkillRuneLearned(SelectedRuneID))
	{
		Subsystem->ActivateSkillRune(SelectedRuneID);
	}
	else
	{
		Subsystem->LearnSkillRune(SelectedRuneID);
	}
}

void USkillScreenWidget::HandleEquipClicked()
{
	if (!Subsystem || SelectedSkillID <= 0)
	{
		return;
	}
	Subsystem->EquipSkillToSlot(SelectedSlotIndex, SelectedSkillID);
}

void USkillScreenWidget::HandleCloseClicked()
{
	if (Subsystem)
	{
		Subsystem->CloseSkillScreen();
	}
}

void USkillScreenWidget::RefreshAll()
{
	if (!Subsystem)
	{
		return;
	}
	const int32 SlotCount = Subsystem->GetSlotCount();
	if (SlotCount > 0)
	{
		SelectedSlotIndex = FMath::Clamp(SelectedSlotIndex, 0, SlotCount - 1);
	}
	RefreshTopBar();
	RefreshTabs();
	RefreshSkillColumns();
	RefreshDetailPanel();
}

void USkillScreenWidget::RefreshTopBar()
{
	if (AvailablePointsText && Subsystem)
	{
		const int32 Pts = Subsystem->GetAvailableSkillPoints();
		AvailablePointsText->SetText(FText::FromString(FString::Printf(TEXT("可用技能点    %d"), Pts)));
		AvailablePointsText->SetColorAndOpacity(FSlateColor(Pts > 0 ? SkillScreenStyle::Gold : SkillScreenStyle::SubText));
	}
}

void USkillScreenWidget::RefreshTabs()
{
	if (!SlotTabsBox || !Subsystem || !SkillSlotTabClass)
	{
		return;
	}
	SlotTabsBox->ClearChildren();
	const int32 SlotCount = Subsystem->GetSlotCount();
	for (int32 SlotIdx = 0; SlotIdx < SlotCount; ++SlotIdx)
	{
		USkillSlotTabWidget* Tab = CreateWidget<USkillSlotTabWidget>(this, SkillSlotTabClass);
		if (!Tab) continue;
		// 临时屏蔽 E、R 页签；开放时移除此处条件即可恢复原有行为。
		const bool bUnavailable = SlotIdx == 2 || SlotIdx == 3;
		Tab->RefreshTab(SlotIdx, Subsystem->GetSlotKeyCapLabel(SlotIdx),
			bUnavailable ? FText::FromString(TEXT("(未开放)")) : Subsystem->GetSlotTitle(SlotIdx), SlotIdx == SelectedSlotIndex);
		if (Tab->SelectButton)
		{
			Tab->SelectButton->SetIsEnabled(!bUnavailable);
		}
		if (!bUnavailable)
		{
			Tab->OnTabClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleTabClicked);
		}
		if (UHorizontalBoxSlot* BoxSlot = SlotTabsBox->AddChildToHorizontalBox(Tab))
		{
			BoxSlot->SetPadding(FMargin(18.0f, 0.0f));
			BoxSlot->SetVerticalAlignment(VAlign_Bottom);
		}
	}
}

void USkillScreenWidget::RefreshSkillColumns()
{
	if (!SkillStripBox || !Subsystem || !SkillNodeCardClass)
	{
		return;
	}
	const TArray<FSkillNodeViewState> States = Subsystem->BuildSlotSkillStates(SelectedSlotIndex);

	bool bSelectionValid = false;
	bool bRuneSelectionValid = false;
	for (const FSkillNodeViewState& State : States)
	{
		if (State.SkillID == SelectedSkillID)
		{
			bSelectionValid = true;
			bRuneSelectionValid = State.Runes.ContainsByPredicate([this](const FSkillRuneViewState& Rune)
			{
				return !Rune.bIsPlaceholder && Rune.RuneID == SelectedRuneID;
			});
			break;
		}
	}
	if (!bRuneSelectionValid)
	{
		SelectedRuneID = NAME_None;
	}
	if (!bSelectionValid)
	{
		// 默认选中当前已装备的技能；若本槽为空则选首个技能
		SelectedSkillID = Subsystem->GetEquippedSkill(SelectedSlotIndex);
		if (SelectedSkillID <= 0 && !States.IsEmpty())
		{
			SelectedSkillID = States[0].SkillID;
		}
	}

	SkillStripBox->ClearChildren();
	for (const FSkillNodeViewState& State : States)
	{
		USkillNodeCardWidget* Column = CreateWidget<USkillNodeCardWidget>(this, SkillNodeCardClass);
		if (!Column) continue;
		const bool bSelected = State.SkillID == SelectedSkillID;
		Column->SetSkillState(State, bSelected, bSelected ? SelectedRuneID : NAME_None);
		Column->OnCardSelected.AddUniqueDynamic(this, &USkillScreenWidget::HandleSkillSelected);
		Column->OnRuneClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleRuneClicked);
		if (UHorizontalBoxSlot* BoxSlot = SkillStripBox->AddChildToHorizontalBox(Column))
		{
			BoxSlot->SetPadding(FMargin(18.0f, 0.0f));
			BoxSlot->SetVerticalAlignment(VAlign_Top);
		}
	}
}

void USkillScreenWidget::RefreshDetailPanel()
{
	if (!Subsystem)
	{
		return;
	}
	FSkillNodeViewState State;
	if (!Subsystem->BuildSkillViewState(SelectedSkillID, State))
	{
		if (DetailSkillNameText) DetailSkillNameText->SetText(FText::GetEmpty());
		if (DetailDescText) DetailDescText->SetText(FText::GetEmpty());
		if (DetailUnlockLevelText) DetailUnlockLevelText->SetText(FText::GetEmpty());
		if (DetailActionButton) DetailActionButton->SetIsEnabled(false);
		if (EquipSkillButton) EquipSkillButton->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	if (!SelectedRuneID.IsNone())
	{
		if (const FSkillRuneViewState* Rune = State.Runes.FindByPredicate(
			[this](const FSkillRuneViewState& R) { return !R.bIsPlaceholder && R.RuneID == SelectedRuneID; }))
		{
			RefreshRuneDetail(State, *Rune);
			return;
		}
	}

	if (DetailSkillNameText)
	{
		const FString Title = State.Level > 0
			? FString::Printf(TEXT("%s  Lv.%d"), *State.DisplayName.ToString(), State.Level)
			: State.DisplayName.ToString();
		DetailSkillNameText->SetText(FText::FromString(Title));
	}

	if (DetailMetaText)
	{
		TArray<FString> Parts;
		if (State.CooldownSeconds > 0.0f)
		{
			Parts.Add(FString::Printf(TEXT("冷却 %g 秒"), State.CooldownSeconds));
		}
		if (State.RageCost > 0)
		{
			Parts.Add(FString::Printf(TEXT("怒气 %d"), State.RageCost));
		}
		if (State.StaminaCost > 0)
		{
			Parts.Add(FString::Printf(TEXT("体力 %d"), State.StaminaCost));
		}
		if (const FSkillRuneViewState* ActiveRune = State.Runes.FindByPredicate([](const FSkillRuneViewState& R) { return R.bIsActive; }))
		{
			Parts.Add(FString::Printf(TEXT("符文 %s"), *ActiveRune->DisplayName.ToString()));
		}
		DetailMetaText->SetText(FText::FromString(FString::Join(Parts, TEXT("    ·    "))));
		DetailMetaText->SetVisibility(Parts.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (DetailShieldWarningText)
	{
		DetailShieldWarningText->SetText(FText::FromString(TEXT("需要装备盾牌")));
		DetailShieldWarningText->SetColorAndOpacity(FSlateColor(SkillScreenStyle::WarningRed));
		DetailShieldWarningText->SetVisibility(State.bMissingRequiredShield ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (DetailDescText)
	{
		DetailDescText->SetText(State.Description);
	}

	if (DetailLevelBonusText)
	{
		DetailLevelBonusText->SetText(FText::FromString(State.LevelBonusSummary));
		DetailLevelBonusText->SetVisibility(State.LevelBonusSummary.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (DetailUnlockLevelText)
	{
		DetailUnlockLevelText->SetText(FText::Format(
			NSLOCTEXT("SkillScreen", "UnlockLevel", "需要角色 {0} 级    ·    当前 {1} 级"),
			State.UnlockLevel, Subsystem->GetCharacterLevel()));
		DetailUnlockLevelText->SetColorAndOpacity(FSlateColor(
			State.bMeetsUnlockLevel ? SkillScreenStyle::LevelMetGreen : SkillScreenStyle::WarningRed));
	}

	if (DetailActionButton && DetailActionButtonText)
	{
		const int32 AvailablePts = Subsystem->GetAvailableSkillPoints();
		FString ButtonLabel;
		bool bEnabled = false;
		if (State.Level >= State.MaxLevel)
		{
			ButtonLabel = TEXT("已满级");
		}
		else if (State.Level <= 0 && !State.bMeetsUnlockLevel)
		{
			ButtonLabel = TEXT("角色等级不足");
		}
		else if (AvailablePts <= 0)
		{
			ButtonLabel = TEXT("暂无可用技能点");
		}
		else if (State.Level <= 0)
		{
			ButtonLabel = TEXT("学习技能    ·    1 点");
			bEnabled = true;
		}
		else
		{
			ButtonLabel = TEXT("升级技能    ·    1 点");
			bEnabled = true;
		}
		DetailActionButtonText->SetText(FText::FromString(ButtonLabel));
		DetailActionButton->SetIsEnabled(bEnabled);
	}

	if (EquipSkillButton)
	{
		const bool bCanEquip = State.Level > 0 && !State.bIsEquipped;
		EquipSkillButton->SetVisibility(bCanEquip ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		if (EquipSkillButtonText)
		{
			EquipSkillButtonText->SetText(FText::FromString(TEXT("装备到槽位")));
		}
	}
}

void USkillScreenWidget::RefreshRuneDetail(const FSkillNodeViewState& State, const FSkillRuneViewState& Rune)
{
	if (DetailSkillNameText)
	{
		DetailSkillNameText->SetText(FText::FromString(FString::Printf(TEXT("%s  ·  %s"),
			*State.DisplayName.ToString(), *Rune.DisplayName.ToString())));
	}
	if (DetailMetaText)
	{
		const TCHAR* Status = Rune.bIsActive ? TEXT("符文 · 激活中")
			: (Rune.bIsLearned ? TEXT("符文 · 已学习，可免费切换") : TEXT("符文 · 未学习"));
		DetailMetaText->SetText(FText::FromString(Status));
		DetailMetaText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	if (DetailShieldWarningText)
	{
		DetailShieldWarningText->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (DetailDescText)
	{
		DetailDescText->SetText(Rune.Description);
	}
	if (DetailLevelBonusText)
	{
		DetailLevelBonusText->SetText(FText::FromString(TEXT("每个技能同时只能激活一个符文")));
		DetailLevelBonusText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	if (DetailUnlockLevelText)
	{
		DetailUnlockLevelText->SetText(FText::Format(
			NSLOCTEXT("SkillScreen", "RuneUnlockLevel", "需要技能 {0} 级    ·    当前 {1} 级"),
			Rune.UnlockLevel, State.Level));
		DetailUnlockLevelText->SetColorAndOpacity(FSlateColor(
			Rune.bMeetsSkillLevel ? SkillScreenStyle::LevelMetGreen : SkillScreenStyle::WarningRed));
	}
	if (DetailActionButton && DetailActionButtonText)
	{
		FString ButtonLabel;
		bool bEnabled = false;
		if (Rune.bIsActive)
		{
			ButtonLabel = TEXT("当前激活");
		}
		else if (Rune.bIsLearned)
		{
			ButtonLabel = TEXT("激活符文    ·    免费");
			bEnabled = true;
		}
		else if (!Rune.bMeetsSkillLevel)
		{
			ButtonLabel = TEXT("技能等级不足");
		}
		else if (!Rune.bCanLearn)
		{
			ButtonLabel = TEXT("暂无可用技能点");
		}
		else
		{
			ButtonLabel = TEXT("学习符文    ·    1 点");
			bEnabled = true;
		}
		DetailActionButtonText->SetText(FText::FromString(ButtonLabel));
		DetailActionButton->SetIsEnabled(bEnabled);
	}
	if (EquipSkillButton)
	{
		EquipSkillButton->SetVisibility(ESlateVisibility::Collapsed);
	}
}
