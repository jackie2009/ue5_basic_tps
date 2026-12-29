#include "CombatHUDRagePipWidget.h"

#include "Components/Image.h"
#include "Materials/MaterialInstanceDynamic.h"

void UCombatHUDRagePipWidget::SetPipState(bool bActivated, bool bCharging, float ChargingFraction)
{
	SetRenderScale(FVector2D(bCharging ? ChargingScale : 1.0f));
	if (UMaterialInstanceDynamic* Material = RageGem ? RageGem->GetDynamicMaterial() : nullptr)
	{
		const float Fill = bActivated ? 1.0f : (bCharging ? ChargingFraction : 0.0f);
		Material->SetScalarParameterValue(TEXT("Progress"), Fill);
	}
}

void UCombatHUDRagePipWidget::ApplyActivationFlash(float FlashAlpha)
{
	if (UMaterialInstanceDynamic* Material = RageGem ? RageGem->GetDynamicMaterial() : nullptr)
	{
		Material->SetScalarParameterValue(TEXT("Flash"), FlashAlpha);
	}
}
