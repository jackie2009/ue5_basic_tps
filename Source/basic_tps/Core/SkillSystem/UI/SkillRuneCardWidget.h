#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "basic_tps/Core/SkillSystem/SkillSystemTypes.h"
#include "SkillRuneCardWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;
class UWidgetSwitcher;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSkillRuneSelected, FName, RuneID);

/**
 * 暗黑3 式横向符文选择条里的单个紧凑符文卡（无符文 / 技能符文）。
 * 点击任何符文（含未解锁）均可在下方通栏预览完整效果与首饰强化数值，最后由「确认」按钮提交。
 * 对应正式蓝图：/Game/UI/Skill/WBP_SkillRuneCard
 */
UCLASS(Abstract)
class BASIC_TPS_API USkillRuneCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> CardBorder;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> SelectButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RuneGlyphText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RuneNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RuneDescText;

	UPROPERTY(BlueprintAssignable, Category = "SkillRuneCard")
	FOnSkillRuneSelected OnRuneSelected;

	void SetRuneState(const FSkillRuneViewState& InState, bool bInPreviewSelected);

	FName GetRuneID() const { return CachedRuneID; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	UFUNCTION()
	void HandleSelectClicked();

	/** 子控件按 Rune_<RuneID> 命名，首项为基础效果，第二项为新符文的备用图标。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidgetSwitcher> RuneArt;

	FName CachedRuneID;
};
