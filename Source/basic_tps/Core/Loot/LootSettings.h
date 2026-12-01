#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "LootSettings.generated.h"

class ALootPickupActor;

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
};
