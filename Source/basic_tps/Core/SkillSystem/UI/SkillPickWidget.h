#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SkillPickWidget.generated.h"

class UBorder;
class UHorizontalBox;
class UOverlay;
class UTextBlock;
class UVerticalBox;
class UWidget;
class USkillProgressionSubsystem;

/**
 * 升级三选一：横排 3 个技能框。
 * 入场依次从下方切入（带回弹），悬停上浮放大、边框变亮，选中放大闪光、其余下沉淡出，
 * 还有次数就换一组再切入，选完整体淡出。界面全部代码搭建，动画在 NativeTick 里插值（游戏暂停时照常播放）。
 * 配了分支的技能，框下半部分画一棵小树（两个分支节点）：平时是暗的；升 Lv4 的那张框两个节点亮起，
 * 直接点节点就是选择（这张框不响应点框和数字键）；Lv5 的框里已选分支显示“强化”。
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
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	enum class EPhase : uint8 { Enter, Idle, Picking, Leave };

	struct FBranchNode
	{
		UWidget* Root = nullptr;
		UBorder* Frame = nullptr;
		UTextBlock* Mark = nullptr;   // 没选的那条分支打叉
		FString Name;
		FString Desc;                 // 这次选中后生效的那一级描述
		float Hover = 0.0f;
	};

	struct FCard
	{
		int32 SkillID = 0;
		bool bNewSkill = true;
		int32 NewLevel = 1;
		bool bBranchPick = false;     // 这次要在两个分支里选一个
		int32 Branch = 0;             // 已选分支（Lv5 的框）
		int32 PickedBranch = 0;       // 这次点中的分支节点
		int32 HoveredNode = INDEX_NONE;
		UWidget* Root = nullptr;
		UBorder* Frame = nullptr;
		UTextBlock* LevelTag = nullptr;
		UTextBlock* BranchDesc = nullptr;
		TArray<FBranchNode> Nodes;
		float Hover = 0.0f;
	};

	void BuildLayout();
	void RebuildCards();
	void BuildCard(int32 Index, int32 SkillID);
	void UpdateCardVisual(int32 Index);
	void StartPick(int32 Index, int32 Branch = 0);
	void BuildBranchTree(FCard& Card, class UVerticalBox* VB, const struct FSkillUnlockEntry& Entry, int32 CurrentLevel);
	void UpdateBranchVisual(FCard& Card);
	int32 FindNodeAt(const FCard& Card, const FVector2D& ScreenPos) const;
	void FinishPick();
	int32 FindCardAt(const FVector2D& ScreenPos) const;
	UTextBlock* MakeText(const FString& Str, int32 Size, const FLinearColor& Color, bool bBold = false) const;
	UBorder* MakeRounded(const FLinearColor& Color, float Radius, const FMargin& InPadding) const;

	UPROPERTY(Transient)
	TObjectPtr<USkillProgressionSubsystem> Subsystem;

	UPROPERTY(Transient)
	TObjectPtr<UOverlay> RootOverlay;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Backdrop;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> Header;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SubtitleText;

	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> CardRow;

	TArray<FCard> Cards;
	EPhase Phase = EPhase::Enter;
	float PhaseTime = 0.0f;
	float OpenTime = 0.0f;
	int32 PickedIndex = INDEX_NONE;
	bool bPauseRequested = false;
};
