#include "SplineLayoutCapture.h"

#include "Components/SplineComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInterface.h"
#include "SplineLayoutActor.h"
#include "SplineLayoutMath.h"
#include "SplineLayoutTemplate.h"

#if WITH_EDITOR
#include "Components/ArrowComponent.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Engine/Blueprint.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "IAssetTools.h"
#include "HAL/IConsoleManager.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "SplineLayoutSplineComponent.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogSplineLayoutCapture, Log, All);

namespace
{
	void CopyRenderSettings(const UStaticMeshComponent* Component, FSplineLayoutElement& Element)
	{
		Element.CollisionEnabled = Component->GetCollisionEnabled();
		Element.CollisionObjectType = Component->GetCollisionObjectType();
		Element.CollisionProfileName = Component->GetCollisionProfileName();
		Element.CollisionResponses = Component->GetCollisionResponseToChannels();
		Element.bCastShadow = Component->CastShadow;
		Element.bCastDynamicShadow = Component->bCastDynamicShadow;
		Element.bCastStaticShadow = Component->bCastStaticShadow;
		Element.bCastContactShadow = Component->bCastContactShadow;
		Element.bReceivesDecals = Component->bReceivesDecals;
		Element.bVisible = Component->GetVisibleFlag();
		Element.LightingChannels = Component->LightingChannels;
		Element.bRenderCustomDepth = Component->bRenderCustomDepth;
		Element.CustomDepthStencilValue = Component->CustomDepthStencilValue;
	}

	void CopyMaterials(const UStaticMeshComponent* Component, FSplineLayoutElement& Element)
	{
		const int32 SlotCount = Component->GetNumMaterials();
		Element.Materials.Reserve(SlotCount);
		for (int32 Slot = 0; Slot < SlotCount; ++Slot)
		{
			Element.Materials.Add(Component->GetMaterial(Slot));
		}
	}

	enum class EElementDecision : uint8
	{
		Keep,
		SkipOutOfRange,
		Reject
	};

	EElementDecision AcceptElement(const FTransform& WorldTransform, const FTransform& Origin, float TemplateLengthCm, FSplineLayoutElement& Element, FString& OutError)
	{
		if (SplineLayoutMath::HasUnrepresentableShear(WorldTransform))
		{
			OutError = FString::Printf(TEXT("世界变换含有无法表示的剪切，位置 %s。请去掉父级非均匀缩放后再捕获。"), *WorldTransform.GetLocation().ToCompactString());
			return EElementDecision::Reject;
		}
		const FTransform Relative = WorldTransform.GetRelativeTransform(Origin);
		if (SplineLayoutMath::HasUnrepresentableShear(Relative) || Relative.ContainsNaN())
		{
			OutError = FString::Printf(TEXT("换算到模板原点后出现剪切或 NaN，位置 %s。"), *WorldTransform.GetLocation().ToCompactString());
			return EElementDecision::Reject;
		}
		const float X = Relative.GetLocation().X;
		if (X < -SplineLayoutMath::DistanceToleranceCm || X >= TemplateLengthCm)
		{
			return EElementDecision::SkipOutOfRange;
		}
		Element.TemplateTransform = Relative;
		return EElementDecision::Keep;
	}

	void AppendCapture(FSplineLayoutCaptureResult& Into, FSplineLayoutCaptureResult&& From)
	{
		Into.Elements.Append(MoveTemp(From.Elements));
		Into.SkippedNoMesh += From.SkippedNoMesh;
		Into.SkippedHidden += From.SkippedHidden;
		Into.SkippedEditorOnly += From.SkippedEditorOnly;
		Into.SkippedEmpty += From.SkippedEmpty;
		Into.SkippedOutOfRange += From.SkippedOutOfRange;
		Into.UnsupportedCount += From.UnsupportedCount;
		Into.Errors.Append(MoveTemp(From.Errors));
		Into.Notes.Append(MoveTemp(From.Notes));
		Into.bSuccess = Into.bSuccess && From.bSuccess;
	}

	bool IsDoNotLayoutName(const FString& Name)
	{
		return Name.Equals(TEXT("Donot_Layout"), ESearchCase::IgnoreCase);
	}

	/** Donot_Layout 这个根，以及挂在它下面或放进同名大纲文件夹的物体，都不参与布局。 */
	bool IsUnderDoNotLayout(const AActor* Actor)
	{
		for (const AActor* Current = Actor; Current; Current = Current->GetAttachParentActor())
		{
			if (IsDoNotLayoutName(Current->GetName()))
			{
				return true;
			}
#if WITH_EDITOR
			if (IsDoNotLayoutName(Current->GetActorLabel()))
			{
				return true;
			}
			const FString Folder = Current->GetFolderPath().ToString();
			if (IsDoNotLayoutName(Folder) || Folder.StartsWith(TEXT("Donot_Layout/"), ESearchCase::IgnoreCase))
			{
				return true;
			}
#endif
		}
		return false;
	}
}

FString FSplineLayoutCaptureResult::Summary() const
{
	FString Text = FString::Printf(TEXT("捕获%s。元素 %d，跳过：无网格 %d，隐藏 %d，仅编辑器 %d，空实例 %d，超出范围 %d，不支持组件 %d。"),
		bSuccess ? TEXT("成功") : TEXT("失败"),
		Elements.Num(), SkippedNoMesh, SkippedHidden, SkippedEditorOnly, SkippedEmpty, SkippedOutOfRange, UnsupportedCount);
	for (const FString& Note : Notes)
	{
		Text += TEXT("\n");
		Text += Note;
	}
	for (const FString& Error : Errors)
	{
		Text += TEXT("\n");
		Text += Error;
	}
	return Text;
}

FSplineLayoutCaptureResult SplineLayoutCapture::CaptureActor(const AActor* Source, const FTransform& Origin, float TemplateLengthCm)
{
	FSplineLayoutCaptureResult Result;
	Result.bSuccess = true;
	if (!IsValid(Source))
	{
		Result.bSuccess = false;
		Result.Errors.Add(TEXT("没有来源 Actor。"));
		return Result;
	}
	if (!(TemplateLengthCm > SplineLayoutMath::DistanceToleranceCm))
	{
		Result.bSuccess = false;
		Result.Errors.Add(TEXT("模板长度必须大于 0。"));
		return Result;
	}
	if (!SplineLayoutMath::IsUnitScale(Origin.GetScale3D()))
	{
		Result.bSuccess = false;
		Result.Errors.Add(FString::Printf(TEXT("模板原点缩放是 %s，必须是 (1,1,1)。"), *Origin.GetScale3D().ToCompactString()));
		return Result;
	}
	if (SplineLayoutMath::HasUnrepresentableShear(Origin))
	{
		Result.bSuccess = false;
		Result.Errors.Add(TEXT("模板原点变换含有剪切，不能作为坐标基准。"));
		return Result;
	}

	TInlineComponentArray<UActorComponent*> Components;
	Source->GetComponents(Components);
	for (UActorComponent* Component : Components)
	{
		if (!Component || Component->ComponentHasTag(SplineLayoutGeneratedTag()))
		{
			continue;
		}
		if (Component->IsA<UStaticMeshComponent>())
		{
			// 下面按 SMC / ISM 处理。
		}
		else if (Component->IsA<USceneComponent>() && !Component->IsA<UStaticMeshComponent>())
		{
			const UClass* Class = Component->GetClass();
			const bool bIgnoredHelper = Class->GetName().Contains(TEXT("Billboard")) || Class->GetName().Contains(TEXT("Arrow"));
			if (!bIgnoredHelper && !Component->IsA<USplineComponent>() && Component != Source->GetRootComponent())
			{
				if (Class->GetName().Contains(TEXT("Light"))
					|| Class->GetName().Contains(TEXT("Niagara"))
					|| Class->GetName().Contains(TEXT("Particle"))
					|| Class->GetName().Contains(TEXT("Skeletal"))
					|| Class->GetName().Contains(TEXT("ChildActor")))
				{
					++Result.UnsupportedCount;
					Result.Notes.Add(FString::Printf(TEXT("未捕获 %s：只支持静态网格。"), *Class->GetName()));
				}
			}
			continue;
		}
		else
		{
			continue;
		}

		UStaticMeshComponent* MeshComponent = Cast<UStaticMeshComponent>(Component);
		if (!MeshComponent)
		{
			continue;
		}
		if (MeshComponent->bIsEditorOnly)
		{
			++Result.SkippedEditorOnly;
			continue;
		}
		if (!MeshComponent->GetVisibleFlag() || MeshComponent->bHiddenInGame)
		{
			++Result.SkippedHidden;
			continue;
		}

		if (UInstancedStaticMeshComponent* Instances = Cast<UInstancedStaticMeshComponent>(MeshComponent))
		{
			if (!Instances->GetStaticMesh())
			{
				++Result.SkippedNoMesh;
				continue;
			}
			const int32 Count = Instances->GetNumInstances();
			if (Count <= 0)
			{
				++Result.SkippedEmpty;
				continue;
			}
			const int32 CustomFloats = Instances->NumCustomDataFloats;
			if (CustomFloats > 0 && Instances->PerInstanceSMCustomData.Num() < Count * CustomFloats)
			{
				Result.Notes.Add(FString::Printf(TEXT("%s 的 Per Instance Custom Data 数量不足，缺失项按 0 保存。"), *Instances->GetName()));
			}
			for (int32 Index = 0; Index < Count; ++Index)
			{
				FTransform WorldTransform;
				if (!Instances->GetInstanceTransform(Index, WorldTransform, true))
				{
					Result.bSuccess = false;
					Result.Errors.Add(FString::Printf(TEXT("%s 的实例 %d 读不到变换。"), *Instances->GetName(), Index));
					continue;
				}
				FSplineLayoutElement Element;
				Element.Mesh = Instances->GetStaticMesh();
				CopyMaterials(Instances, Element);
				CopyRenderSettings(Instances, Element);
				if (CustomFloats > 0)
				{
					Element.PerInstanceCustomData.SetNumZeroed(CustomFloats);
					const int32 Base = Index * CustomFloats;
					if (Instances->PerInstanceSMCustomData.IsValidIndex(Base + CustomFloats - 1))
					{
						FMemory::Memcpy(Element.PerInstanceCustomData.GetData(), Instances->PerInstanceSMCustomData.GetData() + Base, sizeof(float) * CustomFloats);
					}
				}
				FString Error;
				switch (AcceptElement(WorldTransform, Origin, TemplateLengthCm, Element, Error))
				{
				case EElementDecision::SkipOutOfRange:
					++Result.SkippedOutOfRange;
					continue;
				case EElementDecision::Reject:
					Result.bSuccess = false;
					Result.Errors.Add(Error);
					continue;
				case EElementDecision::Keep:
					Result.Elements.Add(MoveTemp(Element));
					break;
				}
			}
			continue;
		}

		if (!MeshComponent->GetStaticMesh())
		{
			++Result.SkippedNoMesh;
			continue;
		}
		FSplineLayoutElement Element;
		Element.Mesh = MeshComponent->GetStaticMesh();
		CopyMaterials(MeshComponent, Element);
		CopyRenderSettings(MeshComponent, Element);
		FString Error;
		switch (AcceptElement(MeshComponent->GetComponentTransform(), Origin, TemplateLengthCm, Element, Error))
		{
		case EElementDecision::SkipOutOfRange:
			++Result.SkippedOutOfRange;
			continue;
		case EElementDecision::Reject:
			Result.bSuccess = false;
			Result.Errors.Add(Error);
			continue;
		case EElementDecision::Keep:
			Result.Elements.Add(MoveTemp(Element));
			break;
		}
	}

	if (!Result.bSuccess)
	{
		Result.Elements.Reset();
	}
	return Result;
}

FSplineLayoutCaptureResult SplineLayoutCapture::CaptureActors(const TArray<const AActor*>& Sources, const FTransform& Origin, float TemplateLengthCm)
{
	FSplineLayoutCaptureResult Combined;
	Combined.bSuccess = true;
	TSet<const AActor*> Seen;
	for (const AActor* Source : Sources)
	{
		if (!IsValid(Source) || Seen.Contains(Source))
		{
			continue;
		}
		Seen.Add(Source);
		AppendCapture(Combined, CaptureActor(Source, Origin, TemplateLengthCm));
	}
	if (Seen.Num() == 0)
	{
		Combined.bSuccess = false;
		Combined.Errors.Add(TEXT("没有选中可捕获的 Actor。"));
	}
	if (!Combined.bSuccess)
	{
		Combined.Elements.Reset();
	}
	return Combined;
}

FSplineLayoutCaptureResult SplineLayoutCapture::CapturePlacedActors(const TArray<const AActor*>& Candidates)
{
	FSplineLayoutCaptureResult Result;
	TArray<const AActor*> MeshActors;
	TArray<const AActor*> Origins;
	TArray<const AActor*> Ends;
	TSet<const AActor*> Seen;
	for (const AActor* Actor : Candidates)
	{
		if (!IsValid(Actor) || Seen.Contains(Actor) || Actor->IsA<AWorldSettings>() || Actor->IsA<ASplineLayoutActor>() || IsUnderDoNotLayout(Actor))
		{
			continue;
		}
		Seen.Add(Actor);
		const bool bOrigin = Actor->ActorHasTag(SplineLayoutOriginTag());
		const bool bEnd = Actor->ActorHasTag(SplineLayoutEndTag());
		if (bOrigin)
		{
			Origins.Add(Actor);
		}
		if (bEnd)
		{
			Ends.Add(Actor);
		}
		if (bOrigin || bEnd)
		{
			continue;
		}
		TInlineComponentArray<const UStaticMeshComponent*> Meshes;
		Actor->GetComponents(Meshes);
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			if (!Mesh || Mesh->ComponentHasTag(SplineLayoutGeneratedTag()))
			{
				continue;
			}
			const UInstancedStaticMeshComponent* Instances = Cast<UInstancedStaticMeshComponent>(Mesh);
			if ((Instances && Instances->GetStaticMesh() && Instances->GetInstanceCount() > 0) || (!Instances && Mesh->GetStaticMesh()))
			{
				MeshActors.Add(Actor);
				break;
			}
		}
	}

	if (Origins.Num() != 1)
	{
		Result.bSuccess = false;
		Result.Errors.Add(Origins.Num() == 0
			? TEXT("来源关卡里没有带 SplineLayoutOrigin 标签的起点。")
			: FString::Printf(TEXT("来源关卡里有 %d 个起点，只能有一个。"), Origins.Num()));
		return Result;
	}
	if (Ends.Num() != 1)
	{
		Result.bSuccess = false;
		Result.Errors.Add(Ends.Num() == 0
			? TEXT("来源关卡里没有带 SplineLayoutEnd 标签的结束点。模板长度由起点到结束点的距离决定。")
			: FString::Printf(TEXT("来源关卡里有 %d 个结束点，只能有一个。"), Ends.Num()));
		return Result;
	}
	if (Origins[0] == Ends[0])
	{
		Result.bSuccess = false;
		Result.Errors.Add(TEXT("起点和结束点不能是同一个 Actor。"));
		return Result;
	}

	const FVector EndLocal = Ends[0]->GetActorTransform().GetRelativeTransform(Origins[0]->GetActorTransform()).GetLocation();
	const float TemplateLengthCm = EndLocal.X;
	Result.TemplateLengthCm = TemplateLengthCm;
	if (!(TemplateLengthCm > SplineLayoutMath::DistanceToleranceCm))
	{
		Result.bSuccess = false;
		Result.Errors.Add(FString::Printf(TEXT("结束点在起点前方的距离是 %.2f cm，必须大于 0。请把结束点放到起点的 +X 方向。"), TemplateLengthCm));
		return Result;
	}
	if (MeshActors.Num() == 0)
	{
		Result.bSuccess = false;
		Result.Errors.Add(TEXT("来源关卡里没有摆放静态网格。请在起点和结束点之间沿 +X 手动放置物体。"));
		return Result;
	}

	Result = CaptureActors(MeshActors, Origins[0]->GetActorTransform(), TemplateLengthCm);
	Result.TemplateLengthCm = TemplateLengthCm;
	if (Result.bSuccess)
	{
		Result.Notes.Insert(FString::Printf(TEXT("模板长度 %.2f cm，取自起点到结束点沿前方的距离。范围内捕获 %d 个，超出这段的 %d 个没有摆放。"), TemplateLengthCm, Result.Elements.Num(), Result.SkippedOutOfRange), 0);
		if (FMath::Abs(EndLocal.Y) > 1.f || FMath::Abs(EndLocal.Z) > 1.f)
		{
			Result.Notes.Add(TEXT("结束点不在起点的正前方，长度只用了前方距离，左右和高度偏移不计入长度。"));
		}
	}
	return Result;
}

FSplineLayoutCaptureResult SplineLayoutCapture::CaptureLevel(const UWorld* SourceWorld)
{
	if (!SourceWorld || !SourceWorld->PersistentLevel)
	{
		FSplineLayoutCaptureResult Result;
		Result.bSuccess = false;
		Result.Errors.Add(TEXT("没有直线关卡。"));
		return Result;
	}

	TArray<const AActor*> Candidates;
	for (const AActor* Actor : SourceWorld->PersistentLevel->Actors)
	{
		Candidates.Add(Actor);
	}
	return CapturePlacedActors(Candidates);
}

#if WITH_EDITOR
namespace
{
	bool SaveAssetPackage(UObject* Asset, FString& OutError)
	{
		UPackage* Package = Asset ? Asset->GetPackage() : nullptr;
		if (!Package)
		{
			OutError = TEXT("资产没有包。");
			return false;
		}
		Asset->MarkPackageDirty();
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		if (!UPackage::SavePackage(Package, Asset, *Filename, Args))
		{
			OutError = FString::Printf(TEXT("保存失败：%s"), *Filename);
			return false;
		}
		return true;
	}
}

USplineLayoutTemplate* SplineLayoutCapture::CreateOrUpdateTemplate(
	USplineLayoutTemplate* Existing,
	const FString& Folder,
	const FString& AssetName,
	float TemplateLengthCm,
	const FSplineLayoutCaptureResult& Captured,
	const FString& SourceDescription,
	FString& OutError)
{
	if (!Captured.bSuccess)
	{
		OutError = Captured.Summary();
		return nullptr;
	}

	USplineLayoutTemplate* Template = Existing;
	if (!Template)
	{
		const FString SafeFolder = Folder.IsEmpty() ? TEXT("/Game/SplineLayout") : Folder;
		FString SafeName = AssetName.IsEmpty() ? TEXT("DA_SplineLayout") : AssetName;
		SafeName.ReplaceInline(TEXT(" "), TEXT("_"));
		if (!SafeFolder.StartsWith(TEXT("/Game")))
		{
			OutError = TEXT("模板目录必须以 /Game 开头。");
			return nullptr;
		}
		const FString PackageName = SafeFolder / SafeName;
		if (FPackageName::DoesPackageExist(PackageName))
		{
			Template = LoadObject<USplineLayoutTemplate>(nullptr, *FString::Printf(TEXT("%s.%s"), *PackageName, *SafeName));
		}
		if (!Template)
		{
			IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
			Template = Cast<USplineLayoutTemplate>(Tools.CreateAsset(SafeName, SafeFolder, USplineLayoutTemplate::StaticClass(), nullptr));
		}
		if (!Template)
		{
			OutError = FString::Printf(TEXT("无法创建模板资产 %s。"), *PackageName);
			return nullptr;
		}
	}

	Template->Modify();
	Template->TemplateLengthCm = TemplateLengthCm;
	Template->Elements = Captured.Elements;
	Template->SourceDescription = SourceDescription;
	Template->CapturedAtUtc = FDateTime::UtcNow().ToString();
	Template->CapturedElementCount = Captured.Elements.Num();
	Template->SkippedCount = Captured.SkippedNoMesh + Captured.SkippedHidden + Captured.SkippedEditorOnly + Captured.SkippedEmpty + Captured.SkippedOutOfRange;
	Template->UnsupportedCount = Captured.UnsupportedCount;
	if (!SaveAssetPackage(Template, OutError))
	{
		return nullptr;
	}
	UE_LOG(LogSplineLayoutCapture, Log, TEXT("Saved spline layout template %s (%d elements)"), *Template->GetPathName(), Template->Elements.Num());
	return Template;
}

bool SplineLayoutCapture::CreateExampleContent(FString& OutReport)
{
	auto SaveWorld = [](UWorld* World, UPackage* Package, const FString& PackageName, FString& OutFilename) -> bool
	{
		if (!World || !Package)
		{
			return false;
		}
		World->ClearFlags(RF_Transient);
		World->SetFlags(RF_Public | RF_Standalone);
		Package->MarkPackageDirty();
		OutFilename = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetMapPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, World, *OutFilename, Args);
	};
	auto MakeMarker = [](UWorld* World, const FVector& Location, const FString& Label, FName Tag)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Location), Params);
		if (!Actor)
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		Actor->AddInstanceComponent(Root);
		UArrowComponent* Arrow = NewObject<UArrowComponent>(Actor, TEXT("Arrow"));
		Arrow->SetupAttachment(Root);
		Arrow->ArrowLength = 150.f;
		Arrow->RegisterComponent();
		Actor->AddInstanceComponent(Arrow);
		Actor->SetActorLabel(Label);
		if (!Tag.IsNone())
		{
			Actor->Tags.Add(Tag);
		}
	};

	const FString StraightPackageName = TEXT("/Game/SplineLayout/Maps/L_SplineLayout_StraightAuthor");
	const FString StraightObjectPath = StraightPackageName + TEXT(".L_SplineLayout_StraightAuthor");
	bool bKeepStraight = false;
	if (UWorld* ExistingStraight = LoadObject<UWorld>(nullptr, *StraightObjectPath))
	{
		bKeepStraight = true;
		AActor* EndActor = nullptr;
		bool bHasEnd = false;
		if (ULevel* Level = ExistingStraight->PersistentLevel)
		{
			for (AActor* Actor : Level->Actors)
			{
				if (!IsValid(Actor))
				{
					continue;
				}
				if (Actor->ActorHasTag(SplineLayoutEndTag()))
				{
					bHasEnd = true;
					break;
				}
				if (Actor->GetActorLabel().Contains(TEXT("终点")))
				{
					EndActor = Actor;
				}
			}
		}
		if (!bHasEnd && EndActor)
		{
			EndActor->Modify();
			EndActor->Tags.Add(SplineLayoutEndTag());
			FString StraightFilename;
			SaveWorld(ExistingStraight, ExistingStraight->GetPackage(), StraightPackageName, StraightFilename);
		}
	}
	if (!bKeepStraight)
	{
		UPackage* StraightPackage = CreatePackage(*StraightPackageName);
		UWorld* StraightWorld = UWorld::CreateWorld(EWorldType::Inactive, false, TEXT("L_SplineLayout_StraightAuthor"), StraightPackage, false);
		if (!StraightWorld)
		{
			OutReport = TEXT("直线摆放关卡创建失败。");
			return false;
		}
		MakeMarker(StraightWorld, FVector::ZeroVector, TEXT("SplineLayoutOrigin"), SplineLayoutOriginTag());
		MakeMarker(StraightWorld, FVector(2000.f, 0.f, 0.f), TEXT("SplineLayoutEnd"), SplineLayoutEndTag());
		FString StraightFilename;
		const bool bStraightSaved = SaveWorld(StraightWorld, StraightPackage, StraightPackageName, StraightFilename);
		StraightWorld->DestroyWorld(false);
		if (!bStraightSaved)
		{
			OutReport = FString::Printf(TEXT("直线摆放关卡保存失败：%s"), *StraightFilename);
			return false;
		}
	}

	FString Error;
	const FString BlueprintFolder = TEXT("/Game/SplineLayout");
	const FString BlueprintName = TEXT("BP_SplineLayoutActor");
	const FString BlueprintPackageName = BlueprintFolder / BlueprintName;
	UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, *FString::Printf(TEXT("%s.%s"), *BlueprintPackageName, *BlueprintName));
	if (!Blueprint)
	{
		UPackage* BlueprintPackage = CreatePackage(*BlueprintPackageName);
		Blueprint = FKismetEditorUtilities::CreateBlueprint(ASplineLayoutActor::StaticClass(), BlueprintPackage, *BlueprintName, BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		if (!Blueprint)
		{
			OutReport = TEXT("BP_SplineLayoutActor 创建失败。");
			return false;
		}
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
		if (!SaveAssetPackage(Blueprint, Error))
		{
			OutReport = Error;
			return false;
		}
	}

	const FString MapPackageName = TEXT("/Game/SplineLayout/Maps/L_SplineLayout_SCurveExample");
	UPackage* MapPackage = CreatePackage(*MapPackageName);
	UWorld* World = UWorld::CreateWorld(EWorldType::Inactive, false, TEXT("L_SplineLayout_SCurveExample"), MapPackage, false);
	if (!World)
	{
		OutReport = TEXT("曲线关卡创建失败。");
		return false;
	}
	ASplineLayoutActor* Layout = World->SpawnActor<ASplineLayoutActor>();
	if (!Layout)
	{
		World->DestroyWorld(false);
		OutReport = TEXT("无法在曲线关卡中生成 Spline Layout Actor。");
		return false;
	}
	Layout->CaptureSourceLevel = TSoftObjectPtr<UWorld>(FSoftObjectPath(StraightObjectPath));
	Layout->CaptureAssetName = TEXT("DA_StraightFromLevel");
	Layout->LengthMode = ESplineLayoutLengthMode::Repeat;
	if (USplineLayoutSplineComponent* Spline = Layout->Spline.Get())
	{
		Spline->ClearSplinePoints(false);
		const TArray<FVector> Points = {
			FVector(0, 0, 0), FVector(1500, 0, 0), FVector(2500, 900, 40), FVector(3600, 700, 0), FVector(5200, -200, 0)
		};
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			Spline->AddSplinePoint(Points[Index], ESplineCoordinateSpace::Local, false);
		}
		Spline->UpdateSpline();
	}
	FString MapFilename;
	const bool bMapSaved = SaveWorld(World, MapPackage, MapPackageName, MapFilename);
	World->DestroyWorld(false);
	if (!bMapSaved)
	{
		OutReport = FString::Printf(TEXT("曲线关卡保存失败：%s"), *MapFilename);
		return false;
	}

	OutReport = bKeepStraight
		? TEXT("直线关卡已存在，没有覆盖。曲线关卡已指向 /Game/SplineLayout/Maps/L_SplineLayout_StraightAuthor。")
		: TEXT("已写入直线摆放关卡 /Game/SplineLayout/Maps/L_SplineLayout_StraightAuthor。请在里面沿 +X 手动摆岩石，再到曲线关卡点 Capture From Straight Level。");
	return true;
}

static FAutoConsoleCommand GSplineLayoutCreateExampleCommand(
	TEXT("SplineLayout.CreateExampleContent"),
	TEXT("Write the example corridor template, blueprint, and S-curve map under /Game/SplineLayout."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FString Report;
		const bool bOk = SplineLayoutCapture::CreateExampleContent(Report);
		UE_LOG(LogSplineLayoutCapture, Display, TEXT("%s"), bOk ? *Report : *FString::Printf(TEXT("示例内容失败：%s"), *Report));
	}));
#endif
