#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CombatHUDSkillSlotWidget.generated.h"

class UBorder;
class UProgressBar;
class UTextBlock;

/**
 * 战斗 HUD 底部单个技能槽位控件基类（对应 /Game/UI/HUD/WBP_HUD_SkillSlot）。
 * 外观与圆角/字体在蓝图内编辑，C++ 仅刷新快捷键文字、技能名、可用态着色与冷却回充动画。
 */
UCLASS(Abstract, Blueprintable)
class BASIC_TPS_API UCombatHUDSkillSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> CdBar = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> ReadyFlashBorder = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> KeyText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RuneLabelText = nullptr;

	void SetKeyLabel(const FString& InKeyCap);
	void RefreshSlotDisplay(const FString& InSkillName, bool bVisible, bool bUsable, const FString& InRuneName = FString());
	void UpdateCooldownVisual(float CooldownFraction, bool bHasValidSkill, float DeltaTime);
	void SetDesignTimePreview(const FString& InKeyCap, const FString& InSkillName, float PreviewCooldownFill = -1.0f);
	FString GetDisplayedLabelText() const;

private:
	float LastCooldown = 0.0f;
	float FlashTimer = 0.0f;
};
