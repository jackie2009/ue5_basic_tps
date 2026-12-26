#include "basic_tps/Core/Shop/ShopNpcActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Subsystem/ItemSystemUISubsystem.h"
#include "UObject/ConstructorHelpers.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Loot/LootPickupActor.h"
#include "basic_tps/Core/Shop/ShopSettings.h"

AShopNpcActor::AShopNpcActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.15f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	// 占位：1m × 1m × 1.8m 的方块，底面贴地
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		Body->SetStaticMesh(CubeMesh.Object);
	}
	Body->SetRelativeScale3D(FVector(0.8f, 0.8f, 1.8f));
	Body->SetRelativeLocation(FVector(0, 0, 90.f));
	Body->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Body->SetCanEverAffectNavigation(true);

	LabelWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("LabelWidget"));
	LabelWidget->SetupAttachment(Root);
	LabelWidget->SetRelativeLocation(FVector(0, 0, 230.f));
	LabelWidget->SetWidgetSpace(EWidgetSpace::Screen);
	LabelWidget->SetDrawAtDesiredSize(true);
	LabelWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

FText AShopNpcActor::GetShownName() const
{
	if (!DisplayName.IsEmpty()) return DisplayName;
	return StaticEnum<EShopType>()->GetDisplayNameTextByValue(static_cast<int64>(ShopType));
}

void AShopNpcActor::BeginPlay()
{
	Super::BeginPlay();
	if (LabelWidget)
	{
		Label = CreateWidget<ULootLabelWidget>(GetWorld(), ULootLabelWidget::StaticClass());
		if (Label)
		{
			LabelWidget->SetWidget(Label);
		}
	}
	RefreshLabel(false);
}

void AShopNpcActor::RefreshLabel(bool bInRange)
{
	const int8 State = bInRange ? 1 : 0;
	if (!Label || LastInRange == State) return;
	LastInRange = State;
	const FString Name = GetShownName().ToString();
	const TCHAR* Prompt = bUseTalkMenu ? TEXT("交谈") : TEXT("交易");
	Label->SetLabelData(bInRange ? FString::Printf(TEXT("%s   [F] %s"), *Name, Prompt) : Name, LabelColor, 18);
	Label->SetHighlight(bInRange ? 1.f : 0.f);
}

void AShopNpcActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* PC = bUseTalkMenu ? UGameplayStatics::GetPlayerController(this, 0) : nullptr;
	RefreshLabel((!PC || !PC->bShowMouseCursor) && FindNearestInRange(GetWorld()) == this);
}

AShopNpcActor* AShopNpcActor::FindNearestInRange(const UWorld* World)
{
	const APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!Pawn) return nullptr;
	if (const ACombatCharacter* Combat = Cast<ACombatCharacter>(Pawn); Combat && !Combat->IsAlive()) return nullptr;

	float BestDistSq = FMath::Square(GetDefault<UShopSettings>()->InteractRadius);
	AShopNpcActor* Best = nullptr;
	for (TActorIterator<AShopNpcActor> It(World); It; ++It)
	{
		const float DistSq = FVector::DistSquared2D(It->GetActorLocation(), Pawn->GetActorLocation());
		if (DistSq <= BestDistSq)
		{
			BestDistSq = DistSq;
			Best = *It;
		}
	}
	return Best;
}

static UItemSystemUISubsystem* GetMerchantUI(UWorld* World)
{
	APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	return LP ? LP->GetSubsystem<UItemSystemUISubsystem>() : nullptr;
}

bool AShopNpcActor::TryInteract(UWorld* World)
{
	UItemSystemUISubsystem* UI = GetMerchantUI(World);
	if (!UI) return false;
	if (UI->IsShopOpen())
	{
		UI->CloseShop();
		return true;
	}
	AShopNpcActor* Npc = FindNearestInRange(World);
	if (!Npc || Npc->bUseTalkMenu) return false;
	UI->OpenShop(Npc->ShopType, Npc);
	return true;
}

void AShopNpcActor::OpenTrade()
{
	UWorld* World = GetWorld();
	if (FindNearestInRange(World) != this) return;
	UItemSystemUISubsystem* UI = GetMerchantUI(World);
	if (UI && !UI->IsShopOpen()) UI->OpenShop(ShopType, this);
}
