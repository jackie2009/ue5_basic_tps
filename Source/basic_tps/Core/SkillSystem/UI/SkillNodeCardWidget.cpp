#include "SkillNodeCardWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"

namespace SkillCardStyle
{
	const FLinearColor EquippedCardTint(1.0f, 0.90f, 0.62f, 1.0f);
	const FLinearColor SelectedCardTint(0.92f, 0.85f, 0.70f, 1.0f);
	const FLinearColor UnlockedCardTint(0.80f, 0.77f, 0.72f, 1.0f);
	const FLinearColor CanLearnCardTint(0.84f, 0.80f, 0.68f, 1.0f);
	const FLinearColor LockedCardTint(0.56f, 0.54f, 0.50f, 1.0f);

	const FLinearColor GoldText(0.95f, 0.82f, 0.44f, 1.0f);
	const FLinearColor ParchmentText(0.90f, 0.86f, 0.76f, 1.0f);
	const FLinearColor MutedText(0.52f, 0.49f, 0.44f, 1.0f);
	const FLinearColor LearnReadyText(0.58f, 0.92f, 0.56f, 1.0f);
	const FLinearColor LockWarnText(0.84f, 0.44f, 0.36f, 1.0f);

	static FString TierLabel(int32 Tier)
	{
		switch (Tier)
		{
		case 1: return TEXT("基础");
		case 2: return TEXT("进阶");
		case 3: return TEXT("高阶");
		default: return TEXT("精通");
		}
	}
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
		FLinearColor Tint = SkillCardStyle::LockedCardTint;
		if (InState.bIsEquipped)
		{
			Tint = SkillCardStyle::EquippedCardTint;
		}
		else if (bInSelected)
		{
			Tint = SkillCardStyle::SelectedCardTint;
		}
		else if (InState.bIsUnlocked)
		{
			Tint = SkillCardStyle::UnlockedCardTint;
		}
		else if (InState.bCanLearn)
		{
			Tint = SkillCardStyle::CanLearnCardTint;
		}
		CardBorder->SetBrushColor(Tint);
	}

	// 图标或技能首字徽章
	UTexture2D* LoadedIcon = InState.Icon.IsNull() ? nullptr : InState.Icon.LoadSynchronous();
	if (IconImage)
	{
		if (LoadedIcon)
		{
			IconImage->SetBrushFromTexture(LoadedIcon, false);
			IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
			IconImage->SetColorAndOpacity(InState.bIsUnlocked ? FLinearColor::White : FLinearColor(0.55f, 0.55f, 0.55f, 0.9f));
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
				InState.bIsEquipped ? SkillCardStyle::GoldText
				: (InState.bIsUnlocked ? SkillCardStyle::ParchmentText : SkillCardStyle::MutedText)));
			IconFallbackText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
	if (IconBorder)
	{
		IconBorder->SetBrushColor(InState.bIsEquipped
			? FLinearColor(1.0f, 0.86f, 0.45f, 1.0f)
			: (InState.bIsUnlocked ? FLinearColor(0.86f, 0.86f, 0.86f, 1.0f) : FLinearColor(0.55f, 0.55f, 0.55f, 1.0f)));
	}

	if (SkillNameText)
	{
		SkillNameText->SetText(InState.DisplayName);
		SkillNameText->SetColorAndOpacity(FSlateColor(
			InState.bIsEquipped ? SkillCardStyle::GoldText
			: (InState.bIsUnlocked ? SkillCardStyle::ParchmentText : FLinearColor(0.76f, 0.72f, 0.65f, 1.0f))));
	}

	if (TierText)
	{
		TierText->SetText(FText::FromString(FString::Printf(TEXT("[%s]"), *SkillCardStyle::TierLabel(InState.Tier))));
		TierText->SetColorAndOpacity(FSlateColor(
			InState.Tier >= 3 ? FLinearColor(0.95f, 0.72f, 0.34f, 1.0f) : FLinearColor(0.66f, 0.60f, 0.48f, 1.0f)));
	}

	if (MetaText)
	{
		TArray<FString> Parts;
		if (InState.CooldownSeconds > 0.0f)
		{
			Parts.Add(FString::Printf(TEXT("冷却 %.1f秒"), InState.CooldownSeconds));
		}
		else
		{
			Parts.Add(TEXT("被动 / 无冷却"));
		}
		if (InState.RageCost > 0)
		{
			Parts.Add(FString::Printf(TEXT("怒气 %d"), InState.RageCost));
		}
		if (InState.StaminaCost > 0)
		{
			Parts.Add(FString::Printf(TEXT("体力 %d"), InState.StaminaCost));
		}
		MetaText->SetText(FText::FromString(FString::Join(Parts, TEXT("  ·  "))));
	}

	if (StatusText)
	{
		if (InState.bIsEquipped)
		{
			StatusText->SetText(FText::FromString(TEXT("当前已装备")));
			StatusText->SetColorAndOpacity(FSlateColor(SkillCardStyle::GoldText));
		}
		else if (InState.bIsUnlocked)
		{
			StatusText->SetText(FText::FromString(TEXT("已学习 · 可切换装备")));
			StatusText->SetColorAndOpacity(FSlateColor(SkillCardStyle::ParchmentText));
		}
		else if (InState.bCanLearn)
		{
			StatusText->SetText(FText::FromString(FString::Printf(TEXT("可学习（消耗 %d 点）"), InState.PointCost)));
			StatusText->SetColorAndOpacity(FSlateColor(SkillCardStyle::LearnReadyText));
		}
		else
		{
			StatusText->SetText(InState.LockReason.IsEmpty()
				? FText::FromString(FString::Printf(TEXT("需要 %d 点技能点"), InState.PointCost))
				: InState.LockReason);
			StatusText->SetColorAndOpacity(FSlateColor(SkillCardStyle::LockWarnText));
		}
	}

	if (ActionButton && ActionButtonText)
	{
		if (InState.bIsEquipped)
		{
			ActionButtonText->SetText(FText::FromString(TEXT("使用中")));
			ActionButton->SetIsEnabled(false);
		}
		else if (InState.bIsUnlocked)
		{
			ActionButtonText->SetText(FText::FromString(TEXT("装备")));
			ActionButton->SetIsEnabled(true);
		}
		else if (InState.bCanLearn)
		{
			ActionButtonText->SetText(FText::FromString(FString::Printf(TEXT("学习 (%d点)"), InState.PointCost)));
			ActionButton->SetIsEnabled(true);
		}
		else
		{
			const FString LockText = InState.LockReason.ToString();
			const bool bRegionLocked = (InState.RequiredClearedRegion > 0 && LockText.Contains(TEXT("区域")));
			ActionButtonText->SetText(FText::FromString(bRegionLocked
				? FString::Printf(TEXT("区域%d · %d点"), InState.RequiredClearedRegion, InState.PointCost)
				: FString::Printf(TEXT("需 %d 点"), InState.PointCost)));
			ActionButton->SetIsEnabled(false);
		}
	}
}
