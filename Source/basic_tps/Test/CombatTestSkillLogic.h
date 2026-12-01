#pragma once

#include "CoreMinimal.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "CombatTestSkillLogic.generated.h"

/** 仅用于自动化测试的技能逻辑：直接设 DamagePercent / BaseHarm，不走蓝图 */
UCLASS(Transient, NotBlueprintable, Hidden)
class UCombatTestSkillLogic : public USkillLogicBase
{
	GENERATED_BODY()
public:
	static UCombatTestSkillLogic* Make(int32 InDamagePercent, int32 InBaseHarm)
	{
		UCombatTestSkillLogic* Logic = NewObject<UCombatTestSkillLogic>();
		Logic->DamagePercent = InDamagePercent;
		Logic->BaseHarm = InBaseHarm;
		return Logic;
	}
};
