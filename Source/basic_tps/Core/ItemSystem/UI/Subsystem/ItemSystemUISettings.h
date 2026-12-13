#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"
#include "ItemSystemUISettings.generated.h"

class UInventoryScreenWidget;
class UShopScreenWidget;

/** Project Settings > Game > Item System UI */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Item System UI"))
class BASIC_TPS_API UItemSystemUISettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 背包界面蓝图（WBP_InventoryScreen，父类 UInventoryScreenWidget） */
	UPROPERTY(Config, EditAnywhere, Category = "UI", meta = (DisplayName = "背包主界面蓝图 (WBP_InventoryScreen)"))
	TSoftClassPtr<UInventoryScreenWidget> ScreenWidgetClass =
		TSoftClassPtr<UInventoryScreenWidget>(FSoftObjectPath(TEXT("/Game/UI/Inventory/WBP_InventoryScreen.WBP_InventoryScreen_C")));

	/** 营地商人交易界面蓝图（WBP_ShopScreen，父类 UShopScreenWidget） */
	UPROPERTY(Config, EditAnywhere, Category = "UI", meta = (DisplayName = "交易界面蓝图 (WBP_ShopScreen)"))
	TSoftClassPtr<UShopScreenWidget> ShopScreenWidgetClass =
		TSoftClassPtr<UShopScreenWidget>(FSoftObjectPath(TEXT("/Game/UI/Inventory/WBP_ShopScreen.WBP_ShopScreen_C")));

	/** 打开/关闭背包的按键 */
	UPROPERTY(Config, EditAnywhere, Category = "UI")
	FKey ToggleKey = EKeys::I;

	UPROPERTY(Config, EditAnywhere, Category = "UI")
	int32 ZOrder = 50;

	/** 新建角色起手装备（白装短剑 + 小圆盾，盾牌技能开局就能用；其他部位留空）。填 ItemBase.csv 中的道具 ID，自动发放白色普通品质并穿戴（非装备进背包）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Starter", meta = (DisplayName = "新角色起手装备 ID 列表"))
	TArray<int32> StarterItemIDs = { 11071, 11110 };

	/** 开发测试用：开启后忽略起手装备，改为每个部位自动塞 1 件表里首个装备 */
	UPROPERTY(Config, EditAnywhere, Category = "Test", meta = (DisplayName = "（测试用）全身塞满各部位首个装备"))
	bool bSeedTestItems = false;
};
