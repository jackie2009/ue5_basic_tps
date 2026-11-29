#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CombatStatusComponent.generated.h"

class ACombatCharacter;

/**
 * 元素状态与毒（《04_战斗属性与伤害公式_概念设计》第三、五节）。
 * - 灼烧：持续掉血（火焰伤害触发）
 * - 冰缓：减速，短时间内叠满后冻结；Boss 只减速不冻结（冰霜伤害触发）
 * - 中毒：削弱体力恢复与伤害输出，不直接掉血（怪物“命中施毒几率”触发）
 * 闪电连锁在 UCombatCalculator::PostDamageProcess 里结算，不在本组件。
 *
 * 计时一律用世界时间，不受角色自身 CustomTimeDilation（冰缓/冻结）的影响。
 * 减速与冻结通过角色的 CustomTimeDilation 实现，移动、动画、AI 一起变慢。
 * 所有数值都是设计文档里的示例数值，可在角色蓝图的 Details 面板调整。
 */
UCLASS(ClassGroup = (Combat))
class BASIC_TPS_API UCombatStatusComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCombatStatusComponent();

	// ==================== 灼烧 ====================
	/** 灼烧总伤害 = 这次命中火焰部分伤害 × 本比例 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Burn", meta = (ClampMin = "0.0"))
	float BurnDamageRatio = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Burn", meta = (ClampMin = "0.1"))
	float BurnDuration = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Burn", meta = (ClampMin = "0.05"))
	float BurnTickInterval = 0.5f;

	// ==================== 冰缓 / 冻结 ====================
	/** 冰缓减速百分比（0~90） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Chill", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float ChillSlowPercent = 30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Chill", meta = (ClampMin = "0.1"))
	float ChillDuration = 2.0f;

	/** 冰缓期间累计命中多少次触发冻结 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Chill", meta = (ClampMin = "1"))
	int32 FreezeStacks = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Chill", meta = (ClampMin = "0.1"))
	float FreezeDuration = 1.5f;

	/** 冻结时的时间膨胀（接近 0 = 定住） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Chill", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FreezeTimeDilation = 0.02f;

	// ==================== 中毒 ====================
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Poison", meta = (ClampMin = "0.1"))
	float PoisonDuration = 5.0f;

	/** 中毒时体力恢复速度倍率（0.5 = −50%） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Poison", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PoisonStaminaRegenMultiplier = 0.5f;

	/** 中毒时造成伤害的倍率（0.8 = −20%） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Poison", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PoisonOutputMultiplier = 0.8f;

	// ==================== 闪电连锁（作为攻击方时生效） ====================
	/** 连锁跳几个附近敌人 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Chain", meta = (ClampMin = "0"))
	int32 ChainJumps = 2;

	/** 每跳伤害衰减百分比 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Chain", meta = (ClampMin = "0.0", ClampMax = "100.0"))
	float ChainDecayPercent = 30.0f;

	/** 连锁搜索半径（cm，以被命中的敌人为中心） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status|Chain", meta = (ClampMin = "0.0"))
	float ChainRadius = 600.0f;

	// ==================== 施加状态 ====================
	/** 施加灼烧；新灼烧每秒伤害不低于当前灼烧时替换，否则忽略 */
	void ApplyBurn(ACombatCharacter* Instigator, float FireDamage);

	/** 施加冰缓；叠满后冻结（Boss 只刷新减速） */
	void ApplyChill();

	/** 施加中毒；再次中毒刷新时间，不叠层 */
	void ApplyPoison();

	/** 清除全部状态并恢复时间膨胀（死亡时自动调用） */
	UFUNCTION(BlueprintCallable, Category = "Combat|Status")
	void ClearAllStatus();

	UFUNCTION(BlueprintPure, Category = "Combat|Status")
	bool IsBurning() const;

	UFUNCTION(BlueprintPure, Category = "Combat|Status")
	bool IsChilled() const;

	UFUNCTION(BlueprintPure, Category = "Combat|Status")
	bool IsFrozen() const;

	UFUNCTION(BlueprintPure, Category = "Combat|Status")
	bool IsPoisoned() const;

	/** 体力恢复速度倍率（中毒时降低） */
	float GetStaminaRegenMultiplier() const { return IsPoisoned() ? PoisonStaminaRegenMultiplier : 1.0f; }

	/** 造成伤害的倍率（中毒时降低） */
	float GetOutputMultiplier() const { return IsPoisoned() ? PoisonOutputMultiplier : 1.0f; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	ACombatCharacter* GetOwnerCharacter() const;
	double Now() const;
	/** 状态抵抗%：持续时间 ×（1 − 抵抗%），抵抗最多 75% */
	float GetStatusDurationScale() const;
	void UpdateTimeDilation();
	void UpdateTickEnabled();

	TWeakObjectPtr<ACombatCharacter> BurnInstigator;
	double BurnEndTime = -1.0;
	double NextBurnTickTime = -1.0;
	float BurnDamagePerSecond = 0.0f;
	float BurnDamageCarry = 0.0f;

	double ChillEndTime = -1.0;
	double FrozenEndTime = -1.0;
	int32 ChillStackCount = 0;

	double PoisonEndTime = -1.0;

	/** 本组件当前写到角色上的时间膨胀，1 表示没有改动 */
	float AppliedTimeDilation = 1.0f;
};
