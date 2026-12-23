#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Data/ItemSystemTypes.h"
#include "InventoryScreenWidget.generated.h"

class UTextBlock;
class UBorder;
class UEquipPanelWidget;
class UBagPanelWidget;
class UCharacterStatsPanelWidget;
class UItemIconWidget;
class UInventoryGridComponent;
class UEquipmentComponent;
class UInventoryInteraction;
class ALootPickupActor;

/**
 * 背包 + 装备的整屏界面。负责创建交互对象、显示跟随鼠标的物品和物品信息。
 * WBP 需要控件：EquipPanel、BagPanel、CarryIcon（需放在 CanvasPanel 里）、ItemInfoText，可选 StatsPanel（角色属性面板）。
 * 提示框、词条分组和操作说明由背包与商店蓝图排版，悬停时只更新内容和位置。
 */
UCLASS(Abstract)
class BASIC_TPS_API UInventoryScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(UInventoryGridComponent* InBag, UEquipmentComponent* InEquipment);

	UInventoryInteraction* GetInteraction() const { return Interaction; }

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UEquipPanelWidget> EquipPanel;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBagPanelWidget> BagPanel;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UItemIconWidget> CarryIcon;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ItemInfoText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCharacterStatsPanelWidget> StatsPanel;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	void Apply();
	void HandleCarryChanged();
	virtual void HandleHoveredChanged(const FItemInstance& Item);
	float GetCellSize() const;
	void UpdateTooltipPosition(const FGeometry& MyGeometry);
	/** 鼠标是否在装备栏 / 背包 / 属性面板上（在面板外点击才算丢地上） */
	virtual bool IsOverPanel(const FVector2D& ScreenPos) const;
	/** 屏幕底部的操作说明 */
	virtual FString GetHintText() const;
	/** 把手上的物品丢到英雄面前的地上 */
	bool DropCarriedToGround();
	/** 同步鼠标对地面掉落物名牌的悬停感应 */
	void UpdateGroundLootHover(const FVector2D& ScreenPos);
	void ClearGroundLootHover(bool bClearTooltip);

	UPROPERTY(Transient)
	TObjectPtr<UInventoryGridComponent> Bag;

	UPROPERTY(Transient)
	TObjectPtr<UEquipmentComponent> Equipment;

	UPROPERTY(Transient)
	TObjectPtr<UInventoryInteraction> Interaction;

	TWeakObjectPtr<ALootPickupActor> HoveredGroundPickup;

	/** 商店额外填写价格和交易说明。 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TipPrice;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TipTradeNote;

	bool bTooltipHasItem = false;

private:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> ItemInfoBackground;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TipItemName;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TipItemType;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TipBaseStats;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TipAffixes;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TipDescription;
};
