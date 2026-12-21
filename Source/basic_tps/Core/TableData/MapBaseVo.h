#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "MapBaseVo.generated.h"

UENUM(BlueprintType)
enum class EMapType : uint8
{
	/** 战斗关卡 */
	Combat = 0 UMETA(DisplayName = "战斗关卡"),
	/** 营地 / 安全区 */
	Camp = 1 UMETA(DisplayName = "营地"),
	/** 菜单 / 标题关卡 */
	Menu = 2 UMETA(DisplayName = "菜单"),
};

/**
 * 关卡配置表行结构（数据表 /Game/TableData/MapBaseVo，源文件 DataTableSrouce/MapBaseVo.csv）。
 * 统一管理关卡名称、类型（战斗/营地/菜单）、小地图迷雾半径及 Boss 通关传送流程。
 */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FMapBaseVo : public FTableRowBase
{
	GENERATED_BODY()

public:
	/** 关卡唯一 ID（如 1=菜单，100=营地，101~103=第一章 1-1~1-3） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map", meta = (DisplayName = "关卡 ID"))
	int32 ID = 0;

	/** 玩家可见的关卡显示名（大地图标题、传送门默认名称等） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map", meta = (DisplayName = "关卡名称"))
	FString MapName;

	/** 关卡资产引用 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map", meta = (DisplayName = "关卡资产"))
	TSoftObjectPtr<UWorld> Level;

	/** 关卡类型：战斗关卡 / 营地 / 菜单 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map", meta = (DisplayName = "关卡类型"))
	EMapType MapType = EMapType::Combat;

	/** 是否为默认营地（开局进入、死亡返回、暂停菜单返回营地时使用） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map", meta = (DisplayName = "默认营地"))
	bool bIsDefaultCamp = false;

	/** 所属章节号（0 表示非章节地图） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map", meta = (DisplayName = "章节", ClampMin = "0"))
	int32 Chapter = 0;

	/** 小地图战争迷雾探索半径（cm）；0 表示关闭战争迷雾（营地自动关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minimap", meta = (DisplayName = "迷雾探索半径(cm)", ClampMin = "0.0"))
	float MinimapRevealRadius = 1200.f;

	/** Boss 死亡后生成传送门的目标关卡 ID（0 表示不生成） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StageFlow", meta = (DisplayName = "下一关 ID"))
	int32 NextMapID = 0;

	/** Boss 死亡传送门上显示的名称（留空时自动使用下一关的 MapName） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StageFlow", meta = (DisplayName = "通关传送门名称"))
	FString NextPortalName;

	/** Boss 死亡传送门光面材质（留空使用传送门蓝图默认材质） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StageFlow", meta = (DisplayName = "通关传送门材质"))
	TSoftObjectPtr<UMaterialInterface> NextPortalMaterial;

	/** Boss 死亡传送门文字颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StageFlow", meta = (DisplayName = "传送门文字颜色"))
	FLinearColor NextPortalLabelColor = FLinearColor(1.0f, 0.85f, 0.55f, 1.0f);

	/** 本关 Boss 死亡是否给予技能经验（章节最后一关返回营地时为 false） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "StageFlow", meta = (DisplayName = "Boss给技能经验"))
	bool bBossGivesSkillExp = true;
};
