#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ItemSystemWBPBuilder.generated.h"

/**
 * 编辑器一次性/可重复执行的辅助工具：
 * 将 SourceArt/UI/Inventory 目录下的 PNG 文件导入为标准 UTexture2D 资产，
 * 并基于 Widgets/ 下的 7 个 C++ 基类生成正式可编辑的 UMG 控件蓝图（/Game/UI/Inventory/WBP_*）。
 */
UCLASS()
class BASIC_TPS_API UItemSystemWBPBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 导入 UI 贴图并生成全部 7 个正式背包/装备 WBP 蓝图，全部编译并保存到磁盘 */
	UFUNCTION(BlueprintCallable, Category = "ItemSystem|Editor")
	static bool BuildAllInventoryWidgetBlueprints();

	/** 营地商人交易界面：生成 WBP_ShopPanel，复制 WBP_InventoryScreen 为 WBP_ShopScreen 并把左边属性面板换成商人栏。可重复执行。 */
	UFUNCTION(BlueprintCallable, Category = "ItemSystem|Editor")
	static bool BuildShopWidgetBlueprints();

	/** 实例化默认配置的 WBP_InventoryScreen 并校验全部 BindWidget 与子控件绑定 */
	UFUNCTION(BlueprintCallable, Category = "ItemSystem|Editor")
	static bool VerifyAllInventoryWidgetBlueprints();
};
