#include "basic_tps/Core/World/StageFlow.h"

#include "basic_tps/Core/World/PortalActor.h"
#include "basic_tps/Core/World/CampfireRestActor.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Character/HeroStaminaComponent.h"
#include "basic_tps/Core/Character/MonsterCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Save/HeroSaveSubsystem.h"
#include "basic_tps/Core/TableData/MapBaseVo.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "Animation/AnimInstance.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"

namespace
{
	struct FStagePortalSpec
	{
		TSoftObjectPtr<UWorld> NextLevel;
		FText PortalName;
		TSoftObjectPtr<UMaterialInterface> PortalMaterial;
		FLinearColor LabelColor = FLinearColor(1.0f, 0.85f, 0.55f, 1.0f);
		bool bCarryHeroVitals = true;
	};
}

UStageFlowSettings::UStageFlowSettings()
{
	PortalClass = TSoftClassPtr<APortalActor>(FSoftObjectPath(TEXT("/Game/World/Portal/BP_Portal.BP_Portal_C")));
}

bool UStageFlowSettings::BossGivesSkillExp(const UObject* WorldContext)
{
	const UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::GetFromWorld(WorldContext);
	const FMapBaseVo* MapVo = Tables ? Tables->FindMapForWorld(WorldContext) : nullptr;
	return !MapVo || MapVo->bBossGivesSkillExp;
}

static void SpawnStagePortal(UWorld* World, FStagePortalSpec Spec, FVector Location)
{
	const UStageFlowSettings* S = GetDefault<UStageFlowSettings>();
	UClass* Cls = S->PortalClass.LoadSynchronous();
	if (!World || !Cls) return;

	// 门正面朝向玩家
	FRotator Rot = FRotator::ZeroRotator;
	if (const APawn* Hero = UGameplayStatics::GetPlayerPawn(World, 0))
	{
		FVector To = Hero->GetActorLocation() - Location;
		To.Z = 0.0;
		if (!To.IsNearlyZero()) Rot = To.Rotation();
	}

	const FTransform Xf(Rot, Location);
	APortalActor* Portal = World->SpawnActorDeferred<APortalActor>(Cls, Xf, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Portal) return;
	Portal->TargetLevel = Spec.NextLevel;
	Portal->DisplayName = Spec.PortalName;
	Portal->LabelColor = Spec.LabelColor;
	Portal->ArmDelay = 1.5f;
	Portal->bCarryHeroVitals = Spec.bCarryHeroVitals;
	if (UMaterialInterface* MI = Spec.PortalMaterial.LoadSynchronous())
	{
		Portal->SetSurfaceMaterial(MI);
	}
	UGameplayStatics::FinishSpawningActor(Portal, Xf);
}

void UStageFlowSettings::HandleBossKilled(AActor* Boss)
{
	if (!Boss) return;
	UWorld* World = Boss->GetWorld();
	const UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::GetFromWorld(Boss);
	const FMapBaseVo* CurMap = Tables ? Tables->FindMapForWorld(Boss) : nullptr;
	const FMapBaseVo* NextMap = (CurMap && CurMap->NextMapID > 0) ? Tables->FindMapByID(CurMap->NextMapID) : nullptr;
	if (!World || !NextMap || NextMap->Level.IsNull()) return;

	// 记下脚下位置（Boss 之后会布娃娃 / 被销毁）
	FVector Loc = Boss->GetActorLocation();
	if (const ACharacter* C = Cast<ACharacter>(Boss))
	{
		Loc.Z -= C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StagePortalGround), false, Boss);
	if (World->LineTraceSingleByChannel(Hit, Loc + FVector(0, 0, 100), Loc - FVector(0, 0, 500), ECC_WorldStatic, Params))
	{
		Loc = Hit.ImpactPoint;
	}

	FStagePortalSpec Spec;
	Spec.NextLevel = NextMap->Level;
	Spec.PortalName = FText::FromString(CurMap->NextPortalName.IsEmpty() ? NextMap->MapName : CurMap->NextPortalName);
	Spec.PortalMaterial = CurMap->NextPortalMaterial;
	Spec.LabelColor = CurMap->NextPortalLabelColor;
	// 普通返营同样保留当前生命与怒气，只有在营地篝火休整时才会回满状态
	Spec.bCarryHeroVitals = true;

	const float Delay = GetDefault<UStageFlowSettings>()->PortalSpawnDelay;
	TWeakObjectPtr<UWorld> WeakWorld(World);
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakWorld, Spec, Loc]()
	{
		SpawnStagePortal(WeakWorld.Get(), Spec, Loc);
	}), FMath::Max(Delay, 0.01f), false);
}

void UStageFlowSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UStageFlowSubsystem::HandlePreLoadMap);
	WorldInitializedHandle = FWorldDelegates::OnWorldInitializedActors.AddWeakLambda(this, [this](const FActorsInitializedParams& Params)
	{
		UWorld* World = Params.World;
		if (!World || !World->IsGameWorld() || World->GetGameInstance() != GetGameInstance()) return;

		const FName LevelKey = ResolveLevelKey(World);
		if (PendingCampfirePose.IsSet() && PendingCampfirePose->Level == LevelKey)
		{
			// 此时玩家还未生成。等控制器接管新角色后，在首帧和各 Actor 的 BeginPlay 前恢复。
			World->OnWorldPreBeginPlay.AddLambda([World, Pose = PendingCampfirePose.GetValue()]()
			{
				APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
				AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
				if (!Hero) return;

				Hero->TeleportTo(Pose.Location, Pose.Facing, false, true);
				PC->SetControlRotation(Pose.View);

				// 弹簧臂注册时已记下出生点。把跟随起点同步到篝火，避免首帧从出生点追过来。
				if (USpringArmComponent* Arm = Hero->FindComponentByClass<USpringArmComponent>())
				{
					Arm->PreviousArmOrigin = Arm->GetComponentLocation() + Arm->TargetOffset;
					Arm->PreviousDesiredLoc = Arm->PreviousArmOrigin;
					Arm->PreviousDesiredRot = Arm->GetTargetRotation();
				}
			});
		}
		PendingCampfirePose.Reset();

		// 只配对本关手工放置、带相同 Hunt_N 标签的路线与怪物。路线始终留在场景中，
		// 因而死亡演出结束、尸体销毁、重建 HUD 都不会丢失目标或改变次序。
		TMap<FName, AMonsterCharacter*> Targets;
		TMap<FName, AActor*> Trails;
		static const FName Hunt(TEXT("Hunt"));
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			for (FName Key : It->Tags)
			{
				if (Key.GetComparisonIndex() != Hunt.GetComparisonIndex() || Key.GetNumber() <= 1) continue;
				if (AMonsterCharacter* Target = Cast<AMonsterCharacter>(*It))
					Targets.Add(Key, Target);
				else if (It->FindComponentByClass<USplineComponent>())
					Trails.Add(Key, *It);
			}
		}
		if (Trails.IsEmpty()) return;
		for (const auto& Pair : Trails)
		{
			const FName Key = Pair.Key;
			AMonsterCharacter* Target = Targets.FindRef(Key);
			if (!IsValid(Target))
			{
				UE_LOG(LogTemp, Warning, TEXT("Missing hunt target %s in %s"), *Key.ToString(), *LevelKey.ToString());
				continue;
			}
			const TWeakObjectPtr<AActor> Trail(Pair.Value);
			if (ClearedHunts.FindOrAdd(LevelKey).Contains(Key))
			{
				Trail->Tags.AddUnique(TEXT("HuntCleared"));
				Target->Destroy();
				continue;
			}
			Target->OnCharacterDeath.AddWeakLambda(this, [this, LevelKey, Key, Trail](ACombatCharacter*)
			{
				ClearedHunts.FindOrAdd(LevelKey).Add(Key);
				if (Trail.IsValid()) Trail->Tags.AddUnique(TEXT("HuntCleared"));
			});
		}
	});
}

void UStageFlowSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldInitializedActors.Remove(WorldInitializedHandle);
	ClearedHunts.Reset();
	ActiveHuntOrders.Reset();
	CompletedQuestLevels.Reset();
	FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
	PreLoadMapHandle.Reset();
	Pending = FHeroVitalsCarry();
	PendingCampfirePose.Reset();
	SavedPotionCharges = -1;
	bTransitionPending = false;
	Super::Deinitialize();
}

void UStageFlowSubsystem::HandlePreLoadMap(const FString& MapName)
{
	bTransitionPending = false;
	// 切关卡前再记一次血瓶数（喝药 / 买药时英雄已经随时记录，这里兜底）
	UWorld* World = GetWorld();
	if (const AHeroCharacter* Hero = World ? Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr)
	{
		SavePotionCharges(FMath::Clamp(Hero->PotionCharges, 0, Hero->PotionMaxCharges));
	}
}

UStageFlowSubsystem* UStageFlowSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UStageFlowSubsystem>() : nullptr;
}

void UStageFlowSubsystem::StashHeroVitals(AHeroCharacter* Hero)
{
	Pending = FHeroVitalsCarry();
	if (!IsValid(Hero) || !Hero->CharacterDataComp) return;
	Pending.bValid = true;
	Pending.HP = Hero->CharacterDataComp->GetCurrentHP();
	Pending.Rage = Hero->GetCurrentRage();
}

bool UStageFlowSubsystem::TakeHeroVitals(FHeroVitalsCarry& Out)
{
	Out = Pending;
	Pending = FHeroVitalsCarry();
	return Out.bValid;
}

FName UStageFlowSubsystem::ResolveLevelKey(const UObject* WorldContext)
{
	if (!WorldContext) return NAME_None;
	const FString LevelName = UGameplayStatics::GetCurrentLevelName(WorldContext, true);
	return LevelName.IsEmpty() ? NAME_None : FName(*LevelName);
}

int32 UStageFlowSubsystem::GetActiveHuntOrder(const UObject* WorldContext)
{
	const UStageFlowSubsystem* Flow = Get(WorldContext);
	const FName Key = ResolveLevelKey(WorldContext);
	if (!Flow || Key.IsNone() || Flow->CompletedQuestLevels.Contains(Key))
	{
		return 0;
	}
	return Flow->ActiveHuntOrders.FindRef(Key);
}

void UStageFlowSubsystem::SetActiveHuntOrder(const UObject* WorldContext, int32 Order)
{
	UStageFlowSubsystem* Flow = Get(WorldContext);
	const FName Key = ResolveLevelKey(WorldContext);
	if (!Flow || Key.IsNone() || Flow->CompletedQuestLevels.Contains(Key))
	{
		return;
	}
	if (Order <= 0)
	{
		Flow->ActiveHuntOrders.Remove(Key);
	}
	else
	{
		Flow->ActiveHuntOrders.Add(Key, Order);
	}
}

bool UStageFlowSubsystem::IsLevelHuntQuestCompleted(const UObject* WorldContext)
{
	const UStageFlowSubsystem* Flow = Get(WorldContext);
	const FName Key = ResolveLevelKey(WorldContext);
	return Flow && !Key.IsNone() && Flow->CompletedQuestLevels.Contains(Key);
}

void UStageFlowSubsystem::CompleteLevelHuntQuest(const UObject* WorldContext)
{
	UStageFlowSubsystem* Flow = Get(WorldContext);
	const FName Key = ResolveLevelKey(WorldContext);
	if (!Flow || Key.IsNone())
	{
		return;
	}
	Flow->CompletedQuestLevels.Add(Key);
	Flow->ActiveHuntOrders.Remove(Key);
	if (UGameInstance* GI = Flow->GetGameInstance())
	{
		if (UHeroSaveSubsystem* SaveSub = GI->GetSubsystem<UHeroSaveSubsystem>())
		{
			SaveSub->SaveNow();
		}
	}
}

void UStageFlowSubsystem::RestoreCompletedQuestLevels(const TArray<FName>& Levels)
{
	CompletedQuestLevels.Reset();
	for (const FName& LevelKey : Levels)
	{
		if (!LevelKey.IsNone())
		{
			CompletedQuestLevels.Add(LevelKey);
			ActiveHuntOrders.Remove(LevelKey);
		}
	}
}

bool UStageFlowSubsystem::ResolveCampReturnTransform(UWorld* World, FVector& OutLocation, FRotator& OutRotation)
{
	if (!World) return false;

	FVector CampAnchor = FVector::ZeroVector;
	bool bHasCampAnchor = false;
	static const FName CampTag(TEXT("MinimapCamp"));
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->ActorHasTag(CampTag))
		{
			CampAnchor = It->GetActorLocation();
			bHasCampAnchor = true;
			break;
		}
	}

	APlayerStart* BestStart = nullptr;
	double BestDistSq = TNumericLimits<double>::Max();
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		const double DistSq = bHasCampAnchor ? FVector::DistSquared2D(It->GetActorLocation(), CampAnchor) : 0.0;
		if (!BestStart || DistSq < BestDistSq)
		{
			BestStart = *It;
			BestDistSq = DistSq;
		}
	}
	if (BestStart)
	{
		OutLocation = BestStart->GetActorLocation();
		OutRotation = FRotator(0.0, BestStart->GetActorRotation().Yaw, 0.0);
		return true;
	}
	if (bHasCampAnchor)
	{
		OutLocation = CampAnchor + FVector(0.0, 0.0, 100.0);
		OutRotation = FRotator::ZeroRotator;
		return true;
	}
	return false;
}

bool UStageFlowSubsystem::IsHeroNearCamp(const UObject* WorldContext, float RadiusCm)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return false;

	const UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::GetFromWorld(World);
	if (!Tables || !Tables->IsCampWorld(World))
	{
		return false;
	}

	const APawn* HeroPawn = UGameplayStatics::GetPlayerPawn(World, 0);
	if (!HeroPawn) return false;

	const FVector HeroLoc = HeroPawn->GetActorLocation();
	const double SafeRadiusSq = FMath::Square(static_cast<double>(FMath::Max(100.0f, RadiusCm)));

	static const FName CampTag(TEXT("MinimapCamp"));
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->ActorHasTag(CampTag) && FVector::DistSquared2D(HeroLoc, It->GetActorLocation()) <= SafeRadiusSq)
		{
			return true;
		}
	}
	for (TActorIterator<ACampfireRestActor> It(World); It; ++It)
	{
		if (FVector::DistSquared2D(HeroLoc, It->GetActorLocation()) <= SafeRadiusSq)
		{
			return true;
		}
	}
	return false;
}

bool UStageFlowSubsystem::RestAtCampfire(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UStageFlowSubsystem* Flow = Get(World);
	if (!World || !Flow || Flow->bTransitionPending) return false;

	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	if (!Hero || !Hero->IsAlive()) return false;

	const FName LevelKey = ResolveLevelKey(World);
	if (LevelKey.IsNone()) return false;

	const FCampfirePose RestPose{LevelKey, Hero->GetActorLocation(), Hero->GetActorRotation(), Hero->GetControlRotation()};
	Flow->bTransitionPending = true;

	// 1. 立即回复满血与满体力，并清空跨关带血缓存（重载后保持满状态）
	if (Hero->CharacterDataComp)
	{
		Hero->CharacterDataComp->SetCurrentHP(FMath::Max(1, Hero->CharacterDataComp->GetMaxHP()));
	}
	if (Hero->StaminaComp)
	{
		Hero->StaminaComp->RefillFull();
	}
	Flow->Pending = FHeroVitalsCarry();

	// 2. 清空本关已击败首领记录（保留主线完结标记与追踪进度），准备整图刷新怪物与首领
	Flow->ClearedHunts.Remove(LevelKey);

	// 3. 休整时保存英雄进度
	if (UGameInstance* GI = Flow->GetGameInstance())
	{
		if (UHeroSaveSubsystem* SaveSub = GI->GetSubsystem<UHeroSaveSubsystem>())
		{
			SaveSub->SaveNow();
		}
	}

	// 4. 短暂淡黑后重载当前关卡，野外小怪与所有首领全部刷新
	constexpr float FadeSeconds = 0.35f;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
	{
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, FadeSeconds, FLinearColor::Black, false, true);
		}
	}

	TWeakObjectPtr<UWorld> WeakWorld(World);
	TWeakObjectPtr<UStageFlowSubsystem> WeakFlow(Flow);
	FTimerHandle RestTimerHandle;
	World->GetTimerManager().SetTimer(RestTimerHandle, FTimerDelegate::CreateLambda([WeakWorld, WeakFlow, RestPose]()
	{
		UStageFlowSubsystem* FlowPtr = WeakFlow.Get();
		if (!FlowPtr) return;
		UWorld* TargetWorld = WeakWorld.Get();
		if (!TargetWorld)
		{
			FlowPtr->bTransitionPending = false;
			return;
		}
		FlowPtr->PendingCampfirePose = RestPose;
		UGameplayStatics::OpenLevel(TargetWorld, RestPose.Level);
	}), FadeSeconds + 0.03f, false);

	return true;
}

bool UStageFlowSubsystem::ReturnToCampNoHeal(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UStageFlowSubsystem* Flow = Get(World);
	if (!World || !Flow || Flow->bTransitionPending) return false;

	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	if (!Hero || !Hero->IsAlive()) return false;

	const UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::GetFromWorld(World);
	if (Tables && Tables->IsCampWorld(World))
	{
		// 同地图营地（如灰门峡道）：不重载关卡，保留当前血量/怒气与已击杀状态，淡出后直接传回营地入口
		FVector DestLoc = FVector::ZeroVector;
		FRotator DestRot = FRotator::ZeroRotator;
		if (!ResolveCampReturnTransform(World, DestLoc, DestRot))
		{
			return false;
		}

		Flow->bTransitionPending = true;
		constexpr float FadeOutSec = 0.22f;
		constexpr float FadeInSec = 0.32f;
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
		{
			if (PC->PlayerCameraManager)
			{
				PC->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, FadeOutSec, FLinearColor::Black, false, true);
			}
		}

		TWeakObjectPtr<UWorld> WeakWorld(World);
		TWeakObjectPtr<UStageFlowSubsystem> WeakFlow(Flow);
		FTimerHandle TeleportTimerHandle;
		World->GetTimerManager().SetTimer(TeleportTimerHandle, FTimerDelegate::CreateLambda([WeakWorld, WeakFlow, DestLoc, DestRot, FadeInSec]()
		{
			if (UStageFlowSubsystem* FlowPtr = WeakFlow.Get())
			{
				FlowPtr->bTransitionPending = false;
			}
			UWorld* TargetWorld = WeakWorld.Get();
			if (!TargetWorld) return;

			if (AHeroCharacter* TargetHero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(TargetWorld, 0)))
			{
				if (UCharacterMovementComponent* MoveComp = TargetHero->GetCharacterMovement())
				{
					MoveComp->StopMovementImmediately();
				}
				if (UAnimInstance* AnimInst = TargetHero->GetMesh() ? TargetHero->GetMesh()->GetAnimInstance() : nullptr)
				{
					AnimInst->Montage_Stop(0.1f);
				}
				TargetHero->TeleportTo(DestLoc, DestRot, false, true);
			}
			if (APlayerController* TargetPC = UGameplayStatics::GetPlayerController(TargetWorld, 0))
			{
				TargetPC->SetControlRotation(DestRot);
				if (TargetPC->PlayerCameraManager)
				{
					TargetPC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, FadeInSec, FLinearColor::Black, false, false);
				}
			}
		}), FadeOutSec + 0.02f, false);

		return true;
	}

	// 独立战斗地图返回营地地图：原样携带当前血量与怒气（不回血）
	const TSoftObjectPtr<UWorld> CampMap = Tables ? Tables->GetDefaultCampLevel() : TSoftObjectPtr<UWorld>();
	if (CampMap.IsNull())
	{
		return false;
	}

	Flow->bTransitionPending = true;
	Flow->StashHeroVitals(Hero);

	constexpr float TravelFadeSec = 0.30f;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
	{
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, TravelFadeSec, FLinearColor::Black, false, true);
		}
	}

	TWeakObjectPtr<UWorld> WeakWorld(World);
	TWeakObjectPtr<UStageFlowSubsystem> WeakFlow(Flow);
	FTimerHandle TravelTimerHandle;
	World->GetTimerManager().SetTimer(TravelTimerHandle, FTimerDelegate::CreateLambda([WeakWorld, WeakFlow, CampMap]()
	{
		UWorld* TargetWorld = WeakWorld.Get();
		if (!TargetWorld)
		{
			if (UStageFlowSubsystem* FlowPtr = WeakFlow.Get())
			{
				FlowPtr->bTransitionPending = false;
			}
			return;
		}
		UGameplayStatics::OpenLevelBySoftObjectPtr(TargetWorld, CampMap);
	}), TravelFadeSec + 0.02f, false);

	return true;
}
