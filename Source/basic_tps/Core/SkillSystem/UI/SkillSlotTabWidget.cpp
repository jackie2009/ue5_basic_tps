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
	int32 InUnlockedCount, int32 InTotalCount, bool bInSelected, const FString& InEquippedRuneName, bool bInFixedSlot)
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
		FString Display = bHasEquipped ? InEquippedName : TEXT("未解锁");
		if (bHasEquipped && !InEquippedRuneName.IsEmpty())
		{
			Display += FString::Printf(TEXT(" · %s"), *InEquippedRuneName);
		}
		EquippedSkillText->SetText(FText::FromString(Display));
		EquippedSkillText->SetColorAndOpacity(FSlateColor(
			bHasEquipped ? FLinearColor(.92f, .92f, .85f, 1.f) : FLinearColor(.49f, .57f, .58f, 1.f)));
	}
	if (UnlockCountText)
	{
		const FString CountStr = bInFixedSlot
			? FString(TEXT("固定"))
			: FString::Printf(TEXT("%d / %d"), InUnlockedCount, InTotalCount);
		UnlockCountText->SetText(FText::FromString(CountStr));
	}
}
