#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Engine/World.h"
#include "StageFlow.generated.h"

class APortalActor;
class AHeroCharacter;
class UMaterialInterface;

/** 一个战斗关卡打完 Boss 之后去哪 */
USTRUCT(BlueprintType)
struct FStageFlowEntry
{
	GENERATED_BODY()

	/** 战斗关卡 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	TSoftObjectPtr<UWorld> Level;

	/** Boss 死后出现的传送门通往的关卡 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	TSoftObjectPtr<UWorld> NextLevel;

	/** 门上的名字 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	FText PortalName;

	/** 门的光面材质（空 = 用传送门蓝图默认的） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	TSoftObjectPtr<UMaterialInterface> PortalMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	FLinearColor LabelColor = FLinearColor(1.0f, 0.85f, 0.55f);

	/** 本关 Boss 是否给技能经验（最后一关回营地会清空，给了也没用） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stage")
	bool bBossGivesSkillExp = true;
};

/**
 * Project Settings > Game > Stage Flow
 * 关卡流程：Boss 死亡后在原地出现传送门（1-1 → 1-2 → 1-3 → 营地）。
 * 技能 / 经验跨战斗关卡保留、进营地清空，由 SkillProgressionSubsystem 负责，这里不管。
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

	UPROPERTY(Config, EditAnywhere, Category = "Stage")
	TArray<FStageFlowEntry> Stages;

	/** 当前所在关卡的配置（不在表里返回空） */
	static const FStageFlowEntry* FindForWorld(const UObject* WorldContext);

	/** Boss 死亡：延迟在其脚下生成通往下一关的传送门 */
	static void HandleBossKilled(AActor* Boss);

	/** 当前关卡的 Boss 是否给技能经验 */
	static bool BossGivesSkillExp(const UObject* WorldContext);
};

/** 关卡之间带过去的英雄状态（生命 / 体力 / 怒气） */
struct FHeroVitalsCarry
{
	bool bValid = false;
	int32 HP = 0;
	int32 Stamina = 0;
	float Rage = 0.0f;
};

/**
 * 战斗关卡之间（Boss 传送门 1-1 → 1-2 → 1-3）英雄的生命、体力、怒气原样带过去，不补满。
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

private:
	void HandlePreLoadMap(const FString& MapName);

	FHeroVitalsCarry Pending;
	int32 SavedPotionCharges = -1;
	FDelegateHandle PreLoadMapHandle;
};
