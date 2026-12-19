#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DemoMenuWidget.generated.h"

class UButton;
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

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;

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

	void UpdateQuality(int32 Step);
};
