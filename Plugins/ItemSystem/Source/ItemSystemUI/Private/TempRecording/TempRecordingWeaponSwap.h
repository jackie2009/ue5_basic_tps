#pragma once

// ============================================================================
// 装备栏主手武器变更时，按 UItemSystemUISettings::WeaponVisualsAsset（DA_WeaponVisuals）
// 中的 ItemID -> TSoftClassPtr 映射切换英雄近战武器蓝图。
// 通过反射调用 BP_Hero 现有的 Equip / UpdateCurrentWeapon，不改任何蓝图，也不编译期依赖战斗模块。
// ============================================================================

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TempRecordingWeaponSwap.generated.h"

class UEquipmentComponent;
class APlayerController;

UCLASS()
class UTempRecordingWeaponSwap : public UObject
{
	GENERATED_BODY()

public:
	void Bind(UEquipmentComponent* InEquipment, APlayerController* InPC);

private:
	UFUNCTION()
	void HandleEquipmentChanged();

	void SwapHeroMeleeWeapon(UClass* NewClass);

	UPROPERTY()
	TObjectPtr<UEquipmentComponent> Equipment;

	TWeakObjectPtr<APlayerController> PC;
	int32 LastAppliedID = 0;
};
