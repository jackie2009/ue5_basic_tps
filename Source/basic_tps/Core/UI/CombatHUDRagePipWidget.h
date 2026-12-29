#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CombatHUDRagePipWidget.generated.h"

class UImage;

/** 怒气晶格。只有尚未充满的当前格放大，满格时仅闪光。 */
UCLASS(Abstract, Blueprintable)
class BASIC_TPS_API UCombatHUDRagePipWidget : public UUserWidget
{
	GENERATED_BODY()

	friend class UCombatHUDWidget;

	UPROPERTY(EditDefaultsOnly, Category = "RagePip", meta = (ClampMin = "1.0"))
	float ChargingScale = 1.28f;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> RageGem = nullptr;

	void SetPipState(bool bActivated, bool bCharging, float ChargingFraction);
	void ApplyActivationFlash(float FlashAlpha);
};
