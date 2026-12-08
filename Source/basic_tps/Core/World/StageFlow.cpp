#include "basic_tps/Core/World/StageFlow.h"

#include "basic_tps/Core/World/PortalActor.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/SkillSystem/SkillSystemSettings.h"
#include "Engine/GameInstance.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"

static TSoftObjectPtr<UWorld> MapPtr(const TCHAR* Path)
{
	return TSoftObjectPtr<UWorld>(FSoftObjectPath(Path));
}

UStageFlowSettings::UStageFlowSettings()
{
	PortalClass = TSoftClassPtr<APortalActor>(FSoftObjectPath(TEXT("/Game/World/Portal/BP_Portal.BP_Portal_C")));

	auto Add = [this](const TCHAR* Level, const TCHAR* Next, const TCHAR* Name, const TCHAR* MI, FLinearColor Color, bool bExp)
	{
		FStageFlowEntry& E = Stages.AddDefaulted_GetRef();
		E.Level = MapPtr(Level);
		E.NextLevel = MapPtr(Next);
		E.PortalName = FText::FromString(Name);
		E.PortalMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(MI));
		E.LabelColor = Color;
		E.bBossGivesSkillExp = bExp;
	};
	Add(TEXT("/Game/Maps/Map01/Lvl_Map01_01.Lvl_Map01_01"), TEXT("/Game/Maps/Map01/Lvl_Map01_02.Lvl_Map01_02"),
		TEXT("骷髅山谷 · 二"), TEXT("/Game/World/Portal/MI_Portal_Purple.MI_Portal_Purple"), FLinearColor(0.75f, 0.55f, 1.0f), true);
	Add(TEXT("/Game/Maps/Map01/Lvl_Map01_02.Lvl_Map01_02"), TEXT("/Game/Maps/Map01/Lvl_Map01_03.Lvl_Map01_03"),
		TEXT("骷髅山谷 · 三"), TEXT("/Game/World/Portal/MI_Portal_Red.MI_Portal_Red"), FLinearColor(1.0f, 0.5f, 0.4f), true);
	Add(TEXT("/Game/Maps/Map01/Lvl_Map01_03.Lvl_Map01_03"), TEXT("/Game/Maps/Camp/Lvl_Camp01.Lvl_Camp01"),
		TEXT("返回营地"), TEXT("/Game/World/Portal/MI_Portal_Gold.MI_Portal_Gold"), FLinearColor(1.0f, 0.85f, 0.55f), false);
}

const FStageFlowEntry* UStageFlowSettings::FindForWorld(const UObject* WorldContext)
{
	if (!WorldContext) return nullptr;
	const FString Current = UGameplayStatics::GetCurrentLevelName(WorldContext, true);
	for (const FStageFlowEntry& E : GetDefault<UStageFlowSettings>()->Stages)
	{
		if (!E.Level.IsNull() && E.Level.GetAssetName() == Current) return &E;
	}
	return nullptr;
}

bool UStageFlowSettings::BossGivesSkillExp(const UObject* WorldContext)
{
	const FStageFlowEntry* E = FindForWorld(WorldContext);
	return !E || E->bBossGivesSkillExp;
}

static void SpawnStagePortal(UWorld* World, FStageFlowEntry Entry, FVector Location)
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
	Portal->TargetLevel = Entry.NextLevel;
	Portal->DisplayName = Entry.PortalName;
	Portal->LabelColor = Entry.LabelColor;
	Portal->ArmDelay = 1.5f;
	// 去下一个战斗关卡：生命 / 体力 / 怒气原样带过去；回营地不带
	const USkillSystemSettings* SkillSettings = GetDefault<USkillSystemSettings>();
	Portal->bCarryHeroVitals = !(SkillSettings && !SkillSettings->CampLevel.IsNull()
		&& Entry.NextLevel.GetAssetName() == SkillSettings->CampLevel.GetAssetName());
	if (UMaterialInterface* MI = Entry.PortalMaterial.LoadSynchronous())
	{
		Portal->SetSurfaceMaterial(MI);
	}
	UGameplayStatics::FinishSpawningActor(Portal, Xf);
}

void UStageFlowSettings::HandleBossKilled(AActor* Boss)
{
	if (!Boss) return;
	UWorld* World = Boss->GetWorld();
	const FStageFlowEntry* Found = FindForWorld(Boss);
	if (!World || !Found || Found->NextLevel.IsNull()) return;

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

	const FStageFlowEntry Entry = *Found;
	const float Delay = GetDefault<UStageFlowSettings>()->PortalSpawnDelay;
	TWeakObjectPtr<UWorld> WeakWorld(World);
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakWorld, Entry, Loc]()
	{
		SpawnStagePortal(WeakWorld.Get(), Entry, Loc);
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
	bHasCarriedPotionCharges = false;
	CarriedPotionCharges = 0;
	Super::Deinitialize();
}

void UStageFlowSubsystem::HandlePreLoadMap(const FString& MapName)
{
	UWorld* World = GetWorld();
	const FString SourceLevel = World ? UGameplayStatics::GetCurrentLevelName(World, true) : FString();
	const USkillSystemSettings* SkillSettings = GetDefault<USkillSystemSettings>();
	const FString CampName = (SkillSettings && !SkillSettings->CampLevel.IsNull()) ? SkillSettings->CampLevel.GetAssetName() : FString();

	// 只有离开营地切往其他关卡时才恢复血瓶数量；其余跨场景保留当前剩余瓶数
	if (!CampName.IsEmpty() && SourceLevel == CampName)
	{
		bHasCarriedPotionCharges = false;
		CarriedPotionCharges = 0;
		return;
	}

	if (const AHeroCharacter* Hero = World ? Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr)
	{
		bHasCarriedPotionCharges = true;
		CarriedPotionCharges = FMath::Clamp(Hero->PotionCharges, 0, Hero->PotionMaxCharges);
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

bool UStageFlowSubsystem::TakePotionCharges(int32& OutCharges)
{
	if (!bHasCarriedPotionCharges)
	{
		return false;
	}
	OutCharges = CarriedPotionCharges;
	bHasCarriedPotionCharges = false;
	CarriedPotionCharges = 0;
	return true;
}
