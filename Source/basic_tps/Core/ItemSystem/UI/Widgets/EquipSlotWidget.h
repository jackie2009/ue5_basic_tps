#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Data/ItemSystemTypes.h"
#include "EquipSlotWidget.generated.h"

class UBorder;
class UImage;
class UTextBlock;
class UEquipmentComponent;
class UInventoryInteraction;

/** 一个装备位。WBP 需要控件：Frame(Border)、Icon(Image)，可选 Label(TextBlock)、Placeholder(Image，空位时显示的部位剪影)。在 WBP 里设置 EquipSlot。 */
UCLASS(Abstract)
class BASIC_TPS_API UEquipSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(UEquipmentComponent* InEquipment, UInventoryInteraction* InInteraction);
	void Refresh();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equip")
	EEquipSlot EquipSlot = EEquipSlot::Head;

	/** 空位时显示的部位剪影贴图（在 WBP_EquipPanel 里为每个槽位分别指定，设计器即时预览） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equip")
	TObjectPtr<UTexture2D> SilhouetteTexture = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equip")
	FLinearColor SilhouetteTint = FLinearColor(0.85f, 0.75f, 0.55f, 0.22f);

	UPROPERTY(EditAnywhere, Category = "Equip")
	FLinearColor NormalColor = FLinearColor(0.08f, 0.08f, 0.09f, 0.9f);

	UPROPERTY(EditAnywhere, Category = "Equip")
	FLinearColor CanDropColor = FLinearColor(0.2f, 0.7f, 0.3f, 0.6f);

	UPROPERTY(EditAnywhere, Category = "Equip")
	FLinearColor HoverColor = FLinearColor(0.25f, 0.25f, 0.28f, 0.95f);

	/** 已装备时边框向品质色靠拢的比例（0=不变色，1=完全品质色） */
	UPROPERTY(EditAnywhere, Category = "Equip", meta = (ClampMin = "0", ClampMax = "1"))
	float QualityTintStrength = 0.35f;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> Frame;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> Icon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> Label;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Placeholder;

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

	UFUNCTION()
	void HandleEquipmentChanged();

	/** 把图标放进等比缩放盒，避免槽位宽高比和贴图不一致时被拉变形。 */
	void EnsureIconKeepsAspect();

	UPROPERTY(Transient)
	TObjectPtr<UEquipmentComponent> Equipment;

	UPROPERTY(Transient)
	TObjectPtr<UInventoryInteraction> Interaction;

	bool bMouseOver = false;
	bool bIconAspectLocked = false;
};
