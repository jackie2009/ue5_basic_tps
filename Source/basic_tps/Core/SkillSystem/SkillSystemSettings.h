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

	/** 进入这个关卡（营地）时清空本局战纹与战纹进度（学会的技能、技能点、槽位精通保留） */
	UPROPERTY(Config, EditAnywhere, Category = "Progression", meta = (DisplayName = "回到此关卡时清空战纹"))
	TSoftObjectPtr<UWorld> CampLevel = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Maps/Camp/Lvl_Camp01.Lvl_Camp01")));

	/** 怪物击杀技能经验倍率（默认 1.0；调试/测试可临时调大） */
	UPROPERTY(Config, EditAnywhere, Category = "Progression", meta = (ClampMin = "0.0", ClampMax = "100.0"))
	float SkillExpMultiplier = 1.0f;

	/** 攒够一次战纹时，附近还有会自己飞过来的经验球 / 金币球，就等它们都吸完再弹三选一；最后一颗吸完后再等这么久（吸收特效播完） */
	UPROPERTY(Config, EditAnywhere, Category = "Progression", meta = (DisplayName = "三选一：吸完球后再等（秒）", ClampMin = "0.0", ClampMax = "2.0"))
	float PickOrbSettleSeconds = 0.3f;

	/** 等球最多等多久，到时间不管还有没有球都弹 */
	UPROPERTY(Config, EditAnywhere, Category = "Progression", meta = (DisplayName = "三选一：等球最长（秒）", ClampMin = "0.0", ClampMax = "10.0"))
	float PickOrbMaxWaitSeconds = 3.0f;

	/** 战纹“首个目标眩晕”用的 Buff（持续时间 = 眩晕秒数） */
	UPROPERTY(Config, EditAnywhere, Category = "WarRune", meta = (DisplayName = "战纹眩晕 Buff"))
	TSoftClassPtr<UBuffLogicBase> StunBuffClass =
		TSoftClassPtr<UBuffLogicBase>(FSoftObjectPath(TEXT("/Game/TableDataExtra/Buffs/BP_BFLG_Stun.BP_BFLG_Stun_C")));

	/** 战纹“命中减速”用的 Buff（Value = 减速%） */
	UPROPERTY(Config, EditAnywhere, Category = "WarRune", meta = (DisplayName = "战纹减速 Buff"))
	TSoftClassPtr<UBuffLogicBase> SlowBuffClass =
		TSoftClassPtr<UBuffLogicBase>(FSoftObjectPath(TEXT("/Game/TableDataExtra/Buffs/BP_BFLG_MoveSlow.BP_BFLG_MoveSlow_C")));
};
