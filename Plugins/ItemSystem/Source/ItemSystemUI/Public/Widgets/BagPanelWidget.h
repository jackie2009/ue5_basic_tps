#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "BagPanelWidget.generated.h"

class UTextBlock;
class UInventoryGridWidget;
class UInventoryGridComponent;
class UInventoryInteraction;

/** 背包面板（对应 Unity BagPanel）。WBP 需要控件：Grid(InventoryGridWidget)，可选 TitleText(TextBlock)、GoldText(TextBlock，有它时金币单独显示，标题只写“背包”)。 */
UCLASS(Abstract)
class ITEMSYSTEMUI_API UBagPanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(UInventoryGridComponent* InBag, UInventoryInteraction* InInteraction);

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UInventoryGridWidget> Grid;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> GoldText;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	void Apply();
	void RefreshTitle();

	UFUNCTION()
	void HandleGoldChanged(int32 NewGold, int32 Delta);

	UPROPERTY(Transient)
	TObjectPtr<UInventoryGridComponent> Bag;

	UPROPERTY(Transient)
	TObjectPtr<UInventoryInteraction> Interaction;
};
