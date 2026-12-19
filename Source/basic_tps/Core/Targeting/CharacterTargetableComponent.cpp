#include "CharacterTargetableComponent.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"

bool UCharacterTargetableComponent::CanBeTargetedBy_Implementation(AActor* Seeker) const
{
	if (!Super::CanBeTargetedBy_Implementation(Seeker)) return false;
	const auto* Target = Cast<ACombatCharacter>(GetOwner());
	const auto* Source = Cast<ACombatCharacter>(Seeker);
	if (!Target || !Source || !Target->IsAlive() || !Source->IsAlive()
		|| !Target->CharacterDataComp || !Source->CharacterDataComp) return false;
	return AreCombatFactionsHostile(Source->CharacterDataComp->Faction, Target->CharacterDataComp->Faction);
}
