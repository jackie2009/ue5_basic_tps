#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Data/ItemSystemTypes.h"
#include "LootWorldSubsystem.generated.h"

class AExpOrbActor;
class ALootPickupActor;
class FLootPickupInputProcessor;
class USoundBase;
enum class EExpOrbTier : uint8;

/**
 * 场景掉落物管理子系统：
 * 1. 监听 F 键（不侵入项目 Enhanced Input），一键拾取玩家附近最近的地面装备。
 * 2. 提供控制台命令：
 *    - Loot.SpawnHere <ProfileId> [Level=35] [MF=0] [BaseGold=1000] 方便 PIE 随时测试爆装表现。
 *    - prop <BaseID> [Quality] [Count=1] GM 直接发指定道具到玩家背包。
 *    - props <BaseID1> [BaseID2] ... GM 一次性发多个道具到玩家背包（空格隔开多个 ID）。
 *    - prop.elem ... GM 发一把附加某一种元素伤害的武器（武器只带一种元素），测试元素状态触发。
 */
UCLASS()
class BASIC_TPS_API ULootWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	static ULootWorldSubsystem* Get(const UObject* WorldContext);

	void RegisterPickup(ALootPickupActor* Pickup);
	void UnregisterPickup(ALootPickupActor* Pickup);

	/** F 键拾取半径（cm），也是地面装备高亮的范围 */
	static constexpr float PickupRadius = 260.0f;

	/** 拾取距离玩家最近的可拾取掉落物 */
	UFUNCTION(BlueprintCallable, Category = "Loot")
	bool TryPickupNearestForPlayer(float MaxDistance = 260.0f);

	/** 玩家附近（拾取半径内）最近的已落地掉落物，按 F 会捡这件；每帧只算一次 */
	ALootPickupActor* GetFocusedPickup();

	/** 命中屏幕坐标下方的地面掉落物名牌（用于打开背包时鼠标悬停与点击拾取） */
	ALootPickupActor* FindPickupByLabelAt(const FVector2D& ScreenPos) const;

	/** 当前鼠标悬停的地面掉落物（有值时优先生效于 F 键最近高亮） */
	void SetHoveredPickup(ALootPickupActor* Pickup);
	ALootPickupActor* GetHoveredPickup() const;

	/** 把一件道具丢到 Dropper 面前的地上（和怪物掉落一样的地面装备，按 F 能再捡起来）；成功返回 true */
	UFUNCTION(BlueprintCallable, Category = "Loot")
	bool DropItemOnGround(const FItemInstance& Item, AActor* Dropper);

	/** GM 发放指定 BaseID 道具到玩家背包（TargetQuality < 0 时按物品默认 QualityMin 生成） */
	UFUNCTION(BlueprintCallable, Category = "Loot|GM")
	bool GiveItemToPlayerBag(int32 BaseID, int32 TargetQuality = -1, int32 Count = 1);

	/** GM 发放一把附加元素伤害的武器（没有随机词缀，只带指定的附加火焰 / 冰霜 / 闪电伤害点数） */
	UFUNCTION(BlueprintCallable, Category = "Loot|GM")
	bool GiveElementWeaponToPlayerBag(int32 Fire, int32 Ice, int32 Lightning, int32 BaseID = 201);

	/** 在指定位置爆出一簇技能经验球（按经验总量智能拆分为小/中/大三档灵珠，总和严格等于 TotalExp） */
	UFUNCTION(BlueprintCallable, Category = "Loot|ExpOrb")
	int32 SpawnExpOrbs(const FVector& Origin, int32 TotalExp, const AActor* SourceActor = nullptr, AActor* PreferredCollector = nullptr);

	/** 在指定位置爆出一簇金币（复用经验球磁吸体系，按金币量级拆分小/中/大三档立体旋转金币，总和严格等于 TotalGold） */
	UFUNCTION(BlueprintCallable, Category = "Loot|GoldOrb")
	int32 SpawnGoldOrbs(const FVector& Origin, int32 TotalGold, const AActor* SourceActor = nullptr, AActor* PreferredCollector = nullptr);

	/** 经验球吸收时的反馈调度（五声音阶连吸升调音效 + 防音频削波限频） */
	void NotifyExpOrbAbsorbed(EExpOrbTier Tier, const FVector& Location);

	/** 金币吸收时的反馈调度（清脆金属硬币连吸升调音效） */
	void NotifyGoldOrbAbsorbed(EExpOrbTier Tier, const FVector& Location);

	/** 将金币直接入账玩家背包（与 ALootPickupActor 共用 PlayerController/Pawn 上的 UInventoryGridComponent） */
	UFUNCTION(BlueprintCallable, Category = "Loot|GoldOrb")
	bool GrantGoldToPlayer(APawn* Collector, int32 GoldAmount);

	/** 供输入预处理调用 */
	bool HandleKeyDown(const FKey& Key, bool bIsRepeat);

private:
	/** 玩家背包：先找玩家控制器上的（没有就创建），再找 Pawn 上的 */
	class UInventoryGridComponent* FindOrCreatePlayerBag() const;

	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();
	void SpawnTestLootAtPlayer(FName ProfileId, int32 MonsterLevel, float MagicFind, int32 BaseGold);

	ALootPickupActor* FindNearestPickupForPlayer(float MaxDistance);

	TArray<TWeakObjectPtr<ALootPickupActor>> ActivePickups;
	TWeakObjectPtr<ALootPickupActor> FocusedPickup;
	TWeakObjectPtr<ALootPickupActor> HoveredPickup;
	uint64 FocusedFrame = 0;
	TSharedPtr<FLootPickupInputProcessor> InputProcessor;
	TArray<IConsoleObject*> ConsoleCommands;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> CachedOrbSpawnSound = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> CachedOrbPickupSound = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> CachedGoldSpawnSound = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> CachedGoldPickupSound = nullptr;

	bool bLoadedOrbSounds = false;
	double LastOrbPickupTime = -10.0;
	double LastOrbSoundPlayTime = -10.0;
	int32 OrbPickupStreak = 0;

	double LastGoldPickupTime = -10.0;
	double LastGoldSoundPlayTime = -10.0;
	int32 GoldPickupStreak = 0;

	void EnsureOrbSoundsLoaded();
};
