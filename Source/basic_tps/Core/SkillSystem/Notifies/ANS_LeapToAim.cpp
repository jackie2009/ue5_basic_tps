#include "ANS_LeapToAim.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "basic_tps/Core/NotifyState/CombatGameplayTags.h"

FVector UANS_LeapToAim::ResolveTarget(ACharacter* Owner) const
{
	const FVector Start = Owner->GetActorLocation();
	float Distance = FallbackDistance;
	FVector Dir = Owner->GetActorForwardVector().GetSafeNormal2D();

	if (const ACombatCharacter* CC = Cast<ACombatCharacter>(Owner))
	{
		if (const USkillLogicBase* Logic = CC->SkillComp ? CC->SkillComp->ActiveSkillLogic.Get() : nullptr)
		{
			if (Logic->LeapDistance > 0.0f)
			{
				Distance = Logic->LeapDistance;
			}
			if (!Logic->LeapDirection.IsNearlyZero())
			{
				Dir = Logic->LeapDirection.GetSafeNormal2D();
			}
		}
	}

	FVector Target = Start + Dir * Distance;

	// 落点贴地：从高处往下找地面，站在地面上（胶囊半高）
	const float HalfHeight = Owner->GetCapsuleComponent() ? Owner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0f;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LeapGround), false, Owner);
	if (Owner->GetWorld()->LineTraceSingleByChannel(Hit, Target + FVector(0, 0, 500.0f), Target - FVector(0, 0, 1500.0f), ECC_WorldStatic, Params))
	{
		Target.Z = Hit.ImpactPoint.Z + HalfHeight;
	}
	return Target;
}

void UANS_LeapToAim::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	ACharacter* Owner = MeshComp ? Cast<ACharacter>(MeshComp->GetOwner()) : nullptr;
	if (!Owner || !Owner->GetWorld() || !Owner->GetWorld()->IsGameWorld()) return;

	// 按弹射角度与通知时长反推抛物线：水平匀速；竖直初速度按仰角确定，重力调到正好在通知结束时落到目标点
	UCharacterMovementComponent* Move = Owner->GetCharacterMovement();
	if (!Move) return;
	const FVector Start = Owner->GetActorLocation();
	const FVector Delta = ResolveTarget(Owner) - Start;
	const float T = FMath::Max(0.05f, TotalDuration);
	const float BaseG = FMath::Max(1.0f, -Move->GetGravityZ() / FMath::Max(KINDA_SMALL_NUMBER, Move->GravityScale));

	float AngleDeg = LaunchAngle;
	if (const ACombatCharacter* CC = Cast<ACombatCharacter>(Owner))
	{
		if (const USkillLogicBase* Logic = CC->SkillComp ? CC->SkillComp->ActiveSkillLogic.Get() : nullptr)
		{
			if (Logic->LeapLaunchAngle > 0.0f)
			{
				AngleDeg = Logic->LeapLaunchAngle;
			}
		}
	}
	// 动态缩短水平距离时需要接近垂直的角度，才能维持原来的竖直速度；仍避开 tan(90°) 奇点。
	AngleDeg = FMath::Clamp(AngleDeg, 5.0f, 89.999f);

	const float Vxy = Delta.Size2D() / T;
	float Vz = Vxy * FMath::Tan(FMath::DegreesToRadians(AngleDeg));
	float G = 2.0f * (Vz * T - Delta.Z) / (T * T);
	if (G < BaseG * 0.2f)
	{
		G = BaseG;
		Vz = Delta.Z / T + 0.5f * G * T;
	}

	FLeapState& S = States.FindOrAdd(MeshComp);
	S.SavedGravityScale = Move->GravityScale;
	S.Velocity = FVector(Delta.X / T, Delta.Y / T, Vz);
	Move->GravityScale = G / BaseG;

	const FVector Dir = Delta.GetSafeNormal2D();
	if (!Dir.IsNearlyZero())
	{
		Owner->SetActorRotation(Dir.Rotation());
	}
	Owner->LaunchCharacter(S.Velocity, true, true);
	if (bInvulnerable)
	{
		if (ACombatCharacter* CC = Cast<ACombatCharacter>(Owner); CC && CC->CharacterDataComp)
		{
			CC->CharacterDataComp->ActionTags.AddTag(FCombatTags::State_Invulnerable);
		}
	}
}

void UANS_LeapToAim::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);
	// 空中保持起跳时的水平速度（不受空中操控 / 空中减速影响），竖直交给重力
	const FLeapState* S = States.Find(MeshComp);
	ACharacter* Owner = MeshComp ? Cast<ACharacter>(MeshComp->GetOwner()) : nullptr;
	UCharacterMovementComponent* Move = Owner ? Owner->GetCharacterMovement() : nullptr;
	if (S && Move && Move->IsFalling())
	{
		Move->Velocity.X = S->Velocity.X;
		Move->Velocity.Y = S->Velocity.Y;
	}
}

void UANS_LeapToAim::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	ACharacter* Owner = MeshComp ? Cast<ACharacter>(MeshComp->GetOwner()) : nullptr;
	if (const FLeapState* S = States.Find(MeshComp); S && Owner && Owner->GetCharacterMovement())
	{
		UCharacterMovementComponent* Move = Owner->GetCharacterMovement();
		Move->GravityScale = S->SavedGravityScale;
		// 跳跃通知结束后不要延续弹射的水平速度，避免落地后继续滑过目标。
		Move->Velocity.X = 0.0f;
		Move->Velocity.Y = 0.0f;
	}
	States.Remove(MeshComp);
	if (!Owner) return;
	if (ACombatCharacter* CC = Cast<ACombatCharacter>(Owner); CC && CC->CharacterDataComp)
	{
		CC->CharacterDataComp->ActionTags.RemoveTag(FCombatTags::State_Invulnerable);
	}
}
