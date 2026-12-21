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
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSkillNodeRuneEvent, int32, SkillID, FName, RuneID);

/**
 * 技能面板中的单个技能竖列：
 * 顶部「已装备」徽标 + 技能图标 + 技能名 Lv.X，向下连线依次为该技能的两个符文节点（点击查看 / 学习 / 切换）。
 * 布局与视觉在 WBP_SkillNodeCard 蓝图里编辑。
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

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EquippedBadgeText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> IconBorder;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> IconImage;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> IconFallbackText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SkillNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	// ---- 第 1 个符文节点 ----
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Line1;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> RuneHalo1;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Rune1Border;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Rune1Image;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Rune1FallbackText;

	// ---- 第 2 个符文节点 ----
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Line2;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> RuneHalo2;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Rune2Border;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Rune2Image;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Rune2FallbackText;

	UPROPERTY(BlueprintAssignable, Category = "SkillCard")
	FOnSkillNodeEvent OnCardSelected;

	UPROPERTY(BlueprintAssignable, Category = "SkillCard")
	FOnSkillNodeRuneEvent OnRuneClicked;

	/** InSelectedRuneID：面板里正在查看的符文（None = 查看技能本身） */
	void SetSkillState(const FSkillNodeViewState& InState, bool bInSelected, FName InSelectedRuneID = NAME_None);

	int32 GetSkillID() const { return CachedSkillID; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	/** 整张卡被 CardButton 覆盖，符文节点的点击要在隧道阶段先截获 */
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	void ApplyRuneNode(const FSkillRuneViewState* Rune, bool bPreviewed, UBorder* Line, UImage* RuneHalo, UBorder* RuneBorder, UImage* RuneImg, UTextBlock* RuneFallback);

	UFUNCTION()
	void HandleCardClicked();

	int32 CachedSkillID = 0;
	FName CachedRuneIDs[2];
};
