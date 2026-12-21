#include "LevelMinimap.h"

#include "basic_tps/Core/TableData/MapBaseVo.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "Components/BoxComponent.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "RHITypes.h"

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

void ALevelMinimap::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	const FString LevelName = UGameplayStatics::GetCurrentLevelName(this, true);
	const UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::GetFromWorld(this);
	const FMapBaseVo* MapVo = Tables ? Tables->FindMapByLevelName(LevelName) : nullptr;
	if (!MapVo)
	{
		MapTitle = FText::FromString(LevelName);
		return;
	}

	MapTitle = FText::FromString(MapVo->MapName.IsEmpty() ? LevelName : MapVo->MapName);
	if (MapVo->MapType == EMapType::Camp)
	{
		RevealRadius = 0.f;
		return;
	}
	if (MapVo->MinimapRevealRadius >= 0.f)
	{
		RevealRadius = MapVo->MinimapRevealRadius;
	}
}

UTexture2D* ALevelMinimap::RevealAt(const FVector2D& CenterUV, const FVector2D& WorldSize)
{
	if (RevealRadius <= 0.f) return nullptr;

	constexpr int32 Side = 512;
	if (FogTexture && ((CenterUV - LastRevealUV) * WorldSize).SizeSquared() < FMath::Square(12.0))
	{
		return FogTexture;
	}
	LastRevealUV = CenterUV;
	if (!FogTexture)
	{
		FogPixels.Init(FColor(5, 5, 5), Side * Side);
	}

	// 按世界距离计算渐隐，在长方形覆盖盒内也保持圆形。透明度只减不增。
	const FVector2D Texel = WorldSize / Side;
	const FVector2D Center = CenterUV * Side;
	const FVector2D RadiusUV = FVector2D(RevealRadius) / Texel;
	const int32 Left = FMath::Max(0, FMath::FloorToInt(Center.X - RadiusUV.X));
	const int32 Top = FMath::Max(0, FMath::FloorToInt(Center.Y - RadiusUV.Y));
	const int32 Right = FMath::Min(Side, FMath::CeilToInt(Center.X + RadiusUV.X));
	const int32 Bottom = FMath::Min(Side, FMath::CeilToInt(Center.Y + RadiusUV.Y));
	bool bChanged = false;
	for (int32 Y = Top; Y < Bottom; ++Y)
	{
		for (int32 X = Left; X < Right; ++X)
		{
			uint8& Alpha = FogPixels[Y * Side + X].A;
			if (!Alpha) continue;
			const double Distance = ((FVector2D(X + 0.5, Y + 0.5) - Center) * Texel).Size();
			const double Fade = FMath::SmoothStep(0.72 * RevealRadius, static_cast<double>(RevealRadius), Distance);
			const uint8 NewAlpha = static_cast<uint8>(FMath::RoundToInt(255.0 * Fade));
			if (NewAlpha < Alpha)
			{
				Alpha = NewAlpha;
				bChanged = true;
			}
		}
	}

	if (!FogTexture)
	{
		const TConstArrayView64<uint8> Data(reinterpret_cast<const uint8*>(FogPixels.GetData()), FogPixels.Num() * sizeof(FColor));
		FogTexture = UTexture2D::CreateTransient(Side, Side, PF_B8G8R8A8, NAME_None, Data);
		FogTexture->AddressX = TA_Clamp;
		FogTexture->AddressY = TA_Clamp;
		FogTexture->Filter = TF_Bilinear;
		FogTexture->SRGB = true;
		FogTexture->UpdateResource();
	}
	else if (bChanged)
	{
		// 只提交探索圆的包围矩形，渲染线程使用独立快照。
		struct FFogUpload
		{
			FUpdateTextureRegion2D Region;
			TArray<FColor> Pixels;
		};
		const int32 Width = Right - Left;
		const int32 Height = Bottom - Top;
		const auto Upload = MakeShared<FFogUpload, ESPMode::ThreadSafe>();
		Upload->Region = FUpdateTextureRegion2D(Left, Top, 0, 0, Width, Height);
		Upload->Pixels.Reserve(Width * Height);
		for (int32 Y = Top; Y < Bottom; ++Y)
		{
			Upload->Pixels.Append(FogPixels.GetData() + Y * Side + Left, Width);
		}
		FogTexture->UpdateTextureRegions(0, 1, &Upload->Region, Width * sizeof(FColor), sizeof(FColor),
			reinterpret_cast<uint8*>(Upload->Pixels.GetData()), [Upload](uint8*, const FUpdateTextureRegion2D*) {});
	}
	return FogTexture;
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
