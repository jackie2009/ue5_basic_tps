#include "SkillRuneCardWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"

namespace SkillRuneCardStyle
{
	const FLinearColor Gold(1.f, 0.80f, 0.40f);
	const FLinearColor Silver(0.74f, 0.84f, 0.88f);
	const FLinearColor Muted(0.46f, 0.57f, 0.62f);
	const FLinearColor Line(0.46f, 0.58f, 0.64f, 0.90f);
}

void USkillRuneCardWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (SelectButton)
	{
		SelectButton->OnClicked.AddUniqueDynamic(this, &USkillRuneCardWidget::HandleSelectClicked);
	}
}

void USkillRuneCardWidget::NativeDestruct()
{
	if (SelectButton)
	{
		SelectButton->OnClicked.RemoveDynamic(this, &USkillRuneCardWidget::HandleSelectClicked);
	}
	Super::NativeDestruct();
}

void USkillRuneCardWidget::HandleSelectClicked()
{
	OnRuneSelected.Broadcast(CachedRuneID);
}

void USkillRuneCardWidget::SetRuneState(const FSkillRuneViewState& InState, bool bInPreviewSelected, int32 Index, int32 Count, int32 ActiveIndex)
{
	using namespace SkillRuneCardStyle;
	CachedRuneID = InState.RuneID;
	const bool bActive = InState.bIsActive;
	const bool bAvailable = InState.bIsLearned || InState.bCanLearn;

	// 每格左右各有半段横线。按半格编号，主干位于 Count，符文中心位于 2 * Index + 1。
	const int32 ActiveCenter = 2 * ActiveIndex + 1;
	const auto ArmColor = [Count, ActiveIndex, ActiveCenter](int32 Segment)
	{
		const bool bOnPath = ActiveIndex != INDEX_NONE && Segment >= FMath::Min(Count, ActiveCenter)
			&& Segment < FMath::Max(Count, ActiveCenter);
		return bOnPath ? Gold : Line;
	};
	LeftArm->SetVisibility(Index > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	RightArm->SetVisibility(Index + 1 < Count ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	LeftArm->SetBrushColor(ArmColor(2 * Index));
	RightArm->SetBrushColor(ArmColor(2 * Index + 1));
	Stem->SetBrushColor(bActive ? Gold : Line);

	const FLinearColor Tint = bActive ? Gold : (bInPreviewSelected ? FLinearColor::White : (bAvailable ? Silver : Muted));
	CardBorder->SetBrushColor(Tint);
	RuneHalo->SetVisibility(bActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	RuneMark->SetVisibility(bInPreviewSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	RuneMark->SetColorAndOpacity(bActive ? Gold : Silver);

	const FText Label = InState.DisplayName.IsEmpty() ? FText::FromName(InState.RuneID) : InState.DisplayName;
	RuneNameText->SetText(Label);
	RuneNameText->SetColorAndOpacity(FSlateColor(Tint));

	UTexture2D* Icon = InState.Icon.IsNull() ? nullptr : InState.Icon.LoadSynchronous();
	RuneImage->SetVisibility(Icon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	RuneGlyphText->SetVisibility(Icon ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	if (Icon)
	{
		RuneImage->SetBrushFromTexture(Icon, false);
		RuneImage->SetColorAndOpacity(bActive || bInPreviewSelected ? FLinearColor::White : (bAvailable ? Silver : Muted));
	}
	else
	{
		RuneGlyphText->SetText(FText::FromString(Label.ToString().Left(1)));
		RuneGlyphText->SetColorAndOpacity(FSlateColor(Tint));
	}

	FString Status;
	if (bActive) Status = TEXT("激活中");
	else if (InState.bIsLearned) Status = TEXT("已学习 · 点击切换");
	else if (InState.bCanLearn) Status = TEXT("可学习 · 1 点");
	else if (InState.bMeetsSkillLevel) Status = TEXT("可学习 · 缺少技能点");
	else Status = FString::Printf(TEXT("技能 %d 级可学"), InState.UnlockLevel);
	FString Tip = FString::Printf(TEXT("%s（%s）"), *Label.ToString(), *Status);
	if (!InState.Description.IsEmpty())
	{
		Tip += TEXT("\n") + InState.Description.ToString();
	}
	SelectButton->SetToolTipText(FText::FromString(Tip));
}
