#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Data/ItemSystemTypes.h"
#include "HeroSaveGame.generated.h"

/** 背包里的一件物品：格子锚点 + 物品实例 */
USTRUCT()
struct BASIC_TPS_API FHeroSaveBagItem
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Anchor = 0;

	UPROPERTY()
	FItemInstance Item;
};

/**
 * 编辑器测试用的英雄存档（只在编辑器里读写，打包版本不存盘，见 UHeroSaveSubsystem）。
 * 只存英雄本身：等级经验、技能栏与符文、装备、背包、金币、血瓶。不存任何场景信息（关卡、怪物、掉落）。
 */
UCLASS()
class BASIC_TPS_API UHeroSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	int32 Version = 1;

	UPROPERTY()
	int32 Level = 1;

	UPROPERTY()
	int32 LevelExp = 0;

	/** 下标 = 技能槽，值 = 技能 ID（0 = 空槽） */
	UPROPERTY()
	TArray<int32> EquippedSkillSlots;

	/** 技能 ID → 已加等级 */
	UPROPERTY()
	TMap<int32, int32> SkillLevels;

	/** 已花技能点学习的技能符文 */
	UPROPERTY()
	TArray<FName> LearnedSkillRunes;

	/** 技能 ID → 当前激活的符文 */
	UPROPERTY()
	TMap<int32, FName> ActiveSkillRunes;

	/** 是否存过道具（还没生成过背包时为 false，读档时照常发起手装备） */
	UPROPERTY()
	bool bHasItems = false;

	UPROPERTY()
	int32 Gold = 0;

	UPROPERTY()
	TArray<FHeroSaveBagItem> BagItems;

	/** 下标 = EEquipSlot */
	UPROPERTY()
	TArray<FItemInstance> Equipment;

	/** -1 = 没记录过（按满瓶） */
	UPROPERTY()
	int32 PotionCharges = -1;

	/** 已完结主线任务的关卡（多次刷图不再触发任务） */
	UPROPERTY()
	TArray<FName> CompletedQuestLevels;
};
