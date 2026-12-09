#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Engine/World.h"
#include "DeathDialogWidget.generated.h"

class UButton;
class UTextBlock;

/**
 * 玩家阵亡弹窗基类（对应 /Game/UI/WBP_DeathDialog）：
 * - 全部视觉排版与美术样式在 WBP_DeathDialog 内编辑；
 * - 死亡后淡入弹出，禁用移动/视角控制，点击按钮返回营地关卡复活。
 */
UCLASS(Abstract, Blueprintable)
class BASIC_TPS_API UDeathDialogWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 弹窗整体淡入时长（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "DeathDialog", meta = (ClampMin = "0.0"))
	float FadeInDuration = 0.55f;

	/** 返回的营地关卡；留空时自动读取 SkillSystemSettings::CampLevel */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "DeathDialog")
	TSoftObjectPtr<UWorld> TargetCampLevel;

	/** 点击按钮或蓝图调用：恢复输入模式并切回营地关卡复活 */
	UFUNCTION(BlueprintCallable, Category = "DeathDialog")
	void ReturnToCamp();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SubtitleText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UButton> ReturnToCampButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ReturnButtonText;

private:
	UFUNCTION()
	void HandleReturnToCampClicked();

	float FadeElapsed = 0.0f;
	bool bReturningToCamp = false;
};
