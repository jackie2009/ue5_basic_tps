// Fill out your copyright notice in the Description page of Project Settings.


#include "CombatComponent.h"

#include "BuffComponent.h"
#include "CombatCharacter.h"
#include "MonsterCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/NotifyState/CombatGameplayTags.h"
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
	const int32 DamageBeforeVictimBuffs = Result.FinalDamage;
	if (IsValid(character->BuffComp))
	{
		character->BuffComp->AdjustFinalDamage(Result);
	}
	Result.Calc.DamageBeforeCommit = Result.FinalDamage;
	const int32 CurrentHP = character->CharacterDataComp->GetCurrentHP();
	Result.bIsDeathBlow = Result.bIsDeathBlow && Result.FinalDamage >= CurrentHP;
	if (Result.bIsDeathBlow)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Combat] DeathBlow on %s"), *character->GetName());
	}
	if (Result.bIsCritical)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Combat] Critical on %s"), *character->GetName());
	}
	const bool bFullyAbsorbed = DamageBeforeVictimBuffs > 0 && Result.FinalDamage == 0;
	if (Result.FinalDamage > 0 || bFullyAbsorbed)
	{
		Result.FinalDamage = FMath::Min(Result.FinalDamage, CurrentHP);
		// 附加伤害、Buff 周期伤害与霸体状态不触发受击硬直/打断，全部吸收时也沿用原来的受击规则。
		const bool bHasSuperArmor = character->CharacterDataComp && character->CharacterDataComp->ActionTags.HasTag(FCombatTags::State_SuperArmor);
		const bool bHitReact = !Result.Calc.bIsExtraDamage && NoHitReactDepth == 0 && !bHasSuperArmor;
		if (bHitReact)
		{
			if (AMonsterCharacter* MonsterVictim = Cast<AMonsterCharacter>(character))
			{
				if (Result.Calc.bBreakGuard) MonsterVictim->RequestBreakGuard();
				if (Result.Calc.bHeavyStagger) MonsterVictim->RequestHeavyStagger();
			}
		}
		if (bFullyAbsorbed)
		{
			FCombatResult FeedbackResult = Result;
			FeedbackResult.Calc.DamageBeforeCommit = DamageBeforeVictimBuffs;
			UDamagePopUpSubsystem::SpawnFromCombatResult(character, FeedbackResult);
		}
		else
		{
			UDamagePopUpSubsystem::SpawnFromCombatResult(character, Result);
		}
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
