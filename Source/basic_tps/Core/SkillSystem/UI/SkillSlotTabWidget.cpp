#include "SkillSlotTabWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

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

void USkillSlotTabWidget::RefreshDisplay(int32 InSlotIndex, const FText& InKeyCap, const FText& InSlotTitle, const FString& InEquippedName,
	int32 InUnlockedCount, int32 InTotalCount, bool bInSelected)
{
	SlotIndex = InSlotIndex;
	if (RootBorder)
	{
		RootBorder->SetBrushColor(bInSelected ? SelectedTint : NormalTint);
	}
	if (KeyCapText)
	{
		KeyCapText->SetText(InKeyCap);
	}
	if (SlotTitleText)
	{
		SlotTitleText->SetText(InSlotTitle);
	}
	if (EquippedSkillText)
	{
		const bool bHasEquipped = !InEquippedName.IsEmpty();
		EquippedSkillText->SetText(FText::FromString(bHasEquipped ? InEquippedName : TEXT("未配置技能")));
		EquippedSkillText->SetColorAndOpacity(FSlateColor(
			bHasEquipped ? FLinearColor(0.95f, 0.84f, 0.48f, 1.0f) : FLinearColor(0.48f, 0.44f, 0.38f, 1.0f)));
	}
	if (UnlockCountText)
	{
		UnlockCountText->SetText(FText::FromString(FString::Printf(TEXT("已学 %d / %d"), InUnlockedCount, InTotalCount)));
	}
}
