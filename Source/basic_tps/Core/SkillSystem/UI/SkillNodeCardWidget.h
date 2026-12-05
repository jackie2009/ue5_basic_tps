#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "basic_tps/Core/SkillSystem/SkillSystemTypes.h"
#include "SkillNodeCardWidget.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSkillNodeEvent, int32, SkillID);

/**
 * 单个技能卡片：平时用来切换装备；三选一时（bInPickMode）显示掌握 / 升级。
 * 对应正式蓝图：/Game/UI/Skill/WBP_SkillNodeCard
 */
UCLASS(Abstract)
class BASIC_TPS_API USkillNodeCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> CardBorder;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> CardButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> IconBorder;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> IconImage;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> IconFallbackText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SkillNameText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TierText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> MetaText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> ActionButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ActionButtonText;

	UPROPERTY(BlueprintAssignable, Category = "SkillCard")
	FOnSkillNodeEvent OnCardSelected;

	UPROPERTY(BlueprintAssignable, Category = "SkillCard")
	FOnSkillNodeEvent OnCardActionClicked;

	void SetSkillState(const FSkillNodeViewState& InState, bool bInSelected, bool bInPickMode = false);

	int32 GetSkillID() const { return CachedSkillID; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	UFUNCTION()
	void HandleCardClicked();

	UFUNCTION()
	void HandleActionClicked();

	int32 CachedSkillID = 0;
};
