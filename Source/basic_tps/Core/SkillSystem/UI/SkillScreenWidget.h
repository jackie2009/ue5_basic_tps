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
class UWidgetSwitcher;

/**
 * 暗黑3 式技能主界面（布局与样式在 WBP_SkillScreen 蓝图里编辑，C++ 仅做 BindWidget 与逻辑驱动）：
 * - Page 0（总览页）：鼠标技能（左键 + 右键）与动作技能（Q / E / R）分两行大卡展示 + 底部首饰战纹栏；
 * - Page 1（选技与符文页）：顶部左右切换槽位 → 横向大图标技能条 → 通栏技能说明 → 横向符文条 → 通栏符文说明 → 确认/取消。
 * 对应正式蓝图：/Game/UI/Skill/WBP_SkillScreen
 */
UCLASS(Abstract)
class BASIC_TPS_API USkillScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	static constexpr int32 FixedNormalAttackTabIndex = -1;

	void Setup(USkillProgressionSubsystem* InSubsystem);

	/** 总览页槽位大卡蓝图类（WBP_SkillSlotTab） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillUI")
	TSubclassOf<USkillSlotTabWidget> SkillSlotTabClass;

	/** 选技页横向技能卡蓝图类（WBP_SkillNodeCard） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillUI")
	TSubclassOf<USkillNodeCardWidget> SkillNodeCardClass;

	/** 选技页横向符文卡蓝图类（WBP_SkillRuneCard） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillUI")
	TSubclassOf<USkillRuneCardWidget> SkillRuneCardClass;

	// ---- 顶部公共栏：角色等级与经验进度 ----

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

	// ---- 双视图切换器（0 = 技能总览，1 = 槽位选技与符文） ----

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidgetSwitcher> ViewSwitcher;

	// ---- Page 0：暗黑3 技能总览页 ----

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> MouseSlotsBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> ActionSlotsBox;

	/** 兼容旧蓝图：若无 MouseSlotsBox/ActionSlotsBox 时回退到此容器 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> SlotTabsBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> JewelryRunesSummaryText;

	// ---- Page 1：暗黑3 槽位选技与符文页 ----

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> BackButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> PrevSlotButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SelectedSlotHeaderText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> NextSlotButton;

	/** 横向技能大图标条（优先使用，缺失时回退到 SkillListBox） */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> SkillStripBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> SkillListBox;

	// ---- 选中技能通栏说明 ----

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> DetailIcon;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailSkillNameText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailTierText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailMetaText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailDescText;

	// ---- 横向符文条 + 通栏符文说明 ----

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RuneSectionHeaderText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> RuneStripBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> RuneListBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RuneDetailNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RuneDetailDescText;

	// ---- 底部确认 / 取消操作 ----

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailCostText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailHintText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> DetailActionButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailActionButtonText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> CancelPickerButton;

	UFUNCTION(BlueprintCallable, Category = "SkillUI")
	void OpenSlotPicker(int32 NewSlotIndex);

	UFUNCTION(BlueprintCallable, Category = "SkillUI")
	void ReturnToOverview();

	UFUNCTION(BlueprintPure, Category = "SkillUI")
	bool IsInPickerView() const { return bInPickerView; }

	UFUNCTION(BlueprintCallable, Category = "SkillUI")
	void RefreshAll();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void RefreshHeader();
	void RefreshOverviewPage();
	void RefreshPickerPage();
	void RefreshSkillStrip();
	void RefreshDetailPanel();
	void RefreshRuneStrip(int32 SkillID);
	void RefreshRuneDetail(const TArray<FSkillRuneViewState>& RuneStates);
	FString SlotDisplayLabel(int32 SlotIndex) const;
	TSoftObjectPtr<UTexture2D> GetNormalAttackIcon() const;

	UFUNCTION()
	void HandleProgressionChanged();

	UFUNCTION()
	void HandleOverviewSlotClicked(int32 SlotIndex);

	UFUNCTION()
	void HandleBackClicked();

	UFUNCTION()
	void HandlePrevSlotClicked();

	UFUNCTION()
	void HandleNextSlotClicked();

	UFUNCTION()
	void HandleSkillCardSelected(int32 SkillID);

	UFUNCTION()
	void HandleRuneSelected(FName RuneID);

	UFUNCTION()
	void HandleAcceptClicked();

	UFUNCTION()
	void HandleCloseClicked();

	UPROPERTY(Transient)
	TObjectPtr<USkillProgressionSubsystem> Subsystem;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USkillSlotTabWidget>> SpawnedOverviewCards;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USkillNodeCardWidget>> SpawnedSkillCards;

	UPROPERTY(Transient)
	TArray<TObjectPtr<USkillRuneCardWidget>> SpawnedRuneCards;

	bool bInPickerView = false;
	int32 SelectedSlotIndex = 0;
	int32 PreviewSkillID = 0;
	FName PreviewRuneID = NAME_None;
	bool bHasExplicitPreviewRune = false;
};
