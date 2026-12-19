// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
 
#include "CombatCalculator.generated.h"

struct FEffectContext;
struct FCombatResult;
class ACombatCharacter;
class USkillVfxDataAsset;
struct FSkillBaseVo;
/**
 * 
 */
UCLASS()
class BASIC_TPS_API UCombatCalculator : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
	
public:
	static void CaptureAttributeSnapshot( FCombatResult& Result,bool bPureBuffEffect);
	static void PreDamageProcess(FCombatResult& Result, float ExtraCrit = 0.f);
	static void EvaluateCoreFormula( FCombatResult& Result);
	static void AdjustFinalDamage( FCombatResult& Result);
	static void CommitActualDamage( FCombatResult& Result);
	static void PostDamageProcess( FCombatResult& Result, bool bVictimAliveBeforeHit = true);

	/**
	 * 附加伤害（闪电连锁、灼烧）：不走完整伤害流程，不产怒气、不回血、不再触发状态。
	 * Element 为 DamageElementEnum 下标时按受击方对应抗性减免；-1 表示不减免（例如已减免过的灼烧）。
	 * 返回真实扣掉的血量。
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat", meta=(DefaultToSelf="SourceObject", HidePin="SourceObject"))
	static int32 ApplyExtraDamage(ACombatCharacter* Attacker, ACombatCharacter* Victim, int32 Element, float RawDamage, UObject* SourceObject = nullptr, float SplashRadius = 0.f);

	/**
	 * 闪电连锁（蓝图在“元素状态判定(闪电)”为真时按需调用）：从 Origin 跳到附近敌人，每跳衰减。
	 * LightningDamage 传判定给出的值（这一下的闪电伤害）。连锁伤害是附加伤害。返回打中的目标数。
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	static int32 TriggerLightningChain(ACombatCharacter* Attacker, ACombatCharacter* Origin, float LightningDamage,
		int32 Jumps = 2, float DecayPercent = 30.0f, float Radius = 600.0f);

	/** 受击方对某元素的有效抗性：对应抗性 + 全元素抗性，限制在 −100 ~ 75 */
	static float GetEffectiveResist(const ACombatCharacter* Victim, int32 Element);

	/** 护甲公式的 K：4 + 7 × 区域等级 */
	static float GetArmorK(int32 EncounterLevel);

	/** 输出倍率下限：体力区倍率 × 中毒倍率 不低于这个值（防恶性循环） */
	static constexpr float MinOutputMultiplier = 0.5f;

	/**  伤害流程总入口，包含 预处理 基础伤害 后处理等 全套计算的流水线。普通的持续性buff放这个后面添加
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	static FCombatResult DamagePipeline(ACombatCharacter* Attacker, ACombatCharacter* Defencer, const FEffectContext& EffectContext);

 
	

private:
	/** 内部逻辑函数也改用 Result 传递状态 */
	static void InternalCalMultiHurt(FCombatResult& OutResult, ACombatCharacter* Attacker, ACombatCharacter* Defencer, const FSkillBaseVo& SkillVo, int32 SkillAttack);
};