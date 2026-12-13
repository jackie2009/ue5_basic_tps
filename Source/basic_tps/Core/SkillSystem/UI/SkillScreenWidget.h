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
class USkillSlotTabWidget;
class UTextBlock;
class UVerticalBox;

/**
 * 正式技能主界面基类（父类 C++ 只负责 BindWidget 与逻辑刷新，视觉布局完全在 WBP_SkillScreen 蓝图里编辑）。
 * 技能槽位标签栏由 DA_SkillSystemConfig::SlotCatalogs 数组动态生成，不硬编码槽位数量或具体按键名。
 * 对应正式蓝图：/Game/UI/Skill/WBP_SkillScreen
 */
UCLASS(Abstract)
class BASIC_TPS_API USkillScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(USkillProgressionSubsystem* InSubsystem);

	/** 动态生成的槽位标签卡蓝图类（在 WBP_SkillScreen 默认绑定 WBP_SkillSlotTab） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillUI")
	TSubclassOf<USkillSlotTabWidget> SkillSlotTabClass;

	/** 动态生成的技能卡片蓝图类（在 WBP_SkillScreen 默认绑定 WBP_SkillNodeCard） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillUI")
	TSubclassOf<USkillNodeCardWidget> SkillNodeCardClass;

	// ---- 顶部：技能点与总技能经验进度 ----

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> AvailablePointsText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TotalExpText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> ExpProgressBar;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> CloseButton;

	/** 底部说明（WBP 里的 FooterHintText） */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FooterHintText;

	// ---- 上部：动态技能槽位标签容器（根据配置表槽位数组自动生成 N 个 WBP_SkillSlotTab） ----

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UHorizontalBox> SlotTabsBox;

	// ---- 下半区左：当前选中槽位的多个可选技能列表 ----

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SelectedSlotHeaderText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> SkillListBox;

	// ---- 下半区右：选中技能详情与学习/装备操作 ----

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailSkillNameText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailTierText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailMetaText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailDescText;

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

	void EnsureMasteryRow();
	void RefreshMasteryRow();
	void RefreshHeader();
	void RefreshSlotTabs();
	void RefreshSkillList();
	void RefreshDetailPanel();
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
	void HandleDetailActionClicked();

	UFUNCTION()
	void HandleCloseClicked();

	UFUNCTION()
	void HandleMasteryClicked();

	/** 选中槽位标题下面的「精通 LvN  [+ 升级]」一行（代码生成，插在 SelectedSlotHeaderText 后面） */
	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> MasteryRow;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> MasteryText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> MasteryButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> MasteryButtonText;

	UPROPERTY(Transient)
	TObjectPtr<USkillProgressionSubsystem> Subsystem;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USkillSlotTabWidget>> SpawnedSlotTabs;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USkillNodeCardWidget>> SpawnedCards;

	int32 SelectedSlotIndex = 0;
	int32 SelectedSkillID = 0;
};
