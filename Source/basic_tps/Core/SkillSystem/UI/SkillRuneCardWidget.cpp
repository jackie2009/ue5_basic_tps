#include "SkillRuneCardWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

namespace SkillRuneCardStyle
{
	const FLinearColor GoldText(0.95f, 0.78f, 0.42f, 1.0f);
	const FLinearColor EmpoweredText(0.38f, 0.88f, 0.85f, 1.0f);
	const FLinearColor ParchmentText(0.90f, 0.89f, 0.82f, 1.0f);
	const FLinearColor DescText(0.76f, 0.78f, 0.74f, 1.0f);
	const FLinearColor MutedText(0.45f, 0.50f, 0.52f, 1.0f);

	const FLinearColor SelectedBg(0.11f, 0.21f, 0.22f, 0.96f);
	const FLinearColor EmpoweredBg(0.08f, 0.16f, 0.20f, 0.88f);
	const FLinearColor NormalBg(0.05f, 0.08f, 0.09f, 0.65f);
	const FLinearColor LockedBg(0.04f, 0.05f, 0.06f, 0.42f);
}

void USkillRuneCardWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (SelectButton)
	{
		SelectButton->OnClicked.AddUniqueDynamic(this, &USkillRuneCardWidget::HandleSelectClicked);
	}
}

void USkillRuneCardWidget::NativeDestruct()
{
	if (SelectButton)
	{
		SelectButton->OnClicked.RemoveDynamic(this, &USkillRuneCardWidget::HandleSelectClicked);
	}
	Super::NativeDestruct();
}

void USkillRuneCardWidget::HandleSelectClicked()
{
	if (bCachedUnlocked)
	{
		OnRuneSelected.Broadcast(CachedRuneID);
	}
}

void USkillRuneCardWidget::SetRuneState(const FSkillRuneViewState& InState)
{
	CachedRuneID = InState.RuneID;
	bCachedUnlocked = InState.bIsUnlocked;

	if (CardBorder)
	{
		const FLinearColor Bg = InState.bIsSelected
			? SkillRuneCardStyle::SelectedBg
			: (!InState.bIsUnlocked
				? SkillRuneCardStyle::LockedBg
				: (InState.bIsEmpoweredByJewelry ? SkillRuneCardStyle::EmpoweredBg : SkillRuneCardStyle::NormalBg));
		CardBorder->SetBrushColor(Bg);
	}

	if (SelectButton)
	{
		SelectButton->SetIsEnabled(InState.bIsUnlocked);
	}

	if (RuneNameText)
	{
		FString NameStr = InState.DisplayName.ToString();
		if (InState.bIsEmpoweredByJewelry)
		{
			NameStr += TEXT("  [首饰强化]");
		}
		RuneNameText->SetText(FText::FromString(NameStr));
		const FLinearColor NameColor = !InState.bIsUnlocked
			? SkillRuneCardStyle::MutedText
			: (InState.bIsSelected
				? SkillRuneCardStyle::GoldText
				: (InState.bIsEmpoweredByJewelry ? SkillRuneCardStyle::EmpoweredText : SkillRuneCardStyle::ParchmentText));
		RuneNameText->SetColorAndOpacity(FSlateColor(NameColor));
	}

	if (StatusText)
	{
		FString StatusStr;
		FLinearColor StatusColor = SkillRuneCardStyle::MutedText;
		if (!InState.bIsUnlocked)
		{
			StatusStr = FString::Printf(TEXT("Lv.%d 解锁"), InState.UnlockLevel);
		}
		else if (InState.bIsSelected)
		{
			StatusStr = InState.bIsEmpoweredByJewelry ? TEXT("已选用 · 强化") : TEXT("已选用");
			StatusColor = InState.bIsEmpoweredByJewelry ? SkillRuneCardStyle::EmpoweredText : SkillRuneCardStyle::GoldText;
		}
		else if (InState.bIsEmpoweredByJewelry)
		{
			StatusStr = TEXT("可强化");
			StatusColor = SkillRuneCardStyle::EmpoweredText;
		}
		else
		{
			StatusStr = TEXT("点击选用");
			StatusColor = SkillRuneCardStyle::DescText;
		}
		StatusText->SetText(FText::FromString(StatusStr));
		StatusText->SetColorAndOpacity(FSlateColor(StatusColor));
	}

	if (RuneDescText)
	{
		RuneDescText->SetText(InState.Description);
		RuneDescText->SetColorAndOpacity(FSlateColor(
			InState.bIsUnlocked ? SkillRuneCardStyle::DescText : SkillRuneCardStyle::MutedText));
	}
}
