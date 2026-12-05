#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "WarriorSkillAssetBuilder.generated.h"

/**
 * 战士新技能资产生成（编辑器里执行，可重复执行）：
 *   跳斩 100010：/Game/TableDataExtra/Skills/Warrior/AM_Warrior_LeapStrike + BP_SKLG_LeapStrike（200%，起跳 + 空中下劈 + 落地动作）
 *   旋风斩 100011：/Game/TableDataExtra/Skills/Warrior/AM_Warrior_Whirlwind（开始 / 循环 / 收招三段）+ BP_SKLG_Whirlwind（60% 每下）
 * 两个技能逻辑蓝图都继承 BP_SKLG_Sword_Attack（复用它 PostDamageProcess 里的元素状态处理）。
 * 同时写技能表 SkillBaseVo、英雄怒气消耗覆盖（两个都是 0 怒气）、技能槽位配置 DA_SkillSystemConfig。
 * 结果写到 Saved/WarriorSkillBuild.txt。
 * Python：unreal.WarriorSkillAssetBuilder.build_leap_and_whirlwind_assets()
 */
UCLASS()
class BASIC_TPS_API UWarriorSkillAssetBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Editor")
	static bool BuildLeapAndWhirlwindAssets();

	/** 更新指定蒙太奇里所有 AN_SkillAreaHit 通知的 RageOnHit 数值并保存资产 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Editor")
	static bool SetMontageAreaHitRageOnHit(const FString& MontagePath, float NewRageOnHit);
};
