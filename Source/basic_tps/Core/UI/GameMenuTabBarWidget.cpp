#include "GameMenuTabBarWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Styling/CoreStyle.h"

namespace GameMenuTabStyle
{
	// UMG 颜色是线性空间
	const FLinearColor BarFill(0.006f, 0.005f, 0.004f, 0.88f);
	const FLinearColor KeyFill(0.03f, 0.025f, 0.018f, 1.0f);
	const FLinearColor Gold(1.0f, 0.66f, 0.20f, 1.0f);
	const FLinearColor Idle(0.55f, 0.50f, 0.42f, 1.0f);
	const FLinearColor Muted(0.35f, 0.31f, 0.25f, 1.0f);
	constexpr float TopMargin = 14.0f;
	constexpr int32 TabFontSize = 17;
	constexpr float TabGap = 26.0f;
}

void UGameMenuTabBarWidget::Setup(UGameMenuSubsystem* InOwner)
{
	Owner = InOwner;
}

TSharedRef<SWidget> UGameMenuTabBarWidget::RebuildWidget()
{
	if (WidgetTree && !RootOverlay)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

UTextBlock* UGameMenuTabBarWidget::MakeText(const FString& Str, int32 Size, const FLinearColor& Color) const
{
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Text->SetText(FText::FromString(Str));
	Text->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", Size));
	Text->SetColorAndOpacity(FSlateColor(Color));
	Text->SetJustification(ETextJustify::Center);
	return Text;
}

UBorder* UGameMenuTabBarWidget::MakeKeyCap(const FString& Key) const
{
	using namespace GameMenuTabStyle;
	UBorder* Cap = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.OutlineSettings.CornerRadii = FVector4(4.f, 4.f, 4.f, 4.f);
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Brush.OutlineSettings.Width = 1.0f;
	Brush.OutlineSettings.Color = FSlateColor(Muted);
	Cap->SetBrush(Brush);
	Cap->SetBrushColor(KeyFill);
	Cap->SetPadding(FMargin(7.f, 1.f));
	Cap->SetContent(MakeText(Key, 12, Idle));
	return Cap;
}

void UGameMenuTabBarWidget::BuildLayout()
{
	using namespace GameMenuTabStyle;
	RootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("MenuTab_Root"));
	RootOverlay->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	WidgetTree->RootWidget = RootOverlay;

	UBorder* Bar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	FSlateBrush BarBrush;
	BarBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	BarBrush.OutlineSettings.CornerRadii = FVector4(8.f, 8.f, 8.f, 8.f);
	BarBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	BarBrush.OutlineSettings.Width = 1.0f;
	BarBrush.OutlineSettings.Color = FSlateColor(FLinearColor(0.20f, 0.13f, 0.05f, 1.0f));
	Bar->SetBrush(BarBrush);
	Bar->SetBrushColor(BarFill);
	Bar->SetPadding(FMargin(16.f, 6.f));
	Bar->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	if (UOverlaySlot* OS = RootOverlay->AddChildToOverlay(Bar))
	{
		OS->SetHorizontalAlignment(HAlign_Center);
		OS->SetVerticalAlignment(VAlign_Top);
		OS->SetPadding(FMargin(0.f, TopMargin, 0.f, 0.f));
	}

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Row->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Bar->SetContent(Row);
	auto AddToRow = [Row](UWidget* W, float LeftPad)
	{
		if (UHorizontalBoxSlot* HS = Row->AddChildToHorizontalBox(W))
		{
			HS->SetVerticalAlignment(VAlign_Center);
			HS->SetPadding(FMargin(LeftPad, 0.f, 0.f, 0.f));
		}
	};

	AddToRow(MakeKeyCap(UGameMenuSubsystem::PrevPageKey().GetDisplayName(false).ToString()), 0.f);
	AddToRow(MakeText(TEXT("‹"), 16, Muted), 6.f);

	Tabs.Reset();
	for (int32 i = 0; i < static_cast<int32>(EGameMenuPage::Count); ++i)
	{
		FTab Tab;
		Tab.Hit = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Tab.Hit->SetBrushColor(FLinearColor::Transparent);
		Tab.Hit->SetPadding(FMargin(8.f, 2.f));
		Tab.Hit->SetVisibility(ESlateVisibility::Visible);  // 只有页签接收鼠标
		UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Tab.Label = MakeText(UGameMenuSubsystem::GetPageTitle(static_cast<EGameMenuPage>(i)).ToString(), TabFontSize, Idle);
		Col->AddChildToVerticalBox(Tab.Label)->SetHorizontalAlignment(HAlign_Center);
		USizeBox* LineBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		LineBox->SetHeightOverride(2.f);
		LineBox->SetWidthOverride(36.f);
		Tab.Underline = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Tab.Underline->SetBrushColor(Gold);
		LineBox->AddChild(Tab.Underline);
		if (UVerticalBoxSlot* VS = Col->AddChildToVerticalBox(LineBox))
		{
			VS->SetHorizontalAlignment(HAlign_Center);
			VS->SetPadding(FMargin(0.f, 3.f, 0.f, 0.f));
		}
		Tab.Hit->SetContent(Col);
		AddToRow(Tab.Hit, i == 0 ? 10.f : TabGap);
		Tabs.Add(Tab);
	}

	AddToRow(MakeText(TEXT("›"), 16, Muted), 10.f);
	AddToRow(MakeKeyCap(UGameMenuSubsystem::NextPageKey().GetDisplayName(false).ToString()), 6.f);
	AddToRow(MakeKeyCap(UGameMenuSubsystem::MenuKey().GetDisplayName(false).ToString()), 28.f);
	AddToRow(MakeText(TEXT("关闭"), 12, Muted), 6.f);

	SetCurrentPage(Current);
}

void UGameMenuTabBarWidget::SetCurrentPage(EGameMenuPage Page)
{
	Current = Page;
	for (int32 i = 0; i < Tabs.Num(); ++i)
	{
		const bool bOn = (i == static_cast<int32>(Page));
		if (Tabs[i].Label)
		{
			Tabs[i].Label->SetColorAndOpacity(FSlateColor(bOn ? GameMenuTabStyle::Gold : GameMenuTabStyle::Idle));
		}
		if (Tabs[i].Underline)
		{
			Tabs[i].Underline->SetRenderOpacity(bOn ? 1.0f : 0.0f);
		}
	}
}

FReply UGameMenuTabBarWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		for (int32 i = 0; i < Tabs.Num(); ++i)
		{
			if (Tabs[i].Hit && Tabs[i].Hit->GetCachedGeometry().IsUnderLocation(InMouseEvent.GetScreenSpacePosition()))
			{
				if (UGameMenuSubsystem* S = Owner.Get())
				{
					S->OpenPage(static_cast<EGameMenuPage>(i));
				}
				return FReply::Handled();
			}
		}
	}
	return FReply::Unhandled();
}
