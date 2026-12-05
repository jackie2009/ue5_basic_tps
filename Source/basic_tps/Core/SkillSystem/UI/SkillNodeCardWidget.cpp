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

void USkillNodeCardWidget::SetSkillState(const FSkillNodeViewState& InState, bool bInSelected, bool bInPickMode)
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
		else if (bInPickMode)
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
		FString LevelStr;
		if (bInPickMode)
		{
			LevelStr = (InState.Level == 0) ? TEXT("[新技能]") : FString::Printf(TEXT("[Lv%d → %d]"), InState.Level, InState.ShownLevel);
		}
		else
		{
			LevelStr = (InState.Level > 0) ? FString::Printf(TEXT("[Lv%d/%d]"), InState.Level, InState.MaxLevel) : TEXT("[未掌握]");
		}
		TierText->SetText(FText::FromString(LevelStr));
		TierText->SetColorAndOpacity(FSlateColor(
			InState.Level >= InState.MaxLevel ? FLinearColor(0.95f, 0.72f, 0.34f, 1.0f) : FLinearColor(0.66f, 0.60f, 0.48f, 1.0f)));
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
		if (bInPickMode)
		{
			StatusText->SetText(FText::FromString(InState.Level == 0
				? FString(TEXT("选中即掌握"))
				: FString::Printf(TEXT("选中升到 Lv%d"), InState.ShownLevel)));
			StatusText->SetColorAndOpacity(FSlateColor(SkillCardStyle::LearnReadyText));
		}
		else if (InState.bIsEquipped)
		{
			StatusText->SetText(FText::FromString(TEXT("当前已装备")));
			StatusText->SetColorAndOpacity(FSlateColor(SkillCardStyle::GoldText));
		}
		else if (InState.bIsUnlocked)
		{
			StatusText->SetText(FText::FromString(TEXT("已掌握 · 可切换装备")));
			StatusText->SetColorAndOpacity(FSlateColor(SkillCardStyle::ParchmentText));
		}
		else
		{
			StatusText->SetText(FText::FromString(TEXT("未掌握（升级时三选一抽到即可掌握）")));
			StatusText->SetColorAndOpacity(FSlateColor(SkillCardStyle::MutedText));
		}
	}

	if (ActionButton && ActionButtonText)
	{
		if (bInPickMode)
		{
			ActionButtonText->SetText(FText::FromString(InState.Level == 0 ? TEXT("掌握") : TEXT("升级")));
			ActionButton->SetIsEnabled(true);
		}
		else if (InState.bIsEquipped)
		{
			ActionButtonText->SetText(FText::FromString(TEXT("使用中")));
			ActionButton->SetIsEnabled(false);
		}
		else if (InState.bIsUnlocked)
		{
			ActionButtonText->SetText(FText::FromString(TEXT("装备")));
			ActionButton->SetIsEnabled(true);
		}
		else
		{
			ActionButtonText->SetText(FText::FromString(TEXT("未掌握")));
			ActionButton->SetIsEnabled(false);
		}
	}
}
