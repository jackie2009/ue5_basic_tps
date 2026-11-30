#include "BuffOverlayComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

UBuffOverlayComponent::UBuffOverlayComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

AActor* UBuffOverlayComponent::GetBuffTarget() const
{
	const AActor* EffectActor = GetOwner();
	if (!EffectActor) return nullptr;
	if (AActor* BuffOwner = EffectActor->GetOwner()) return BuffOwner;
	return EffectActor->GetAttachParentActor();
}

void UBuffOverlayComponent::BeginPlay()
{
	Super::BeginPlay();
	ApplyOverlay();
}

void UBuffOverlayComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveOverlay();
	Super::EndPlay(EndPlayReason);
}

void UBuffOverlayComponent::ForEachActiveOnTarget(TFunctionRef<void(UBuffOverlayComponent*)> Fn) const
{
	const AActor* TargetActor = Target.Get();
	if (!TargetActor) return;
	// UBuffComponent spawns every buff effect with the buffed character as Owner, so its Children list holds them all.
	for (AActor* Child : TargetActor->Children)
	{
		if (!IsValid(Child)) continue;
		TInlineComponentArray<UBuffOverlayComponent*> Overlays(Child);
		for (UBuffOverlayComponent* Other : Overlays)
		{
			if (Other != this && Other->IsOverlayApplied() && Other->Target == Target) Fn(Other);
		}
	}
}

const UBuffOverlayComponent::FAppliedMesh* UBuffOverlayComponent::FindApplied(const UMeshComponent* Mesh) const
{
	return Applied.FindByPredicate([Mesh](const FAppliedMesh& Entry) { return Entry.Mesh.Get() == Mesh; });
}

UBuffOverlayComponent* UBuffOverlayComponent::FindOwnerOfOverlay(const UMeshComponent* Mesh) const
{
	UBuffOverlayComponent* Found = nullptr;
	const UMaterialInterface* Current = Mesh->GetOverlayMaterial();
	ForEachActiveOnTarget([&](UBuffOverlayComponent* Other)
	{
		if (Current && Other->OverlayInstance == Current && Other->FindApplied(Mesh)) Found = Other;
	});
	return Found;
}

UBuffOverlayComponent* UBuffOverlayComponent::FindLatestOtherActive() const
{
	UBuffOverlayComponent* Latest = nullptr;
	ForEachActiveOnTarget([&](UBuffOverlayComponent* Other)
	{
		if (!Latest || Other->ApplyTime >= Latest->ApplyTime) Latest = Other;
	});
	return Latest;
}

void UBuffOverlayComponent::ApplyOverlay()
{
	AActor* TargetActor = GetBuffTarget();
	if (!OverlayMaterial || !TargetActor || Applied.Num() > 0) return;
	Target = TargetActor;

	OverlayInstance = UMaterialInstanceDynamic::Create(OverlayMaterial, this);
	OverlayInstance->SetScalarParameterValue(TEXT("Intensity"), FadeInTime > 0.f ? 0.f : 1.f);
	if (const UWorld* World = GetWorld()) ApplyTime = World->GetTimeSeconds();

	TInlineComponentArray<UMeshComponent*> Meshes(TargetActor);
	for (UMeshComponent* Mesh : Meshes)
	{
		const bool bSkeletal = Mesh->IsA<USkeletalMeshComponent>();
		if (!bSkeletal && !(bIncludeStaticMeshes && Mesh->IsA<UStaticMeshComponent>())) continue;
		FAppliedMesh& Entry = Applied.AddDefaulted_GetRef();
		Entry.Mesh = Mesh;
		const UBuffOverlayComponent* Below = FindOwnerOfOverlay(Mesh);
		const FAppliedMesh* BelowEntry = Below ? Below->FindApplied(Mesh) : nullptr;
		Entry.Original = BelowEntry ? BelowEntry->Original : TWeakObjectPtr<UMaterialInterface>(Mesh->GetOverlayMaterial());
		Mesh->SetOverlayMaterial(OverlayInstance);
	}

	FadeElapsed = 0.f;
	SetComponentTickEnabled(FadeInTime > 0.f && Applied.Num() > 0);
}

void UBuffOverlayComponent::RemoveOverlay()
{
	if (Applied.Num() == 0) return;
	TArray<FAppliedMesh> Entries = MoveTemp(Applied);
	Applied.Reset();
	UBuffOverlayComponent* Fallback = FindLatestOtherActive();
	for (const FAppliedMesh& Entry : Entries)
	{
		UMeshComponent* Mesh = Entry.Mesh.Get();
		// Another buff overlay is on top of ours; it already inherited our Original.
		if (!Mesh || Mesh->GetOverlayMaterial() != OverlayInstance) continue;
		const bool bFallbackCoversMesh = Fallback && Fallback->FindApplied(Mesh);
		Mesh->SetOverlayMaterial(bFallbackCoversMesh ? Fallback->OverlayInstance.Get() : Entry.Original.Get());
	}
	SetComponentTickEnabled(false);
	OverlayInstance = nullptr;
	Target.Reset();
}

void UBuffOverlayComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	FadeElapsed += DeltaTime;
	const float Alpha = FadeInTime > 0.f ? FMath::Clamp(FadeElapsed / FadeInTime, 0.f, 1.f) : 1.f;
	if (OverlayInstance) OverlayInstance->SetScalarParameterValue(TEXT("Intensity"), Alpha);
	if (Alpha >= 1.f) SetComponentTickEnabled(false);
}
