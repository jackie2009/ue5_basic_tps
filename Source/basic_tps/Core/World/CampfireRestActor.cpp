#include "basic_tps/Core/World/CampfireRestActor.h"

#include "Components/SceneComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Loot/LootPickupActor.h"
#include "basic_tps/Core/World/StageFlow.h"

ACampfireRestActor::ACampfireRestActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.15f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	LabelWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("LabelWidget"));
	LabelWidget->SetupAttachment(Root);
	LabelWidget->SetRelativeLocation(FVector(0.0, 0.0, 145.0));
	LabelWidget->SetWidgetSpace(EWidgetSpace::Screen);
	LabelWidget->SetDrawAtDesiredSize(true);
	LabelWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	DisplayName = FText::FromString(TEXT("营地篝火"));
	InteractPrompt = FText::FromString(TEXT("休整（回血并刷新怪物）"));
}

void ACampfireRestActor::BeginPlay()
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

void ACampfireRestActor::RefreshLabel(bool bInRange)
{
	const int8 State = bInRange ? 1 : 0;
	if (!Label || LastInRange == State) return;
	LastInRange = State;

	const FString NameStr = DisplayName.IsEmpty() ? TEXT("营地篝火") : DisplayName.ToString();
	const FString PromptStr = InteractPrompt.IsEmpty() ? TEXT("休整") : InteractPrompt.ToString();
	Label->SetLabelData(
		bInRange ? FString::Printf(TEXT("%s   [F] %s"), *NameStr, *PromptStr) : NameStr,
		LabelColor,
		18);
	Label->SetHighlight(bInRange ? 1.0f : 0.0f);
}

void ACampfireRestActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const bool bCanPrompt = (!PC || !PC->bShowMouseCursor) && FindNearestInRange(GetWorld()) == this;
	RefreshLabel(bCanPrompt);
}

ACampfireRestActor* ACampfireRestActor::FindNearestInRange(const UWorld* World)
{
	const APawn* PlayerPawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!PlayerPawn) return nullptr;
	if (const ACombatCharacter* CombatChar = Cast<ACombatCharacter>(PlayerPawn); CombatChar && !CombatChar->IsAlive())
	{
		return nullptr;
	}

	ACampfireRestActor* Best = nullptr;
	float BestDistSq = MAX_flt;
	for (TActorIterator<ACampfireRestActor> It(World); It; ++It)
	{
		const float RadiusSq = FMath::Square(FMath::Max(80.0f, It->InteractRadius));
		const float DistSq = FVector::DistSquared2D(It->GetActorLocation(), PlayerPawn->GetActorLocation());
		if (DistSq <= RadiusSq && DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = *It;
		}
	}
	return Best;
}

bool ACampfireRestActor::TryInteract(UWorld* World)
{
	if (!World) return false;
	const APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	if (PC && PC->bShowMouseCursor)
	{
		return false;
	}
	ACampfireRestActor* Campfire = FindNearestInRange(World);
	if (!Campfire) return false;

	return UStageFlowSubsystem::RestAtCampfire(World);
}
