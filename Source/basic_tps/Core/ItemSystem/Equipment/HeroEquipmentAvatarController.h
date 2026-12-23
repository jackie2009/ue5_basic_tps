#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "HeroEquipmentAvatarController.generated.h"

class AActor;
class APawn;
class APlayerController;
class UEquipmentComponent;
class UWorld;

/**
 * 角色装备外观控制器：
 * 监听装备栏（主手武器 / 副手盾牌）变更与玩家控制器换体（重生），
 * 按 ItemBase.csv 的 Avatar 字段从 /Game/Items/Weapons/RT_Resources 动态加载并挂载武器与盾牌蓝图。
 */
UCLASS()
class BASIC_TPS_API UHeroEquipmentAvatarController : public UObject
{
	GENERATED_BODY()

public:
	void Bind(UEquipmentComponent* InEquipment, APlayerController* InPC);
	void SyncAllAvatars();

private:
	UFUNCTION()
	void HandleEquipmentChanged();

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	void HandleWorldBeginPlay();
	void EnsureDeferredBeginPlaySync();
	void ClearWorldBeginPlayBinding();

	void ApplyMainHandAvatar(int32 MainID);
	void ApplySubHandAvatar(int32 SubID);
	bool FindHeroMeleeWeapon(APawn* Hero, UClass* HintWeaponClass, int64& OutWeaponType, AActor*& OutWeapon) const;
	bool SwapHeroMeleeWeapon(UClass* NewClass, int64 TargetWeaponType);
	bool SetHeroMeleeWeaponHidden(bool bHidden);
	bool SwapHeroShield(UClass* NewClass);
	void DestroySpawnedShield();

	UPROPERTY()
	TObjectPtr<UEquipmentComponent> Equipment;

	TWeakObjectPtr<APlayerController> PC;
	TWeakObjectPtr<UWorld> BoundWorld;
	FDelegateHandle WorldBeginPlayHandle;
	TWeakObjectPtr<AActor> SpawnedShieldActor;
	int32 LastAppliedMainHandID = INDEX_NONE;
	int32 LastAppliedSubHandID = INDEX_NONE;
};
