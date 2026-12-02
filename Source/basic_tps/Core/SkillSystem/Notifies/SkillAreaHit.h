#pragma once

#include "CoreMinimal.h"

class ACombatCharacter;

/** 技能范围命中：跳斩落地、旋风斩每一圈共用 */
namespace SkillAreaHit
{
	/** 两个角色是否敌对（英雄 / 宠物 对 怪物） */
	bool IsHostile(const ACombatCharacter* A, const ACombatCharacter* B);

	/**
	 * 对 Center 半径 Radius 内、和 Attacker 敌对的存活角色各打一下。
	 * 用 Attacker 当前技能（SkillComp->ActiveSkillLogic）的上下文走 TryHurtTarget → 伤害流水线，
	 * 所以技能倍率、元素状态（技能逻辑蓝图的 PostDamageProcess）都照常生效。返回打中的个数。
	 */
	int32 HitAround(ACombatCharacter* Attacker, const FVector& Center, float Radius);
}
