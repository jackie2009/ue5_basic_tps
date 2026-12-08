#include "CombatHUDRagePipWidget.h"

#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/ProgressBar.h"
#include "Engine/Texture2D.h"

void UCombatHUDRagePipWidget::SetPipState(bool bActivated, bool bCharging, float ChargingFraction, bool bSuppressIdleScale)
{
	if (bActivated)
	{
		if (IsValid(FlameOverlay) && !bSuppressIdleScale)
		{
			FlameOverlay->SetRenderScale(FVector2D(1.08f, 1.08f));
		}
		if (IsValid(GlowImage))
		{
			GlowImage->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			GlowImage->SetColorAndOpacity(FLinearColor(1.0f, 0.85f, 0.40f, 0.92f));
		}
		if (IsValid(FlameImage))
		{
			if (RageOnTexture)
			{
				FlameImage->SetBrushFromTexture(RageOnTexture, false);
			}
			FlameImage->SetColorAndOpacity(FLinearColor(1.18f, 1.06f, 0.92f, 1.0f));
		}
		if (IsValid(ChargeFillBar))
		{
			ChargeFillBar->SetVisibility(ESlateVisibility::Collapsed);
			ChargeFillBar->SetPercent(0.0f);
		}
		if (IsValid(MiniGaugeBar))
		{
			MiniGaugeBar->SetPercent(1.0f);
			MiniGaugeBar->SetFillColorAndOpacity(FLinearColor(1.0f, 0.86f, 0.36f, 1.0f));
		}
	}
	else if (bCharging)
	{
		if (IsValid(FlameOverlay))
		{
			FlameOverlay->SetRenderScale(FVector2D(0.88f, 0.88f));
		}
		if (IsValid(GlowImage))
		{
			GlowImage->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (IsValid(FlameImage))
		{
			if (RageOffTexture)
			{
				FlameImage->SetBrushFromTexture(RageOffTexture, false);
			}
			FlameImage->SetColorAndOpacity(FLinearColor(0.58f, 0.56f, 0.54f, 0.90f));
		}
		if (IsValid(ChargeFillBar))
		{
			ChargeFillBar->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			ChargeFillBar->SetPercent(ChargingFraction);
		}
		if (IsValid(MiniGaugeBar))
		{
			MiniGaugeBar->SetPercent(ChargingFraction);
			MiniGaugeBar->SetFillColorAndOpacity(FLinearColor(0.82f, 0.42f, 0.14f, 0.92f));
		}
	}
	else
	{
		if (IsValid(FlameOverlay))
		{
			FlameOverlay->SetRenderScale(FVector2D(0.86f, 0.86f));
		}
		if (IsValid(GlowImage))
		{
			GlowImage->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (IsValid(FlameImage))
		{
			if (RageOffTexture)
			{
				FlameImage->SetBrushFromTexture(RageOffTexture, false);
			}
			FlameImage->SetColorAndOpacity(FLinearColor(0.46f, 0.46f, 0.46f, 0.68f));
		}
		if (IsValid(ChargeFillBar))
		{
			ChargeFillBar->SetVisibility(ESlateVisibility::Collapsed);
			ChargeFillBar->SetPercent(0.0f);
		}
		if (IsValid(MiniGaugeBar))
		{
			MiniGaugeBar->SetPercent(0.0f);
			MiniGaugeBar->SetFillColorAndOpacity(FLinearColor(0.25f, 0.22f, 0.20f, 0.6f));
		}
	}
}

void UCombatHUDRagePipWidget::ApplyActivationFlash(float FlashAlpha)
{
	const float ClampedAlpha = FMath::Clamp(FlashAlpha, 0.0f, 1.0f);
	const float PopScale = 1.08f + 0.24f * FMath::Sin(ClampedAlpha * PI);
	if (IsValid(FlameOverlay))
	{
		FlameOverlay->SetRenderScale(FVector2D(PopScale, PopScale));
	}
	if (IsValid(GlowImage))
	{
		const float GlowBoost = 0.92f + 0.35f * ClampedAlpha;
		GlowImage->SetColorAndOpacity(FLinearColor(1.0f, 0.90f, 0.50f, FMath::Clamp(GlowBoost, 0.0f, 1.0f)));
	}
}
