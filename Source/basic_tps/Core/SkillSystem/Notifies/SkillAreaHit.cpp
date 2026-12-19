#include "SkillAreaHit.h"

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
		const ECombatFaction FA = A->CharacterDataComp->Faction;
		const ECombatFaction FB = B->CharacterDataComp->Faction;
		const bool bAAllied = FA == ECombatFaction::Hero || FA == ECombatFaction::Pet;
		const bool bBAllied = FB == ECombatFaction::Hero || FB == ECombatFaction::Pet;
		return (bAAllied && FB == ECombatFaction::Monster) || (FA == ECombatFaction::Monster && bBAllied);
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

		TSet<ACombatCharacter*> Victims;
		for (const FOverlapResult& O : Overlaps)
		{
			ACombatCharacter* Victim = Cast<ACombatCharacter>(O.GetActor());
			if (IsValid(Victim) && Victim->IsAlive() && IsHostile(Attacker, Victim))
			{
				Victims.Add(Victim);
			}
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
