#include "basic_tps/Core/World/StageFlow.h"

#include "basic_tps/Core/World/PortalActor.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/TableData/MapBaseVo.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "Engine/GameInstance.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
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
	// 去下一个战斗关卡：生命 / 体力 / 怒气原样带过去；回营地不带
	Spec.bCarryHeroVitals = (NextMap->MapType != EMapType::Camp);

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
}

void UStageFlowSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
	PreLoadMapHandle.Reset();
	Pending = FHeroVitalsCarry();
	SavedPotionCharges = -1;
	Super::Deinitialize();
}

void UStageFlowSubsystem::HandlePreLoadMap(const FString& MapName)
{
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
	Pending.Stamina = Hero->CharacterDataComp->GetCurrentMP();
	Pending.Rage = Hero->GetCurrentRage();
}

bool UStageFlowSubsystem::TakeHeroVitals(FHeroVitalsCarry& Out)
{
	Out = Pending;
	Pending = FHeroVitalsCarry();
	return Out.bValid;
}
