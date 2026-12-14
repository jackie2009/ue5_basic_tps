#pragma once

#include "CoreMinimal.h"
#include "Data/ItemSystemTypes.h"
#include "EquipmentPassive.generated.h"

class USkillLogicBase;

UENUM(BlueprintType)
enum class EEquipmentTrigger : uint8
{
	Hit UMETA(DisplayName = "命中目标"),
	WeaponAttack UMETA(DisplayName = "武器攻击"),
	TakeHit UMETA(DisplayName = "被命中"),
	Jump UMETA(DisplayName = "跳跃"),
	ShieldAttack UMETA(DisplayName = "盾牌攻击")
};

/** 装备只保存稳定的 ID。触发规则和独立技能蓝图在技能配置表中维护。 */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FEquipmentPassive
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName ID;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (DisplayName = "精良"))
	bool bSuperior = false;

	/** 填底材部位，两个戒指位共用 Finger1。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TArray<EEquipSlot> Slots;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EEquipmentTrigger Trigger = EEquipmentTrigger::Hit;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "100", Units = "Percent"))
	float Chance = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", Units = "s"))
	float Cooldown = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSubclassOf<USkillLogicBase> SkillClass;
};
