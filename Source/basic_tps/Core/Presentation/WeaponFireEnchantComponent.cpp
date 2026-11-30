#include "WeaponFireEnchantComponent.h"

#include "Algo/BinarySearch.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Equipment/EquipmentComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogWeaponFire, Log, All);

namespace WeaponFire
{
	struct FTriangleSoup
	{
		TArray<FVector3f> Positions;
		TArray<uint32> Indices;
	};

	// In cooked builds the CPU copy is freed after GPU upload unless the mesh has Allow CPU Access,
	// and the cached Data pointer is left dangling, so only GetAllowCPUAccess can be trusted there.
	bool CanReadPositions(const FPositionVertexBuffer& Buffer)
	{
		return Buffer.GetNumVertices() > 0
			&& (!FPlatformProperties::RequiresCookedData() || Buffer.GetAllowCPUAccess())
			&& Buffer.GetVertexData() != nullptr;
	}

	void CopyPositions(const FPositionVertexBuffer& Buffer, TArray<FVector3f>& Out)
	{
		Out.SetNumUninitialized(Buffer.GetNumVertices());
		for (uint32 i = 0; i < Buffer.GetNumVertices(); ++i)
		{
			Out[i] = Buffer.VertexPosition(i);
		}
	}

	bool ReadStaticMesh(const UStaticMesh* Mesh, int32 LODIndex, FTriangleSoup& Out)
	{
		const FStaticMeshRenderData* RenderData = Mesh ? Mesh->GetRenderData() : nullptr;
		if (!RenderData || RenderData->LODResources.Num() == 0) return false;
		// LODs below CurrentFirstLODIdx may be streamed out.
		const int32 LOD = FMath::Clamp(FMath::Max<int32>(LODIndex, RenderData->CurrentFirstLODIdx), 0, RenderData->LODResources.Num() - 1);
		const FStaticMeshLODResources& Resources = RenderData->LODResources[LOD];
		const FPositionVertexBuffer& Positions = Resources.VertexBuffers.PositionVertexBuffer;
		if (!CanReadPositions(Positions)) return false;
		if (FPlatformProperties::RequiresCookedData() && !Resources.IndexBuffer.GetAllowCPUAccess()) return false;
		const FIndexArrayView Indices = Resources.IndexBuffer.GetArrayView();
		if (Indices.Num() < 3) return false;
		CopyPositions(Positions, Out.Positions);
		Out.Indices.SetNumUninitialized(Indices.Num());
		for (int32 i = 0; i < Indices.Num(); ++i)
		{
			Out.Indices[i] = Indices[i];
		}
		return true;
	}

	bool ReadSkeletalMesh(const USkeletalMesh* Mesh, int32 LODIndex, FTriangleSoup& Out)
	{
		const FSkeletalMeshRenderData* RenderData = Mesh ? Mesh->GetResourceForRendering() : nullptr;
		if (!RenderData || RenderData->LODRenderData.Num() == 0) return false;
		const int32 LOD = FMath::Clamp(FMath::Max<int32>(LODIndex, RenderData->CurrentFirstLODIdx), 0, RenderData->LODRenderData.Num() - 1);
		const FSkeletalMeshLODRenderData& LODData = RenderData->LODRenderData[LOD];
		const FPositionVertexBuffer& Positions = LODData.StaticVertexBuffers.PositionVertexBuffer;
		if (!CanReadPositions(Positions) || !LODData.MultiSizeIndexContainer.IsIndexBufferValid()) return false;
		LODData.MultiSizeIndexContainer.GetIndexBuffer(Out.Indices);
		if (Out.Indices.Num() < 3) return false;
		// Bind pose positions are in component space, close enough for a rough outline.
		CopyPositions(Positions, Out.Positions);
		return true;
	}

	const UObject* GetMeshAsset(const UMeshComponent* Mesh)
	{
		if (const auto* Static = Cast<UStaticMeshComponent>(Mesh)) return Static->GetStaticMesh();
		if (const auto* Skeletal = Cast<USkeletalMeshComponent>(Mesh)) return Skeletal->GetSkeletalMeshAsset();
		return nullptr;
	}

	struct FCovariance
	{
		double M[3][3] = {};

		FVector Mul(const FVector& V) const
		{
			return FVector(
				M[0][0] * V.X + M[0][1] * V.Y + M[0][2] * V.Z,
				M[1][0] * V.X + M[1][1] * V.Y + M[1][2] * V.Z,
				M[2][0] * V.X + M[2][1] * V.Y + M[2][2] * V.Z);
		}
	};

	/** Dominant eigenvector, optionally restricted to the plane orthogonal to OrthoTo. */
	FVector PowerIterate(const FCovariance& C, FVector V, const FVector* OrthoTo)
	{
		for (int32 i = 0; i < 48; ++i)
		{
			if (OrthoTo) V -= (V | *OrthoTo) * *OrthoTo;
			FVector Next = C.Mul(V);
			if (!Next.Normalize(1e-12)) break;
			V = Next;
		}
		if (OrthoTo) V -= (V | *OrthoTo) * *OrthoTo;
		return V.GetSafeNormal();
	}

	FVector LeastAlignedAxis(const FVector& Dir)
	{
		const FVector Abs = Dir.GetAbs();
		if (Abs.X <= Abs.Y && Abs.X <= Abs.Z) return FVector::XAxisVector;
		return Abs.Y <= Abs.Z ? FVector::YAxisVector : FVector::ZAxisVector;
	}

	void BuildFromLine(const FVector& Start, const FVector& End, float Width, const FWeaponFireProfileSettings& S, FWeaponFireProfile& Out)
	{
		Out.Length = FVector::Dist(Start, End);
		Out.MainAxis = (End - Start).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		Out.Center = (Start + End) * 0.5;
		Out.SurfaceArea = 2.f * Out.Length * Width;
		const int32 Count = FMath::Clamp(S.PointsAlongLength, 1, S.MaxPoints);
		const float Size = FMath::Max(Out.Length / Count, 1.f);
		for (int32 i = 0; i < Count; ++i)
		{
			Out.Points.Add({ FMath::Lerp(Start, End, (i + 0.5) / Count), Size });
		}
	}
}

UWeaponFireEnchantComponent::UWeaponFireEnchantComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	FireSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/VFX/WeaponFire/NS_WeaponFire.NS_WeaponFire")));
}

int32 UWeaponFireEnchantComponent::GetItemAffixValue(const FItemInstance& Item, EItemAffixAttr Attr)
{
	int32 Sum = 0;
	for (const TPair<int32, int32>& Pair : Item.DynamicAttributes)
	{
		if (Pair.Key % 1000 == static_cast<int32>(Attr)) Sum += Pair.Value;
	}
	return Sum;
}

bool UWeaponFireEnchantComponent::BuildFireProfile(const UMeshComponent* Mesh, const FWeaponFireProfileSettings& S, FWeaponFireProfile& Out)
{
	using namespace WeaponFire;
	Out = FWeaponFireProfile();
	if (!Mesh || !GetMeshAsset(Mesh)) return false;

	// 1. 刃部区间（两个插槽都存在才启用）
	FVector BladeA = FVector::ZeroVector, BladeB = FVector::ZeroVector;
	bool bHasBlade = !S.BladeStartSocket.IsNone() && !S.BladeEndSocket.IsNone()
		&& Mesh->DoesSocketExist(S.BladeStartSocket) && Mesh->DoesSocketExist(S.BladeEndSocket);
	if (bHasBlade)
	{
		BladeA = Mesh->GetSocketTransform(S.BladeStartSocket, RTS_Component).GetLocation();
		BladeB = Mesh->GetSocketTransform(S.BladeEndSocket, RTS_Component).GetLocation();
		bHasBlade = FVector::DistSquared(BladeA, BladeB) > 1.0;
	}
	const double BladeLength = bHasBlade ? FVector::Dist(BladeA, BladeB) : 0.0;
	const FVector BladeDir = bHasBlade ? (BladeB - BladeA) / BladeLength : FVector::ZeroVector;
	auto InBlade = [&](const FVector& P)
	{
		if (!bHasBlade) return true;
		const double T = ((P - BladeA) | BladeDir) / BladeLength;
		return T >= -S.BladeExtension && T <= 1.0 + S.BladeExtension;
	};

	// 2. 按面积均匀采样表面（低模的长刃只有两端有顶点，直接用顶点会断开）
	FTriangleSoup Soup;
	bool bRead = false;
	if (const auto* Static = Cast<UStaticMeshComponent>(Mesh)) bRead = ReadStaticMesh(Static->GetStaticMesh(), S.LODIndex, Soup);
	else if (const auto* Skeletal = Cast<USkeletalMeshComponent>(Mesh)) bRead = ReadSkeletalMesh(Skeletal->GetSkeletalMeshAsset(), S.LODIndex, Soup);

	TArray<FVector> Samples;
	double Area = 0.0;
	if (bRead)
	{
		const int32 NumTris = Soup.Indices.Num() / 3;
		const uint32 NumVerts = Soup.Positions.Num();
		TArray<double> Cdf;
		Cdf.SetNumUninitialized(NumTris);
		double Total = 0.0;
		for (int32 t = 0; t < NumTris; ++t)
		{
			const uint32 I0 = Soup.Indices[t * 3], I1 = Soup.Indices[t * 3 + 1], I2 = Soup.Indices[t * 3 + 2];
			if (I0 < NumVerts && I1 < NumVerts && I2 < NumVerts)
			{
				const FVector A(Soup.Positions[I0]), B(Soup.Positions[I1]), C(Soup.Positions[I2]);
				Total += 0.5 * ((B - A) ^ (C - A)).Size();
			}
			Cdf[t] = Total;
		}
		if (Total > UE_KINDA_SMALL_NUMBER)
		{
			// Fixed seed: the same mesh always burns the same way.
			FRandomStream Rng(0x46495245);
			const int32 NumSamples = FMath::Max(S.SurfaceSamples, 64);
			Samples.Reserve(NumSamples);
			for (int32 i = 0; i < NumSamples; ++i)
			{
				const int32 Tri = FMath::Min(static_cast<int32>(Algo::LowerBound(Cdf, Rng.FRand() * Total)), NumTris - 1);
				const uint32 I0 = Soup.Indices[Tri * 3], I1 = Soup.Indices[Tri * 3 + 1], I2 = Soup.Indices[Tri * 3 + 2];
				if (I0 >= NumVerts || I1 >= NumVerts || I2 >= NumVerts) continue;
				const FVector A(Soup.Positions[I0]), B(Soup.Positions[I1]), C(Soup.Positions[I2]);
				float U = Rng.FRand(), V = Rng.FRand();
				if (U + V > 1.f) { U = 1.f - U; V = 1.f - V; }
				const FVector P = A + (B - A) * U + (C - A) * V;
				if (InBlade(P)) Samples.Add(P);
			}
			Area = Total * Samples.Num() / NumSamples;
		}
	}

	if (Samples.Num() < 16)
	{
		// 网格数据不可读：退化为刃部连线或包围盒长轴
		const FBox Box = Mesh->CalcBounds(FTransform::Identity).GetBox();
		FVector Extent = Box.GetExtent();
		TArray<double> Sorted = { Extent.X, Extent.Y, Extent.Z };
		Sorted.Sort();
		const float Width = 2.0 * Sorted[1];
		if (bHasBlade)
		{
			BuildFromLine(BladeA - BladeDir * BladeLength * S.BladeExtension, BladeB + BladeDir * BladeLength * S.BladeExtension, Width, S, Out);
		}
		else
		{
			const int32 Axis = (Extent.X >= Extent.Y && Extent.X >= Extent.Z) ? 0 : (Extent.Y >= Extent.Z ? 1 : 2);
			FVector Dir = FVector::ZeroVector;
			Dir[Axis] = Extent[Axis];
			BuildFromLine(Box.GetCenter() - Dir, Box.GetCenter() + Dir, Width, S, Out);
		}
		return Out.Points.Num() > 0;
	}

	// 3. 主成分：长轴（有刃部插槽时就用刃部方向）+ 宽度方向
	FVector Mean = FVector::ZeroVector;
	for (const FVector& P : Samples) Mean += P;
	Mean /= Samples.Num();
	WeaponFire::FCovariance Cov;
	for (const FVector& P : Samples)
	{
		const FVector D = P - Mean;
		for (int32 r = 0; r < 3; ++r)
			for (int32 c = 0; c < 3; ++c)
				Cov.M[r][c] += D[r] * D[c];
	}
	const FVector SampleExtent = FBox(Samples).GetExtent();
	FVector LongestAxis = FVector::ZeroVector;
	LongestAxis[(SampleExtent.X >= SampleExtent.Y && SampleExtent.X >= SampleExtent.Z) ? 0 : (SampleExtent.Y >= SampleExtent.Z ? 1 : 2)] = 1.0;
	FVector Axis1 = bHasBlade ? BladeDir : PowerIterate(Cov, LongestAxis, nullptr);
	if (Axis1.IsNearlyZero()) Axis1 = LongestAxis;
	FVector Axis2 = PowerIterate(Cov, LeastAlignedAxis(Axis1), &Axis1);
	if (Axis2.IsNearlyZero()) Axis2 = (Axis1 ^ LeastAlignedAxis(Axis1)).GetSafeNormal();

	// 4. 投影到 长轴 × 宽度 平面做占格：每个被表面占到的格子放一团火 → 点阵就是武器的侧面剪影
	TArray<FVector2D> UV;
	UV.SetNumUninitialized(Samples.Num());
	FVector2D Min(DBL_MAX), Max(-DBL_MAX);
	for (int32 i = 0; i < Samples.Num(); ++i)
	{
		const FVector D = Samples[i] - Mean;
		UV[i] = FVector2D(D | Axis1, D | Axis2);
		Min = FVector2D::Min(Min, UV[i]);
		Max = FVector2D::Max(Max, UV[i]);
	}
	Out.Length = Max.X - Min.X;
	Out.Center = Mean;
	Out.MainAxis = Axis1;
	Out.SurfaceArea = Area;
	Out.bFromGeometry = true;

	struct FCell { FVector Sum = FVector::ZeroVector; int32 Count = 0; };
	double CellSize = FMath::Max(Out.Length / FMath::Max(S.PointsAlongLength, 1), 0.5);
	for (int32 Attempt = 0; Attempt < 16; ++Attempt)
	{
		TMap<FIntPoint, FCell> Cells;
		for (int32 i = 0; i < Samples.Num(); ++i)
		{
			const FIntPoint Key(FMath::FloorToInt((UV[i].X - Min.X) / CellSize), FMath::FloorToInt((UV[i].Y - Min.Y) / CellSize));
			FCell& Cell = Cells.FindOrAdd(Key);
			Cell.Sum += Samples[i];
			++Cell.Count;
		}
		// Drop sliver cells that the surface barely touches so the outline doesn't get noisy dots.
		const double MinCount = FMath::Max(2.0, 0.2 * Samples.Num() / Cells.Num());
		Out.Points.Reset();
		for (const TPair<FIntPoint, FCell>& Pair : Cells)
		{
			if (Pair.Value.Count >= MinCount) Out.Points.Add({ Pair.Value.Sum / Pair.Value.Count, static_cast<float>(CellSize) });
		}
		if (Out.Points.IsEmpty())
		{
			for (const TPair<FIntPoint, FCell>& Pair : Cells) Out.Points.Add({ Pair.Value.Sum / Pair.Value.Count, static_cast<float>(CellSize) });
		}
		if (Out.Points.Num() <= S.MaxPoints) break;
		CellSize *= 1.2;
	}
	Out.Points.Sort([&](const FWeaponFirePoint& A, const FWeaponFirePoint& B) { return ((A.Location - Mean) | Axis1) < ((B.Location - Mean) | Axis1); });
	if (Out.Points.Num() > S.MaxPoints)
	{
		TArray<FWeaponFirePoint> Kept;
		for (int32 i = 0; i < S.MaxPoints; ++i) Kept.Add(Out.Points[i * Out.Points.Num() / S.MaxPoints]);
		Out.Points = MoveTemp(Kept);
	}
	return Out.Points.Num() > 0;
}

void UWeaponFireEnchantComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	FlickerSeed = FMath::FRandRange(0.f, 100.f);
	if (bSyncWithEquipment)
	{
		TryBindEquipment();
		if (!BoundEquipment.IsValid())
		{
			// Equip() spawns the weapon before attaching it to the hero, so the wielder isn't known yet.
			GetWorld()->GetTimerManager().SetTimer(BindTimer, this, &UWeaponFireEnchantComponent::TryBindEquipment, 0.25f, true);
		}
	}
	RefreshFire();
}

void UWeaponFireEnchantComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(BindTimer);
	if (UEquipmentComponent* Equipment = BoundEquipment.Get())
	{
		Equipment->OnEquipmentChanged.RemoveDynamic(this, &UWeaponFireEnchantComponent::HandleEquipmentChanged);
	}
	BoundEquipment.Reset();
	DestroyFx();
	CurrentIntensity = 0.f;
	Super::EndPlay(EndPlayReason);
}

void UWeaponFireEnchantComponent::TryBindEquipment()
{
	if (BoundEquipment.IsValid())
	{
		GetWorld()->GetTimerManager().ClearTimer(BindTimer);
		return;
	}
	APawn* Wielder = nullptr;
	for (AActor* Actor = GetOwner(); Actor && !Wielder; Actor = Actor->GetAttachParentActor())
	{
		Wielder = Cast<APawn>(Actor);
	}
	if (!Wielder) Wielder = Cast<APawn>(GetOwner()->GetOwner());
	if (!Wielder) Wielder = GetOwner()->GetInstigator();
	if (!Wielder) return;

	// 装备栏挂在玩家控制器上（ItemSystemUI 创建），兜底也查一下角色自身
	UEquipmentComponent* Equipment = nullptr;
	if (const AController* Controller = Wielder->GetController()) Equipment = Controller->FindComponentByClass<UEquipmentComponent>();
	if (!Equipment) Equipment = Wielder->FindComponentByClass<UEquipmentComponent>();
	if (!Equipment)
	{
		// AI 持有者没有装备栏，不再轮询；玩家的装备栏可能稍后才创建
		if (Wielder->GetController() && !Wielder->IsPlayerControlled()) GetWorld()->GetTimerManager().ClearTimer(BindTimer);
		return;
	}
	BoundEquipment = Equipment;
	Equipment->OnEquipmentChanged.AddUniqueDynamic(this, &UWeaponFireEnchantComponent::HandleEquipmentChanged);
	GetWorld()->GetTimerManager().ClearTimer(BindTimer);
	RefreshFire();
}

void UWeaponFireEnchantComponent::HandleEquipmentChanged()
{
	RefreshFire();
}

float UWeaponFireEnchantComponent::ComputeTargetIntensity() const
{
	if (bForceFire) return ForcedIntensity;
	const UEquipmentComponent* Equipment = BoundEquipment.Get();
	if (!bSyncWithEquipment || !Equipment) return 0.f;
	const int32 Value = GetItemAffixValue(Equipment->GetItem(EquipSlot), TrackedAffix);
	if (Value <= 0) return 0.f;
	return FMath::Lerp(MinIntensity, 1.f, FMath::Clamp(Value / AffixValueForFullIntensity, 0.f, 1.f));
}

void UWeaponFireEnchantComponent::RefreshFire()
{
	if (!HasBegunPlay() || GetNetMode() == NM_DedicatedServer) return;
	ApplyIntensity(ComputeTargetIntensity());
}

void UWeaponFireEnchantComponent::RebuildFire()
{
	DestroyFx();
	RefreshFire();
}

void UWeaponFireEnchantComponent::SetForcedFire(bool bEnable, float Intensity)
{
	bForceFire = bEnable;
	ForcedIntensity = FMath::Clamp(Intensity, 0.f, 1.f);
	RefreshFire();
}

void UWeaponFireEnchantComponent::ApplyIntensity(float Intensity)
{
	UMeshComponent* Mesh = Intensity > 0.f ? FindTargetMesh() : nullptr;
	if (!Mesh)
	{
		DestroyFx();
		CurrentIntensity = 0.f;
		return;
	}
	CurrentIntensity = Intensity;
	if (ActiveMesh.Get() != Mesh || ActiveMeshAsset.Get() != WeaponFire::GetMeshAsset(Mesh))
	{
		DestroyFx();
		SpawnFx(Mesh);
	}
	UpdateFxParams();
}

UMeshComponent* UWeaponFireEnchantComponent::FindTargetMesh() const
{
	TInlineComponentArray<UMeshComponent*> Meshes(GetOwner());
	UMeshComponent* Best = nullptr;
	double BestScore = -1.0;
	for (UMeshComponent* Mesh : Meshes)
	{
		if (!TargetMeshName.IsNone())
		{
			if (Mesh->GetFName() == TargetMeshName) return WeaponFire::GetMeshAsset(Mesh) ? Mesh : nullptr;
			continue;
		}
		if (!WeaponFire::GetMeshAsset(Mesh)) continue;
		// BP_WeaponBase 同时有 StaticWeaponMesh 和 WeaponMesh，子类只给其中一个配资源；都有时优先可见、再看大小
		const bool bVisible = Mesh->IsVisible() && !Mesh->bHiddenInGame;
		const double Score = (bVisible ? 1e7 : 0.0) + Mesh->Bounds.SphereRadius;
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = Mesh;
		}
	}
	return Best;
}

FWeaponFireProfileSettings UWeaponFireEnchantComponent::ResolveProfileSettings() const
{
	FWeaponFireProfileSettings Settings = ProfileSettings;
	// BP_WeaponBase 的刀光检测已经配了 BladeStartSocket / BladeEndSocket 变量，直接复用
	auto ReadOwnerName = [this](const TCHAR* PropertyName)
	{
		const FNameProperty* Property = FindFProperty<FNameProperty>(GetOwner()->GetClass(), PropertyName);
		return Property ? Property->GetPropertyValue_InContainer(GetOwner()) : FName();
	};
	if (Settings.BladeStartSocket.IsNone()) Settings.BladeStartSocket = ReadOwnerName(TEXT("BladeStartSocket"));
	if (Settings.BladeEndSocket.IsNone()) Settings.BladeEndSocket = ReadOwnerName(TEXT("BladeEndSocket"));
	return Settings;
}

void UWeaponFireEnchantComponent::SpawnFx(UMeshComponent* Mesh)
{
	ActiveMesh = Mesh;
	ActiveMeshAsset = WeaponFire::GetMeshAsset(Mesh);
	BuildFireProfile(Mesh, ResolveProfileSettings(), Profile);
	const float MeshScale = Mesh->GetComponentScale().GetAbsMax();

	if (Mode == EWeaponFireFxMode::SurfaceSampling)
	{
		if (UNiagaraSystem* System = SurfaceFireSystem.LoadSynchronous())
		{
			if (UNiagaraComponent* Fx = UNiagaraFunctionLibrary::SpawnSystemAttached(System, Mesh, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator,
				EAttachLocation::KeepRelativeOffset, false, false, ENCPoolMethod::None, false))
			{
				const bool bSkeletal = Mesh->IsA<USkeletalMeshComponent>();
				if (bSkeletal) UNiagaraFunctionLibrary::OverrideSystemUserVariableSkeletalMeshComponent(Fx, SkeletalMeshParam.ToString(), Cast<USkeletalMeshComponent>(Mesh));
				else UNiagaraFunctionLibrary::OverrideSystemUserVariableStaticMeshComponent(Fx, StaticMeshParam.ToString(), Cast<UStaticMeshComponent>(Mesh));
				Fx->SetVariableBool(TEXT("IsSkeletalMesh"), bSkeletal);
				FxComponents.Add(Fx);
				FxBaseScale.Add(1.f);
			}
		}
		else
		{
			UE_LOG(LogWeaponFire, Warning, TEXT("%s: SurfaceSampling mode needs SurfaceFireSystem"), *GetOwner()->GetName());
		}
	}
	else if (UNiagaraSystem* System = FireSystem.LoadSynchronous())
	{
		for (const FWeaponFirePoint& Point : Profile.Points)
		{
			UNiagaraComponent* Fx = UNiagaraFunctionLibrary::SpawnSystemAttached(System, Mesh, NAME_None, Point.Location, FRotator::ZeroRotator,
				EAttachLocation::KeepRelativeOffset, false, false, ENCPoolMethod::None, false);
			if (!Fx) continue;
			if (bFireUpright)
			{
				Fx->SetUsingAbsoluteRotation(true);
				Fx->SetWorldRotation(FRotator::ZeroRotator);
			}
			Fx->SetUsingAbsoluteScale(true);
			FxComponents.Add(Fx);
			FxBaseScale.Add(Point.Size * MeshScale * FireSizeScale / FireSystemReferenceSize);
		}
	}
	else
	{
		UE_LOG(LogWeaponFire, Warning, TEXT("%s: FireSystem is not set or failed to load"), *GetOwner()->GetName());
	}

	if (bAddLight)
	{
		Light = NewObject<UPointLightComponent>(GetOwner(), NAME_None, RF_Transient);
		Light->SetupAttachment(Mesh);
		Light->SetRelativeLocation(Profile.Center);
		Light->SetCastShadows(false);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetLightColor(FireColor);
		Light->SetAttenuationRadius(FMath::Max(250.f, Profile.Length * MeshScale * 3.f));
		Light->RegisterComponent();
		SetComponentTickEnabled(LightFlicker > 0.f);
	}

	if (OverlayMaterial)
	{
		PreviousOverlay = Mesh->GetOverlayMaterial();
		OverlayInstance = UMaterialInstanceDynamic::Create(OverlayMaterial, this);
		Mesh->SetOverlayMaterial(OverlayInstance);
	}
}

void UWeaponFireEnchantComponent::UpdateFxParams()
{
	const float SizeFactor = FMath::Lerp(0.6f, 1.f, CurrentIntensity);
	const UMeshComponent* Mesh = ActiveMesh.Get();
	const float MeshScale = Mesh ? Mesh->GetComponentScale().GetAbsMax() : 1.f;
	const float AreaSquareMeters = Profile.SurfaceArea * MeshScale * MeshScale / 10000.f;
	for (int32 i = 0; i < FxComponents.Num(); ++i)
	{
		UNiagaraComponent* Fx = FxComponents[i];
		if (!Fx) continue;
		Fx->SetVariableFloat(TEXT("Intensity"), CurrentIntensity);
		Fx->SetVariableLinearColor(TEXT("FireColor"), FireColor);
		if (Mode == EWeaponFireFxMode::SurfaceSampling)
		{
			Fx->SetVariableFloat(TEXT("SpawnRate"), SurfaceSpawnRatePerSquareMeter * AreaSquareMeters * CurrentIntensity);
		}
		else
		{
			// Component scale only shrinks spawn shapes and velocities; sprite size has to come from User.FireScale.
			const float Scale = FxBaseScale[i] * SizeFactor;
			Fx->SetWorldScale3D(FVector(Scale));
			Fx->SetVariableFloat(TEXT("FireScale"), Scale);
		}
		if (!Fx->IsActive()) Fx->Activate(true);
	}
	if (Light) Light->SetIntensity(LightIntensity * CurrentIntensity);
	if (OverlayInstance)
	{
		OverlayInstance->SetScalarParameterValue(TEXT("Intensity"), CurrentIntensity);
		OverlayInstance->SetVectorParameterValue(TEXT("FireColor"), FireColor);
	}
}

void UWeaponFireEnchantComponent::DestroyFx()
{
	for (UNiagaraComponent* Fx : FxComponents)
	{
		if (Fx) Fx->DestroyComponent();
	}
	FxComponents.Reset();
	FxBaseScale.Reset();
	if (Light)
	{
		Light->DestroyComponent();
		Light = nullptr;
	}
	SetComponentTickEnabled(false);
	if (OverlayInstance)
	{
		// Leave it alone if another system replaced the overlay after us.
		UMeshComponent* Mesh = ActiveMesh.Get();
		if (Mesh && Mesh->GetOverlayMaterial() == OverlayInstance) Mesh->SetOverlayMaterial(PreviousOverlay.Get());
		OverlayInstance = nullptr;
	}
	PreviousOverlay.Reset();
	ActiveMesh.Reset();
	ActiveMeshAsset.Reset();
	Profile = FWeaponFireProfile();
}

void UWeaponFireEnchantComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Light)
	{
		SetComponentTickEnabled(false);
		return;
	}
	const float Noise = FMath::PerlinNoise1D(GetWorld()->GetTimeSeconds() * LightFlickerSpeed + FlickerSeed);
	Light->SetIntensity(LightIntensity * CurrentIntensity * FMath::Max(0.f, 1.f + LightFlicker * Noise));
}
