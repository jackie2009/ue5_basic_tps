#include "WeaponLightningEnchantComponent.h"

#include "NiagaraSystem.h"

UWeaponLightningEnchantComponent::UWeaponLightningEnchantComponent()
{
	TrackedAffix = EItemAffixAttr::ElementLightning;
	FireSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/VFX/WeaponFire/NS_WeaponLightning.NS_WeaponLightning")));
	FireSystemReferenceSize = 100.f;
	FireSizeScale = 1.5f;
	bFireUpright = false;
	FireColor = FLinearColor(0.55f, 0.72f, 1.f);
	LightIntensity = 25.f;
	LightFlicker = 0.6f;
	LightFlickerSpeed = 22.f;
}
