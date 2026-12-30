#include "basic_tps/Core/Character/HeroFacingComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "basic_tps/Core/Character/HeroCharacter.h"

UHeroFacingComponent::UHeroFacingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UHeroFacingComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!bEnableIdleFreeOrbit)
	{
		return;
	}

	if (AHeroCharacter* Hero = Cast<AHeroCharacter>(GetOwner()))
	{
		Hero->bUseControllerRotationYaw = false;
		if (UCharacterMovementComponent* MoveComp = Hero->GetCharacterMovement())
		{
			MoveComp->bUseControllerDesiredRotation = false;
			MoveComp->bOrientRotationToMovement = false;
		}
	}
}

void UHeroFacingComponent::NotifyActionTriggered()
{
	// 给无蒙太奇的瞬发动作一个短暂的对齐窗口；一旦转正或动作蒙太奇接管后会自然结束
	PendingActionAlignTime = FMath::Max(PendingActionAlignTime, 0.22f);
}

bool UHeroFacingComponent::HasActiveActionMontage(const AHeroCharacter* Hero) const
{
	const USkeletalMeshComponent* HeroMesh = Hero ? Hero->GetMesh() : nullptr;
	const UAnimInstance* AnimInst = HeroMesh ? HeroMesh->GetAnimInstance() : nullptr;
	if (!AnimInst)
	{
		return false;
	}

	const UAnimMontage* BlockOverlay = Hero->BlockArmMontage.Get();
	const UAnimMontage* HeavyHit = Hero->GetHeavyHitMontage();
	const UAnimMontage* DrinkAnim = Hero->DrinkMontage.Get();

	for (const FAnimMontageInstance* Instance : AnimInst->MontageInstances)
	{
		if (!Instance || !Instance->IsPlaying())
		{
			continue;
		}
		const UAnimMontage* Montage = Instance->Montage;
		if (!Montage || Montage == BlockOverlay || Montage == HeavyHit || Montage == DrinkAnim)
		{
			continue;
		}
		return true;
	}
	return false;
}

bool UHeroFacingComponent::ShouldAlignToCamera(const AHeroCharacter* Hero) const
{
	if (!Hero || !Hero->IsAlive())
	{
		return false;
	}

	const UCharacterMovementComponent* MoveComp = Hero->GetCharacterMovement();
	if (!MoveComp || MoveComp->MovementMode == MOVE_None)
	{
		return false;
	}

	// 1. 跳跃或滞空
	if (MoveComp->IsFalling())
	{
		return true;
	}

	// 2. 正在输入移动方向（WASD / 手柄移动 / 冲刺）
	if (MoveComp->GetCurrentAcceleration().SizeSquared2D() > 10.0f
		|| Hero->GetPendingMovementInputVector().SizeSquared2D() > 1e-4f)
	{
		return true;
	}

	// 3. 正在执行攻击、技能、闪避等主动动作蒙太奇
	if (HasActiveActionMontage(Hero))
	{
		return true;
	}

	// 4. 瞬发动作刚触发，尚未转正
	if (PendingActionAlignTime > 0.0f && !bAlignedToCamera)
	{
		return true;
	}

	return false;
}

void UHeroFacingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bEnableIdleFreeOrbit)
	{
		return;
	}

	AHeroCharacter* Hero = Cast<AHeroCharacter>(GetOwner());
	if (!Hero)
	{
		return;
	}

	// 防止蓝图或外部状态意外重新开启胶囊体强制绑定相机 Yaw
	if (Hero->bUseControllerRotationYaw)
	{
		Hero->bUseControllerRotationYaw = false;
	}

	if (PendingActionAlignTime > 0.0f)
	{
		PendingActionAlignTime = FMath::Max(0.0f, PendingActionAlignTime - DeltaTime);
	}

	const AController* Ctrl = Hero->GetController();
	if (!Ctrl || !ShouldAlignToCamera(Hero))
	{
		bAligningActive = false;
		bAlignedToCamera = false;
		return;
	}

	bAligningActive = true;

	const FRotator CurrentRot = Hero->GetActorRotation();
	const double TargetYaw = FRotator::NormalizeAxis(Ctrl->GetControlRotation().Yaw);
	const double CurrentYaw = FRotator::NormalizeAxis(CurrentRot.Yaw);
	const double DeltaYaw = FRotator::NormalizeAxis(TargetYaw - CurrentYaw);

	if (bAlignedToCamera)
	{
		// 已对齐后，在持续移动/攻击/跳跃期间严格保持与相机朝向一致
		if (FMath::Abs(DeltaYaw) > 0.01)
		{
			Hero->SetActorRotation(FRotator(CurrentRot.Pitch, TargetYaw, CurrentRot.Roll));
		}
		return;
	}

	const double MaxStep = static_cast<double>(FMath::Max(180.0f, AlignTurnSpeedDegPerSec)) * static_cast<double>(DeltaTime);
	const double SnapTol = static_cast<double>(FMath::Max(0.1f, AlignSnapThresholdDeg));
	if (FMath::Abs(DeltaYaw) <= FMath::Max(MaxStep, SnapTol))
	{
		Hero->SetActorRotation(FRotator(CurrentRot.Pitch, TargetYaw, CurrentRot.Roll));
		bAlignedToCamera = true;
		PendingActionAlignTime = 0.0f;
	}
	else
	{
		const double NewYaw = FRotator::NormalizeAxis(CurrentYaw + (DeltaYaw > 0.0 ? MaxStep : -MaxStep));
		Hero->SetActorRotation(FRotator(CurrentRot.Pitch, NewYaw, CurrentRot.Roll));
	}
}
