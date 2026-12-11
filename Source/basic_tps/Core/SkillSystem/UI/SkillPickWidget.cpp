#include "SkillPickWidget.h"

#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillSystemConfigDataAsset.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"

namespace SkillPickStyle
{
	// UMG 颜色是线性空间：深色要填得很小才显示成深棕
	const FLinearColor FrameDim(0.20f, 0.13f, 0.05f, 1.0f);
	const FLinearColor FrameHover(1.0f, 0.66f, 0.18f, 1.0f);
	const FLinearColor FrameFlash(1.0f, 0.95f, 0.80f, 1.0f);
	const FLinearColor InnerFill(0.010f, 0.008f, 0.006f, 0.96f);
	const FLinearColor IconFill(0.035f, 0.026f, 0.016f, 1.0f);
	const FLinearColor Gold(1.0f, 0.66f, 0.20f, 1.0f);
	const FLinearColor Parchment(0.80f, 0.72f, 0.55f, 1.0f);
	const FLinearColor Muted(0.35f, 0.30f, 0.22f, 1.0f);
	const FLinearColor NewGreen(0.35f, 0.90f, 0.35f, 1.0f);
	const FLinearColor UpOrange(1.0f, 0.45f, 0.08f, 1.0f);
	const FLinearColor WarnRed(1.0f, 0.18f, 0.14f, 1.0f);
	const FLinearColor PipOn(1.0f, 0.60f, 0.15f, 1.0f);
	const FLinearColor PipNext(0.30f, 1.0f, 0.30f, 1.0f);
	const FLinearColor PipOff(0.05f, 0.04f, 0.03f, 1.0f);
	const FLinearColor NodeFill(0.018f, 0.014f, 0.009f, 1.0f);
	const FLinearColor BranchBlue(0.45f, 0.75f, 1.0f, 1.0f);

	constexpr float CardWidth = 330.0f;
	constexpr float CardHeight = 640.0f;
	constexpr float NodeWidth = 132.0f;
	constexpr float NodeHeight = 50.0f;
	constexpr float CardGap = 30.0f;
	constexpr float BackdropOpacity = 0.72f;
	constexpr float EnterStagger = 0.09f;   // 每张框依次晚多少秒切入
	constexpr float EnterDuration = 0.40f;
	constexpr float EnterOffset = 260.0f;   // 从下方多远切入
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

TSharedRef<SWidget> USkillPickWidget::RebuildWidget()
{
	if (WidgetTree && !RootOverlay)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void USkillPickWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Visible);
	OpenTime = 0.0f;
	RebuildCards();
}

UTextBlock* USkillPickWidget::MakeText(const FString& Str, int32 Size, const FLinearColor& Color, bool bBold) const
{
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Text->SetText(FText::FromString(Str));
	Text->SetFont(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size));
	Text->SetColorAndOpacity(FSlateColor(Color));
	Text->SetJustification(ETextJustify::Center);
	return Text;
}

UBorder* USkillPickWidget::MakeRounded(const FLinearColor& Color, float Radius, const FMargin& InPadding) const
{
	UBorder* Border = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Brush.OutlineSettings.Width = 0.0f;
	Border->SetBrush(Brush);
	Border->SetBrushColor(Color);
	Border->SetPadding(InPadding);
	return Border;
}

void USkillPickWidget::BuildLayout()
{
	RootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("SkillPick_Root"));
	WidgetTree->RootWidget = RootOverlay;

	Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SkillPick_Backdrop"));
	Backdrop->SetBrushColor(FLinearColor::Black);
	Backdrop->SetRenderOpacity(0.0f);
	if (UOverlaySlot* BS = RootOverlay->AddChildToOverlay(Backdrop))
	{
		BS->SetHorizontalAlignment(HAlign_Fill);
		BS->SetVerticalAlignment(VAlign_Fill);
	}

	UVerticalBox* Center = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	if (UOverlaySlot* CS = RootOverlay->AddChildToOverlay(Center))
	{
		CS->SetHorizontalAlignment(HAlign_Center);
		CS->SetVerticalAlignment(VAlign_Center);
	}

	Header = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Header->SetRenderOpacity(0.0f);
	Header->AddChildToVerticalBox(MakeText(TEXT("选择一项技能"), 36, SkillPickStyle::Gold, true))->SetHorizontalAlignment(HAlign_Center);
	SubtitleText = MakeText(TEXT(""), 16, SkillPickStyle::Parchment);
	if (UVerticalBoxSlot* SS = Header->AddChildToVerticalBox(SubtitleText))
	{
		SS->SetHorizontalAlignment(HAlign_Center);
		SS->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 0.0f));
	}
	if (UVerticalBoxSlot* HS = Center->AddChildToVerticalBox(Header))
	{
		HS->SetHorizontalAlignment(HAlign_Center);
		HS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 30.0f));
	}

	CardRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Center->AddChildToVerticalBox(CardRow)->SetHorizontalAlignment(HAlign_Center);
}

void USkillPickWidget::RebuildCards()
{
	if (!CardRow || !Subsystem)
	{
		return;
	}
	CardRow->ClearChildren();
	Cards.Reset();
	const TArray<int32> Choices = Subsystem->GetPickChoices();
	for (int32 i = 0; i < Choices.Num(); ++i)
	{
		BuildCard(i, Choices[i]);
	}
	if (SubtitleText)
	{
		SubtitleText->SetText(FText::FromString(FString::Printf(
			TEXT("还可以选 %d 次   ·   点击或按 1 / 2 / 3"), Subsystem->GetAvailableSkillPoints())));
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
	FSkillNodeViewState S;
	if (!Subsystem->BuildSkillViewState(SkillID, S, true))
	{
		return;
	}

	FCard Card;
	Card.SkillID = SkillID;
	Card.bNewSkill = (S.Level == 0);
	Card.NewLevel = S.ShownLevel;

	USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Box->SetWidthOverride(CardWidth);
	Box->SetHeightOverride(CardHeight);
	Box->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	Box->SetVisibility(ESlateVisibility::HitTestInvisible);

	UBorder* Frame = MakeRounded(FrameDim, 12.0f, FMargin(2.0f));
	Box->AddChild(Frame);
	UBorder* Inner = MakeRounded(InnerFill, 11.0f, FMargin(22.0f, 18.0f));
	Frame->SetContent(Inner);
	UVerticalBox* VB = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Inner->SetContent(VB);

	auto Add = [VB](UWidget* W, float Top, bool bFill = false, EHorizontalAlignment H = HAlign_Center)
	{
		if (UVerticalBoxSlot* VS = VB->AddChildToVerticalBox(W))
		{
			VS->SetHorizontalAlignment(H);
			VS->SetPadding(FMargin(0.0f, Top, 0.0f, 0.0f));
			if (bFill)
			{
				VS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			}
		}
	};

	// 槽位
	Add(MakeText(FString::Printf(TEXT("[%s]  %s"),
		*Subsystem->GetSlotKeyCapLabel(S.SlotIndex).ToString(), *Subsystem->GetSlotTitle(S.SlotIndex).ToString()), 15, Muted), 0.0f);

	// 图标（没有贴图时显示技能首字）
	USizeBox* IconBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	IconBox->SetWidthOverride(80.0f);
	IconBox->SetHeightOverride(80.0f);
	UBorder* IconBg = MakeRounded(IconFill, 40.0f, FMargin(0.0f));
	IconBg->SetHorizontalAlignment(HAlign_Center);
	IconBg->SetVerticalAlignment(VAlign_Center);
	UTexture2D* IconTex = S.Icon.IsNull() ? nullptr : S.Icon.LoadSynchronous();
	if (IconTex)
	{
		UImage* Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Img->SetBrushFromTexture(IconTex, true);
		IconBg->SetContent(Img);
	}
	else
	{
		const FString NameStr = S.DisplayName.ToString();
		IconBg->SetContent(MakeText(NameStr.IsEmpty() ? TEXT("技") : NameStr.Left(1), 38, Gold, true));
	}
	IconBox->AddChild(IconBg);
	Add(IconBox, 16.0f);

	// 名字与等级
	Add(MakeText(S.DisplayName.ToString(), 28, Gold, true), 14.0f);
	if (S.bMissingRequiredShield)
	{
		Add(MakeText(TEXT("（装备盾牌才能使用）"), 15, WarnRed, true), 4.0f);
	}
	Card.LevelTag = MakeText(Card.bNewSkill ? FString(TEXT("新技能"))
		: FString::Printf(TEXT("Lv%d  →  Lv%d"), S.Level, S.ShownLevel), 17, Card.bNewSkill ? NewGreen : UpOrange, true);
	Add(Card.LevelTag, 4.0f);

	UHorizontalBox* Pips = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	for (int32 Lv = 1; Lv <= S.MaxLevel; ++Lv)
	{
		USizeBox* PipBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		PipBox->SetWidthOverride(26.0f);
		PipBox->SetHeightOverride(7.0f);
		PipBox->AddChild(MakeRounded(Lv <= S.Level ? PipOn : (Lv == S.ShownLevel ? PipNext : PipOff), 2.0f, FMargin(0.0f)));
		if (UHorizontalBoxSlot* PS = Pips->AddChildToHorizontalBox(PipBox))
		{
			PS->SetPadding(FMargin(3.0f, 0.0f));
		}
	}
	Add(Pips, 10.0f);

	// 分隔线 + 下一级描述 + 消耗
	USizeBox* Sep = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	Sep->SetHeightOverride(1.0f);
	Sep->AddChild(MakeRounded(FrameDim, 0.0f, FMargin(0.0f)));
	Add(Sep, 16.0f, false, HAlign_Fill);

	UTextBlock* Desc = MakeText(S.Description.ToString(), 14, Parchment);
	Desc->SetJustification(ETextJustify::Left);
	Desc->SetAutoWrapText(true);
	Add(Desc, 14.0f, true, HAlign_Fill);

	// 分支：说明一行 + 小树（配置了 2 条分支的技能才有）
	const USkillSystemConfigDataAsset* Config = Subsystem->GetConfig();
	const FSkillUnlockEntry* Entry = Config ? Config->FindSkillEntry(SkillID) : nullptr;
	if (Entry && Entry->HasBranches())
	{
		Card.bBranchPick = Subsystem->IsBranchPick(SkillID);
		Card.Branch = S.Branch;
		Card.BranchDesc = MakeText(TEXT(""), 14, BranchBlue);
		Card.BranchDesc->SetJustification(ETextJustify::Left);
		Card.BranchDesc->SetAutoWrapText(true);
		Add(Card.BranchDesc, 8.0f, false, HAlign_Fill);
		BuildBranchTree(Card, VB, *Entry, S.Level);
		if (Card.bBranchPick && Card.LevelTag)
		{
			Card.LevelTag->SetText(FText::FromString(FString::Printf(TEXT("Lv%d  →  Lv%d  ·  选择分支"), S.Level, S.ShownLevel)));
		}
	}

	TArray<FString> Parts;
	Parts.Add(S.CooldownSeconds > 0.0f ? FString::Printf(TEXT("冷却 %g 秒"), FMath::RoundToFloat(S.CooldownSeconds * 100.0f) / 100.0f) : FString(TEXT("无冷却")));
	if (S.StaminaCost > 0) Parts.Add(FString::Printf(TEXT("体力 %d"), S.StaminaCost));
	if (S.RageCost > 0) Parts.Add(FString::Printf(TEXT("怒气 %d"), S.RageCost));
	Add(MakeText(FString::Join(Parts, TEXT("   ·   ")), 14, Muted), 8.0f);
	Add(MakeText(Card.bBranchPick ? FString(TEXT("点击一个分支选择")) : FString::Printf(TEXT("按 %d 选择"), Index + 1), 13, Muted), 8.0f);

	if (UHorizontalBoxSlot* HS = CardRow->AddChildToHorizontalBox(Box))
	{
		HS->SetPadding(FMargin(Index > 0 ? CardGap : 0.0f, 0.0f, 0.0f, 0.0f));
		HS->SetVerticalAlignment(VAlign_Center);
	}
	Card.Root = Box;
	Card.Frame = Frame;
	UpdateBranchVisual(Card);
	Cards.Add(Card);
}

void USkillPickWidget::BuildBranchTree(FCard& Card, UVerticalBox* VB, const FSkillUnlockEntry& Entry, int32 CurrentLevel)
{
	using namespace SkillPickStyle;
	auto Line = [this](float W, float H)
	{
		USizeBox* SB = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		SB->SetWidthOverride(W);
		SB->SetHeightOverride(H);
		SB->AddChild(MakeRounded(FrameDim, 0.0f, FMargin(0.0f)));
		return SB;
	};

	UVerticalBox* Tree = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Tree->AddChildToVerticalBox(Line(2.0f, 10.0f))->SetHorizontalAlignment(HAlign_Center);
	Tree->AddChildToVerticalBox(Line(NodeWidth + 14.0f, 2.0f))->SetHorizontalAlignment(HAlign_Center);
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Tree->AddChildToVerticalBox(Row)->SetHorizontalAlignment(HAlign_Center);

	// 分支等级：已选分支当前 0/1，选中后 +1
	const int32 BranchLvNow = Card.Branch > 0 ? FMath::Clamp(CurrentLevel - USkillProgressionSubsystem::BranchUnlockLevel + 1, 0, 2) : 0;
	for (int32 b = 0; b < 2; ++b)
	{
		const FSkillBranchEntry& BE = Entry.Branches[b];
		const bool bChosen = (Card.Branch == b + 1);
		FBranchNode Node;
		Node.Name = BE.DisplayName.ToString();
		Node.Desc = (bChosen ? BE.DescLv2 : BE.DescLv1).ToString();

		UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Col->AddChildToVerticalBox(Line(2.0f, 8.0f))->SetHorizontalAlignment(HAlign_Center);

		USizeBox* NodeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		NodeBox->SetWidthOverride(NodeWidth);
		NodeBox->SetHeightOverride(NodeHeight);
		NodeBox->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		UBorder* NodeFrame = MakeRounded(FrameDim, 7.0f, FMargin(2.0f));
		NodeBox->AddChild(NodeFrame);
		UBorder* NodeInner = MakeRounded(NodeFill, 6.0f, FMargin(4.0f, 2.0f));
		NodeFrame->SetContent(NodeInner);
		UOverlay* Ov = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
		NodeInner->SetContent(Ov);
		UVerticalBox* Txt = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Txt->AddChildToVerticalBox(MakeText(Node.Name, 14, Gold, true))->SetHorizontalAlignment(HAlign_Center);
		const int32 Shown = bChosen ? BranchLvNow : 0;
		Txt->AddChildToVerticalBox(MakeText(FString::Printf(TEXT("%c  %d/2"), b == 0 ? TEXT('A') : TEXT('B'), Shown), 12, Muted))->SetHorizontalAlignment(HAlign_Center);
		if (UOverlaySlot* TS = Ov->AddChildToOverlay(Txt))
		{
			TS->SetHorizontalAlignment(HAlign_Center);
			TS->SetVerticalAlignment(VAlign_Center);
		}
		Node.Mark = MakeText(TEXT("×"), 34, FLinearColor(0.55f, 0.12f, 0.08f, 1.0f), true);
		Node.Mark->SetVisibility(ESlateVisibility::Collapsed);
		if (UOverlaySlot* MS = Ov->AddChildToOverlay(Node.Mark))
		{
			MS->SetHorizontalAlignment(HAlign_Center);
			MS->SetVerticalAlignment(VAlign_Center);
		}
		Col->AddChildToVerticalBox(NodeBox)->SetHorizontalAlignment(HAlign_Center);
		if (UHorizontalBoxSlot* HS = Row->AddChildToHorizontalBox(Col))
		{
			HS->SetPadding(FMargin(b == 0 ? 0.0f : 14.0f, 0.0f, 0.0f, 0.0f));
		}
		Node.Root = NodeBox;
		Node.Frame = NodeFrame;
		Card.Nodes.Add(Node);
	}

	if (UVerticalBoxSlot* VS = VB->AddChildToVerticalBox(Tree))
	{
		VS->SetHorizontalAlignment(HAlign_Center);
		VS->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
	}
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
		float Opacity = 0.45f;
		float Scale = 1.0f;
		FLinearColor Color = FrameDim;
		bool bCross = false;
		if (Card.bBranchPick)
		{
			// 可选：两个都亮，悬停更亮；点中后被点的闪、另一条变暗打叉
			Opacity = 1.0f;
			Color = FMath::Lerp(FLinearColor(0.55f, 0.36f, 0.10f, 1.0f), FrameHover, N.Hover);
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
				: FString(TEXT("第 4 级：选择一条分支（另一条本局关闭）。悬停查看效果。"));
		}
		else if (Card.Nodes.IsValidIndex(Card.Branch - 1))
		{
			const FBranchNode& N = Card.Nodes[Card.Branch - 1];
			Text = FString::Printf(TEXT("【%s · 强化】%s"), *N.Name, *N.Desc);
		}
		else
		{
			Text = FString::Printf(TEXT("第 %d 级可选分支：%s / %s"), USkillProgressionSubsystem::BranchUnlockLevel, *Card.Nodes[0].Name, *Card.Nodes[1].Name);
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
	if (Backdrop)
	{
		Backdrop->SetRenderOpacity(Fade * BackdropOpacity);
	}
	if (Header)
	{
		Header->SetRenderOpacity(Fade);
		Header->SetRenderTranslation(FVector2D(0.0f, -24.0f * (1.0f - EaseOutCubic(FMath::Clamp(OpenTime / 0.3f, 0.0f, 1.0f)))));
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
	float Scale = (0.86f + 0.14f * E) * (1.0f + 0.05f * C.Hover);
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
			Scale = 1.05f + 0.12f * Up - 0.10f * Down;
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
			OffsetY = 120.0f * Q * Q;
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
