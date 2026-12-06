// Fill out your copyright notice in the Description page of Project Settings.

#include "BuffEffect_Base.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"

namespace BodyBubble
{
	/** 拟合用的骨骼与每个骨骼自身的半径（骨骼点在关节中心，身体表面比它再往外一点） */
	struct FBoneProbe
	{
		const TCHAR* Name;
		float Radius;
	};

	static const FBoneProbe Probes[] = {
		{ TEXT("head"), 16.0f },
		{ TEXT("neck_01"), 10.0f },
		{ TEXT("spine_03"), 20.0f },
		{ TEXT("spine_01"), 18.0f },
		{ TEXT("pelvis"), 18.0f },
		{ TEXT("clavicle_l"), 8.0f },
		{ TEXT("clavicle_r"), 8.0f },
		{ TEXT("upperarm_l"), 8.0f },
		{ TEXT("upperarm_r"), 8.0f },
		{ TEXT("lowerarm_l"), 6.0f },
		{ TEXT("lowerarm_r"), 6.0f },
		{ TEXT("hand_l"), 8.0f },
		{ TEXT("hand_r"), 8.0f },
		{ TEXT("calf_l"), 7.0f },
		{ TEXT("calf_r"), 7.0f },
		{ TEXT("foot_l"), 8.0f },
		{ TEXT("foot_r"), 8.0f },
		{ TEXT("ball_l"), 5.0f },
		{ TEXT("ball_r"), 5.0f },
	};

	float ProbeRadius(const FName& Bone)
	{
		for (const FBoneProbe& P : Probes)
		{
			if (Bone == FName(P.Name)) return P.Radius;
		}
		return 8.0f;
	}
}

ABuffEffect_Base::ABuffEffect_Base()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	// 在角色动画和移动都更新完之后再摆球，避免落后一帧
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void ABuffEffect_Base::BeginPlay()
{
	// 蓝图 BeginPlay（按插槽挂到骨骼）在 Super 里执行；随身护盾球在它之后改成按身体拟合
	Super::BeginPlay();

	if (bBodyBubble)
	{
		SetupBodyBubble();
	}
}

void ABuffEffect_Base::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bBubbleActive)
	{
		// 防止蓝图之后又把它挂回骨骼
		if (USceneComponent* Root = GetRootComponent(); Root && Root->GetAttachParent())
		{
			Root->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		}
		UpdateBodyBubble(DeltaSeconds, false);
	}
}

void ABuffEffect_Base::SetupBodyBubble()
{
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* BodyMesh = OwnerCharacter ? OwnerCharacter->GetMesh() : nullptr;
	if (!OwnerCharacter || !BodyMesh)
	{
		return;
	}
	BubbleOwner = OwnerCharacter;
	BubbleBodyMesh = BodyMesh;

	USceneComponent* Root = GetRootComponent();
	if (!Root)
	{
		return;
	}

	// 不跟骨骼插槽走。蓝图可能把整个 Actor 挂到了插槽上，也可能只把某个子组件（如 Niagara、球体）挂了过去：
	// 根节点脱离挂点，所有挂在本 Actor 之外的组件收回到根节点下，由本 Actor 每帧自己摆位置。
	Root->SetMobility(EComponentMobility::Movable);
	if (Root->GetAttachParent())
	{
		Root->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	}
	TArray<USceneComponent*> SceneComps;
	GetComponents<USceneComponent>(SceneComps);
	for (USceneComponent* Comp : SceneComps)
	{
		if (!Comp || Comp == Root)
		{
			continue;
		}
		const USceneComponent* Parent = Comp->GetAttachParent();
		if (!Parent || Parent->GetOwner() != this)
		{
			Comp->SetMobility(EComponentMobility::Movable);
			Comp->AttachToComponent(Root, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		}
	}
	SetActorTickEnabled(true);
	SetTickGroup(TG_PostUpdateWork);

	BubbleBones.Reset();
	for (const BodyBubble::FBoneProbe& Probe : BodyBubble::Probes)
	{
		const FName Bone(Probe.Name);
		if (BodyMesh->GetBoneIndex(Bone) != INDEX_NONE)
		{
			BubbleBones.Add(Bone);
		}
	}

	// 记下蓝图里各个静态网格（球体）的原始摆放；以最大的那个为准居中、缩放
	BubbleMeshes.Reset();
	float LargestVolume = -1.0f;
	TArray<UStaticMeshComponent*> MeshComps;
	GetComponents<UStaticMeshComponent>(MeshComps);
	for (UStaticMeshComponent* Comp : MeshComps)
	{
		if (!Comp || !Comp->GetStaticMesh())
		{
			continue;
		}
		// 球体直接挂到根节点下、去掉原来的偏移和旋转，只保留它在世界里的缩放比例；位置和大小之后由拟合结果决定
		const FVector WorldScale = Comp->GetComponentScale();
		const FVector RootScale = Root->GetComponentScale().ComponentMax(FVector(KINDA_SMALL_NUMBER));
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->AttachToComponent(Root, FAttachmentTransformRules::SnapToTargetIncludingScale);
		FBubbleMesh& Entry = BubbleMeshes.AddDefaulted_GetRef();
		Entry.Comp = Comp;
		Entry.BaseLocation = FVector::ZeroVector;
		Entry.BaseScale = WorldScale / RootScale;

		const FBoxSphereBounds MeshBounds = Comp->GetStaticMesh()->GetBounds();
		const FVector Extent = MeshBounds.BoxExtent * Entry.BaseScale.GetAbs();
		const float Volume = Extent.X * Extent.Y * Extent.Z;
		if (Volume > LargestVolume)
		{
			LargestVolume = Volume;
			BubbleMeshExtent = Extent.ComponentMax(FVector(1.0f));
			BubbleMeshCenter = Entry.BaseLocation + MeshBounds.Origin * Entry.BaseScale;
		}
	}

	bBubbleActive = true;
	BubbleAge = 0.0f;
	UpdateBodyBubble(0.0f, true);
}

bool ABuffEffect_Base::FitBody(FVector& OutCenter, float& OutRadiusXY, float& OutRadiusZ) const
{
	const USkeletalMeshComponent* BodyMesh = BubbleBodyMesh.Get();
	if (!BodyMesh || BubbleBones.Num() < 3)
	{
		return false;
	}

	// 1. 骨骼点（含各自半径）的包围盒，中心作为身体中心
	TArray<FVector, TInlineAllocator<24>> Points;
	TArray<float, TInlineAllocator<24>> Radii;
	FBox Box(ForceInit);
	for (const FName& Bone : BubbleBones)
	{
		const FVector P = BodyMesh->GetBoneLocation(Bone, EBoneSpaces::WorldSpace);
		const float R = BodyBubble::ProbeRadius(Bone);
		Points.Add(P);
		Radii.Add(R);
		Box += FBox(P - FVector(R), P + FVector(R));
	}
	if (!Box.IsValid)
	{
		return false;
	}
	OutCenter = Box.GetCenter();

	// 2. 竖直半径 = 包围盒半高；水平半径 = 让每个点都落在椭球内所需的最小值
	const float HalfZ = Box.GetExtent().Z + BubblePadding;
	OutRadiusZ = HalfZ;
	float NeedXY = 0.0f;
	for (int32 i = 0; i < Points.Num(); ++i)
	{
		const FVector D = Points[i] - OutCenter;
		const float DZ = FMath::Abs(D.Z) + Radii[i] * 0.5f;
		const float DXY = FVector2D(D.X, D.Y).Size() + Radii[i];
		const float T = FMath::Clamp(DZ / HalfZ, 0.0f, 0.97f);
		NeedXY = FMath::Max(NeedXY, DXY / FMath::Sqrt(1.0f - T * T));
	}
	OutRadiusXY = NeedXY + BubblePadding * 0.5f;
	return true;
}

void ABuffEffect_Base::UpdateBodyBubble(float DeltaSeconds, bool bSnap)
{
	ACharacter* OwnerCharacter = BubbleOwner.Get();
	if (!OwnerCharacter)
	{
		bBubbleActive = false;
		return;
	}

	const FVector Anchor = OwnerCharacter->GetActorLocation();
	FVector Center = Anchor;
	float RadiusXY = MinHorizontalRadius;
	float RadiusZ = MinVerticalRadius;
	if (!FitBody(Center, RadiusXY, RadiusZ))
	{
		// 没有骨骼可用：按胶囊体罩住
		if (const UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent())
		{
			RadiusXY = Capsule->GetScaledCapsuleRadius() + BubblePadding * 2.0f;
			RadiusZ = Capsule->GetScaledCapsuleHalfHeight() + BubblePadding;
		}
	}
	RadiusXY = FMath::Clamp(RadiusXY, MinHorizontalRadius, FMath::Max(MinHorizontalRadius, MaxHorizontalRadius));
	RadiusZ = FMath::Clamp(RadiusZ, MinVerticalRadius, FMath::Max(MinVerticalRadius, MaxVerticalRadius));
	RadiusXY = FMath::Max(RadiusXY, RadiusZ * MinWidthToHeight);

	// 位置：平滑的是“相对胶囊体的偏移”，所以跑动时球不拖尾，只有姿势变化才柔和过渡
	const FVector TargetOffset = Center - Anchor;
	auto Approach = [DeltaSeconds](float Current, float Target, float UpSpeed, float DownSpeed)
	{
		const float Speed = Target > Current ? UpSpeed : DownSpeed;
		return FMath::Lerp(Current, Target, 1.0f - FMath::Exp(-Speed * DeltaSeconds));
	};
	if (bSnap)
	{
		SmoothedOffset = TargetOffset;
		SmoothedRadiusXY = RadiusXY;
		SmoothedRadiusZ = RadiusZ;
	}
	else
	{
		SmoothedOffset = FMath::Lerp(SmoothedOffset, TargetOffset, 1.0f - FMath::Exp(-CenterFollowSpeed * DeltaSeconds));
		SmoothedRadiusXY = Approach(SmoothedRadiusXY, RadiusXY, GrowSpeed, ShrinkSpeed);
		SmoothedRadiusZ = Approach(SmoothedRadiusZ, RadiusZ, GrowSpeed, ShrinkSpeed);
	}

	// 出现：从 0.6 倍弹到 1 倍
	BubbleAge += DeltaSeconds;
	float Appear = 1.0f;
	if (AppearDuration > KINDA_SMALL_NUMBER)
	{
		const float A = FMath::Clamp(BubbleAge / AppearDuration, 0.0f, 1.0f);
		const float C = 1.70158f;
		const float U = A - 1.0f;
		Appear = FMath::Lerp(0.6f, 1.0f, 1.0f + (C + 1.0f) * U * U * U + C * U * U);
	}

	// 只跟角色朝向（Yaw），不跟脊柱弯曲，球不会歪
	const FRotator Facing(0.0f, OwnerCharacter->GetActorRotation().Yaw, 0.0f);
	SetActorLocationAndRotation(Anchor + SmoothedOffset, Facing);

	const FVector Factor(
		SmoothedRadiusXY * Appear / BubbleMeshExtent.X,
		SmoothedRadiusXY * Appear / BubbleMeshExtent.Y,
		SmoothedRadiusZ * Appear / BubbleMeshExtent.Z);
	for (const FBubbleMesh& Entry : BubbleMeshes)
	{
		if (UStaticMeshComponent* Comp = Entry.Comp.Get())
		{
			Comp->SetRelativeLocation((Entry.BaseLocation - BubbleMeshCenter) * Factor);
			Comp->SetRelativeScale3D(Entry.BaseScale * Factor);
		}
	}
}
