#include "SkillPickWidget.h"

#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillSystemTypes.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"

namespace SkillPickStyle
{
	const FLinearColor FrameDim(.19f, .29f, .30f, 1.f);
	const FLinearColor FrameHover(.94f, .74f, .39f, 1.f);
	const FLinearColor FrameFlash(1.f, .94f, .77f, 1.f);
	const FLinearColor PipNext(.336f, .822f, .79f, 1.f);

	constexpr float EnterStagger = 0.09f;   // 每张框依次晚多少秒切入
	constexpr float EnterDuration = 0.40f;
	constexpr float EnterOffset = 46.0f;   // 从下方多远切入
	constexpr float PickDuration = 0.50f;
	constexpr float LeaveDuration = 0.25f;
	constexpr float PauseLeadTime = 0.1f;   // 入场动画还剩这么久时暂停游戏（之前游戏照常跑，不会突然卡住）

	static float EaseOutCubic(float T)
	{
		return 1.0f - FMath::Pow(1.0f - T, 3.0f);
	}

	static float EaseOutBack(float T)
	{
		constexpr float C1 = 1.70158f;
		constexpr float C3 = C1 + 1.0f;
		const float X = T - 1.0f;
		return 1.0f + C3 * X * X * X + C1 * X * X;
	}
}

void USkillPickWidget::Setup(USkillProgressionSubsystem* InSubsystem)
{
	Subsystem = InSubsystem;
}

void USkillPickWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Visible);
	OpenTime = 0.0f;
	RebuildCards();
}

void USkillPickWidget::RebuildCards()
{
	if (!OfferRow || !Subsystem)
	{
		return;
	}
	for (UWidget* Child : OfferRow->GetAllChildren()) Child->SetVisibility(ESlateVisibility::Collapsed);
	Cards.Reset();
	const TArray<FSkillPickCardView> Views = Subsystem->BuildPickCardViews();
	for (int32 i = 0; i < Views.Num() && i < OfferRow->GetChildrenCount(); ++i)
	{
		BuildCard(i, Views[i]);
	}
	if (PickSubtitle)
	{
		PickSubtitle->SetText(FText::FromString(FString::Printf(
			TEXT("剩余 %d 次      ·      点击卡片或按对应数字键"), Subsystem->GetPendingPickCount())));
	}
	Phase = EPhase::Enter;
	PhaseTime = 0.0f;
	PickedIndex = INDEX_NONE;
	for (int32 i = 0; i < Cards.Num(); ++i)
	{
		UpdateCardVisual(i);
	}
}

void USkillPickWidget::BuildCard(int32 Index, const FSkillPickCardView& V)
{
	using namespace SkillPickStyle;
	UUserWidget* View = Cast<UUserWidget>(OfferRow->GetChildAt(Index));
	if (!View)
	{
		return;
	}

	FCard Card;
	Card.Root = View;
	Card.PickedTag = V.PickedTag;
	Card.Frame = Cast<UBorder>(View->GetWidgetFromName(TEXT("Highlight")));
	View->SetVisibility(ESlateVisibility::HitTestInvisible);

	auto SetText = [View](FName Field, const FText& Value)
	{
		UTextBlock* Label = Cast<UTextBlock>(View->GetWidgetFromName(Field));
		if (Label) Label->SetText(Value);
		return Label;
	};
	SetText(TEXT("Category"), V.Category);
	SetText(TEXT("SkillName"), V.Title);
	SetText(TEXT("Description"), V.Description);

	UTexture2D* Glyph = V.Icon.LoadSynchronous();
	if (UImage* Image = Cast<UImage>(View->GetWidgetFromName(TEXT("Glyph"))))
	{
		Image->SetBrushFromTexture(Glyph, false);
		Image->SetVisibility(Glyph ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	SetText(TEXT("Fallback"), Glyph ? FText::GetEmpty() : V.Fallback);
	SetText(TEXT("Requirement"), V.Requirement);
	Card.LevelTag = SetText(TEXT("Level"), V.Tag);
	if (Card.LevelTag)
	{
		Card.LevelTag->SetColorAndOpacity(FSlateColor(V.bUpgrade ? FrameHover : PipNext));
	}
	if (UWidget* Area = View->GetWidgetFromName(TEXT("BranchArea")))
	{
		Area->SetVisibility(ESlateVisibility::Collapsed);
	}
	SetText(TEXT("Meta"), V.Meta);
	SetText(TEXT("Pick"), FText::FromString(FString::Printf(TEXT("%d    选择"), Index + 1)));
	Cards.Add(MoveTemp(Card));
}

void USkillPickWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	using namespace SkillPickStyle;
	const float Dt = FMath::Clamp(InDeltaTime, 0.0f, 0.05f);
	PhaseTime += Dt;
	OpenTime += Dt;

	if (!bPauseRequested && Subsystem
		&& (Phase != EPhase::Enter || PhaseTime >= EnterStagger * FMath::Max(0, Cards.Num() - 1) + EnterDuration - PauseLeadTime))
	{
		bPauseRequested = true;
		Subsystem->RequestPickPause();
	}

	// 背景与标题：打开时淡入、标题下落；全部选完时淡出
	const float Fade = (Phase == EPhase::Leave)
		? 1.0f - FMath::Clamp(PhaseTime / LeaveDuration, 0.0f, 1.0f)
		: FMath::Clamp(OpenTime / 0.2f, 0.0f, 1.0f);
	if (PickBackdrop)
	{
		PickBackdrop->SetRenderOpacity(Fade);
	}
	if (PickHeader)
	{
		PickHeader->SetRenderOpacity(Fade);
		PickHeader->SetRenderTranslation(FVector2D(0.0f, -24.0f * (1.0f - EaseOutCubic(FMath::Clamp(OpenTime / 0.3f, 0.0f, 1.0f)))));
	}

	const bool bCanHover = (Phase == EPhase::Enter || Phase == EPhase::Idle) && FSlateApplication::IsInitialized();
	const FVector2D CursorPos = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCursorPos() : FVector2D::ZeroVector;
	const int32 Hovered = bCanHover ? FindCardAt(CursorPos) : INDEX_NONE;
	for (int32 i = 0; i < Cards.Num(); ++i)
	{
		FCard& C = Cards[i];
		C.Hover = FMath::FInterpTo(C.Hover, i == Hovered ? 1.0f : 0.0f, Dt, 14.0f);
		UpdateCardVisual(i);
	}

	if (Phase == EPhase::Enter && PhaseTime >= EnterStagger * FMath::Max(0, Cards.Num() - 1) + EnterDuration)
	{
		Phase = EPhase::Idle;
	}
	else if (Phase == EPhase::Picking && PhaseTime >= PickDuration)
	{
		FinishPick();
	}
	else if (Phase == EPhase::Leave && PhaseTime >= LeaveDuration && Subsystem)
	{
		Subsystem->ClosePickScreen();  // 会把本控件移出视口，后面不再访问成员
	}
}

void USkillPickWidget::UpdateCardVisual(int32 Index)
{
	using namespace SkillPickStyle;
	FCard& C = Cards[Index];
	if (!C.Root)
	{
		return;
	}

	// 入场：依次从下方切入，带一点回弹；悬停上浮放大
	const float EnterT = (Phase == EPhase::Enter)
		? FMath::Clamp((PhaseTime - Index * EnterStagger) / EnterDuration, 0.0f, 1.0f) : 1.0f;
	const float E = EaseOutBack(EnterT);
	float OffsetY = (1.0f - E) * EnterOffset - 14.0f * C.Hover;
	float Scale = (0.97f + 0.03f * E) * (1.0f + 0.022f * C.Hover);
	float Opacity = FMath::Clamp(EnterT * 1.8f, 0.0f, 1.0f);
	FLinearColor FrameColor = FMath::Lerp(FrameDim, FrameHover, C.Hover);

	if (Phase == EPhase::Picking || Phase == EPhase::Leave)
	{
		const float T = (Phase == EPhase::Picking) ? PhaseTime : PickDuration + PhaseTime;
		if (Index == PickedIndex)
		{
			// 选中：先放大闪光，再回落；离场时上移淡出
			const float Up = FMath::Clamp(T / 0.12f, 0.0f, 1.0f);
			const float Down = EaseOutCubic(FMath::Clamp((T - 0.12f) / 0.30f, 0.0f, 1.0f));
			Scale = 1.02f + 0.044f * Up - 0.038f * Down;
			FrameColor = FMath::Lerp(FrameHover, FrameFlash, 1.0f - FMath::Clamp((T - 0.05f) / 0.35f, 0.0f, 1.0f));
			OffsetY = -14.0f;
			Opacity = 1.0f;
			if (Phase == EPhase::Leave)
			{
				const float L = EaseOutCubic(FMath::Clamp(PhaseTime / LeaveDuration, 0.0f, 1.0f));
				OffsetY -= 50.0f * L;
				Opacity = 1.0f - L;
			}
		}
		else
		{
			// 没选中的：下沉淡出
			const float Q = FMath::Clamp(T / 0.28f, 0.0f, 1.0f);
			OffsetY = 62.0f * Q * Q;
			Opacity = 1.0f - Q;
			Scale = 1.0f - 0.06f * Q;
		}
	}

	C.Root->SetRenderTransform(FWidgetTransform(FVector2D(0.0f, OffsetY), FVector2D(Scale, Scale), FVector2D::ZeroVector, 0.0f));
	C.Root->SetRenderOpacity(Opacity);
	if (C.Frame)
	{
		C.Frame->SetBrushColor(FrameColor);
	}
}

void USkillPickWidget::StartPick(int32 Index)
{
	// 入场刚开始时不响应，防止误点
	const bool bReady = (Phase == EPhase::Idle) || (Phase == EPhase::Enter && PhaseTime >= 0.3f);
	if (!bReady || !Cards.IsValidIndex(Index))
	{
		return;
	}
	FCard& C = Cards[Index];
	PickedIndex = Index;
	Phase = EPhase::Picking;
	PhaseTime = 0.0f;
	if (C.LevelTag && !C.PickedTag.IsEmpty())
	{
		C.LevelTag->SetText(C.PickedTag);
		C.LevelTag->SetColorAndOpacity(FSlateColor(SkillPickStyle::FrameFlash));
	}
}

void USkillPickWidget::FinishPick()
{
	if (Subsystem && Cards.IsValidIndex(PickedIndex))
	{
		Subsystem->PickChoice(PickedIndex);
	}
	if (Subsystem && Subsystem->HasPendingPick())
	{
		RebuildCards();  // 还有次数：换一组重新切入
	}
	else
	{
		Phase = EPhase::Leave;
		PhaseTime = 0.0f;
	}
}

void USkillPickWidget::RequestPick(int32 ChoiceIndex)
{
	StartPick(ChoiceIndex);
}

int32 USkillPickWidget::FindCardAt(const FVector2D& ScreenPos) const
{
	for (int32 i = 0; i < Cards.Num(); ++i)
	{
		if (Cards[i].Root && Cards[i].Root->GetCachedGeometry().IsUnderLocation(ScreenPos))
		{
			return i;
		}
	}
	return INDEX_NONE;
}

FReply USkillPickWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		StartPick(FindCardAt(InMouseEvent.GetScreenSpacePosition()));
	}
	return FReply::Handled();
}
