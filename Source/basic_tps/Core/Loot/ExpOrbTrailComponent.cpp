#include "basic_tps/Core/Loot/ExpOrbTrailComponent.h"

#include "DynamicMeshBuilder.h"
#include "Engine/World.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "PrimitiveSceneProxy.h"
#include "RenderingThread.h"
#include "SceneManagement.h"

namespace
{
	struct FExpOrbTrailRenderData
	{
		TArray<FVector3f> Positions;
		TArray<float> NormalizedAges; // 0 = head (newest), 1 = tail (oldest)
		FLinearColor Color = FLinearColor::White;
		float BaseWidth = 16.0f;
		float Intensity = 1.0f;
	};

	class FExpOrbTrailSceneProxy final : public FPrimitiveSceneProxy
	{
	public:
		explicit FExpOrbTrailSceneProxy(const UExpOrbTrailComponent* InComponent)
			: FPrimitiveSceneProxy(InComponent)
			, Material(InComponent->GetMaterial(0))
			, MaterialRelevance(Material ? Material->GetRelevance_Concurrent(GetScene().GetShaderPlatform()) : FMaterialRelevance())
		{
			bWillEverBeLit = false;
		}

		SIZE_T GetTypeHash() const override
		{
			static size_t UniquePointer;
			return reinterpret_cast<size_t>(&UniquePointer);
		}

		void UpdateRenderData_RenderThread(FExpOrbTrailRenderData&& InData)
		{
			RenderData = MoveTemp(InData);
		}

		void SetMaterial_RenderThread(UMaterialInterface* InMaterial)
		{
			Material = InMaterial;
			MaterialRelevance = Material ? Material->GetRelevance_Concurrent(GetScene().GetShaderPlatform()) : FMaterialRelevance();
		}

		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& ViewFamily,
			uint32 VisibilityMap, FMeshElementCollector& Collector) const override
		{
			const int32 NumPts = RenderData.Positions.Num();
			if (NumPts < 2 || RenderData.Intensity <= KINDA_SMALL_NUMBER)
			{
				return;
			}

			UMaterialInterface* MatToUse = Material ? Material : UMaterial::GetDefaultMaterial(MD_Surface);
			FMaterialRenderProxy* MaterialProxy = MatToUse->GetRenderProxy();
			if (!MaterialProxy)
			{
				return;
			}

			const float HeadHalfWidth = RenderData.BaseWidth * 0.5f * FMath::Lerp(0.45f, 1.25f, FMath::Clamp(RenderData.Intensity, 0.0f, 1.5f));
			const float AlphaScale = FMath::Clamp(RenderData.Intensity, 0.0f, 1.5f);

			for (int32 ViewIndex = 0; ViewIndex < Views.Num(); ++ViewIndex)
			{
				if ((VisibilityMap & (1 << ViewIndex)) == 0)
				{
					continue;
				}

				const FSceneView* View = Views[ViewIndex];
				const FVector3f CameraPos = static_cast<FVector3f>(View->ViewMatrices.GetViewOrigin());

				FDynamicMeshBuilder MeshBuilder(View->GetFeatureLevel());

				for (int32 i = 0; i < NumPts; ++i)
				{
					const FVector3f& Pos = RenderData.Positions[i];
					FVector3f Tangent;
					if (i == 0)
					{
						Tangent = RenderData.Positions[0] - RenderData.Positions[1];
					}
					else if (i == NumPts - 1)
					{
						Tangent = RenderData.Positions[i - 1] - RenderData.Positions[i];
					}
					else
					{
						Tangent = RenderData.Positions[i - 1] - RenderData.Positions[i + 1];
					}
					if (!Tangent.Normalize(1e-4f))
					{
						Tangent = FVector3f::ForwardVector;
					}

					FVector3f ToCam = CameraPos - Pos;
					if (!ToCam.Normalize(1e-4f))
					{
						ToCam = FVector3f::UpVector;
					}

					FVector3f Side = FVector3f::CrossProduct(Tangent, ToCam);
					if (!Side.Normalize(1e-4f))
					{
						Side = FVector3f::RightVector;
					}

					const float Age = FMath::Clamp(RenderData.NormalizedAges[i], 0.0f, 1.0f);
					const float Taper = FMath::Pow(1.0f - Age, 1.35f);
					// 头部略收尖贴合球体，尾部丝滑收细至 0
					const float HeadPinch = (i == 0) ? 0.82f : 1.0f;
					const float HalfW = HeadHalfWidth * Taper * HeadPinch;

					const float FadeAlpha = FMath::Clamp(FMath::Pow(1.0f - Age, 1.5f) * AlphaScale, 0.0f, 1.0f);
					FLinearColor LinearCol = RenderData.Color;
					LinearCol.A = FadeAlpha;
					const FColor VertColor = LinearCol.ToFColor(true);

					FDynamicMeshVertex V0;
					V0.Position = Pos - Side * HalfW;
					V0.TextureCoordinate[0] = FVector2f(Age, 0.0f);
					V0.Color = VertColor;
					V0.SetTangents(Tangent, Side, ToCam);

					FDynamicMeshVertex V1;
					V1.Position = Pos + Side * HalfW;
					V1.TextureCoordinate[0] = FVector2f(Age, 1.0f);
					V1.Color = VertColor;
					V1.SetTangents(Tangent, Side, ToCam);

					MeshBuilder.AddVertex(V0);
					MeshBuilder.AddVertex(V1);
				}

				for (int32 i = 0; i < NumPts - 1; ++i)
				{
					const int32 Base = i * 2;
					MeshBuilder.AddTriangle(Base, Base + 1, Base + 2);
					MeshBuilder.AddTriangle(Base + 1, Base + 3, Base + 2);
				}

				// 顶点已位于世界空间，传入 Identity 避免重复变换
				MeshBuilder.GetMesh(FMatrix::Identity, MaterialProxy, SDPG_World, false, false, ViewIndex, Collector);
			}
		}

		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance Result;
			Result.bDrawRelevance = IsShown(View);
			Result.bShadowRelevance = false;
			Result.bDynamicRelevance = true;
			Result.bRenderInMainPass = ShouldRenderInMainPass();
			Result.bUsesLightingChannels = false;
			Result.bRenderCustomDepth = false;
			MaterialRelevance.SetPrimitiveViewRelevance(Result);
			return Result;
		}

		virtual uint32 GetMemoryFootprint() const override
		{
			return sizeof(*this) + GetAllocatedSize();
		}

	private:
		UMaterialInterface* Material = nullptr;
		FMaterialRelevance MaterialRelevance;
		FExpOrbTrailRenderData RenderData;
	};
}

UExpOrbTrailComponent::UExpOrbTrailComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SetCastShadow(false);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	bUseAttachParentBound = false;
}

void UExpOrbTrailComponent::BeginPlay()
{
	Super::BeginPlay();
	ResetTrail(GetComponentLocation());
}

void UExpOrbTrailComponent::ResetTrail(const FVector& InitialLocation)
{
	Samples.Reset();
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	Samples.Add({ InitialLocation, Now });
	CachedWorldBounds = FBox(InitialLocation - FVector(60.0f), InitialLocation + FVector(60.0f));
	UpdateBounds();
	PushRenderDataToProxy();
}

void UExpOrbTrailComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	const FVector CurrentLoc = GetComponentLocation();

	if (bEmitSamples)
	{
		if (Samples.Num() == 0)
		{
			Samples.Insert({ CurrentLoc, Now }, 0);
		}
		else
		{
			// 始终让索引 0 紧贴球体当前坐标，超过最小步长再固化一个历史锚点
			Samples[0].Position = CurrentLoc;
			Samples[0].Timestamp = Now;

			if (Samples.Num() == 1 || FVector::DistSquared(CurrentLoc, Samples[1].Position) >= FMath::Square(MinVertexDistance))
			{
				Samples.Insert({ CurrentLoc, Now }, 1);
				if (Samples.Num() > MaxSamples)
				{
					Samples.SetNum(MaxSamples);
				}
			}
		}
	}

	// 裁剪超出生命期的尾节点（保留至少 1 个过渡点让尾部平滑缩短）
	const float ExpireBefore = Now - FMath::Max(0.05f, TrailLifetime);
	while (Samples.Num() > 2 && Samples.Last().Timestamp < ExpireBefore)
	{
		Samples.Pop();
	}
	if (!bEmitSamples && Samples.Num() > 0 && Samples[0].Timestamp < ExpireBefore)
	{
		Samples.Reset();
	}

	// 更新包围盒，确保拖尾在任何视角下都不会被错误视锥裁剪
	FBox NewBounds(ForceInit);
	NewBounds += CurrentLoc;
	for (const FExpOrbTrailSample& Sample : Samples)
	{
		NewBounds += Sample.Position;
	}
	CachedWorldBounds = NewBounds.ExpandBy(FMath::Max(45.0f, BaseWidth * 2.0f));
	UpdateBounds();

	PushRenderDataToProxy();
}

void UExpOrbTrailComponent::PushRenderDataToProxy()
{
	FExpOrbTrailSceneProxy* TrailProxy = static_cast<FExpOrbTrailSceneProxy*>(SceneProxy);
	if (!TrailProxy)
	{
		return;
	}

	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	const float Life = FMath::Max(0.05f, TrailLifetime);

	FExpOrbTrailRenderData Data;
	Data.Color = TrailColor;
	Data.BaseWidth = BaseWidth;
	Data.Intensity = TrailIntensity;

	const int32 Count = Samples.Num();
	if (Count >= 2)
	{
		Data.Positions.Reserve(Count);
		Data.NormalizedAges.Reserve(Count);
		for (int32 i = 0; i < Count; ++i)
		{
			Data.Positions.Add(static_cast<FVector3f>(Samples[i].Position));
			const float TimeAge = FMath::Clamp((Now - Samples[i].Timestamp) / Life, 0.0f, 1.0f);
			const float IndexAge = static_cast<float>(i) / static_cast<float>(Count - 1);
			// 时间衰减与索引渐变结合，保证高速和慢速时都有顺滑收尾
			Data.NormalizedAges.Add(FMath::Max(TimeAge, IndexAge * 0.85f));
		}
	}

	ENQUEUE_RENDER_COMMAND(UpdateExpOrbTrailData)(
		[TrailProxy, MovedData = MoveTemp(Data)](FRHICommandListImmediate& RHICmdList) mutable
		{
			TrailProxy->UpdateRenderData_RenderThread(MoveTemp(MovedData));
		});
}

FPrimitiveSceneProxy* UExpOrbTrailComponent::CreateSceneProxy()
{
	return new FExpOrbTrailSceneProxy(this);
}

FBoxSphereBounds UExpOrbTrailComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	if (CachedWorldBounds.IsValid)
	{
		return FBoxSphereBounds(CachedWorldBounds);
	}
	const FVector Loc = LocalToWorld.GetLocation();
	return FBoxSphereBounds(FBox(Loc - FVector(60.0f), Loc + FVector(60.0f)));
}

UMaterialInterface* UExpOrbTrailComponent::GetMaterial(int32 ElementIndex) const
{
	return ElementIndex == 0 ? TrailMaterial.Get() : nullptr;
}

void UExpOrbTrailComponent::SetMaterial(int32 ElementIndex, UMaterialInterface* Material)
{
	if (ElementIndex != 0)
	{
		return;
	}
	TrailMaterial = Material;
	if (FExpOrbTrailSceneProxy* TrailProxy = static_cast<FExpOrbTrailSceneProxy*>(SceneProxy))
	{
		ENQUEUE_RENDER_COMMAND(SetExpOrbTrailMaterial)(
			[TrailProxy, Material](FRHICommandListImmediate& RHICmdList)
			{
				TrailProxy->SetMaterial_RenderThread(Material);
			});
	}
	MarkRenderStateDirty();
}

void UExpOrbTrailComponent::GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool bGetDebugMaterials) const
{
	if (TrailMaterial)
	{
		OutMaterials.Add(TrailMaterial);
	}
}
