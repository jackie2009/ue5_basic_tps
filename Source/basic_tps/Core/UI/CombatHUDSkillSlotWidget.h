#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CombatHUDSkillSlotWidget.generated.h"

class UBorder;
class UHorizontalBox;
class UProgressBar;
class UTextBlock;

/**
 * 战斗 HUD 底部单个技能槽位控件基类（对应 /Game/UI/HUD/WBP_HUD_SkillSlot）。
 * 外观与圆角/字体在蓝图内编辑，C++ 仅刷新快捷键文字、技能名、可用态着色，以及按技能类型显示矩形 CD 条或 45° 梯形怒气进度条。
 */
UCLASS(Abstract, Blueprintable)
class BASIC_TPS_API UCombatHUDSkillSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	static constexpr int32 MaxRageBars = 5;

	/** CD 就绪时常驻显示的亮黄色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SkillSlot|Style")
	FLinearColor CdReadyFillColor = FLinearColor(1.0f, 0.88f, 0.16f, 1.0f);

	/** CD 冷却回充中的进度条颜色（未满时统一白色，满格瞬间切亮黄一目了然） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SkillSlot|Style")
	FLinearColor CdRechargingFillColor = FLinearColor(0.92f, 0.92f, 0.90f, 0.92f);

	/** 怒气梯形条：已满格点亮色（亮金黄） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SkillSlot|Style")
	FLinearColor RageReadyFillColor = FLinearColor(1.0f, 0.88f, 0.16f, 1.0f);

	/** 怒气梯形条：未满充能中的进度色（与 CD 未满一致使用白色） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SkillSlot|Style")
	FLinearColor RageChargingFillColor = FLinearColor(0.92f, 0.92f, 0.90f, 0.92f);

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> CdBar = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> ReadyFlashBorder = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> RageBarsBox = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> RageBar_0 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> RageBar_1 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> RageBar_2 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> RageBar_3 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> RageBar_4 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> KeyText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RuneLabelText = nullptr;

	void SetKeyLabel(const FString& InKeyCap);
	void RefreshSlotDisplay(const FString& InSkillName, bool bVisible, bool bUsable, const FString& InRuneName = FString());
	void UpdateResourceVisual(int32 RageCost, float CurrentRage, float CooldownFraction, bool bHasValidSkill, float DeltaTime);
	void UpdateCooldownVisual(float CooldownFraction, bool bHasValidSkill, float DeltaTime);
	void SetDesignTimePreview(const FString& InKeyCap, const FString& InSkillName, float PreviewCooldownFill = -1.0f, int32 PreviewRageCost = 0, float PreviewCurrentRage = 0.0f);
	FString GetDisplayedLabelText() const;

private:
	void ApplyRageBars(int32 RageCost, float CurrentRage);

	float LastCooldown = 0.0f;
	float FlashTimer = 0.0f;
};
