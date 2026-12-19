#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SkillSlotTabWidget.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSkillSlotTabClicked, int32, SlotIndex);

/**
 * 暗黑2 式技能面板顶部槽位分页标签（右键 重击 / Q 突袭 / E 律令 / R 终极）。
 * 布局与视觉在 WBP_SkillSlotTab 蓝图里编辑，C++ 仅绑定数据与激活态高亮。
 */
UCLASS(Abstract)
class BASIC_TPS_API USkillSlotTabWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillSlot")
	int32 SlotIndex = 0;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> RootBorder;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> SelectButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> KeyCapText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SlotTitleText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> ActiveUnderline;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> ActiveDiamond;

	UPROPERTY(BlueprintAssignable, Category = "SkillSlot")
	FOnSkillSlotTabClicked OnTabClicked;

	void RefreshTab(int32 InSlotIndex, const FText& InKeyCap, const FText& InSlotTitle, bool bInActive);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	UFUNCTION()
	void HandleClicked();
};
