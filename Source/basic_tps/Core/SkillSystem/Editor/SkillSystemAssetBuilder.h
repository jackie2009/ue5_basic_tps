#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SkillSystemAssetBuilder.generated.h"

/**
 * 技能系统编辑器资产生成与校验工具：
 * 1. 生成 /Game/Data/Skill/DA_SkillSystemConfig（策划可视化配置 4 键位与经验曲线）
 * 2. 生成 3 个正式 UMG 控件蓝图：
 *    - /Game/UI/Skill/WBP_SkillSlotTab
 *    - /Game/UI/Skill/WBP_SkillNodeCard
 *    - /Game/UI/Skill/WBP_SkillScreen
 */
UCLASS()
class BASIC_TPS_API USkillSystemAssetBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Editor")
	static bool BuildAllSkillSystemAssets();

	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Editor")
	static bool VerifySkillSystemWBPAssets();

	/** 检查普通攻击蓝图与蒙太奇通知、以及 SSH_Attack_15_Seq 组件空间挥剑速度 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Editor")
	static void InspectNormalAttackReference();

	/** 创建重击技能（ID=100004）：SSH_Attack_15_Seq_Montage + BP_SKLG_HeavyStrike(300%/无元素/1怒气) + 写入 SkillBaseVo 与 DA_SkillSystemConfig */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Editor")
	static bool BuildHeavyStrikeSkillAssets();

	/** 创建/无损更新角色升级与暗黑3 式技能系统资产（DT_CharacterLevel、WBP_SkillRuneCard、WBP_SkillScreen、WBP_CombatCharater、WBP_HUD_SkillSlot、DA_SkillSystemConfig） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Editor")
	static bool BuildCharacterLevelAndSkillV5Assets();

	/** 更新技能目录与每级加成，并校验现有技能界面蓝图 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Editor")
	static bool BuildD2SkillTreeAssets();
};
