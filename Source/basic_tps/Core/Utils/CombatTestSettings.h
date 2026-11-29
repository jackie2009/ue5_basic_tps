#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "CombatTestSettings.generated.h"

/**
 * 开发期的全局测试开关（Project Settings > Game > Combat Test）。
 * 数值测试阶段让伤害可复现；项目后期数据定稿后再关掉，放开随机。
 */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "Combat Test"))
class BASIC_TPS_API UCombatTestSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/**
	 * 伤害不走随机：武器伤害、攻击力都取（最小 + 最大）÷ 2，英雄和怪物都一样。
	 * 开发期默认打开；数据测试完毕后关掉，恢复在最小～最大之间随机。
	 */
	UPROPERTY(config, EditAnywhere, BlueprintReadOnly, Category = "Damage", meta = (DisplayName = "伤害取平均值（不随机）"))
	bool bUseAverageDamage = true;

	static const UCombatTestSettings* Get() { return GetDefault<UCombatTestSettings>(); }
};
