#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "StageFlow.generated.h"

class APortalActor;
class AHeroCharacter;

/**
 * Project Settings > Game > Stage Flow
 * 关卡流程通用参数：Boss 死亡后生成传送门所用蓝图与延迟。
 * 每个关卡的下一关、传送门表现与 Boss 经验开关统一配置在 /Game/TableData/MapBaseVo。
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Stage Flow"))
class BASIC_TPS_API UStageFlowSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UStageFlowSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 生成的传送门蓝图 */
	UPROPERTY(Config, EditAnywhere, Category = "Portal")
	TSoftClassPtr<APortalActor> PortalClass;

	/** Boss 死后多少秒出现传送门（先让死亡演出和掉落播完） */
	UPROPERTY(Config, EditAnywhere, Category = "Portal", meta = (ClampMin = "0"))
	float PortalSpawnDelay = 2.5f;

	/** Boss 死亡：按 MapBaseVo.NextMapID 延迟在其脚下生成通往下一关的传送门 */
	static void HandleBossKilled(AActor* Boss);

	/** 当前关卡的 Boss 是否给技能经验（读取 MapBaseVo.bBossGivesSkillExp） */
	static bool BossGivesSkillExp(const UObject* WorldContext);
};

/** 关卡之间带过去的英雄状态（生命 / 怒气） */
struct FHeroVitalsCarry
{
	bool bValid = false;
	int32 HP = 0;
	float Rage = 0.0f;
};

/**
 * 战斗关卡之间（Boss 传送门 1-1 → 1-2 → 1-3）英雄的生命、怒气原样带过去，不补满。
 * 传送门 Travel 时 Stash，新关卡英雄 BeginPlay 时 Take。回营地不带（营地重新满状态）。
 * 血瓶数量整次游戏一直保留（去哪都不补满），只能在营地药水商人那里买；首次进游戏给满瓶。
 */
UCLASS()
class BASIC_TPS_API UStageFlowSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UStageFlowSubsystem* Get(const UObject* WorldContext);

	void StashHeroVitals(AHeroCharacter* Hero);
	bool TakeHeroVitals(FHeroVitalsCarry& Out);
	/** 本次游戏记录的血瓶数；还没记录过（刚开游戏）返回 DefaultCharges */
	int32 LoadPotionCharges(int32 DefaultCharges) const { return SavedPotionCharges >= 0 ? SavedPotionCharges : DefaultCharges; }
	void SavePotionCharges(int32 Charges) { SavedPotionCharges = FMath::Max(0, Charges); }
	/** 本次游戏记录的血瓶数；还没记录过返回 -1（编辑器存档用） */
	int32 GetSavedPotionCharges() const { return SavedPotionCharges; }

	/** 当前关卡正在追踪的目标序号（0 = 未接取或已完结；1..N = 对应 Hunt_N）。 */
	UFUNCTION(BlueprintPure, Category = "StageFlow|Hunt", meta = (WorldContext = "WorldContext"))
	static int32 GetActiveHuntOrder(const UObject* WorldContext);

	/** 由营地对话触发/推进当前关卡的追踪目标（Order <= 0 清除追踪；已永久完结的关卡不再激活）。 */
	UFUNCTION(BlueprintCallable, Category = "StageFlow|Hunt", meta = (WorldContext = "WorldContext"))
	static void SetActiveHuntOrder(const UObject* WorldContext, int32 Order);

	/** 当前关卡主线是否已全部完结（多次刷图不再触发任务提醒）。 */
	UFUNCTION(BlueprintPure, Category = "StageFlow|Hunt", meta = (WorldContext = "WorldContext"))
	static bool IsLevelHuntQuestCompleted(const UObject* WorldContext);

	/** 标记当前关卡主线永久完结并关闭任务追踪，同时触发存档。 */
	UFUNCTION(BlueprintCallable, Category = "StageFlow|Hunt", meta = (WorldContext = "WorldContext"))
	static void CompleteLevelHuntQuest(const UObject* WorldContext);

	/** 存档读写：已永久完结主线的关卡列表。 */
	TArray<FName> GetCompletedQuestLevels() const { return CompletedQuestLevels.Array(); }
	void RestoreCompletedQuestLevels(const TArray<FName>& Levels);

	/** 营地篝火休整：原地回复满血与满体力、存档并刷新本关野外所有怪物与首领。 */
	UFUNCTION(BlueprintCallable, Category = "StageFlow", meta = (WorldContext = "WorldContext"))
	static bool RestAtCampfire(const UObject* WorldContext);

	/** 传送回营地（不回复生命、不刷新已击杀怪物，供回城石使用）。 */
	UFUNCTION(BlueprintCallable, Category = "StageFlow", meta = (WorldContext = "WorldContext"))
	static bool ReturnToCampNoHeal(const UObject* WorldContext);

	/** 玩家当前是否已位于营地范围内（避免在营地内误耗回城石）。 */
	UFUNCTION(BlueprintPure, Category = "StageFlow", meta = (WorldContext = "WorldContext"))
	static bool IsHeroNearCamp(const UObject* WorldContext, float RadiusCm = 850.0f);

private:
	static FName ResolveLevelKey(const UObject* WorldContext);
	static bool ResolveCampReturnTransform(UWorld* World, FVector& OutLocation, FRotator& OutRotation);
	void HandlePreLoadMap(const FString& MapName);

	// 同一局回营时保留各地图已击败的目标与已接取的追踪序号。会话结束后重置。
	TMap<FName, TSet<FName>> ClearedHunts;
	TMap<FName, int32> ActiveHuntOrders;
	// 跨局持久：已完结主线的关卡（多次刷图不再出现任务，直接看地图）。
	TSet<FName> CompletedQuestLevels;
	FDelegateHandle WorldInitializedHandle;
	FHeroVitalsCarry Pending;
	// 仅用于篝火触发的这一次重载，不写入存档，也不改变正常出生点。
	struct FCampfirePose
	{
		FName Level;
		FVector Location;
		FRotator Facing;
		FRotator View;
	};
	TOptional<FCampfirePose> PendingCampfirePose;
	int32 SavedPotionCharges = -1;
	bool bTransitionPending = false;
	FDelegateHandle PreLoadMapHandle;
};
