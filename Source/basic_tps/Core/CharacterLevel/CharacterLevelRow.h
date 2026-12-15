#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "CharacterLevelRow.generated.h"

/**
 * 角色升级逐级配置行（数据表 /Game/TableData/DT_CharacterLevel，规则见 游戏设计/17_角色升级系统设计.md）。
 * 每级单独填写从上一级升到本级所需的单级经验增量，以及升到本级时获得的生命/体质增量（允许为 0）。
 * 技能与技能符文的解锁等级配在各自条目上，不放在本表。
 */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FCharacterLevelRow : public FTableRowBase
{
	GENERATED_BODY()

	/** 目标等级（1 为初始状态，2 起为升级行） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level", meta = (DisplayName = "等级", ClampMin = "1"))
	int32 Level = 1;

	/** 从 Level - 1 升到本级所需的单级经验增量（Lv.1 填 0） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level", meta = (DisplayName = "本级所需经验", ClampMin = "0"))
	int32 ExpRequired = 0;

	/** 升到本级时获得的最大生命值增量（可填 0） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level", meta = (DisplayName = "血量提升", ClampMin = "0"))
	int32 BonusHP = 0;

	/** 升到本级时获得的体质增量：1 点体质 = 体力条正常区容量 +1（可填 0） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level", meta = (DisplayName = "体质提升", ClampMin = "0"))
	int32 BonusConstitution = 0;

	/** 策划备注（不参与计算） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Level", meta = (DisplayName = "备注"))
	FText MilestoneNote;
};
