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
	RefreshAll();
}

void USkillScreenWidget::HandleSkillSelected(int32 SkillID)
{
	if (SelectedSkillID == SkillID)
	{
		return;
	}
	SelectedSkillID = SkillID;
	RefreshSkillColumns();
	RefreshDetailPanel();
}

void USkillScreenWidget::HandleActionClicked()
{
	if (!Subsystem || SelectedSkillID <= 0)
	{
		return;
	}
	Subsystem->LearnOrUpgradeSkill(SelectedSkillID);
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
		Tab->RefreshTab(SlotIdx, Subsystem->GetSlotKeyCapLabel(SlotIdx), Subsystem->GetSlotTitle(SlotIdx), SlotIdx == SelectedSlotIndex);
		Tab->OnTabClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleTabClicked);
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
	for (const FSkillNodeViewState& State : States)
	{
		if (State.SkillID == SelectedSkillID)
		{
			bSelectionValid = true;
			break;
		}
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
		Column->SetSkillState(State, State.SkillID == SelectedSkillID);
		Column->OnCardSelected.AddUniqueDynamic(this, &USkillScreenWidget::HandleSkillSelected);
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
