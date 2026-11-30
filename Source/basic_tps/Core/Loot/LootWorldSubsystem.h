#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LootWorldSubsystem.generated.h"

class ALootPickupActor;
class FLootPickupInputProcessor;

/**
 * 场景掉落物管理子系统：
 * 1. 监听 F 键（不侵入项目 Enhanced Input），一键拾取玩家附近最近的地面装备。
 * 2. 提供控制台命令：
 *    - Loot.SpawnHere <ProfileId> [Level=35] [MF=0] [BaseGold=1000] 方便 PIE 随时测试爆装表现。
 *    - prop <BaseID> [Quality] [Count=1] GM 直接发指定道具到玩家背包。
 *    - prop.elem ... GM 发一把附加某一种元素伤害的武器（武器只带一种元素），测试元素状态触发。
 */
UCLASS()
class BASIC_TPS_API ULootWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	static ULootWorldSubsystem* Get(const UObject* WorldContext);

	void RegisterPickup(ALootPickupActor* Pickup);
	void UnregisterPickup(ALootPickupActor* Pickup);

	/** 拾取距离玩家最近的可拾取掉落物（默认半径 260cm） */
	UFUNCTION(BlueprintCallable, Category = "Loot")
	bool TryPickupNearestForPlayer(float MaxDistance = 260.0f);

	/** GM 发放指定 BaseID 道具到玩家背包（TargetQuality < 0 时按物品默认 QualityMin 生成） */
	UFUNCTION(BlueprintCallable, Category = "Loot|GM")
	bool GiveItemToPlayerBag(int32 BaseID, int32 TargetQuality = -1, int32 Count = 1);

	/** GM 发放一把附加元素伤害的武器（没有随机词缀，只带指定的附加火焰 / 冰霜 / 闪电伤害点数） */
	UFUNCTION(BlueprintCallable, Category = "Loot|GM")
	bool GiveElementWeaponToPlayerBag(int32 Fire, int32 Ice, int32 Lightning, int32 BaseID = 201);

	/** 供输入预处理调用 */
	bool HandleKeyDown(const FKey& Key, bool bIsRepeat);

private:
	/** 玩家背包：先找玩家控制器上的（没有就创建），再找 Pawn 上的 */
	class UInventoryGridComponent* FindOrCreatePlayerBag() const;

	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();
	void SpawnTestLootAtPlayer(FName ProfileId, int32 MonsterLevel, float MagicFind, int32 BaseGold);

	TArray<TWeakObjectPtr<ALootPickupActor>> ActivePickups;
	TSharedPtr<FLootPickupInputProcessor> InputProcessor;
	TArray<IConsoleObject*> ConsoleCommands;
};
