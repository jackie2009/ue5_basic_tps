#include "SkillNodeCardWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"

namespace SkillCardStyle
{
	const FLinearColor GoldText(0.94f, 0.76f, 0.45f, 1.0f);
	const FLinearColor ParchmentText(0.91f, 0.924f, 0.88f, 1.0f);
	const FLinearColor MutedText(0.45f, 0.54f, 0.56f, 1.0f);
	const FLinearColor ReadyText(0.336f, 0.822f, 0.79f, 1.0f);

	const FLinearColor SelectedBg(0.11f, 0.22f, 0.24f, 0.98f);
	const FLinearColor EquippedBg(0.075f, 0.145f, 0.16f, 0.92f);
	const FLinearColor NormalBg(0.055f, 0.095f, 0.11f, 0.82f);
	const FLinearColor LockedBg(0.042f, 0.062f, 0.072f, 0.65f);
}

void USkillNodeCardWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (CardButton)
	{
		CardButton->OnClicked.AddUniqueDynamic(this, &USkillNodeCardWidget::HandleCardClicked);
	}
	if (ActionButton)
	{
		ActionButton->OnClicked.AddUniqueDynamic(this, &USkillNodeCardWidget::HandleActionClicked);
	}
}

void USkillNodeCardWidget::NativeDestruct()
{
	if (CardButton)
	{
		CardButton->OnClicked.RemoveDynamic(this, &USkillNodeCardWidget::HandleCardClicked);
	}
	if (ActionButton)
	{
		ActionButton->OnClicked.RemoveDynamic(this, &USkillNodeCardWidget::HandleActionClicked);
	}
	Super::NativeDestruct();
}

void USkillNodeCardWidget::HandleCardClicked()
{
	if (CachedSkillID > 0)
	{
		OnCardSelected.Broadcast(CachedSkillID);
	}
}

void USkillNodeCardWidget::HandleActionClicked()
{
	if (CachedSkillID > 0)
	{
		OnCardActionClicked.Broadcast(CachedSkillID);
	}
}

void USkillNodeCardWidget::SetSkillState(const FSkillNodeViewState& InState, bool bInSelected)
{
	CachedSkillID = InState.SkillID;

	if (CardBorder)
	{
		const FLinearColor Bg = bInSelected
			? SkillCardStyle::SelectedBg
			: (!InState.bIsUnlocked
				? SkillCardStyle::LockedBg
				: (InState.bIsEquipped ? SkillCardStyle::EquippedBg : SkillCardStyle::NormalBg));
		CardBorder->SetBrushColor(Bg);
	}

	UTexture2D* LoadedIcon = InState.Icon.IsNull() ? nullptr : InState.Icon.LoadSynchronous();
	if (IconImage)
	{
		if (LoadedIcon)
		{
			IconImage->SetBrushFromTexture(LoadedIcon, false);
			IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
			IconImage->SetColorAndOpacity(InState.bIsUnlocked
				? (bInSelected ? FLinearColor(1.0f, 0.96f, 0.86f, 1.0f) : FLinearColor::White)
				: FLinearColor(0.52f, 0.64f, 0.70f, 0.74f));
		}
		else
		{
			IconImage->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	if (IconFallbackText)
	{
		if (LoadedIcon)
		{
			IconFallbackText->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			const FString NameStr = InState.DisplayName.ToString();
			const FString FirstChar = NameStr.IsEmpty() ? TEXT("技") : NameStr.Left(1);
			IconFallbackText->SetText(FText::FromString(FirstChar));
			IconFallbackText->SetColorAndOpacity(FSlateColor(
				bInSelected ? SkillCardStyle::GoldText
				: (InState.bIsUnlocked ? SkillCardStyle::ParchmentText : SkillCardStyle::MutedText)));
			IconFallbackText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
	if (IconBorder)
	{
		IconBorder->SetBrushColor(bInSelected
			? FLinearColor(0.94f, 0.76f, 0.45f, 0.65f)
			: (InState.bIsEquipped ? FLinearColor(0.34f, 0.82f, 0.79f, 0.42f) : FLinearColor(0.52f, 0.75f, 0.72f, 0.16f)));
	}

	if (SkillNameText)
	{
		SkillNameText->SetText(InState.DisplayName);
		SkillNameText->SetColorAndOpacity(FSlateColor(
			bInSelected ? SkillCardStyle::GoldText
			: (InState.bIsUnlocked ? SkillCardStyle::ParchmentText : SkillCardStyle::MutedText)));
	}

	if (TierText)
	{
		FString StateStr;
		FLinearColor Color = SkillCardStyle::MutedText;
		if (!InState.bIsUnlocked)
		{
			StateStr = FString::Printf(TEXT("Lv.%d 解锁"), InState.UnlockLevel);
		}
		else if (InState.bIsEquipped)
		{
			StateStr = TEXT("已装备");
			Color = SkillCardStyle::ReadyText;
		}
		else
		{
			StateStr = InState.SelectedRuneName.IsEmpty()
				? FString::Printf(TEXT("Lv.%d 已解锁"), InState.UnlockLevel)
				: TEXT("已解锁");
			Color = SkillCardStyle::MutedText;
		}
		TierText->SetText(FText::FromString(StateStr));
		TierText->SetColorAndOpacity(FSlateColor(Color));
	}

	if (MetaText)
	{
		if (InState.bIsUnlocked && !InState.SelectedRuneName.IsEmpty())
		{
			MetaText->SetText(FText::FromString(InState.bSelectedRuneEmpowered
				? FString::Printf(TEXT("强化   %s"), *InState.SelectedRuneName)
				: FString::Printf(TEXT("符文   %s"), *InState.SelectedRuneName)));
			MetaText->SetColorAndOpacity(FSlateColor(InState.bSelectedRuneEmpowered ? SkillCardStyle::ReadyText : SkillCardStyle::GoldText));
			MetaText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			MetaText->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (StatusText)
	{
		StatusText->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (ActionButton)
	{
		ActionButton->SetVisibility(ESlateVisibility::Collapsed);
	}
}
