#include "SplineLayoutActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "SplineLayoutCapture.h"
#include "SplineLayoutMath.h"
#include "SplineLayoutSplineComponent.h"
#include "SplineLayoutTemplate.h"

#if WITH_EDITOR
#include "Editor.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
#include "Misc/MessageDialog.h"
#include "ScopedTransaction.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogSplineLayout, Log, All);

namespace
{
	bool HasNegativeScale(const FVector& Scale)
	{
		return Scale.X < 0.f || Scale.Y < 0.f || Scale.Z < 0.f;
	}

	bool SameResponses(const FCollisionResponseContainer& A, const FCollisionResponseContainer& B)
	{
		for (int32 Channel = 0; Channel < ECC_MAX; ++Channel)
		{
			const ECollisionChannel CollisionChannel = static_cast<ECollisionChannel>(Channel);
			if (A.GetResponse(CollisionChannel) != B.GetResponse(CollisionChannel))
			{
				return false;
			}
		}
		return true;
	}

	bool SameLighting(const FLightingChannels& A, const FLightingChannels& B)
	{
		return A.bChannel0 == B.bChannel0 && A.bChannel1 == B.bChannel1 && A.bChannel2 == B.bChannel2;
	}

	bool CanShareGroup(const FSplineLayoutElement& Element, const FSplineLayoutGeneratedGroup& Group)
	{
		if (Element.Mesh != Group.Mesh || Element.Materials != Group.Materials)
		{
			return false;
		}
		if (Element.CollisionEnabled != Group.CollisionEnabled || Element.CollisionObjectType != Group.CollisionObjectType || Element.CollisionProfileName != Group.CollisionProfileName)
		{
			return false;
		}
		if (!SameResponses(Element.CollisionResponses, Group.CollisionResponses))
		{
			return false;
		}
		if (Element.bCastShadow != Group.bCastShadow || Element.bCastDynamicShadow != Group.bCastDynamicShadow || Element.bCastStaticShadow != Group.bCastStaticShadow || Element.bCastContactShadow != Group.bCastContactShadow)
		{
			return false;
		}
		if (Element.bReceivesDecals != Group.bReceivesDecals || Element.bVisible != Group.bVisible || Element.bRenderCustomDepth != Group.bRenderCustomDepth || Element.CustomDepthStencilValue != Group.CustomDepthStencilValue)
		{
			return false;
		}
		return SameLighting(Element.LightingChannels, Group.LightingChannels) && Element.PerInstanceCustomData.Num() == Group.NumCustomDataFloats;
	}

	void CopyGroupSettings(const FSplineLayoutElement& Element, FSplineLayoutGeneratedGroup& Group)
	{
		Group.Mesh = Element.Mesh;
		Group.Materials = Element.Materials;
		Group.CollisionEnabled = Element.CollisionEnabled;
		Group.CollisionObjectType = Element.CollisionObjectType;
		Group.CollisionProfileName = Element.CollisionProfileName;
		Group.CollisionResponses = Element.CollisionResponses;
		Group.bCastShadow = Element.bCastShadow;
		Group.bCastDynamicShadow = Element.bCastDynamicShadow;
		Group.bCastStaticShadow = Element.bCastStaticShadow;
		Group.bCastContactShadow = Element.bCastContactShadow;
		Group.bReceivesDecals = Element.bReceivesDecals;
		Group.bVisible = Element.bVisible;
		Group.LightingChannels = Element.LightingChannels;
		Group.bRenderCustomDepth = Element.bRenderCustomDepth;
		Group.CustomDepthStencilValue = Element.CustomDepthStencilValue;
		Group.NumCustomDataFloats = Element.PerInstanceCustomData.Num();
	}

	void ApplySurfaceSettings(UStaticMeshComponent* Component, const FSplineLayoutGeneratedGroup& Group)
	{
		Component->SetCollisionProfileName(Group.CollisionProfileName);
		Component->SetCollisionEnabled(Group.CollisionEnabled);
		Component->SetCollisionObjectType(Group.CollisionObjectType);
		Component->SetCollisionResponseToChannels(Group.CollisionResponses);
		Component->SetCastShadow(Group.bCastShadow);
		Component->bCastDynamicShadow = Group.bCastDynamicShadow;
		Component->bCastStaticShadow = Group.bCastStaticShadow;
		Component->bCastContactShadow = Group.bCastContactShadow;
		Component->SetReceivesDecals(Group.bReceivesDecals);
		Component->SetVisibility(Group.bVisible, true);
		Component->LightingChannels = Group.LightingChannels;
		Component->SetRenderCustomDepth(Group.bRenderCustomDepth);
		Component->SetCustomDepthStencilValue(Group.CustomDepthStencilValue);
		Component->SetCanEverAffectNavigation(Group.CollisionEnabled != ECollisionEnabled::NoCollision);
		for (int32 Slot = 0; Slot < Group.Materials.Num(); ++Slot)
		{
			if (Group.Materials[Slot])
			{
				Component->SetMaterial(Slot, Group.Materials[Slot]);
			}
		}
	}

	void ApplyComponentSettings(UStaticMeshComponent* Component, const FSplineLayoutGeneratedGroup& Group)
	{
		Component->SetStaticMesh(Group.Mesh);
		ApplySurfaceSettings(Component, Group);
		Component->ComponentTags.AddUnique(SplineLayoutGeneratedTag());
		Component->CreationMethod = EComponentCreationMethod::Instance;
	}
}

ASplineLayoutActor::ASplineLayoutActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SceneRoot->SetMobility(EComponentMobility::Static);
	SetRootComponent(SceneRoot);

	Spline = CreateDefaultSubobject<USplineLayoutSplineComponent>(TEXT("Spline"));
	Spline->SetupAttachment(SceneRoot);
	if (Spline->GetNumberOfSplinePoints() >= 2)
	{
		Spline->SetLocationAtSplinePoint(0, FVector::ZeroVector, ESplineCoordinateSpace::Local, false);
		Spline->SetLocationAtSplinePoint(1, FVector(2000.f, 0.f, 0.f), ESplineCoordinateSpace::Local, true);
	}
}

void ASplineLayoutActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
#if WITH_EDITOR
	CancelScheduledRebuild();
#endif
	Super::EndPlay(EndPlayReason);
}

void ASplineLayoutActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (HasAnyFlags(RF_ClassDefaultObject) || IsTemplate())
	{
		return;
	}
	// 关卡里已经保存了生成组件时什么都不做，避免读档、PIE、复制后再生成一份。
	if (CountGeneratedComponents() == 0 && GeneratedGroups.Num() > 0)
	{
		const TGuardValue<bool> Guard(bIsRebuilding, true);
		SpawnGeneratedComponents();
	}
}

bool ASplineLayoutActor::CanAutoRebuild() const
{
	return bAutoRebuild && !bPreviewSuppressed && !bIsRebuilding && !HasAnyFlags(RF_ClassDefaultObject) && !IsTemplate() && !IsActorBeingDestroyed();
}

int32 ASplineLayoutActor::CountGeneratedComponents() const
{
	int32 Count = 0;
	TInlineComponentArray<const UActorComponent*> Components;
	GetComponents(Components);
	for (const UActorComponent* Component : Components)
	{
		if (Component && Component->ComponentHasTag(SplineLayoutGeneratedTag()))
		{
			++Count;
		}
	}
	return Count;
}

int32 ASplineLayoutActor::GetGeneratedComponentCount() const
{
	return CountGeneratedComponents();
}

int32 ASplineLayoutActor::GetGeneratedInstanceCount() const
{
	int32 Count = 0;
	TInlineComponentArray<UStaticMeshComponent*> Components;
	GetComponents(Components);
	for (const UStaticMeshComponent* Component : Components)
	{
		if (!Component || !Component->ComponentHasTag(SplineLayoutGeneratedTag()))
		{
			continue;
		}
		if (const UInstancedStaticMeshComponent* Instances = Cast<UInstancedStaticMeshComponent>(Component))
		{
			Count += Instances->GetNumInstances();
		}
		else
		{
			++Count;
		}
	}
	return Count;
}

void ASplineLayoutActor::DestroyGeneratedComponents()
{
	TInlineComponentArray<UActorComponent*> Components;
	GetComponents(Components);
	for (UActorComponent* Component : Components)
	{
		if (!Component || !Component->ComponentHasTag(SplineLayoutGeneratedTag()))
		{
			continue;
		}
		Component->Modify();
		RemoveInstanceComponent(Component);
		Component->DestroyComponent();
	}
}

void ASplineLayoutActor::SpawnGeneratedComponents()
{
	USceneComponent* AttachParent = SceneRoot ? SceneRoot.Get() : GetRootComponent();
	if (!AttachParent)
	{
		return;
	}

	for (const FSplineLayoutGeneratedGroup& Group : GeneratedGroups)
	{
		if (!Group.Mesh || Group.LocalTransforms.Num() == 0)
		{
			continue;
		}
		if (Group.bIndividualStaticMesh)
		{
			for (const FTransform& LocalTransform : Group.LocalTransforms)
			{
				UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transactional);
				ApplyComponentSettings(Component, Group);
				Component->SetMobility(AttachParent->Mobility);
				Component->SetupAttachment(AttachParent);
				Component->SetRelativeTransform(LocalTransform);
				AddInstanceComponent(Component);
				Component->RegisterComponent();
				Component->UpdateComponentToWorld();
				ApplySurfaceSettings(Component, Group);
			}
			continue;
		}

		UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transactional);
		ApplyComponentSettings(Instances, Group);
		Instances->SetMobility(AttachParent->Mobility);
		if (Group.NumCustomDataFloats > 0)
		{
			Instances->SetNumCustomDataFloats(Group.NumCustomDataFloats);
		}
		Instances->SetupAttachment(AttachParent);
		Instances->SetRelativeTransform(FTransform::Identity);
		AddInstanceComponent(Instances);
		Instances->RegisterComponent();
		Instances->UpdateComponentToWorld();
		Instances->AddInstances(Group.LocalTransforms, false, false, false);
		ApplySurfaceSettings(Instances, Group);
		if (Group.NumCustomDataFloats > 0 && Group.CustomData.Num() == Group.LocalTransforms.Num() * Group.NumCustomDataFloats)
		{
			Instances->SetCustomData(0, Group.LocalTransforms.Num() - 1, Group.CustomData, true);
		}
	}

	if (UWorld* World = GetWorld())
	{
		if (UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			TInlineComponentArray<UActorComponent*> Components;
			GetComponents(Components);
			for (UActorComponent* Component : Components)
			{
				if (Component && Component->ComponentHasTag(SplineLayoutGeneratedTag()))
				{
					Navigation->UpdateComponentInNavOctree(*Component);
				}
			}
		}
	}
}

bool ASplineLayoutActor::ComputeGroups(TArray<FSplineLayoutGeneratedGroup>& OutGroups, FString& OutReport, bool& bOutHardFailure)
{
	bOutHardFailure = true;
	OutGroups.Reset();
	const int32 PreviousCount = StatsGeneratedCount;
	auto Fail = [&](const FString& Reason)
	{
		OutReport = FString::Printf(TEXT("未生成：%s已保留上一次结果（%d 个实例）。"), *Reason, PreviousCount);
		UE_LOG(LogSplineLayout, Warning, TEXT("%s"), *OutReport);
		return false;
	};

	if (!SplineLayoutMath::IsUnitScale(GetActorScale3D()))
	{
		return Fail(FString::Printf(TEXT("Actor 缩放是 %s，工具要求根缩放为 (1,1,1)。"), *GetActorScale3D().ToCompactString()));
	}
	if (!LayoutTemplate)
	{
		return Fail(TEXT("没有指定模板。"));
	}
	if (!(LayoutTemplate->TemplateLengthCm > SplineLayoutMath::DistanceToleranceCm))
	{
		return Fail(TEXT("模板长度必须大于 0。"));
	}
	if (LayoutTemplate->Elements.Num() == 0)
	{
		return Fail(TEXT("模板里没有元素。"));
	}
	if (!Spline)
	{
		return Fail(TEXT("缺少样条线组件。"));
	}

	if (USceneComponent* Root = GetRootComponent())
	{
		Root->UpdateComponentToWorld();
	}
	Spline->UpdateComponentToWorld();

	const float SplineLength = Spline->GetSplineLength();
	FVector Fallback = GetActorForwardVector();
	Fallback.Z = 0.f;
	Fallback = Fallback.GetSafeNormal();
	if (Fallback.IsNearlyZero())
	{
		Fallback = FVector::ForwardVector;
	}

	TArray<SplineLayoutMath::FMappedInstance> Mapped;
	const SplineLayoutMath::FDistanceBuild Built = SplineLayoutMath::BuildMappedInstances(
		LayoutTemplate->Elements,
		LayoutTemplate->TemplateLengthCm,
		SplineLength,
		LengthMode,
		OrientationMode,
		bFollowRotation,
		MaxGeneratedInstances,
		Fallback,
		[this](float Distance, SplineLayoutMath::FPathSample& Sample)
		{
			Sample.Position = Spline->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
			Sample.Tangent = Spline->GetDirectionAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
			Sample.Rotation = Spline->GetRotationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World).Quaternion();
			return true;
		},
		Mapped);
	if (Built.Status != SplineLayoutMath::EBuildStatus::Ok)
	{
		return Fail(Built.Error.IsEmpty() ? FString(TEXT("映射失败。")) : Built.Error);
	}

	int32 GroundMisses = 0;
#if WITH_EDITOR
	if (bSnapToGround)
	{
		UWorld* World = GetWorld();
		if (!World)
		{
			return Fail(TEXT("没有世界，无法贴地。"));
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(SplineLayoutGround), false);
		Params.AddIgnoredActor(this);
		if (GroundIgnoreActor)
		{
			Params.AddIgnoredActor(GroundIgnoreActor);
		}
		for (SplineLayoutMath::FMappedInstance& Instance : Mapped)
		{
			const float SourceZ = LayoutTemplate->Elements[Instance.ElementIndex].TemplateTransform.GetLocation().Z;
			const FVector Position = Instance.WorldTransform.GetLocation();
			FHitResult Hit;
			const FVector Start(Position.X, Position.Y, Position.Z + TraceUpCm);
			const FVector End(Position.X, Position.Y, Position.Z - TraceDownCm);
			if (World->LineTraceSingleByChannel(Hit, Start, End, GroundTraceChannel, Params))
			{
				FVector Snapped = Position;
				Snapped.Z = Hit.ImpactPoint.Z + SourceZ;
				Instance.WorldTransform.SetLocation(Snapped);
			}
			else
			{
				++GroundMisses;
			}
		}
	}
#endif

	const FTransform ActorTransform = GetActorTransform();
	int32 FallbackCount = 0;
	bool bWarnedMirror = false;
	TArray<FString> Notes;
	for (const SplineLayoutMath::FMappedInstance& Instance : Mapped)
	{
		const FSplineLayoutElement& Element = LayoutTemplate->Elements[Instance.ElementIndex];
		if (!Element.Mesh)
		{
			continue;
		}
		FallbackCount += Instance.bUsedFallback ? 1 : 0;
		const bool bMirror = HasNegativeScale(Element.TemplateTransform.GetScale3D());
		if (bMirror && Element.PerInstanceCustomData.Num() > 0 && !bWarnedMirror)
		{
			bWarnedMirror = true;
			Notes.Add(TEXT("镜像缩放已回退为独立 Static Mesh，Per Instance Custom Data 无法保留。"));
		}

		FSplineLayoutGeneratedGroup* Group = nullptr;
		for (FSplineLayoutGeneratedGroup& Existing : OutGroups)
		{
			if (Existing.bIndividualStaticMesh == bMirror && CanShareGroup(Element, Existing))
			{
				Group = &Existing;
				break;
			}
		}
		if (!Group)
		{
			Group = &OutGroups.AddDefaulted_GetRef();
			CopyGroupSettings(Element, *Group);
			Group->bIndividualStaticMesh = bMirror;
		}

		const FTransform Local = Instance.WorldTransform.GetRelativeTransform(ActorTransform);
		if (Local.ContainsNaN())
		{
			OutGroups.Reset();
			return Fail(TEXT("局部变换出现 NaN。"));
		}
		Group->LocalTransforms.Add(Local);
		if (!bMirror && Group->NumCustomDataFloats > 0)
		{
			if (Element.PerInstanceCustomData.Num() == Group->NumCustomDataFloats)
			{
				Group->CustomData.Append(Element.PerInstanceCustomData);
			}
			else
			{
				Group->CustomData.AddZeroed(Group->NumCustomDataFloats);
			}
		}
	}

	int32 InstanceCount = 0;
	for (const FSplineLayoutGeneratedGroup& Group : OutGroups)
	{
		InstanceCount += Group.LocalTransforms.Num();
	}

	bOutHardFailure = false;
	OutReport = FString::Printf(TEXT("模板长度 %.0f cm\n样条长度 %.0f cm\n完整周期 %d\n剩余长度 %.0f cm\n生成数量 %d\n分组数量 %d"),
		LayoutTemplate->TemplateLengthCm, SplineLength, Built.FullCycleCount, Built.RemainderCm, InstanceCount, OutGroups.Num());
	if (Spline->IsClosedLoop())
	{
		Notes.Add(TEXT("当前样条是闭合的。这个工具只保证开放的地面过道。"));
	}
	if (FallbackCount > 0)
	{
		Notes.Add(FString::Printf(TEXT("%d 处切线接近垂直或退化，已改用相邻有效方向。"), FallbackCount));
	}
	if (GroundMisses > 0)
	{
		Notes.Add(FString::Printf(TEXT("%d 个实例没有贴到地面，保留了样条线高度。"), GroundMisses));
	}
	for (const FString& Note : Notes)
	{
		OutReport += TEXT("\n");
		OutReport += Note;
	}
	StatsTemplateLengthCm = LayoutTemplate->TemplateLengthCm;
	StatsSplineLengthCm = SplineLength;
	StatsFullCycleCount = Built.FullCycleCount;
	StatsRemainderCm = Built.RemainderCm;
	return true;
}

void ASplineLayoutActor::ApplySuccessfulBuild(TArray<FSplineLayoutGeneratedGroup>&& Groups, const FString& Report)
{
	DestroyGeneratedComponents();
	GeneratedGroups = MoveTemp(Groups);
	StatsGeneratedCount = 0;
	for (const FSplineLayoutGeneratedGroup& Group : GeneratedGroups)
	{
		StatsGeneratedCount += Group.LocalTransforms.Num();
	}
	StatsGroupCount = GeneratedGroups.Num();
	StatusReport = Report;
	SpawnGeneratedComponents();
	UE_LOG(LogSplineLayout, Log, TEXT("%s generated %d instances in %d groups"), *GetName(), StatsGeneratedCount, StatsGroupCount);
}

bool ASplineLayoutActor::RebuildLayout()
{
	if (bIsRebuilding || HasAnyFlags(RF_ClassDefaultObject))
	{
		return false;
	}
	const TGuardValue<bool> Guard(bIsRebuilding, true);

#if WITH_EDITOR
	if (HasLiveBakedActors() && !bApplyingUndo)
	{
		if (!ConfirmDialog(TEXT("关卡里还有 Bake 出来的模型。重新生成预览会和它们一起显示。继续？"), false))
		{
			StatusReport = TEXT("已取消重建，避免和 Bake 结果重复显示。");
			return false;
		}
	}
	if (!bApplyingUndo)
	{
		Modify();
	}
#else
	Modify();
#endif

	TArray<FSplineLayoutGeneratedGroup> Groups;
	FString Report;
	bool bHardFailure = false;
	if (!ComputeGroups(Groups, Report, bHardFailure) || bHardFailure)
	{
		StatusReport = Report;
		return false;
	}

	bPreviewSuppressed = false;
	ApplySuccessfulBuild(MoveTemp(Groups), Report);
	return true;
}

void ASplineLayoutActor::ClearGenerated()
{
#if WITH_EDITOR
	FScopedTransaction Transaction(NSLOCTEXT("SplineLayout", "Clear", "Clear Spline Layout"));
	Modify();
#else
	Modify();
#endif
	const TGuardValue<bool> Guard(bIsRebuilding, true);
	DestroyGeneratedComponents();
	GeneratedGroups.Reset();
	StatsGeneratedCount = 0;
	StatsGroupCount = 0;
	bPreviewSuppressed = true;
	StatusReport = TEXT("已清除生成结果。自动更新已暂停，点击 Rebuild 才会重新生成。");
	UE_LOG(LogSplineLayout, Log, TEXT("%s cleared generated layout"), *GetName());
}

#if WITH_EDITOR
bool ASplineLayoutActor::ConfirmDialog(const FString& Message, bool bDefaultYes) const
{
	if (GIsAutomationTesting || IsRunningCommandlet())
	{
		return bDefaultYes;
	}
	return FMessageDialog::Open(EAppMsgType::YesNo, FText::FromString(Message)) == EAppReturnType::Yes;
}

void ASplineLayoutActor::ShowMessage(const FString& Message) const
{
	UE_LOG(LogSplineLayout, Warning, TEXT("%s"), *Message);
	if (!GIsAutomationTesting && !IsRunningCommandlet())
	{
		FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Message));
	}
}

bool ASplineLayoutActor::HasLiveBakedActors() const
{
	for (const AStaticMeshActor* Actor : BakedActors)
	{
		if (IsValid(Actor))
		{
			return true;
		}
	}
	return false;
}

void ASplineLayoutActor::CancelScheduledRebuild()
{
	bInteractiveRebuildPending = false;
	NextRebuildSeconds = 0.0;
	if (ScheduledRebuildHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ScheduledRebuildHandle);
		ScheduledRebuildHandle.Reset();
	}
}

bool ASplineLayoutActor::TickScheduledRebuild(float DeltaSeconds)
{
	(void)DeltaSeconds;
	if (!bInteractiveRebuildPending || FPlatformTime::Seconds() < NextRebuildSeconds)
	{
		return bInteractiveRebuildPending;
	}
	bInteractiveRebuildPending = false;
	NextRebuildSeconds = 0.0;
	ScheduledRebuildHandle.Reset();
	if (CanAutoRebuild())
	{
		RebuildLayout();
	}
	return false;
}

void ASplineLayoutActor::RequestAutoRebuild(bool bInteractive)
{
	if (!CanAutoRebuild())
	{
		return;
	}
	if (!bInteractive)
	{
		CancelScheduledRebuild();
		RebuildLayout();
		return;
	}

	bInteractiveRebuildPending = true;
	const double Now = FPlatformTime::Seconds();
	if (NextRebuildSeconds <= Now)
	{
		NextRebuildSeconds = Now + 0.15;
	}
	if (!ScheduledRebuildHandle.IsValid())
	{
		ScheduledRebuildHandle = FTSTicker::GetCoreTicker().AddTicker(TEXT("SplineLayoutRebuild"), 0.05f, [this](float DeltaSeconds)
		{
			return TickScheduledRebuild(DeltaSeconds);
		});
	}
}

void ASplineLayoutActor::NotifySplineEdited(bool bInteractive)
{
	if (IsActorBeingDestroyed())
	{
		return;
	}
	RequestAutoRebuild(bInteractive);
}

void ASplineLayoutActor::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	if (bIsRebuilding)
	{
		return;
	}
	const FName PropertyName = PropertyChangedEvent.GetPropertyName();
	if (PropertyName == GET_MEMBER_NAME_CHECKED(ASplineLayoutActor, bAutoRebuild))
	{
		if (bAutoRebuild && bPreviewSuppressed)
		{
			StatusReport = TEXT("预览仍处于暂停。勾选 Auto Rebuild 不会撤销 Clear 或 Bake，请点击 Rebuild。");
		}
		return;
	}

	const bool bMappingProperty =
		PropertyName == GET_MEMBER_NAME_CHECKED(ASplineLayoutActor, LayoutTemplate) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(ASplineLayoutActor, LengthMode) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(ASplineLayoutActor, bFollowRotation) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(ASplineLayoutActor, OrientationMode) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(ASplineLayoutActor, MaxGeneratedInstances) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(ASplineLayoutActor, bSnapToGround) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(ASplineLayoutActor, TraceUpCm) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(ASplineLayoutActor, TraceDownCm) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(ASplineLayoutActor, GroundTraceChannel) ||
		PropertyName == GET_MEMBER_NAME_CHECKED(ASplineLayoutActor, GroundIgnoreActor);
	if (!bMappingProperty)
	{
		return;
	}
	const bool bInteractive = (PropertyChangedEvent.ChangeType & EPropertyChangeType::Interactive) != 0;
	RequestAutoRebuild(bInteractive);
}

void ASplineLayoutActor::PostEditMove(bool bFinished)
{
	Super::PostEditMove(bFinished);
	if (IsActorBeingDestroyed())
	{
		return;
	}
	RequestAutoRebuild(!bFinished);
}

void ASplineLayoutActor::PostEditUndo()
{
	Super::PostEditUndo();
	CancelScheduledRebuild();
	if (!bPreviewSuppressed && bAutoRebuild && !HasAnyFlags(RF_ClassDefaultObject))
	{
		bApplyingUndo = true;
		RebuildLayout();
		bApplyingUndo = false;
	}
}

void ASplineLayoutActor::CaptureFromLevel()
{
	if (CaptureSourceLevel.IsNull())
	{
		StatusReport = TEXT("请指定来源关卡。");
		ShowMessage(StatusReport);
		return;
	}

	TArray<const AActor*> Candidates;
	const UWorld* AssetWorld = nullptr;
	bool bReadLoadedLevel = false;
	if (GEditor)
	{
		if (UWorld* EditorWorld = GEditor->GetEditorWorldContext().World())
		{
			const FName PackageName = CaptureSourceLevel.ToSoftObjectPath().GetLongPackageFName();
			for (const ULevel* Level : EditorWorld->GetLevels())
			{
				if (!Level || Level->GetOutermost()->GetFName() != PackageName)
				{
					continue;
				}
				for (const AActor* Actor : Level->Actors)
				{
					Candidates.Add(Actor);
				}
				bReadLoadedLevel = true;
				break;
			}
		}
	}
	if (!bReadLoadedLevel)
	{
		AssetWorld = CaptureSourceLevel.LoadSynchronous();
		if (!AssetWorld)
		{
			StatusReport = TEXT("来源关卡加载失败。");
			ShowMessage(StatusReport);
			return;
		}
	}

	const FSplineLayoutCaptureResult Captured = AssetWorld
		? SplineLayoutCapture::CaptureLevel(AssetWorld)
		: SplineLayoutCapture::CapturePlacedActors(Candidates);
	if (!Captured.bSuccess)
	{
		StatusReport = Captured.Summary();
		ShowMessage(StatusReport);
		return;
	}

	FString Error;
	USplineLayoutTemplate* Template = SplineLayoutCapture::CreateOrUpdateTemplate(
		LayoutTemplate, CaptureAssetFolder, CaptureAssetName, Captured.TemplateLengthCm, Captured,
		FString::Printf(TEXT("来源关卡 %s"), *CaptureSourceLevel.ToSoftObjectPath().GetAssetName()), Error);
	if (!Template)
	{
		StatusReport = Error;
		ShowMessage(StatusReport);
		return;
	}
	Modify();
	LayoutTemplate = Template;
	if (!RebuildLayout())
	{
		StatusReport = Captured.Summary() + TEXT("\n") + StatusReport;
		ShowMessage(StatusReport);
		return;
	}
	StatusReport = Captured.Summary() + TEXT("\n") + StatusReport;
}

void ASplineLayoutActor::BakeToStaticMeshActors()
{
	const int32 InstanceCount = GetGeneratedInstanceCount();
	if (InstanceCount <= 0)
	{
		StatusReport = TEXT("没有可 Bake 的生成结果。");
		ShowMessage(StatusReport);
		return;
	}
	if (HasLiveBakedActors())
	{
		StatusReport = TEXT("已经 Bake 过，而且那些 Actor 还在关卡里。请先处理它们，不能再叠一层。");
		ShowMessage(StatusReport);
		return;
	}
	if (InstanceCount >= 1000 && !ConfirmDialog(FString::Printf(TEXT("将生成 %d 个 Static Mesh Actor，关卡会变重。继续？"), InstanceCount), false))
	{
		StatusReport = TEXT("已取消 Bake。");
		return;
	}

	int32 CustomDataCount = 0;
	for (const FSplineLayoutGeneratedGroup& Group : GeneratedGroups)
	{
		if (Group.NumCustomDataFloats > 0)
		{
			CustomDataCount += Group.LocalTransforms.Num();
		}
	}
	if (CustomDataCount > 0)
	{
		const FString Warning = FString::Printf(TEXT("%d 个实例带有 Per Instance Custom Data。Bake 成普通 Actor 后这部分不会保留。"), CustomDataCount);
		ShowMessage(Warning);
		if (!ConfirmDialog(Warning + TEXT("\n继续 Bake？"), false))
		{
			StatusReport = TEXT("已取消 Bake。");
			return;
		}
	}
	if (!GEditor || !GetLevel())
	{
		StatusReport = TEXT("Bake 需要编辑器关卡。");
		return;
	}

	FScopedTransaction Transaction(NSLOCTEXT("SplineLayout", "Bake", "Bake Spline Layout"));
	Modify();
	const FTransform ActorTransform = GetActorTransform();
	const FName Folder(*FString::Printf(TEXT("Baked/SplineLayout_%s"), *GetActorLabel()));
	BakedActors.Reset();
	int32 Spawned = 0;
	for (const FSplineLayoutGeneratedGroup& Group : GeneratedGroups)
	{
		for (int32 Index = 0; Index < Group.LocalTransforms.Num(); ++Index)
		{
			const FTransform WorldTransform = Group.LocalTransforms[Index] * ActorTransform;
			AStaticMeshActor* Baked = Cast<AStaticMeshActor>(GEditor->AddActor(GetLevel(), AStaticMeshActor::StaticClass(), WorldTransform, true, RF_Transactional, false));
			if (!Baked || !Baked->GetStaticMeshComponent())
			{
				continue;
			}
			UStaticMeshComponent* Component = Baked->GetStaticMeshComponent();
			ApplyComponentSettings(Component, Group);
			Component->SetMobility(EComponentMobility::Static);
			Component->ComponentTags.Remove(SplineLayoutGeneratedTag());
			Baked->SetActorTransform(WorldTransform);
			Baked->SetFolderPath(Folder);
			Baked->SetActorLabel(FString::Printf(TEXT("SplineLayout_%s_%d"), *GetActorLabel(), Spawned));
			BakedActors.Add(Baked);
			++Spawned;
		}
	}
	if (Spawned == 0)
	{
		StatusReport = TEXT("Bake 没有生成 Actor。");
		return;
	}

	const TGuardValue<bool> Guard(bIsRebuilding, true);
	DestroyGeneratedComponents();
	GeneratedGroups.Reset();
	StatsGeneratedCount = 0;
	StatsGroupCount = 0;
	bPreviewSuppressed = true;
	bAutoRebuild = false;
	StatusReport = FString::Printf(TEXT("已 Bake %d 个 Actor 到 %s。原生成组件已清除，自动预览已关闭。"), Spawned, *Folder.ToString());
	UE_LOG(LogSplineLayout, Log, TEXT("%s"), *StatusReport);
}

void ASplineLayoutActor::CreateExampleContent()
{
	FString Report;
	SplineLayoutCapture::CreateExampleContent(Report);
	StatusReport = Report;
	ShowMessage(Report);
}
#endif
