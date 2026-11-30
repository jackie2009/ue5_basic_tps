#include "WeaponFrostEnchantComponent.h"

#include "Materials/MaterialInterface.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

UWeaponFrostEnchantComponent::UWeaponFrostEnchantComponent()
{
	TrackedAffix = EItemAffixAttr::ElementIce;
	FireSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/VFX/WeaponFire/NS_WeaponFrost.NS_WeaponFrost")));
	FireSystemReferenceSize = 100.f;
	FireSizeScale = 1.5f;
	FireColor = FLinearColor(0.35f, 0.7f, 1.f);
	LightIntensity = 20.f;
	LightFlicker = 0.08f;
	LightFlickerSpeed = 2.f;

	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> FrostOverlay(TEXT("/Game/VFX/WeaponFire/M_WeaponFrostOverlay.M_WeaponFrostOverlay"));
	OverlayMaterial = FrostOverlay.Get();
}
