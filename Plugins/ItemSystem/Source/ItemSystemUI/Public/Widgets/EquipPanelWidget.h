#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "EquipPanelWidget.generated.h"

class UTextBlock;
class UGridPanel;
class UEquipSlotWidget;
class UEquipmentComponent;
class UInventoryInteraction;

/**
 * 装备面板（对应 Unity EquipPanel/EquipView）。
 * WBP 需要控件：10 个 EquipSlotWidget（名字见下，EquipSlot 各自设好）。
 * 可选 StatsText(TextBlock)、StatsGrid(GridPanel)：显示装备属性合计；有 StatsGrid 时按“名称 | 数值 | 名称 | 数值”两列排，StatsText 只显示武器行。
 * 角色总属性由背包界面左侧的 CharacterStatsPanelWidget 显示。
 */
UCLASS(Abstract)
class ITEMSYSTEMUI_API UEquipPanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UEquipPanelWidget(const FObjectInitializer& ObjectInitializer);

	void Setup(UEquipmentComponent* InEquipment, UInventoryInteraction* InInteraction);

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEquipSlotWidget> Slot_Head;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEquipSlotWidget> Slot_Body;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEquipSlotWidget> Slot_Wrist;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEquipSlotWidget> Slot_Feet;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEquipSlotWidget> Slot_Finger1;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEquipSlotWidget> Slot_Finger2;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEquipSlotWidget> Slot_MainHand;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEquipSlotWidget> Slot_Neck;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEquipSlotWidget> Slot_SubHand;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEquipSlotWidget> Slot_Belt;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatsText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UGridPanel> StatsGrid;

	UPROPERTY(EditAnywhere, Category = "Stats")
	FSlateFontInfo StatFont;

	UPROPERTY(EditAnywhere, Category = "Stats")
	FLinearColor StatNameColor = FLinearColor(0.59f, 0.54f, 0.44f, 1.f);

	UPROPERTY(EditAnywhere, Category = "Stats")
	FLinearColor StatValueColor = FLinearColor(0.92f, 0.89f, 0.84f, 1.f);

	TArray<UEquipSlotWidget*> GetSlotWidgets() const;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UFUNCTION()
	void RefreshStats();

	void Apply();

	UPROPERTY(Transient)
	TObjectPtr<UEquipmentComponent> Equipment;

	UPROPERTY(Transient)
	TObjectPtr<UInventoryInteraction> Interaction;
};
