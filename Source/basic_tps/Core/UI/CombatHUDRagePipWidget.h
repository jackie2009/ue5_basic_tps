#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CombatHUDRagePipWidget.generated.h"

class UImage;
class UOverlay;
class UProgressBar;
class UTexture2D;

/**
 * 战斗 HUD 单格怒气火焰控件基类（对应 /Game/UI/HUD/WBP_HUD_RagePip）。
 * 布局与贴图样式在蓝图内编辑，C++ 仅驱动激活 / 充能 / 空槽状态与点亮动效。
 */
UCLASS(Abstract, Blueprintable)
class BASIC_TPS_API UCombatHUDRagePipWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RagePip|Assets")
	TObjectPtr<UTexture2D> RageOnTexture = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RagePip|Assets")
	TObjectPtr<UTexture2D> RageOffTexture = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UOverlay> FlameOverlay = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> GlowImage = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> FlameImage = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ChargeFillBar = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> MiniGaugeBar = nullptr;

	void SetPipState(bool bActivated, bool bCharging, float ChargingFraction, bool bSuppressIdleScale = false);
	void ApplyActivationFlash(float FlashAlpha);
};
