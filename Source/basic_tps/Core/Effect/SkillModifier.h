#pragma once

#include "CoreMinimal.h"
#include "basic_tps/Core/Data/CombatTypes.h"
#include "SkillModifier.generated.h"

class USkillLogicBase;

/** 一次施放的一项独立效果。每次施放新建，状态由对应蓝图保管。 */
UCLASS(Abstract, Blueprintable, BlueprintType)
class BASIC_TPS_API USkillModifier : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	TObjectPtr<USkillLogicBase> Skill;

	/** 施放已确认，技能上下文已就绪，尚未生成表现或播放蒙太奇。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Skill")
	void OnCast();

	/** 在基础伤害计算之前，沿用本次命中的结果。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Skill")
	void BeforeDamage(UPARAM(ref) FCombatResult& Hit);

	/** 默认与同类加成相加。勾选后在加算组之后独立乘算。 */
	UPROPERTY(EditDefaultsOnly, Category = "Skill", meta = (DisplayName = "独立乘算"))
	bool bMultiplicative = false;

	/** 直接命中的百分比加成，未实现默认返回 0。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Skill")
	float DamageBonusPercent(const FCombatResult& Hit);

	/** 实际扣血后的结果。bKilled 只标记本次直接命中造成的击杀。 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Skill")
	void AfterHit(const FCombatResult& Hit, bool bKilled);
};
