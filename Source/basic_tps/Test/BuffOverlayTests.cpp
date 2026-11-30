#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "basic_tps/Core/Effect/BuffLogicBase.h"
#include "basic_tps/Core/Effect/BuffOverlayComponent.h"

namespace BuffOverlayTests
{
struct FTestWorld
{
	UWorld* World = nullptr;
	FTestWorld()
	{
		const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false)
			.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
		World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		World->SetBegunPlay(true);
	}
	~FTestWorld()
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
};

UMaterialInterface* OverlayParent(const UMeshComponent* Mesh)
{
	const UMaterialInterface* Overlay = Mesh->GetOverlayMaterial();
	const UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Overlay);
	return MID ? MID->Parent.Get() : const_cast<UMaterialInterface*>(Overlay);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBuffOverlayStackTest, "BasicTPS.Buff.OverlayStacksAndRestores",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBuffOverlayStackTest::RunTest(const FString& Parameters)
{
	using namespace BuffOverlayTests;
	UMaterialInterface* Original = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial"));
	UMaterialInterface* MatA = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial"));
	UMaterialInterface* MatB = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultDeferredDecalMaterial.DefaultDeferredDecalMaterial"));
	if (!TestNotNull(TEXT("Engine materials"), Original) || !MatA || !MatB) return false;

	FTestWorld Env;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Target = Env.World->SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	USkeletalMeshComponent* Body = NewObject<USkeletalMeshComponent>(Target, TEXT("Body"));
	Target->SetRootComponent(Body);
	Body->RegisterComponent();
	Body->SetOverlayMaterial(Original);

	auto SpawnEffect = [&](UMaterialInterface* Mat)
	{
		FActorSpawnParameters EffectParams = Params;
		EffectParams.Owner = Target;
		AActor* Effect = Env.World->SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator, EffectParams);
		UBuffOverlayComponent* Overlay = NewObject<UBuffOverlayComponent>(Effect);
		Overlay->OverlayMaterial = Mat;
		Overlay->RegisterComponent();
		return Effect;
	};

	AActor* A = SpawnEffect(MatA);
	TestTrue(TEXT("Buff A overlays the target"), OverlayParent(Body) == MatA);
	const UMaterialInstanceDynamic* MIDA = Cast<UMaterialInstanceDynamic>(Body->GetOverlayMaterial());
	float Intensity = -1.f;
	TestTrue(TEXT("Overlay starts faded out"), MIDA && MIDA->GetScalarParameterValue(TEXT("Intensity"), Intensity) && Intensity == 0.f);
	AActor* B = SpawnEffect(MatB);
	TestTrue(TEXT("Latest buff B shows on top"), OverlayParent(Body) == MatB);
	A->Destroy();
	TestTrue(TEXT("Removing A (under B) keeps B"), OverlayParent(Body) == MatB);
	B->Destroy();
	TestTrue(TEXT("Removing all buffs restores the original overlay"), Body->GetOverlayMaterial() == Original);

	A = SpawnEffect(MatA);
	B = SpawnEffect(MatB);
	B->Destroy();
	TestTrue(TEXT("Removing top buff B falls back to A"), OverlayParent(Body) == MatA);
	A->Destroy();
	TestTrue(TEXT("Then removing A restores the original overlay"), Body->GetOverlayMaterial() == Original);
	return true;
}

namespace BuffOverlayTests
{
bool CheckBuffEffectAsset(FAutomationTestBase& Test, const TCHAR* EffectClassPath, const TCHAR* BuffClassPath)
{
	UClass* EffectClass = LoadClass<AActor>(nullptr, EffectClassPath);
	if (!Test.TestNotNull(TEXT("Buff effect class loads"), EffectClass)) return false;
	UClass* BaseClass = LoadClass<AActor>(nullptr, TEXT("/Game/CombatActors/BuffEffect/BP_BuffEffect_Base.BP_BuffEffect_Base_C"));
	Test.TestTrue(TEXT("Effect derives from BP_BuffEffect_Base"), BaseClass && EffectClass->IsChildOf(BaseClass));

	FTestWorld Env;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Effect = Env.World->SpawnActor<AActor>(EffectClass, FTransform::Identity, Params);
	if (!Test.TestNotNull(TEXT("Effect spawns"), Effect)) return false;
	const UBuffOverlayComponent* Overlay = Effect->FindComponentByClass<UBuffOverlayComponent>();
	Test.TestTrue(TEXT("Has overlay material"), Overlay && Overlay->OverlayMaterial != nullptr);
	const UNiagaraComponent* Fx = Effect->FindComponentByClass<UNiagaraComponent>();
	Test.TestTrue(TEXT("Has particles"), Fx && Fx->GetAsset() != nullptr);

	const UClass* BuffClass = LoadClass<UBuffLogicBase>(nullptr, BuffClassPath);
	Test.TestTrue(TEXT("Buff logic uses this effect"), BuffClass && GetDefault<UBuffLogicBase>(const_cast<UClass*>(BuffClass))->buffEffectRes == EffectClass);
	return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBuffChillEffectAssetTest, "BasicTPS.Buff.ChillEffectAsset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBuffChillEffectAssetTest::RunTest(const FString& Parameters)
{
	return BuffOverlayTests::CheckBuffEffectAsset(*this,
		TEXT("/Game/CombatActors/BuffEffect/BP_BuffEffect_Chill.BP_BuffEffect_Chill_C"),
		TEXT("/Game/TableDataExtra/Buffs/BP_BFLG_Ice.BP_BFLG_Ice_C"));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBuffBurnEffectAssetTest, "BasicTPS.Buff.BurnEffectAsset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBuffBurnEffectAssetTest::RunTest(const FString& Parameters)
{
	return BuffOverlayTests::CheckBuffEffectAsset(*this,
		TEXT("/Game/CombatActors/BuffEffect/BP_BuffEffect_Fire.BP_BuffEffect_Fire_C"),
		TEXT("/Game/TableDataExtra/Buffs/BP_BFLG_Burn.BP_BFLG_Burn_C"));
}

#endif
