#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"
#include "Engine/World.h"
#include "SkillSystemSettings.generated.h"

class UBuffLogicBase;
class USkillSystemConfigDataAsset;
class USkillScreenWidget;

/** Project Settings > Game > Skill System */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Skill System"))
class BASIC_TPS_API USkillSystemSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 技能 4 键位池与经验转技能点配置表 DataAsset */
	UPROPERTY(Config, EditAnywhere, Category = "Config", meta = (DisplayName = "技能系统配置表 (DA_SkillSystemConfig)"))
	TSoftObjectPtr<USkillSystemConfigDataAsset> SkillConfigAsset =
		TSoftObjectPtr<USkillSystemConfigDataAsset>(FSoftObjectPath(TEXT("/Game/Data/Skill/DA_SkillSystemConfig.DA_SkillSystemConfig")));

	/** 技能主界面正式控件蓝图（WBP_SkillScreen，父类 USkillScreenWidget） */
	UPROPERTY(Config, EditAnywhere, Category = "UI", meta = (DisplayName = "技能主界面蓝图 (WBP_SkillScreen)"))
	TSoftClassPtr<USkillScreenWidget> SkillScreenWidgetClass =
		TSoftClassPtr<USkillScreenWidget>(FSoftObjectPath(TEXT("/Game/UI/Skill/WBP_SkillScreen.WBP_SkillScreen_C")));

	/** 打开/关闭技能界面的快捷键（默认 K） */
	UPROPERTY(Config, EditAnywhere, Category = "UI")
	FKey ToggleKey = EKeys::K;

	UPROPERTY(Config, EditAnywhere, Category = "UI")
	int32 ZOrder = 55;

	/** 进入这个关卡（营地）时清空本局的技能、等级与经验 */
	UPROPERTY(Config, EditAnywhere, Category = "Progression", meta = (DisplayName = "回到此关卡时清空技能"))
	TSoftObjectPtr<UWorld> CampLevel = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Maps/Camp/Lvl_Camp01.Lvl_Camp01")));

	/** 怪物击杀技能经验倍率（默认 1.0；调试/测试可临时调大） */
	UPROPERTY(Config, EditAnywhere, Category = "Progression", meta = (ClampMin = "0.0", ClampMax = "100.0"))
	float SkillExpMultiplier = 1.0f;

	/** 技能分支“首个目标眩晕”用的 Buff（持续时间 = 眩晕秒数） */
	UPROPERTY(Config, EditAnywhere, Category = "Branch", meta = (DisplayName = "分支眩晕 Buff"))
	TSoftClassPtr<UBuffLogicBase> StunBuffClass =
		TSoftClassPtr<UBuffLogicBase>(FSoftObjectPath(TEXT("/Game/TableDataExtra/Buffs/BP_BFLG_Stun.BP_BFLG_Stun_C")));

	/** 技能分支“命中减速”用的 Buff（Value = 减速%） */
	UPROPERTY(Config, EditAnywhere, Category = "Branch", meta = (DisplayName = "分支减速 Buff"))
	TSoftClassPtr<UBuffLogicBase> SlowBuffClass =
		TSoftClassPtr<UBuffLogicBase>(FSoftObjectPath(TEXT("/Game/TableDataExtra/Buffs/BP_BFLG_MoveSlow.BP_BFLG_MoveSlow_C")));
};
