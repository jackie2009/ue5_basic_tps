#include "SkillPickWidget.h"

#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillSystemConfigDataAsset.h"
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
	const FLinearColor Muted(.48f, .59f, .60f, 1.f);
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
	const TArray<int32> Choices = Subsystem->GetPickChoices();
	for (int32 i = 0; i < Choices.Num() && i < OfferRow->GetChildrenCount(); ++i)
	{
		BuildCard(i, Choices[i]);
	}
	if (PickSubtitle)
	{
		PickSubtitle->SetText(FText::FromString(FString::Printf(
			TEXT("剩余 %d 次      ·      点击卡片或按对应数字键"), Subsystem->GetAvailableSkillPoints())));
	}
	Phase = EPhase::Enter;
	PhaseTime = 0.0f;
	PickedIndex = INDEX_NONE;
	for (int32 i = 0; i < Cards.Num(); ++i)
	{
		UpdateCardVisual(i);
	}
}

void USkillPickWidget::BuildCard(int32 Index, int32 SkillID)
{
	using namespace SkillPickStyle;
	UUserWidget* View = Cast<UUserWidget>(OfferRow->GetChildAt(Index));
	FSkillNodeViewState S;
	if (!View || !Subsystem->BuildSkillViewState(SkillID, S, true))
	{
		return;
	}

	FCard Card;
	Card.Root = View;
	Card.SkillID = SkillID;
	Card.bNewSkill = S.Level == 0;
	Card.NewLevel = S.ShownLevel;
	Card.Frame = Cast<UBorder>(View->GetWidgetFromName(TEXT("Highlight")));
	View->SetVisibility(ESlateVisibility::HitTestInvisible);

	auto SetText = [View](FName Field, const FString& Value)
	{
		UTextBlock* Label = Cast<UTextBlock>(View->GetWidgetFromName(Field));
		if (Label) Label->SetText(FText::FromString(Value));
		return Label;
	};
	SetText(TEXT("Category"), FString::Printf(TEXT("%s    /    %s"),
		*Subsystem->GetSlotKeyCapLabel(S.SlotIndex).ToString(), *Subsystem->GetSlotTitle(S.SlotIndex).ToString()));
	SetText(TEXT("SkillName"), S.DisplayName.ToString());
	SetText(TEXT("Description"), S.Description.ToString());

	UTexture2D* Glyph = S.Icon.LoadSynchronous();
	if (UImage* Image = Cast<UImage>(View->GetWidgetFromName(TEXT("Glyph"))))
	{
		Image->SetBrushFromTexture(Glyph, false);
		Image->SetVisibility(Glyph ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	SetText(TEXT("Fallback"), Glyph ? FString() : S.DisplayName.ToString().Left(1));
	SetText(TEXT("Requirement"), S.bMissingRequiredShield ? TEXT("需装备盾牌才能使用") : TEXT(""));
	Card.bBranchPick = Subsystem->IsBranchPick(SkillID);
	Card.Branch = S.Branch;
	const FString Rank = FString::Printf(TEXT("%s   %d / %d"),
		Card.bNewSkill ? TEXT("新技能") : (Card.bBranchPick ? TEXT("分支") : TEXT("升级")), S.ShownLevel, S.MaxLevel);
	Card.LevelTag = SetText(TEXT("Level"), Rank);
	if (Card.LevelTag)
	{
		Card.LevelTag->SetColorAndOpacity(FSlateColor(Card.bNewSkill ? PipNext : FrameHover));
	}

	const USkillSystemConfigDataAsset* Config = Subsystem->GetConfig();
	const FSkillUnlockEntry* Entry = Config ? Config->FindSkillEntry(SkillID) : nullptr;
	const bool bBranches = Entry && Entry->HasBranches();
	if (UWidget* Area = View->GetWidgetFromName(TEXT("BranchArea")))
	{
		Area->SetVisibility(bBranches ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (bBranches)
	{
		Card.BranchDesc = SetText(TEXT("BranchPreview"), FString());
		if (Card.BranchDesc) Card.BranchDesc->SetColorAndOpacity(FSlateColor(PipNext));
		for (int32 BranchIndex = 0; BranchIndex < 2; ++BranchIndex)
		{
			const FSkillBranchEntry& BE = Entry->Branches[BranchIndex];
			const bool bChosen = Card.Branch == BranchIndex + 1;
			const FString Prefix = FString::Printf(TEXT("Path%d"), BranchIndex);
			FBranchNode Node;
			Node.Name = BE.DisplayName.ToString();
			Node.Desc = (bChosen ? BE.DescLv2 : BE.DescLv1).ToString();
			Node.Root = View->GetWidgetFromName(FName(*Prefix));
			Node.Frame = Cast<UBorder>(View->GetWidgetFromName(FName(*(Prefix + TEXT("Line")))));
			Node.Mark = Cast<UTextBlock>(View->GetWidgetFromName(FName(*(Prefix + TEXT("Cross")))));
			SetText(FName(*(Prefix + TEXT("Name"))), Node.Name);
			const int32 BranchRank = bChosen ? FMath::Clamp(S.Level - USkillProgressionSubsystem::BranchUnlockLevel + 1, 0, 2) : 0;
			SetText(FName(*(Prefix + TEXT("Rank"))), FString::Printf(TEXT("%c    %d / 2"), BranchIndex ? TEXT('B') : TEXT('A'), BranchRank));
			Card.Nodes.Add(MoveTemp(Node));
		}
	}

	TArray<FString> Parts;
	Parts.Add(S.CooldownSeconds > 0.f ? FString::Printf(TEXT("冷却 %g 秒"), S.CooldownSeconds) : FString(TEXT("无冷却")));
	if (S.StaminaCost > 0) Parts.Add(FString::Printf(TEXT("体力 %d"), S.StaminaCost));
	if (S.RageCost > 0) Parts.Add(FString::Printf(TEXT("怒气 %d"), S.RageCost));
	SetText(TEXT("Meta"), FString::Join(Parts, TEXT("     ·     ")));
	SetText(TEXT("Pick"), Card.bBranchPick ? FString(TEXT("点击分支选择")) : FString::Printf(TEXT("%d    选择"), Index + 1));
	UpdateBranchVisual(Card);
	Cards.Add(MoveTemp(Card));
}

void USkillPickWidget::UpdateBranchVisual(FCard& Card)
{
	using namespace SkillPickStyle;
	if (Card.Nodes.Num() < 2)
	{
		return;
	}
	const bool bPicking = (Phase == EPhase::Picking || Phase == EPhase::Leave) && Card.PickedBranch > 0;
	for (int32 b = 0; b < Card.Nodes.Num(); ++b)
	{
		FBranchNode& N = Card.Nodes[b];
		const int32 BranchId = b + 1;
		float Opacity = 0.68f;
		float Scale = 1.0f;
		FLinearColor Color = FrameDim;
		bool bCross = false;
		if (Card.bBranchPick)
		{
			// 可选：两个都亮，悬停更亮；点中后被点的闪、另一条变暗打叉
			Opacity = 1.0f;
			Color = FMath::Lerp(PipNext, FrameHover, N.Hover);
			Scale = 1.0f + 0.06f * N.Hover;
			if (bPicking)
			{
				if (Card.PickedBranch == BranchId)
				{
					const float T = FMath::Clamp(PhaseTime / 0.35f, 0.0f, 1.0f);
					Color = FMath::Lerp(FrameFlash, FrameHover, T);
					Scale = 1.12f - 0.06f * T;
				}
				else
				{
					Opacity = 0.35f;
					Color = FrameDim;
					bCross = true;
				}
			}
		}
		else if (Card.Branch > 0)
		{
			// 已选分支：选中的那条亮（这次强化），另一条打叉
			const bool bMine = (Card.Branch == BranchId);
			Opacity = bMine ? 1.0f : 0.35f;
			Color = bMine ? PipNext : FrameDim;
			bCross = !bMine;
		}
		if (N.Root)
		{
			N.Root->SetRenderOpacity(Opacity);
			N.Root->SetRenderTransform(FWidgetTransform(FVector2D::ZeroVector, FVector2D(Scale, Scale), FVector2D::ZeroVector, 0.0f));
		}
		if (N.Frame)
		{
			N.Frame->SetBrushColor(Color);
		}
		if (N.Mark)
		{
			N.Mark->SetVisibility(bCross ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
	}

	if (Card.BranchDesc)
	{
		FString Text;
		if (Card.bBranchPick)
		{
			const int32 Show = bPicking ? Card.PickedBranch - 1 : Card.HoveredNode;
			Text = Card.Nodes.IsValidIndex(Show)
				? FString::Printf(TEXT("【%s】%s"), *Card.Nodes[Show].Name, *Card.Nodes[Show].Desc)
				: FString(TEXT("悬停预览效果，选定后本局无法更换分支。"));
		}
		else if (Card.Nodes.IsValidIndex(Card.Branch - 1))
		{
			const FBranchNode& N = Card.Nodes[Card.Branch - 1];
			Text = FString::Printf(TEXT("【%s · 强化】%s"), *N.Name, *N.Desc);
		}
		else
		{
			Text = FString::Printf(TEXT("达到 %d 级时选择分支"), USkillProgressionSubsystem::BranchUnlockLevel);
			Card.BranchDesc->SetColorAndOpacity(FSlateColor(Muted));
		}
		Card.BranchDesc->SetText(FText::FromString(Text));
	}
}

int32 USkillPickWidget::FindNodeAt(const FCard& Card, const FVector2D& ScreenPos) const
{
	for (int32 b = 0; b < Card.Nodes.Num(); ++b)
	{
		if (Card.Nodes[b].Root && Card.Nodes[b].Root->GetCachedGeometry().IsUnderLocation(ScreenPos))
		{
			return b;
		}
	}
	return INDEX_NONE;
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
		if (C.bBranchPick)
		{
			const int32 Node = (i == Hovered) ? FindNodeAt(C, CursorPos) : INDEX_NONE;
			C.HoveredNode = Node;
			for (int32 b = 0; b < C.Nodes.Num(); ++b)
			{
				C.Nodes[b].Hover = FMath::FInterpTo(C.Nodes[b].Hover, b == Node ? 1.0f : 0.0f, Dt, 16.0f);
			}
			UpdateBranchVisual(C);
		}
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

void USkillPickWidget::StartPick(int32 Index, int32 Branch)
{
	// 入场刚开始时不响应，防止误点
	const bool bReady = (Phase == EPhase::Idle) || (Phase == EPhase::Enter && PhaseTime >= 0.3f);
	if (!bReady || !Cards.IsValidIndex(Index))
	{
		return;
	}
	FCard& C = Cards[Index];
	// 选分支的框只能点分支节点
	if (C.bBranchPick != (Branch > 0))
	{
		return;
	}
	PickedIndex = Index;
	C.PickedBranch = Branch;
	Phase = EPhase::Picking;
	PhaseTime = 0.0f;
	if (C.LevelTag)
	{
		FString Tag = C.bNewSkill ? FString(TEXT("已掌握！")) : FString::Printf(TEXT("升至 Lv%d！"), C.NewLevel);
		if (C.Nodes.IsValidIndex(Branch - 1))
		{
			Tag = FString::Printf(TEXT("分支：%s！"), *C.Nodes[Branch - 1].Name);
		}
		C.LevelTag->SetText(FText::FromString(Tag));
		C.LevelTag->SetColorAndOpacity(FSlateColor(SkillPickStyle::FrameFlash));
	}
	UpdateBranchVisual(C);
}

void USkillPickWidget::FinishPick()
{
	if (Subsystem && Cards.IsValidIndex(PickedIndex))
	{
		Subsystem->PickSkill(Cards[PickedIndex].SkillID, Cards[PickedIndex].PickedBranch);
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
		const FVector2D Pos = InMouseEvent.GetScreenSpacePosition();
		const int32 Index = FindCardAt(Pos);
		if (Cards.IsValidIndex(Index) && Cards[Index].bBranchPick)
		{
			const int32 Node = FindNodeAt(Cards[Index], Pos);
			if (Node != INDEX_NONE)
			{
				StartPick(Index, Node + 1);
			}
		}
		else
		{
			StartPick(Index);
		}
	}
	return FReply::Handled();
}
