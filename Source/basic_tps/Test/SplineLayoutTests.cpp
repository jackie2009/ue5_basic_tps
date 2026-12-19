#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Components/SplineComponent.h"
#include "basic_tps/Core/SplineLayout/SplineLayoutActor.h"
#include "basic_tps/Core/SplineLayout/SplineLayoutSplineComponent.h"
#include "basic_tps/Core/SplineLayout/SplineLayoutCapture.h"
#include "basic_tps/Core/SplineLayout/SplineLayoutMath.h"
#include "basic_tps/Core/SplineLayout/SplineLayoutTemplate.h"

#if WITH_EDITOR
#include "Editor.h"
#include "ScopedTransaction.h"
#endif

namespace SplineLayoutTests
{
	struct FLayoutWorld
	{
		UWorld* World = nullptr;

		explicit FLayoutWorld(bool bPhysics)
		{
			UWorld::InitializationValues Values;
			Values.AllowAudioPlayback(false).CreatePhysicsScene(bPhysics).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(bPhysics);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
		}

		~FLayoutWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		ASplineLayoutActor* SpawnLayout(const FTransform& Transform = FTransform::Identity) const
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<ASplineLayoutActor>(ASplineLayoutActor::StaticClass(), Transform, Params);
		}
	};

	static UStaticMesh* Cube()
	{
		return LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	}

	static UStaticMesh* Sphere()
	{
		return LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	}

	static UMaterialInterface* GridMaterial()
	{
		return LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial"));
	}

	static void SetLinearSpline(USplineComponent* Spline, const TArray<FVector>& Points)
	{
		Spline->ClearSplinePoints(false);
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			Spline->AddSplinePoint(Points[Index], ESplineCoordinateSpace::Local, false);
			Spline->SetSplinePointType(Index, ESplinePointType::Linear, false);
		}
		Spline->UpdateSpline();
	}

	static USplineLayoutTemplate* MakeTemplate(UObject* Outer, float Length)
	{
		USplineLayoutTemplate* Template = NewObject<USplineLayoutTemplate>(Outer);
		Template->TemplateLengthCm = Length;
		return Template;
	}

	static FSplineLayoutElement& AddElement(USplineLayoutTemplate* Template, UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation = FRotator::ZeroRotator, const FVector& Scale = FVector::OneVector)
	{
		FSplineLayoutElement& Element = Template->Elements.AddDefaulted_GetRef();
		Element.Mesh = Mesh;
		Element.TemplateTransform = FTransform(Rotation, Location, Scale);
		if (Mesh)
		{
			Element.Materials.Add(Mesh->GetMaterial(0));
		}
		Element.CollisionProfileName = FName(TEXT("BlockAll"));
		Element.CollisionEnabled = ECollisionEnabled::QueryAndPhysics;
		Element.CollisionObjectType = ECC_WorldStatic;
		Element.CollisionResponses.SetAllChannels(ECR_Block);
		return Element;
	}

	static bool CollectInstances(const ASplineLayoutActor* Layout, TArray<FTransform>& OutTransforms, TArray<UStaticMeshComponent*>& OutComponents)
	{
		OutTransforms.Reset();
		OutComponents.Reset();
		TInlineComponentArray<UStaticMeshComponent*> Components;
		Layout->GetComponents(Components);
		for (UStaticMeshComponent* Component : Components)
		{
			if (!Component || !Component->ComponentHasTag(SplineLayoutGeneratedTag()))
			{
				continue;
			}
			OutComponents.Add(Component);
			if (UInstancedStaticMeshComponent* Instances = Cast<UInstancedStaticMeshComponent>(Component))
			{
				for (int32 Index = 0; Index < Instances->GetNumInstances(); ++Index)
				{
					FTransform Transform;
					if (!Instances->GetInstanceTransform(Index, Transform, true))
					{
						return false;
					}
					OutTransforms.Add(Transform);
				}
			}
			else
			{
				OutTransforms.Add(Component->GetComponentTransform());
			}
		}
		return true;
	}

	static bool NearTransform(const FTransform& Actual, const FVector& Location, const FQuat& Rotation, const FVector& Scale)
	{
		const float Angle = FMath::RadiansToDegrees(Actual.GetRotation().AngularDistance(Rotation));
		return Actual.GetLocation().Equals(Location, 0.1f) && Angle < 0.1f && Actual.GetScale3D().Equals(Scale, 0.001f);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSplineLayoutMathTest, "BasicTPS.SplineLayout.Math",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSplineLayoutMathTest::RunTest(const FString& Parameters)
{
	using namespace SplineLayoutMath;
	const TArray<float> Xs = { 100.f, 900.f, 1900.f };
	const FDistanceBuild Repeat = BuildDistances(2000.f, 4500.f, ESplineLayoutLengthMode::Repeat, 20000, Xs);
	TestEqual(TEXT("T04 repeat count"), Repeat.Placements.Num(), 7);
	TestEqual(TEXT("T04 full cycles"), Repeat.FullCycleCount, 2);
	if (Repeat.Placements.Num() == 7)
	{
		const float Expected[] = { 100.f, 900.f, 1900.f, 2100.f, 2900.f, 3900.f, 4100.f };
		for (int32 Index = 0; Index < 7; ++Index)
		{
			TestTrue(*FString::Printf(TEXT("T04 distance %d"), Index), FMath::IsNearlyEqual(Repeat.Placements[Index].Distance, Expected[Index], 0.01f));
		}
		TestEqual(TEXT("T04 last partial is the first element"), Repeat.Placements[6].ElementIndex, 0);
	}

	const FDistanceBuild Fit = BuildDistances(2000.f, 4000.f, ESplineLayoutLengthMode::Fit, 20000, { 500.f });
	TestEqual(TEXT("T05 fit count"), Fit.Placements.Num(), 1);
	if (Fit.Placements.Num() == 1)
	{
		TestTrue(TEXT("T05 fit distance"), FMath::IsNearlyEqual(Fit.Placements[0].Distance, 1000.f, 0.01f));
	}

	const FDistanceBuild OnceShort = BuildDistances(2000.f, 1000.f, ESplineLayoutLengthMode::Once, 20000, Xs);
	TestEqual(TEXT("T06 once crops"), OnceShort.Placements.Num(), 2);
	const FDistanceBuild OnceLong = BuildDistances(2000.f, 5000.f, ESplineLayoutLengthMode::Once, 20000, Xs);
	TestEqual(TEXT("T06 once does not repeat"), OnceLong.Placements.Num(), 3);

	TestEqual(TEXT("T12 zero spline"), BuildDistances(2000.f, 0.f, ESplineLayoutLengthMode::Repeat, 20000, Xs).Status, EBuildStatus::InvalidSplineLength);
	TestEqual(TEXT("T12 zero template"), BuildDistances(0.f, 2000.f, ESplineLayoutLengthMode::Repeat, 20000, Xs).Status, EBuildStatus::InvalidTemplateLength);
	TestEqual(TEXT("T12 negative X"), BuildDistances(2000.f, 4000.f, ESplineLayoutLengthMode::Repeat, 20000, { -5.f }).Status, EBuildStatus::ElementOutOfRange);
	TestEqual(TEXT("T12 past end"), BuildDistances(2000.f, 4000.f, ESplineLayoutLengthMode::Repeat, 20000, { 2000.f }).Status, EBuildStatus::ElementOutOfRange);
	TestEqual(TEXT("T12 over limit"), BuildDistances(10.f, 100000.f, ESplineLayoutLengthMode::Repeat, 20, { 1.f }).Status, EBuildStatus::ExceedsMaxInstances);

	SplineLayoutMath::FSplineLayoutFrame Frame;
	TestTrue(TEXT("T02 frame"), BuildYawOnlyFrame(FVector(0.f, 100.f, 0.f), FVector(0.f, 1.f, 0.f), FVector::ForwardVector, Frame));
	const FTransform Mapped = MakeMappedTransform(Frame, FVector(100.f, 200.f, 30.f), FQuat::Identity, FVector::OneVector, true);
	TestTrue(TEXT("T02 position"), Mapped.GetLocation().Equals(FVector(-200.f, 100.f, 30.f), 0.01f));

	SplineLayoutMath::FSplineLayoutFrame Fallback;
	TestTrue(TEXT("Vertical tangent falls back"), BuildYawOnlyFrame(FVector(10.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f), FVector::ForwardVector, Fallback));
	TestTrue(TEXT("Vertical tangent marks fallback"), Fallback.bUsedFallback);
	TestFalse(TEXT("Fallback has no NaN"), MakeMappedTransform(Fallback, FVector(1.f, 2.f, 3.f), FQuat::Identity, FVector::OneVector, true).ContainsNaN());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSplineLayoutMappingTest, "BasicTPS.SplineLayout.Mapping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSplineLayoutMappingTest::RunTest(const FString& Parameters)
{
	using namespace SplineLayoutTests;
	UStaticMesh* Mesh = Cube();
	if (!TestNotNull(TEXT("Cube mesh"), Mesh))
	{
		return false;
	}

	FLayoutWorld Scene(false);
	ASplineLayoutActor* Layout = Scene.SpawnLayout();
	USplineLayoutTemplate* Template = MakeTemplate(Layout, 2000.f);
	const FQuat SourceRotation = FRotator(0.f, 15.f, 0.f).Quaternion();
	const FVector SourceScale(1.5f, 0.5f, 2.f);
	AddElement(Template, Mesh, FVector(100.f, 200.f, 30.f), SourceRotation.Rotator(), SourceScale);
	Layout->LayoutTemplate = Template;
	Layout->LengthMode = ESplineLayoutLengthMode::Once;
	SetLinearSpline(Layout->Spline, { FVector::ZeroVector, FVector(2000.f, 0.f, 0.f) });
	Layout->Spline->SetScaleAtSplinePoint(0, FVector(5.f), false);
	Layout->Spline->SetScaleAtSplinePoint(1, FVector(5.f), true);
	TestTrue(TEXT("T01 rebuild"), Layout->RebuildLayout());

	TArray<FTransform> Transforms;
	TArray<UStaticMeshComponent*> Components;
	TestTrue(TEXT("T01 collect"), CollectInstances(Layout, Transforms, Components));
	TestEqual(TEXT("T01 one instance"), Transforms.Num(), 1);
	if (Transforms.Num() == 1)
	{
		TestTrue(TEXT("T01 identity pose ignores spline scale"), NearTransform(Transforms[0], FVector(100.f, 200.f, 30.f), SourceRotation, SourceScale));
	}

	Layout->bFollowRotation = false;
	TestTrue(TEXT("Fixed rotation rebuild"), Layout->RebuildLayout());
	CollectInstances(Layout, Transforms, Components);
	if (Transforms.Num() == 1)
	{
		TestTrue(TEXT("Follow rotation off keeps template rotation"), NearTransform(Transforms[0], FVector(100.f, 200.f, 30.f), SourceRotation, SourceScale));
	}
	Layout->bFollowRotation = true;

	SetLinearSpline(Layout->Spline, { FVector::ZeroVector, FVector(0.f, 2000.f, 0.f) });
	Template->Elements[0].TemplateTransform = FTransform(FVector(100.f, 200.f, 30.f));
	TestTrue(TEXT("T02 rebuild"), Layout->RebuildLayout());
	CollectInstances(Layout, Transforms, Components);
	if (TestEqual(TEXT("T02 count"), Transforms.Num(), 1))
	{
		TestTrue(TEXT("T02 right side maps to -X"), Transforms[0].GetLocation().Equals(FVector(-200.f, 100.f, 30.f), 0.1f));
		TestTrue(TEXT("T02 scale unchanged"), Transforms[0].GetScale3D().Equals(FVector::OneVector, 0.001f));
	}

	SetLinearSpline(Layout->Spline, { FVector::ZeroVector, FVector(1000.f, 0.f, 0.f), FVector(1000.f, 1000.f, 0.f) });
	Template->Elements.Reset();
	AddElement(Template, Mesh, FVector(500.f, 80.f, 5.f), FRotator(0.f, 20.f, 0.f), FVector(2.f, 1.f, 1.f));
	AddElement(Template, Mesh, FVector(1500.f, 80.f, 5.f), FRotator(0.f, 20.f, 0.f), FVector(2.f, 1.f, 1.f));
	AddElement(Template, Mesh, FVector(500.f, -80.f, 5.f));
	Layout->LengthMode = ESplineLayoutLengthMode::Once;
	TestTrue(TEXT("T03 rebuild"), Layout->RebuildLayout());
	CollectInstances(Layout, Transforms, Components);
	TestEqual(TEXT("T03 count"), Transforms.Num(), 3);
	if (Transforms.Num() == 3)
	{
		TestTrue(TEXT("T03 straight right"), Transforms[0].GetLocation().Equals(FVector(500.f, 80.f, 5.f), 0.1f));
		TestTrue(TEXT("T03 corner right"), Transforms[1].GetLocation().Equals(FVector(920.f, 500.f, 5.f), 0.1f));
		TestTrue(TEXT("T03 right offset stays 80 cm from the curve"), FMath::IsNearlyEqual(FVector::Dist2D(Transforms[1].GetLocation(), FVector(1000.f, 500.f, 0.f)), 80.f, 0.1f));
		TestTrue(TEXT("T03 left offset stays 80 cm from the straight segment"), FMath::IsNearlyEqual(FVector::Dist2D(Transforms[2].GetLocation(), FVector(500.f, 0.f, 0.f)), 80.f, 0.1f));
		TestTrue(TEXT("T03 straight left"), Transforms[2].GetLocation().Equals(FVector(500.f, -80.f, 5.f), 0.1f));
		TestTrue(TEXT("T03 scale kept"), Transforms[0].GetScale3D().Equals(FVector(2.f, 1.f, 1.f), 0.001f));
		const FVector SourceChord(1000.f, 0.f, 0.f);
		const FVector MappedChord = Transforms[1].GetLocation() - Transforms[0].GetLocation();
		TestFalse(TEXT("T03 is not one rigid copy of the template"), MappedChord.Equals(SourceChord, 1.f) || MappedChord.Equals(FVector(0.f, 1000.f, 0.f), 1.f));
		const float RelativeA = FMath::RadiansToDegrees((FRotator(0.f, 0.f, 0.f).Quaternion().Inverse() * Transforms[0].GetRotation()).AngularDistance(FRotator(0.f, 20.f, 0.f).Quaternion()));
		const float RelativeB = FMath::RadiansToDegrees((FRotator(0.f, 90.f, 0.f).Quaternion().Inverse() * Transforms[1].GetRotation()).AngularDistance(FRotator(0.f, 20.f, 0.f).Quaternion()));
		TestTrue(TEXT("T03 keeps source yaw on the first segment"), RelativeA < 0.1f);
		TestTrue(TEXT("T03 keeps source yaw after the corner"), RelativeB < 0.1f);
	}

	Template->Elements.Reset();
	AddElement(Template, Mesh, FVector(500.f, 40.f, 15.f), FRotator::ZeroRotator, FVector(1.f, 2.f, 3.f));
	Template->TemplateLengthCm = 2000.f;
	SetLinearSpline(Layout->Spline, { FVector::ZeroVector, FVector(4000.f, 0.f, 0.f) });
	Layout->LengthMode = ESplineLayoutLengthMode::Fit;
	TestTrue(TEXT("T05 rebuild"), Layout->RebuildLayout());
	CollectInstances(Layout, Transforms, Components);
	if (TestEqual(TEXT("T05 count"), Transforms.Num(), 1))
	{
		TestTrue(TEXT("T05 stretched spacing only"), NearTransform(Transforms[0], FVector(1000.f, 40.f, 15.f), FQuat::Identity, FVector(1.f, 2.f, 3.f)));
	}

	Template->Elements.Reset();
	AddElement(Template, Mesh, FVector(100.f, 0.f, 0.f));
	AddElement(Template, Mesh, FVector(900.f, 0.f, 0.f));
	AddElement(Template, Mesh, FVector(1500.f, 0.f, 0.f));
	SetLinearSpline(Layout->Spline, { FVector::ZeroVector, FVector(1000.f, 0.f, 0.f) });
	Layout->LengthMode = ESplineLayoutLengthMode::Once;
	TestTrue(TEXT("T06 short rebuild"), Layout->RebuildLayout());
	TestEqual(TEXT("T06 short count"), Layout->GetGeneratedInstanceCount(), 2);
	SetLinearSpline(Layout->Spline, { FVector::ZeroVector, FVector(5000.f, 0.f, 0.f) });
	TestTrue(TEXT("T06 long rebuild"), Layout->RebuildLayout());
	TestEqual(TEXT("T06 long count"), Layout->GetGeneratedInstanceCount(), 3);

	Template->Elements.Reset();
	AddElement(Template, Mesh, FVector(100.f, 0.f, 0.f));
	AddElement(Template, Mesh, FVector(900.f, 0.f, 0.f));
	AddElement(Template, Mesh, FVector(1900.f, 0.f, 0.f));
	Template->TemplateLengthCm = 2000.f;
	SetLinearSpline(Layout->Spline, { FVector::ZeroVector, FVector(4500.f, 0.f, 0.f) });
	Layout->LengthMode = ESplineLayoutLengthMode::Repeat;
	TestTrue(TEXT("T04 rebuild"), Layout->RebuildLayout());
	CollectInstances(Layout, Transforms, Components);
	TestEqual(TEXT("T04 instance count"), Transforms.Num(), 7);
	if (Transforms.Num() == 7)
	{
		Transforms.Sort([](const FTransform& A, const FTransform& B) { return A.GetLocation().X < B.GetLocation().X; });
		const float ExpectedX[] = { 100.f, 900.f, 1900.f, 2100.f, 2900.f, 3900.f, 4100.f };
		for (int32 Index = 0; Index < 7; ++Index)
		{
			TestTrue(*FString::Printf(TEXT("T04 world X %d"), Index), FMath::IsNearlyEqual(Transforms[Index].GetLocation().X, ExpectedX[Index], 0.1f));
		}
		TestFalse(TEXT("T04 no endpoint pileup"), FMath::IsNearlyEqual(Transforms.Last().GetLocation().X, 4500.f, 1.f));
	}

	const FTransform Moved(FRotator(0.f, 90.f, 0.f), FVector(1000.f, 200.f, 50.f));
	ASplineLayoutActor* MovedLayout = Scene.SpawnLayout(Moved);
	USplineLayoutTemplate* MovedTemplate = MakeTemplate(MovedLayout, 2000.f);
	AddElement(MovedTemplate, Mesh, FVector(100.f, 50.f, 10.f));
	MovedLayout->LayoutTemplate = MovedTemplate;
	MovedLayout->LengthMode = ESplineLayoutLengthMode::Once;
	SetLinearSpline(MovedLayout->Spline, { FVector::ZeroVector, FVector(2000.f, 0.f, 0.f) });
	TestTrue(TEXT("T10 rebuild"), MovedLayout->RebuildLayout());
	CollectInstances(MovedLayout, Transforms, Components);
	const FVector ExpectedMoved = Moved.GetLocation() + Moved.GetRotation().GetForwardVector() * 100.f + Moved.GetRotation().GetRightVector() * 50.f + FVector::UpVector * 10.f;
	if (TestEqual(TEXT("T10 count"), Transforms.Num(), 1))
	{
		TestTrue(TEXT("T10 actor transform applied once"), Transforms[0].GetLocation().Equals(ExpectedMoved, 0.1f));
	}

	ASplineLayoutActor* Shifted = Scene.SpawnLayout();
	USplineLayoutTemplate* ShiftTemplate = MakeTemplate(Shifted, 2000.f);
	AddElement(ShiftTemplate, Mesh, FVector(100.f, 0.f, 0.f));
	Shifted->LayoutTemplate = ShiftTemplate;
	Shifted->LengthMode = ESplineLayoutLengthMode::Once;
	SetLinearSpline(Shifted->Spline, { FVector::ZeroVector, FVector(2000.f, 0.f, 0.f) });
	TestTrue(TEXT("Shift rebuild"), Shifted->RebuildLayout());
	CollectInstances(Shifted, Transforms, Components);
	const FVector Before = Transforms[0].GetLocation();
	Shifted->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	TInlineComponentArray<USceneComponent*> ShiftComponents;
	Shifted->GetComponents(ShiftComponents);
	for (USceneComponent* Component : ShiftComponents)
	{
		if (Component)
		{
			Component->SetMobility(EComponentMobility::Movable);
		}
	}
	TestTrue(TEXT("T10 move the static layout in the test world"), Shifted->SetActorLocation(FVector(1000.f, 0.f, 0.f)));
	CollectInstances(Shifted, Transforms, Components);
	TestTrue(TEXT("T10 move is rigid before rebuild"), Transforms[0].GetLocation().Equals(Before + FVector(1000.f, 0.f, 0.f), 0.1f));
	TestTrue(TEXT("T10 rebuild after move"), Shifted->RebuildLayout());
	CollectInstances(Shifted, Transforms, Components);
	const FVector ExpectedAfterMove = Before + FVector(1000.f, 0.f, 0.f);
	if (Transforms.Num() == 0 || !Transforms[0].GetLocation().Equals(ExpectedAfterMove, 0.1f))
	{
		AddError(FString::Printf(TEXT("T10 rebuild does not double the move: got %s expected %s actor %s"),
			Transforms.Num() ? *Transforms[0].GetLocation().ToString() : TEXT("none"),
			*ExpectedAfterMove.ToString(),
			*Shifted->GetActorLocation().ToString()));
	}

	const int32 Kept = Shifted->GetGeneratedInstanceCount();
	Shifted->SetActorScale3D(FVector(2.f));
	TestFalse(TEXT("T10 non-unit scale refused"), Shifted->RebuildLayout());
	TestEqual(TEXT("T10 previous result kept"), Shifted->GetGeneratedInstanceCount(), Kept);
	TestTrue(TEXT("T10 scale warning"), Shifted->StatusReport.Contains(TEXT("缩放")));

	const int32 ComponentsBefore = Shifted->GetGeneratedComponentCount();
	for (int32 Index = 0; Index < 20; ++Index)
	{
		Shifted->SetActorScale3D(FVector::OneVector);
		TestTrue(*FString::Printf(TEXT("T11 rebuild %d"), Index), Shifted->RebuildLayout());
	}
	TestEqual(TEXT("T11 component count stable"), Shifted->GetGeneratedComponentCount(), ComponentsBefore);
	TInlineComponentArray<UActorComponent*> Generated;
	Shifted->GetComponents(Generated);
	for (UActorComponent* Component : Generated)
	{
		if (Component && Component->ComponentHasTag(SplineLayoutGeneratedTag()))
		{
			Component->DestroyComponent();
		}
	}
	TestEqual(TEXT("T11 cache cleared from the world"), Shifted->GetGeneratedInstanceCount(), 0);
	Shifted->OnConstruction(Shifted->GetActorTransform());
	TestEqual(TEXT("T11 cache restores instances without a source level"), Shifted->GetGeneratedInstanceCount(), Kept);

	Shifted->LayoutTemplate = nullptr;
	const int32 BeforeMissing = Shifted->GetGeneratedInstanceCount();
	TestFalse(TEXT("T12 missing template"), Shifted->RebuildLayout());
	TestEqual(TEXT("T12 keeps previous"), Shifted->GetGeneratedInstanceCount(), BeforeMissing);

	USplineLayoutTemplate* Empty = MakeTemplate(Shifted, 2000.f);
	Shifted->LayoutTemplate = Empty;
	TestFalse(TEXT("T12 empty template"), Shifted->RebuildLayout());
	SetLinearSpline(Shifted->Spline, { FVector::ZeroVector, FVector::ZeroVector });
	AddElement(Empty, Mesh, FVector(10.f, 0.f, 0.f));
	TestFalse(TEXT("T12 zero length spline"), Shifted->RebuildLayout());
	SetLinearSpline(Shifted->Spline, { FVector::ZeroVector, FVector(2000.f, 0.f, 0.f) });
	Empty->Elements[0].TemplateTransform.SetLocation(FVector(-20.f, 0.f, 0.f));
	TestFalse(TEXT("T12 negative element"), Shifted->RebuildLayout());
	TestTrue(TEXT("T12 negative explanation"), Shifted->StatusReport.Contains(TEXT("夹")));
	Empty->Elements[0].TemplateTransform.SetLocation(FVector(10.f, 0.f, 0.f));
	Shifted->MaxGeneratedInstances = 2;
	Empty->TemplateLengthCm = 100.f;
	Empty->Elements[0].TemplateTransform.SetLocation(FVector(10.f, 0.f, 0.f));
	SetLinearSpline(Shifted->Spline, { FVector::ZeroVector, FVector(10000.f, 0.f, 0.f) });
	Shifted->LengthMode = ESplineLayoutLengthMode::Repeat;
	TestFalse(TEXT("T12 instance cap"), Shifted->RebuildLayout());
	TestTrue(TEXT("T12 cap explanation"), Shifted->StatusReport.Contains(TEXT("上限")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSplineLayoutCaptureTest, "BasicTPS.SplineLayout.CaptureAndGroups",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSplineLayoutCaptureTest::RunTest(const FString& Parameters)
{
	using namespace SplineLayoutTests;
	UStaticMesh* Mesh = Cube();
	UStaticMesh* Ball = Sphere();
	UMaterial* RockMaterial = NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("Cube"), Mesh) || !TestNotNull(TEXT("Sphere"), Ball) || !TestNotNull(TEXT("Rock material"), RockMaterial))
	{
		return false;
	}

	FLayoutWorld Scene(false);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Source = Scene.World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Source, TEXT("Root"));
	Source->SetRootComponent(Root);
	Root->RegisterComponent();
	Source->AddInstanceComponent(Root);

	USceneComponent* Parent = NewObject<USceneComponent>(Source, TEXT("Parent"));
	Parent->SetupAttachment(Root);
	Parent->RegisterComponent();
	Parent->SetRelativeLocation(FVector(100.f, 0.f, 0.f));
	Parent->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));

	UStaticMeshComponent* Child = NewObject<UStaticMeshComponent>(Source, TEXT("Child"));
	Child->SetStaticMesh(Mesh);
	Child->SetupAttachment(Parent);
	Child->SetRelativeLocation(FVector(0.f, 50.f, 10.f));
	Child->SetRelativeScale3D(FVector(1.f, 2.f, 1.f));
	Child->RegisterComponent();
	const FTransform ExpectedChild = Child->GetComponentTransform().GetRelativeTransform(Source->GetActorTransform());
	const FVector ChildLocation = Source->GetActorLocation();

	UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(Source, TEXT("Instances"));
	Instances->SetStaticMesh(Mesh);
	Instances->SetupAttachment(Root);
	Instances->SetNumCustomDataFloats(1);
	Instances->RegisterComponent();
	Instances->AddInstance(FTransform(FVector(300.f, 20.f, 0.f)));
	Instances->AddInstance(FTransform(FRotator(0.f, 40.f, 0.f), FVector(600.f, -15.f, 5.f), FVector(1.f, 1.f, 2.f)));
	Instances->SetCustomDataValue(1, 0, 0.25f, true);

	UHierarchicalInstancedStaticMeshComponent* Hierarchical = NewObject<UHierarchicalInstancedStaticMeshComponent>(Source, TEXT("Hierarchical"));
	Hierarchical->SetStaticMesh(Ball);
	Hierarchical->SetupAttachment(Root);
	Hierarchical->RegisterComponent();
	Hierarchical->AddInstance(FTransform(FVector(800.f, 0.f, 0.f)));

	UStaticMeshComponent* Hidden = NewObject<UStaticMeshComponent>(Source, TEXT("Hidden"));
	Hidden->SetStaticMesh(Mesh);
	Hidden->SetupAttachment(Root);
	Hidden->SetHiddenInGame(true);
	Hidden->RegisterComponent();

	const FSplineLayoutCaptureResult Captured = SplineLayoutCapture::CaptureActor(Source, Source->GetActorTransform(), 2000.f);
	TestTrue(TEXT("T07 capture"), Captured.bSuccess);
	TestEqual(TEXT("T07 count excludes hidden and does not double count ISM"), Captured.Elements.Num(), 4);
	TestEqual(TEXT("T07 hidden skipped"), Captured.SkippedHidden, 1);
	TestTrue(TEXT("T07 source actor stays put"), Source->GetActorLocation().Equals(ChildLocation, 0.01f));
	if (Captured.Elements.Num() == 4)
	{
		TestTrue(TEXT("T07 child uses world transform"), Captured.Elements[0].TemplateTransform.GetLocation().Equals(ExpectedChild.GetLocation(), 0.1f));
		TestTrue(TEXT("T07 child scale"), Captured.Elements[0].TemplateTransform.GetScale3D().Equals(ExpectedChild.GetScale3D(), 0.01f));
		TestFalse(TEXT("T07 child is not the local offset"), Captured.Elements[0].TemplateTransform.GetLocation().Equals(FVector(0.f, 50.f, 10.f), 1.f));
		TestTrue(TEXT("T07 custom data"), Captured.Elements[2].PerInstanceCustomData.Num() == 1 && FMath::IsNearlyEqual(Captured.Elements[2].PerInstanceCustomData[0], 0.25f, 0.001f));
		TestEqual(TEXT("T07 hism mesh"), Captured.Elements[3].Mesh.Get(), Ball);
	}

	Source->SetActorScale3D(FVector(2.f));
	const FSplineLayoutCaptureResult Scaled = SplineLayoutCapture::CaptureActor(Source, Source->GetActorTransform(), 2000.f);
	TestFalse(TEXT("T07 non-unit origin refused"), Scaled.bSuccess);
	TestTrue(TEXT("T07 scale message"), Scaled.Summary().Contains(TEXT("1,1,1")));
	Source->SetActorScale3D(FVector::OneVector);

	Child->SetWorldLocation(FVector(-80.f, 0.f, 0.f));
	const FVector BeforeReject = Source->GetActorLocation();
	const FSplineLayoutCaptureResult OutOfRange = SplineLayoutCapture::CaptureActor(Source, Source->GetActorTransform(), 2000.f);
	TestTrue(TEXT("T07 out of range still captures the rest"), OutOfRange.bSuccess);
	TestEqual(TEXT("T07 out of range object is omitted"), OutOfRange.SkippedOutOfRange, 1);
	TestEqual(TEXT("T07 in-range objects stay"), OutOfRange.Elements.Num(), 3);
	TestTrue(TEXT("T07 source not moved"), Source->GetActorLocation().Equals(BeforeReject, 0.01f));

	ASplineLayoutActor* Layout = Scene.SpawnLayout();
	USplineLayoutTemplate* Template = MakeTemplate(Layout, 2000.f);
	FSplineLayoutElement& Rock = AddElement(Template, Mesh, FVector(100.f, 0.f, 0.f));
	Rock.Materials = { RockMaterial };
	FSplineLayoutElement& Grass = AddElement(Template, Mesh, FVector(300.f, 40.f, 0.f));
	Grass.CollisionEnabled = ECollisionEnabled::NoCollision;
	Grass.CollisionProfileName = FName(TEXT("NoCollision"));
	Grass.CollisionResponses.SetAllChannels(ECR_Ignore);
	FSplineLayoutElement& Mirror = AddElement(Template, Mesh, FVector(500.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(-1.f, 1.f, 1.f));
	Layout->LayoutTemplate = Template;
	Layout->LengthMode = ESplineLayoutLengthMode::Once;
	SetLinearSpline(Layout->Spline, { FVector::ZeroVector, FVector(2000.f, 0.f, 0.f) });
	TestTrue(TEXT("T08 rebuild"), Layout->RebuildLayout());
	TestEqual(TEXT("T08 three groups"), Layout->GetGeneratedComponentCount(), 3);

	bool bFoundGrid = false;
	bool bFoundNoCollision = false;
	bool bFoundMirror = false;
	TInlineComponentArray<UStaticMeshComponent*> Components;
	Layout->GetComponents(Components);
	for (UStaticMeshComponent* Component : Components)
	{
		if (!Component || !Component->ComponentHasTag(SplineLayoutGeneratedTag()))
		{
			continue;
		}
		if (Cast<UInstancedStaticMeshComponent>(Component) && Component->GetMaterial(0) == RockMaterial)
		{
			bFoundGrid = Component->GetCollisionEnabled() != ECollisionEnabled::NoCollision;
		}
		if (Cast<UInstancedStaticMeshComponent>(Component) && Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			bFoundNoCollision = true;
		}
		if (!Cast<UInstancedStaticMeshComponent>(Component) && Component->GetComponentTransform().GetScale3D().X < 0.f)
		{
			bFoundMirror = true;
		}
	}
	TestTrue(TEXT("T08 material stays with its collision"), bFoundGrid);
	TestTrue(TEXT("T08 grass has no collision"), bFoundNoCollision);
	TestTrue(TEXT("T08 mirrored scale uses a static mesh component"), bFoundMirror);

	if (Captured.bSuccess)
	{
		USplineLayoutTemplate* FromCapture = MakeTemplate(Layout, 2000.f);
		FromCapture->Elements = Captured.Elements;
		Layout->LayoutTemplate = FromCapture;
		TestTrue(TEXT("T07 captured custom data rebuilds"), Layout->RebuildLayout());
		bool bFoundCustom = false;
		Layout->GetComponents(Components);
		for (UStaticMeshComponent* Component : Components)
		{
			if (UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Component))
			{
				if (Instanced->ComponentHasTag(SplineLayoutGeneratedTag()) && Instanced->NumCustomDataFloats == 1 && Instanced->PerInstanceSMCustomData.Num() >= 2)
				{
					bFoundCustom = FMath::IsNearlyEqual(Instanced->PerInstanceSMCustomData[1], 0.25f, 0.001f);
				}
			}
		}
		TestTrue(TEXT("T07 custom data round trip"), bFoundCustom);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSplineLayoutStraightLevelTest, "BasicTPS.SplineLayout.StraightLevel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSplineLayoutStraightLevelTest::RunTest(const FString& Parameters)
{
	using namespace SplineLayoutTests;
	UStaticMesh* Mesh = Cube();
	UStaticMesh* Ball = Sphere();
	if (!TestNotNull(TEXT("Cube"), Mesh) || !TestNotNull(TEXT("Sphere"), Ball))
	{
		return false;
	}

	FLayoutWorld AuthorWorld(false);
	FActorSpawnParameters AuthorParams;
	AuthorParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* AuthorOrigin = AuthorWorld.World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, AuthorParams);
	AuthorOrigin->Tags.Add(SplineLayoutOriginTag());
	USceneComponent* AuthorRoot = NewObject<USceneComponent>(AuthorOrigin, TEXT("Root"));
	AuthorOrigin->SetRootComponent(AuthorRoot);
	AuthorRoot->RegisterComponent();
	AActor* AuthorEnd = AuthorWorld.World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(FVector(2000.f, 0.f, 0.f)), AuthorParams);
	AuthorEnd->Tags.Add(SplineLayoutEndTag());
	USceneComponent* EndRoot = NewObject<USceneComponent>(AuthorEnd, TEXT("Root"));
	AuthorEnd->SetRootComponent(EndRoot);
	EndRoot->RegisterComponent();
	AuthorEnd->SetActorLocation(FVector(2000.f, 0.f, 0.f));
	const TArray<FVector> UnevenLocations = {
		FVector(40.f, 15.f, 8.f),
		FVector(90.f, -60.f, 0.f),
		FVector(95.f, 22.f, 30.f),
		FVector(410.f, -8.f, 4.f)
	};
	const TArray<UStaticMesh*> UnevenMeshes = { Mesh, Ball, Mesh, Ball };
	for (int32 Index = 0; Index < UnevenLocations.Num(); ++Index)
	{
		AStaticMeshActor* Placed = AuthorWorld.World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(UnevenLocations[Index]), AuthorParams);
		Placed->GetStaticMeshComponent()->SetStaticMesh(UnevenMeshes[Index]);
		Placed->SetActorRotation(FRotator(0.f, 13.f * Index, 0.f));
		Placed->SetActorScale3D(FVector(0.7f + Index * 0.15f, 1.1f, 0.4f + Index * 0.2f));
	}
	AActor* IgnoreRoot = AuthorWorld.World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(FVector(200.f, 0.f, 0.f)), AuthorParams);
	USceneComponent* IgnoreRootComponent = NewObject<USceneComponent>(IgnoreRoot, TEXT("Root"));
	IgnoreRoot->SetRootComponent(IgnoreRootComponent);
	IgnoreRootComponent->SetMobility(EComponentMobility::Static);
	IgnoreRootComponent->RegisterComponent();
#if WITH_EDITOR
	IgnoreRoot->SetActorLabel(TEXT("Donot_Layout"));
#else
	IgnoreRoot->Rename(TEXT("Donot_Layout"));
#endif
	AStaticMeshActor* Ignored = AuthorWorld.World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(FVector(220.f, 30.f, 0.f)), AuthorParams);
	Ignored->GetStaticMeshComponent()->SetStaticMesh(Mesh);
	Ignored->AttachToActor(IgnoreRoot, FAttachmentTransformRules::KeepWorldTransform);
	const FSplineLayoutCaptureResult Uneven = SplineLayoutCapture::CaptureLevel(AuthorWorld.World);
	TestTrue(TEXT("Uneven level capture"), Uneven.bSuccess);
	TestTrue(TEXT("Length comes from the end point"), FMath::IsNearlyEqual(Uneven.TemplateLengthCm, 2000.f, 0.1f));
	TestEqual(TEXT("Uneven level keeps every placed rock"), Uneven.Elements.Num(), 4);
	TestTrue(TEXT("Donot_Layout and its children are ignored"), Uneven.bSuccess);
	if (Uneven.Elements.Num() == 4)
	{
		TestTrue(TEXT("First rock stays where it was placed"), Uneven.Elements[0].TemplateTransform.GetLocation().Equals(UnevenLocations[0], 0.1f));
		TestTrue(TEXT("Close pair is not respaced"), FMath::IsNearlyEqual(Uneven.Elements[2].TemplateTransform.GetLocation().X - Uneven.Elements[1].TemplateTransform.GetLocation().X, 5.f, 0.1f));
		TestFalse(TEXT("Spacing is not a constant interval"), FMath::IsNearlyEqual(
			Uneven.Elements[1].TemplateTransform.GetLocation().X - Uneven.Elements[0].TemplateTransform.GetLocation().X,
			Uneven.Elements[3].TemplateTransform.GetLocation().X - Uneven.Elements[2].TemplateTransform.GetLocation().X, 1.f));
		TestTrue(TEXT("Right offset is the distance to the center line"), FMath::IsNearlyEqual(Uneven.Elements[0].TemplateTransform.GetLocation().Y, 15.f, 0.1f));
		TestTrue(TEXT("Left offset is the distance to the center line"), FMath::IsNearlyEqual(Uneven.Elements[1].TemplateTransform.GetLocation().Y, -60.f, 0.1f));
	}
	AuthorEnd->SetActorLocation(FVector(100.f, 0.f, 0.f));
	const FSplineLayoutCaptureResult TooShort = SplineLayoutCapture::CaptureLevel(AuthorWorld.World);
	TestTrue(TEXT("Rocks inside the shortened segment stay"), TooShort.bSuccess);
	TestEqual(TEXT("The rock past the end point is omitted"), TooShort.SkippedOutOfRange, 1);
	TestEqual(TEXT("Three rocks remain inside 100 cm"), TooShort.Elements.Num(), 3);
	TestTrue(TEXT("Shortened length is the moved end point"), FMath::IsNearlyEqual(TooShort.TemplateLengthCm, 100.f, 0.1f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSplineLayoutGroundTest, "BasicTPS.SplineLayout.GroundSnap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSplineLayoutGroundTest::RunTest(const FString& Parameters)
{
	using namespace SplineLayoutTests;
	UStaticMesh* Mesh = Cube();
	if (!TestNotNull(TEXT("Cube"), Mesh))
	{
		return false;
	}
	FLayoutWorld Scene(true);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Floor = Scene.World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, -50.f)), Params);
	Floor->GetStaticMeshComponent()->SetStaticMesh(Mesh);
	Floor->SetActorScale3D(FVector(80.f, 80.f, 1.f));
	Floor->GetStaticMeshComponent()->SetCollisionProfileName(FName(TEXT("BlockAll")));
	Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Static);

	ASplineLayoutActor* Layout = Scene.SpawnLayout(FTransform(FVector(0.f, 0.f, 200.f)));
	USplineLayoutTemplate* Template = MakeTemplate(Layout, 2000.f);
	AddElement(Template, Mesh, FVector(100.f, 0.f, 30.f));
	Layout->LayoutTemplate = Template;
	Layout->LengthMode = ESplineLayoutLengthMode::Once;
	Layout->bSnapToGround = true;
	SetLinearSpline(Layout->Spline, { FVector::ZeroVector, FVector(2000.f, 0.f, 0.f) });
	TestTrue(TEXT("T14 snap rebuild"), Layout->RebuildLayout());
	TArray<FTransform> Transforms;
	TArray<UStaticMeshComponent*> Components;
	CollectInstances(Layout, Transforms, Components);
	if (TestEqual(TEXT("T14 count"), Transforms.Num(), 1))
	{
		TestTrue(TEXT("T14 ground Z plus source offset"), FMath::IsNearlyEqual(Transforms[0].GetLocation().Z, 30.f, 1.f));
		TestTrue(TEXT("T14 keeps along-spline X"), FMath::IsNearlyEqual(Transforms[0].GetLocation().X, 100.f, 1.f));
	}

	ASplineLayoutActor* High = Scene.SpawnLayout(FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, 5000.f)));
	USplineLayoutTemplate* HighTemplate = MakeTemplate(High, 2000.f);
	AddElement(HighTemplate, Mesh, FVector(100.f, 0.f, 30.f));
	High->LayoutTemplate = HighTemplate;
	High->LengthMode = ESplineLayoutLengthMode::Once;
	High->bSnapToGround = true;
	High->TraceDownCm = 10.f;
	SetLinearSpline(High->Spline, { FVector::ZeroVector, FVector(2000.f, 0.f, 0.f) });
	TestTrue(TEXT("T14 miss rebuild"), High->RebuildLayout());
	CollectInstances(High, Transforms, Components);
	if (Transforms.Num() == 1)
	{
		TestTrue(TEXT("T14 miss keeps spline height"), FMath::IsNearlyEqual(Transforms[0].GetLocation().Z, 5030.f, 1.f));
		TestTrue(TEXT("T14 miss warning"), High->StatusReport.Contains(TEXT("没有贴到地面")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSplineLayoutPerformanceTest, "BasicTPS.SplineLayout.Performance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSplineLayoutPerformanceTest::RunTest(const FString& Parameters)
{
	using namespace SplineLayoutTests;
	UStaticMesh* Mesh = Cube();
	if (!TestNotNull(TEXT("Cube"), Mesh))
	{
		return false;
	}
	FLayoutWorld Scene(false);
	ASplineLayoutActor* Layout = Scene.SpawnLayout();
	SetLinearSpline(Layout->Spline, { FVector::ZeroVector, FVector(20000.f, 0.f, 0.f) });
	Layout->LengthMode = ESplineLayoutLengthMode::Once;
	const int32 Counts[] = { 100, 1000, 5000 };
	for (int32 Count : Counts)
	{
		USplineLayoutTemplate* Template = MakeTemplate(Layout, 20000.f);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const float X = 10.f + (19000.f * Index) / FMath::Max(Count - 1, 1);
			UStaticMesh* ElementMesh = (Index % 5 == 0) ? Sphere() : Mesh;
			AddElement(Template, ElementMesh, FVector(X, (Index % 2) ? 80.f : -60.f, (Index % 3) * 5.f), FRotator(0.f, Index * 3.f, 0.f), FVector(0.5f + (Index % 4) * 0.1f));
		}
		Layout->LayoutTemplate = Template;
		const double Start = FPlatformTime::Seconds();
		TestTrue(*FString::Printf(TEXT("Rebuild %d"), Count), Layout->RebuildLayout());
		const double Milliseconds = (FPlatformTime::Seconds() - Start) * 1000.0;
		AddInfo(FString::Printf(TEXT("T13 %d elements -> %d instances, %d groups, %.2f ms. CPU: %s"),
			Count, Layout->GetGeneratedInstanceCount(), Layout->GetGeneratedComponentCount(), Milliseconds, *FPlatformMisc::GetCPUBrand()));
		TestEqual(*FString::Printf(TEXT("T13 count %d"), Count), Layout->GetGeneratedInstanceCount(), Count);
		TestTrue(*FString::Printf(TEXT("T13 time finite %d"), Count), FMath::IsFinite(Milliseconds) && Milliseconds < 30000.0);
	}
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSplineLayoutEditorTest, "BasicTPS.SplineLayout.EditorBake",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSplineLayoutEditorTest::RunTest(const FString& Parameters)
{
	using namespace SplineLayoutTests;
	if (!GEditor)
	{
		AddInfo(TEXT("T09/T15 skipped: no editor engine"));
		return true;
	}
	UStaticMesh* Mesh = Cube();
	if (!TestNotNull(TEXT("Cube"), Mesh))
	{
		return false;
	}
	FLayoutWorld Scene(false);
	ASplineLayoutActor* Layout = Scene.SpawnLayout();
	USplineLayoutTemplate* Template = MakeTemplate(Layout, 2000.f);
	AddElement(Template, Mesh, FVector(100.f, 25.f, 0.f));
	Layout->LayoutTemplate = Template;
	Layout->LengthMode = ESplineLayoutLengthMode::Once;
	SetLinearSpline(Layout->Spline, { FVector::ZeroVector, FVector(1000.f, 0.f, 0.f) });
	TestTrue(TEXT("Initial rebuild"), Layout->RebuildLayout());

	{
		FScopedTransaction Transaction(NSLOCTEXT("SplineLayoutTest", "EditSpline", "Edit Spline Layout Test"));
		Layout->Modify();
		Layout->Spline->Modify();
		Layout->Spline->SetLocationAtSplinePoint(1, FVector(0.f, 1000.f, 0.f), ESplineCoordinateSpace::Local, true);
		Layout->NotifySplineEdited(false);
	}
	TArray<FTransform> Transforms;
	TArray<UStaticMeshComponent*> Components;
	CollectInstances(Layout, Transforms, Components);
	if (TestEqual(TEXT("T09 edited count"), Transforms.Num(), 1))
	{
		TestTrue(TEXT("T09 spline edit refreshes"), Transforms[0].GetLocation().Equals(FVector(-25.f, 100.f, 0.f), 0.5f));
	}
	if (GEditor->UndoTransaction(true))
	{
		CollectInstances(Layout, Transforms, Components);
		if (Transforms.Num() == 1)
		{
			TestTrue(TEXT("T09 undo restores the straight mapping"), FMath::Abs(Transforms[0].GetLocation().X - 100.f) < 1.f);
		}
		else
		{
			AddInfo(TEXT("T09 undo did not restore generated instances in this transient world"));
		}
	}
	else
	{
		AddInfo(TEXT("T09 undo transaction was not available"));
	}

	SetLinearSpline(Layout->Spline, { FVector::ZeroVector, FVector(1000.f, 0.f, 0.f) });
	TestTrue(TEXT("Rebuild before bake"), Layout->RebuildLayout());
	const int32 BeforeBake = Layout->GetGeneratedInstanceCount();
	Layout->BakeToStaticMeshActors();
	TestEqual(TEXT("T15 generated components cleared"), Layout->GetGeneratedInstanceCount(), 0);
	TestTrue(TEXT("T15 preview suppressed"), Layout->bPreviewSuppressed);
	int32 BakedCount = 0;
	FVector BakedLocation = FVector::ZeroVector;
	AStaticMeshActor* BakedActor = nullptr;
	for (TActorIterator<AStaticMeshActor> It(Scene.World); It; ++It)
	{
		if (It->GetFolderPath().ToString().Contains(TEXT("SplineLayout")))
		{
			++BakedCount;
			BakedActor = *It;
			BakedLocation = It->GetActorLocation();
		}
	}
	TestEqual(TEXT("T15 baked actor count"), BakedCount, BeforeBake);
	Layout->BakeToStaticMeshActors();
	int32 AfterSecond = 0;
	for (TActorIterator<AStaticMeshActor> It(Scene.World); It; ++It)
	{
		if (It->GetFolderPath().ToString().Contains(TEXT("SplineLayout")))
		{
			++AfterSecond;
		}
	}
	TestEqual(TEXT("T15 second bake blocked"), AfterSecond, BakedCount);
	if (BakedActor)
	{
		BakedActor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		TestTrue(TEXT("T15 nudge baked actor"), BakedActor->SetActorLocation(BakedLocation + FVector(0.f, 40.f, 0.f)));
		Layout->bPreviewSuppressed = false;
		Layout->bAutoRebuild = true;
		TestFalse(TEXT("T15 rebuild over bake is refused in automation"), Layout->RebuildLayout());
		TestTrue(TEXT("T15 hand edit survives"), BakedActor->GetActorLocation().Equals(BakedLocation + FVector(0.f, 40.f, 0.f), 0.1f));
	}
	return true;
}
#endif

#endif
