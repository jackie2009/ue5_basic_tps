#include "basic_tps/Core/Loot/LootPickupActor.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Border.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/WidgetComponent.h"
#include "Data/ItemDatabaseSubsystem.h"
#include "Data/ItemSystemTypes.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Inventory/InventoryGridComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "basic_tps/Core/Loot/LootSettings.h"
#include "basic_tps/Core/Loot/LootWorldSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogLootPickup, Log, All);

namespace LootPickupFx
{
	static const TCHAR* AssetDir = TEXT("/Game/Items/Loots/Glyph");

	/** 圣光主色（模型本体），各品质共用 */
	static const FLinearColor HolyGold(1.0f, 0.58f, 0.16f, 1.0f);

	template <typename T>
	T* LoadDefault(const FString& Name)
	{
		const FString Path = FString::Printf(TEXT("%s/%s.%s"), AssetDir, *Name, *Name);
		return LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	float Smooth(float A, float B, float X)
	{
		const float T = FMath::Clamp((X - A) / FMath::Max(B - A, KINDA_SMALL_NUMBER), 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	float EaseOutBack(float T, float Overshoot = 1.9f)
	{
		const float C3 = Overshoot + 1.0f;
		const float U = T - 1.0f;
		return 1.0f + C3 * U * U * U + Overshoot * U * U;
	}

	float EaseOutCubic(float T) { const float U = 1.0f - T; return 1.0f - U * U * U; }
	float EaseInCubic(float T) { return T * T * T; }
}

// ============================================================ 名牌

void ULootLabelWidget::SetLabelData(const FString& InText, const FLinearColor& InColor, int32 InFontSize)
{
	CachedText = InText;
	CachedColor = InColor;
	CachedFontSize = InFontSize;
	ApplyLabelStyle();
	ApplyBorderStyle();
}

void ULootLabelWidget::SetHighlight(float InAlpha)
{
	InAlpha = FMath::Clamp(InAlpha, 0.0f, 1.0f);
	if (FMath::IsNearlyEqual(InAlpha, HighlightAlpha, 0.01f)) return;
	HighlightAlpha = InAlpha;
	ApplyBorderStyle();
}

void ULootLabelWidget::SetHovered(bool bInHovered)
{
	if (bHovered == bInHovered) return;
	bHovered = bInHovered;
	ApplyBorderStyle();
}

void ULootLabelWidget::ApplyBorderStyle()
{
	if (!RootBorder) return;
	if (bHovered)
	{
		FSlateBrush HoverBrush;
		HoverBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		HoverBrush.TintColor = FSlateColor(FLinearColor::White);
		HoverBrush.OutlineSettings.CornerRadii = FVector4(3.f, 3.f, 3.f, 3.f);
		HoverBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		HoverBrush.OutlineSettings.Width = 1.5f;
		HoverBrush.OutlineSettings.Color = FSlateColor(FLinearColor(CachedColor.R, CachedColor.G, CachedColor.B, 0.95f));
		RootBorder->SetBrush(HoverBrush);
		RootBorder->SetBrushColor(FLinearColor(CachedColor.R * 0.42f, CachedColor.G * 0.42f, CachedColor.B * 0.42f, 0.95f));
		return;
	}
	RootBorder->SetBrush(FSlateBrush());
	const FLinearColor Base(0.03f, 0.03f, 0.05f, 0.78f);
	const FLinearColor Lit(CachedColor.R * 0.30f, CachedColor.G * 0.30f, CachedColor.B * 0.30f, 0.92f);
	RootBorder->SetBrushColor(FMath::Lerp(Base, Lit, HighlightAlpha));
}

TSharedRef<SWidget> ULootLabelWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		RootBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("LootLabelBg"));
		LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("LootLabelText"));
		if (RootBorder && LabelText)
		{
			RootBorder->SetBrushColor(FLinearColor(0.03f, 0.03f, 0.05f, 0.78f));
			RootBorder->SetPadding(FMargin(8.f, 3.f));
			RootBorder->SetContent(LabelText);
			WidgetTree->RootWidget = RootBorder;
		}
	}
	ApplyLabelStyle();
	return Super::RebuildWidget();
}

void ULootLabelWidget::ApplyLabelStyle()
{
	if (!LabelText) return;
	LabelText->SetText(FText::FromString(CachedText));
	LabelText->SetColorAndOpacity(FSlateColor(CachedColor));
	FSlateFontInfo Font = LabelText->GetFont();
	Font.Size = CachedFontSize;
	LabelText->SetFont(Font);
}

// ============================================================ 掉落物

ALootPickupActor::ALootPickupActor()
{
	PrimaryActorTick.bCanEverTick = true;

	PickupSphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickupSphere"));
	PickupSphere->InitSphereRadius(70.0f);
	PickupSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PickupSphere->SetCollisionObjectType(ECC_WorldDynamic);
	PickupSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block); // 支持鼠标点击拾取
	RootComponent = PickupSphere;

	GlyphPivot = CreateDefaultSubobject<USceneComponent>(TEXT("GlyphPivot"));
	GlyphPivot->SetupAttachment(RootComponent);
	GlyphPivot->SetMobility(EComponentMobility::Movable);

	// 运行时要换模型、移动、缩放，必须是 Movable（UStaticMeshComponent 默认 Static，SetStaticMesh 会被拒绝）
	auto SetupFxMesh = [](UStaticMeshComponent* Comp)
	{
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCastShadow(false);
		Comp->SetReceivesDecals(false);
		Comp->bAffectDistanceFieldLighting = false;
		Comp->SetCanEverAffectNavigation(false);
	};

	GlyphMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GlyphMesh"));
	GlyphMesh->SetupAttachment(GlyphPivot);
	SetupFxMesh(GlyphMesh);
	GlyphMesh->TranslucencySortPriority = 2;

	SigilMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SigilMesh"));
	SigilMesh->SetupAttachment(RootComponent);
	SetupFxMesh(SigilMesh);
	SigilMesh->SetRelativeLocation(FVector(0.f, 0.f, 2.5f));
	SigilMesh->SetVisibility(false);
	SigilMesh->TranslucencySortPriority = 0;

	PillarMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PillarMesh"));
	PillarMesh->SetupAttachment(RootComponent);
	SetupFxMesh(PillarMesh);
	PillarMesh->SetVisibility(false);
	PillarMesh->TranslucencySortPriority = 1;

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(GlyphPivot);
	GlowLight->SetMobility(EComponentMobility::Movable);
	GlowLight->SetCastShadows(false);
	GlowLight->SetIntensityUnits(ELightUnits::Candelas);
	GlowLight->SetIntensity(0.0f);
	GlowLight->SetAttenuationRadius(200.0f);
	GlowLight->SetSourceRadius(18.0f);
	GlowLight->bUseInverseSquaredFalloff = false;
	GlowLight->LightFalloffExponent = 2.6f;
	GlowLight->SetLightColor(LootPickupFx::HolyGold);

	LabelWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("LabelWidgetComp"));
	LabelWidgetComp->SetupAttachment(RootComponent);
	LabelWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
	LabelWidgetComp->SetDrawAtDesiredSize(true);
	LabelWidgetComp->SetRelativeLocation(FVector(0.f, 0.f, 110.f));
	LabelWidgetComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 默认资产：每个实例的构造函数里都要赋值。
	// 蓝图子类生成实例时只拷贝“蓝图 CDO 与原生 CDO 不同”的属性，只在 CDO 上加载会让实例拿到空值。
	// 资产已被 CDO 引用常驻内存，这里的 LoadObject 只是按路径查找，开销很小。
	{
		using namespace LootPickupFx;
		struct FGlyphName { ELootGlyph Glyph; const TCHAR* Name; };
		static const FGlyphName GlyphNames[] = {
			{ ELootGlyph::Generic, TEXT("Generic") }, { ELootGlyph::Sword, TEXT("Sword") }, { ELootGlyph::Axe, TEXT("Axe") },
			{ ELootGlyph::Mace, TEXT("Mace") }, { ELootGlyph::Hammer, TEXT("Hammer") }, { ELootGlyph::Scepter, TEXT("Scepter") },
			{ ELootGlyph::Shield, TEXT("Shield") }, { ELootGlyph::Helmet, TEXT("Helmet") }, { ELootGlyph::Armor, TEXT("Armor") },
			{ ELootGlyph::Gloves, TEXT("Gloves") }, { ELootGlyph::Boots, TEXT("Boots") }, { ELootGlyph::Belt, TEXT("Belt") },
			{ ELootGlyph::Ring, TEXT("Ring") }, { ELootGlyph::Amulet, TEXT("Amulet") },
		};
		for (const FGlyphName& Entry : GlyphNames)
		{
			if (UStaticMesh* Mesh = LoadDefault<UStaticMesh>(FString(TEXT("SM_LootGlyph_")) + Entry.Name))
			{
				GlyphMeshes.Add(Entry.Glyph, Mesh);
			}
		}
		GlyphMaterial = LoadDefault<UMaterialInterface>(TEXT("M_LootGlyph"));
		SigilMaterial = LoadDefault<UMaterialInterface>(TEXT("M_LootSigil"));
		PillarMaterial = LoadDefault<UMaterialInterface>(TEXT("M_LootPillar"));
		LandSound = LoadDefault<USoundBase>(TEXT("SFX_Loot_Land"));
		RareLandSound = LoadDefault<USoundBase>(TEXT("SFX_Loot_LandRare"));
		PickupSound = LoadDefault<USoundBase>(TEXT("SFX_Loot_Pickup"));
		DenySound = LoadDefault<USoundBase>(TEXT("SFX_Loot_Deny"));

		if (UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
		{
			SigilMesh->SetStaticMesh(Plane);
		}
		if (UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
		{
			PillarMesh->SetStaticMesh(Cylinder);
		}
	}
}

UClass* ALootPickupActor::ResolvePickupClass(UClass* Override)
{
	if (Override && Override != ALootPickupActor::StaticClass() && Override->IsChildOf(ALootPickupActor::StaticClass()))
	{
		return Override;
	}
	if (const ULootSettings* Settings = GetDefault<ULootSettings>())
	{
		if (UClass* Configured = Settings->PickupActorClass.LoadSynchronous())
		{
			return Configured;
		}
		if (!Settings->PickupActorClass.IsNull())
		{
			UE_LOG(LogLootPickup, Warning, TEXT("通用掉落物蓝图加载失败：%s，改用默认掉落物"), *Settings->PickupActorClass.ToString());
		}
	}
	return ALootPickupActor::StaticClass();
}

FVector ALootPickupActor::FindGroundPoint(const UObject* WorldContext, const FVector& Origin, float AngleRad, float Radius, const AActor* IgnoredActor, float FallbackZOffset)
{
	const FVector Dir(FMath::Cos(AngleRad), FMath::Sin(AngleRad), 0.f);
	const FVector Candidate = Origin + Dir * Radius;

	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		return FVector(Candidate.X, Candidate.Y, Origin.Z + FallbackZOffset);
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(LootGroundTrace), false);
	auto IgnoreActorTree = [&Params](const AActor* ActorToIgnore)
	{
		if (!IsValid(ActorToIgnore))
		{
			return;
		}
		Params.AddIgnoredActor(ActorToIgnore);
		TArray<AActor*> AttachedActors;
		ActorToIgnore->GetAttachedActors(AttachedActors, true, true);
		Params.AddIgnoredActors(AttachedActors);
	};

	IgnoreActorTree(IgnoredActor);
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		IgnoreActorTree(*It);
	}
	for (TActorIterator<ALootPickupActor> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			Params.AddIgnoredActor(*It);
		}
	}

	const FVector Start = Candidate + FVector(0.f, 0.f, 180.f);
	const FVector End = Candidate - FVector(0.f, 0.f, 400.f);
	FHitResult Hit;
	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
		{
			break;
		}
		UPrimitiveComponent* HitComp = Hit.GetComponent();
		if (!HitComp)
		{
			break;
		}
		const ECollisionChannel ObjType = HitComp->GetCollisionObjectType();
		const AActor* HitActor = Hit.GetActor();
		const bool bShouldSkip = ObjType == ECC_Pawn
			|| ObjType == ECC_PhysicsBody
			|| ObjType == ECC_Vehicle
			|| (HitActor && (HitActor->IsA<APawn>() || HitActor->IsA<ALootPickupActor>()));
		if (!bShouldSkip)
		{
			return Hit.ImpactPoint + FVector(0.f, 0.f, 1.0f);
		}
		Params.AddIgnoredComponent(HitComp);
	}

	return FVector(Candidate.X, Candidate.Y, Origin.Z + FallbackZOffset);
}

ELootGlyph ALootPickupActor::ResolveGlyph(const UObject* WorldContext, const FLootDropResult& Result)
{
	if (Result.bIsGold || !Result.Item.IsValid())
	{
		return ELootGlyph::Generic;
	}
	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(WorldContext);
	const FItemBaseRow* Row = DB ? DB->Find(Result.Item.BaseID) : nullptr;
	if (!Row)
	{
		return ELootGlyph::Generic;
	}

	switch (static_cast<EEquipSlot>(Row->EquipType))
	{
	case EEquipSlot::MainHand:
	{
		// 底材 ID = 1 + 档次 + EquipType(2 位) + 变体：1 剑 / 2 斧 / 3 棍棒 / 4 钉头锤 / 5 战锤 / 6 权杖
		if (Row->ID >= 10000)
		{
			switch (Row->ID % 10)
			{
			case 1: return ELootGlyph::Sword;
			case 2: return ELootGlyph::Axe;
			case 3:
			case 4: return ELootGlyph::Mace;
			case 5: return ELootGlyph::Hammer;
			case 6: return ELootGlyph::Scepter;
			default: break;
			}
		}
		return Row->PhysType == static_cast<int32>(EWeaponPhysType::Blunt) ? ELootGlyph::Mace : ELootGlyph::Sword;
	}
	case EEquipSlot::SubHand: return ELootGlyph::Shield;
	case EEquipSlot::Head: return ELootGlyph::Helmet;
	case EEquipSlot::Body: return ELootGlyph::Armor;
	case EEquipSlot::Wrist: return ELootGlyph::Gloves;
	case EEquipSlot::Feet: return ELootGlyph::Boots;
	case EEquipSlot::Belt: return ELootGlyph::Belt;
	case EEquipSlot::Finger1:
	case EEquipSlot::Finger2: return ELootGlyph::Ring;
	case EEquipSlot::Neck: return ELootGlyph::Amulet;
	default: return ELootGlyph::Generic;
	}
}

void ALootPickupActor::BeginPlay()
{
	Super::BeginPlay();
	// 掉落物所有碰撞体均忽略相机避让及角色/物理体碰撞
	TArray<UPrimitiveComponent*> PrimComps;
	GetComponents<UPrimitiveComponent>(PrimComps);
	for (UPrimitiveComponent* Prim : PrimComps)
	{
		if (IsValid(Prim))
		{
			Prim->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			Prim->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			Prim->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		}
	}
	if (ULootWorldSubsystem* Sub = ULootWorldSubsystem::Get(this))
	{
		Sub->RegisterPickup(this);
	}
}

void ALootPickupActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULootWorldSubsystem* Sub = ULootWorldSubsystem::Get(this))
	{
		Sub->UnregisterPickup(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ALootPickupActor::InitializeLoot(const FLootDropResult& InDropResult, const FVector& InStartLocation, const FVector& InTargetLocation, float InArcHeight)
{
	DropResult = InDropResult;
	StartLoc = InStartLocation;
	GroundLoc = InTargetLocation;
	LaunchArcHeight = FMath::Max(40.0f, InArcHeight * 1.15f);
	Phase = EPhase::Launch;
	PhaseTime = 0.0f;
	bHasLanded = false;
	bPickedUp = false;

	// Actor 一开始就放在落点地面：法阵、光柱、名牌、拾取球都在这里，飞行只移动模型
	SetActorLocation(GroundLoc);
	SetActorRotation(FRotator::ZeroRotator);

	const FVector Travel = (GroundLoc - StartLoc) * FVector(1.f, 1.f, 0.f);
	TravelYaw = Travel.SizeSquared() > 1.0f ? Travel.Rotation().Yaw : FMath::FRandRange(0.f, 360.f);
	TumbleTurns = Travel.Size() > 130.0f ? 2.0f : 1.0f;
	SpinYaw = TravelYaw;
	BobPhase = FMath::FRandRange(0.f, TWO_PI);

	SetupVisuals();
	SetupLabelWidget();
	SetLabelOpacity(0.0f);
	TickLaunch(0.0f);
	ApplyCommon(0.0f);
	OnLootInitialized(DropResult);
}

FString ALootPickupActor::GetDisplayLabelText() const
{
	if (DropResult.bIsGold)
	{
		return FString::Printf(TEXT("%d 金币"), DropResult.GoldAmount);
	}
	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(this);
	if (DB && DropResult.Item.IsValid())
	{
		const FString Name = DB->GetItemDisplayName(DropResult.Item);
		if (DropResult.Item.Quality > 0)
		{
			return FString::Printf(TEXT("[%s] %s"), *UItemDatabaseSubsystem::GetQualityDisplayName(DropResult.Item.Quality), *Name);
		}
		return Name;
	}
	return TEXT("未知战利品");
}

FLinearColor ALootPickupActor::GetDisplayColor() const
{
	if (DropResult.bIsGold)
	{
		return FLinearColor(1.0f, 0.84f, 0.18f, 1.0f);
	}
	return UItemDatabaseSubsystem::GetQualityColor(DropResult.Item.Quality);
}

void ALootPickupActor::SetupVisuals()
{
	using namespace LootPickupFx;

	const int32 Quality = DropResult.bIsGold ? 0 : FMath::Clamp(DropResult.Item.Quality, 0, 4);
	AccentColor = Quality > 0 ? GetDisplayColor() : FLinearColor(1.0f, 0.60f, 0.18f, 1.0f);

	static const float PillarHeights[] = { 0.0f, 140.0f, 190.0f, 250.0f, 250.0f };
	static const float SigilScales[] = { 0.62f, 0.68f, 0.76f, 0.85f, 0.85f };
	PillarHeight = PillarHeights[Quality];
	SigilBaseScale = SigilScales[Quality];
	LightBase = 3.0f + 1.2f * Quality;

	// ---- 符号模型：按包围盒统一缩放并居中
	const ELootGlyph Glyph = ResolveGlyph(this, DropResult);
	UStaticMesh* Mesh = nullptr;
	if (const TObjectPtr<UStaticMesh>* Found = GlyphMeshes.Find(Glyph))
	{
		Mesh = *Found;
	}
	if (!Mesh)
	{
		if (const TObjectPtr<UStaticMesh>* Fallback = GlyphMeshes.Find(ELootGlyph::Generic))
		{
			Mesh = *Fallback;
		}
	}
	FBox LocalBox(FVector(-10.f), FVector(10.f));
	if (Mesh)
	{
		GlyphMesh->SetStaticMesh(Mesh);
		LocalBox = Mesh->GetBoundingBox();
	}
	else
	{
		UE_LOG(LogLootPickup, Warning, TEXT("掉落物符号模型缺失（%s），请运行 Scripts/Loot/setup_loot_glyph_assets.py"), *UEnum::GetValueAsString(Glyph));
	}
	const FVector Size = LocalBox.GetSize();
	GlyphScale = GlyphSize / FMath::Max3(Size.X, Size.Y, FMath::Max(Size.Z, 1.0f));
	GlyphHalfHeight = Size.Z * 0.5f * GlyphScale;
	GlyphHoverZ = GlyphHalfHeight + HoverClearance;
	GlyphMesh->SetRelativeScale3D(FVector(GlyphScale));
	GlyphMesh->SetRelativeLocation(-LocalBox.GetCenter() * GlyphScale);

	if (GlyphMaterial)
	{
		GlyphMID = UMaterialInstanceDynamic::Create(GlyphMaterial, this);
		GlyphMID->SetVectorParameterValue(TEXT("BaseColor"), HolyGold);
		GlyphMID->SetVectorParameterValue(TEXT("AccentColor"), AccentColor);
		GlyphMID->SetScalarParameterValue(TEXT("MinZ"), LocalBox.Min.Z);
		GlyphMID->SetScalarParameterValue(TEXT("MaxZ"), LocalBox.Max.Z);
		GlyphMID->SetScalarParameterValue(TEXT("Phase"), FMath::FRandRange(0.f, 10.f));
		GlyphMID->SetScalarParameterValue(TEXT("Intensity"), 1.0f + 0.12f * Quality);
		for (int32 i = 0; i < GlyphMesh->GetNumMaterials(); ++i)
		{
			GlyphMesh->SetMaterial(i, GlyphMID);
		}
	}

	// ---- 地面法阵
	if (SigilMaterial)
	{
		SigilMID = UMaterialInstanceDynamic::Create(SigilMaterial, this);
		SigilMID->SetVectorParameterValue(TEXT("Color"), AccentColor);
		SigilMID->SetVectorParameterValue(TEXT("BaseColor"), HolyGold);
		SigilMID->SetScalarParameterValue(TEXT("Appear"), 0.0f);
		SigilMID->SetScalarParameterValue(TEXT("Stamp"), 0.0f);
		SigilMesh->SetMaterial(0, SigilMID);
	}
	SigilMesh->SetVisibility(false);

	// ---- 光柱（模型底部对齐地面）
	if (PillarMaterial && PillarMesh->GetStaticMesh())
	{
		PillarMID = UMaterialInstanceDynamic::Create(PillarMaterial, this);
		const FBox PillarBox = PillarMesh->GetStaticMesh()->GetBoundingBox();
		PillarMID->SetVectorParameterValue(TEXT("Color"), AccentColor);
		PillarMID->SetScalarParameterValue(TEXT("MinZ"), PillarBox.Min.Z);
		PillarMID->SetScalarParameterValue(TEXT("MaxZ"), PillarBox.Max.Z);
		PillarMID->SetScalarParameterValue(TEXT("Intensity"), 0.0f);
		PillarMesh->SetMaterial(0, PillarMID);
	}
	PillarMesh->SetVisibility(false);

	GlowLight->SetLightColor(FMath::Lerp(HolyGold, AccentColor, Quality > 0 ? 0.55f : 0.0f));
	LabelWidgetComp->SetRelativeLocation(FVector(0.f, 0.f, GlyphHoverZ + GlyphHalfHeight + 26.0f));
}

void ALootPickupActor::SetupLabelWidget()
{
	if (!LabelWidgetComp) return;

	if (CustomLabelWidgetClass)
	{
		LabelWidgetComp->SetWidgetClass(CustomLabelWidgetClass);
		LabelWidgetComp->InitWidget();
		return;
	}

	UWorld* World = GetWorld();
	if (!World || World->IsNetMode(NM_DedicatedServer)) return;

	ULootLabelWidget* LabelWidget = CreateWidget<ULootLabelWidget>(World, ULootLabelWidget::StaticClass());
	if (!LabelWidget) return;

	const int32 FontSize = (!DropResult.bIsGold && DropResult.Item.Quality >= 3) ? 15 : 13;
	LabelWidget->SetLabelData(GetDisplayLabelText(), GetDisplayColor(), FontSize);
	LabelWidgetComp->SetWidget(LabelWidget);
}

void ALootPickupActor::SetLabelOpacity(float Alpha)
{
	if (FMath::IsNearlyEqual(Alpha, LabelAlpha, 0.002f)) return;
	LabelAlpha = Alpha;
	if (UUserWidget* W = LabelWidgetComp ? LabelWidgetComp->GetWidget() : nullptr)
	{
		W->SetRenderOpacity(Alpha);
		const float Pop = FMath::Lerp(0.82f, 1.0f, LootPickupFx::EaseOutBack(FMath::Clamp(Alpha, 0.f, 1.f), 2.4f));
		W->SetRenderScale(FVector2D(Pop, Pop));
	}
	LabelWidgetComp->SetVisibility(Alpha > 0.01f);
}

// ============================================================ 动画

void ALootPickupActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	PhaseTime += DeltaTime;
	TotalTime += DeltaTime;

	switch (Phase)
	{
	case EPhase::Launch: TickLaunch(DeltaTime); break;
	case EPhase::Settle: UpdateFocus(DeltaTime); TickSettle(DeltaTime); break;
	case EPhase::Idle: UpdateFocus(DeltaTime); TickIdle(DeltaTime); break;
	case EPhase::Collect: TickCollect(DeltaTime); break;
	}
	if (Phase == EPhase::Collect && PhaseTime >= CollectDuration)
	{
		Destroy();
		return;
	}
	ApplyCommon(DeltaTime);

	// 兜底：金币靠近自动拾取（正常金币走金币球）
	if (bHasLanded && !bPickedUp && DropResult.bIsGold && bAutoPickupGold)
	{
		if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			if (FVector::DistSquared(GetActorLocation(), PlayerPawn->GetActorLocation()) <= FMath::Square(AutoPickupRadius))
			{
				TryPickupBy(PlayerPawn);
			}
		}
	}
}

void ALootPickupActor::TickLaunch(float DeltaTime)
{
	using namespace LootPickupFx;
	const float A = LaunchDuration > KINDA_SMALL_NUMBER ? FMath::Clamp(PhaseTime / LaunchDuration, 0.0f, 1.0f) : 1.0f;

	// 落地时模型略微“插”进地面一点
	const float ContactZ = GlyphHalfHeight * 0.9f;
	const FVector Start = StartLoc - GroundLoc;
	const FVector End(0.f, 0.f, ContactZ);
	const float HAlpha = 1.0f - FMath::Pow(1.0f - A, 1.3f);
	FVector Pos = FMath::Lerp(Start, End, HAlpha);
	Pos.Z = FMath::Lerp(Start.Z, End.Z, A) + 4.0f * LaunchArcHeight * A * (1.0f - A);
	GlyphOffset = Pos;

	// 沿飞行方向翻滚，落地正好立直
	const float Tumble = TumbleTurns * 360.0f * (1.0f - FMath::Square(1.0f - A));
	GlyphRot = FRotator(-Tumble, TravelYaw, 0.0f);

	const float Grow = FMath::Lerp(0.3f, 1.0f, EaseOutBack(FMath::Clamp(A / 0.5f, 0.0f, 1.0f)));
	GlyphScale3D = FVector(Grow);

	if (GlyphMID)
	{
		GlyphMID->SetScalarParameterValue(TEXT("Reveal"), FMath::Lerp(0.3f, 1.05f, Smooth(0.0f, 0.8f, A)));
		GlyphMID->SetScalarParameterValue(TEXT("Flash"), FMath::Lerp(0.9f, 0.45f, A));
		GlyphMID->SetScalarParameterValue(TEXT("Opacity"), 1.0f);
	}

	// 落点处法阵提前淡淡显出，提示落点
	if (SigilMID)
	{
		const float Pre = Smooth(0.45f, 1.0f, A) * 0.35f;
		SigilMesh->SetVisibility(Pre > 0.01f);
		SigilMID->SetScalarParameterValue(TEXT("Appear"), Pre);
		SigilMID->SetScalarParameterValue(TEXT("Spin"), TotalTime * 1.4f);
		SigilMesh->SetRelativeScale3D(FVector(SigilBaseScale * FMath::Lerp(0.6f, 1.0f, A)));
	}
	GlowLight->SetIntensity(LightBase * FMath::Lerp(2.2f, 1.4f, A));

	if (A >= 1.0f && DeltaTime > 0.0f)
	{
		BeginLanding();
	}
}

void ALootPickupActor::BeginLanding()
{
	Phase = EPhase::Settle;
	PhaseTime = 0.0f;
	bHasLanded = true;
	SpinRate = 0.0f;
	SpinYaw = TravelYaw;
	SigilMesh->SetVisibility(SigilMID != nullptr);
	PillarMesh->SetVisibility(PillarMID != nullptr && PillarHeight > 0.0f);

	const bool bRare = !DropResult.bIsGold && DropResult.Item.Quality >= 2;
	if (USoundBase* Sound = (bRare && RareLandSound) ? RareLandSound.Get() : LandSound.Get())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GroundLoc, bRare ? 0.9f : 0.75f, FMath::FRandRange(0.97f, 1.03f));
	}
	OnLootLanded(DropResult);
}

void ALootPickupActor::TickSettle(float DeltaTime)
{
	using namespace LootPickupFx;
	const float U = PhaseTime;
	const float K = SettleDuration > KINDA_SMALL_NUMBER ? FMath::Clamp(U / SettleDuration, 0.0f, 1.0f) : 1.0f;

	// 插地后先顿住一瞬，再弹性浮起到悬浮高度（初速度为 0 的阻尼弹簧）
	const float ContactZ = GlyphHalfHeight * 0.9f;
	const float Rise = 1.0f - FMath::Exp(-5.0f * U) * (FMath::Cos(8.5f * U) + 0.588f * FMath::Sin(8.5f * U));
	const float BobWeight = Smooth(0.55f, 1.0f, K);
	BobPhase += 2.2f * DeltaTime;
	GlyphOffset = FVector(0.f, 0.f, FMath::Lerp(ContactZ, GlyphHoverZ, Rise) + BobWeight * BobAmplitude * FMath::Sin(BobPhase) + FocusAlpha * 6.0f);

	// 落地挤压回弹
	const float Q = FMath::Exp(-7.0f * U) * FMath::Cos(15.0f * U);
	const float Focus = 1.0f + 0.08f * FocusAlpha;
	GlyphScale3D = FVector(1.0f + 0.20f * Q, 1.0f + 0.20f * Q, 1.0f - 0.26f * Q) * Focus;

	SpinRate = IdleSpinSpeed * Smooth(0.15f, 1.0f, K);
	SpinYaw += SpinRate * DeltaTime;
	GlyphRot = FRotator(0.0f, SpinYaw, 5.0f * BobWeight * FMath::Sin(TotalTime * 1.3f));

	if (GlyphMID)
	{
		GlyphMID->SetScalarParameterValue(TEXT("Reveal"), 1.05f);
		GlyphMID->SetScalarParameterValue(TEXT("Flash"), 0.45f + 0.55f * FMath::Exp(-14.0f * U) - 0.45f * Smooth(0.0f, 0.6f, U));
		GlyphMID->SetScalarParameterValue(TEXT("Highlight"), FocusAlpha);
	}
	if (SigilMID)
	{
		SigilMID->SetScalarParameterValue(TEXT("Appear"), FMath::Lerp(0.35f, 1.0f, Smooth(0.0f, 0.12f, U)));
		SigilMID->SetScalarParameterValue(TEXT("Stamp"), FMath::Clamp(U / 0.6f, 0.0f, 1.0f));
		SigilMID->SetScalarParameterValue(TEXT("Highlight"), FocusAlpha);
		SigilMID->SetScalarParameterValue(TEXT("Spin"), TotalTime * FMath::Lerp(1.4f, 0.35f, K));
		SigilMesh->SetRelativeScale3D(FVector(SigilBaseScale * (1.0f + 0.35f * FMath::Exp(-6.0f * U))));
	}
	if (PillarMID && PillarHeight > 0.0f)
	{
		const float Grow = EaseOutCubic(FMath::Clamp(U / 0.45f, 0.0f, 1.0f));
		const float Width = 0.17f * (1.0f + 0.5f * FMath::Exp(-6.0f * U));
		const float MeshHeight = FMath::Max(1.0f, PillarMesh->GetStaticMesh() ? PillarMesh->GetStaticMesh()->GetBoundingBox().GetSize().Z : 100.0f);
		const float MinZ = PillarMesh->GetStaticMesh() ? PillarMesh->GetStaticMesh()->GetBoundingBox().Min.Z : -50.0f;
		const float ScaleZ = FMath::Max(0.01f, PillarHeight * Grow / MeshHeight);
		PillarMesh->SetRelativeScale3D(FVector(Width, Width, ScaleZ));
		PillarMesh->SetRelativeLocation(FVector(0.f, 0.f, -MinZ * ScaleZ));
		PillarMID->SetScalarParameterValue(TEXT("Intensity"), 1.0f + 2.5f * FMath::Exp(-4.0f * U));
	}
	GlowLight->SetIntensity(LightBase * (1.0f + 2.0f * FMath::Exp(-5.0f * U)) * (1.0f + 0.5f * FocusAlpha));

	SetLabelOpacity(Smooth(0.2f, 0.5f, U));

	if (K >= 1.0f)
	{
		Phase = EPhase::Idle;
		PhaseTime = 0.0f;
	}
}

void ALootPickupActor::TickIdle(float DeltaTime)
{
	SpinYaw += IdleSpinSpeed * (1.0f + 0.6f * FocusAlpha) * DeltaTime;
	BobPhase += 2.2f * DeltaTime;
	GlyphOffset = FVector(0.f, 0.f, GlyphHoverZ + BobAmplitude * FMath::Sin(BobPhase) + FocusAlpha * 6.0f);
	GlyphRot = FRotator(0.0f, SpinYaw, 5.0f * FMath::Sin(TotalTime * 1.3f));
	GlyphScale3D = FVector(1.0f + 0.08f * FocusAlpha);

	if (GlyphMID)
	{
		GlyphMID->SetScalarParameterValue(TEXT("Flash"), 0.0f);
		GlyphMID->SetScalarParameterValue(TEXT("Highlight"), FocusAlpha);
	}
	if (SigilMID)
	{
		SigilMID->SetScalarParameterValue(TEXT("Highlight"), FocusAlpha);
		SigilMID->SetScalarParameterValue(TEXT("Spin"), TotalTime * (0.35f + 0.5f * FocusAlpha));
	}
	if (PillarMID && PillarHeight > 0.0f)
	{
		PillarMID->SetScalarParameterValue(TEXT("Intensity"), 1.0f + 0.4f * FocusAlpha);
	}
	const float Breath = 1.0f + 0.15f * FMath::Sin(TotalTime * 2.4f);
	GlowLight->SetIntensity(LightBase * Breath * (1.0f + 0.5f * FocusAlpha));
	SetLabelOpacity(1.0f);
}

void ALootPickupActor::UpdateFocus(float DeltaTime)
{
	bool bMouseHovered = false;
	bool bFocused = false;
	if (ULootWorldSubsystem* Sub = ULootWorldSubsystem::Get(this))
	{
		const ALootPickupActor* Hovered = Sub->GetHoveredPickup();
		bMouseHovered = (Hovered == this);
		bFocused = bMouseHovered || (!Hovered && Sub->GetFocusedPickup() == this);
	}
	FocusAlpha = FMath::FInterpTo(FocusAlpha, bFocused ? 1.0f : 0.0f, DeltaTime, 10.0f);
	if (ULootLabelWidget* Label = Cast<ULootLabelWidget>(LabelWidgetComp ? LabelWidgetComp->GetWidget() : nullptr))
	{
		Label->SetHighlight(FocusAlpha);
		Label->SetHovered(bMouseHovered);
	}
}

void ALootPickupActor::BeginCollect()
{
	Phase = EPhase::Collect;
	PhaseTime = 0.0f;
	DenyTime = -1.0f;
	PickupSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetLabelOpacity(0.0f);

	// 普通品质平时没有光柱，拾取时也临时拉起一道
	if (PillarMID)
	{
		if (PillarHeight <= 0.0f) PillarHeight = 170.0f;
		PillarMesh->SetVisibility(true);
	}
	if (PickupSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, PickupSound, GetActorLocation() + GlyphOffset, 0.85f, FMath::FRandRange(0.98f, 1.02f));
	}
}

void ALootPickupActor::TickCollect(float DeltaTime)
{
	using namespace LootPickupFx;
	const float C = CollectDuration > KINDA_SMALL_NUMBER ? FMath::Clamp(PhaseTime / CollectDuration, 0.0f, 1.0f) : 1.0f;
	const float P1 = FMath::Clamp(C / 0.2f, 0.0f, 1.0f);           // 弹起提亮
	const float P2 = FMath::Clamp((C - 0.2f) / 0.8f, 0.0f, 1.0f);   // 拉成光线向上收走

	const float Pop = 1.0f + 0.22f * FMath::Sin(P1 * UE_HALF_PI);
	const float Thin = 1.0f - EaseInCubic(P2);
	const float Tall = 1.0f + 1.6f * P2 * P2;
	GlyphScale3D = FVector(Pop * Thin, Pop * Thin, Pop * Tall);
	GlyphOffset = FVector(0.f, 0.f, GlyphHoverZ + 8.0f * FMath::Sin(P1 * UE_HALF_PI) + 95.0f * EaseInCubic(P2));
	SpinYaw += (IdleSpinSpeed + 900.0f * P2) * DeltaTime;
	GlyphRot = FRotator(0.0f, SpinYaw, 0.0f);

	if (GlyphMID)
	{
		GlyphMID->SetScalarParameterValue(TEXT("Flash"), FMath::Lerp(0.2f, 1.0f, P1));
		GlyphMID->SetScalarParameterValue(TEXT("Highlight"), 1.0f);
		GlyphMID->SetScalarParameterValue(TEXT("Deny"), 0.0f);
		GlyphMID->SetScalarParameterValue(TEXT("Opacity"), 1.0f - Smooth(0.65f, 1.0f, P2));
	}
	if (SigilMID)
	{
		SigilMID->SetScalarParameterValue(TEXT("Appear"), 1.0f - Smooth(0.15f, 0.95f, C));
		SigilMID->SetScalarParameterValue(TEXT("Highlight"), 1.0f);
		SigilMID->SetScalarParameterValue(TEXT("Spin"), TotalTime * 0.35f + 6.0f * C * C);
		SigilMesh->SetRelativeScale3D(FVector(SigilBaseScale * (1.0f - 0.75f * EaseInCubic(C))));
	}
	if (PillarMID && PillarHeight > 0.0f && PillarMesh->GetStaticMesh())
	{
		const FBox Box = PillarMesh->GetStaticMesh()->GetBoundingBox();
		const float ScaleZ = PillarHeight * (1.0f + 0.6f * EaseOutCubic(C)) / FMath::Max(1.0f, Box.GetSize().Z);
		const float Width = 0.17f * (1.0f + 0.6f * FMath::Sin(P1 * UE_HALF_PI)) * (1.0f - 0.85f * P2);
		PillarMesh->SetRelativeScale3D(FVector(FMath::Max(0.01f, Width), FMath::Max(0.01f, Width), ScaleZ));
		PillarMesh->SetRelativeLocation(FVector(0.f, 0.f, -Box.Min.Z * ScaleZ));
		PillarMID->SetScalarParameterValue(TEXT("Intensity"), 3.5f * (1.0f - Smooth(0.5f, 1.0f, C)));
	}
	GlowLight->SetIntensity(LightBase * 3.0f * FMath::Sin(P1 * UE_HALF_PI) * (1.0f - P2));
}

void ALootPickupActor::ApplyCommon(float DeltaTime)
{
	FVector Offset = GlyphOffset;
	if (DenyTime >= 0.0f)
	{
		DenyTime += DeltaTime;
		const float D = FMath::Clamp(DenyTime / 0.45f, 0.0f, 1.0f);
		FVector Right = FVector::RightVector;
		if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			Right = FRotationMatrix(Cam->GetCameraRotation()).GetUnitAxis(EAxis::Y);
		}
		Offset += Right * FMath::Sin(DenyTime * 55.0f) * 5.0f * (1.0f - D);
		if (GlyphMID)
		{
			GlyphMID->SetScalarParameterValue(TEXT("Deny"), 1.0f - D);
		}
		if (D >= 1.0f)
		{
			DenyTime = -1.0f;
		}
	}
	GlyphPivot->SetRelativeLocationAndRotation(Offset, GlyphRot);
	GlyphPivot->SetRelativeScale3D(GlyphScale3D.ComponentMax(FVector(0.001f)));
}

void ALootPickupActor::PlayDeny()
{
	DenyTime = 0.0f;
	if (DenySound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DenySound, GetActorLocation() + GlyphOffset, 0.8f);
	}
}

// ============================================================ 拾取

void ALootPickupActor::NotifyActorOnClicked(FKey ButtonPressed)
{
	Super::NotifyActorOnClicked(ButtonPressed);
	if (bPickedUp || !bHasLanded) return;
	if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		TryPickupBy(PlayerPawn);
	}
}

UInventoryGridComponent* ALootPickupActor::FindOrCreatePlayerBag(APawn* Picker) const
{
	if (!Picker) return nullptr;

	// 优先与 ItemSystemUI 保持同一载体：APlayerController 上的 UInventoryGridComponent
	if (APlayerController* PC = Cast<APlayerController>(Picker->GetController()))
	{
		if (UInventoryGridComponent* Bag = PC->FindComponentByClass<UInventoryGridComponent>())
		{
			return Bag;
		}
		UInventoryGridComponent* NewBag = NewObject<UInventoryGridComponent>(PC, TEXT("ItemSystem_Bag"));
		if (NewBag)
		{
			NewBag->RegisterComponent();
			PC->AddInstanceComponent(NewBag);
			return NewBag;
		}
	}

	if (UInventoryGridComponent* PawnBag = Picker->FindComponentByClass<UInventoryGridComponent>())
	{
		return PawnBag;
	}
	return nullptr;
}

bool ALootPickupActor::TryPickupBy(APawn* Picker)
{
	if (bPickedUp || !Picker) return false;

	UInventoryGridComponent* Bag = FindOrCreatePlayerBag(Picker);
	if (!Bag)
	{
		UE_LOG(LogLootPickup, Warning, TEXT("拾取失败：找不到玩家背包组件 UInventoryGridComponent"));
		return false;
	}

	if (DropResult.bIsGold)
	{
		Bag->AddGold(DropResult.GoldAmount);
	}
	else
	{
		if (!DropResult.Item.IsValid()) return false;
		if (Bag->AddItem(DropResult.Item) < 0)
		{
			PlayDeny();
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 2.5f, FColor::Red, TEXT("背包空间不足，无法拾取！"));
			}
			return false;
		}
	}

	bPickedUp = true;
	OnLootPickedUp(Picker, DropResult);
	BeginCollect();
	return true;
}
