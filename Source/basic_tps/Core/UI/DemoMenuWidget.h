#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DemoMenuWidget.generated.h"

class UButton;
class USlider;
class UTextBlock;

/** 启动页和暂停页共用按钮逻辑，布局、文案和样式分别在两个 WBP 中编辑。 */
UCLASS(Abstract)
class BASIC_TPS_API UDemoMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	FSimpleDelegate OnContinue;
	/** 暂停页按钮：返回营地 */
	FSimpleDelegate OnReturnToCamp;

	/** 读取保存的鼠标灵敏度倍率（默认 1.0，步长 0.1，范围 0.3 ~ 4.0） */
	static float GetMouseSensitivity();
	/** 将鼠标灵敏度倍率应用到指定玩家控制器（作用于 InputYawScale / InputPitchScale） */
	static void ApplyMouseSensitivity(APlayerController* PC);
	/** 指数映射：滑条 [0, 1] <-> 灵敏度倍率 [0.3, 4.0]（步长 0.1），1.0 恰好在正中 0.5 */
	static float SliderToSensitivity(float SliderValue);
	static float SensitivityToSlider(float Multiplier);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SessionTimeText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SessionFpsText;

	double NextStatsRefresh = 0.0;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ContinueButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> ReturnToCampButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> QuitButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> PreviousQualityButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> NextQualityButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> QualityLabel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> PreviousDisplayModeButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> NextDisplayModeButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DisplayModeLabel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<USlider> MouseSensitivitySlider;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MouseSensitivityLabel;

	bool bMouseSensitivityDirty = false;

	UFUNCTION()
	void HandleContinue();

	UFUNCTION()
	void HandleReturnToCamp();

	UFUNCTION()
	void HandleQuit();

	UFUNCTION()
	void PreviousQuality();

	UFUNCTION()
	void NextQuality();

	UFUNCTION()
	void PreviousDisplayMode();

	UFUNCTION()
	void NextDisplayMode();

	UFUNCTION()
	void HandleMouseSensitivityChanged(float NewValue);

	UFUNCTION()
	void HandleMouseSensitivityCaptureEnd();

	void UpdateQuality(int32 Step);
	void UpdateDisplayMode(int32 Step);
	void RefreshMouseSensitivityUI();
	void FlushMouseSensitivityConfig();
};
