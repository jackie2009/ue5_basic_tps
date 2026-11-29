#pragma once

#include "CoreMinimal.h"
#include "Data/ItemSystemTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "EquipmentStatsLibrary.generated.h"

class UEquipmentComponent;

/**
 * 装备属性汇总（底材属性 + 随机词缀 + 固定额外属性）。
 *
 * 汇总规则（《04_战斗属性与伤害公式_概念设计》）：
 * - Attributes 下标就是统一属性 ID（EItemAffixAttr），可直接加到角色属性上。
 * - 只有一把武器（武器槽 MainHand），盾牌在副手槽。
 * - 武器伤害强化% 只放大这把武器的底材伤害，结果放在 WeaponDamageMin/Max，不进 Attributes。
 * - 防御强化% 只放大这件装备的底材防御；格挡强化% 只放大这件装备的底材格挡。
 * - 非武器部位底材上的攻击（Dc/Dc2）计入攻击力下限/上限。
 */
USTRUCT(BlueprintType)
struct ITEMSYSTEM_API FEquipmentStatSummary
{
	GENERATED_BODY()

	/** 下标 = EItemAffixAttr，长度 = EItemAffixAttr::MAX */
	UPROPERTY(BlueprintReadOnly, Category = "Stats")
	TArray<int32> Attributes;

	/** 武器的底材伤害（已乘武器伤害强化%），没装武器时为 0 */
	UPROPERTY(BlueprintReadOnly, Category = "Stats")
	int32 WeaponDamageMin = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Stats")
	int32 WeaponDamageMax = 0;

	/** 武器的物理子类型（EWeaponPhysType 数值） */
	UPROPERTY(BlueprintReadOnly, Category = "Stats")
	int32 WeaponPhysType = 0;

	/** 装了武器时为 MainHand，没装时为 None */
	UPROPERTY(BlueprintReadOnly, Category = "Stats")
	EEquipSlot ActiveWeaponSlot = EEquipSlot::None;

	FEquipmentStatSummary() { Attributes.SetNumZeroed(static_cast<int32>(EItemAffixAttr::MAX)); }

	int32 Get(EItemAffixAttr Attr) const
	{
		const int32 Index = static_cast<int32>(Attr);
		return Attributes.IsValidIndex(Index) ? Attributes[Index] : 0;
	}
};

UCLASS()
class ITEMSYSTEM_API UEquipmentStatsLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "ItemSystem|Stats")
	static FEquipmentStatSummary Summarize(const UEquipmentComponent* Equipment);

	/** 查询汇总里的某个属性 */
	UFUNCTION(BlueprintPure, Category = "ItemSystem|Stats")
	static int32 GetSummaryAttribute(const FEquipmentStatSummary& Summary, EItemAffixAttr Attr) { return Summary.Get(Attr); }

	/** 装了武器时返回 MainHand，否则返回 None */
	UFUNCTION(BlueprintPure, Category = "ItemSystem|Stats")
	static EEquipSlot FindActiveWeaponSlot(const UEquipmentComponent* Equipment);
};
