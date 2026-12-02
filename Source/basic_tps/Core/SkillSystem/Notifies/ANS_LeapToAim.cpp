#include "ANS_LeapToAim.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "basic_tps/Core/NotifyState/CombatGameplayTags.h"
#include "basic_tps/Core/Utils/CombatCameraUtils.h"

FVector UANS_LeapToAim::ResolveTarget(ACharacter* Owner) const
{
	const FVector Start = Owner->GetActorLocation();
	FVector Aim = Start + Owner->GetActorForwardVector() * FallbackDistance;
	bool bHasAim = false;

	// 玩家：准星指向的地面点
	if (Cast<APlayerController>(Owner->GetController()))
	{
		FVector Ground;
		if (UCombatCameraUtils::ProjectLocationToGround(Owner, MaxDistance * 3.0f, Ground))
		{
			Aim = Ground;
			bHasAim = true;
		}
	}
	// AI 或者准星没打到地面：当前技能目标
	if (!bHasAim)
	{
		if (const ACombatCharacter* CC = Cast<ACombatCharacter>(Owner))
		{
			const USkillLogicBase* Logic = CC->SkillComp ? CC->SkillComp->ActiveSkillLogic.Get() : nullptr;
			if (Logic && Logic->InitEffectContext.TargetActor)
			{
				Aim = Logic->InitEffectContext.TargetActor->GetActorLocation();
			}
		}
	}

	// 水平距离限制在 MaxDistance 内
	FVector Delta = Aim - Start;
	Delta.Z = 0.0f;
	if (Delta.SizeSquared() > FMath::Square(MaxDistance))
	{
		Delta = Delta.GetSafeNormal() * MaxDistance;
	}
	FVector Target = Start + Delta;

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

	FLeapState& S = States.FindOrAdd(MeshComp);
	S.Start = Owner->GetActorLocation();
	S.Target = ResolveTarget(Owner);
	S.Elapsed = 0.0f;
	S.Duration = FMath::Max(0.05f, TotalDuration);

	const FVector Dir = (S.Target - S.Start).GetSafeNormal2D();
	if (!Dir.IsNearlyZero())
	{
		Owner->SetActorRotation(Dir.Rotation());
	}
	if (UCharacterMovementComponent* Move = Owner->GetCharacterMovement())
	{
		Move->StopMovementImmediately();
		Move->SetMovementMode(MOVE_Flying);
	}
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
	FLeapState* S = States.Find(MeshComp);
	ACharacter* Owner = MeshComp ? Cast<ACharacter>(MeshComp->GetOwner()) : nullptr;
	if (!S || !Owner) return;

	S->Elapsed += FrameDeltaTime;
	const float A = FMath::Clamp(S->Elapsed / S->Duration, 0.0f, 1.0f);
	FVector Pos = FMath::Lerp(S->Start, S->Target, A);
	Pos.Z += 4.0f * ArcHeight * A * (1.0f - A);
	Owner->SetActorLocation(Pos, true);
}

void UANS_LeapToAim::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	ACharacter* Owner = MeshComp ? Cast<ACharacter>(MeshComp->GetOwner()) : nullptr;
	if (FLeapState* S = States.Find(MeshComp); S && Owner)
	{
		Owner->SetActorLocation(S->Target, true);
	}
	States.Remove(MeshComp);
	if (!Owner) return;
	if (UCharacterMovementComponent* Move = Owner->GetCharacterMovement())
	{
		Move->SetMovementMode(MOVE_Falling); // 交给移动组件落地
	}
	if (ACombatCharacter* CC = Cast<ACombatCharacter>(Owner); CC && CC->CharacterDataComp)
	{
		CC->CharacterDataComp->ActionTags.RemoveTag(FCombatTags::State_Invulnerable);
	}
}
