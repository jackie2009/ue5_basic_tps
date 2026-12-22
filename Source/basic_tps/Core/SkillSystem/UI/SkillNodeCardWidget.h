#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "basic_tps/Core/SkillSystem/SkillSystemTypes.h"
#include "SkillNodeCardWidget.generated.h"

class UBorder;
class UButton;
class UHorizontalBox;
class UImage;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSkillNodeEvent, int32, SkillID);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSkillNodeRuneEvent, int32, SkillID, FName, RuneID);

/**
 * 技能面板中的单个技能竖列：
 * 顶部展示装备状态和技能信息，下面按配置顺序横排符文分支。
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

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidget> RuneTree;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UHorizontalBox> RuneRow;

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

private:
	UFUNCTION()
	void HandleCardClicked();

	UFUNCTION()
	void HandleRuneClicked(FName RuneID);

	int32 CachedSkillID = 0;
};
