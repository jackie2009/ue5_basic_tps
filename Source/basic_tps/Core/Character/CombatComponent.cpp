// Fill out your copyright notice in the Description page of Project Settings.


#include "CombatComponent.h"

#include "BuffComponent.h"
#include "CombatCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Presentation/DamagePopUpSystem.h"
#include "basic_tps/Core/Effect/BuffLogicBase.h"
#include "basic_tps/Core/Effect/FVfxSpawnConfig.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "basic_tps/Core/Utils/CombatCalculator.h"


// Sets default values for this component's properties
UCombatComponent::UCombatComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = false;

	// ...
}


// Called when the game starts
void UCombatComponent::BeginPlay()
{
	Super::BeginPlay();

	// ...
	
}


void UCombatComponent::TryHurtTarget(ACombatCharacter* Target, const FEffectContext &  EffectContext)
{
	if (Target==nullptr) return;
	auto skillBaseVoPtr=EffectContext.SkillBaseVo;
	if (skillBaseVoPtr==nullptr)return;
	auto attacker=Cast<ACombatCharacter>(GetOwner());
	 
	auto rst=UCombatCalculator::DamagePipeline(attacker,Target,EffectContext);
 
	Target->BuffComp->BroadcastOnTakeDamage(rst);
	  
	
}
void UCombatComponent::HandleHurt( int FinalDamage,ACombatCharacter * From)
{
	FCombatResult Result;
	Result.FinalDamage=FinalDamage;
	Result.Attacker=From;
	Result.Victim=Cast<ACombatCharacter>(GetOwner());
	HandleHurt(Result);
}
void UCombatComponent::HandleHurt( FCombatResult& Result)
{
	auto character=Cast<ACombatCharacter>(GetOwner());
	if (character->IsAlive()==false)return;
	if (Result.bIsMiss)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Combat] Miss on %s"), *character->GetName());
		return;
	}
	if (Result.bIsBlock)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Combat] Block on %s"), *character->GetName());
	}
	if (Result.bIsDeathBlow)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Combat] DeathBlow on %s"), *character->GetName());
	}
	if (Result.bIsCritical)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Combat] Critical on %s"), *character->GetName());
	}
	if (Result.FinalDamage>0)
	{
		Result.FinalDamage=FMath::Min(Result.FinalDamage,character->CharacterDataComp->GetCurrentHP());
	   // 附加伤害（闪电连锁等）和 Buff 周期作用里的伤害（灼烧每跳）不播受击动作，不打断
	   const bool bHitReact = !Result.Calc.bIsExtraDamage && NoHitReactDepth == 0;
	   // 统一弹出写实中世纪伤害飘字（区分暴击、三元素、灼烧 DoT、连锁、玩家受击、格挡）
	   UDamagePopUpSubsystem::SpawnFromCombatResult(character, Result);
	   character->SelfOnHurt(Result.FinalDamage, FVector::Zero(), bHitReact);
	}
	// 通知蓝图显示伤害数字、播受击动画
	
	

	//   增加仇恨
	if (Result.Attacker&&Result.FinalDamage>0)
	{
		AddAggro(Result.Attacker, FMath::Max(1, Result.FinalDamage));
	}
	// 1. 调用属性组件扣血
	character->CharacterDataComp->CostCurrentHP(Result.FinalDamage);
	 
	if (character->IsAlive()==false)
	{
		character->SelfOnDead();
	}
	 
	// 3. 触发受击反馈 (声音、特效、动画)
	// 这里建议通过派发事件或调用接口处理，保持组件纯粹
}

void UCombatComponent::AddAggro(ACombatCharacter* Target, int32 Amount)
{
 
	if (!Cast<ACombatCharacter>(GetOwner())->IsAlive())return;
	if (!Target) return;
    
	int32& CurrentAggro = AggroTargets.FindOrAdd(Target);
	CurrentAggro += Amount;
}

// 在你的技能执行类或角色类中
USceneComponent* UCombatComponent::GetEffectAttachSource(FName SocketName)
{
	auto character = Cast<ACombatCharacter>(GetOwner());
	// 1. 先在角色自身的 Mesh 上找
	if (character->GetMesh()->DoesSocketExist(SocketName))
	{
		return character->GetMesh();
	}


	if (character->CurrentWeaponMesh && character->CurrentWeaponMesh->DoesSocketExist(SocketName))
	{
		return character->CurrentWeaponMesh;
	}


	return character->GetMesh();
}
