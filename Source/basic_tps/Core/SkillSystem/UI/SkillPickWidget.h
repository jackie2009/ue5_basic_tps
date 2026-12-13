#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SkillPickWidget.generated.h"

class UBorder;
class UHorizontalBox;
class UTextBlock;
class UVerticalBox;
class UWidget;
class USkillProgressionSubsystem;

/**
 * 战纹三选一：横排 3 个框。
 * 入场依次从下方切入（带回弹），悬停上浮放大、边框变亮，选中放大闪光、其余下沉淡出，
 * 还有次数就换一组再切入，选完整体淡出。页面和卡片分别由 WBP_SkillPick、WBP_SkillPickChoice 排版，动画在 NativeTick 里插值（游戏暂停时照常播放）。
 * 框里显示什么由子系统的 BuildPickCardViews 决定，这里只管排版和动画。
 */
UCLASS()
class BASIC_TPS_API USkillPickWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(USkillProgressionSubsystem* InSubsystem);

	/** 键盘 1 / 2 / 3 选择（动画进行中忽略） */
	void RequestPick(int32 ChoiceIndex);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	enum class EPhase : uint8 { Enter, Idle, Picking, Leave };

	struct FCard
	{
		UWidget* Root = nullptr;
		UBorder* Frame = nullptr;
		UTextBlock* LevelTag = nullptr;
		FText PickedTag;
		float Hover = 0.0f;
	};

	void RebuildCards();
	void BuildCard(int32 Index, const struct FSkillPickCardView& View);
	void UpdateCardVisual(int32 Index);
	void StartPick(int32 Index);
	void FinishPick();
	int32 FindCardAt(const FVector2D& ScreenPos) const;

	UPROPERTY(Transient)
	TObjectPtr<USkillProgressionSubsystem> Subsystem;

	// 复用蓝图中的卡片控件，只更新数据与状态。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> PickBackdrop;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> PickHeader;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> PickSubtitle;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UHorizontalBox> OfferRow;

	TArray<FCard> Cards;
	EPhase Phase = EPhase::Enter;
	float PhaseTime = 0.0f;
	float OpenTime = 0.0f;
	int32 PickedIndex = INDEX_NONE;
	bool bPauseRequested = false;
};
