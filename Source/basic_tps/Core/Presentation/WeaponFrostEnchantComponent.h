#pragma once

#include "CoreMinimal.h"
#include "WeaponFireEnchantComponent.h"
#include "WeaponFrostEnchantComponent.generated.h"

/**
 * 暗黑2式冰霜武器外观：武器带“附加冰冷伤害”时，沿武器轮廓冒寒气、冰晶闪点和环绕的霜雾丝带，刃身泛蓝光。
 * 与 Weapon Fire Enchant 走同一套轮廓分析 / 装备栏同步流程，只换默认值（ElementIce 词缀、NS_WeaponFrost、冷色光）。
 * 两个组件可以同时挂在 BP_WeaponBase 上，各自跟随自己的词缀。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent, DisplayName = "Weapon Frost Enchant"))
class BASIC_TPS_API UWeaponFrostEnchantComponent : public UWeaponFireEnchantComponent
{
	GENERATED_BODY()

public:
	UWeaponFrostEnchantComponent();
};
