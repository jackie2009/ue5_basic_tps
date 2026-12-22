#include "SkillAreaHit.h"

#include "Algo/Sort.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Character/CombatComponent.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"

namespace SkillAreaHit
{
	bool IsHostile(const ACombatCharacter* A, const ACombatCharacter* B)
	{
		if (!A || !B || !A->CharacterDataComp || !B->CharacterDataComp) return false;
		return AreCombatFactionsHostile(A->CharacterDataComp->Faction, B->CharacterDataComp->Faction);
	}

	int32 HitAround(ACombatCharacter* Attacker, const FVector& Center, float Radius)
	{
		if (!IsValid(Attacker) || !Attacker->IsAlive() || !Attacker->SkillComp || !Attacker->CombatComp || Radius <= 0.0f) return 0;
		USkillLogicBase* Logic = Attacker->SkillComp->ActiveSkillLogic;
		UWorld* World = Attacker->GetWorld();
		if (!IsValid(Logic) || !World || !Logic->InitEffectContext.SkillBaseVo) return 0;

		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(SkillAreaHit), false, Attacker);
		World->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
			FCollisionShape::MakeSphere(Radius), Params);

		TSet<ACombatCharacter*> VictimSet;
		for (const FOverlapResult& O : Overlaps)
		{
			ACombatCharacter* Victim = Cast<ACombatCharacter>(O.GetActor());
			if (IsValid(Victim) && Victim->IsAlive() && IsHostile(Attacker, Victim))
			{
				VictimSet.Add(Victim);
			}
		}
		TArray<ACombatCharacter*> Victims = VictimSet.Array();
		if (Logic->AreaMaxTargets > 0 && Victims.Num() > Logic->AreaMaxTargets)
		{
			Algo::Sort(Victims, [Center](const ACombatCharacter* A, const ACombatCharacter* B)
			{
				return FVector::DistSquared2D(Center, A->GetActorLocation()) < FVector::DistSquared2D(Center, B->GetActorLocation());
			});
			Victims.SetNum(Logic->AreaMaxTargets);
		}
		for (ACombatCharacter* Victim : Victims)
		{
			FEffectContext Ctx = Logic->InitEffectContext;
			Ctx.Instigator = Attacker;
			Ctx.TargetActor = Victim;
			Ctx.SkillLogic = Logic;
			Ctx.bCenterHit = FVector::DistSquared2D(Center, Victim->GetActorLocation()) <= FMath::Square(Radius * .5f);
			Attacker->CombatComp->TryHurtTarget(Victim, Ctx);
		}
		return Victims.Num();
	}
}
