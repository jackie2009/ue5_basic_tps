#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "basic_tps/Core/SkillSystem/SkillSystemTypes.h"
#include "SkillScreenWidget.generated.h"

class UButton;
class UHorizontalBox;
class UImage;
class UProgressBar;
class USkillNodeCardWidget;
class USkillProgressionSubsystem;
class USkillRuneCardWidget;
class USkillSlotTabWidget;
class UTextBlock;
class UVerticalBox;

/**
 * 暗黑3 式正式技能主界面基类（布局与样式完全在 WBP_SkillScreen 蓝图里编辑，C++ 只做 BindWidget 与逻辑驱动）。
 * - 顶部：角色等级与经验条（无技能点）
 * - 上排：左键普攻（固定）+ 右键 / Q / E / R 槽位卡（显示当前技能与所选符文）
 * - 左列：当前槽位按解锁等级排列的技能列表
 * - 右列：选中技能详情 + 技能符文选择列表（WBP_SkillRuneCard）+ 装备操作
 * 对应正式蓝图：/Game/UI/Skill/WBP_SkillScreen
 */
UCLASS(Abstract)
class BASIC_TPS_API USkillScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	static constexpr int32 FixedNormalAttackTabIndex = -1;

	void Setup(USkillProgressionSubsystem* InSubsystem);

	/** 动态生成的槽位标签卡蓝图类（在 WBP_SkillScreen 默认绑定 WBP_SkillSlotTab） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillUI")
	TSubclassOf<USkillSlotTabWidget> SkillSlotTabClass;

	/** 动态生成的技能卡片蓝图类（在 WBP_SkillScreen 默认绑定 WBP_SkillNodeCard） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillUI")
	TSubclassOf<USkillNodeCardWidget> SkillNodeCardClass;

	/** 动态生成的技能符文选项卡片蓝图类（在 WBP_SkillScreen 默认绑定 WBP_SkillRuneCard） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillUI")
	TSubclassOf<USkillRuneCardWidget> SkillRuneCardClass;

	// ---- 顶部：角色等级与升级经验进度（保留原控件名兼容现有 WBP_SkillScreen） ----

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> AvailablePointsText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TotalExpText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> ExpProgressBar;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> CloseButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FooterHintText;

	// ---- 上排：左键普攻（固定）+ 4 个技能槽位卡 ----

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UHorizontalBox> SlotTabsBox;

	// ---- 下半区左：当前选中槽位的技能列表 ----

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SelectedSlotHeaderText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> SkillListBox;

	// ---- 下半区右：选中技能详情 + 技能符文选择 + 装备操作 ----

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailSkillNameText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailTierText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailMetaText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailDescText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RuneSectionHeaderText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> RuneListBox;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailCostText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailHintText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> DetailActionButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailActionButtonText;

	UFUNCTION(BlueprintCallable, Category = "SkillUI")
	void SelectSlot(int32 NewSlotIndex);

	UFUNCTION(BlueprintCallable, Category = "SkillUI")
	void RefreshAll();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> DetailIcon;

	void RefreshHeader();
	void RefreshSlotTabs();
	void RefreshSkillList();
	void RefreshDetailPanel();
	void RefreshRuneList(int32 SkillID);
	FString SlotDisplayLabel(int32 SlotIndex) const;

	UFUNCTION()
	void HandleProgressionChanged();

	UFUNCTION()
	void HandleSlotTabClicked(int32 SlotIndex);

	UFUNCTION()
	void HandleSkillCardSelected(int32 SkillID);

	UFUNCTION()
	void HandleSkillCardAction(int32 SkillID);

	UFUNCTION()
	void HandleRuneSelected(FName RuneID);

	UFUNCTION()
	void HandleDetailActionClicked();

	UFUNCTION()
	void HandleCloseClicked();

	UPROPERTY(Transient)
	TObjectPtr<USkillProgressionSubsystem> Subsystem;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USkillSlotTabWidget>> SpawnedSlotTabs;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USkillNodeCardWidget>> SpawnedCards;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USkillRuneCardWidget>> SpawnedRuneCards;

	int32 SelectedSlotIndex = 0;
	int32 SelectedSkillID = 0;
};
