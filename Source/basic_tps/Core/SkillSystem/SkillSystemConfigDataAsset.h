#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SkillSystemTypes.h"
#include "Equipment/EquipmentPassive.h"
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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (TitleProperty = "DisplayName"))
	TArray<FEquipmentPassive> EquipmentPassives;

	const FEquipmentPassive* FindEquipmentPassive(FName ID) const;
	void RollEquipmentPassives(EEquipSlot ItemSlot, FItemInstance& Item, FRandomStream& Rng) const;

	/** 技能槽位数组（下标 0, 1, 2, 3... 即槽位编号，按键标签纯为 UI 展示文案） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillSlots")
	TArray<FSkillSlotCatalog> SlotCatalogs;

	/**
	 * 永久技能经验：每转化 1 点技能点所需的【单级经验增量】表（不随回营地清空）。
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

	/** 学会一个技能花多少技能点 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mastery", meta = (ClampMin = "0", DisplayName = "学技能花费"))
	int32 SkillLearnCost = 1;

	/** 槽位精通最高等级（每级花 1 点） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mastery", meta = (ClampMin = "0", ClampMax = "20", DisplayName = "槽位精通最高等级"))
	int32 MasteryMaxLevel = 5;

	/** 槽位精通每级：这个槽所有技能直接伤害 +X% */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mastery", meta = (ClampMin = "0", DisplayName = "精通每级伤害%"))
	float MasteryDamagePercentPerLevel = 8.0f;

	/** 槽位精通每级：这个槽所有技能冷却 −X%（总量最多 −60%） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mastery", meta = (ClampMin = "0", ClampMax = "12", DisplayName = "精通每级冷却缩短%"))
	float MasteryCooldownPercentPerLevel = 4.0f;

	/** 战纹池（专属 + 通用） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WarRune", meta = (DisplayName = "战纹", TitleProperty = "DisplayName"))
	TArray<FWarRuneEntry> WarRunes;

	/** 局内战纹进度：每攒满一档弹一次战纹三选一（单级经验增量；回营地清零） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WarRune", meta = (ClampMin = "1", DisplayName = "战纹经验门槛"))
	TArray<int32> RuneExpThresholds;

	/** 超出战纹门槛表后的递推倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WarRune", meta = (ClampMin = "1.0", ClampMax = "3.0"))
	float RuneOverflowGrowthMultiplier = 1.15f;

	/** 第 PickIndex（从 0 开始）次战纹所需的单级经验增量 */
	int32 GetRuneExpRequired(int32 PickIndex) const;

	const FWarRuneEntry* FindRune(FName RuneID) const;

	/** 精通 Lv 时的伤害倍率 / 冷却倍率 */
	float GetMasteryDamageMultiplier(int32 MasteryLevel) const;
	float GetMasteryCooldownMultiplier(int32 MasteryLevel) const;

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
