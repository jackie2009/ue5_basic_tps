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
 * 暗黑2 式技能面板中的单个技能竖列：
 * 顶部「已装备」徽标 + 技能图标 + 技能名 Lv.X，向下连线依次为 技能3级 / 技能6级 自动激活符文。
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

	// ---- 技能 3 级符文节点 ----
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

	// ---- 技能 6 级符文节点 ----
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

	void SetSkillState(const FSkillNodeViewState& InState, bool bInSelected);

	int32 GetSkillID() const { return CachedSkillID; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	void ApplyRuneNode(const FSkillRuneViewState* Rune, UBorder* Line, UImage* RuneHalo, UBorder* RuneBorder, UImage* RuneImg, UTextBlock* RuneFallback);

	UFUNCTION()
	void HandleCardClicked();

	int32 CachedSkillID = 0;
};
