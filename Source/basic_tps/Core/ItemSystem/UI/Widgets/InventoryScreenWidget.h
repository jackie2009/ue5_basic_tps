#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Data/ItemSystemTypes.h"
#include "InventoryScreenWidget.generated.h"

class UTextBlock;
class UBorder;
class UVerticalBox;
class UEquipPanelWidget;
class UBagPanelWidget;
class UCharacterStatsPanelWidget;
class UItemIconWidget;
class UInventoryGridComponent;
class UEquipmentComponent;
class UInventoryInteraction;

/**
 * 背包 + 装备的整屏界面。负责创建交互对象、显示跟随鼠标的物品和物品信息。
 * WBP 需要控件：EquipPanel、BagPanel、CarryIcon（需放在 CanvasPanel 里）、ItemInfoText，可选 StatsPanel（角色属性面板）。
 * 物品信息是跟随鼠标的提示框：运行时把 WBP 里的 ItemInfoBackground（提示框底图）改成浮动框、内容按行重建；
 * ItemInfoText 移到屏幕底部只显示操作说明。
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
	void ApplyCenterClearVignette();
	float GetCellSize() const;
	void SetupFloatingTooltip();
	void AddTooltipLine(const FString& Text, const FLinearColor& Color, int32 FontSize, float TopPadding);
	void UpdateTooltipPosition(const FGeometry& MyGeometry);
	/** 鼠标是否在装备栏 / 背包 / 属性面板上（在面板外点击才算丢地上） */
	virtual bool IsOverPanel(const FVector2D& ScreenPos) const;
	/** 屏幕底部的操作说明 */
	virtual FString GetHintText() const;
	/** 把手上的物品丢到英雄面前的地上 */
	bool DropCarriedToGround();

	UPROPERTY(Transient)
	TObjectPtr<UInventoryGridComponent> Bag;

	UPROPERTY(Transient)
	TObjectPtr<UEquipmentComponent> Equipment;

	UPROPERTY(Transient)
	TObjectPtr<UInventoryInteraction> Interaction;

	/** 打开背包时盖在画面上的暗角。中心大面积透明，方便看清换装。 */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> CenterClearVignette;

	/** 跟随鼠标的物品提示框（WBP 里的 ItemInfoBackground）和它里面的行 */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> TooltipBox;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> TooltipLines;

	bool bTooltipHasItem = false;
};
