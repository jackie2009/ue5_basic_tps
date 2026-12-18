#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Targeting/CombatTargetFinder.h"

namespace CombatTargetFinderTests
{
struct FFinderScene
{
	UWorld* World;
	FFinderScene()
	{
		const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false)
			.CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
		World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		World->SetBegunPlay(true);
	}
	~FFinderScene()
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	ACombatCharacter* Character(const FVector& Location, ECombatFaction Faction)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Actor = World->SpawnActor<ACombatCharacter>(Location, FRotator::ZeroRotator, Params);
		Actor->CharacterDataComp->Faction = Faction;
		Actor->GetCharacterMovement()->DisableMovement();
		if (!Actor->HasActorBegunPlay()) Actor->DispatchBeginPlay();
		return Actor;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatTargetFinderRule, "BasicTPS.Targeting.ConeFinderRule",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCombatTargetFinderRule::RunTest(const FString& Parameters)
{
	// 目前规则：主角朝向 0.6 + 距离 0.3 + 镜头朝向 0.1
	TestTrue(TEXT("On-axis target beats slightly nearer off-axis target"),
		UCombatTargetFinder::ScoreTarget(0.5f, 0.0f) < UCombatTargetFinder::ScoreTarget(0.3f, 1.0f));
	TestTrue(TEXT("Same hero angle: nearer target wins"),
		UCombatTargetFinder::ScoreTarget(0.2f, 0.5f) < UCombatTargetFinder::ScoreTarget(0.8f, 0.5f));
	TestTrue(TEXT("Same distance: smaller hero angle wins"),
		UCombatTargetFinder::ScoreTarget(0.5f, 0.2f) < UCombatTargetFinder::ScoreTarget(0.5f, 0.8f));
	TestTrue(TEXT("Same distance and hero angle: camera-aligned target wins"),
		UCombatTargetFinder::ScoreTarget(0.5f, 0.5f, 0.1f) < UCombatTargetFinder::ScoreTarget(0.5f, 0.5f, 0.8f));

	float Distance = 0.f, Angle = 0.f;
	const FVector Forward(1, 0, 0);
	TestTrue(TEXT("Dead ahead inside range"), UCombatTargetFinder::IsInCone(FVector::ZeroVector, Forward, FVector(500, 0, 0), 500.f, 45.f, Distance, Angle));
	TestFalse(TEXT("Just beyond range"), UCombatTargetFinder::IsInCone(FVector::ZeroVector, Forward, FVector(501, 0, 0), 500.f, 45.f, Distance, Angle));
	TestTrue(TEXT("44 degrees is inside"), UCombatTargetFinder::IsInCone(FVector::ZeroVector, Forward, FVector(100, 96.5, 0), 500.f, 45.f, Distance, Angle));
	TestFalse(TEXT("46 degrees is outside"), UCombatTargetFinder::IsInCone(FVector::ZeroVector, Forward, FVector(100, 103.6, 0), 500.f, 45.f, Distance, Angle));
	TestFalse(TEXT("Behind is outside"), UCombatTargetFinder::IsInCone(FVector::ZeroVector, Forward, FVector(-200, 0, 0), 500.f, 45.f, Distance, Angle));
	TestTrue(TEXT("Height is ignored for range and angle"), UCombatTargetFinder::IsInCone(FVector::ZeroVector, Forward, FVector(300, 0, 900), 500.f, 45.f, Distance, Angle));
	TestTrue(TEXT("180 degrees means no angle limit"), UCombatTargetFinder::IsInCone(FVector::ZeroVector, Forward, FVector(-200, 0, 0), 500.f, 180.f, Distance, Angle));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatTargetFinderWorld, "BasicTPS.Targeting.ConeFinderPicksNearestHostile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCombatTargetFinderWorld::RunTest(const FString& Parameters)
{
	using namespace CombatTargetFinderTests;
	FFinderScene Scene;
	auto* Hero = Scene.Character(FVector::ZeroVector, ECombatFaction::Hero);
	auto* Straight = Scene.Character(FVector(400, 0, 0), ECombatFaction::Monster);   // 400cm, 0 deg
	auto* Diagonal = Scene.Character(FVector(300, 250, 0), ECombatFaction::Monster); // ~390cm, ~40 deg, nearer than Straight
	auto* Wide = Scene.Character(FVector(200, 300, 0), ECombatFaction::Monster);     // ~56 deg, out of cone
	auto* Far = Scene.Character(FVector(600, 0, 0), ECombatFaction::Monster);        // out of range
	auto* Pet = Scene.Character(FVector(100, 0, 0), ECombatFaction::Pet);            // allied
	auto* Dead = Scene.Character(FVector(150, 0, 0), ECombatFaction::Monster);
	Dead->CharacterDataComp->SetCurrentHP(0);

	TSet<AActor*> NoIgnore;
	ACombatCharacter* Picked = UCombatTargetFinder::FindBestHostileInCone(Hero, 500.f, 45.f, FVector::ZeroVector, NoIgnore);
	TestEqual(TEXT("Aligned hostile in cone beats slightly nearer off-axis one, allies / dead / out-of-cone / out-of-range skipped"), Picked, Straight);

	TSet<AActor*> Ignore;
	Ignore.Add(Straight);
	TestEqual(TEXT("Ignore set is honoured"), UCombatTargetFinder::FindBestHostileInCone(Hero, 500.f, 45.f, FVector::ZeroVector, Ignore), Diagonal);

	TestEqual(TEXT("Explicit forward overrides actor facing"),
		UCombatTargetFinder::FindBestHostileInCone(Hero, 500.f, 45.f, FVector(0, 1, 0), NoIgnore), Wide);
	TestEqual(TEXT("Narrow cone with longer range still picks the nearer of two aligned targets"),
		UCombatTargetFinder::FindBestHostileInCone(Hero, 700.f, 5.f, FVector(1, 0, 0), NoIgnore), Straight);
	TestNull(TEXT("Nothing in cone returns null"),
		UCombatTargetFinder::FindBestHostileInCone(Hero, 500.f, 45.f, FVector(-1, 0, 0), NoIgnore));
	(void)Far; (void)Pet;
	return true;
}
#endif
