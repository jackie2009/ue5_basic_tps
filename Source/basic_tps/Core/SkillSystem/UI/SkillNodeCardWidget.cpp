#include "SkillNodeCardWidget.h"

#include "SkillRuneCardWidget.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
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

void USkillNodeCardWidget::HandleRuneClicked(FName RuneID)
{
	if (CachedSkillID > 0 && !RuneID.IsNone())
	{
		OnRuneClicked.Broadcast(CachedSkillID, RuneID);
	}
}

void USkillNodeCardWidget::SetSkillState(const FSkillNodeViewState& InState, bool bInSelected, FName InSelectedRuneID)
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

	// 只显示配置中的符文。空槽折叠后，UMG 的等宽分栏会自动重新居中。
	TArray<const FSkillRuneViewState*, TInlineAllocator<4>> Runes;
	for (const FSkillRuneViewState& Rune : InState.Runes)
	{
		if (!Rune.bIsPlaceholder && !Rune.RuneID.IsNone())
		{
			Runes.Add(&Rune);
		}
	}
	RuneTree->SetVisibility(Runes.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	const int32 ActiveIndex = Runes.IndexOfByPredicate([](const FSkillRuneViewState* Rune) { return Rune->bIsActive; });
	for (int32 Index = 0; Index < RuneRow->GetChildrenCount(); ++Index)
	{
		USkillRuneCardWidget* Card = CastChecked<USkillRuneCardWidget>(RuneRow->GetChildAt(Index));
		if (!Runes.IsValidIndex(Index))
		{
			Card->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}

		const FSkillRuneViewState& Rune = *Runes[Index];
		Card->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		Card->SetRuneState(Rune, Rune.RuneID == InSelectedRuneID, Index, Runes.Num(), ActiveIndex);
		Card->OnRuneSelected.AddUniqueDynamic(this, &USkillNodeCardWidget::HandleRuneClicked);
	}
}
