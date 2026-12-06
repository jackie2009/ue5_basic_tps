#include "AN_SkillAreaHit.h"

#include "Components/SkeletalMeshComponent.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "SkillAreaHit.h"

void UAN_SkillAreaHit::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	ACombatCharacter* Owner = MeshComp ? Cast<ACombatCharacter>(MeshComp->GetOwner()) : nullptr;
	if (!Owner || !Owner->GetWorld() || !Owner->GetWorld()->IsGameWorld()) return;

	const FVector Center = Owner->GetActorLocation() + Owner->GetActorForwardVector() * ForwardOffset;
	// 技能分支可以放大范围（“范围命中半径加成%”）
	const USkillLogicBase* Logic = Owner->SkillComp ? Owner->SkillComp->ActiveSkillLogic.Get() : nullptr;
	const float RadiusScale = 1.0f + (IsValid(Logic) ? FMath::Max(0, Logic->AreaRadiusPercent) : 0) / 100.0f;
	const int32 Hits = SkillAreaHit::HitAround(Owner, Center, Radius * RadiusScale);
	if (Hits > 0 && RageOnHit > 0.0f)
	{
		if (AHeroCharacter* Hero = Cast<AHeroCharacter>(Owner))
		{
			Hero->AddRage(RageOnHit);
		}
	}
}
