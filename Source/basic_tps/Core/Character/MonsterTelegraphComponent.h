// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MonsterTelegraphComponent.generated.h"

class AMagicEffect;
class AMonsterCharacter;
class USceneComponent;
struct FMonsterAttackMove;

/**
 * 怪物不可打断攻击预警与随机过血线反击组件。
 * 将预警表现生成（通过 AMagicEffect 蓝图子类配置，不在 C++ 硬编码灯光/曲线/素材路径）
 * 与出生随机血线过线必出霸体重招机制从 AMonsterCharacter 中解耦出来。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class BASIC_TPS_API UMonsterTelegraphComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMonsterTelegraphComponent();

	/** 不可打断攻击预警表现蓝图（AMagicEffect 子类，内配星芒/粒子、点光源颜色与强度、曲线和音效） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Telegraph", meta = (DisplayName = "预警特效蓝图（MagicEffect）"))
	TSubclassOf<AMagicEffect> TelegraphEffectClass;

	/** 指定武器尖端插槽名（留空时自动查找手持武器模型最远端，无武器则回退右手骨骼） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Telegraph", meta = (DisplayName = "预警挂点名（留空自动定位武器尖端）"))
	FName TelegraphWeaponSocket = NAME_None;

	/** 出生随机血线阈值下限：HP 从 MaxHP × 随机阈值 以上跌到以下时，必然触发一次不可打断闪光重招（0 = 关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Telegraph|Threshold", meta = (DisplayName = "血线触发霸体反击下限", ClampMin = "0.0", ClampMax = "1.0"))
	float HpThresholdMin = 0.4f;

	/** 出生随机血线阈值上限（默认 0.4～0.8 随机，避免背板与站桩无脑连砍致死） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Telegraph|Threshold", meta = (DisplayName = "血线触发霸体反击上限", ClampMin = "0.0", ClampMax = "1.0"))
	float HpThresholdMax = 0.8f;

	/** 韧性反击霸体招式未配蓄力时补足的短顿挫时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Telegraph|Windup", meta = (DisplayName = "反击霸体兜底前摇（秒）", ClampMin = "0.0"))
	float FallbackCounterWindupDuration = 0.18f;

	/** 韧性反击霸体兜底前摇播速倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Telegraph|Windup", meta = (DisplayName = "反击霸体兜底前摇播速", ClampMin = "0.1", ClampMax = "1.0"))
	float FallbackCounterWindupPlayRate = 0.55f;

	/** 是否有待释放的血线必出霸体招 */
	UFUNCTION(BlueprintPure, Category = "Telegraph")
	bool HasPendingThresholdMove() const { return bPendingThresholdTelegraph; }

	/**
	 * 为待发血线重招按当前距离选一招（严格校验 MinRange 与 MaxRange，与 AI TryAttack 规则一致，
	 * 避免近距离误选中带 MinRange 的突进招导致被 TryAttack 反复拒绝）。
	 */
	int32 PickPendingThresholdMove(float Distance) const;

	/**
	 * 受击扣血前调用：若本次伤害将使 HP 首次从随机血线之上跌破至血线之下（且未致死），
	 * 尝试立即硬顶发动不可打断闪光重招；若当前距离不合或受硬控则挂入待发状态。
	 * 返回 true 表示已立刻出手，调用方应跳过本次受击硬直。
	 */
	bool HandleOwnerHurt(float IncomingDamage);

	/**
	 * 招式正式起手时调用：消耗待发血线标记、结算本次招式霸体与前摇减速参数，并在需要时触发预警特效。
	 */
	void NotifyMoveStarted(
		const FMonsterAttackMove& Move,
		bool bFromCounterSuperArmor,
		bool& OutSuperArmor,
		float& InOutWindupDuration,
		float& InOutWindupPlayRate);

	/** 生成并挂载不可打断攻击预警表现（也可供蓝图自定义技能调用） */
	UFUNCTION(BlueprintCallable, Category = "Telegraph")
	void TriggerTelegraph();

	/** 立即清理当前预警表现（死亡、被打断、EndPlay 时调用） */
	UFUNCTION(BlueprintCallable, Category = "Telegraph")
	void ClearTelegraph();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	AMonsterCharacter* GetMonsterOwner() const;
	int32 FindTelegraphMove(
		const AMonsterCharacter* Monster,
		float Distance,
		bool bIgnoreDistance,
		float MinRangeSlack,
		float MaxRangeSlack) const;
	void ResolveWeaponTipAttachment(
		const AMonsterCharacter* Monster,
		USceneComponent*& OutParent,
		FName& OutSocket,
		FVector& OutRelativeOffset) const;

	float HpThresholdRatio = -1.0f;
	bool bHpThresholdTriggered = false;
	bool bPendingThresholdTelegraph = false;
	TWeakObjectPtr<AMagicEffect> ActiveTelegraphEffect;
};
