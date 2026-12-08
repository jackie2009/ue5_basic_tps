#include "CombatHUDSkillSlotWidget.h"

#include "Components/Border.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

namespace CombatHUDSkillSlotColors
{
	const FLinearColor KeyUsable(0.95f, 0.68f, 0.25f, 1.0f);
	const FLinearColor KeyDisabled(0.45f, 0.42f, 0.38f, 0.75f);
	const FLinearColor NameUsable(0.28f, 1.0f, 0.36f, 1.0f);
	const FLinearColor NameDisabled(0.55f, 0.55f, 0.54f, 0.72f);
	constexpr float FlashDuration = 0.35f;
	constexpr float FlashPeak = 0.45f;
}

void UCombatHUDSkillSlotWidget::SetKeyLabel(const FString& InKeyCap)
{
	if (IsValid(KeyText))
	{
		KeyText->SetText(FText::FromString(InKeyCap.IsEmpty() ? FString() : FString::Printf(TEXT("[%s]"), *InKeyCap)));
	}
}

void UCombatHUDSkillSlotWidget::RefreshSlotDisplay(const FString& InSkillName, bool bVisible, bool bUsable)
{
	SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	if (IsValid(LabelText))
	{
		LabelText->SetText(FText::FromString(InSkillName));
		LabelText->SetColorAndOpacity(FSlateColor(bUsable
			? CombatHUDSkillSlotColors::NameUsable
			: CombatHUDSkillSlotColors::NameDisabled));
	}
	if (IsValid(KeyText))
	{
		KeyText->SetColorAndOpacity(FSlateColor(bUsable
			? CombatHUDSkillSlotColors::KeyUsable
			: CombatHUDSkillSlotColors::KeyDisabled));
	}
}

void UCombatHUDSkillSlotWidget::UpdateCooldownVisual(float CooldownFraction, bool bHasValidSkill, float DeltaTime)
{
	if (IsValid(CdBar))
	{
		if (CooldownFraction > 0.0f)
		{
			CdBar->SetPercent(1.0f - CooldownFraction);
			CdBar->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			CdBar->SetVisibility(ESlateVisibility::Hidden);
		}
	}

	if (LastCooldown > 0.0f && CooldownFraction <= 0.0f && bHasValidSkill)
	{
		FlashTimer = CombatHUDSkillSlotColors::FlashDuration;
	}
	LastCooldown = CooldownFraction;

	if (IsValid(ReadyFlashBorder))
	{
		FlashTimer = FMath::Max(0.0f, FlashTimer - DeltaTime);
		const float A = FlashTimer / CombatHUDSkillSlotColors::FlashDuration;
		ReadyFlashBorder->SetRenderOpacity(CombatHUDSkillSlotColors::FlashPeak * A * A);
	}
}

void UCombatHUDSkillSlotWidget::SetDesignTimePreview(const FString& InKeyCap, const FString& InSkillName, float PreviewCooldownFill)
{
	SetKeyLabel(InKeyCap);
	RefreshSlotDisplay(InSkillName, true, true);
	if (IsValid(CdBar))
	{
		if (PreviewCooldownFill >= 0.0f)
		{
			CdBar->SetPercent(PreviewCooldownFill);
			CdBar->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			CdBar->SetVisibility(ESlateVisibility::Hidden);
		}
	}
	if (IsValid(ReadyFlashBorder))
	{
		ReadyFlashBorder->SetRenderOpacity(0.0f);
	}
}

FString UCombatHUDSkillSlotWidget::GetDisplayedLabelText() const
{
	return IsValid(LabelText) ? LabelText->GetText().ToString() : FString();
}
