#pragma once

#include "CoreMinimal.h"
#include "Widgets/InventoryScreenWidget.h"
#include "basic_tps/Core/Shop/ShopSubsystem.h"
#include "ShopScreenWidget.generated.h"

class UShopPanelWidget;
class UInventoryGridComponent;

/**
 * 交易界面 = 背包界面（右边装备 + 背包、跟随鼠标的提示框、拿起 / 丢地上都照旧），左边属性面板换成商人栏。
 * 买：左键 / 右键点商人栏里的东西。卖：背包里右键，或拿着物品点商人栏。卖掉的东西排在商人栏后面，可按出售价买回。
 * WBP 需要控件：背包界面那些 + ShopPanel(ShopPanelWidget)。
 */
UCLASS(Abstract)
class BASIC_TPS_API UShopScreenWidget : public UInventoryScreenWidget
{
	GENERATED_BODY()

public:
	/** 打开时调用（在 Setup 之后） */
	void SetupShop(EShopType InType, AActor* InNpc);

	EShopType GetShopType() const { return ShopType; }

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UShopPanelWidget> ShopPanel;

	/** 商人栏网格大小（格子大小和背包一样） */
	UPROPERTY(EditAnywhere, Category = "Shop")
	int32 StockColumns = 9;

	UPROPERTY(EditAnywhere, Category = "Shop")
	int32 StockRows = 10;

protected:
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void HandleHoveredChanged(const FItemInstance& Item) override;
	virtual bool IsOverPanel(const FVector2D& ScreenPos) const override;
	virtual FString GetHintText() const override;

	bool IsOverShop(const FVector2D& ScreenPos) const;
	void RebuildStock();
	void RefreshInfo();
	void HandleShopChanged(EShopType Changed);
	bool HandleStockCellClick(int32 Cell, const FPointerEvent& Event);
	bool HandleBagCellClick(int32 Cell, const FPointerEvent& Event);
	void BuyAt(int32 Cell);
	bool SellItem(const FItemInstance& Item);
	void SellCarried();
	const FShopOffer* FindOffer(const FGuid& InstanceId) const;
	void Notify(const FString& Text, bool bGood);
	void CloseSelf();

	UPROPERTY(Transient)
	TObjectPtr<UInventoryGridComponent> StockGrid;

	EShopType ShopType = EShopType::Blacksmith;
	TWeakObjectPtr<AActor> Npc;
	TArray<FShopOffer> Offers; // 当前显示的货（GetOffers 的拷贝）
	FDelegateHandle ShopChangedHandle;
	bool bStockDirty = false;
	float InfoRefreshLeft = 0.f;
};
