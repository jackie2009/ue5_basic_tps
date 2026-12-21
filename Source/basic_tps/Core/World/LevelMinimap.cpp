#include "LevelMinimap.h"

#include "Components/BoxComponent.h"
#include "Engine/Texture2D.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Components/CapsuleComponent.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#endif

ALevelMinimap::ALevelMinimap()
{
	Coverage = CreateDefaultSubobject<UBoxComponent>(TEXT("Coverage"));
	SetRootComponent(Coverage);
	Coverage->InitBoxExtent(FVector(8000, 8000, 600));
	Coverage->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Coverage->SetGenerateOverlapEvents(false);
	Coverage->SetCanEverAffectNavigation(false);
	Coverage->SetHiddenInGame(true);
#if WITH_EDITORONLY_DATA
	bIsSpatiallyLoaded = false;
#endif
}

#if WITH_EDITOR
namespace
{
	// Recast 地面多边形是凸多边形，每条扫描线最多有一段内部区间。
	void RasterizeFloor(const TArray<FVector2D>& Points, int32 Side, TBitArray<>& Floor)
	{
		const FBox2D Box(Points);
		const int32 First = FMath::Max(1, FMath::CeilToInt(Box.Min.Y));
		const int32 Last = FMath::Min(Side - 2, FMath::FloorToInt(Box.Max.Y));
		for (int32 Y = First; Y <= Last; ++Y)
		{
			double Left = Side;
			double Right = -1;
			FVector2D A = Points.Last();
			for (const FVector2D& B : Points)
			{
				if ((A.Y > Y) != (B.Y > Y))
				{
					const double X = A.X + (Y - A.Y) * (B.X - A.X) / (B.Y - A.Y);
					Left = FMath::Min(Left, X);
					Right = FMath::Max(Right, X);
				}
				A = B;
			}
			const int32 Start = FMath::Max(1, FMath::CeilToInt(Left));
			const int32 End = FMath::Min(Side - 2, FMath::FloorToInt(Right));
			if (Start <= End) Floor.SetRange(Y * Side + Start, End - Start + 1, true);
		}
	}

	void NotifyBake(const FText& Message)
	{
		UE_LOG(LogTemp, Display, TEXT("%s"), *Message.ToString());
		if (!IsRunningCommandlet())
		{
			FSlateNotificationManager::Get().AddNotification(FNotificationInfo(Message));
		}
	}
}

void ALevelMinimap::BakeMinimap()
{
	UWorld* World = GetWorld();
	if (!World || World->WorldType != EWorldType::Editor) return;

	const FVector Extent = Coverage->GetScaledBoxExtent().GetAbs();
	const FTransform Frame(GetActorRotation(), GetActorLocation());
	if (Extent.GetMin() < 1 || !Frame.GetUnitAxis(EAxis::Z).Equals(FVector::UpVector, 0.001))
	{
		NotifyBake(NSLOCTEXT("LevelMinimap", "BadBox", "请保持小地图覆盖盒水平，且各轴尺寸大于零。"));
		return;
	}

	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const ARecastNavMesh* Mesh = Nav ? Cast<ARecastNavMesh>(Nav->GetDefaultNavDataInstance(FNavigationSystem::DontCreate)) : nullptr;
	if (!Mesh || Nav->IsNavigationBuildInProgress())
	{
		NotifyBake(NSLOCTEXT("LevelMinimap", "NoMesh", "请先构建导航网格，等待构建完成后再烘焙小地图。"));
		return;
	}

	// 在三维导航拓扑上沿连接遍历，防止上下重叠或栅格取整让孤岛与主路相连。
	const APlayerStart* Start = nullptr;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		if (It->PlayerStartTag == TEXT("MinimapStart"))
		{
			Start = *It;
			break;
		}
		if (!Start || It->GetFName().LexicalLess(Start->GetFName())) Start = *It;
	}
	NavNodeRef Seed = 0;
	if (Start)
	{
		const FVector Feet = Start->GetActorLocation() - FVector::UpVector * Start->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Seed = Mesh->FindNearestPoly(Feet, FVector(80, 80, 150));
	}
	if (!Seed)
	{
		NotifyBake(NSLOCTEXT("LevelMinimap", "NoStart", "找不到出生点附近的导航网格，请检查 Player Start 和导航。原底图已保留。"));
		return;
	}

	const int32 Side = FMath::Clamp(Resolution, 128, 2048);
	const FVector2D Size(2 * Extent.Y, 2 * Extent.X);
	TBitArray<> Floor(false, Side * Side);
	TArray<FVector> Verts;
	TArray<FVector2D> Points;
	TArray<NavNodeRef> Pending { Seed };
	TSet<NavNodeRef> Visited { Seed };
	TArray<NavNodeRef> Neighbors;
	while (!Pending.IsEmpty())
	{
		const NavNodeRef Ref = Pending.Pop(EAllowShrinking::No);
		Neighbors.Reset();
		Mesh->GetPolyNeighbors(Ref, Neighbors);
		for (NavNodeRef Neighbor : Neighbors)
		{
			if (!Neighbor || Visited.Contains(Neighbor)) continue;
			Visited.Add(Neighbor);
			Pending.Add(Neighbor);
		}

		FVector Center;
		if (!Mesh->GetPolyCenter(Ref, Center) || FMath::Abs(Center.Z - Frame.GetLocation().Z) > Extent.Z) continue;
		Verts.Reset();
		if (!Mesh->GetPolyVerts(Ref, Verts) || Verts.Num() < 3) continue;
		Points.Reset();
		for (const FVector& Vertex : Verts)
		{
			const FVector P = Frame.InverseTransformPosition(Vertex);
			Points.Add(FVector2D((Side - 1) * 0.5) + FVector2D(P.Y, -P.X) / Size * Side);
		}
		RasterizeFloor(Points, Side, Floor);
	}

	if (!Floor.Contains(true))
	{
		NotifyBake(NSLOCTEXT("LevelMinimap", "NoFloor", "覆盖盒内没有可走区域。请检查范围、分区加载和导航构建。原底图已保留。"));
		return;
	}

	TArray<FColor> Pixels;
	Pixels.Init(FColor(37, 26, 18), Side * Side);
	FRandomStream Grain(731);
	for (TConstSetBitIterator<> It(Floor); It; ++It)
	{
		const int32 I = It.GetIndex();
		const bool bEdge = !Floor[I - 1] || !Floor[I + 1] || !Floor[I - Side] || !Floor[I + Side];
		const FVector2D P(I % Side, I / Side);
		const int32 Tone = FMath::RoundToInt(14.f * FMath::PerlinNoise2D(P / 30.) + 6.f * FMath::PerlinNoise2D(P / 6.)) + Grain.RandRange(-5, 5);
		Pixels[I] = bEdge ? FColor(157, 105, 51) : FColor(229 + Tone, 192 + Tone, 122 + Tone);
	}
	UE_LOG(LogTemp, Display, TEXT("Minimap %s: %d connected polygons, %d floor pixels"), *World->GetName(), Visited.Num(), Floor.CountSetBits());

	const FString LevelPath = World->GetOutermost()->GetName();
	const FString AssetName = TEXT("T_Minimap_") + FPackageName::GetShortName(LevelPath);
	const FString PackageName = FPackageName::GetLongPackagePath(LevelPath) / TEXT("Minimaps") / AssetName;
	UPackage* Package = CreatePackage(*PackageName);
	Package->FullyLoad();
	UTexture2D* Texture = FindObject<UTexture2D>(Package, *AssetName);
	if (!Texture)
	{
		Texture = NewObject<UTexture2D>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Texture);
	}
	Texture->Modify();
	Texture->PreEditChange(nullptr);
	Texture->Source.Init(Side, Side, 1, 1, TSF_BGRA8, reinterpret_cast<const uint8*>(Pixels.GetData()));
	Texture->SRGB = true;
	Texture->CompressionSettings = TC_EditorIcon;
	Texture->LODGroup = TEXTUREGROUP_UI;
	Texture->MipGenSettings = TMGS_NoMipmaps;
	Texture->AddressX = TA_Clamp;
	Texture->AddressY = TA_Clamp;
	Texture->PostEditChange();
	Texture->MarkPackageDirty();
	Modify();
	MapTexture = Texture;
	MarkPackageDirty();
	NotifyBake(NSLOCTEXT("LevelMinimap", "Done", "小地图已烘焙，请保存关卡和底图纹理。"));
}
#endif
