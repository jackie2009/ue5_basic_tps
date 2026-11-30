#include "Widgets/BagPanelWidget.h"

#include "Components/TextBlock.h"
#include "Inventory/InventoryGridComponent.h"
#include "Widgets/InventoryGridWidget.h"

void UBagPanelWidget::Setup(UInventoryGridComponent* InBag, UInventoryInteraction* InInteraction)
{
	if (Bag)
	{
		Bag->OnGoldChanged.RemoveDynamic(this, &UBagPanelWidget::HandleGoldChanged);
	}
	Bag = InBag;
	Interaction = InInteraction;
	if (Bag)
	{
		Bag->OnGoldChanged.AddUniqueDynamic(this, &UBagPanelWidget::HandleGoldChanged);
	}
	Apply();
}

void UBagPanelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	Apply();
}

void UBagPanelWidget::NativeDestruct()
{
	if (Bag)
	{
		Bag->OnGoldChanged.RemoveDynamic(this, &UBagPanelWidget::HandleGoldChanged);
	}
	Super::NativeDestruct();
}

void UBagPanelWidget::Apply()
{
	if (Grid && Bag)
	{
		Grid->Setup(Bag, Interaction);
	}
	RefreshTitle();
}

void UBagPanelWidget::HandleGoldChanged(int32 NewGold, int32 Delta)
{
	RefreshTitle();
}

void UBagPanelWidget::RefreshTitle()
{
	const int32 GoldAmount = Bag ? Bag->Gold : 0;
	if (GoldText)
	{
		GoldText->SetText(FText::FromString(FString::Printf(TEXT("金币  %s"), *FText::AsNumber(GoldAmount).ToString())));
		if (TitleText) TitleText->SetText(FText::FromString(TEXT("背  包")));
		return;
	}
	if (!TitleText) return;
	TitleText->SetText(FText::FromString(FString::Printf(TEXT("背包    金币: %d"), GoldAmount)));
}
