// BuffComponent.h
#pragma once
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "CharacterComponent.h"
#include "Components/ActorComponent.h"
#include "../Data/CombatTypes.h"
#include "BuffComponent.generated.h"
USTRUCT()
struct FBuffCharacterGroup
{
	GENERATED_BODY()

	// 使用 TSet 保证成员唯一性，使用 TObjectPtr 配合 UPROPERTY 确保 GC 安全
	UPROPERTY()
	TSet<TObjectPtr<ACombatCharacter>> Members;
};

UENUM(BlueprintType)
enum class EBuffAddMode : uint8
{
	Replace,AddValue,AddTime,CustomAddFunc
};
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))

class  BASIC_TPS_API UBuffComponent : public UCharacterComponent {
	GENERATED_BODY()

public:
	/** 所有 Buff 周期作用（OnIntervalTick）的间隔：1.5 秒。持续 6 秒的 Buff 正好作用 4 次 */
	static constexpr float IntervalTickSeconds = 1.5f;

	UBuffComponent();
	UPROPERTY(BlueprintReadOnly)
	FCombatResult    TempCombatResult;

	UFUNCTION(BlueprintCallable)
	void AddBuff(UBuffLogicBase *NewBuff);

	 
	UFUNCTION(BlueprintCallable)
	void RemoveBuff(UBuffLogicBase *BuffLogic, bool bReplaceMode=false);
	UFUNCTION(BlueprintCallable)
	UBuffLogicBase* GetBuff(TSubclassOf<UBuffLogicBase> BuffClass);
	UFUNCTION(BlueprintCallable)
	int32  GetBuffValue(TSubclassOf<UBuffLogicBase> BuffClass);
	void RemoveBuff(int32 Index, bool bReplaceMode=false);
	
	UFUNCTION(BlueprintCallable)
	void RemoveAllBuffs();

	/** 当前身上的 Buff（只读，属性面板显示用） */
	const TArray<TObjectPtr<UBuffLogicBase>>& GetBuffList() const { return BuffList; }
	
	void BroadcastOnTakeDamage(FCombatResult& Result);

	void PreDamageProcess(FCombatResult& InResult);
	void AdjustFinalDamage(FCombatResult& InResult);
	void PostDamageProcess(FCombatResult& InResult);
	
	UPROPERTY(BlueprintReadWrite, Category = "Buff|Control")
	bool bIsMovementAllowed=true;
	UPROPERTY(BlueprintReadWrite, Category = "Buff|Control")
	bool bIsAttackAllowed=true;

	/**
	 * 行为速度总倍率（默认 1.0，每次重算属性时先重置为 1.0，再由各 Buff 的 ApplyAttributesModify 修改）。
	 * 同时作用于骨骼网格动画速率（移动/攻击/受击/施法）与 CharacterMovement 的最大移动速度，不影响 Buff 计时与 DOT。
	 */
	UPROPERTY(BlueprintReadWrite, Category = "Buff|Speed", meta = (DisplayName = "行为速度倍率"))
	float ActionSpeed = 1.0f;

	/** 减速类 Buff 可将行为速度压低到的下限（防止叠加减速把非冻结目标减速到 0） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Buff|Speed", meta = (ClampMin = "0.05", ClampMax = "1.0", DisplayName = "最低行为速度"))
	float MinActionSpeed = 0.25f;

	/** 加速类 Buff 可将行为速度提升到的上限 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Buff|Speed", meta = (ClampMin = "1.0", ClampMax = "5.0", DisplayName = "最高行为速度"))
	float MaxActionSpeed = 3.0f;

	/** 在 ApplyAttributesModify 中乘算行为速度倍率（如 0.7 表示降为 70% 速度，支持多 Buff 叠乘） */
	UFUNCTION(BlueprintCallable, Category = "Buff|Speed")
	float MultiplyActionSpeed(float Multiplier);

	/** 在 ApplyAttributesModify 中按减速比例降低行为速度（如 0.3 表示减速 30%，等价于乘 0.7） */
	UFUNCTION(BlueprintCallable, Category = "Buff|Speed")
	float ApplyActionSlow(float SlowRatio);

	/** 获取当前最终生效的行为速度倍率（处于冻结/双禁硬控时返回 0） */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Buff|Speed")
	float GetEffectiveActionSpeed() const;

	/**
	 * 纯移动速度倍率（默认 1.0，每次重算属性时先重置为 1.0，仅缩放 MaxWalkSpeed，不影响动画速率）。
	 * 适用于旋转期间减速等只改移速不改动画/攻速的效果。
	 */
	UPROPERTY(BlueprintReadWrite, Category = "Buff|Speed", meta = (DisplayName = "纯移动速度倍率"))
	float MoveSpeedMultiplier = 1.0f;

	/** 在 ApplyAttributesModify 中乘算纯移动速度倍率（如 0.6 表示移速 -40%，不影响动画速率） */
	UFUNCTION(BlueprintCallable, Category = "Buff|Speed")
	float MultiplyMoveSpeed(float Multiplier);

	/** 获取当前最终生效的移动速度总倍率（ActionSpeed × MoveSpeedMultiplier，禁移动时为 0） */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Buff|Speed")
	float GetEffectiveMoveSpeedScale() const;

	/** 查询角色当前是否带有指定状态标签（来自 Buff 或 ActionTags） */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Buff|Status")
	bool HasStatusTag(FGameplayTag StatusTag) const;
	

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	void CalBuffAttributes();
	void SyncCharacterActionSpeed();
	void SyncMovementSpeedScale(float TargetScale);
	void HandleOwnerDeath(ACombatCharacter* Victim);
	
	bool bIsOwnerDead=false;

	bool bAIStoppedByBuff = false;

private:
	bool bMoveSpeedInitialized = false;
	float CachedBaseMaxWalkSpeed = 0.0f;
	float LastWrittenMaxWalkSpeed = 0.0f;
	float LastAppliedMoveSpeedScale = 1.0f;
	/** 上一轮 CalBuffAttributes 由各 Buff 的 ApplyAttributesModify 叠加的属性增量，重算前先扣除，防止移除后残留或重复叠加 */
	int32 LastAppliedBuffDeltas[AttributeEnum::MAX] = {};
	/** 上一轮由 Buff 同步到 ActionTags 的状态标签，重算前先移除，防止移除后残留 */
	FGameplayTagContainer LastAppliedBuffStatusTags;
	void ProcessDamageHooks(FCombatResult& InResult,
		FCombatResult (UBuffLogicBase::*Hook)(const FCombatResult&));

	UPROPERTY()
	TArray<TObjectPtr<UBuffLogicBase>> BuffList;

	

 
	void TryDestroyBuffView(UBuffLogicBase *BuffLogic);

	//对象管理
	// 注册：Buff 启动时调用
	void RegisterActor(TSubclassOf<UBuffLogicBase> BuffClass, ACombatCharacter* Target);

	void UnregisterActor(TSubclassOf<UBuffLogicBase> BuffClass, ACombatCharacter* Target);
	// 获取：技能伤害传导时调用
	UFUNCTION(BlueprintCallable)
	TSet< ACombatCharacter*> GetActorsByBuff(TSubclassOf<UBuffLogicBase> BuffClass);
	 
private:
	UPROPERTY()
	TMap<TSubclassOf<UBuffLogicBase>, FBuffCharacterGroup> RegisteredActors;
 
};


