#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"
#include "ItemSystemUISettings.generated.h"

class UInventoryScreenWidget;
class UItemVisualDataAsset;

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

	/** 武器/装备视觉映射表 DataAsset（ItemID -> 武器蓝图软引用），替代 C++ 硬编码路径 */
	UPROPERTY(Config, EditAnywhere, Category = "Visuals", meta = (DisplayName = "武器视觉映射表 (DA_WeaponVisuals)"))
	TSoftObjectPtr<UItemVisualDataAsset> WeaponVisualsAsset =
		TSoftObjectPtr<UItemVisualDataAsset>(FSoftObjectPath(TEXT("/Game/Items/Weapons/_Common/DA_WeaponVisuals.DA_WeaponVisuals")));

	/** 打开/关闭背包的按键 */
	UPROPERTY(Config, EditAnywhere, Category = "UI")
	FKey ToggleKey = EKeys::I;

	UPROPERTY(Config, EditAnywhere, Category = "UI")
	int32 ZOrder = 50;

	/** 新建角色起手装备（类似暗黑2圣骑士：白装剑 + 白装盾，其余部位留空）。填 ItemBase.csv 中的道具 ID，自动发放白色普通品质并穿戴（非装备进背包）。 */
	UPROPERTY(Config, EditAnywhere, Category = "Starter", meta = (DisplayName = "新角色起手装备 ID 列表"))
	TArray<int32> StarterItemIDs = { 201, 801 };

	/** 开发测试用：开启后忽略起手装备，改为每个部位自动塞 1 件表里首个装备 */
	UPROPERTY(Config, EditAnywhere, Category = "Test", meta = (DisplayName = "（测试用）全身塞满各部位首个装备"))
	bool bSeedTestItems = false;
};
