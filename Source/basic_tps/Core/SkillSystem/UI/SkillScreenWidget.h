#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "basic_tps/Core/SkillSystem/SkillSystemTypes.h"
#include "SkillScreenWidget.generated.h"

class UBorder;
class UButton;
class UHorizontalBox;
class USkillNodeCardWidget;
class USkillProgressionSubsystem;
class USkillSlotTabWidget;
class UTextBlock;
class UWidget;

/**
 * 暗黑2 式技能面板（布局与样式完全在 WBP_SkillScreen 蓝图内编辑，C++ 只做 BindWidget 与数据驱动）：
 * - 顶栏：可用技能点 / 「技能」标题 / 关闭按钮
 * - 分页栏：右键 重击 | Q 突袭 | E 律令 | R 终极
 * - 左侧主区：符文行标签列 + 当前分页的各技能竖列（WBP_SkillNodeCard）
 * - 右侧详情栏：选中技能时显示技能名 Lv.X、消耗/冷却、描述、每级加成、角色等级要求、升级/学习与装备按钮；
 *   点击技能下方的符文节点时改为显示符文说明、技能等级要求与「学习 / 激活」按钮
 */
UCLASS(Abstract)
class BASIC_TPS_API USkillScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(USkillProgressionSubsystem* InSubsystem);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillUI")
	TSubclassOf<USkillSlotTabWidget> SkillSlotTabClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillUI")
	TSubclassOf<USkillNodeCardWidget> SkillNodeCardClass;

	// ---- 顶栏 ----
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> AvailablePointsText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> CloseButton;

	// ---- 槽位分页栏 ----
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UHorizontalBox> SlotTabsBox;

	// ---- 左侧技能列容器 ----
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UHorizontalBox> SkillStripBox;

	// ---- 右侧详情栏 ----
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailSkillNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DetailMetaText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DetailShieldWarningText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailDescText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DetailLevelBonusText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailUnlockLevelText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> DetailActionButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailActionButtonText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> EquipSkillButton;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EquipSkillButtonText;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void RefreshAll();
	void RefreshTopBar();
	void RefreshTabs();
	void RefreshSkillColumns();
	void RefreshDetailPanel();
	void RefreshRuneDetail(const FSkillNodeViewState& State, const FSkillRuneViewState& Rune);

	UFUNCTION()
	void HandleProgressionChanged();

	UFUNCTION()
	void HandleTabClicked(int32 SlotIndex);

	UFUNCTION()
	void HandleSkillSelected(int32 SkillID);

	UFUNCTION()
	void HandleRuneClicked(int32 SkillID, FName RuneID);

	UFUNCTION()
	void HandleActionClicked();

	UFUNCTION()
	void HandleEquipClicked();

	UFUNCTION()
	void HandleCloseClicked();

	UPROPERTY(Transient)
	TObjectPtr<USkillProgressionSubsystem> Subsystem;

	int32 SelectedSlotIndex = 0;
	int32 SelectedSkillID = 0;
	/** 正在查看的符文（None = 查看技能本身） */
	FName SelectedRuneID;
};
