#include "basic_tps/Core/Presentation/FoliageOcclusionComponent.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace FoliageOcclusionParams
{
	static const FName CameraPosName(TEXT("CameraPos"));
	static const FName HeroChestPosName(TEXT("HeroChestPos"));
}

UFoliageOcclusionComponent::UFoliageOcclusionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// 在相机与角色移动更新完成之后写入 MPC，消除一帧延迟抖动
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UFoliageOcclusionComponent::BeginPlay()
{
	Super::BeginPlay();

	FVector CamLoc = FVector::ZeroVector;
	if (bEnableOcclusion && ResolveCameraLocation(CamLoc))
	{
		PushOcclusionParams(true, CamLoc, ResolveHeroChestLocation());
	}
	else
	{
		PushOcclusionParams(false, FVector::ZeroVector, FVector::ZeroVector);
	}
}

void UFoliageOcclusionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	PushOcclusionParams(false, FVector::ZeroVector, FVector::ZeroVector);
	Super::EndPlay(EndPlayReason);
}

void UFoliageOcclusionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!bEnableOcclusion || !OcclusionMPC)
	{
		PushOcclusionParams(false, FVector::ZeroVector, FVector::ZeroVector);
		return;
	}

	FVector CamLoc = FVector::ZeroVector;
	if (!ResolveCameraLocation(CamLoc))
	{
		PushOcclusionParams(false, FVector::ZeroVector, FVector::ZeroVector);
		return;
	}

	PushOcclusionParams(true, CamLoc, ResolveHeroChestLocation());
}

void UFoliageOcclusionComponent::PushOcclusionParams(bool bActive, const FVector& CameraLocation, const FVector& HeroChestLocation)
{
	if (!OcclusionMPC)
	{
		return;
	}
	UWorld* WorldPtr = GetWorld();
	if (!WorldPtr)
	{
		return;
	}
	if (UMaterialParameterCollectionInstance* MpcInst = WorldPtr->GetParameterCollectionInstance(OcclusionMPC))
	{
		MpcInst->SetVectorParameterValue(
			FoliageOcclusionParams::CameraPosName,
			FLinearColor(
				static_cast<float>(CameraLocation.X),
				static_cast<float>(CameraLocation.Y),
				static_cast<float>(CameraLocation.Z),
				bActive ? 1.0f : 0.0f));

		MpcInst->SetVectorParameterValue(
			FoliageOcclusionParams::HeroChestPosName,
			FLinearColor(
				static_cast<float>(HeroChestLocation.X),
				static_cast<float>(HeroChestLocation.Y),
				static_cast<float>(HeroChestLocation.Z),
				1.0f));
	}
}

bool UFoliageOcclusionComponent::ResolveCameraLocation(FVector& OutLocation) const
{
	const AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return false;
	}

	if (const APawn* OwnerPawn = Cast<APawn>(OwnerActor))
	{
		if (const APlayerController* PC = Cast<APlayerController>(OwnerPawn->GetController()))
		{
			if (const APlayerCameraManager* CamMgr = PC->PlayerCameraManager)
			{
				OutLocation = CamMgr->GetCameraLocation();
				return true;
			}
		}
	}

	if (const UCameraComponent* CamComp = OwnerActor->FindComponentByClass<UCameraComponent>())
	{
		OutLocation = CamComp->GetComponentLocation();
		return true;
	}

	return false;
}

FVector UFoliageOcclusionComponent::ResolveHeroChestLocation() const
{
	const AActor* OwnerActor = GetOwner();
	if (!OwnerActor)
	{
		return FVector::ZeroVector;
	}

	if (const ACharacter* OwnerChar = Cast<ACharacter>(OwnerActor))
	{
		if (const USkeletalMeshComponent* CharMesh = OwnerChar->GetMesh())
		{
			if (!ChestBoneName.IsNone() && CharMesh->DoesSocketExist(ChestBoneName))
			{
				return CharMesh->GetSocketLocation(ChestBoneName);
			}
		}
	}

	return OwnerActor->GetActorLocation() + FVector(0.0, 0.0, static_cast<double>(ChestHeightOffset));
}
