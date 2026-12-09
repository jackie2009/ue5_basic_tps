#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "MonsterAIController.generated.h"

class AMonsterCharacter;
class UBlackboardData;

/**
 * 小怪通用战斗 AI（不用行为树，怪物蓝图的 AI 控制器类选它即可）：
 *   巡逻 → 发现玩家（吼叫，叫醒附近同伴）→ 跑近 → 抢“进攻名额”：
 *     拿到名额：按距离从招式表挑招（前冲、连招），打一两轮后让出名额，常常后撤拉开；
 *     没拿到：在外圈绕着玩家横移，偶尔挑衅；
 *     远程怪：保持距离放远程招，被贴身就近身招或后撤。
 *   另外读玩家出招来闪避；挨打 / 格挡 / 闪避后会立刻还手（不受名额限制）。
 * 招式、速度、闪避、格挡、韧性等数据都在怪物蓝图（AMonsterCharacter）上，不同怪不用写新类。
 * Boss、狼等仍用原来的行为树控制器。
 */
UCLASS()
class BASIC_TPS_API AMonsterAIController : public AAIController
{
	GENERATED_BODY()

public:
	AMonsterAIController();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monster AI", meta = (DisplayName = "黑板"))
	TObjectPtr<UBlackboardData> BlackboardAsset;

	/** 同一个目标同时近身进攻的怪物上限（其余在外圈游走） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster AI", meta = (DisplayName = "同时近身进攻上限", ClampMin = "1"))
	int32 MaxMeleeAttackers = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster AI", meta = (DisplayName = "同时远程出手上限", ClampMin = "1"))
	int32 MaxRangedAttackers = 2;

	/** 被同伴叫醒：不吼叫，稍等一下直接进战斗 */
	void WakeByAlly(AActor* Target, float Delay);

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	enum class EPhase : uint8 { Idle, Alert, Combat };

	AActor* TryAcquireTarget(AMonsterCharacter* M, double Now);
	void EnterAlert(AMonsterCharacter* M, AActor* Target, double Now);
	void TickPatrol(AMonsterCharacter* M, double Now);
	void WatchHeroAttack(AMonsterCharacter* M, AActor* Target, float Dist, double Now);
	void ThinkMelee(AMonsterCharacter* M, AActor* Target, float Dist, double Now);
	void ThinkRanged(AMonsterCharacter* M, AActor* Target, float Dist, double Now);
	void HoldAround(AMonsterCharacter* M, AActor* Target, float Dist, double Now);
	bool TryAttack(AMonsterCharacter* M, AActor* Target, float Dist, double Now, bool bRangedOnly, bool bMeleeOnly);
	int32 CountTokens(const AActor* Target, bool bRanged) const;
	void TakeToken(AMonsterCharacter* M, double Now);
	void ReleaseToken(double Now, float CooldownMin, float CooldownMax);
	void SetSpeed(AMonsterCharacter* M, float Speed);
	/** 每帧按实际移动方向限速：倒退不超过后退速度上限、横移不超过横移速度（动作才不会加速乱倒腿） */
	void ApplyDirectionalSpeed(AMonsterCharacter* M);
	bool MoveToPoint(const FVector& Point, float Acceptance);
	void HaltMove();
	static bool IsFacing(const AActor* Self, const AActor* Target, float ToleranceDeg);

	EPhase Phase = EPhase::Idle;
	double PhaseEndTime = 0.0;
	double NextThinkTime = 0.0;
	double NextAcquireTime = 0.0;
	double NextPatrolTime = 0.0;

	// 进攻名额
	bool bHasToken = false;
	double TokenTime = 0.0;
	double TokenCooldownUntil = 0.0;
	int32 RoundsLeft = 0;

	// 选好的招：等对准 + 随机延迟再出手
	int32 PendingMove = -1;
	double PendingSince = 0.0;
	double AttackAt = -1.0;

	// 出招后后撤
	double RecoverUntil = 0.0;
	FVector RecoverPoint = FVector::ZeroVector;

	// 外圈游走
	float HoldRadius = 0.0f;
	float StrafeSign = 1.0f;
	double HoldReplanTime = 0.0;
	double NextTauntTime = 0.0;

	// 读玩家出招
	int32 LastHeroMontageId = INDEX_NONE;
	double HeroAttackTime = -1.0;
	float HeroReactDelay = 0.1f;
	bool bHeroAttackHandled = true;

	bool bMoving = false;
	float DesiredSpeed = 0.0f;
	/** 当前 MoveToPoint 的目标点（MoveToActor / 停下时无效），用来判断要不要转身走过去 */
	FVector MoveGoal = FVector::ZeroVector;
	bool bHasMoveGoal = false;
	void UpdateFaceMovement(AMonsterCharacter* M);
};
