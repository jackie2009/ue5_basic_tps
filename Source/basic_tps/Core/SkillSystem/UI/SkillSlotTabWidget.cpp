#include "SkillSlotTabWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"

namespace SkillSlotTabStyle
{
	const FLinearColor Gold(0.92f, 0.78f, 0.44f, 1.0f);
	const FLinearColor Parchment(0.92f, 0.90f, 0.84f, 1.0f);
	const FLinearColor Muted(0.62f, 0.68f, 0.70f, 1.0f);
	const FLinearColor Transparent(0.0f, 0.0f, 0.0f, 0.0f);
}

void USkillSlotTabWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (SelectButton)
	{
		SelectButton->OnClicked.AddUniqueDynamic(this, &USkillSlotTabWidget::HandleClicked);
	}
}

void USkillSlotTabWidget::NativeDestruct()
{
	if (SelectButton)
	{
		SelectButton->OnClicked.RemoveDynamic(this, &USkillSlotTabWidget::HandleClicked);
	}
	Super::NativeDestruct();
}

void USkillSlotTabWidget::HandleClicked()
{
	OnTabClicked.Broadcast(SlotIndex);
}

void USkillSlotTabWidget::RefreshTab(int32 InSlotIndex, const FText& InKeyCap, const FText& InSlotTitle, bool bInActive)
{
	SlotIndex = InSlotIndex;

	if (RootBorder)
	{
		RootBorder->SetBrushColor(SkillSlotTabStyle::Transparent);
	}
	if (KeyCapText)
	{
		KeyCapText->SetText(InKeyCap);
		KeyCapText->SetColorAndOpacity(FSlateColor(bInActive ? SkillSlotTabStyle::Gold : SkillSlotTabStyle::Muted));
	}
	if (SlotTitleText)
	{
		SlotTitleText->SetText(InSlotTitle);
		SlotTitleText->SetColorAndOpacity(FSlateColor(bInActive ? SkillSlotTabStyle::Parchment : SkillSlotTabStyle::Muted));
	}
	if (ActiveUnderline)
	{
		ActiveUnderline->SetVisibility(bInActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (ActiveDiamond)
	{
		ActiveDiamond->SetVisibility(bInActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}
