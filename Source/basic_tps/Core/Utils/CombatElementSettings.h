#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "CombatElementSettings.generated.h"

/**
 * 元素状态的规则（Project Settings > Game > Combat Element）。
 * C++ 只做判定和数值：是否触发、持续时间、Buff 的值；具体加哪个 Buff、Buff 怎么表现，由技能逻辑蓝图（SKLG）和 Buff 蓝图（BFLG）负责。
 *
 * - 火焰 = 暗黑2的毒：火焰伤害不算进这一下，100% 转成灼烧，持续时间内总伤害 = 减抗后的火焰伤害。
 * - 元素状态都是“有就必定触发”：有火焰就灼烧、有冰霜就冰缓（够大就冻结）、有闪电就判定为“闪电”（连不连锁由蓝图决定）。毒看攻击方“命中施毒几率%”。
 * - 持续时间：受击方“状态抵抗%”按比例缩短（最多缩短到 0）。
 * - Buff 周期作用的间隔统一是 UBuffComponent::IntervalTickSeconds（1.5 秒）。周期作用里造成的伤害不播受击动作。
 */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "Combat Element"))
class BASIC_TPS_API UCombatElementSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	// ---------------- 火焰：灼烧（必定触发，总伤害 = 减抗后的火焰伤害）
	/** 灼烧持续时间（秒），1.5 秒一跳，6 秒 = 4 跳（参考暗黑2的毒“X 秒内造成 Y 点”）；会向下取整到整跳 */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Burn", meta = (ClampMin = "1.5"))
	float BurnDuration = 6.0f;

	// ---------------- 冰霜：冰缓 / 冻结（必定触发）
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

	// ---------------- 闪电：连锁（必定触发，无 Buff；跳数、衰减、半径是 TriggerLightningChain 的参数）

	// ---------------- 毒（攻击方“命中施毒几率%”，只有锐器物理命中）
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Poison", meta = (ClampMin = "0.1"))
	float PoisonDuration = 5.0f;

	/** 中毒 Buff 的值：输出降低 %（体力恢复降低由 Buff 蓝图自己处理） */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Poison", meta = (ClampMin = "0", ClampMax = "100"))
	int32 PoisonOutputReduce = 20;

	static const UCombatElementSettings* Get() { return GetDefault<UCombatElementSettings>(); }
};
