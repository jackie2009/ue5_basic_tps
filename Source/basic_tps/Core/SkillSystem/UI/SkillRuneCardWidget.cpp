#include "SkillRuneCardWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"

namespace SkillRuneCardStyle
{
	const FLinearColor GoldText(0.95f, 0.78f, 0.44f, 1.0f);
	const FLinearColor ParchmentText(0.91f, 0.92f, 0.87f, 1.0f);
	const FLinearColor MutedText(0.46f, 0.54f, 0.56f, 1.0f);

	const FLinearColor SelectedBg(0.115f, 0.225f, 0.245f, 0.98f);
	const FLinearColor NormalBg(0.055f, 0.095f, 0.110f, 0.82f);
	const FLinearColor LockedBg(0.042f, 0.060f, 0.070f, 0.62f);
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
	OnRuneSelected.Broadcast(CachedRuneID);
}

void USkillRuneCardWidget::SetRuneState(const FSkillRuneViewState& InState, bool bInPreviewSelected)
{
	CachedRuneID = InState.RuneID;

	if (CardBorder)
	{
		const FLinearColor Bg = bInPreviewSelected
			? SkillRuneCardStyle::SelectedBg
			: (!InState.bIsUnlocked
				? SkillRuneCardStyle::LockedBg
				: SkillRuneCardStyle::NormalBg);
		CardBorder->SetBrushColor(Bg);
	}

	// 允许点击未解锁符文预览说明（确认按钮会按解锁状态置灰）
	if (SelectButton)
	{
		SelectButton->SetIsEnabled(true);
	}

	if (RuneArt)
	{
		const FName ArtName(*FString::Printf(TEXT("Rune_%s"), *InState.RuneID.ToString()));
		UWidget* Symbol = GetWidgetFromName(ArtName);
		if (Symbol && Symbol->GetParent() == RuneArt.Get())
		{
			RuneArt->SetActiveWidget(Symbol);
		}
		else
		{
			RuneArt->SetActiveWidgetIndex(InState.bIsPlaceholder ? 0 : 1);
		}
		RuneArt->SetRenderOpacity(InState.bIsUnlocked || bInPreviewSelected ? 1.f : 0.62f);
	}
	else if (RuneGlyphText)
	{
		FString Glyph = InState.bIsPlaceholder ? TEXT("○") : TEXT("◆");
		FLinearColor GlyphColor = !InState.bIsUnlocked
			? SkillRuneCardStyle::MutedText
			: (bInPreviewSelected ? SkillRuneCardStyle::GoldText : SkillRuneCardStyle::ParchmentText);
		RuneGlyphText->SetText(FText::FromString(Glyph));
		RuneGlyphText->SetColorAndOpacity(FSlateColor(GlyphColor));
	}

	if (RuneNameText)
	{
		RuneNameText->SetText(InState.bIsPlaceholder ? FText::FromString(TEXT("待设计")) : InState.DisplayName);
		const FLinearColor NameColor = bInPreviewSelected
			? SkillRuneCardStyle::GoldText
			: (!InState.bIsUnlocked
				? SkillRuneCardStyle::MutedText
				: SkillRuneCardStyle::ParchmentText);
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
			StatusStr = TEXT("当前选用");
			StatusColor = SkillRuneCardStyle::GoldText;
		}
		else
		{
			StatusStr = InState.bIsPlaceholder ? TEXT("待设计") : FString::Printf(TEXT("技能 %d 级"), InState.UnlockLevel);
		}
		StatusText->SetText(FText::FromString(StatusStr));
		StatusText->SetColorAndOpacity(FSlateColor(StatusColor));
	}

	// 横向紧凑符文卡不塞长说明文字，详细描述展示在下方通栏说明区
	if (RuneDescText)
	{
		RuneDescText->SetVisibility(ESlateVisibility::Collapsed);
	}
}
