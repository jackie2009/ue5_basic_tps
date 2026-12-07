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
			Move->MaxAcceleration = FMath::Max(Move->MaxAcceleration, 1600.0f);
			Move->BrakingDecelerationWalking = FMath::Max(Move->BrakingDecelerationWalking, 1600.0f);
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
		// 打完常常后撤拉开，给玩家喘息和反打的机会
		if (FMath::FRand() < M->BackOffChance && !M->WantsCounter())
		{
			const FVector Away = (M->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
			const FVector Side = FVector::CrossProduct(FVector::UpVector, Away) * (FMath::RandBool() ? 0.4f : -0.4f);
			RecoverPoint = Target->GetActorLocation() + (Away + Side).GetSafeNormal2D() * FMath::FRandRange(M->HoldRangeMin, M->HoldRangeMax);
			RecoverUntil = Now + FMath::FRandRange(0.8f, 1.4f);
		}
		NextThinkTime = Now + FMath::FRandRange(0.15f, 0.45f);
	}

	if (M->IsBusy())
	{
		HaltMove();
		return;
	}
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

	// 离得不太近、手上没动作（不是被打醒的）才吼
	const float Dist = FVector::Dist2D(Target->GetActorLocation(), M->GetActorLocation());
	if (M->AlertMontage && !M->IsBusy() && Dist > 300.0f)
	{
		M->PlayTacticMontage(M->AlertMontage);
	}

	// 叫醒附近还没发现玩家的同伴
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
			if (AMonsterAIController* OtherAI = Cast<AMonsterAIController>(Other->GetController()))
			{
				OtherAI->WakeByAlly(Target, FMath::FRandRange(0.3f, 0.9f));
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
			HeroReactDelay = FMath::FRandRange(0.04f, 0.16f);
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
	const EMonsterDodgeDir Dir = (Dist < 180.0f || FMath::FRand() < 0.5f)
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
	// 后撤拉开中（被要求反击时提前结束）
	if (Now < RecoverUntil && !M->WantsCounter())
	{
		SetSpeed(M, M->CombatWalkSpeed);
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
	// 走到出手距离：远了跑，近了快步逼近
	const float Want = M->GetDesiredAttackRange(false);
	SetSpeed(M, Dist > M->EngageRange ? M->RunSpeed : M->CombatWalkSpeed * 1.25f);
	const EPathFollowingRequestResult::Type R = MoveToActor(Target, FMath::Max(10.0f, Want - 80.0f), true, true, true, {}, true);
	bMoving = R != EPathFollowingRequestResult::Failed;
}

void AMonsterAIController::ThinkRanged(AMonsterCharacter* M, AActor* Target, float Dist, double Now)
{
	if (Now < RecoverUntil && !M->WantsCounter())
	{
		SetSpeed(M, M->CombatWalkSpeed);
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
		if (M->CanDodge() && FMath::FRand() < 0.25f && M->StartDodge(EMonsterDodgeDir::Back, Target))
		{
			HaltMove();
			return;
		}
		const FVector Away = (M->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
		SetSpeed(M, M->CombatWalkSpeed);
		MoveToPoint(Target->GetActorLocation() + Away * M->HoldRangeMin, 50.0f);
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
		HoldReplanTime = Now + FMath::FRandRange(1.8f, 3.5f);
		if (FMath::FRand() < 0.35f)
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
	// 绕圈横移：沿圆周转一段，同时把半径拉回 HoldRadius；走不通就换方向
	const FVector Dir = From.RotateAngleAxis(StrafeSign * 35.0f, FVector::UpVector);
	SetSpeed(M, Dist < RMin - 80.0f ? M->CombatWalkSpeed : M->StrafeSpeed);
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
		const float Scale = M->WantsCounter() ? 0.3f : 1.0f;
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
	UCharacterMovementComponent* Move = M ? M->GetCharacterMovement() : nullptr;
	if (Move && Speed > 0.0f && !FMath::IsNearlyEqual(Move->MaxWalkSpeed, Speed, 1.0f))
	{
		Move->MaxWalkSpeed = Speed;
	}
}

bool AMonsterAIController::MoveToPoint(const FVector& Point, float Acceptance)
{
	const EPathFollowingRequestResult::Type R = MoveToLocation(Point, Acceptance, true, true, true, true, {}, true);
	bMoving = R != EPathFollowingRequestResult::Failed;
	return bMoving;
}

void AMonsterAIController::HaltMove()
{
	if (bMoving)
	{
		StopMovement();
		bMoving = false;
	}
}

bool AMonsterAIController::IsFacing(const AActor* Self, const AActor* Target, float ToleranceDeg)
{
	const FVector ToTarget = (Target->GetActorLocation() - Self->GetActorLocation()).GetSafeNormal2D();
	return FVector::DotProduct(Self->GetActorForwardVector().GetSafeNormal2D(), ToTarget)
		>= FMath::Cos(FMath::DegreesToRadians(ToleranceDeg));
}
