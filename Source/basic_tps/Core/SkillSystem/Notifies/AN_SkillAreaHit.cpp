#include "AN_SkillAreaHit.h"

#include "Components/SkeletalMeshComponent.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "SkillAreaHit.h"

void UAN_SkillAreaHit::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	ACombatCharacter* Owner = MeshComp ? Cast<ACombatCharacter>(MeshComp->GetOwner()) : nullptr;
	if (!Owner || !Owner->GetWorld() || !Owner->GetWorld()->IsGameWorld()) return;

	const FVector Center = Owner->GetActorLocation() + Owner->GetActorForwardVector() * ForwardOffset;
	const int32 Hits = SkillAreaHit::HitAround(Owner, Center, Radius);
	if (Hits > 0 && RageOnHit > 0.0f)
	{
		if (AHeroCharacter* Hero = Cast<AHeroCharacter>(Owner))
		{
			Hero->AddRage(RageOnHit);
		}
	}
}
