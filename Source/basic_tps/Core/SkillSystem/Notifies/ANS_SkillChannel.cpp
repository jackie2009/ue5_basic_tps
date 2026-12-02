#include "ANS_SkillChannel.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "SkillAreaHit.h"

void UANS_SkillChannel::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	if (!MeshComp || !MeshComp->GetWorld() || !MeshComp->GetWorld()->IsGameWorld()) return;
	if (States.Contains(MeshComp)) return; // 循环段绕回：接着上一圈的状态
	FChannelState& S = States.Add(MeshComp);
	S.BaseMeshRotation = MeshComp->GetRelativeRotation();
}

void UANS_SkillChannel::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);
	FChannelState* S = States.Find(MeshComp);
	ACombatCharacter* Owner = MeshComp ? Cast<ACombatCharacter>(MeshComp->GetOwner()) : nullptr;
	UAnimMontage* Montage = Cast<UAnimMontage>(Animation);
	if (!S || S->bEnding || !Owner) return;

	AHeroCharacter* Hero = Cast<AHeroCharacter>(Owner);
	// 英雄松开按键就收招；AI 没有按键，打一下后收招
	if (Hero && !Hero->IsSkillSlotInputHeld(Hero->ActiveSkillSlotIndex))
	{
		StopChannel(MeshComp, Montage, *S);
		return;
	}

	if (SpinDegreesPerSecond > 0.0f)
	{
		S->SpinYaw = FMath::Fmod(S->SpinYaw + SpinDegreesPerSecond * FrameDeltaTime, 360.0f);
		MeshComp->SetRelativeRotation(S->BaseMeshRotation + FRotator(0.0f, S->SpinYaw, 0.0f));
	}

	S->TimeToNextTick -= FrameDeltaTime;
	while (S->TimeToNextTick <= 0.0f)
	{
		S->TimeToNextTick += TickInterval;
		if (!S->bFirstTickPaid && Hero)
		{
			// 体力进入无力区就转不动了
			if (!Hero->CanHeroAttack())
			{
				StopChannel(MeshComp, Montage, *S);
				return;
			}
			Hero->CaptureAttackStaminaZoneSnapshot();
			Hero->ConsumeStamina(StaminaPerTick);
		}
		S->bFirstTickPaid = false;

		const int32 Hits = SkillAreaHit::HitAround(Owner, Owner->GetActorLocation(), Radius);
		if (Hero && Hits > 0 && RagePerTick > 0.0f)
		{
			Hero->AddRage(RagePerTick);
		}
		if (!Hero)
		{
			StopChannel(MeshComp, Montage, *S);
			return;
		}
	}
}

void UANS_SkillChannel::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	FChannelState* S = States.Find(MeshComp);
	if (!S) return;
	// 循环段绕回时也会走到这里：还在循环段、没在收招，就保留状态
	const UAnimMontage* Montage = Cast<UAnimMontage>(Animation);
	const UAnimInstance* Anim = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	const bool bStillLooping = !S->bEnding && Montage && Anim && Anim->Montage_IsPlaying(Montage)
		&& Anim->Montage_GetCurrentSection(Montage) == LoopSection;
	if (!bStillLooping)
	{
		Cleanup(MeshComp);
	}
}

void UANS_SkillChannel::StopChannel(USkeletalMeshComponent* MeshComp, UAnimMontage* Montage, FChannelState& S) const
{
	S.bEnding = true;
	if (MeshComp)
	{
		MeshComp->SetRelativeRotation(S.BaseMeshRotation);
		if (UAnimInstance* Anim = MeshComp->GetAnimInstance(); Anim && Montage && Anim->Montage_IsPlaying(Montage))
		{
			if (Montage->IsValidSectionName(EndSection))
			{
				Anim->Montage_JumpToSection(EndSection, Montage);
			}
			else
			{
				Anim->Montage_Stop(0.2f, Montage);
			}
		}
	}
}

void UANS_SkillChannel::Cleanup(USkeletalMeshComponent* MeshComp)
{
	if (FChannelState* S = States.Find(MeshComp); S && MeshComp)
	{
		MeshComp->SetRelativeRotation(S->BaseMeshRotation);
	}
	States.Remove(MeshComp);
}
