#include "CombatHUDSkillSlotWidget.h"

#include "Components/Border.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

namespace CombatHUDSkillSlotStyle
{
	constexpr float FlashDuration = 0.35f;
	constexpr float FlashPeak = 0.65f;
}

void UCombatHUDSkillSlotWidget::SetKeyLabel(const FString& InKeyCap)
{
	if (IsValid(KeyText))
	{
		KeyText->SetText(FText::FromString(InKeyCap));
	}
}

void UCombatHUDSkillSlotWidget::RefreshSlotDisplay(const FString& InSkillName, bool bVisible, bool bUsable, const FString& InRuneName)
{
	SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	// 保留蓝图的文字配色，只调暗不可用的文字，冷却进度仍清晰可见。
	const float TextOpacity = bUsable ? 1.0f : 0.62f;
	if (IsValid(LabelText))
	{
		LabelText->SetText(FText::FromString(InSkillName));
		LabelText->SetRenderOpacity(TextOpacity);
	}
	if (IsValid(RuneLabelText))
	{
		if (InRuneName.IsEmpty())
		{
			RuneLabelText->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			RuneLabelText->SetText(FText::FromString(InRuneName));
			RuneLabelText->SetVisibility(ESlateVisibility::HitTestInvisible);
			RuneLabelText->SetRenderOpacity(TextOpacity);
		}
	}
	if (IsValid(KeyText))
	{
		KeyText->SetRenderOpacity(TextOpacity);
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
		FlashTimer = CombatHUDSkillSlotStyle::FlashDuration;
	}
	LastCooldown = CooldownFraction;

	if (IsValid(ReadyFlashBorder))
	{
		FlashTimer = FMath::Max(0.0f, FlashTimer - DeltaTime);
		const float A = FlashTimer / CombatHUDSkillSlotStyle::FlashDuration;
		ReadyFlashBorder->SetRenderOpacity(CombatHUDSkillSlotStyle::FlashPeak * A * A);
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
