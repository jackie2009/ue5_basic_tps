// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "CombatCharacter.h"
#include "MonsterCharacter.generated.h"

class UAnimMontage;
class UBlueprint;
class ULootDropComponent;
class UMonsterDataComponent;
class USoundBase;

UCLASS()
class BASIC_TPS_API AMonsterCharacter : public ACombatCharacter
{
	GENERATED_BODY()

public:
	AMonsterCharacter();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	int32 MonsterBaseID = 0;

	/** 怪物掉落组件：打开怪物蓝图在右侧 Loot 分类下直接选 LootProfileId 或加必掉项即可 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot")
	TObjectPtr<ULootDropComponent> LootDropComp = nullptr;

	// ---- 通用怪物配置（供 BP_MonsterBase 及其所有子类直接填表，无需重复写蓝图逻辑） ----

	/** 行为树调用 Attack 时释放的技能 ID（如狼 200003、轻装骷髅 200009；木桩填 0） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Combat")
	int32 AttackSkillID = 0;

	/** 受击蒙太奇（为空则不播放，适合木桩） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback")
	TObjectPtr<UAnimMontage> HitMontage = nullptr;

	/** 死亡蒙太奇（为空则不播放） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback")
	TObjectPtr<UAnimMontage> DeathMontage = nullptr;

	/** 受击音效（为空则不播放） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback")
	TObjectPtr<USoundBase> HitSound = nullptr;

	/** 死亡音效（为空则不播放） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback")
	TObjectPtr<USoundBase> DeathSound = nullptr;

	/** 死亡后是否延迟开启布娃娃并施加击退冲量（木桩关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback")
	bool bEnableRagdollOnDeath = true;

	/** 死亡后延迟开启布娃娃的秒数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback", meta = (ClampMin = "0.0"))
	float RagdollDelaySeconds = 0.2f;

	/** 死亡布娃娃向远离玩家方向的击退冲量 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback", meta = (ClampMin = "0.0"))
	float RagdollImpulseStrength = 350.0f;

	/** 死亡时是否脱落带 DropOnDeath 标签的手持武器（骷髅开启，狼/木桩关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback")
	bool bDropWeaponsOnDeath = false;

	/** 受击时是否自动把玩家设为 Blackboard 的 attackTarget（木桩关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|AI")
	bool bEnableAggroOnHurt = true;

	/** 出生时是否直接锁定玩家发起攻击 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|AI")
	bool bAttackingOnInit = false;

	/** 待机巡逻围绕出生点的随机寻路半径（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|AI", meta = (ClampMin = "0.0"))
	float IdlePatrolRadius = 500.0f;

	/** 出生初始位置（BeginPlay 自动记录） */
	UPROPERTY(BlueprintReadWrite, Category = "Monster|AI")
	FVector InitPos = FVector::ZeroVector;

	// ---- 统一 AI / 战斗回调接口（供 BT Task 与 BP_MonsterBase 调用，子类可按需覆写） ----

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Monster|AI")
	void Attack();

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Monster|AI")
	void ResetIdleTarget();

	UFUNCTION(BlueprintCallable, Category = "Monster|AI")
	void SetAttackTarget(AActor* NewTarget);

	/** 受击反馈：拉仇恨；bHitReact 时再播受击音效和受击动作（附加伤害不播，避免持续伤害把怪一直打断） */
	UFUNCTION(BlueprintCallable, Category = "Monster|Feedback")
	void PlayMonsterHurtFeedback(bool bHitReact = true);

	UFUNCTION(BlueprintCallable, Category = "Monster|Feedback")
	void PlayMonsterDeathFeedback();

	virtual void SelfOnHurt(float Damage, FVector HitLocation, bool bHitReact = true) override;
	virtual void SelfOnDead() override;

	/** 首次被英雄击杀时领取该怪物在 MonsterBaseVo.Exp 中配置的技能经验（防止同一怪物重复结算） */
	UFUNCTION(BlueprintCallable, Category = "Monster|Rewards")
	int32 ConsumeKillSkillExp();

	// ---- 编辑器迁移辅助（仅在构建/重整 BP_MonsterBase 继承体系时使用） ----

	UFUNCTION(BlueprintCallable, Category = "Monster|Editor")
	static bool PruneMonsterBaseBlueprint(UBlueprint* MonsterBaseBP);

	/** 断开 BP_MonsterBase 中旧版红色 SpawnActor(BP_DamagePopUp) 节点，保留血条更新与 AI 感知 */
	UFUNCTION(BlueprintCallable, Category = "Monster|Editor")
	static bool DisableLegacyDamagePopUpInMonsterBase(UBlueprint* MonsterBaseBP);

	UFUNCTION(BlueprintCallable, Category = "Monster|Editor")
	static bool CleanupMonsterChildBlueprint(UBlueprint* ChildBP);

	UFUNCTION(BlueprintCallable, Category = "Monster|Editor")
	static int32 RebindBTTaskToMonsterBase(UBlueprint* BTTaskBP);

protected:
	virtual void BeginPlay() override;
	virtual void PreInitializeComponents() override;
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UMonsterDataComponent> MonsterDataComp = nullptr;

private:
	void TriggerDeathRagdoll();
	FTimerHandle RagdollTimerHandle;
	bool bKillSkillExpGranted = false;

public:
	virtual void Tick(float DeltaTime) override;
};
