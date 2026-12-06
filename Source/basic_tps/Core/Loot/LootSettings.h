#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "LootSettings.generated.h"

class AExpOrbActor;
class ALootPickupActor;
class USoundBase;

/** Project Settings > Game > Loot */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Loot"))
class BASIC_TPS_API ULootSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 全游戏通用的地面掉落物蓝图（怪物掉落、宝箱、调试命令 Loot.SpawnHere 都用它） */
	UPROPERTY(Config, EditAnywhere, Category = "Visual", meta = (DisplayName = "通用掉落物蓝图 (BP_Loot)"))
	TSoftClassPtr<ALootPickupActor> PickupActorClass =
		TSoftClassPtr<ALootPickupActor>(FSoftObjectPath(TEXT("/Game/Items/Loots/BP_Loot.BP_Loot_C")));

	/** 技能经验球蓝图（怪物击杀爆出经验球，靠近自动磁吸） */
	UPROPERTY(Config, EditAnywhere, Category = "ExpOrb", meta = (DisplayName = "技能经验球蓝图 (BP_ExpOrb)"))
	TSoftClassPtr<AExpOrbActor> ExpOrbActorClass =
		TSoftClassPtr<AExpOrbActor>(FSoftObjectPath(TEXT("/Game/Items/Loots/ExpOrb/BP_ExpOrb.BP_ExpOrb_C")));

	/** 经验球开始磁吸的触发半径（cm） */
	UPROPERTY(Config, EditAnywhere, Category = "ExpOrb", meta = (DisplayName = "经验球磁吸半径 (cm)", ClampMin = "80.0", ClampMax = "2500.0"))
	float ExpOrbMagnetRadius = 460.0f;

	/** 经验球被吸收的判定半径（cm） */
	UPROPERTY(Config, EditAnywhere, Category = "ExpOrb", meta = (DisplayName = "经验球吸收半径 (cm)", ClampMin = "20.0", ClampMax = "200.0"))
	float ExpOrbAbsorbRadius = 58.0f;

	/** 经验球爆出音效（每只怪物死亡播放一次） */
	UPROPERTY(Config, EditAnywhere, Category = "ExpOrb", meta = (DisplayName = "经验球爆出音效"))
	TSoftObjectPtr<USoundBase> ExpOrbSpawnSound =
		TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Items/Loots/ExpOrb/SFX_ExpOrb_Spawn.SFX_ExpOrb_Spawn")));

	/** 经验球吸收音效（连吸时自动按五声音阶升调） */
	UPROPERTY(Config, EditAnywhere, Category = "ExpOrb", meta = (DisplayName = "经验球吸收音效"))
	TSoftObjectPtr<USoundBase> ExpOrbPickupSound =
		TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Items/Loots/ExpOrb/SFX_ExpOrb_Pickup.SFX_ExpOrb_Pickup")));

	/** 金币球蓝图（复用经验球磁吸体系，替换为立体旋转金币材质与暖金光效） */
	UPROPERTY(Config, EditAnywhere, Category = "GoldOrb", meta = (DisplayName = "金币掉落蓝图 (BP_GoldOrb)"))
	TSoftClassPtr<AExpOrbActor> GoldOrbActorClass =
		TSoftClassPtr<AExpOrbActor>(FSoftObjectPath(TEXT("/Game/Items/Loots/GoldOrb/BP_GoldOrb.BP_GoldOrb_C")));

	/** 金币爆出音效 */
	UPROPERTY(Config, EditAnywhere, Category = "GoldOrb", meta = (DisplayName = "金币爆出音效"))
	TSoftObjectPtr<USoundBase> GoldOrbSpawnSound =
		TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Items/Loots/GoldOrb/SFX_GoldOrb_Spawn.SFX_GoldOrb_Spawn")));

	/** 金币吸收音效（连吸清脆金属升调） */
	UPROPERTY(Config, EditAnywhere, Category = "GoldOrb", meta = (DisplayName = "金币吸收音效"))
	TSoftObjectPtr<USoundBase> GoldOrbPickupSound =
		TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Items/Loots/GoldOrb/SFX_GoldOrb_Pickup.SFX_GoldOrb_Pickup")));
};
