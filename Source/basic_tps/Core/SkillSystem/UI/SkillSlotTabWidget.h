#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SkillSlotTabWidget.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSkillSlotTabClicked, int32, SlotIndex);

/**
 * 暗黑3 式技能总览页里的单个技能槽位大卡（左键 / 右键 / Q / E / R）。
 * 显示：键帽、槽位主题、大图标、当前装备技能名、当前所选符文（含首饰强化标）与解锁进度。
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
	FLinearColor NormalTint = FLinearColor(0.06f, 0.105f, 0.12f, 0.90f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillSlot|Style")
	FLinearColor SelectedTint = FLinearColor(0.10f, 0.20f, 0.22f, 0.96f);

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> RootBorder;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> SelectButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> IconBorder;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> IconImage;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> IconFallbackText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> KeyCapText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SlotTitleText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> EquippedSkillText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> UnlockCountText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ChangeHintText;

	UPROPERTY(BlueprintAssignable, Category = "SkillSlot")
	FOnSkillSlotTabClicked OnTabClicked;

	void RefreshOverviewCard(int32 InSlotIndex, const FText& InKeyCap, const FText& InSlotTitle,
		const FString& InEquippedName, const TSoftObjectPtr<UTexture2D>& InIcon,
		const FString& InEquippedRuneName, bool bInRuneEmpowered,
		int32 InUnlockedCount, int32 InTotalCount, int32 InNextUnlockLevel, bool bInFixedSlot);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	UFUNCTION()
	void HandleClicked();
};
