#include "basic_tps/Core/Loot/ExpOrbActor.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Loot/ExpOrbTrailComponent.h"
#include "basic_tps/Core/Loot/LootSettings.h"
#include "basic_tps/Core/Loot/LootWorldSubsystem.h"
#include "basic_tps/Core/Presentation/DamagePopUpSystem.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogExpOrb, Log, All);

AExpOrbActor::AExpOrbActor()
{
	PrimaryActorTick.bCanEverTick = true;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	VisualPivot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualPivot"));
	VisualPivot->SetupAttachment(RootScene);

	CoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoreMesh"));
	CoreMesh->SetupAttachment(VisualPivot);
	CoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CoreMesh->SetCastShadow(false);
	CoreMesh->bReceivesDecals = false;

	AuraMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AuraMesh"));
	AuraMesh->SetupAttachment(VisualPivot);
	AuraMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AuraMesh->SetCastShadow(false);
	AuraMesh->bReceivesDecals = false;
	AuraMesh->SetRelativeScale3D(FVector(1.56f));

	HaloPlane = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HaloPlane"));
	HaloPlane->SetupAttachment(RootScene);
	HaloPlane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HaloPlane->SetCastShadow(false);
	HaloPlane->bReceivesDecals = false;

	OrbitalRingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OrbitalRingMesh"));
	OrbitalRingMesh->SetupAttachment(VisualPivot);
	OrbitalRingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OrbitalRingMesh->SetCastShadow(false);
	OrbitalRingMesh->bReceivesDecals = false;
	OrbitalRingMesh->SetVisibility(false);

	BurstRingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BurstRingMesh"));
	BurstRingMesh->SetupAttachment(RootScene);
	BurstRingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BurstRingMesh->SetCastShadow(false);
	BurstRingMesh->bReceivesDecals = false;
	BurstRingMesh->SetVisibility(false);

	SparkMotes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SparkMotes"));
	SparkMotes->SetupAttachment(RootScene);
	SparkMotes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SparkMotes->SetCastShadow(false);
	SparkMotes->bReceivesDecals = false;

	TrailComp = CreateDefaultSubobject<UExpOrbTrailComponent>(TEXT("TrailComp"));
	TrailComp->SetupAttachment(RootScene);

	OrbLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("OrbLight"));
	OrbLight->SetupAttachment(RootScene);
	OrbLight->SetCastShadows(false);
	OrbLight->SetIntensityUnits(ELightUnits::Candelas);
	OrbLight->SetAttenuationRadius(180.0f);
	OrbLight->SetIntensity(18.0f);
	OrbLight->SetSourceRadius(12.0f);
	OrbLight->bUseInverseSquaredFalloff = false;
	OrbLight->LightFalloffExponent = 3.2f;

	// 默认三档高级肉鸽色板
	// Small：清透翡翠灵青（高辨识度、与血红/怒橙/冰蓝不撞色）
	SmallStyle.CoreColor = FLinearColor(0.76f, 1.0f, 0.96f, 1.0f);
	SmallStyle.BodyColor = FLinearColor(0.03f, 0.90f, 0.70f, 1.0f);
	SmallStyle.RimColor = FLinearColor(0.26f, 1.0f, 0.98f, 1.0f);
	SmallStyle.AuraColor = FLinearColor(0.06f, 0.88f, 0.78f, 1.0f);
	SmallStyle.BaseMeshScale = 0.165f;
	SmallStyle.TrailWidth = 14.0f;
	SmallStyle.LightIntensity = 18.0f;
	SmallStyle.LightRadius = 175.0f;
	SmallStyle.MoteCount = 3;
	SmallStyle.bShowOrbitalRing = false;

	// Medium：星穹碧蓝灵晶（带优雅旋转光环）
	MediumStyle.CoreColor = FLinearColor(0.88f, 0.99f, 1.0f, 1.0f);
	MediumStyle.BodyColor = FLinearColor(0.08f, 0.78f, 1.0f, 1.0f);
	MediumStyle.RimColor = FLinearColor(0.48f, 1.0f, 0.92f, 1.0f);
	MediumStyle.AuraColor = FLinearColor(0.14f, 0.76f, 1.0f, 1.0f);
	MediumStyle.BaseMeshScale = 0.225f;
	MediumStyle.TrailWidth = 20.0f;
	MediumStyle.LightIntensity = 30.0f;
	MediumStyle.LightRadius = 225.0f;
	MediumStyle.MoteCount = 4;
	MediumStyle.bShowOrbitalRing = true;

	// Large：秘法鎏金魂核（精英/Boss，暖金内核 + 青翠圣光描边）
	LargeStyle.CoreColor = FLinearColor(1.0f, 0.98f, 0.82f, 1.0f);
	LargeStyle.BodyColor = FLinearColor(1.0f, 0.66f, 0.12f, 1.0f);
	LargeStyle.RimColor = FLinearColor(0.45f, 1.0f, 0.84f, 1.0f);
	LargeStyle.AuraColor = FLinearColor(1.0f, 0.76f, 0.24f, 1.0f);
	LargeStyle.BaseMeshScale = 0.295f;
	LargeStyle.TrailWidth = 28.0f;
	LargeStyle.LightIntensity = 48.0f;
	LargeStyle.LightRadius = 285.0f;
	LargeStyle.MoteCount = 6;
	LargeStyle.bShowOrbitalRing = true;

	// 基础几何体与专属材质自动绑定
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		CoreMesh->SetStaticMesh(SphereMesh.Object);
		AuraMesh->SetStaticMesh(SphereMesh.Object);
		SparkMotes->SetStaticMesh(SphereMesh.Object);
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneMesh.Succeeded())
	{
		HaloPlane->SetStaticMesh(PlaneMesh.Object);
		OrbitalRingMesh->SetStaticMesh(PlaneMesh.Object);
		BurstRingMesh->SetStaticMesh(PlaneMesh.Object);
	}

	// 编辑器默认预览缩放（BP 视口与拖拽摆放即刻可见精致尺寸；材质由 BP_ExpOrb 绑定，原生 C++ 生成时按需懒加载）
	CoreMesh->SetRelativeScale3D(FVector(SmallStyle.BaseMeshScale));
	AuraMesh->SetRelativeScale3D(FVector(SmallStyle.BaseMeshScale * 1.56f));
	HaloPlane->SetRelativeScale3D(FVector(SmallStyle.BaseMeshScale * 2.95f, SmallStyle.BaseMeshScale * 2.95f, 1.0f));
	HaloPlane->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
}

UClass* AExpOrbActor::ResolveOrbClass(UClass* Override)
{
	if (Override && Override != AExpOrbActor::StaticClass() && Override->IsChildOf(AExpOrbActor::StaticClass()))
	{
		return Override;
	}
	if (const ULootSettings* Settings = GetDefault<ULootSettings>())
	{
		if (UClass* Configured = Settings->ExpOrbActorClass.LoadSynchronous())
		{
			return Configured;
		}
		if (!Settings->ExpOrbActorClass.IsNull())
		{
			UE_LOG(LogExpOrb, Warning, TEXT("经验球蓝图加载失败：%s，回退使用 AExpOrbActor"), *Settings->ExpOrbActorClass.ToString());
		}
	}
	return AExpOrbActor::StaticClass();
}

UClass* AExpOrbActor::ResolveGoldOrbClass(UClass* Override)
{
	if (Override && Override != AExpOrbActor::StaticClass() && Override->IsChildOf(AExpOrbActor::StaticClass()))
	{
		return Override;
	}
	if (const ULootSettings* Settings = GetDefault<ULootSettings>())
	{
		if (UClass* Configured = Settings->GoldOrbActorClass.LoadSynchronous())
		{
			return Configured;
		}
		if (!Settings->GoldOrbActorClass.IsNull())
		{
			UE_LOG(LogExpOrb, Warning, TEXT("金币球蓝图加载失败：%s，回退使用经验球类"), *Settings->GoldOrbActorClass.ToString());
		}
	}
	return ResolveOrbClass();
}

void AExpOrbActor::BeginPlay()
{
	Super::BeginPlay();

	if (const ULootSettings* Settings = GetDefault<ULootSettings>())
	{
		if (Settings->ExpOrbMagnetRadius > 10.0f)
		{
			MagnetRadius = Settings->ExpOrbMagnetRadius;
		}
		if (Settings->ExpOrbAbsorbRadius > 10.0f)
		{
			AbsorbRadius = Settings->ExpOrbAbsorbRadius;
		}
	}

	PhaseOffset = FMath::FRandRange(0.0f, TWO_PI * 10.0f);
	SwirlSign = FMath::RandBool() ? 1.0f : -1.0f;

	if (!bVisualsInitialized)
	{
		HoverAnchorLoc = GetActorLocation();
		ApplyVisualStyle(GetStyleForTier(OrbTier));
	}
}

void AExpOrbActor::InitializeOrb(int32 InExpAmount, EExpOrbTier InTier, const FVector& InStartLocation,
	const FVector& InGroundTarget, float InArcHeight, float InLaunchDuration, float InMagnetGraceSeconds,
	AActor* InPreferredCollector)
{
	ExpAmount = FMath::Max(1, InExpAmount);
	OrbTier = InTier;
	PreferredCollector = InPreferredCollector;

	BurstStartLoc = InStartLocation;
	GroundLandingLoc = InGroundTarget;
	HoverAnchorLoc = InGroundTarget + FVector(0.0f, 0.0f, HoverHeight + FMath::FRandRange(-4.0f, 8.0f));
	BurstArcHeight = FMath::Max(30.0f, InArcHeight);
	BurstDuration = FMath::Max(0.18f, InLaunchDuration);
	BounceDuration = FMath::FRandRange(0.17f, 0.24f);
	BounceHeight = FMath::FRandRange(20.0f, 34.0f);
	MagnetGraceRemaining = FMath::Max(0.15f, InMagnetGraceSeconds);

	StateElapsed = 0.0f;
	bInBounceSubPhase = false;
	OrbState = EExpOrbState::Burst;
	CurrentMagnetCharge = 0.28f; // 刚爆出时带有余辉活力

	SetActorLocation(BurstStartLoc);
	ApplyVisualStyle(GetStyleForTier(OrbTier));

	if (TrailComp)
	{
		TrailComp->SetEmitting(true);
		TrailComp->SetTrailIntensity(0.75f);
		TrailComp->ResetTrail(BurstStartLoc);
	}

	OnOrbSpawned(ExpAmount, OrbTier);
}

void AExpOrbActor::SetPreviewTier(EExpOrbTier InTier, float InMagnetCharge)
{
	OrbTier = InTier;
	OrbState = EExpOrbState::Hover;
	HoverAnchorLoc = GetActorLocation();
	CurrentMagnetCharge = FMath::Clamp(InMagnetCharge, 0.0f, 1.0f);
	ApplyVisualStyle(GetStyleForTier(OrbTier));
	UpdateBillboardsAndMaterials(0.016f, GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f, CurrentMagnetCharge);
	UpdateSparkMotes(0.016f, GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f, CurrentMagnetCharge);
}

const FExpOrbVisualStyle& AExpOrbActor::GetStyleForTier(EExpOrbTier InTier) const
{
	switch (InTier)
	{
	case EExpOrbTier::Large: return LargeStyle;
	case EExpOrbTier::Medium: return MediumStyle;
	default: return SmallStyle;
	}
}

void AExpOrbActor::ApplyVisualStyle(const FExpOrbVisualStyle& Style)
{
	ActiveStyle = Style;
	bVisualsInitialized = true;

	auto FallbackLoad = [](TObjectPtr<UMaterialInterface>& Slot, const TCHAR* Path)
	{
		if (!Slot)
		{
			Slot = LoadObject<UMaterialInterface>(nullptr, Path);
		}
	};
	FallbackLoad(CoreMaterial, TEXT("/Game/Items/Loots/ExpOrb/M_ExpOrb_Core.M_ExpOrb_Core"));
	FallbackLoad(AuraMaterial, TEXT("/Game/Items/Loots/ExpOrb/M_ExpOrb_Aura.M_ExpOrb_Aura"));
	FallbackLoad(HaloMaterial, TEXT("/Game/Items/Loots/ExpOrb/M_ExpOrb_Halo.M_ExpOrb_Halo"));
	FallbackLoad(RingMaterial, TEXT("/Game/Items/Loots/ExpOrb/M_ExpOrb_Ring.M_ExpOrb_Ring"));
	FallbackLoad(TrailMaterial, TEXT("/Game/Items/Loots/ExpOrb/M_ExpOrb_Trail.M_ExpOrb_Trail"));
	FallbackLoad(BurstMaterial, TEXT("/Game/Items/Loots/ExpOrb/M_ExpOrb_Burst.M_ExpOrb_Burst"));
	FallbackLoad(MoteMaterial, TEXT("/Game/Items/Loots/ExpOrb/M_ExpOrb_Mote.M_ExpOrb_Mote"));

	const float CoreScale = Style.BaseMeshScale;
	if (CoreMesh)
	{
		CoreMesh->SetRelativeScale3D(CoreMeshAspectScale * CoreScale);
		CoreMesh->SetRelativeRotation(CoreMeshBaseRotation);
		if (CoreMaterial)
		{
			CoreMID = UMaterialInstanceDynamic::Create(CoreMaterial, this);
			CoreMID->SetVectorParameterValue(TEXT("CoreColor"), Style.CoreColor);
			CoreMID->SetVectorParameterValue(TEXT("BodyColor"), Style.BodyColor);
			CoreMID->SetVectorParameterValue(TEXT("RimColor"), Style.RimColor);
			CoreMID->SetScalarParameterValue(TEXT("PhaseOffset"), PhaseOffset);
			CoreMID->SetScalarParameterValue(TEXT("MagnetCharge"), CurrentMagnetCharge);
			CoreMID->SetScalarParameterValue(TEXT("BreathSpeed"), HoverBobSpeed);
			CoreMesh->SetMaterial(0, CoreMID);
		}
	}

	if (AuraMesh)
	{
		AuraMesh->SetVisibility(bUseAuraShell);
		AuraMesh->SetRelativeScale3D(FVector(CoreScale * 1.56f));
		if (bUseAuraShell && AuraMaterial)
		{
			AuraMID = UMaterialInstanceDynamic::Create(AuraMaterial, this);
			AuraMID->SetVectorParameterValue(TEXT("AuraColor"), Style.AuraColor);
			AuraMID->SetScalarParameterValue(TEXT("PhaseOffset"), PhaseOffset);
			AuraMID->SetScalarParameterValue(TEXT("MagnetCharge"), CurrentMagnetCharge);
			AuraMesh->SetMaterial(0, AuraMID);
		}
	}

	if (HaloPlane)
	{
		const float HaloScale = CoreScale * 2.95f;
		HaloPlane->SetRelativeScale3D(FVector(HaloScale, HaloScale, 1.0f));
		if (HaloMaterial)
		{
			HaloMID = UMaterialInstanceDynamic::Create(HaloMaterial, this);
			HaloMID->SetVectorParameterValue(TEXT("HaloColor"), Style.BodyColor);
			HaloMID->SetVectorParameterValue(TEXT("CoreColor"), Style.CoreColor);
			HaloMID->SetScalarParameterValue(TEXT("PhaseOffset"), PhaseOffset);
			HaloMID->SetScalarParameterValue(TEXT("MagnetCharge"), CurrentMagnetCharge);
			HaloPlane->SetMaterial(0, HaloMID);
		}
	}

	if (OrbitalRingMesh)
	{
		OrbitalRingMesh->SetVisibility(Style.bShowOrbitalRing);
		const float RingScale = CoreScale * 2.75f;
		OrbitalRingMesh->SetRelativeScale3D(FVector(RingScale, RingScale, 1.0f));
		if (RingMaterial)
		{
			RingMID = UMaterialInstanceDynamic::Create(RingMaterial, this);
			RingMID->SetVectorParameterValue(TEXT("RingColor"), Style.RimColor);
			RingMID->SetScalarParameterValue(TEXT("PhaseOffset"), PhaseOffset);
			RingMID->SetScalarParameterValue(TEXT("MagnetCharge"), CurrentMagnetCharge);
			OrbitalRingMesh->SetMaterial(0, RingMID);
		}
	}

	if (BurstRingMesh)
	{
		BurstRingMesh->SetVisibility(false);
		if (BurstMaterial)
		{
			BurstMID = UMaterialInstanceDynamic::Create(BurstMaterial, this);
			BurstMID->SetVectorParameterValue(TEXT("BurstColor"), Style.RimColor);
			BurstMID->SetScalarParameterValue(TEXT("Progress"), 0.0f);
			BurstRingMesh->SetMaterial(0, BurstMID);
		}
	}

	if (TrailComp)
	{
		TrailComp->BaseWidth = Style.TrailWidth;
		TrailComp->SetTrailColor(Style.BodyColor);
		if (TrailMaterial)
		{
			TrailMID = UMaterialInstanceDynamic::Create(TrailMaterial, this);
			TrailMID->SetVectorParameterValue(TEXT("TrailColor"), Style.BodyColor);
			TrailMID->SetVectorParameterValue(TEXT("CoreColor"), Style.CoreColor);
			TrailComp->SetMaterial(0, TrailMID);
		}
	}

	if (OrbLight)
	{
		OrbLight->SetLightColor(Style.BodyColor);
		OrbLight->SetAttenuationRadius(Style.LightRadius);
		OrbLight->SetIntensity(Style.LightIntensity);
	}

	if (SparkMotes && MoteMaterial)
	{
		MoteMID = UMaterialInstanceDynamic::Create(MoteMaterial, this);
		MoteMID->SetVectorParameterValue(TEXT("MoteColor"), Style.BodyColor * 0.55f + Style.RimColor * 0.45f);
		SparkMotes->SetMaterial(0, MoteMID);
	}
	InitializeSparkMotes(Style.MoteCount, CoreScale * 50.0f);
}

void AExpOrbActor::InitializeSparkMotes(int32 Count, float BaseOrbRadius)
{
	Motes.Reset();
	if (!SparkMotes) return;

	SparkMotes->ClearInstances();
	const int32 ClampedCount = FMath::Clamp(Count, 0, 8);
	Motes.Reserve(ClampedCount);

	for (int32 i = 0; i < ClampedCount; ++i)
	{
		FMoteOrbitData Data;
		Data.Radius = BaseOrbRadius * FMath::FRandRange(1.75f, 2.55f);
		Data.Speed = FMath::FRandRange(2.1f, 3.8f) * (i % 2 == 0 ? 1.0f : -1.0f);
		Data.Phase = (TWO_PI * static_cast<float>(i) / FMath::Max(1, ClampedCount)) + FMath::FRandRange(-0.4f, 0.4f);
		Data.TiltPitch = FMath::FRandRange(-62.0f, 62.0f);
		Data.TiltYaw = FMath::FRandRange(0.0f, 360.0f);
		Data.Scale = FMath::FRandRange(0.015f, 0.024f) * (OrbTier == EExpOrbTier::Large ? 1.25f : 1.0f);
		Motes.Add(Data);
		SparkMotes->AddInstance(FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(Data.Scale)));
	}
}

void AExpOrbActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const float ClampedDt = FMath::Min(DeltaTime, 0.05f);
	const float TimeSec = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;

	if (MagnetGraceRemaining > 0.0f)
	{
		MagnetGraceRemaining = FMath::Max(0.0f, MagnetGraceRemaining - ClampedDt);
	}

	switch (OrbState)
	{
	case EExpOrbState::Burst:
		UpdateBurstState(ClampedDt, TimeSec);
		break;
	case EExpOrbState::Hover:
		UpdateHoverState(ClampedDt, TimeSec);
		break;
	case EExpOrbState::Anticipation:
		UpdateAnticipationState(ClampedDt, TimeSec);
		break;
	case EExpOrbState::Magnetizing:
		UpdateMagnetizingState(ClampedDt, TimeSec);
		break;
	case EExpOrbState::Absorbing:
		UpdateAbsorbingState(ClampedDt, TimeSec);
		break;
	}

	UpdateSparkMotes(ClampedDt, TimeSec, CurrentMagnetCharge);
	UpdateBillboardsAndMaterials(ClampedDt, TimeSec, CurrentMagnetCharge);
}

void AExpOrbActor::UpdateBurstState(float DeltaTime, float TimeSec)
{
	StateElapsed += DeltaTime;

	if (!bInBounceSubPhase)
	{
		const float Alpha = FMath::Clamp(StateElapsed / BurstDuration, 0.0f, 1.0f);
		// 水平先快后缓，竖直抛物线落地，模拟灵珠从尸体炸开散落的灵动感
		const float HorizEase = 1.0f - FMath::Pow(1.0f - Alpha, 1.65f);
		FVector Pos = FMath::Lerp(BurstStartLoc, GroundLandingLoc, HorizEase);
		Pos.Z += FMath::Sin(PI * Alpha) * BurstArcHeight;
		SetActorLocation(Pos);

		// 飞行中微微拉长，金币额外带抛币翻滚自旋
		const float Stretch = FMath::Sin(PI * Alpha) * 0.14f;
		if (bStretchOnMagnetize)
		{
			VisualPivot->SetRelativeScale3D(FVector(1.0f - Stretch * 0.4f, 1.0f - Stretch * 0.4f, 1.0f + Stretch));
			VisualPivot->SetRelativeRotation(FRotator(0.0f, TimeSec * 140.0f, 0.0f));
		}
		else
		{
			VisualPivot->SetRelativeScale3D(FVector(1.0f));
			VisualPivot->SetRelativeRotation(FRotator(FMath::Sin(Alpha * PI) * 28.0f, TimeSec * 480.0f, 0.0f));
		}

		if (TrailComp)
		{
			TrailComp->SetTrailIntensity(FMath::Lerp(0.85f, 0.42f, Alpha));
		}

		if (Alpha >= 1.0f)
		{
			bInBounceSubPhase = true;
			StateElapsed = 0.0f;
		}
		return;
	}

	// 轻盈弹性回弹并平稳升起至悬停锚点
	const float BounceAlpha = FMath::Clamp(StateElapsed / BounceDuration, 0.0f, 1.0f);
	const float LiftEase = FMath::InterpEaseOut(0.0f, 1.0f, BounceAlpha, 2.0f);
	FVector Pos = FMath::Lerp(GroundLandingLoc, HoverAnchorLoc, LiftEase);
	Pos.Z += FMath::Sin(PI * BounceAlpha) * BounceHeight;
	SetActorLocation(Pos);

	// 刚触地时短促 Squash，随后弹回球形
	const float SquashEnv = FMath::Exp(-BounceAlpha * 6.5f) * FMath::Cos(BounceAlpha * PI * 2.0f);
	const float ScaleZ = 1.0f - 0.24f * SquashEnv;
	const float ScaleXY = 1.0f + 0.16f * SquashEnv;
	VisualPivot->SetRelativeScale3D(FVector(ScaleXY, ScaleXY, ScaleZ));

	if (TrailComp)
	{
		TrailComp->SetTrailIntensity(FMath::Lerp(0.42f, 0.18f, BounceAlpha));
	}

	if (BounceAlpha >= 1.0f)
	{
		OrbState = EExpOrbState::Hover;
		StateElapsed = 0.0f;
	}
}

void AExpOrbActor::UpdateHoverState(float DeltaTime, float TimeSec)
{
	StateElapsed += DeltaTime;

	// 检测玩家距离：外圈感应预热 + 内圈触发磁吸
	float AwarenessAlpha = 0.0f;
	FVector LeanOffset = FVector::ZeroVector;
	APawn* Collector = ResolveCollectorPawn();
	if (Collector)
	{
		const FVector TargetLoc = GetCollectorChestLocation(Collector);
		const FVector ToTarget = TargetLoc - HoverAnchorLoc;
		const float Dist = ToTarget.Size();

		const float AwarenessRadius = MagnetRadius * AwarenessRadiusMultiplier;
		if (Dist < AwarenessRadius)
		{
			AwarenessAlpha = 1.0f - FMath::Clamp((Dist - MagnetRadius) / FMath::Max(1.0f, AwarenessRadius - MagnetRadius), 0.0f, 1.0f);
			LeanOffset = ToTarget.GetSafeNormal() * (AwarenessAlpha * 14.0f);
		}

		if (MagnetGraceRemaining <= 0.0f && Dist <= MagnetRadius)
		{
			OrbState = EExpOrbState::Anticipation;
			StateElapsed = 0.0f;
			MagnetStartDistance = FMath::Max(Dist, 120.0f);
			// 蓄力顿挫方向：先微弱向远离玩家+略偏上的方向“绷”一下
			FVector Away = (GetActorLocation() - TargetLoc).GetSafeNormal2D();
			if (Away.IsNearlyZero()) Away = FVector::ForwardVector;
			AnticipationKickDir = (Away * 0.72f + FVector(0.0f, 0.0f, 0.68f)).GetSafeNormal();
			OnOrbMagnetized(Collector, OrbTier);
			return;
		}
	}

	// 复合有机悬浮 + 水滴心跳式微呼吸形变
	const float SpeedMult = FMath::Lerp(1.0f, 1.85f, AwarenessAlpha);
	const float BobPhase = TimeSec * HoverBobSpeed * SpeedMult + PhaseOffset;
	const float BobZ = FMath::Sin(BobPhase) * HoverBobAmplitude + FMath::Sin(BobPhase * 2.13f) * (HoverBobAmplitude * 0.16f);
	const float DriftX = FMath::Cos(TimeSec * 1.45f + PhaseOffset) * 4.5f;
	const float DriftY = FMath::Sin(TimeSec * 1.85f + PhaseOffset * 0.7f) * 4.5f;

	const FVector DesiredLoc = HoverAnchorLoc + FVector(DriftX, DriftY, BobZ) + LeanOffset;
	SetActorLocation(FMath::VInterpTo(GetActorLocation(), DesiredLoc, DeltaTime, 8.5f));

	const float BreathWave = FMath::Sin(BobPhase * 1.15f);
	const float BreathAmp = FMath::Lerp(0.055f, 0.105f, AwarenessAlpha);
	VisualPivot->SetRelativeScale3D(FVector(
		1.0f + BreathWave * BreathAmp,
		1.0f + BreathWave * BreathAmp,
		1.0f - BreathWave * (BreathAmp * 0.8f)));
	const float SpinDeg = HoverSpinSpeed * FMath::Lerp(1.0f, 2.4f, AwarenessAlpha);
	VisualPivot->SetRelativeRotation(FRotator(
		FMath::Sin(TimeSec * 1.7f + PhaseOffset) * (bStretchOnMagnetize ? 8.0f : 5.0f),
		TimeSec * SpinDeg + PhaseOffset * 30.0f,
		FMath::Cos(TimeSec * 1.4f + PhaseOffset) * (bStretchOnMagnetize ? 8.0f : 5.0f)));

	CurrentMagnetCharge = FMath::FInterpTo(CurrentMagnetCharge, AwarenessAlpha * 0.45f, DeltaTime, 7.0f);
	if (TrailComp)
	{
		TrailComp->SetTrailIntensity(FMath::Lerp(0.14f, 0.45f, AwarenessAlpha));
	}
}

void AExpOrbActor::UpdateAnticipationState(float DeltaTime, float TimeSec)
{
	StateElapsed += DeltaTime;
	const float Alpha = AnticipationDuration > KINDA_SMALL_NUMBER
		? FMath::Clamp(StateElapsed / AnticipationDuration, 0.0f, 1.0f)
		: 1.0f;

	// 快速衰减的回撤蓄力位移 + 瞬间鼓胀闪亮
	const float KickSpeed = FMath::Lerp(210.0f, 0.0f, Alpha * Alpha);
	SetActorLocation(GetActorLocation() + AnticipationKickDir * KickSpeed * DeltaTime);

	const float Swell = 1.0f + FMath::Sin(PI * Alpha) * 0.28f;
	VisualPivot->SetRelativeScale3D(FVector(Swell));
	VisualPivot->AddRelativeRotation(FRotator(0.0f, 360.0f * DeltaTime, 0.0f));

	CurrentMagnetCharge = FMath::Lerp(0.45f, 0.90f, Alpha);
	if (TrailComp)
	{
		TrailComp->SetTrailIntensity(FMath::Lerp(0.45f, 0.95f, Alpha));
	}

	if (Alpha >= 1.0f)
	{
		OrbState = EExpOrbState::Magnetizing;
		StateElapsed = 0.0f;
		CurrentFlightSpeed = MagnetInitialSpeed;
		FlightVelocity = AnticipationKickDir * (MagnetInitialSpeed * 0.35f);
	}
}

void AExpOrbActor::UpdateMagnetizingState(float DeltaTime, float TimeSec)
{
	StateElapsed += DeltaTime;

	APawn* Collector = ResolveCollectorPawn();
	if (!Collector)
	{
		// 找不到玩家时回落悬停
		HoverAnchorLoc = GetActorLocation();
		OrbState = EExpOrbState::Hover;
		return;
	}

	const FVector PrevLoc = GetActorLocation();
	const FVector TargetLoc = GetCollectorChestLocation(Collector);
	const FVector ToTarget = TargetLoc - PrevLoc;
	const float Dist = ToTarget.Size();

	if (Dist <= AbsorbRadius)
	{
		TriggerAbsorption(Collector);
		return;
	}

	// 指数级加速 + 弧线偏航（越接近胸口偏航越收敛为 0，确保精准扎进胸口）
	CurrentFlightSpeed = FMath::Min(MagnetMaxSpeed, CurrentFlightSpeed + MagnetAcceleration * DeltaTime);
	const FVector DirectDir = ToTarget / Dist;

	const float DistRatio = FMath::Clamp(Dist / FMath::Max(160.0f, MagnetStartDistance), 0.0f, 1.0f);
	const float SwirlWeight = MagnetSwirlStrength * FMath::Pow(DistRatio, 1.15f) * FMath::Clamp(1.0f - StateElapsed * 1.4f, 0.0f, 1.0f);

	FVector SideDir = FVector::CrossProduct(DirectDir, FVector::UpVector).GetSafeNormal();
	if (SideDir.IsNearlyZero())
	{
		SideDir = FVector::RightVector;
	}

	const FVector DesiredDir = (DirectDir + SideDir * (SwirlSign * SwirlWeight) + FVector(0.0f, 0.0f, 0.22f * SwirlWeight)).GetSafeNormal();
	const FVector DesiredVel = DesiredDir * CurrentFlightSpeed;
	// 越靠近目标转向越紧，保证高速下绝不绕圈
	const float SteerRate = FMath::Lerp(22.0f, 10.5f, DistRatio);
	FlightVelocity = FMath::VInterpTo(FlightVelocity, DesiredVel, DeltaTime, SteerRate);
	if (FlightVelocity.SizeSquared() < FMath::Square(CurrentFlightSpeed * 0.65f))
	{
		FlightVelocity = DesiredDir * CurrentFlightSpeed;
	}

	const FVector NextLoc = PrevLoc + FlightVelocity * DeltaTime;

	// 线段扫掠防穿透：高速冲刺跨过胸口时直接吸收
	const float SegDist = FMath::PointDistToSegment(TargetLoc, PrevLoc, NextLoc);
	if (SegDist <= AbsorbRadius || FVector::Dist(NextLoc, TargetLoc) <= AbsorbRadius)
	{
		SetActorLocation(TargetLoc);
		TriggerAbsorption(Collector);
		return;
	}

	SetActorLocation(NextLoc);

	// 速度定向拉伸（液态能量球拉成彗星泪滴；硬质金币保持形态并极速旋转闪耀）
	const float SpeedAlpha = FMath::Clamp((FlightVelocity.Size() - MagnetInitialSpeed) / FMath::Max(1.0f, MagnetMaxSpeed - MagnetInitialSpeed), 0.0f, 1.0f);
	if (bStretchOnMagnetize)
	{
		const float StretchX = FMath::Lerp(1.12f, 1.78f, SpeedAlpha);
		const float InvCross = 1.0f / FMath::Sqrt(StretchX);
		VisualPivot->SetWorldRotation(FlightVelocity.ToOrientationRotator());
		VisualPivot->SetRelativeScale3D(FVector(StretchX, InvCross, InvCross));
	}
	else
	{
		VisualPivot->AddRelativeRotation(FRotator(0.0f, FMath::Lerp(540.0f, 1080.0f, SpeedAlpha) * DeltaTime, 0.0f));
		const float ScalePop = FMath::Lerp(1.08f, 0.92f, SpeedAlpha);
		VisualPivot->SetRelativeScale3D(FVector(ScalePop));
	}

	CurrentMagnetCharge = FMath::FInterpTo(CurrentMagnetCharge, 1.0f, DeltaTime, 12.0f);
	if (TrailComp)
	{
		TrailComp->SetTrailIntensity(FMath::Lerp(0.95f, 1.35f, SpeedAlpha));
	}
}

bool AExpOrbActor::IsHeadingTo(const AActor* Collector) const
{
	if (!Collector)
	{
		return false;
	}
	switch (OrbState)
	{
	case EExpOrbState::Anticipation:
	case EExpOrbState::Magnetizing:
		return true;
	case EExpOrbState::Burst:
	case EExpOrbState::Hover:
		return FVector::Dist(HoverAnchorLoc, GetCollectorChestLocation(Collector)) <= MagnetRadius;
	default:
		return false;
	}
}

void AExpOrbActor::TriggerAbsorption(APawn* Collector)
{
	if (OrbState == EExpOrbState::Absorbing)
	{
		return;
	}

	OrbState = EExpOrbState::Absorbing;
	StateElapsed = 0.0f;
	AbsorbingCollector = Collector;
	AbsorbWorldOrigin = Collector ? GetCollectorChestLocation(Collector) : GetActorLocation();
	SetActorLocation(AbsorbWorldOrigin);

	// 隐藏球体核心，保留拖尾与爆发光环/火花完成华丽收尾
	if (CoreMesh) CoreMesh->SetVisibility(false);
	if (AuraMesh) AuraMesh->SetVisibility(false);
	if (HaloPlane) HaloPlane->SetVisibility(false);
	if (OrbitalRingMesh) OrbitalRingMesh->SetVisibility(false);
	if (TrailComp) TrailComp->SetEmitting(false);

	// 激活胸口吸收冲击波光环
	if (BurstRingMesh)
	{
		BurstRingMesh->SetVisibility(true);
		BurstRingMesh->SetRelativeScale3D(FVector(ActiveStyle.BaseMeshScale * 1.4f));
		if (BurstMID)
		{
			BurstMID->SetScalarParameterValue(TEXT("Progress"), 0.0f);
		}
	}

	// 瞬间吸收点光闪烁，映亮角色胸甲
	if (OrbLight)
	{
		OrbLight->SetLightColor(ActiveStyle.CoreColor * 0.5f + ActiveStyle.RimColor * 0.5f);
		OrbLight->SetAttenuationRadius(ActiveStyle.LightRadius * 1.45f);
		OrbLight->SetIntensity(ActiveStyle.LightIntensity * 4.5f);
	}

	// 环绕光尘转为向四周炸裂的星屑火花
	for (FMoteOrbitData& M : Motes)
	{
		M.BurstPos = FVector::ZeroVector;
		FVector RandDir = FMath::VRand();
		RandDir.Z = FMath::Abs(RandDir.Z) * 0.65f + 0.15f;
		M.BurstVel = RandDir.GetSafeNormal() * FMath::FRandRange(220.0f, 440.0f);
	}

	// 播放对应资源音效（经验球：水晶五声音阶；金币：金属清脆连响）并结算入账
	ULootWorldSubsystem* LootSub = ULootWorldSubsystem::Get(this);
	if (PayloadType == EExpOrbPayloadType::Gold)
	{
		if (LootSub)
		{
			LootSub->NotifyGoldOrbAbsorbed(OrbTier, AbsorbWorldOrigin);
			if (ExpAmount > 0 && Collector)
			{
				LootSub->GrantGoldToPlayer(Collector, ExpAmount);
			}
		}
		// 在金币掉落点弹出“+xxx 金币”金色上浮淡出飘字（若掉落点已跑出屏幕视野则回落至角色胸口上方）
		if (ExpAmount > 0)
		{
			FVector PopUpLoc = HoverAnchorLoc + FVector(0.0f, 0.0f, 18.0f);
			if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
			{
				FVector2D ScreenPos = FVector2D::ZeroVector;
				if (!UGameplayStatics::ProjectWorldToScreen(PC, PopUpLoc, ScreenPos, true))
				{
					PopUpLoc = AbsorbWorldOrigin + FVector(0.0f, 0.0f, 36.0f);
				}
			}
			UDamagePopUpSubsystem::SpawnGoldPopUp(this, PopUpLoc, ExpAmount);
		}
		OnOrbAbsorbed(Collector, ExpAmount, OrbTier);
	}
	else
	{
		if (LootSub)
		{
			LootSub->NotifyExpOrbAbsorbed(OrbTier, AbsorbWorldOrigin);
		}
		OnOrbAbsorbed(Collector, ExpAmount, OrbTier);
		if (ExpAmount > 0 && Collector)
		{
			if (USkillProgressionSubsystem* SkillSub = USkillProgressionSubsystem::GetForActor(Collector))
			{
				SkillSub->AddSkillExp(ExpAmount);
			}
		}
	}
}

void AExpOrbActor::UpdateAbsorbingState(float DeltaTime, float TimeSec)
{
	StateElapsed += DeltaTime;
	constexpr float AbsorbFxDuration = 0.28f;
	const float Progress = FMath::Clamp(StateElapsed / AbsorbFxDuration, 0.0f, 1.0f);

	// 爆发环紧随玩家胸口，避免玩家奔跑时环留在原地
	if (APawn* Collector = AbsorbingCollector.Get())
	{
		SetActorLocation(GetCollectorChestLocation(Collector));
	}

	if (BurstRingMesh)
	{
		const float RingEase = 1.0f - FMath::Pow(1.0f - Progress, 2.4f);
		const float Scale = ActiveStyle.BaseMeshScale * FMath::Lerp(1.4f, 6.2f, RingEase);
		BurstRingMesh->SetRelativeScale3D(FVector(Scale, Scale, 1.0f));
		if (BurstMID)
		{
			BurstMID->SetScalarParameterValue(TEXT("Progress"), Progress);
		}
	}

	if (OrbLight)
	{
		const float FlashAlpha = FMath::Pow(1.0f - FMath::Clamp(StateElapsed / 0.19f, 0.0f, 1.0f), 2.2f);
		OrbLight->SetIntensity(ActiveStyle.LightIntensity * 4.5f * FlashAlpha);
	}

	if (StateElapsed >= AbsorbFxDuration)
	{
		Destroy();
	}
}

void AExpOrbActor::UpdateSparkMotes(float DeltaTime, float TimeSec, float ChargeAlpha)
{
	if (!SparkMotes || Motes.Num() == 0)
	{
		return;
	}

	if (OrbState == EExpOrbState::Absorbing)
	{
		const float Progress = FMath::Clamp(StateElapsed / 0.26f, 0.0f, 1.0f);
		const float ScaleMult = FMath::Max(0.0f, 1.0f - Progress * Progress);
		for (int32 i = 0; i < Motes.Num(); ++i)
		{
			FMoteOrbitData& M = Motes[i];
			M.BurstPos += M.BurstVel * DeltaTime;
			M.BurstVel *= FMath::Exp(-5.5f * DeltaTime);
			M.BurstVel.Z += 60.0f * DeltaTime; // 轻盈上扬
			const float S = M.Scale * 1.45f * ScaleMult;
			SparkMotes->UpdateInstanceTransform(i, FTransform(FRotator::ZeroRotator, M.BurstPos, FVector(S)), false, i == Motes.Num() - 1, true);
		}
		return;
	}

	const float OrbitSpeedBoost = FMath::Lerp(1.0f, 2.8f, ChargeAlpha);
	const float RadiusScale = FMath::Lerp(1.0f, 0.72f, ChargeAlpha);
	for (int32 i = 0; i < Motes.Num(); ++i)
	{
		FMoteOrbitData& M = Motes[i];
		M.Phase += M.Speed * OrbitSpeedBoost * DeltaTime;
		const float R = M.Radius * RadiusScale;
		const FVector LocalOrbit(FMath::Cos(M.Phase) * R, FMath::Sin(M.Phase) * R, 0.0f);
		const FRotator Tilt(M.TiltPitch, M.TiltYaw + TimeSec * 24.0f, 0.0f);
		const FVector Pos = Tilt.RotateVector(LocalOrbit);

		const float Twinkle = 0.78f + 0.38f * FMath::Sin(TimeSec * 9.0f + M.Phase * 2.0f);
		const float S = M.Scale * Twinkle * FMath::Lerp(1.0f, 1.35f, ChargeAlpha);
		SparkMotes->UpdateInstanceTransform(i, FTransform(FRotator::ZeroRotator, Pos, FVector(S)), false, i == Motes.Num() - 1, true);
	}
}

void AExpOrbActor::UpdateBillboardsAndMaterials(float DeltaTime, float TimeSec, float ChargeAlpha)
{
	// 让星芒辉光牌与吸收冲击环始终正对相机（BasicShapes/Plane 法线为 +Z）
	FVector CamLoc = FVector::ZeroVector;
	bool bHasCam = false;
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (PC->PlayerCameraManager)
		{
			CamLoc = PC->PlayerCameraManager->GetCameraLocation();
			bHasCam = true;
		}
	}

	HaloSpinAngle += DeltaTime * FMath::Lerp(22.0f, 110.0f, ChargeAlpha);
	RingSpinAngle += DeltaTime * FMath::Lerp(78.0f, 240.0f, ChargeAlpha);

	if (bHasCam)
	{
		const FVector ToCam = (CamLoc - GetActorLocation()).GetSafeNormal();
		if (!ToCam.IsNearlyZero())
		{
			const FQuat FaceCamQuat = FRotationMatrix::MakeFromZ(ToCam).ToQuat();
			if (HaloPlane && HaloPlane->IsVisible())
			{
				const FQuat SpinQuat(ToCam, FMath::DegreesToRadians(HaloSpinAngle));
				HaloPlane->SetWorldRotation(SpinQuat * FaceCamQuat);
			}
			if (BurstRingMesh && BurstRingMesh->IsVisible())
			{
				BurstRingMesh->SetWorldRotation(FaceCamQuat);
			}
		}
	}

	if (OrbitalRingMesh && OrbitalRingMesh->IsVisible())
	{
		// 倾斜旋进光环：俯仰缓慢摇曳 + 绕自身法线旋转
		const float WobblePitch = 30.0f + FMath::Sin(TimeSec * 1.9f + PhaseOffset) * 14.0f;
		const float WobbleRoll = 18.0f + FMath::Cos(TimeSec * 1.5f + PhaseOffset) * 12.0f;
		OrbitalRingMesh->SetRelativeRotation(FRotator(WobblePitch, RingSpinAngle, WobbleRoll));
	}

	if (CoreMID)
	{
		CoreMID->SetScalarParameterValue(TEXT("MagnetCharge"), ChargeAlpha);
	}
	if (AuraMID)
	{
		AuraMID->SetScalarParameterValue(TEXT("MagnetCharge"), ChargeAlpha);
	}
	if (HaloMID)
	{
		HaloMID->SetScalarParameterValue(TEXT("MagnetCharge"), ChargeAlpha);
	}
	if (RingMID)
	{
		RingMID->SetScalarParameterValue(TEXT("MagnetCharge"), ChargeAlpha);
	}
	if (OrbLight && OrbState != EExpOrbState::Absorbing)
	{
		const float BreathLight = 0.86f + 0.22f * FMath::Sin(TimeSec * HoverBobSpeed + PhaseOffset);
		OrbLight->SetIntensity(ActiveStyle.LightIntensity * BreathLight * FMath::Lerp(1.0f, 2.2f, ChargeAlpha));
	}
}

APawn* AExpOrbActor::ResolveCollectorPawn() const
{
	if (APawn* PreferredPawn = Cast<APawn>(PreferredCollector.Get()))
	{
		if (IsValid(PreferredPawn))
		{
			if (const ACombatCharacter* CombatPawn = Cast<ACombatCharacter>(PreferredPawn))
			{
				if (CombatPawn->IsAlive()) return PreferredPawn;
			}
			else
			{
				return PreferredPawn;
			}
		}
	}

	if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (const ACombatCharacter* CombatPawn = Cast<ACombatCharacter>(PlayerPawn))
		{
			return CombatPawn->IsAlive() ? PlayerPawn : nullptr;
		}
		return PlayerPawn;
	}
	return nullptr;
}

FVector AExpOrbActor::GetCollectorChestLocation(const AActor* Collector) const
{
	if (!IsValid(Collector))
	{
		return GetActorLocation();
	}

	if (const USkeletalMeshComponent* SkelMesh = Collector->FindComponentByClass<USkeletalMeshComponent>())
	{
		static const FName Spine02(TEXT("spine_02"));
		static const FName Spine01(TEXT("spine_01"));
		if (SkelMesh->DoesSocketExist(Spine02))
		{
			return SkelMesh->GetSocketLocation(Spine02);
		}
		if (SkelMesh->DoesSocketExist(Spine01))
		{
			return SkelMesh->GetSocketLocation(Spine01);
		}
	}
	return Collector->GetActorLocation() + FVector(0.0f, 0.0f, 22.0f);
}
