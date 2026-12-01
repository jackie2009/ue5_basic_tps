#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SkillSystemTypes.h"
#include "SkillSystemConfigDataAsset.generated.h"

/**
 * 技能学习与技能槽位数组配置表（策划直接在编辑器中配置，槽位数量与按键展示文案完全数据驱动）。
 * 资产路径默认：/Game/Data/Skill/DA_SkillSystemConfig
 */
UCLASS(BlueprintType)
class BASIC_TPS_API USkillSystemConfigDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	USkillSystemConfigDataAsset();

	/** 技能槽位数组（下标 0, 1, 2, 3... 即槽位编号，按键标签纯为 UI 展示文案） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillSlots")
	TArray<FSkillSlotCatalog> SlotCatalogs;

	/**
	 * 每转化 1 点技能点所需的【单级经验增量】表。
	 * 索引 0 = 第 1 点所需经验，索引 1 = 第 2 点所需经验……
	 * 超出表长度后按上一级增量 × OverflowGrowthMultiplier 自动递增。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression", meta = (ClampMin = "1"))
	TArray<int32> ExpThresholdsPerPoint;

	/** 超出 ExpThresholdsPerPoint 表后的递推倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression", meta = (ClampMin = "1.0", ClampMax = "3.0"))
	float OverflowGrowthMultiplier = 1.25f;

	/** 新建角色初始附带的技能点数（默认 0，全靠打怪获取经验转化；测试时可临时调大） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 StartingSkillPoints = 0;

	/** 填充默认的 4 槽位技能池与第一章经验曲线配置 */
	void PopulateDefaults();

	/** 配置的技能槽位总数 */
	UFUNCTION(BlueprintPure, Category = "SkillSlots")
	int32 GetSlotCount() const { return SlotCatalogs.Num(); }

	/** 查询第 PointIndex（从 0 开始）点技能点所需的单级经验增量 */
	UFUNCTION(BlueprintPure, Category = "Progression")
	int32 GetExpRequiredForPointIndex(int32 PointIndex) const;

	/** 按数组下标查找槽位配置 */
	const FSkillSlotCatalog* FindSlotCatalog(int32 SlotIndex) const;

	/** 按技能 ID 查找其归属槽位下标与配置条目 */
	const FSkillUnlockEntry* FindSkillEntry(int32 SkillID, int32* OutSlotIndex = nullptr) const;
};
