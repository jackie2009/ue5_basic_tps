#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "basic_tps/Core/SkillSystem/SkillSystemTypes.h"
#include "SkillRuneCardWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSkillRuneSelected, FName, RuneID);

/**
 * 暗黑3 式技能面板右侧的单个技能符文选项卡片（含「无符文（原版）」选项）。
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
	TObjectPtr<UTextBlock> RuneNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RuneDescText;

	UPROPERTY(BlueprintAssignable, Category = "SkillRuneCard")
	FOnSkillRuneSelected OnRuneSelected;

	void SetRuneState(const FSkillRuneViewState& InState);

	FName GetRuneID() const { return CachedRuneID; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	UFUNCTION()
	void HandleSelectClicked();

	FName CachedRuneID;
	bool bCachedUnlocked = false;
};
