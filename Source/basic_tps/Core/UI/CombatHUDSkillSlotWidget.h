#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CombatHUDSkillSlotWidget.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;

/** 技能图标、快捷键与冷却数字。菱形边框和进度遮罩由 UMG 图像材质绘制。 */
UCLASS(Abstract, Blueprintable)
class BASIC_TPS_API UCombatHUDSkillSlotWidget : public UUserWidget
{
	GENERATED_BODY()

	friend class UCombatHUDWidget;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> SkillIcon = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> KeyText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CooldownText = nullptr;

	void SetKeyLabel(const FString& InKeyCap);
	void RefreshSlotDisplay(const TSoftObjectPtr<UTexture2D>& InIcon, bool bEquipped, bool bUsable);
	void UpdateResourceVisual(int32 RageCost, float CurrentRage, float CooldownFraction, float SecondsRemaining);

	TSoftObjectPtr<UTexture2D> DisplayedIcon;
	int32 DisplayedSeconds = -1;
};
