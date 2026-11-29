#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "CombatElementSettings.generated.h"

/**
 * 元素状态的触发规则（Project Settings > Game > Combat Element）。
 * C++ 只做判定和数值：是否触发、持续时间、Buff 的值，写进 FCombatResult；
 * 具体加哪个 Buff、Buff 怎么表现，由技能逻辑蓝图（SKLG）和 Buff 蓝图（BFLG）负责。
 *
 * - 触发：这一下打出了该元素伤害（毒：锐器物理命中）→ 按几率掷骰。
 * - 持续时间：受击方“状态抵抗%”按比例缩短（最多缩短到 0）。
 * - 闪电只有伤害和连锁判定，没有 Buff。
 */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "Combat Element"))
class BASIC_TPS_API UCombatElementSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	// ---------------- 火焰：灼烧
	/** 带火焰伤害的命中触发灼烧的几率 % */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Burn", meta = (ClampMin = "0", ClampMax = "100"))
	float BurnChance = 35.0f;

	/** 灼烧总伤害 = 这次命中的火焰伤害 × 此百分比 */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Burn", meta = (ClampMin = "0"))
	float BurnDamagePercent = 50.0f;

	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Burn", meta = (ClampMin = "0.1"))
	float BurnDuration = 3.0f;

	/** 每几秒扣一次血，要和灼烧 Buff 蓝图的 tick 一致；每次扣血 = 总伤害 × 间隔 ÷ 持续时间 */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Burn", meta = (ClampMin = "0.1"))
	float BurnTickInterval = 1.0f;

	// ---------------- 冰霜：冰缓 / 冻结
	/** 带冰霜伤害的命中触发冰缓的几率 % */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Chill", meta = (ClampMin = "0", ClampMax = "100"))
	float ChillChance = 50.0f;

	/** 冰缓的限速比例（0.3 = 减速 30%） */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Chill", meta = (ClampMin = "0", ClampMax = "0.99"))
	float ChillSlow = 0.3f;

	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Chill", meta = (ClampMin = "0.1"))
	float ChillDuration = 3.0f;

	/** 一下冰霜伤害达到目标最大生命的此百分比时，直接冻结（限速 1.0）；Boss 不会被冻结 */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Chill", meta = (ClampMin = "0"))
	float FreezeHpPercent = 15.0f;

	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Chill", meta = (ClampMin = "0.1"))
	float FreezeDuration = 1.5f;

	// ---------------- 闪电：连锁（无 Buff）
	/** 带闪电伤害的命中触发连锁的几率 % */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Chain", meta = (ClampMin = "0", ClampMax = "100"))
	float ChainChance = 30.0f;

	// ---------------- 毒（攻击方“命中施毒几率%”，只有锐器物理命中）
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Poison", meta = (ClampMin = "0.1"))
	float PoisonDuration = 5.0f;

	/** 中毒 Buff 的值：输出降低 %（体力恢复降低由 Buff 蓝图自己处理） */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Poison", meta = (ClampMin = "0", ClampMax = "100"))
	int32 PoisonOutputReduce = 20;

	static const UCombatElementSettings* Get() { return GetDefault<UCombatElementSettings>(); }
};
