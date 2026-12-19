#include "MonsterAIController.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "basic_tps/Core/Character/MonsterCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"

AMonsterAIController::AMonsterAIController()
{
	PrimaryActorTick.bCanEverTick = true;
	bWantsPlayerState = false;

	static ConstructorHelpers::FObjectFinder<UBlackboardData> DefaultBB(TEXT("/Game/Enemies/SkeletonLight/AIBD_SkeletonLight.AIBD_SkeletonLight"));
	if (DefaultBB.Succeeded())
	{
		BlackboardAsset = DefaultBB.Object;
	}
}

void AMonsterAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	UBlackboardComponent* BB = nullptr;
	if (BlackboardAsset)
	{
		UseBlackboard(BlackboardAsset, BB);
	}

	if (AMonsterCharacter* M = Cast<AMonsterCharacter>(InPawn))
	{
		if (UCharacterMovementComponent* Move = M->GetCharacterMovement())
		{
			Move->MaxWalkSpeed = M->PatrolSpeed;
			// 保持干脆起步但略低于原版 1600，避免僵硬慢放也不至于像拳击手乱窜
			Move->MaxAcceleration = 1200.0f;
			Move->BrakingDecelerationWalking = 1250.0f;
			Move->AvoidanceConsiderationRadius = 260.0f;
			Move->SetAvoidanceEnabled(true);
		}
	}
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	NextPatrolTime = Now + FMath::FRandRange(0.5f, 3.0f);
	StrafeSign = FMath::RandBool() ? 1.0f : -1.0f;
}

void AMonsterAIController::WakeByAlly(AActor* Target, float Delay)
{
	AMonsterCharacter* M = Cast<AMonsterCharacter>(GetPawn());
	if (!M || !M->IsAlive() || !IsValid(Target) || M->GetAttackTargetActor())
	{
		return;
	}
	M->SetAttackTarget(Target);
	Phase = EPhase::Alert;
	PhaseEndTime = GetWorld()->GetTimeSeconds() + Delay;
	HaltMove();
}

void AMonsterAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AMonsterCharacter* M = Cast<AMonsterCharacter>(GetPawn());
	if (!M || !GetWorld())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (!M->IsAlive())
	{
		HaltMove();
		bHasToken = false;
		return;
	}

	AActor* Target = M->GetAttackTargetActor();
	if (!Target && Phase != EPhase::Idle)
	{
		// 目标没了（死了 / 跑远了）：回去巡逻
		Phase = EPhase::Idle;
		ReleaseToken(Now, 0.0f, 0.0f);
		HaltMove();
		NextPatrolTime = Now + FMath::FRandRange(1.0f, 2.5f);
	}
	if (!Target)
	{
		Target = TryAcquireTarget(M, Now);
	}
	if (!Target)
	{
		TickPatrol(M, Now);
		return;
	}
	if (Phase == EPhase::Idle)
	{
		EnterAlert(M, Target, Now);
	}

	const float Dist = FVector::Dist2D(Target->GetActorLocation(), M->GetActorLocation());
	if (Dist > M->LoseTargetDistance)
	{
		M->ClearAttackTarget();
		return;
	}

	if (Phase == EPhase::Alert)
	{
		if (Now < PhaseEndTime || M->IsBusy())
		{
			HaltMove();
			return;
		}
		Phase = EPhase::Combat;
		NextThinkTime = Now;
	}

	WatchHeroAttack(M, Target, Dist, Now);

	if (M->ConsumeAttackRoundFinished())
	{
		PendingMove = -1;
		AttackAt = -1.0;
		if (bHasToken && --RoundsLeft <= 0)
		{
			ReleaseToken(Now, 1.2f, 2.8f);
		}
		// 打完常常绕着目标换到侧面另一个角度（不倒退）：不站桩，换个位置再出招
		if (FMath::FRand() < M->BackOffChance && !M->WantsCounter())
		{
			const FVector TLoc = Target->GetActorLocation();
			const FVector From = (M->GetActorLocation() - TLoc).GetSafeNormal2D();
			const float Angle = FMath::FRandRange(45.0f, 80.0f) * (FMath::RandBool() ? 1.0f : -1.0f);
			const float Radius = FMath::Clamp(Dist + FMath::FRandRange(0.0f, 80.0f), M->HoldRangeMin * 0.7f, M->HoldRangeMax);
			RecoverPoint = TLoc + From.RotateAngleAxis(Angle, FVector::UpVector) * Radius;
			RecoverUntil = Now + FMath::FRandRange(1.0f, 1.6f);
		}
		NextThinkTime = Now + FMath::FRandRange(0.05f, 0.15f);  // 收招后马上换位 / 接着打，不原地发呆
	}

	if (M->IsBusy())
	{
		HaltMove();
		return;
	}
	UpdateFaceMovement(M);
	ApplyDirectionalSpeed(M);
	if (Now < NextThinkTime)
	{
		return;
	}
	NextThinkTime = Now + FMath::FRandRange(0.1f, 0.2f);

	if (M->bRangedFighter)
	{
		ThinkRanged(M, Target, Dist, Now);
	}
	else
	{
		ThinkMelee(M, Target, Dist, Now);
	}
}

AActor* AMonsterAIController::TryAcquireTarget(AMonsterCharacter* M, double Now)
{
	if (Now < NextAcquireTime || M->AggroRadius <= 0.0f)
	{
		return nullptr;
	}
	NextAcquireTime = Now + 0.25;
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const ACombatCharacter* PlayerCombat = Cast<ACombatCharacter>(Player);
	if (!Player || (PlayerCombat && !PlayerCombat->IsAlive()))
	{
		return nullptr;
	}
	if (FVector::Dist(Player->GetActorLocation(), M->GetActorLocation()) > M->AggroRadius || !LineOfSightTo(Player))
	{
		return nullptr;
	}
	M->SetAttackTarget(Player);
	return M->GetAttackTargetActor();
}

void AMonsterAIController::EnterAlert(AMonsterCharacter* M, AActor* Target, double Now)
{
	Phase = EPhase::Alert;
	PhaseEndTime = Now + FMath::FRandRange(0.05f, 0.25f);
	HaltMove();

	// 首次接触不播任何吼叫 / 警戒动作（像 WOW：一接触附近几只同时进入战斗，不互相呼喊）
	// 附近还没发现玩家的同伴直接一起进战斗
	if (M->AlertRadius > 0.0f)
	{
		for (TActorIterator<AMonsterCharacter> It(GetWorld()); It; ++It)
		{
			AMonsterCharacter* Other = *It;
			if (Other == M || !Other->IsAlive() || Other->GetAttackTargetActor())
			{
				continue;
			}
			if (FVector::Dist(Other->GetActorLocation(), M->GetActorLocation()) > M->AlertRadius)
			{
				continue;
			}
			if (!M->CharacterDataComp || !Other->CharacterDataComp
				|| M->CharacterDataComp->Faction != Other->CharacterDataComp->Faction)
			{
				continue;
			}
			if (AMonsterAIController* OtherAI = Cast<AMonsterAIController>(Other->GetController()))
			{
				OtherAI->WakeByAlly(Target, FMath::FRandRange(0.0f, 0.15f));
			}
			else
			{
				Other->SetAttackTarget(Target);
			}
		}
	}
}

void AMonsterAIController::TickPatrol(AMonsterCharacter* M, double Now)
{
	SetSpeed(M, M->PatrolSpeed);
	if (Now < NextPatrolTime || M->IsBusy())
	{
		return;
	}
	NextPatrolTime = Now + FMath::FRandRange(4.0f, 8.0f);
	if (M->IdlePatrolRadius <= 0.0f)
	{
		return;
	}
	FVector Point;
	if (UNavigationSystemV1::K2_GetRandomReachablePointInRadius(this, M->InitPos, Point, M->IdlePatrolRadius))
	{
		MoveToPoint(Point, 50.0f);
	}
}

void AMonsterAIController::WatchHeroAttack(AMonsterCharacter* M, AActor* Target, float Dist, double Now)
{
	const ACharacter* Hero = Cast<ACharacter>(Target);
	const USkeletalMeshComponent* HeroMesh = Hero ? Hero->GetMesh() : nullptr;
	UAnimInstance* HeroAnim = HeroMesh ? HeroMesh->GetAnimInstance() : nullptr;
	if (!HeroAnim)
	{
		return;
	}

	// 玩家每起一个新的动作（闪避除外）就算一次出招
	const FAnimMontageInstance* Inst = HeroAnim->GetActiveMontageInstance();
	const int32 Id = (Inst && Inst->Montage && Inst->IsPlaying()) ? Inst->GetInstanceID() : INDEX_NONE;
	if (Id != LastHeroMontageId)
	{
		LastHeroMontageId = Id;
		const FString MontageName = Inst && Inst->Montage ? Inst->Montage->GetName() : FString();
		const bool bNotAttack = MontageName.Contains(TEXT("Dodge")) || MontageName.Contains(TEXT("Parry"))
			|| MontageName.Contains(TEXT("Guard")) || MontageName.Contains(TEXT("Potion"));
		if (Id != INDEX_NONE && !bNotAttack)
		{
			HeroAttackTime = Now;
			bHeroAttackHandled = false;
			HeroReactDelay = FMath::FRandRange(0.10f, 0.22f);
		}
	}
	if (bHeroAttackHandled || Now < HeroAttackTime + HeroReactDelay)
	{
		return;
	}
	bHeroAttackHandled = true;

	if (M->DodgeChance <= 0.0f || Dist > M->DodgeTriggerRange || !M->CanDodge())
	{
		return;
	}
	// 玩家大致朝着我出招才躲
	const FVector ToMe = (M->GetActorLocation() - Hero->GetActorLocation()).GetSafeNormal2D();
	if (FVector::DotProduct(Hero->GetActorForwardVector().GetSafeNormal2D(), ToMe) < 0.6f)
	{
		return;
	}
	if (FMath::FRand() >= M->DodgeChance)
	{
		return;
	}
	const EMonsterDodgeDir Dir = (Dist < 200.0f || FMath::FRand() < 0.65f)
		? EMonsterDodgeDir::Back
		: (FMath::RandBool() ? EMonsterDodgeDir::Left : EMonsterDodgeDir::Right);
	HaltMove();
	if (M->StartDodge(Dir, Target))
	{
		PendingMove = -1;
		AttackAt = -1.0;
		if (FMath::FRand() < M->CounterAfterDodgeChance)
		{
			M->RequestCounter(1.5f);
		}
	}
}

void AMonsterAIController::ThinkMelee(AMonsterCharacter* M, AActor* Target, float Dist, double Now)
{
	// 出招后换位中（被要求反击时提前结束）
	if (Now < RecoverUntil && !M->WantsCounter())
	{
		SetSpeed(M, M->StrafeSpeed);
		MoveToPoint(RecoverPoint, 40.0f);
		return;
	}
	RecoverUntil = 0.0;

	const bool bCounter = M->WantsCounter();
	if (!bHasToken && (bCounter || (Now >= TokenCooldownUntil && CountTokens(Target, false) < MaxMeleeAttackers)))
	{
		TakeToken(M, Now);
	}
	if (!bHasToken)
	{
		HoldAround(M, Target, Dist, Now);
		return;
	}
	// 拿着名额太久打不出去（被地形挡住等）就让给别人
	if (Now - TokenTime > 8.0)
	{
		ReleaseToken(Now, 1.0f, 2.0f);
		return;
	}
	if (TryAttack(M, Target, Dist, Now, false, true))
	{
		return;
	}
	// 走到出手距离：远了跑，近了稳步逼近
	const float Want = M->GetDesiredAttackRange(false);
	if (Dist <= Want && PendingMove < 0)
	{
		// 已在出手距离但招都在冷却：贴着目标侧着绕一小段，不原地站着等
		const FVector TLoc = Target->GetActorLocation();
		const FVector From = (M->GetActorLocation() - TLoc).GetSafeNormal2D();
		SetSpeed(M, M->StrafeSpeed);
		if (!MoveToPoint(TLoc + From.RotateAngleAxis(StrafeSign * 30.0f, FVector::UpVector) * FMath::Max(Dist, 140.0f), 30.0f))
		{
			StrafeSign = -StrafeSign;
		}
		return;
	}
	SetSpeed(M, Dist > M->EngageRange ? M->RunSpeed : M->CombatWalkSpeed * 1.15f);
	bHasMoveGoal = false;
	const EPathFollowingRequestResult::Type R = MoveToActor(Target, FMath::Max(10.0f, Want - 80.0f), true, true, true, {}, true);
	bMoving = R != EPathFollowingRequestResult::Failed;
}

void AMonsterAIController::ThinkRanged(AMonsterCharacter* M, AActor* Target, float Dist, double Now)
{
	if (Now < RecoverUntil && !M->WantsCounter())
	{
		SetSpeed(M, M->StrafeSpeed);
		MoveToPoint(RecoverPoint, 40.0f);
		return;
	}
	RecoverUntil = 0.0;

	// 被贴身：有近身招就打，没有就拉开
	if (Dist < M->HoldRangeMin * 0.6f)
	{
		if (TryAttack(M, Target, Dist, Now, false, true))
		{
			return;
		}
		if (M->DodgeChance > 0.0f && M->CanDodge() && FMath::FRand() < 0.10f && M->StartDodge(EMonsterDodgeDir::Back, Target))
		{
			HaltMove();
			return;
		}
		// 斜着侧移拉开（不正着倒退）
		const FVector Away = (M->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D()
			.RotateAngleAxis(StrafeSign * 50.0f, FVector::UpVector);
		SetSpeed(M, M->CombatWalkSpeed);
		if (!MoveToPoint(Target->GetActorLocation() + Away * M->HoldRangeMin, 50.0f))
		{
			StrafeSign = -StrafeSign;
		}
		return;
	}

	if (!bHasToken && Now >= TokenCooldownUntil && CountTokens(Target, true) < MaxRangedAttackers)
	{
		TakeToken(M, Now);
	}
	if (bHasToken && Now - TokenTime > 6.0)
	{
		ReleaseToken(Now, 1.0f, 2.0f);
	}
	if (bHasToken && LineOfSightTo(Target) && TryAttack(M, Target, Dist, Now, true, false))
	{
		return;
	}
	HoldAround(M, Target, Dist, Now);
}

void AMonsterAIController::HoldAround(AMonsterCharacter* M, AActor* Target, float Dist, double Now)
{
	const float RMin = M->HoldRangeMin;
	const float RMax = FMath::Max(M->HoldRangeMin, M->HoldRangeMax);
	if (Now >= HoldReplanTime || HoldRadius <= 0.0f)
	{
		HoldRadius = FMath::FRandRange(RMin, RMax);
		HoldReplanTime = Now + FMath::FRandRange(2.2f, 3.8f);
		if (FMath::FRand() < 0.25f)
		{
			StrafeSign = -StrafeSign;
		}
		// 偶尔挑衅（也是留给玩家的进攻窗口）
		if (M->TauntMontages.Num() > 0 && Now >= NextTauntTime && Dist < RMax + 200.0f && FMath::FRand() < M->TauntChance)
		{
			NextTauntTime = Now + 8.0;
			UAnimMontage* Taunt = M->TauntMontages[FMath::RandRange(0, M->TauntMontages.Num() - 1)];
			HaltMove();
			if (M->PlayTacticMontage(Taunt))
			{
				return;
			}
		}
	}

	const FVector TLoc = Target->GetActorLocation();
	FVector From = (M->GetActorLocation() - TLoc).GetSafeNormal2D();
	if (From.IsNearlyZero())
	{
		From = -Target->GetActorForwardVector().GetSafeNormal2D();
	}
	if (Dist > RMax + 250.0f)
	{
		// 离外圈还远：跑过去占位（不能慢悠悠走，否则显得呆）
		SetSpeed(M, Dist > RMax + 400.0f ? M->RunSpeed : M->CombatWalkSpeed);
		MoveToPoint(TLoc + From * HoldRadius, 60.0f);
		return;
	}
	// 绕圈横移：沿圆周转一段，同时把半径拉回 HoldRadius；走不通就换方向。
	// 离得太近时转得更大，侧着走出去，不正着倒退（骷髅不做拳击手式后撤）
	const bool bTooClose = Dist < RMin - 80.0f;
	const FVector Dir = From.RotateAngleAxis(StrafeSign * (bTooClose ? 75.0f : 35.0f), FVector::UpVector);
	SetSpeed(M, M->StrafeSpeed);
	if (!MoveToPoint(TLoc + Dir * HoldRadius, 40.0f))
	{
		StrafeSign = -StrafeSign;
	}
}

bool AMonsterAIController::TryAttack(AMonsterCharacter* M, AActor* Target, float Dist, double Now, bool bRangedOnly, bool bMeleeOnly)
{
	if (PendingMove < 0)
	{
		PendingMove = M->PickAttackMove(Dist, M->WantsCounter(), bRangedOnly, bMeleeOnly);
		if (PendingMove < 0)
		{
			return false;
		}
		PendingSince = Now;
		AttackAt = -1.0;
	}
	if (!M->AttackMoves.IsValidIndex(PendingMove))
	{
		PendingMove = -1;
		return false;
	}
	const FMonsterAttackMove& Move = M->AttackMoves[PendingMove];
	if (Dist > Move.MaxRange + 40.0f || Dist < Move.MinRange - 40.0f || Now - PendingSince > M->PendingAttackTimeout)
	{
		PendingMove = -1;
		AttackAt = -1.0;
		return false;
	}
	HaltMove();
	// 先转过来对准（转身慢的怪这里就是玩家绕侧的机会）
	if (!IsFacing(M, Target, M->AttackFacingTolerance))
	{
		AttackAt = -1.0;
		return true;
	}
	if (AttackAt < 0.0)
	{
		const float Scale = M->WantsCounter() ? 0.42f : 1.0f;
		AttackAt = Now + FMath::FRandRange(M->AttackDelayMin, FMath::Max(M->AttackDelayMin, M->AttackDelayMax)) * Scale;
	}
	if (Now < AttackAt)
	{
		return true;
	}
	const int32 MoveIndex = PendingMove;
	PendingMove = -1;
	AttackAt = -1.0;
	if (M->StartAttackMove(MoveIndex, Target))
	{
		if (!bHasToken)
		{
			TakeToken(M, Now);
		}
		return true;
	}
	return false;
}

int32 AMonsterAIController::CountTokens(const AActor* Target, bool bRanged) const
{
	int32 Count = 0;
	for (TActorIterator<AMonsterAIController> It(GetWorld()); It; ++It)
	{
		const AMonsterAIController* Other = *It;
		if (Other == this || !Other->bHasToken)
		{
			continue;
		}
		const AMonsterCharacter* OM = Cast<AMonsterCharacter>(Other->GetPawn());
		if (!OM || !OM->IsAlive() || OM->bRangedFighter != bRanged || OM->GetAttackTargetActor() != Target)
		{
			continue;
		}
		++Count;
	}
	return Count;
}

void AMonsterAIController::TakeToken(AMonsterCharacter* M, double Now)
{
	bHasToken = true;
	TokenTime = Now;
	RoundsLeft = FMath::RandRange(M->AttackRoundsMin, FMath::Max(M->AttackRoundsMin, M->AttackRoundsMax));
}

void AMonsterAIController::ReleaseToken(double Now, float CooldownMin, float CooldownMax)
{
	bHasToken = false;
	TokenCooldownUntil = Now + FMath::FRandRange(CooldownMin, FMath::Max(CooldownMin, CooldownMax));
	PendingMove = -1;
	AttackAt = -1.0;
}

void AMonsterAIController::SetSpeed(AMonsterCharacter* M, float Speed)
{
	if (Speed > 0.0f)
	{
		DesiredSpeed = Speed;
	}
	ApplyDirectionalSpeed(M);
}

void AMonsterAIController::ApplyDirectionalSpeed(AMonsterCharacter* M)
{
	UCharacterMovementComponent* Move = M ? M->GetCharacterMovement() : nullptr;
	if (!Move || DesiredSpeed <= 0.0f)
	{
		return;
	}
	float Speed = DesiredSpeed;
	const FVector Vel = M->GetVelocity();
	if (Vel.SizeSquared2D() > 400.0f)
	{
		const float Dot = FVector::DotProduct(Vel.GetSafeNormal2D(), M->GetActorForwardVector().GetSafeNormal2D());
		if (Dot < -0.4f)
		{
			Speed = FMath::Min(Speed, M->BackwardWalkSpeed);       // 倒着走
		}
		else if (Dot < 0.5f)
		{
			Speed = FMath::Min(Speed, M->SideStepSpeed);           // 横着挪（转身走的时候转过来之前也先慢着）
		}
	}
	if (!FMath::IsNearlyEqual(Move->MaxWalkSpeed, Speed, 1.0f))
	{
		Move->MaxWalkSpeed = Speed;
	}
}

bool AMonsterAIController::MoveToPoint(const FVector& Point, float Acceptance)
{
	const EPathFollowingRequestResult::Type R = MoveToLocation(Point, Acceptance, true, true, true, true, {}, true);
	bMoving = R != EPathFollowingRequestResult::Failed;
	bHasMoveGoal = bMoving;
	MoveGoal = Point;
	return bMoving;
}

void AMonsterAIController::HaltMove()
{
	bHasMoveGoal = false;
	if (bMoving)
	{
		StopMovement();
		bMoving = false;
	}
}

void AMonsterAIController::UpdateFaceMovement(AMonsterCharacter* M)
{
	// 换位 / 绕圈：目标点离得较远、且方向和“朝向玩家”差得多 → 转身朝移动方向走（向前走动作步子大、自然）；
	// 近距离小调整仍面朝玩家横着挪（限速 SideStepSpeed，动作不加速）。带回差，避免来回转身
	bool bFace = false;
	const AActor* Target = M->GetAttackTargetActor();
	if (Target && bHasMoveGoal && !M->IsBusy())
	{
		const FVector Loc = M->GetActorLocation();
		const float GoalDist = FVector::Dist2D(MoveGoal, Loc);
		const FVector ToGoal = (MoveGoal - Loc).GetSafeNormal2D();
		const FVector ToTarget = (Target->GetActorLocation() - Loc).GetSafeNormal2D();
		const bool bOffAxis = FVector::DotProduct(ToGoal, ToTarget) < 0.55f;  // 偏离朝向玩家 57° 以上
		bFace = M->IsFacingMovement() ? (GoalDist > 70.0f && bOffAxis) : (GoalDist > 140.0f && bOffAxis);
	}
	if (bFace != M->IsFacingMovement())
	{
		M->SetFaceMovement(bFace);
	}
}

bool AMonsterAIController::IsFacing(const AActor* Self, const AActor* Target, float ToleranceDeg)
{
	const FVector ToTarget = (Target->GetActorLocation() - Self->GetActorLocation()).GetSafeNormal2D();
	return FVector::DotProduct(Self->GetActorForwardVector().GetSafeNormal2D(), ToTarget)
		>= FMath::Cos(FMath::DegreesToRadians(ToleranceDeg));
}
