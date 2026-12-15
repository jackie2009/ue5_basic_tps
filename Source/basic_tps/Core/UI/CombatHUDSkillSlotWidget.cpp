#include "CombatHUDSkillSlotWidget.h"

#include "Components/Border.h"
#include "Components/HorizontalBox.h"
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

void UCombatHUDSkillSlotWidget::ApplyRageBars(int32 RageCost, float CurrentRage)
{
	UProgressBar* Bars[MaxRageBars] = { RageBar_0, RageBar_1, RageBar_2, RageBar_3, RageBar_4 };
	const int32 ShowCount = FMath::Clamp(RageCost, 0, MaxRageBars);
	if (IsValid(RageBarsBox))
	{
		RageBarsBox->SetVisibility(ShowCount > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	const bool bSkillRageReady = (ShowCount > 0) && (CurrentRage >= static_cast<float>(ShowCount) - 1e-3f);
	for (int32 Idx = 0; Idx < MaxRageBars; ++Idx)
	{
		if (!IsValid(Bars[Idx]))
		{
			continue;
		}
		if (Idx < ShowCount)
		{
			const float SegFill = FMath::Clamp(CurrentRage - static_cast<float>(Idx), 0.0f, 1.0f);
			Bars[Idx]->SetVisibility(ESlateVisibility::HitTestInvisible);
			Bars[Idx]->SetPercent(SegFill);
			// 未攒满技能所需全部怒气前统一显示白色进度；全部满格后变为亮黄色
			Bars[Idx]->SetFillColorAndOpacity(bSkillRageReady ? RageReadyFillColor : RageChargingFillColor);
		}
		else
		{
			Bars[Idx]->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UCombatHUDSkillSlotWidget::UpdateResourceVisual(int32 RageCost, float CurrentRage, float CooldownFraction, bool bHasValidSkill, float DeltaTime)
{
	const bool bUseRageBars = bHasValidSkill && RageCost > 0;
	if (!bHasValidSkill)
	{
		if (IsValid(CdBar))
		{
			CdBar->SetVisibility(ESlateVisibility::Hidden);
		}
		ApplyRageBars(0, 0.0f);
	}
	else if (bUseRageBars)
	{
		if (IsValid(CdBar))
		{
			CdBar->SetVisibility(ESlateVisibility::Hidden);
		}
		ApplyRageBars(RageCost, CurrentRage);
	}
	else
	{
		ApplyRageBars(0, 0.0f);
		if (IsValid(CdBar))
		{
			CdBar->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (CooldownFraction > 0.0f)
			{
				CdBar->SetPercent(1.0f - CooldownFraction);
				CdBar->SetFillColorAndOpacity(CdRechargingFillColor);
			}
			else
			{
				// CD 就绪后不隐藏，保持亮黄色满格常驻
				CdBar->SetPercent(1.0f);
				CdBar->SetFillColorAndOpacity(CdReadyFillColor);
			}
		}
	}

	if (!bUseRageBars && LastCooldown > 0.0f && CooldownFraction <= 0.0f && bHasValidSkill)
	{
		FlashTimer = CombatHUDSkillSlotStyle::FlashDuration;
	}
	LastCooldown = bUseRageBars ? 0.0f : CooldownFraction;

	if (IsValid(ReadyFlashBorder))
	{
		FlashTimer = FMath::Max(0.0f, FlashTimer - DeltaTime);
		const float A = FlashTimer / CombatHUDSkillSlotStyle::FlashDuration;
		ReadyFlashBorder->SetRenderOpacity(CombatHUDSkillSlotStyle::FlashPeak * A * A);
	}
}

void UCombatHUDSkillSlotWidget::UpdateCooldownVisual(float CooldownFraction, bool bHasValidSkill, float DeltaTime)
{
	UpdateResourceVisual(0, 0.0f, CooldownFraction, bHasValidSkill, DeltaTime);
}

void UCombatHUDSkillSlotWidget::SetDesignTimePreview(const FString& InKeyCap, const FString& InSkillName, float PreviewCooldownFill, int32 PreviewRageCost, float PreviewCurrentRage)
{
	SetKeyLabel(InKeyCap);
	RefreshSlotDisplay(InSkillName, true, true);
	if (PreviewRageCost > 0)
	{
		if (IsValid(CdBar))
		{
			CdBar->SetVisibility(ESlateVisibility::Hidden);
		}
		ApplyRageBars(PreviewRageCost, PreviewCurrentRage);
	}
	else
	{
		ApplyRageBars(0, 0.0f);
		if (IsValid(CdBar))
		{
			CdBar->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (PreviewCooldownFill >= 0.0f && PreviewCooldownFill < 1.0f)
			{
				CdBar->SetPercent(PreviewCooldownFill);
				CdBar->SetFillColorAndOpacity(CdRechargingFillColor);
			}
			else
			{
				CdBar->SetPercent(1.0f);
				CdBar->SetFillColorAndOpacity(CdReadyFillColor);
			}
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
