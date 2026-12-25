// Fill out your copyright notice in the Description page of Project Settings.

#include "MonsterCharacter.h"

#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Blueprint/AIBlueprintHelperLibrary.h"
#include "BrainComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "basic_tps/Core/Character/BuffComponent.h"
#include "basic_tps/Core/Character/MonsterTelegraphComponent.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Data/MonsterDataComponent.h"
#include "basic_tps/Core/Loot/LootDropComponent.h"
#include "basic_tps/Core/NotifyState/CombatGameplayTags.h"
#include "basic_tps/Core/TableData/MonsterBaseVo.h"
#include "basic_tps/Core/World/StageFlow.h"

#if WITH_EDITOR
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ComponentBoundEvent.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "Kismet2/BlueprintEditorUtils.h"
#endif

AMonsterCharacter::AMonsterCharacter()
{
	LootDropComp = CreateDefaultSubobject<ULootDropComponent>(TEXT("LootDropComp"));
	TelegraphComp = CreateDefaultSubobject<UMonsterTelegraphComponent>(TEXT("TelegraphComp"));

	// 默认由 UpdateFacingAndPendingAttack 驱动。只会向前跑的怪物可在蓝图开启“朝向移动方向”。
	bUseControllerRotationYaw = false;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->bOrientRotationToMovement = false;
		Move->bUseControllerDesiredRotation = false;
	}
}

void AMonsterCharacter::BeginPlay()
{
	Super::BeginPlay();

	InitPos = GetActorLocation();
	ResetIdleTarget();

	if (bAttackingOnInit)
	{
		if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			SetAttackTarget(PlayerPawn);
		}
	}
}

void AMonsterCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RagdollTimerHandle);
	}
	if (bInvulnerableTagged && CharacterDataComp)
	{
		CharacterDataComp->ActionTags.RemoveTag(FCombatTags::State_Invulnerable);
		bInvulnerableTagged = false;
	}
	Super::EndPlay(EndPlayReason);
}

void AMonsterCharacter::PreInitializeComponents()
{
	Super::PreInitializeComponents();
	CharacterDataComp->Faction = Faction;
	if (MonsterBaseID > 0)
	{
		MonsterDataComp = NewObject<UMonsterDataComponent>(this);
		MonsterDataComp->RegisterComponent();
	}
}

void AMonsterCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (MonsterBaseID > 0 && MonsterDataComp != nullptr)
	{
		MonsterDataComp->InitWithBaseID(MonsterBaseID);
	}
}

void AMonsterCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	TickTactics(DeltaTime);
	UpdateFacingAndPendingAttack(DeltaTime);
}

void AMonsterCharacter::Attack_Implementation()
{
	if (AttackSkillID <= 0 || !SkillComp || !IsAlive())
	{
		return;
	}
	// 没有目标（测试或蓝图直接调用）：保持原来的立刻出手
	if (!GetAttackTargetActor())
	{
		if (SkillComp->UseSkill(AttackSkillID, 1))
		{
			LastAttackStartTime = GetWorld()->GetTimeSeconds();
		}
		return;
	}
	// 有目标：先记下“要出手”，等转身对准目标、再随机延迟后才真正出手（见 UpdateFacingAndPendingAttack）
	if (!bPendingAttack)
	{
		bPendingAttack = true;
		PendingAttackElapsed = 0.0f;
		AttackReadyTime = -1.0;
	}
}

AActor* AMonsterCharacter::GetAttackTargetActor() const
{
	const UBlackboardComponent* BB = UAIBlueprintHelperLibrary::GetBlackboard(const_cast<AMonsterCharacter*>(this));
	AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TEXT("attackTarget"))) : nullptr;
	if (const ACombatCharacter* CombatTarget = Cast<ACombatCharacter>(Target))
	{
		if (!CombatTarget->IsAlive())
		{
			return nullptr;
		}
	}
	return IsValid(Target) ? Target : nullptr;
}

bool AMonsterCharacter::IsFacingLocked() const
{
	const USkeletalMeshComponent* MeshComp = GetMesh();
	const UAnimInstance* AnimInst = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	return AnimInst && AnimInst->IsAnyMontagePlaying();
}

bool AMonsterCharacter::IsInAttackOpening() const
{
	const UWorld* World = GetWorld();
	return World && (bInAttackRound || World->GetTimeSeconds() - LastAttackStartTime <= AttackOpeningSeconds);
}

void AMonsterCharacter::InterruptAttack()
{
	if (bUninterruptibleAttack || IsInSuperArmorMove())
	{
		return;
	}
	if (TelegraphComp)
	{
		TelegraphComp->ClearTelegraph();
	}
	CancelPendingAttack();
	USkeletalMeshComponent* MeshComp = GetMesh();
	UAnimInstance* AnimInst = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	if (!AnimInst)
	{
		return;
	}
	TArray<UAnimMontage*> ToStop;
	for (const FAnimMontageInstance* Inst : AnimInst->MontageInstances)
	{
		if (Inst && Inst->IsActive() && Inst->Montage && Inst->Montage != HitMontage && Inst->Montage != HitMontageBack && Inst->Montage != DeathMontage)
		{
			ToStop.AddUnique(Inst->Montage);
		}
	}
	for (UAnimMontage* Montage : ToStop)
	{
		AnimInst->Montage_Stop(0.15f, Montage);
	}
}

void AMonsterCharacter::CancelPendingAttack()
{
	bPendingAttack = false;
	PendingAttackElapsed = 0.0f;
	AttackReadyTime = -1.0;
}

void AMonsterCharacter::UpdateFacingAndPendingAttack(float DeltaTime)
{
	// 硬控期间保持受控时的朝向。受击蒙太奇可能未播放或提前结束，招式追踪也不能覆盖它。
	if (!IsAlive() || (BuffComp && BuffComp->GetEffectiveActionSpeed() <= 0.f))
	{
		TurnSpeed = 0.0f;
		CancelPendingAttack();
		return;
	}

	AActor* Target = GetAttackTargetActor();
	const bool bLocked = IsFacingLocked();

	// 1. 转身：有目标朝目标转，没目标朝移动方向转；出招、受击期间锁定
	//    例外：招式表里的招，出招开头的“追踪时间”内还能按追踪转速转向目标
	float Rate = TurnRateDegPerSec;
	bool bCanTurn = !bLocked;
	bool bTracking = false;
	if (bLocked && AttackMoves.IsValidIndex(ActiveMoveIndex))
	{
		const float Pos = GetMontagePosition(ActiveMoveMontage.Get());
		const FMonsterAttackMove& Move = AttackMoves[ActiveMoveIndex];
		if (Pos >= 0.0f && Pos < Move.TrackTime)
		{
			bCanTurn = true;
			bTracking = true;
			Rate = Move.TrackRate;
			if (AActor* MoveTarget = ActiveMoveTarget.Get())
			{
				Target = MoveTarget;
			}
		}
	}
	FVector Dir = FVector::ZeroVector;
	// 开启按移动方向转身时，由 CharacterMovement 沿导航方向转动。
	// 停步瞄准和招式起手仍使用原来的目标朝向，避免两个系统在绕位时争抢朝向。
	const UCharacterMovementComponent* MovementComp = GetCharacterMovement();
	const bool bTurningWithMovement = MovementComp && MovementComp->bOrientRotationToMovement
		&& !bTracking && !bPendingAttack
		&& (GetVelocity().SizeSquared2D() > 100.0f || !MovementComp->GetCurrentAcceleration().IsNearlyZero());
	if (bCanTurn && Rate > 0.0f && !bTurningWithMovement)
	{
		if (Target && bFaceMovement && !bTracking && !bPendingAttack && GetVelocity().SizeSquared2D() > 900.0f)
		{
			// 换位 / 绕圈走得较远：身体往移动方向偏（最多“绕位转身最大角度”），用向前走 / 斜前走的动作，
			// 不再正对目标横着小碎步；偏角有上限，停下出手前转回来也快
			const float TYaw = (Target->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
			const float VYaw = GetVelocity().Rotation().Yaw;
			const float Off = FMath::Clamp(FMath::FindDeltaAngleDegrees(TYaw, VYaw), -FaceMoveMaxAngle, FaceMoveMaxAngle);
			Dir = FRotator(0.0f, TYaw + Off, 0.0f).Vector();
		}
		else if (Target)
		{
			Dir = Target->GetActorLocation() - GetActorLocation();
		}
		else if (GetVelocity().SizeSquared2D() > 100.0f)
		{
			Dir = GetVelocity();
		}
		Dir.Z = 0.0f;
	}
	if (Dir.IsNearlyZero())
	{
		TurnSpeed = 0.0f;
	}
	else
	{
		// 带惯性：角速度按加速度变化，快对准时按“刚好停住”的速度提前减速，不会瞬间转身也不会来回摆
		const FRotator Current = GetActorRotation();
		const float Delta = FMath::FindDeltaAngleDegrees(Current.Yaw, Dir.Rotation().Yaw);
		const float Accel = (TurnAcceleration > 0.0f && !bTracking) ? TurnAcceleration : UE_BIG_NUMBER;
		const float StopSpeed = FMath::Sqrt(2.0f * Accel * FMath::Abs(Delta));
		const float Desired = FMath::Sign(Delta) * FMath::Min(Rate, StopSpeed);
		TurnSpeed = FMath::FInterpConstantTo(TurnSpeed, Desired, DeltaTime, Accel);
		float Step = TurnSpeed * DeltaTime;
		if (FMath::Abs(Step) >= FMath::Abs(Delta) && Step * Delta >= 0.0f)
		{
			Step = Delta;
			TurnSpeed = 0.0f;
		}
		SetActorRotation(FRotator(Current.Pitch, Current.Yaw + Step, Current.Roll));
	}

	// 2. 等待出手：对准目标 → 随机延迟 → 出手（出手后蒙太奇播放期间朝向锁定，这就是破绽）
	if (!bPendingAttack)
	{
		return;
	}
	PendingAttackElapsed += DeltaTime;
	if (!Target || PendingAttackElapsed > PendingAttackTimeout
		|| FVector::Dist2D(Target->GetActorLocation(), GetActorLocation()) > PendingAttackMaxDistance)
	{
		CancelPendingAttack();
		return;
	}
	if (bLocked)
	{
		AttackReadyTime = -1.0;
		return;
	}

	const FVector ToTarget = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	const float AngleDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Forward, ToTarget), -1.0f, 1.0f)));
	if (AngleDeg > AttackFacingTolerance)
	{
		AttackReadyTime = -1.0;
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (AttackReadyTime < 0.0)
	{
		AttackReadyTime = Now + FMath::FRandRange(AttackDelayMin, FMath::Max(AttackDelayMin, AttackDelayMax));
		return;
	}
	if (Now >= AttackReadyTime)
	{
		CancelPendingAttack();
		if (SkillComp->UseSkill(AttackSkillID, 1))
		{
			LastAttackStartTime = Now;
		}
	}
}

bool AMonsterCharacter::IsAttackFromBehind(const AActor* Attacker) const
{
	if (!IsValid(Attacker) || BackstabAngle <= 0.0f)
	{
		return false;
	}
	const FVector ToAttacker = (Attacker->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (ToAttacker.IsNearlyZero())
	{
		return false;
	}
	// 背后扇形总角度 BackstabAngle：攻击者方向与身后方向的夹角 ≤ BackstabAngle / 2
	const float CosLimit = FMath::Cos(FMath::DegreesToRadians(BackstabAngle * 0.5f));
	return FVector::DotProduct(-GetActorForwardVector().GetSafeNormal2D(), ToAttacker) >= CosLimit;
}

void AMonsterCharacter::ResetIdleTarget_Implementation()
{
	UBlackboardComponent* BB = UAIBlueprintHelperLibrary::GetBlackboard(this);
	if (!BB)
	{
		return;
	}

	FVector RandomLocation = InitPos;
	if (IdlePatrolRadius > 0.0f)
	{
		UNavigationSystemV1::K2_GetRandomReachablePointInRadius(this, InitPos, RandomLocation, IdlePatrolRadius);
	}
	BB->SetValueAsVector(TEXT("IdleTargetPos"), RandomLocation);
}

void AMonsterCharacter::SetAttackTarget(AActor* NewTarget)
{
	if (!IsValid(NewTarget))
	{
		return;
	}
	if (UBlackboardComponent* BB = UAIBlueprintHelperLibrary::GetBlackboard(this))
	{
		BB->SetValueAsObject(TEXT("attackTarget"), NewTarget);
	}
}

void AMonsterCharacter::PlayMonsterHurtFeedback(bool bHitReact)
{
	if (!IsAlive())
	{
		return;
	}

	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (bEnableAggroOnHurt && PlayerPawn)
	{
		SetAttackTarget(PlayerPawn);
	}

	if (!bHitReact)
	{
		return;
	}

	USkeletalMeshComponent* SkelMesh = GetMesh();
	UAnimInstance* AnimInst = SkelMesh ? SkelMesh->GetAnimInstance() : nullptr;
	const double Now = GetWorld()->GetTimeSeconds();

	const bool bBreakGuardHit = (GuardBreakRequestedFrame == GFrameCounter);
	const bool bHeavyStaggerHit = (HeavyStaggerRequestedFrame == GFrameCounter);
	GuardBreakRequestedFrame = 0;
	HeavyStaggerRequestedFrame = 0;

	// 1a. 破盾技能命中持盾怪：直接击破盾防并进入破防冷却（仍尊重不可打断/招式霸体）
	if (bBreakGuardHit && GuardChance > 0.0f && Now >= GuardDisabledUntil)
	{
		GuardedFrame = 0;
		GuardHitTimes.Reset();
		GuardsSinceCounter = 0;
		GuardDisabledUntil = Now + GuardBreakCooldown;
		ClearCounter();
		HitReactTimes.Reset();
		if (USoundBase* Sound = GuardSound ? GuardSound.Get() : HitSound.Get())
		{
			UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation());
		}
		if (!((AttackMoves.IsValidIndex(ActiveMoveIndex) && bActiveMoveSuperArmor) || (bUninterruptibleAttack && IsBusy())))
		{
			InterruptAttack();
			if (GuardBreakMontage)
			{
				PlayTacticMontage(GuardBreakMontage);
			}
			else if (HitMontage)
			{
				PlayTacticMontage(HitMontage, 0.7f);
			}
			return;
		}
	}

	// 1. 这一下被盾挡住：播格挡动作；连挡几下就反击；3 秒内挡太多下破防
	if (GuardedFrame == GFrameCounter)
	{
		GuardedFrame = 0;
		if (USoundBase* Sound = GuardSound ? GuardSound.Get() : HitSound.Get())
		{
			UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation());
		}
		GuardHitTimes.RemoveAll([Now](double T) { return Now - T > 3.0; });
		GuardHitTimes.Add(Now);
		if (GuardHitTimes.Num() >= GuardBreakHits)
		{
			GuardHitTimes.Reset();
			GuardsSinceCounter = 0;
			GuardDisabledUntil = Now + GuardBreakCooldown;
			ClearCounter();
			if (GuardBreakMontage)
			{
				PlayTacticMontage(GuardBreakMontage);
			}
			else if (HitMontage)
			{
				PlayTacticMontage(HitMontage, 0.7f);
			}
			return;
		}
		PlayTacticMontage(GuardMontage);
		if (++GuardsSinceCounter >= GuardCounterHits)
		{
			GuardsSinceCounter = 0;
			CounterUntil = Now + 1.5;
			bCounterSuperArmor = false;
		}
		return;
	}

	if (HitSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, HitSound, GetActorLocation());
	}

	// 2. 出招霸体 / 攻击不可被打断：只响音效，不播受击动作打断当前出招
	if ((AttackMoves.IsValidIndex(ActiveMoveIndex) && bActiveMoveSuperArmor)
		|| (bUninterruptibleAttack && IsBusy()))
	{
		return;
	}

	// 3. 韧性：高削韧打断忽略韧性上限并直接打断出招；普通攻击按韧性次数累计
	if (bHeavyStaggerHit)
	{
		HitReactTimes.Reset();
		InterruptAttack();
	}
	else if (PoiseHits > 0)
	{
		HitReactTimes.RemoveAll([Now](double T) { return Now - T > 2.5; });
		HitReactTimes.Add(Now);
		if (HitReactTimes.Num() > PoiseHits)
		{
			HitReactTimes.Reset();
			// 只有本身允许闪避的怪才偶尔后撤一步；重型/持盾怪（DodgeChance==0）直接原地霸体反击，不再突兀后跳
			if (DodgeChance > 0.0f && DodgeBackMontage && FMath::FRand() < 0.25f && StartDodge(EMonsterDodgeDir::Back, PlayerPawn, true))
			{
				CounterUntil = Now + 1.5;
				bCounterSuperArmor = false;
				return;
			}
			if (AnimInst)
			{
				if (HitMontage) AnimInst->Montage_Stop(0.1f, HitMontage);
				if (HitMontageBack) AnimInst->Montage_Stop(0.1f, HitMontageBack);
			}
			CounterUntil = Now + 1.2;
			bCounterSuperArmor = true;
			return;
		}
	}

	// 4. 受击动作：背后挨打播背后受击
	UAnimMontage* HitAnim = HitMontage;
	if (HitMontageBack && PlayerPawn && IsAttackFromBehind(PlayerPawn))
	{
		HitAnim = HitMontageBack;
	}
	if (HitAnim && AnimInst)
	{
		const float PlayRate = bHeavyStaggerHit ? FMath::Min(HitMontagePlayRate, 0.85f) : HitMontagePlayRate;
		AnimInst->Montage_Play(HitAnim, PlayRate);
	}
	// 招式表驱动的小怪挨打后想还手
	if (IsTacticsDriven())
	{
		CounterUntil = Now + 2.0;
		bCounterSuperArmor = false;
	}
}

void AMonsterCharacter::PlayMonsterDeathFeedback()
{
	if (AAIController* AIC = Cast<AAIController>(GetController()))
	{
		if (UBrainComponent* Brain = AIC->GetBrainComponent())
		{
			Brain->StopLogic(TEXT("Dead"));
		}
	}

	if (DeathMontage)
	{
		if (USkeletalMeshComponent* SkelMesh = GetMesh())
		{
			if (UAnimInstance* AnimInst = SkelMesh->GetAnimInstance())
			{
				AnimInst->Montage_Play(DeathMontage);
			}
		}
	}

	if (DeathSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DeathSound, GetActorLocation());
	}

	if (bEnableRagdollOnDeath)
	{
		if (UWorld* World = GetWorld())
		{
			if (RagdollDelaySeconds > KINDA_SMALL_NUMBER)
			{
				World->GetTimerManager().SetTimer(RagdollTimerHandle, this, &AMonsterCharacter::TriggerDeathRagdoll, RagdollDelaySeconds, false);
			}
			else
			{
				TriggerDeathRagdoll();
			}
		}
	}
	else if (bDropWeaponsOnDeath)
	{
		DropWeaponsOnDeath(150.0f, TEXT("DropOnDeath"));
	}
}

void AMonsterCharacter::TriggerDeathRagdoll()
{
	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		SkelMesh->SetSimulatePhysics(true);

		if (RagdollImpulseStrength > 0.0f)
		{
			FVector PushDir = -GetActorForwardVector();
			if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
			{
				FVector Away = GetActorLocation() - PlayerPawn->GetActorLocation();
				Away.Z = 0.0f;
				if (!Away.IsNearlyZero())
				{
					PushDir = Away.GetSafeNormal();
				}
			}
			const FVector Impulse = (PushDir + FVector(0.0f, 0.0f, 0.35f)).GetSafeNormal() * RagdollImpulseStrength;
			SkelMesh->AddImpulse(Impulse, NAME_None, true);
		}
	}

	if (bDropWeaponsOnDeath)
	{
		DropWeaponsOnDeath(150.0f, TEXT("DropOnDeath"));
	}
}

// ---------------- 小怪战斗 AI 的动作接口 ----------------

bool AMonsterCharacter::IsBusy() const
{
	return (BuffComp && BuffComp->GetEffectiveActionSpeed() <= 0.f) || IsFacingLocked();
}

float AMonsterCharacter::GetMontagePosition(const UAnimMontage* Montage) const
{
	const USkeletalMeshComponent* MeshComp = GetMesh();
	const UAnimInstance* AnimInst = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	if (!Montage || !AnimInst || !AnimInst->Montage_IsPlaying(Montage))
	{
		return -1.0f;
	}
	return AnimInst->Montage_GetPosition(Montage);
}

int32 AMonsterCharacter::PickAttackMove(float Distance, bool bCounter, bool bRangedOnly, bool bMeleeOnly) const
{
	if (!SkillComp || !GetWorld())
	{
		return -1;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	// 若此前因距离或硬控延后了血线必出霸体招，恢复后按当前距离严格选招（保证通过 TryAttack 的 MinRange/MaxRange 判定）
	if (TelegraphComp && TelegraphComp->HasPendingThresholdMove())
	{
		const int32 ForcedIdx = TelegraphComp->PickPendingThresholdMove(Distance);
		if (ForcedIdx >= 0)
		{
			return ForcedIdx;
		}
	}
	TArray<int32, TInlineAllocator<8>> All;
	TArray<int32, TInlineAllocator<8>> Counters;
	for (int32 i = 0; i < AttackMoves.Num(); ++i)
	{
		const FMonsterAttackMove& M = AttackMoves[i];
		if (M.SkillID <= 0 || M.bComboOnly || M.Weight <= 0.0f) continue;
		if (bRangedOnly && !M.bRanged) continue;
		if (bMeleeOnly && M.bRanged) continue;
		if (MoveReadyTime.IsValidIndex(i) && Now < MoveReadyTime[i]) continue;
		if (Distance < M.MinRange || Distance > M.MaxRange) continue;
		if (!SkillComp->IsSkillReady(M.SkillID)) continue;
		All.Add(i);
		if (M.bCounter) Counters.Add(i);
	}
	const auto& Pool = (bCounter && Counters.Num() > 0) ? Counters : All;
	float Total = 0.0f;
	for (int32 i : Pool) Total += AttackMoves[i].Weight;
	if (Total <= 0.0f)
	{
		return -1;
	}
	float Roll = FMath::FRand() * Total;
	for (int32 i : Pool)
	{
		Roll -= AttackMoves[i].Weight;
		if (Roll <= 0.0f) return i;
	}
	return Pool.Last();
}

float AMonsterCharacter::GetDesiredAttackRange(bool bRangedOnly) const
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	float BestReady = -1.0f;
	float Shortest = -1.0f;
	for (int32 i = 0; i < AttackMoves.Num(); ++i)
	{
		const FMonsterAttackMove& M = AttackMoves[i];
		if (M.SkillID <= 0 || M.bComboOnly || bRangedOnly != M.bRanged) continue;
		Shortest = Shortest < 0.0f ? M.MaxRange : FMath::Min(Shortest, M.MaxRange);
		const bool bReady = !(MoveReadyTime.IsValidIndex(i) && Now < MoveReadyTime[i]);
		if (bReady)
		{
			BestReady = FMath::Max(BestReady, M.MaxRange);
		}
	}
	const float Range = BestReady > 0.0f ? BestReady : Shortest;
	return Range > 0.0f ? Range * 0.85f : 150.0f;
}

bool AMonsterCharacter::StartAttackMove(int32 MoveIndex, AActor* Target)
{
	if (!AttackMoves.IsValidIndex(MoveIndex) || !SkillComp || !IsAlive())
	{
		return false;
	}
	const FMonsterAttackMove& Move = AttackMoves[MoveIndex];
	if (!SkillComp->UseSkill(Move.SkillID, 1, 0, Cast<ACombatCharacter>(Target)))
	{
		return false;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	LastAttackStartTime = Now;
	MoveReadyTime.SetNum(AttackMoves.Num());
	MoveReadyTime[MoveIndex] = Now + Move.Cooldown;

	USkeletalMeshComponent* MeshComp = GetMesh();
	UAnimInstance* AnimInst = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	ActiveMoveIndex = MoveIndex;
	ActiveMoveMontage = AnimInst ? AnimInst->GetCurrentActiveMontage() : nullptr;
	ActiveMoveTarget = Target;
	bComboRolled = false;
	LungeDone = 0.0f;
	bInAttackRound = true;
	bAttackRoundFinished = false;
	const bool bFromCounterSuperArmor = WantsCounter() && bCounterSuperArmor;
	bActiveMoveSuperArmor = Move.bSuperArmor || bFromCounterSuperArmor;
	bActiveMoveInWindup = false;
	ActiveMoveBasePlayRate = 1.0f;
	ActiveMoveWindupDuration = 0.0f;

	float WindupDur = Move.WindupDuration;
	float WindupRate = Move.WindupPlayRate;
	if (TelegraphComp)
	{
		TelegraphComp->NotifyMoveStarted(Move, bFromCounterSuperArmor, bActiveMoveSuperArmor, WindupDur, WindupRate);
	}

	if (AnimInst && ActiveMoveMontage.IsValid())
	{
		UAnimMontage* StartedMontage = ActiveMoveMontage.Get();
		ActiveMoveBasePlayRate = FMath::Max(0.1f, AnimInst->Montage_GetPlayRate(StartedMontage));
		if (WindupDur > 0.0f && WindupRate < 0.99f)
		{
			ActiveMoveWindupDuration = WindupDur;
			bActiveMoveInWindup = true;
			AnimInst->Montage_SetPlayRate(StartedMontage, ActiveMoveBasePlayRate * FMath::Clamp(WindupRate, 0.1f, 1.0f));
		}
	}

	ClearCounter();
	CancelPendingAttack();
	return true;
}

void AMonsterCharacter::ResetHitReactForCounter()
{
	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		if (UAnimInstance* AnimInst = SkelMesh->GetAnimInstance())
		{
			if (HitMontage) AnimInst->Montage_Stop(0.08f, HitMontage);
			if (HitMontageBack) AnimInst->Montage_Stop(0.08f, HitMontageBack);
		}
	}
	HitReactTimes.Reset();
}

bool AMonsterCharacter::ConsumeAttackRoundFinished()
{
	const bool b = bAttackRoundFinished;
	bAttackRoundFinished = false;
	return b;
}

bool AMonsterCharacter::CanDodge() const
{
	return IsAlive() && (DodgeBackMontage || DodgeLeftMontage || DodgeRightMontage)
		&& GetWorld() && GetWorld()->GetTimeSeconds() >= DodgeReadyTime && !IsBusy();
}

bool AMonsterCharacter::StartDodge(EMonsterDodgeDir Dir, AActor* From, bool bForce)
{
	if (!IsAlive() || (!bForce && !CanDodge()))
	{
		return false;
	}
	UAnimMontage* Montage = Dir == EMonsterDodgeDir::Left ? DodgeLeftMontage.Get()
		: Dir == EMonsterDodgeDir::Right ? DodgeRightMontage.Get() : DodgeBackMontage.Get();
	if (!Montage)
	{
		Dir = EMonsterDodgeDir::Back;
		Montage = DodgeBackMontage ? DodgeBackMontage.Get() : (DodgeLeftMontage ? DodgeLeftMontage.Get() : DodgeRightMontage.Get());
	}
	if (!Montage || !PlayTacticMontage(Montage))
	{
		return false;
	}

	FVector Away = -GetActorForwardVector();
	if (IsValid(From))
	{
		const FVector D = (GetActorLocation() - From->GetActorLocation()).GetSafeNormal2D();
		if (!D.IsNearlyZero()) Away = D;
	}
	Away.Z = 0.0f;
	const FVector Right = GetActorRightVector().GetSafeNormal2D();
	switch (Dir)
	{
	case EMonsterDodgeDir::Left:  DodgeDir = (-Right + Away * 0.45f).GetSafeNormal2D(); break;
	case EMonsterDodgeDir::Right: DodgeDir = (Right + Away * 0.45f).GetSafeNormal2D(); break;
	default:                      DodgeDir = Away.GetSafeNormal2D(); break;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	DodgeMontagePlaying = Montage;
	DodgeDone = 0.0f;
	DodgeReadyTime = Now + DodgeCooldown;
	if (DodgeInvulnerableTime > 0.0f && CharacterDataComp)
	{
		CharacterDataComp->ActionTags.AddTag(FCombatTags::State_Invulnerable);
		bInvulnerableTagged = true;
		InvulnerableUntil = Now + DodgeInvulnerableTime;
	}
	ActiveMoveIndex = -1;
	if (bInAttackRound)
	{
		bInAttackRound = false;
		bAttackRoundFinished = true;
	}
	CancelPendingAttack();
	return true;
}

bool AMonsterCharacter::PlayTacticMontage(UAnimMontage* Montage, float PlayRate)
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	UAnimInstance* AnimInst = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	return Montage && AnimInst && AnimInst->Montage_Play(Montage, PlayRate) > 0.0f;
}

bool AMonsterCharacter::WantsCounter() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < CounterUntil;
}

void AMonsterCharacter::ClearAttackTarget()
{
	if (UBlackboardComponent* BB = UAIBlueprintHelperLibrary::GetBlackboard(this))
	{
		BB->ClearValue(TEXT("attackTarget"));
	}
}

void AMonsterCharacter::ApplyParried(float Seconds)
{
	if (!IsAlive() || bUninterruptibleAttack)
	{
		return;
	}
	InterruptAttack();
	ClearCounter();
	HitReactTimes.Reset();
	UAnimMontage* Montage = ParriedMontage ? ParriedMontage.Get() : (GuardBreakMontage ? GuardBreakMontage.Get() : HitMontage.Get());
	if (Montage)
	{
		const float Len = Montage->GetPlayLength() / FMath::Max(0.01f, Montage->RateScale);
		PlayTacticMontage(Montage, FMath::Clamp(Len / FMath::Max(0.2f, Seconds), 0.3f, 3.0f));
	}
}

bool AMonsterCharacter::TryGuardAgainst(const AActor* Attacker)
{
	if (GuardChance <= 0.0f || !IsAlive() || !IsValid(Attacker) || !GetWorld())
	{
		return false;
	}
	if (GetWorld()->GetTimeSeconds() < GuardDisabledUntil || ActiveMoveIndex >= 0 || DodgeMontagePlaying.IsValid())
	{
		return false;
	}
	// 受击、吼叫等动作中不能挡；正在播格挡动作可以继续挡
	if (IsBusy())
	{
		const USkeletalMeshComponent* MeshComp = GetMesh();
		const UAnimInstance* AnimInst = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
		if (!GuardMontage || !AnimInst || !AnimInst->Montage_IsPlaying(GuardMontage))
		{
			return false;
		}
	}
	const FVector ToAttacker = (Attacker->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const float CosLimit = FMath::Cos(FMath::DegreesToRadians(GuardAngle * 0.5f));
	if (FVector::DotProduct(GetActorForwardVector().GetSafeNormal2D(), ToAttacker) < CosLimit)
	{
		return false;
	}
	if (FMath::FRand() >= GuardChance)
	{
		return false;
	}
	GuardedFrame = GFrameCounter;
	return true;
}

void AMonsterCharacter::TickTactics(float DeltaTime)
{
	if (!GetWorld())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();

	if (bInvulnerableTagged && Now >= InvulnerableUntil)
	{
		if (CharacterDataComp) CharacterDataComp->ActionTags.RemoveTag(FCombatTags::State_Invulnerable);
		bInvulnerableTagged = false;
	}
	if (!IsAlive())
	{
		ActiveMoveIndex = -1;
		bActiveMoveSuperArmor = false;
		bActiveMoveInWindup = false;
		if (TelegraphComp)
		{
			TelegraphComp->ClearTelegraph();
		}
		DodgeMontagePlaying.Reset();
		return;
	}

	// 闪避位移：先快后慢
	if (UAnimMontage* DM = DodgeMontagePlaying.Get())
	{
		const float Pos = GetMontagePosition(DM);
		if (Pos < 0.0f)
		{
			DodgeMontagePlaying.Reset();
		}
		else
		{
			const float Alpha = FMath::Clamp((Pos - DodgeMoveStart) / FMath::Max(0.01f, DodgeMoveEnd - DodgeMoveStart), 0.0f, 1.0f);
			const float Want = (1.0f - FMath::Square(1.0f - Alpha)) * DodgeDistance;
			const float Step = Want - DodgeDone;
			if (Step > 0.0f)
			{
				AddActorWorldOffset(DodgeDir * Step, true);
				DodgeDone = Want;
			}
		}
	}

	if (ActiveMoveIndex < 0)
	{
		return;
	}
	UAnimMontage* MM = ActiveMoveMontage.Get();
	const float Pos = GetMontagePosition(MM);
	if (Pos < 0.0f || !AttackMoves.IsValidIndex(ActiveMoveIndex))
	{
		// 招式动作结束（或被打断）：这一轮进攻结束
		ActiveMoveIndex = -1;
		bActiveMoveSuperArmor = false;
		bActiveMoveInWindup = false;
		if (bInAttackRound)
		{
			bInAttackRound = false;
			bAttackRoundFinished = true;
		}
		return;
	}
	// 蓄力前摇结束：恢复正常播速干脆劈落
	if (bActiveMoveInWindup && Pos >= ActiveMoveWindupDuration)
	{
		bActiveMoveInWindup = false;
		if (USkeletalMeshComponent* SkelMesh = GetMesh())
		{
			if (UAnimInstance* AnimInst = SkelMesh->GetAnimInstance())
			{
				AnimInst->Montage_SetPlayRate(MM, ActiveMoveBasePlayRate);
			}
		}
	}
	const FMonsterAttackMove& Move = AttackMoves[ActiveMoveIndex];
	AActor* Target = ActiveMoveTarget.Get();

	// 前冲：原地动作在出招时段里向前推进，贴到目标身前停下
	if (Move.LungeDistance > 0.0f && Pos >= Move.LungeStart && LungeDone < Move.LungeDistance)
	{
		const float Alpha = FMath::Clamp((Pos - Move.LungeStart) / FMath::Max(0.01f, Move.LungeEnd - Move.LungeStart), 0.0f, 1.0f);
		const float Want = Alpha * Move.LungeDistance;
		float Step = Want - LungeDone;
		LungeDone = Want;
		if (Step > 0.0f && Target)
		{
			float TargetRadius = 40.0f;
			if (const ACharacter* TC = Cast<ACharacter>(Target))
			{
				TargetRadius = TC->GetCapsuleComponent()->GetScaledCapsuleRadius();
			}
			const float StopDist = GetCapsuleComponent()->GetScaledCapsuleRadius() + TargetRadius + 70.0f;
			const float Gap = FVector::Dist2D(Target->GetActorLocation(), GetActorLocation()) - StopDist;
			Step = FMath::Clamp(Gap, 0.0f, Step);
		}
		if (Step > 0.0f)
		{
			AddActorWorldOffset(GetActorForwardVector().GetSafeNormal2D() * Step, true);
		}
	}

	// 连招：到接续时间掷一次骰子，目标还在下一招范围内就接上
	if (!bComboRolled && AttackMoves.IsValidIndex(Move.ComboNext) && MM)
	{
		const float ChainAt = Move.ComboTime > 0.0f ? Move.ComboTime : FMath::Max(0.0f, MM->GetPlayLength() - 0.3f);
		if (Pos >= ChainAt)
		{
			bComboRolled = true;
			const FMonsterAttackMove& Next = AttackMoves[Move.ComboNext];
			const ACombatCharacter* CombatTarget = Cast<ACombatCharacter>(Target);
			const bool bTargetOk = Target && (!CombatTarget || CombatTarget->IsAlive());
			if (bTargetOk && FMath::FRand() < Move.ComboChance
				&& FVector::Dist2D(Target->GetActorLocation(), GetActorLocation()) <= Next.MaxRange + 60.0f)
			{
				const int32 NextIndex = Move.ComboNext;
				StartAttackMove(NextIndex, Target);
			}
		}
	}
}

void AMonsterCharacter::SelfOnHurt(float Damage, FVector HitLocation, bool bHitReact)
{
	if (TelegraphComp && TelegraphComp->HandleOwnerHurt(Damage))
	{
		// 已跨过随机血线并立刻硬顶发动不可打断闪光攻击，跳过本次受击硬直动作
		Super::SelfOnHurt(Damage, HitLocation, false);
		return;
	}
	PlayMonsterHurtFeedback(bHitReact);
	Super::SelfOnHurt(Damage, HitLocation, bHitReact);
}

void AMonsterCharacter::SelfOnDead()
{
	if (TelegraphComp)
	{
		TelegraphComp->ClearTelegraph();
	}
	PlayMonsterDeathFeedback();
	Super::SelfOnDead();

	// Boss 或关底怪死亡 → 原地出现去下一关（最后一关为回营地）的传送门
	if (bStageGuardian || (CharacterDataComp && CharacterDataComp->bIsBoss))
	{
		UStageFlowSettings::HandleBossKilled(this);
	}
}

int32 AMonsterCharacter::ConsumeKillSkillExp()
{
	if (bKillSkillExpGranted)
	{
		return 0;
	}
	bKillSkillExpGranted = true;
	// 最后一关的 Boss 不给技能经验（之后回营地就清空了）
	if (CharacterDataComp && CharacterDataComp->bIsBoss && !UStageFlowSettings::BossGivesSkillExp(this))
	{
		return 0;
	}
	if (IsValid(MonsterDataComp) && MonsterDataComp->baseVo)
	{
		return FMath::Max(0, MonsterDataComp->baseVo->Exp);
	}
	return 0;
}

#if WITH_EDITOR
static void CollectReachableGraphNodes(UEdGraphNode* StartNode, TSet<UEdGraphNode*>& OutNodes)
{
	if (!StartNode || OutNodes.Contains(StartNode))
	{
		return;
	}
	OutNodes.Add(StartNode);
	for (UEdGraphPin* Pin : StartNode->Pins)
	{
		if (!Pin)
		{
			continue;
		}
		for (UEdGraphPin* LinkedPin : Pin->LinkedTo)
		{
			if (LinkedPin && LinkedPin->GetOwningNode())
			{
				CollectReachableGraphNodes(LinkedPin->GetOwningNode(), OutNodes);
			}
		}
	}
}
#endif

bool AMonsterCharacter::PruneMonsterBaseBlueprint(UBlueprint* MonsterBaseBP)
{
#if WITH_EDITOR
	if (!IsValid(MonsterBaseBP))
	{
		return false;
	}

	MonsterBaseBP->Modify();

	// 1. 从 EventGraph 中只保留：
	//    - Event OnHurt 链（IsAlive -> NewHUD.wbp_character -> Spawn BP_DamagePopUp；断开后面硬编码的 HitSound / HitMontage，由 C++ PlayMonsterHurtFeedback 统一驱动）
	//    - AIPerception OnTargetPerceptionUpdated 链（Cast HeroCharacter -> 设置 attackTarget）
	//    其余重复的 ReceiveBeginPlay / Attack / ResetIdleTarget / OnDead 节点全部移除（改由 AMonsterCharacter C++ 统一驱动）
	for (UEdGraph* Graph : MonsterBaseBP->UbergraphPages)
	{
		if (!Graph)
		{
			continue;
		}
		Graph->Modify();

		// 找到 SpawnActor(BP_DamagePopUp) 节点，断开其 then 引脚（后面是旧的硬编码 PlaySoundAtLocation -> PlayMontage_Hit）
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (!Node)
			{
				continue;
			}
			if (Node->GetClass()->GetName().Contains(TEXT("SpawnActorFromClass")))
			{
				for (UEdGraphPin* Pin : Node->Pins)
				{
					if (Pin && Pin->Direction == EGPD_Output && Pin->PinName == TEXT("then"))
					{
						Pin->BreakAllPinLinks();
					}
				}
			}
		}

		// 找到 OnHurt 事件节点与 AIPerception 绑定事件节点，只保留从它们可达的子图
		TSet<UEdGraphNode*> KeepNodes;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (!Node)
			{
				continue;
			}
			if (UK2Node_Event* Ev = Cast<UK2Node_Event>(Node))
			{
				const FName EvName = Ev->EventReference.GetMemberName();
				if (EvName == TEXT("OnHurt"))
				{
					CollectReachableGraphNodes(Node, KeepNodes);
				}
			}
			if (UK2Node_ComponentBoundEvent* BoundEv = Cast<UK2Node_ComponentBoundEvent>(Node))
			{
				if (BoundEv->DelegatePropertyName.ToString().Contains(TEXT("Perception")))
				{
					CollectReachableGraphNodes(Node, KeepNodes);
				}
			}
		}

		// 收集并移除不在 KeepNodes 里的所有旧节点（OnDead/Attack/ResetIdleTarget/BeginPlay/硬编码HitSound与HitMontage）
		TArray<UEdGraphNode*> ToRemove;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (Node && !KeepNodes.Contains(Node))
			{
				ToRemove.Add(Node);
			}
		}
		for (UEdGraphNode* OldNode : ToRemove)
		{
			OldNode->BreakAllNodeLinks();
			Graph->RemoveNode(OldNode);
		}
	}

	// 2. 移除 BP_MonsterBase 上旧的重复蓝图变量 initPos / AttackingOnInit（已升级为 C++ 属性 InitPos / bAttackingOnInit）
	MonsterBaseBP->NewVariables.RemoveAll([](const FBPVariableDescription& Var)
	{
		return Var.VarName == TEXT("initPos") || Var.VarName == TEXT("AttackingOnInit");
	});

	// 3. 移除 BP_MonsterBase 上可能从 SkeletonLight 复制过来的 StaticMeshComponent（保留 AIPerception）
	if (USimpleConstructionScript* SCS = MonsterBaseBP->SimpleConstructionScript)
	{
		TArray<USCS_Node*> NodesToDelete;
		for (USCS_Node* Node : SCS->GetAllNodes())
		{
			if (Node && Node->ComponentClass && Node->ComponentClass->IsChildOf(UStaticMeshComponent::StaticClass()))
			{
				NodesToDelete.Add(Node);
			}
		}
		for (USCS_Node* Node : NodesToDelete)
		{
			SCS->RemoveNodeAndPromoteChildren(Node);
		}
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(MonsterBaseBP);
	return true;
#else
	return false;
#endif
}

bool AMonsterCharacter::DisableLegacyDamagePopUpInMonsterBase(UBlueprint* MonsterBaseBP)
{
#if WITH_EDITOR
	if (!IsValid(MonsterBaseBP))
	{
		return false;
	}

	bool bModified = false;
	MonsterBaseBP->Modify();

	for (UEdGraph* Graph : MonsterBaseBP->UbergraphPages)
	{
		if (!Graph)
		{
			continue;
		}
		Graph->Modify();

		TArray<UEdGraphNode*> SpawnNodesToRemove;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (!Node || !Node->GetClass()->GetName().Contains(TEXT("SpawnActorFromClass")))
			{
				continue;
			}
			for (UEdGraphPin* Pin : Node->Pins)
			{
				if (Pin && (Pin->PinName == TEXT("Class") || Pin->PinName == TEXT("ActorClass")) &&
					Pin->DefaultObject && Pin->DefaultObject->GetName().Contains(TEXT("BP_DamagePopUp")))
				{
					SpawnNodesToRemove.Add(Node);
					break;
				}
			}
		}

		for (UEdGraphNode* Node : SpawnNodesToRemove)
		{
			Node->BreakAllNodeLinks();
			Graph->RemoveNode(Node);
			bModified = true;
		}
	}

	if (bModified)
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(MonsterBaseBP);
	}
	return bModified;
#else
	return false;
#endif
}

bool AMonsterCharacter::CleanupMonsterChildBlueprint(UBlueprint* ChildBP)
{
#if WITH_EDITOR
	if (!IsValid(ChildBP))
	{
		return false;
	}

	ChildBP->Modify();

	// 1. 清空子类重复拷贝的 EventGraph 节点（全部逻辑已上移至 BP_MonsterBase + AMonsterCharacter）
	for (UEdGraph* Graph : ChildBP->UbergraphPages)
	{
		if (!Graph)
		{
			continue;
		}
		Graph->Modify();
		TArray<UEdGraphNode*> AllNodes = Graph->Nodes;
		for (UEdGraphNode* Node : AllNodes)
		{
			if (Node)
			{
				Node->BreakAllNodeLinks();
				Graph->RemoveNode(Node);
			}
		}
	}

	// 2. 清理子类重复的蓝图变量 initPos / AttackingOnInit
	ChildBP->NewVariables.RemoveAll([](const FBPVariableDescription& Var)
	{
		return Var.VarName == TEXT("initPos") || Var.VarName == TEXT("AttackingOnInit");
	});

	// 3. 清理子类重复的 AIPerception 组件（现在由 BP_MonsterBase 统一提供）
	if (USimpleConstructionScript* SCS = ChildBP->SimpleConstructionScript)
	{
		TArray<USCS_Node*> NodesToDelete;
		for (USCS_Node* Node : SCS->GetAllNodes())
		{
			if (Node && Node->ComponentClass && Node->ComponentClass->GetName().Contains(TEXT("AIPerception")))
			{
				NodesToDelete.Add(Node);
			}
		}
		for (USCS_Node* Node : NodesToDelete)
		{
			SCS->RemoveNodeAndPromoteChildren(Node);
		}
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(ChildBP);
	return true;
#else
	return false;
#endif
}

int32 AMonsterCharacter::RebindBTTaskToMonsterBase(UBlueprint* BTTaskBP)
{
#if WITH_EDITOR
	if (!IsValid(BTTaskBP))
	{
		return 0;
	}

	int32 ReboundCount = 0;
	TArray<UEdGraph*> AllGraphs;
	BTTaskBP->GetAllGraphs(AllGraphs);

	for (UEdGraph* Graph : AllGraphs)
	{
		if (!Graph)
		{
			continue;
		}
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			UK2Node_CallFunction* CallNode = Cast<UK2Node_CallFunction>(Node);
			if (!CallNode)
			{
				continue;
			}
			const FName FuncName = CallNode->FunctionReference.GetMemberName();
			if (FuncName == TEXT("Attack") || FuncName == TEXT("ResetIdleTarget"))
			{
				BTTaskBP->Modify();
				Graph->Modify();
				CallNode->Modify();
				CallNode->FunctionReference.SetExternalMember(FuncName, AMonsterCharacter::StaticClass());
				CallNode->ReconstructNode();
				++ReboundCount;
			}
		}
	}

	if (ReboundCount > 0)
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BTTaskBP);
	}
	return ReboundCount;
#else
	return 0;
#endif
}

bool AMonsterCharacter::SetBlueprintComponentSocket(UBlueprint* BP, FName ComponentName, FName SocketName)
{
#if WITH_EDITOR
	if (!IsValid(BP) || !BP->SimpleConstructionScript)
	{
		return false;
	}
	for (USCS_Node* Node : BP->SimpleConstructionScript->GetAllNodes())
	{
		if (Node && Node->GetVariableName() == ComponentName)
		{
			BP->Modify();
			Node->Modify();
			Node->AttachToName = SocketName;
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
			return true;
		}
	}
	return false;
#else
	return false;
#endif
}
