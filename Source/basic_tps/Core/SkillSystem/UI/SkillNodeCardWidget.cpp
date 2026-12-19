#include "SkillNodeCardWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"

namespace SkillColumnStyle
{
	const FLinearColor Gold(0.92f, 0.78f, 0.44f, 1.0f);
	const FLinearColor GoldGlow(0.96f, 0.80f, 0.42f, 0.95f);
	const FLinearColor Parchment(0.92f, 0.91f, 0.86f, 1.0f);
	const FLinearColor Muted(0.34f, 0.43f, 0.46f, 1.0f);
	const FLinearColor SelectedBg(1.0f, 0.72f, 0.32f, 0.83f);
	const FLinearColor Transparent(0.0f, 0.0f, 0.0f, 0.0f);
	const FLinearColor DimFrame(0.25f, 0.34f, 0.38f, 0.72f);
	const FLinearColor EmptyFrame(0.19f, 0.27f, 0.30f, 0.46f);
	const FLinearColor LineLit(0.86f, 0.72f, 0.40f, 0.90f);
	const FLinearColor LineDim(0.36f, 0.41f, 0.44f, 0.60f);
	const FLinearColor UnlockedText(0.52f, 0.82f, 0.76f, 1.0f);
}

void USkillNodeCardWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (CardButton)
	{
		CardButton->OnClicked.AddUniqueDynamic(this, &USkillNodeCardWidget::HandleCardClicked);
	}
}

void USkillNodeCardWidget::NativeDestruct()
{
	if (CardButton)
	{
		CardButton->OnClicked.RemoveDynamic(this, &USkillNodeCardWidget::HandleCardClicked);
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

void USkillNodeCardWidget::SetSkillState(const FSkillNodeViewState& InState, bool bInSelected)
{
	CachedSkillID = InState.SkillID;

	if (CardBorder)
	{
		CardBorder->SetBrushColor(bInSelected ? SkillColumnStyle::SelectedBg : SkillColumnStyle::Transparent);
	}
	if (EquippedBadgeText)
	{
		EquippedBadgeText->SetVisibility(InState.bIsEquipped ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		EquippedBadgeText->SetColorAndOpacity(FSlateColor(SkillColumnStyle::Gold));
	}
	if (IconBorder)
	{
		const FLinearColor Rim = bInSelected
			? SkillColumnStyle::GoldGlow
			: (InState.bIsUnlocked ? FLinearColor(0.66f, 0.62f, 0.50f, 0.85f) : SkillColumnStyle::DimFrame);
		IconBorder->SetBrushColor(Rim);
	}

	UTexture2D* LoadedIcon = InState.Icon.IsNull() ? nullptr : InState.Icon.LoadSynchronous();
	if (IconImage)
	{
		if (LoadedIcon)
		{
			IconImage->SetBrushFromTexture(LoadedIcon, false);
			IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
			const bool bBright = InState.bIsUnlocked || InState.bMeetsUnlockLevel || bInSelected;
			IconImage->SetColorAndOpacity(bBright ? FLinearColor::White : FLinearColor(0.58f, 0.66f, 0.70f, 0.75f));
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
			IconFallbackText->SetText(FText::FromString(NameStr.IsEmpty() ? TEXT("技") : NameStr.Left(1)));
			IconFallbackText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}

	if (SkillNameText)
	{
		const FString Label = InState.Level > 0
			? FString::Printf(TEXT("%s  Lv.%d"), *InState.DisplayName.ToString(), InState.Level)
			: InState.DisplayName.ToString();
		SkillNameText->SetText(FText::FromString(Label));
		const FLinearColor Color = bInSelected
			? SkillColumnStyle::Gold
			: (InState.bIsUnlocked ? SkillColumnStyle::Parchment : SkillColumnStyle::Muted);
		SkillNameText->SetColorAndOpacity(FSlateColor(Color));
	}

	if (StatusText)
	{
		FString Hint;
		FLinearColor HintColor = SkillColumnStyle::Muted;
		if (InState.Level <= 0)
		{
			if (!InState.bMeetsUnlockLevel)
			{
				Hint = FString::Printf(TEXT("人物 %d 级开放"), InState.UnlockLevel);
			}
			else if (InState.bCanUpgrade)
			{
				Hint = TEXT("可学习");
				HintColor = SkillColumnStyle::UnlockedText;
			}
			else
			{
				Hint = TEXT("未学习");
			}
		}
		StatusText->SetText(FText::FromString(Hint));
		StatusText->SetColorAndOpacity(FSlateColor(HintColor));
		StatusText->SetVisibility(Hint.IsEmpty() ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	}

	const FSkillRuneViewState* Rune1 = InState.Runes.IsValidIndex(0) ? &InState.Runes[0] : nullptr;
	const FSkillRuneViewState* Rune2 = InState.Runes.IsValidIndex(1) ? &InState.Runes[1] : nullptr;
	ApplyRuneNode(Rune1, Line1, RuneHalo1, Rune1Border, Rune1Image, Rune1FallbackText);
	ApplyRuneNode(Rune2, Line2, RuneHalo2, Rune2Border, Rune2Image, Rune2FallbackText);
}

void USkillNodeCardWidget::ApplyRuneNode(const FSkillRuneViewState* Rune, UBorder* Line, UImage* RuneHalo, UBorder* RuneBorder, UImage* RuneImg, UTextBlock* RuneFallback)
{
	const bool bHasRune = Rune && !Rune->bIsPlaceholder;
	const bool bLit = bHasRune && Rune->bIsUnlocked;

	if (Line)
	{
		Line->SetBrushColor(bLit ? SkillColumnStyle::LineLit : SkillColumnStyle::LineDim);
	}
	if (RuneHalo)
	{
		RuneHalo->SetVisibility(bLit ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (RuneBorder)
	{
		RuneBorder->SetBrushColor(bLit
			? SkillColumnStyle::GoldGlow
			: (bHasRune ? SkillColumnStyle::DimFrame : SkillColumnStyle::EmptyFrame));
		RuneBorder->SetVisibility(bHasRune ? ESlateVisibility::Visible : ESlateVisibility::HitTestInvisible);
		if (bHasRune)
		{
			const FString TitleStr = Rune->DisplayName.IsEmpty() ? Rune->RuneID.ToString() : Rune->DisplayName.ToString();
			const FString StatusStr = Rune->bIsUnlocked
				? FString::Printf(TEXT("技能 %d 级 · 已生效"), Rune->UnlockLevel)
				: FString::Printf(TEXT("技能 %d 级激活"), Rune->UnlockLevel);
			const FString DescStr = Rune->Description.ToString();
			const FString Tip = DescStr.IsEmpty()
				? FString::Printf(TEXT("%s（%s）"), *TitleStr, *StatusStr)
				: FString::Printf(TEXT("%s（%s）\n%s"), *TitleStr, *StatusStr, *DescStr);
			RuneBorder->SetToolTipText(FText::FromString(Tip));
		}
		else
		{
			RuneBorder->SetToolTipText(FText::GetEmpty());
		}
	}
	UTexture2D* Tex = (bHasRune && !Rune->Icon.IsNull()) ? Rune->Icon.LoadSynchronous() : nullptr;
	if (RuneImg)
	{
		if (Tex)
		{
			RuneImg->SetBrushFromTexture(Tex, false);
			RuneImg->SetVisibility(ESlateVisibility::HitTestInvisible);
			RuneImg->SetColorAndOpacity(bLit ? FLinearColor::White : FLinearColor(0.61f, 0.70f, 0.75f, 0.64f));
		}
		else
		{
			RuneImg->SetVisibility(ESlateVisibility::Hidden);
		}
	}
	if (RuneFallback)
	{
		if (bHasRune && !Tex)
		{
			RuneFallback->SetText(FText::FromString(bLit ? TEXT("◆") : TEXT("◇")));
			RuneFallback->SetColorAndOpacity(FSlateColor(bLit ? SkillColumnStyle::Gold : SkillColumnStyle::Muted));
			RuneFallback->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			RuneFallback->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}
