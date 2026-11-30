#pragma once

#include "CoreMinimal.h"
#include "WeaponFireEnchantComponent.h"
#include "WeaponLightningEnchantComponent.generated.h"

/**
 * 暗黑2式闪电武器外观：武器带“附加闪电伤害”时，沿武器轮廓随机迸出环绕刃身的电弧和向外放射的细小分叉，配合快速闪烁的冷白光。
 * 与 Weapon Fire Enchant 走同一套轮廓分析 / 装备栏同步流程，只换默认值（ElementLightning 词缀、NS_WeaponLightning、冷白闪光）。
 * 电弧在组件局部空间模拟，跟随武器朝向，不像火焰那样始终朝上。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent, DisplayName = "Weapon Lightning Enchant"))
class BASIC_TPS_API UWeaponLightningEnchantComponent : public UWeaponFireEnchantComponent
{
	GENERATED_BODY()

public:
	UWeaponLightningEnchantComponent();
};
