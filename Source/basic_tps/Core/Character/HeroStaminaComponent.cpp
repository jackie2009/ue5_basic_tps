#include "basic_tps/Core/Character/HeroStaminaComponent.h"

#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/NotifyState/CombatGameplayTags.h"

UHeroStaminaComponent::UHeroStaminaComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UHeroStaminaComponent::BeginPlay()
{
	Super::BeginPlay();
	CurrentStamina = MaxStamina;
	bExhausted = false;
	bShiftHeld = false;
	bShiftUsedForSprint = false;
	bSprinting = false;

	if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(GetOwner()))
	{
		ResolveFollowCamera(Hero);
	}
}

void UHeroStaminaComponent::HandleShiftPressed()
{
	const UWorld* WorldPtr = GetWorld();
	ShiftPressTime = WorldPtr ? WorldPtr->GetTimeSeconds() : 0.0;
	bShiftHeld = true;
	bShiftUsedForSprint = false;
}

bool UHeroStaminaComponent::HandleShiftReleased()
{
	const UWorld* WorldPtr = GetWorld();
	const double Now = WorldPtr ? WorldPtr->GetTimeSeconds() : 0.0;
	const bool bWasHeld = bShiftHeld;
	const bool bWasSprint = bShiftUsedForSprint;
	const double HeldSec = Now - ShiftPressTime;

	bShiftHeld = false;
	bShiftUsedForSprint = false;
	bSprinting = false;

	return bWasHeld && !bWasSprint && HeldSec < static_cast<double>(HoldSprintThreshold);
}

void UHeroStaminaComponent::HandleShiftCanceled()
{
	bShiftHeld = false;
	bShiftUsedForSprint = false;
	bSprinting = false;
}

bool UHeroStaminaComponent::CanDodge() const
{
	return !bExhausted && CurrentStamina >= DodgeStaminaCost;
}

bool UHeroStaminaComponent::ConsumeDodgeStamina()
{
	if (!CanDodge())
	{
		return false;
	}
	CurrentStamina = FMath::Max(0.0f, CurrentStamina - DodgeStaminaCost);
	const UWorld* WorldPtr = GetWorld();
	LastConsumeTime = WorldPtr ? WorldPtr->GetTimeSeconds() : 0.0;
	if (CurrentStamina <= KINDA_SMALL_NUMBER)
	{
		CurrentStamina = 0.0f;
		bExhausted = true;
	}
	bSprinting = false;
	return true;
}

float UHeroStaminaComponent::GetStaminaPercent() const
{
	return MaxStamina > KINDA_SMALL_NUMBER ? FMath::Clamp(CurrentStamina / MaxStamina, 0.0f, 1.0f) : 1.0f;
}

void UHeroStaminaComponent::RefillFull()
{
	CurrentStamina = MaxStamina;
	bExhausted = false;
	bSprinting = false;
}

bool UHeroStaminaComponent::CanHeroSprintNow(const AHeroCharacter* Hero) const
{
	if (!Hero || !Hero->IsAlive() || Hero->IsDrinkingPotion())
	{
		return false;
	}
	if (const UCharacterMovementComponent* MoveComp = Hero->GetCharacterMovement())
	{
		if (!MoveComp->IsMovingOnGround())
		{
			return false;
		}
		// 站着不动按住 Shift 不算冲刺，也不空耗体力
		const bool bHasSpeed = Hero->GetVelocity().SizeSquared2D() >= 45.0f * 45.0f;
		const bool bHasInput = MoveComp->GetCurrentAcceleration().SizeSquared2D() >= 10.0f * 10.0f;
		if (!bHasSpeed && !bHasInput)
		{
			return false;
		}
	}
	if (Hero->CharacterDataComp && (Hero->CharacterDataComp->ActionTags.HasTag(FCombatTags::State_LockSkill)
		|| Hero->CharacterDataComp->ActionTags.HasTag(FCombatTags::State_LockMove)))
	{
		return false;
	}
	return true;
}

UCameraComponent* UHeroStaminaComponent::ResolveFollowCamera(const AHeroCharacter* Hero)
{
	if (CachedCamera.IsValid())
	{
		return CachedCamera.Get();
	}
	if (!Hero)
	{
		return nullptr;
	}
	if (UCameraComponent* Cam = Hero->FindComponentByClass<UCameraComponent>())
	{
		CachedCamera = Cam;
		if (BaseCameraFov < 0.0f)
		{
			BaseCameraFov = Cam->FieldOfView;
		}
		return Cam;
	}
	return nullptr;
}

void UHeroStaminaComponent::UpdateSprintCameraFov(const AHeroCharacter* Hero, float DeltaTime)
{
	UCameraComponent* Cam = ResolveFollowCamera(Hero);
	if (!Cam || BaseCameraFov <= 0.0f)
	{
		return;
	}
	const float TargetFov = BaseCameraFov + (bSprinting ? SprintFovBonus : 0.0f);
	if (!FMath::IsNearlyEqual(Cam->FieldOfView, TargetFov, 0.02f))
	{
		Cam->SetFieldOfView(FMath::FInterpTo(Cam->FieldOfView, TargetFov, DeltaTime, SprintFovInterpSpeed));
	}
}

void UHeroStaminaComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const AHeroCharacter* Hero = Cast<AHeroCharacter>(GetOwner());
	const UWorld* WorldPtr = GetWorld();
	const double Now = WorldPtr ? WorldPtr->GetTimeSeconds() : 0.0;

	if (!Hero || !Hero->IsAlive())
	{
		bSprinting = false;
		bShiftHeld = false;
		bShiftUsedForSprint = false;
		UpdateSprintCameraFov(Hero, DeltaTime);
		return;
	}

	bool bWantSprint = false;
	if (bShiftHeld && (Now - ShiftPressTime) >= static_cast<double>(HoldSprintThreshold))
	{
		bShiftUsedForSprint = true;
		if (!bExhausted && CurrentStamina > KINDA_SMALL_NUMBER && CanHeroSprintNow(Hero))
		{
			bWantSprint = true;
		}
	}

	bSprinting = bWantSprint;

	if (bSprinting)
	{
		CurrentStamina = FMath::Max(0.0f, CurrentStamina - SprintDrainPerSec * DeltaTime);
		LastConsumeTime = Now;
		if (CurrentStamina <= KINDA_SMALL_NUMBER)
		{
			CurrentStamina = 0.0f;
			bExhausted = true;
			bSprinting = false;
		}
	}
	// 按住 Shift 期间禁止恢复体力（即使已耗尽退回普通跑也不恢复），避免“耗尽→普通跑回一点→又冲刺→又耗尽”的波浪抽搐
	else if (!bShiftHeld && CurrentStamina < MaxStamina && (Now - LastConsumeTime) >= static_cast<double>(RegenDelay))
	{
		CurrentStamina = FMath::Min(MaxStamina, CurrentStamina + RegenPerSec * DeltaTime);
		if (bExhausted && CurrentStamina >= FMath::Min(ExhaustedRecoverThreshold, MaxStamina))
		{
			bExhausted = false;
		}
	}

	UpdateSprintCameraFov(Hero, DeltaTime);
}
