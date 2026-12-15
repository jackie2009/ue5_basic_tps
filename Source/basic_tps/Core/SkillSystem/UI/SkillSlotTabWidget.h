#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SkillSlotTabWidget.generated.h"

class UBorder;
class UButton;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSkillSlotTabClicked, int32, SlotIndex);

/**
 * 技能界面顶部的单个技能槽位卡（按数组下标 SlotIndex = 0, 1, 2, ... 驱动，按键文案来自配置表）。
 * 对应正式蓝图：/Game/UI/Skill/WBP_SkillSlotTab
 */
UCLASS(Abstract)
class BASIC_TPS_API USkillSlotTabWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillSlot")
	int32 SlotIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillSlot|Style")
	FLinearColor NormalTint = FLinearColor(0.76f, 0.72f, 0.66f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillSlot|Style")
	FLinearColor SelectedTint = FLinearColor(1.0f, 0.90f, 0.62f, 1.0f);

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> RootBorder;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> SelectButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> KeyCapText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SlotTitleText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> EquippedSkillText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> UnlockCountText;

	UPROPERTY(BlueprintAssignable, Category = "SkillSlot")
	FOnSkillSlotTabClicked OnTabClicked;

	void RefreshDisplay(int32 InSlotIndex, const FText& InKeyCap, const FText& InSlotTitle, const FString& InEquippedName,
		int32 InUnlockedCount, int32 InTotalCount, bool bInSelected, const FString& InEquippedRuneName = FString(), bool bInFixedSlot = false);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	UFUNCTION()
	void HandleClicked();
};
