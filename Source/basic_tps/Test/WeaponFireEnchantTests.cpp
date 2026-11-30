#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/ItemDatabaseSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Equipment/EquipmentComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraComponent.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "basic_tps/Core/Presentation/WeaponFireEnchantComponent.h"
#include "basic_tps/Core/Presentation/WeaponFrostEnchantComponent.h"
#include "basic_tps/Core/Presentation/WeaponLightningEnchantComponent.h"

namespace WeaponFireTests
{
struct FWeaponFireTestEnv
{
	UWorld* World = nullptr;
	UGameInstance* GI = nullptr;

	FWeaponFireTestEnv()
	{
		GI = NewObject<UGameInstance>(GEngine);
		GI->Init();
		const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false)
			.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
		World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
		World->SetGameInstance(GI);
		FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
		Ctx.SetCurrentWorld(World);
		Ctx.OwningGameInstance = GI;
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		World->SetBegunPlay(true);
	}

	~FWeaponFireTestEnv()
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		GI->Shutdown();
	}
};

int32 CountComponents(const AActor* Actor, TSubclassOf<UActorComponent> Class)
{
	TArray<UActorComponent*> Found;
	Actor->GetComponents(Class, Found);
	return Found.Num();
}

void CheckProfile(FAutomationTestBase& Test, const FString& Label, const UMeshComponent* Mesh, const FWeaponFireProfileSettings& Settings)
{
	FWeaponFireProfile Profile;
	Test.TestTrue(Label + TEXT(": profile built"), UWeaponFireEnchantComponent::BuildFireProfile(Mesh, Settings, Profile));
	Test.TestTrue(Label + TEXT(": read real geometry"), Profile.bFromGeometry);
	Test.TestTrue(Label + TEXT(": has fire points"), Profile.Points.Num() > 0);
	Test.TestTrue(Label + TEXT(": respects MaxPoints"), Profile.Points.Num() <= Settings.MaxPoints);

	const FBox Box = Mesh->CalcBounds(FTransform::Identity).GetBox().ExpandBy(1.0);
	bool bAllInside = true;
	for (const FWeaponFirePoint& Point : Profile.Points) bAllInside &= Box.IsInside(Point.Location);
	Test.TestTrue(Label + TEXT(": fire points stay on the mesh"), bAllInside);

	const FVector Extent = Box.GetExtent();
	const double Longest = 2.0 * Extent.GetMax();
	Test.TestTrue(Label + TEXT(": profile spans the weapon length"), Profile.Length > 0.8 * (Longest - 2.0));
	Test.AddInfo(FString::Printf(TEXT("%s: %d points, length %.1f, axis %s, area %.0f cm2"),
		*Label, Profile.Points.Num(), Profile.Length, *Profile.MainAxis.ToCompactString(), Profile.SurfaceArea));
}

// Spawns System with the same scale the component applies to one point (component scale + User.FireScale)
// and returns the simulated bounds half-extent in cm.
double MeasureFxExtent(FAutomationTestBase& Test, UWorld* World, UNiagaraSystem* System, float Scale)
{
	UNiagaraComponent* Fx = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, FVector::ZeroVector, FRotator::ZeroRotator,
		FVector(Scale), false, true, ENCPoolMethod::None, false);
	if (!Fx) return -1.0;
	Fx->SetVariableFloat(TEXT("FireScale"), Scale);
	Fx->Activate(true);
	Fx->AdvanceSimulation(60, 1.f / 30.f);
	Fx->UpdateBounds();
	const double Extent = Fx->Bounds.BoxExtent.GetMax();
	if (const FNiagaraSystemInstance* Instance = Fx->GetSystemInstanceController() ? Fx->GetSystemInstanceController()->GetSystemInstance_Unsafe() : nullptr)
	{
		for (const FNiagaraEmitterInstanceRef& Emitter : Instance->GetEmitters())
		{
			if (Emitter->GetNumParticles() == 0) continue;
			// Emitter bounds are in component space, so world size = this * Scale.
			Test.AddInfo(FString::Printf(TEXT("  FireScale %.2f %s: %d particles, component-space half-extent %s"), Scale,
				*Emitter->GetEmitterHandle().GetName().ToString(), Emitter->GetNumParticles(), *Emitter->GetBounds().GetExtent().ToCompactString()));
		}
	}
	Fx->DestroyComponent();
	return Extent;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponFireProfileTest, "BasicTPS.WeaponFire.ProfileFollowsMesh",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWeaponFireProfileTest::RunTest(const FString& Parameters)
{
	using namespace WeaponFireTests;
	const FWeaponFireProfileSettings Settings;

	// 拉长的方块：主轴必须是拉长方向，点阵沿长轴展开
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("Engine cube"), Cube)) return false;
	UStaticMeshComponent* CubeComp = NewObject<UStaticMeshComponent>(GetTransientPackage());
	CubeComp->SetStaticMesh(Cube);
	CheckProfile(*this, TEXT("Cube"), CubeComp, Settings);

	const TCHAR* WeaponMeshes[] = {
		TEXT("/Game/MercenaryWarrior/Meshes/SM_greatsword.SM_greatsword"),
		TEXT("/Game/Items/AdvanceWeaponPack/Mesh/Weapon/two_handed_battle_axe/two_handed_battle_axe/StaticMeshes/two_handed_battle_axe.two_handed_battle_axe"),
		TEXT("/Game/Items/Weapons/Warhammer/medieval_steel_warhammer/StaticMeshes/medieval_steel_warhammer.medieval_steel_warhammer"),
	};
	for (const TCHAR* Path : WeaponMeshes)
	{
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path))
		{
			UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(GetTransientPackage());
			Comp->SetStaticMesh(Mesh);
			CheckProfile(*this, Mesh->GetName(), Comp, Settings);
			FWeaponFireProfile Profile;
			UWeaponFireEnchantComponent::BuildFireProfile(Comp, Settings, Profile);
			// Meshes can be authored diagonally (the axe), so check coverage instead of a fixed box axis.
			const double LongestSide = 2.0 * Mesh->GetBoundingBox().GetExtent().GetMax();
			TestTrue(Mesh->GetName() + TEXT(": main axis runs along the weapon"), Profile.Length >= 0.9 * LongestSide);
		}
		else
		{
			AddWarning(FString::Printf(TEXT("Weapon mesh not found, skipped: %s"), Path));
		}
	}

	const TCHAR* SkeletalMeshes[] = {
		TEXT("/Engine/EngineMeshes/SkeletalCube.SkeletalCube"),
		TEXT("/Game/Items/AdvanceWeaponPack/Mesh/Weapon/Assault/SK_C7_Assault_Xaxis.SK_C7_Assault_Xaxis"),
	};
	for (const TCHAR* Path : SkeletalMeshes)
	{
		if (USkeletalMesh* Skeletal = LoadObject<USkeletalMesh>(nullptr, Path))
		{
			USkeletalMeshComponent* Comp = NewObject<USkeletalMeshComponent>(GetTransientPackage());
			Comp->SetSkeletalMeshAsset(Skeletal);
			CheckProfile(*this, Skeletal->GetName(), Comp, Settings);
		}
		else
		{
			AddWarning(FString::Printf(TEXT("Skeletal mesh not found, skipped: %s"), Path));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponFireEquipmentTest, "BasicTPS.WeaponFire.FollowsEquipmentAffix",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWeaponFireEquipmentTest::RunTest(const FString& Parameters)
{
	using namespace WeaponFireTests;

	FItemInstance Probe;
	Probe.DynamicAttributes.Add(7015, 12);
	Probe.DynamicAttributes.Add(7003, 5);
	TestEqual(TEXT("Affix value reads AttrID from EquipType*1000+AttrID"), UWeaponFireEnchantComponent::GetItemAffixValue(Probe, EItemAffixAttr::ElementFire), 12);

	FWeaponFireTestEnv Env;
	UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(Env.World);
	if (!TestNotNull(TEXT("Item database"), DB)) return false;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APlayerController* PC = Env.World->SpawnActor<APlayerController>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	APawn* Hero = Env.World->SpawnActor<APawn>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	USceneComponent* HeroRoot = NewObject<USceneComponent>(Hero);
	Hero->SetRootComponent(HeroRoot);
	HeroRoot->RegisterComponent();
	UEquipmentComponent* Equipment = NewObject<UEquipmentComponent>(PC);
	Equipment->RegisterComponent();
	PC->Possess(Hero);

	AActor* Weapon = Env.World->SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Weapon, TEXT("StaticWeaponMesh"));
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Weapon->SetRootComponent(Mesh);
	Mesh->RegisterComponent();
	Weapon->AttachToActor(Hero, FAttachmentTransformRules::KeepRelativeTransform);
	TestEqual(TEXT("Weapon attached to hero"), Weapon->GetAttachParentActor(), static_cast<AActor*>(Hero));

	UWeaponFireEnchantComponent* Fire = NewObject<UWeaponFireEnchantComponent>(Weapon);
	Fire->RegisterComponent();
	TestTrue(TEXT("Component began play"), Fire->HasBegunPlay());
	TestFalse(TEXT("No weapon equipped -> no fire"), Fire->IsFireActive());

	FItemInstance Sword = DB->CreateInstance(201);
	if (!TestTrue(TEXT("Sword 201 exists"), Sword.IsValid())) return false;
	Sword.DynamicAttributes.Empty();
	Sword.DynamicAttributes.Add(static_cast<int32>(EEquipSlot::MainHand) * 1000 + static_cast<int32>(EItemAffixAttr::ElementFire), 20);
	FItemInstance Replaced;
	TestTrue(TEXT("Equip fire sword"), Equipment->Equip(Sword, EEquipSlot::MainHand, Replaced));

	TestTrue(TEXT("Fire affix lights the weapon"), Fire->IsFireActive());
	TestTrue(TEXT("Intensity scales with affix value"), FMath::IsNearlyEqual(Fire->GetFireIntensity(), FMath::Lerp(0.4f, 1.f, 0.5f), 1e-3f));
	const int32 Points = Fire->GetFireProfile().Points.Num();
	TestTrue(TEXT("Profile has points"), Points > 0);
	// Niagara refuses to spawn when the process can't render (-nullrhi).
	if (FApp::CanEverRender())
	{
		TestEqual(TEXT("One Niagara per fire point"), CountComponents(Weapon, UNiagaraComponent::StaticClass()), Points);
	}
	else
	{
		AddWarning(TEXT("-nullrhi: Niagara spawn not covered"));
	}
	TestEqual(TEXT("Fire light added"), CountComponents(Weapon, UPointLightComponent::StaticClass()), 1);

	FItemInstance Removed;
	TestTrue(TEXT("Unequip"), Equipment->Unequip(EEquipSlot::MainHand, Removed));
	TestFalse(TEXT("Unequipping puts the fire out"), Fire->IsFireActive());
	TestEqual(TEXT("Niagara removed"), CountComponents(Weapon, UNiagaraComponent::StaticClass()), 0);
	TestEqual(TEXT("Light removed"), CountComponents(Weapon, UPointLightComponent::StaticClass()), 0);

	Fire->SetForcedFire(true, 1.f);
	TestTrue(TEXT("Forced fire works without equipment"), Fire->IsFireActive());
	Fire->SetForcedFire(false);
	TestFalse(TEXT("Forced fire off"), Fire->IsFireActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponFireSystemSizeTest, "BasicTPS.WeaponFire.FireSystemFollowsFireScale",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWeaponFireSystemSizeTest::RunTest(const FString& Parameters)
{
	using namespace WeaponFireTests;
	if (!FApp::CanEverRender())
	{
		AddWarning(TEXT("-nullrhi: Niagara does not simulate, skipped"));
		return true;
	}
	const UWeaponFireEnchantComponent* Defaults = GetDefault<UWeaponFireEnchantComponent>();
	UNiagaraSystem* System = Defaults->FireSystem.LoadSynchronous();
	if (!TestNotNull(TEXT("Default FireSystem loads"), System)) return false;

	FWeaponFireTestEnv Env;
	const double Full = MeasureFxExtent(*this, Env.World, System, 1.f);
	// A ~100cm sword with the default 9 points gets ~11cm cells -> FireScale ~0.13.
	const double Sword = MeasureFxExtent(*this, Env.World, System, 0.13f);
	AddInfo(FString::Printf(TEXT("Fire half-extent: %.1f cm at FireScale 1, %.1f cm at FireScale 0.13"), Full, Sword));
	TestTrue(TEXT("Fire simulated"), Full > 0.0 && Sword > 0.0);
	TestTrue(TEXT("Fire shrinks with FireScale"), Sword < 0.3 * Full);
	TestTrue(TEXT("Sword-sized fire point stays small"), Sword < 40.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponFrostEquipmentTest, "BasicTPS.WeaponFire.FrostFollowsIceAffix",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWeaponFrostEquipmentTest::RunTest(const FString& Parameters)
{
	using namespace WeaponFireTests;
	FWeaponFireTestEnv Env;
	UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(Env.World);
	if (!TestNotNull(TEXT("Item database"), DB)) return false;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APlayerController* PC = Env.World->SpawnActor<APlayerController>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	APawn* Hero = Env.World->SpawnActor<APawn>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	USceneComponent* HeroRoot = NewObject<USceneComponent>(Hero);
	Hero->SetRootComponent(HeroRoot);
	HeroRoot->RegisterComponent();
	UEquipmentComponent* Equipment = NewObject<UEquipmentComponent>(PC);
	Equipment->RegisterComponent();
	PC->Possess(Hero);

	AActor* Weapon = Env.World->SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Weapon, TEXT("StaticWeaponMesh"));
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Weapon->SetRootComponent(Mesh);
	Mesh->RegisterComponent();
	Weapon->AttachToActor(Hero, FAttachmentTransformRules::KeepRelativeTransform);

	UWeaponFireEnchantComponent* Fire = NewObject<UWeaponFireEnchantComponent>(Weapon);
	Fire->RegisterComponent();
	UWeaponFrostEnchantComponent* Frost = NewObject<UWeaponFrostEnchantComponent>(Weapon);
	Frost->RegisterComponent();

	auto EquipWithAffix = [&](EItemAffixAttr Attr, int32 Value)
	{
		FItemInstance Sword = DB->CreateInstance(201);
		Sword.DynamicAttributes.Empty();
		Sword.DynamicAttributes.Add(static_cast<int32>(EEquipSlot::MainHand) * 1000 + static_cast<int32>(Attr), Value);
		FItemInstance Replaced;
		return Sword.IsValid() && Equipment->Equip(Sword, EEquipSlot::MainHand, Replaced);
	};

	if (!TestTrue(TEXT("Equip ice sword"), EquipWithAffix(EItemAffixAttr::ElementIce, 40))) return false;
	TestTrue(TEXT("Ice affix enchants the weapon with frost"), Frost->IsFireActive());
	TestFalse(TEXT("Ice affix does not light fire"), Fire->IsFireActive());
	TestTrue(TEXT("Full ice affix -> full frost"), FMath::IsNearlyEqual(Frost->GetFireIntensity(), 1.f, 1e-3f));
	if (FApp::CanEverRender())
	{
		TestEqual(TEXT("One frost Niagara per profile point"), CountComponents(Weapon, UNiagaraComponent::StaticClass()), Frost->GetFireProfile().Points.Num());
		TArray<UNiagaraComponent*> Fx;
		Weapon->GetComponents(Fx);
		const UNiagaraSystem* FrostSystem = Frost->FireSystem.LoadSynchronous();
		TestNotNull(TEXT("Frost Niagara asset loads"), FrostSystem);
		TestTrue(TEXT("Frost uses its own Niagara system"), Fx.Num() > 0 && Fx[0]->GetAsset() == FrostSystem);
	}
	TestEqual(TEXT("Frost light added"), CountComponents(Weapon, UPointLightComponent::StaticClass()), 1);
	TestNotNull(TEXT("Frost overlay material asset loads"), Frost->OverlayMaterial.Get());
	TestTrue(TEXT("Blade gets the frost glow overlay"), Mesh->GetOverlayMaterial() != nullptr);

	TestTrue(TEXT("Swap to fire sword"), EquipWithAffix(EItemAffixAttr::ElementFire, 40));
	TestFalse(TEXT("Fire sword clears frost"), Frost->IsFireActive());
	TestNull(TEXT("Frost overlay removed"), Mesh->GetOverlayMaterial());
	TestTrue(TEXT("Fire sword lights fire"), Fire->IsFireActive());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponFrostSystemSizeTest, "BasicTPS.WeaponFire.FrostSystemFollowsFireScale",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWeaponFrostSystemSizeTest::RunTest(const FString& Parameters)
{
	using namespace WeaponFireTests;
	if (!FApp::CanEverRender())
	{
		AddWarning(TEXT("-nullrhi: Niagara does not simulate, skipped"));
		return true;
	}
	UNiagaraSystem* System = GetDefault<UWeaponFrostEnchantComponent>()->FireSystem.LoadSynchronous();
	if (!TestNotNull(TEXT("Default frost system loads"), System)) return false;

	FWeaponFireTestEnv Env;
	const double Full = MeasureFxExtent(*this, Env.World, System, 1.f);
	const double Sword = MeasureFxExtent(*this, Env.World, System, 0.16f);
	AddInfo(FString::Printf(TEXT("Frost half-extent: %.1f cm at FireScale 1, %.1f cm at FireScale 0.16"), Full, Sword));
	TestTrue(TEXT("Frost simulated"), Full > 0.0 && Sword > 0.0);
	TestTrue(TEXT("Frost shrinks with FireScale"), Sword < 0.35 * Full);
	TestTrue(TEXT("Sword-sized frost point stays small"), Sword < 40.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponLightningEquipmentTest, "BasicTPS.WeaponFire.LightningFollowsLightningAffix",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWeaponLightningEquipmentTest::RunTest(const FString& Parameters)
{
	using namespace WeaponFireTests;
	FWeaponFireTestEnv Env;
	UItemDatabaseSubsystem* DB = Env.GI->GetSubsystem<UItemDatabaseSubsystem>();
	if (!TestNotNull(TEXT("Item database"), DB)) return false;

	FActorSpawnParameters Params;
	APlayerController* PC = Env.World->SpawnActor<APlayerController>(Params);
	APawn* Hero = Env.World->SpawnActor<APawn>(Params);
	USceneComponent* HeroRoot = NewObject<USceneComponent>(Hero);
	Hero->SetRootComponent(HeroRoot);
	HeroRoot->RegisterComponent();
	UEquipmentComponent* Equipment = NewObject<UEquipmentComponent>(PC);
	Equipment->RegisterComponent();
	PC->Possess(Hero);

	AActor* Weapon = Env.World->SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Weapon, TEXT("StaticWeaponMesh"));
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Weapon->SetRootComponent(Mesh);
	Mesh->RegisterComponent();
	Weapon->AttachToActor(Hero, FAttachmentTransformRules::KeepRelativeTransform);

	UWeaponLightningEnchantComponent* Lightning = NewObject<UWeaponLightningEnchantComponent>(Weapon);
	Lightning->RegisterComponent();

	auto EquipWithAffix = [&](EItemAffixAttr Attr, int32 Value)
	{
		FItemInstance Sword = DB->CreateInstance(201);
		Sword.DynamicAttributes.Empty();
		Sword.DynamicAttributes.Add(static_cast<int32>(EEquipSlot::MainHand) * 1000 + static_cast<int32>(Attr), Value);
		FItemInstance Replaced;
		return Sword.IsValid() && Equipment->Equip(Sword, EEquipSlot::MainHand, Replaced);
	};

	if (!TestTrue(TEXT("Equip lightning sword"), EquipWithAffix(EItemAffixAttr::ElementLightning, 40))) return false;
	TestTrue(TEXT("Lightning affix charges the weapon"), Lightning->IsFireActive());
	TestTrue(TEXT("Full lightning affix -> full intensity"), FMath::IsNearlyEqual(Lightning->GetFireIntensity(), 1.f, 1e-3f));
	if (FApp::CanEverRender())
	{
		TArray<UNiagaraComponent*> Fx;
		Weapon->GetComponents(Fx);
		TestEqual(TEXT("One lightning Niagara per profile point"), Fx.Num(), Lightning->GetFireProfile().Points.Num());
		const UNiagaraSystem* LightningSystem = Lightning->FireSystem.LoadSynchronous();
		TestNotNull(TEXT("Lightning Niagara asset loads"), LightningSystem);
		TestTrue(TEXT("Lightning uses its own Niagara system"), Fx.Num() > 0 && Fx[0]->GetAsset() == LightningSystem);
		TestTrue(TEXT("Arcs follow the blade orientation instead of staying upright"), Fx.Num() > 0 && !Fx[0]->IsUsingAbsoluteRotation());
	}
	TestEqual(TEXT("Lightning light added"), CountComponents(Weapon, UPointLightComponent::StaticClass()), 1);
	TestNull(TEXT("Lightning leaves the overlay slot free"), Mesh->GetOverlayMaterial());

	TestTrue(TEXT("Swap to ice sword"), EquipWithAffix(EItemAffixAttr::ElementIce, 40));
	TestFalse(TEXT("Ice sword clears lightning"), Lightning->IsFireActive());
	TestEqual(TEXT("Lightning Niagara removed"), CountComponents(Weapon, UNiagaraComponent::StaticClass()), 0);
	TestEqual(TEXT("Lightning light removed"), CountComponents(Weapon, UPointLightComponent::StaticClass()), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponLightningSystemSizeTest, "BasicTPS.WeaponFire.LightningSystemFollowsFireScale",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWeaponLightningSystemSizeTest::RunTest(const FString& Parameters)
{
	using namespace WeaponFireTests;
	if (!FApp::CanEverRender())
	{
		AddWarning(TEXT("-nullrhi: Niagara does not simulate, skipped"));
		return true;
	}
	UNiagaraSystem* System = GetDefault<UWeaponLightningEnchantComponent>()->FireSystem.LoadSynchronous();
	if (!TestNotNull(TEXT("Default lightning system loads"), System)) return false;

	// Arcs flash for a few frames at random intervals, so track the largest extent over two seconds.
	auto MeasureArcs = [&](UWorld* World, float Scale)
	{
		UNiagaraComponent* Fx = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, FVector::ZeroVector, FRotator::ZeroRotator,
			FVector(Scale), false, true, ENCPoolMethod::None, false);
		if (!Fx) return -1.0;
		Fx->SetVariableFloat(TEXT("FireScale"), Scale);
		Fx->SetVariableFloat(TEXT("Intensity"), 1.f);
		Fx->Activate(true);
		double MaxExtent = 0.0;
		for (int32 Step = 0; Step < 120; ++Step)
		{
			Fx->AdvanceSimulation(1, 1.f / 60.f);
			Fx->UpdateBounds();
			MaxExtent = FMath::Max(MaxExtent, Fx->Bounds.BoxExtent.GetMax());
		}
		Fx->DestroyComponent();
		return MaxExtent;
	};

	FWeaponFireTestEnv Env;
	const double Full = MeasureArcs(Env.World, 1.f);
	const double Sword = MeasureArcs(Env.World, 0.16f);
	AddInfo(FString::Printf(TEXT("Lightning half-extent: %.1f cm at FireScale 1, %.1f cm at FireScale 0.16"), Full, Sword));
	TestTrue(TEXT("Lightning simulated"), Full > 0.0 && Sword > 0.0);
	TestTrue(TEXT("Lightning shrinks with FireScale"), Sword < 0.35 * Full);
	TestTrue(TEXT("Sword-sized arcs stay modest"), Sword < 15.0);
	return true;
}

#endif
