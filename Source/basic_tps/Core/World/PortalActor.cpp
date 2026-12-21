#include "basic_tps/Core/World/PortalActor.h"

#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "basic_tps/Core/Loot/LootPickupActor.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/TableData/MapBaseVo.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "basic_tps/Core/World/StageFlow.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

APortalActor::APortalActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(Root);
	Trigger->SetSphereRadius(110.0f);
	Trigger->SetRelativeLocation(FVector(0, 0, 110.0f));
	Trigger->SetCollisionProfileName(TEXT("Trigger"));

	Frame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frame"));
	Frame->SetupAttachment(Root);
	Frame->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Frame->SetCanEverAffectNavigation(true);

	Surface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Surface"));
	Surface->SetupAttachment(Root);
	Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Surface->SetCanEverAffectNavigation(false);
	Surface->CastShadow = false;

	LabelWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("LabelWidget"));
	LabelWidget->SetupAttachment(Root);
	LabelWidget->SetRelativeLocation(FVector(0, 0, 320.0f));
	LabelWidget->SetWidgetSpace(EWidgetSpace::Screen);
	LabelWidget->SetDrawAtDesiredSize(true);
	LabelWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

FText APortalActor::GetShownName() const
{
	if (!DisplayName.IsEmpty()) return DisplayName;
	if (TargetLevel.IsNull()) return FText::FromString(TEXT("（未设置目标）"));
	const FString AssetName = TargetLevel.GetAssetName();
	if (const UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::GetFromWorld(this))
	{
		if (const FMapBaseVo* MapVo = Tables->FindMapByLevelName(AssetName); MapVo && !MapVo->MapName.IsEmpty())
		{
			return FText::FromString(MapVo->MapName);
		}
	}
	return FText::FromString(AssetName);
}

void APortalActor::BeginPlay()
{
	Super::BeginPlay();
	if (LabelWidget)
	{
		if (ULootLabelWidget* W = CreateWidget<ULootLabelWidget>(GetWorld(), ULootLabelWidget::StaticClass()))
		{
			W->SetLabelData(GetShownName().ToString(), LabelColor, 18);
			LabelWidget->SetWidget(W);
		}
	}
	ArmedTime = GetWorld()->GetTimeSeconds() + ArmDelay;
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &APortalActor::HandleOverlap);
}

void APortalActor::HandleOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	const APawn* Pawn = Cast<APawn>(OtherActor);
	if (!Pawn || !Pawn->IsPlayerControlled()) return;
	if (GetWorld()->GetTimeSeconds() < ArmedTime) return;
	Travel();
}

void APortalActor::Travel()
{
	if (bTraveling || TargetLevel.IsNull()) return;
	bTraveling = true;
	if (bCarryHeroVitals)
	{
		if (UStageFlowSubsystem* Flow = UStageFlowSubsystem::Get(this))
		{
			Flow->StashHeroVitals(Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)));
		}
	}
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, TargetLevel);
}

void APortalActor::SetSurfaceMaterial(UMaterialInterface* Material)
{
	if (Surface && Material) Surface->SetMaterial(0, Material);
}
