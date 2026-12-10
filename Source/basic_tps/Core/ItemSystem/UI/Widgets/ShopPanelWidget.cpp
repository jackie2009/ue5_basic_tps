#include "Widgets/ShopPanelWidget.h"

#include "Components/TextBlock.h"

void UShopPanelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Visible);
	if (MessageText)
	{
		MessageText->SetText(FText::GetEmpty());
	}
}

void UShopPanelWidget::SetTitle(const FString& Text)
{
	if (TitleText) TitleText->SetText(FText::FromString(Text));
}

void UShopPanelWidget::SetInfo(const FString& Text)
{
	if (InfoText) InfoText->SetText(FText::FromString(Text));
}

void UShopPanelWidget::ShowMessage(const FString& Text, const FLinearColor& Color)
{
	if (!MessageText) return;
	MessageText->SetText(FText::FromString(Text));
	MessageText->SetColorAndOpacity(FSlateColor(Color));
	MessageText->SetRenderOpacity(1.f);
	MessageLeft = MessageSeconds;
}

void UShopPanelWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (MessageLeft <= 0.f || !MessageText) return;
	MessageLeft -= InDeltaTime;
	// 最后 0.6 秒淡出
	MessageText->SetRenderOpacity(FMath::Clamp(MessageLeft / 0.6f, 0.f, 1.f));
	if (MessageLeft <= 0.f)
	{
		MessageText->SetText(FText::GetEmpty());
	}
}
