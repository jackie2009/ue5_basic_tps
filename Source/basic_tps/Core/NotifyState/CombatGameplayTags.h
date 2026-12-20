#pragma once
#include "NativeGameplayTags.h"

/**
 * 战斗内核专属标签：在这里定义后，C++ 可以直接用变量名，
 * 且会自动出现在 Project Settings 和所有蓝图下拉菜单中。
 */
namespace FCombatTags
{
	// 定义“技能锁定”标签
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_LockSkill);
	// 定义“移动锁定”标签
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_LockMove);
	// 允许移动但不允许移动打断当前蒙太奇（如旋风斩边转边走）
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_NoMoveCancel);
	// 无敌：带这个标签时不吃任何伤害（跳斩滞空等，由动画通知加减）
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Invulnerable);
	// 霸体：带这个标签时受击正常扣血但不触发受击硬直/动作打断（可由 UANS_CombatActionLock 加减）
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_SuperArmor);
	// 仅供动画蓝图混合局部受击姿势，不占用动作锁。
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_LightHit);
 
}
