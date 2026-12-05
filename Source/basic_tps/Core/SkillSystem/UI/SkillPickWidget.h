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

	struct FCard
	{
		int32 SkillID = 0;
		bool bNewSkill = true;
		int32 NewLevel = 1;
		UWidget* Root = nullptr;
		UBorder* Frame = nullptr;
		UTextBlock* LevelTag = nullptr;
		float Hover = 0.0f;
	};

	void BuildLayout();
	void RebuildCards();
	void BuildCard(int32 Index, int32 SkillID);
	void UpdateCardVisual(int32 Index);
	void StartPick(int32 Index);
	void FinishPick();
	int32 FindCardAt(const FVector2D& ScreenPos) const;
	UTextBlock* MakeText(const FString& Str, int32 Size, const FLinearColor& Color, bool bBold = false) const;
	UBorder* MakeRounded(const FLinearColor& Color, float Radius, const FMargin& Padding) const;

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
};
