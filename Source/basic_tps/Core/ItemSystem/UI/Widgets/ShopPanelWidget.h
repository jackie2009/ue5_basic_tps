#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ShopPanelWidget.generated.h"

class UTextBlock;
class UInventoryGridWidget;

/**
 * 交易界面左侧的商人栏（只管显示，买卖逻辑在 UShopScreenWidget）。
 * WBP 需要控件：Grid(InventoryGridWidget)；可选 TitleText（商人名字）、InfoText（进货倒计时 / 药水数量等）、MessageText（买卖结果，几秒后淡出）。
 */
UCLASS(Abstract)
class BASIC_TPS_API UShopPanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UInventoryGridWidget> Grid;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> InfoText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MessageText;

	/** 买卖结果停留几秒 */
	UPROPERTY(EditAnywhere, Category = "Shop")
	float MessageSeconds = 2.5f;

	void SetTitle(const FString& Text);
	void SetInfo(const FString& Text);
	void ShowMessage(const FString& Text, const FLinearColor& Color);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	float MessageLeft = 0.f;
};
