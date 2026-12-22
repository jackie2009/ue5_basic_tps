// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "basic_tps/Core/Effect/FVfxSpawnConfig.h"

#include "Components/ActorComponent.h"
#include "SkillComponent.generated.h"

class AMagicEffect;
class USkillVfxDataAsset;
struct FCombatResult;
class ACombatCharacter;
class AHeroCharacter;
class UAnimMontage;
USTRUCT(BlueprintType)
struct FSkillChargeState {
	GENERATED_BODY() // 必须加这个，用来注入反射代码
	int32 MaxCharges ;
	float RechargeDuration;
    
	// 关键：记录上一次充能彻底清零或消耗时的起始参考时间
	float LastRechargeStartTime;
	// 默认构造函数
	FSkillChargeState() : MaxCharges(1), RechargeDuration(5.0f), LastRechargeStartTime(0.0f) {}

	// 自定义构造函数
	FSkillChargeState(int32 InMax, float InCD, float InTime) 
		: MaxCharges(InMax), RechargeDuration(InCD), LastRechargeStartTime(InTime) {}
};
 
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class BASIC_TPS_API USkillComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	USkillComponent();

	
protected:
	// Called when the game starts
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	
public:
	 
 
	UPROPERTY(BlueprintReadOnly,Category = "Combat")
	TObjectPtr<USkillLogicBase> ActiveSkillLogic;
	


	UFUNCTION(BlueprintCallable, Category = "Combat",meta=(ExpandBoolAsExecs="ReturnValue"))
    /** ReservedLevel：兼容旧蓝图引脚，技能没有等级和槽位精通，内部忽略 */
    bool  UseSkill(   int32 SkillID,int32 CurrentWeaponType,int32 ReservedLevel=0,ACombatCharacter* TryToTarget=nullptr);

	/** 立即让指定技能进入一次自身冷却（战斗中切换同槽技能时调用，防止切技能刷 CD） */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void StartSkillCooldown(int32 SkillID);

	/** 立即重置指定技能冷却（恢复全部充能） */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void ResetSkillCooldown(int32 SkillID);
 


	// 是否CD可用
	UFUNCTION(BlueprintCallable, Category = "Combat")
	bool IsSkillReady(int32 SkillID) const;
	// 技能自定义施放条件（USkillLogicBase::CanCastSkill，如神圣护盾生命 ≤ 60%），供 HUD 置灰
	UFUNCTION(BlueprintCallable, Category = "Combat")
	bool CanCastSkillNow(int32 SkillID) const;
	UFUNCTION(BlueprintCallable, Category="Combat")
	float GetSkillCDDetails(int32 SkillID,int32& OutCharges) const;
	/** HUD 用：冷却剩余比例（1 = 刚放完，0 = 至少有一次可用） */
	UFUNCTION(BlueprintPure, Category="Combat")
	float GetSkillCooldownFraction(int32 SkillID) const;

	/** 武器技能返回英雄身上的逻辑实例，其余返回技能逻辑蓝图类的 CDO（UseSkill 再据此 NewObject） */
	USkillLogicBase* FindSkillLogicTemplate(const struct FSkillBaseVo* SkillVo, int32 CurrentWeaponType) const;

	/** 技能表 skillVisualDataID 指向的技能逻辑蓝图类默认对象（“weapon” 普攻没有固定蓝图，返回空） */
	static USkillLogicBase* LoadSkillLogicCDO(const struct FSkillBaseVo* SkillVo);
	void TrackField(AMagicEffect* Field);
	bool IsInsideField() const;
private:
	TArray<TWeakObjectPtr<AMagicEffect>> ActiveFields;
	bool TryScheduleWeaponAttackPassive(AHeroCharacter* HeroAttacker, ACombatCharacter* PassiveTarget);
	void CancelPendingWeaponAttackPassive();

	UPROPERTY()
	TMap<int32, FSkillChargeState> SkillChargeStateMap;

	UPROPERTY(Transient)
	TWeakObjectPtr<AHeroCharacter> PendingWeaponPassiveHero;
	UPROPERTY(Transient)
	TWeakObjectPtr<ACombatCharacter> PendingWeaponPassiveTarget;
	UPROPERTY(Transient)
	TWeakObjectPtr<const UAnimMontage> PendingWeaponPassiveMontage;
	float PendingWeaponPassiveTriggerTime = 0.0f;
	bool bPendingWeaponAttackPassive = false;
};


