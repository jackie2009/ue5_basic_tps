#include "SkillNodeCardWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"

namespace SkillCardStyle
{
	const FLinearColor GoldText(.94f, .76f, .45f, 1.f);
	const FLinearColor ParchmentText(.91f, .924f, .88f, 1.f);
	const FLinearColor MutedText(.43f, .53f, .55f, 1.f);
	const FLinearColor ReadyText(.336f, .822f, .79f, 1.f);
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
		CardBorder->SetBrushColor(bInSelected ? FLinearColor(.084f, .175f, .19f, 1.f) : FLinearColor(.06f, .105f, .115f, .33f));
	}

	// 图标或技能首字徽章
	UTexture2D* LoadedIcon = InState.Icon.IsNull() ? nullptr : InState.Icon.LoadSynchronous();
	if (IconImage)
	{
		if (LoadedIcon)
		{
			IconImage->SetBrushFromTexture(LoadedIcon, false);
			IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
			IconImage->SetColorAndOpacity(bInSelected ? SkillCardStyle::GoldText : (InState.bIsUnlocked ? SkillCardStyle::ParchmentText : SkillCardStyle::MutedText));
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
		IconBorder->SetBrushColor(bInSelected ? FLinearColor(.76f, .65f, .38f, .28f) : FLinearColor(.52f, .75f, .72f, .13f));
	}

	if (SkillNameText)
	{
		SkillNameText->SetText(InState.DisplayName);
		SkillNameText->SetColorAndOpacity(FSlateColor(
			!InState.bIsUnlocked ? SkillCardStyle::MutedText
			: (bInSelected ? SkillCardStyle::GoldText : SkillCardStyle::ParchmentText)));
	}

	if (TierText)
	{
		FString StateStr;
		if (!InState.bIsUnlocked)
		{
			StateStr = FString::Printf(TEXT("Lv.%d 解锁"), InState.UnlockLevel);
		}
		else if (!InState.SelectedRuneName.IsEmpty())
		{
			StateStr = InState.bSelectedRuneEmpowered
				? FString::Printf(TEXT("符文：%s [强化]"), *InState.SelectedRuneName)
				: FString::Printf(TEXT("符文：%s"), *InState.SelectedRuneName);
		}
		TierText->SetText(FText::FromString(StateStr));
		TierText->SetColorAndOpacity(FSlateColor(
			!InState.bIsUnlocked ? SkillCardStyle::MutedText
			: (InState.bSelectedRuneEmpowered ? SkillCardStyle::ReadyText : SkillCardStyle::GoldText)));
	}

	if (MetaText)
	{
		TArray<FString> Parts;
		if (InState.CooldownSeconds > 0.0f)
		{
			Parts.Add(FString::Printf(TEXT("冷却 %g 秒"), InState.CooldownSeconds));
		}
		else
		{
			Parts.Add(TEXT("无冷却"));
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

	const bool bCanEquip = InState.bIsUnlocked && !InState.bIsEquipped;
	if (StatusText)
	{
		StatusText->SetVisibility(bCanEquip ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		StatusText->SetText(FText::FromString(
			InState.bIsEquipped ? TEXT("已装备") : FString::Printf(TEXT("Lv.%d 解锁"), InState.UnlockLevel)));
		StatusText->SetColorAndOpacity(FSlateColor(InState.bIsEquipped ? SkillCardStyle::ReadyText : SkillCardStyle::MutedText));
	}
	if (ActionButton && ActionButtonText)
	{
		ActionButtonText->SetText(FText::FromString(TEXT("装备")));
		ActionButton->SetVisibility(bCanEquip ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}
