#include "basic_tps/Core/Loot/LootWorldSubsystem.h"
#include "basic_tps/Core/Shop/ShopNpcActor.h"
#include "basic_tps/Core/World/CampfireRestActor.h"

#include "Data/ItemDatabaseSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Blueprint/UserWidget.h"
#include "Components/WidgetComponent.h"
#include "Inventory/InventoryGridComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Loot/LootGeneratorSubsystem.h"
#include "Sound/SoundBase.h"
#include "basic_tps/Core/Loot/ExpOrbActor.h"
#include "basic_tps/Core/Loot/LootDropComponent.h"
#include "basic_tps/Core/Loot/LootPickupActor.h"
#include "basic_tps/Core/Loot/LootSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogLootWorld, Log, All);

class FLootPickupInputProcessor : public IInputProcessor
{
public:
	explicit FLootPickupInputProcessor(ULootWorldSubsystem* InOwner) : Owner(InOwner) {}
	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		ULootWorldSubsystem* Sub = Owner.Get();
		return Sub && Sub->HandleKeyDown(InKeyEvent.GetKey(), InKeyEvent.IsRepeat());
	}

private:
	TWeakObjectPtr<ULootWorldSubsystem> Owner;
};

bool ULootWorldSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		return World->IsGameWorld();
	}
	return false;
}

void ULootWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (FSlateApplication::IsInitialized())
	{
		InputProcessor = MakeShared<FLootPickupInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor);
	}
	RegisterConsoleCommands();
}

void ULootWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	ULootDropComponent::AssignLevelGuarantees(InWorld);
}

void ULootWorldSubsystem::Deinitialize()
{
	UnregisterConsoleCommands();
	if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();
	ActivePickups.Empty();
	Super::Deinitialize();
}

ULootWorldSubsystem* ULootWorldSubsystem::Get(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULootWorldSubsystem>() : nullptr;
}

void ULootWorldSubsystem::RegisterPickup(ALootPickupActor* Pickup)
{
	if (Pickup)
	{
		ActivePickups.AddUnique(Pickup);
	}
}

void ULootWorldSubsystem::UnregisterPickup(ALootPickupActor* Pickup)
{
	ActivePickups.Remove(Pickup);
}

bool ULootWorldSubsystem::HandleKeyDown(const FKey& Key, bool bIsRepeat)
{
	if (bIsRepeat || Key != EKeys::F) return false;
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return false;

	// 背包、技能等菜单开着时也能按 F 拾取（和 WASD 一样）；只有游戏暂停或正在往输入框打字（控制台等）时不拾取
	if (UGameplayStatics::IsGamePaused(World)) return false;
	if (FSlateApplication::IsInitialized())
	{
		const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
		const FName FocusedType = Focused.IsValid() ? Focused->GetType() : NAME_None;
		if (FocusedType == TEXT("SEditableText") || FocusedType == TEXT("SMultiLineEditableText"))
		{
			return false;
		}
	}
	// 先捡地上的东西；附近没东西捡再找营地商人（交易界面开着时 F 关掉它），最后尝试营地篝火休整
	if (TryPickupNearestForPlayer(PickupRadius))
	{
		return true;
	}
	if (AShopNpcActor::TryInteract(GetWorld()))
	{
		return true;
	}
	return ACampfireRestActor::TryInteract(GetWorld());
}

ALootPickupActor* ULootWorldSubsystem::FindNearestPickupForPlayer(float MaxDistance)
{
	UWorld* World = GetWorld();
	APawn* PlayerPawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!PlayerPawn) return nullptr;

	const FVector PlayerLoc = PlayerPawn->GetActorLocation();
	float BestDistSq = FMath::Square(MaxDistance);
	ALootPickupActor* BestPickup = nullptr;

	for (int32 i = ActivePickups.Num() - 1; i >= 0; --i)
	{
		ALootPickupActor* Pickup = ActivePickups[i].Get();
		if (!Pickup || Pickup->IsPickedUp())
		{
			ActivePickups.RemoveAtSwap(i);
			continue;
		}
		if (!Pickup->HasLanded()) continue;

		const float DistSq = FVector::DistSquared(PlayerLoc, Pickup->GetActorLocation());
		if (DistSq <= BestDistSq)
		{
			BestDistSq = DistSq;
			BestPickup = Pickup;
		}
	}
	return BestPickup;
}

ALootPickupActor* ULootWorldSubsystem::GetFocusedPickup()
{
	if (FocusedFrame != GFrameCounter)
	{
		FocusedFrame = GFrameCounter;
		FocusedPickup = FindNearestPickupForPlayer(PickupRadius);
	}
	return FocusedPickup.Get();
}

ALootPickupActor* ULootWorldSubsystem::FindPickupByLabelAt(const FVector2D& ScreenPos) const
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	FVector ViewLoc = FVector::ZeroVector;
	bool bHasView = false;
	if (PC)
	{
		FRotator ViewRot;
		PC->GetPlayerViewPoint(ViewLoc, ViewRot);
		bHasView = true;
	}

	ALootPickupActor* BestPickup = nullptr;
	double BestDistSq = TNumericLimits<double>::Max();

	for (const TWeakObjectPtr<ALootPickupActor>& WeakPickup : ActivePickups)
	{
		ALootPickupActor* Pickup = WeakPickup.Get();
		if (!Pickup || Pickup->IsPickedUp() || !Pickup->HasLanded()) continue;

		const UWidgetComponent* Comp = Pickup->LabelWidgetComp;
		if (!Comp || !Comp->IsVisible()) continue;

		const UUserWidget* Label = Comp->GetWidget();
		if (!Label || !Label->IsVisible() || Label->GetRenderOpacity() <= 0.01f) continue;

		if (PC)
		{
			FVector2D DummyProjected;
			if (!PC->ProjectWorldLocationToScreen(Comp->GetComponentLocation(), DummyProjected, true))
			{
				continue;
			}
		}

		const FGeometry& Geo = Label->GetCachedGeometry();
		if (Geo.GetLocalSize().IsNearlyZero() || !Geo.IsUnderLocation(ScreenPos)) continue;

		const double DistSq = bHasView ? FVector::DistSquared(ViewLoc, Comp->GetComponentLocation()) : 0.0;
		if (!BestPickup || DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestPickup = Pickup;
		}
	}
	return BestPickup;
}

void ULootWorldSubsystem::SetHoveredPickup(ALootPickupActor* Pickup)
{
	HoveredPickup = Pickup;
}

ALootPickupActor* ULootWorldSubsystem::GetHoveredPickup() const
{
	ALootPickupActor* Pickup = HoveredPickup.Get();
	return (Pickup && !Pickup->IsPickedUp()) ? Pickup : nullptr;
}

bool ULootWorldSubsystem::TryPickupNearestForPlayer(float MaxDistance)
{
	ALootPickupActor* BestPickup = FindNearestPickupForPlayer(MaxDistance);
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	return (BestPickup && PlayerPawn) ? BestPickup->TryPickupBy(PlayerPawn) : false;
}

bool ULootWorldSubsystem::DropItemOnGround(const FItemInstance& Item, AActor* Dropper)
{
	UWorld* World = GetWorld();
	if (!World || !Item.IsValid() || !IsValid(Dropper))
	{
		return false;
	}
	FLootDropResult Result;
	Result.Item = Item;

	// 从胸口高度抛到面前 1.1～1.5 米的地面，左右随机一点，连丢几件不会叠在一起
	const FVector Center = Dropper->GetActorLocation() + FVector(0.f, 0.f, 40.f);
	const FVector Fwd = Dropper->GetActorForwardVector().GetSafeNormal2D();
	const float Angle = FMath::Atan2(Fwd.Y, Fwd.X) + FMath::FRandRange(-0.45f, 0.45f);
	const FVector Target = ALootPickupActor::FindGroundPoint(World, Center, Angle, FMath::FRandRange(110.f, 150.f), Dropper, -120.0f);
	const FVector Start = Center + Fwd * 40.f;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ALootPickupActor* Pickup = World->SpawnActor<ALootPickupActor>(ALootPickupActor::ResolvePickupClass(), Start, FRotator::ZeroRotator, Params);
	if (!Pickup)
	{
		return false;
	}
	Pickup->InitializeLoot(Result, Start, Target, 70.f);
	return true;
}

void ULootWorldSubsystem::SpawnTestLootAtPlayer(FName ProfileId, int32 MonsterLevel, float MagicFind, int32 BaseGold)
{
	UWorld* World = GetWorld();
	APawn* PlayerPawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	ULootGeneratorSubsystem* LootSub = ULootGeneratorSubsystem::Get(World);
	if (!World || !PlayerPawn || !LootSub) return;

	FLootContext Ctx;
	Ctx.MonsterLevel = FMath::Max(1, MonsterLevel);
	Ctx.MagicFind = MagicFind;
	Ctx.BaseGold = BaseGold;
	Ctx.bIsFirstKill = true;

	TArray<FLootDropResult> Results;
	const FName Resolved = LootSub->ResolveProfileId(ProfileId, 0, EMonsterLootTier::Boss);
	LootSub->RollLoot(Resolved, Ctx, Results);

	const FVector Origin = PlayerPawn->GetActorLocation() + PlayerPawn->GetActorForwardVector() * 140.0f + FVector(0.f, 0.f, 40.f);

	int32 TotalGold = 0;
	TArray<FLootDropResult> ItemResults;
	ItemResults.Reserve(Results.Num());
	for (const FLootDropResult& R : Results)
	{
		if (R.bIsGold)
		{
			TotalGold += FMath::Max(0, R.GoldAmount);
		}
		else
		{
			ItemResults.Add(R);
		}
	}

	const int32 Count = ItemResults.Num();
	const float BaseAngle = FMath::FRandRange(0.f, TWO_PI);

	for (int32 i = 0; i < Count; ++i)
	{
		const float Angle = BaseAngle + (TWO_PI * static_cast<float>(i) / FMath::Max(1, Count));
		const float Radius = FMath::FRandRange(80.f, 170.f);
		const FVector Target = ALootPickupActor::FindGroundPoint(World, Origin, Angle, Radius, PlayerPawn, -120.0f);

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ALootPickupActor* Pickup = World->SpawnActor<ALootPickupActor>(ALootPickupActor::ResolvePickupClass(), Origin, FRotator::ZeroRotator, Params))
		{
			Pickup->InitializeLoot(ItemResults[i], Origin, Target, 100.f);
		}
	}

	int32 GoldOrbs = 0;
	if (TotalGold > 0)
	{
		GoldOrbs = SpawnGoldOrbs(Origin + FVector(0.f, 0.f, 15.f), TotalGold, PlayerPawn, PlayerPawn);
	}

	UE_LOG(LogLootWorld, Display, TEXT("[Loot.SpawnHere] Profile=%s -> 生成 %d 件装备 + %d 枚金币球（共 %d 金币）"),
		*Resolved.ToString(), ItemResults.Num(), GoldOrbs, TotalGold);
}

namespace
{
	struct FExpOrbSpec
	{
		int32 Amount = 0;
		EExpOrbTier Tier = EExpOrbTier::Small;
	};

	void SplitExpIntoOrbs(int32 TotalExp, TArray<FExpOrbSpec>& OutSpecs)
	{
		OutSpecs.Reset();
		if (TotalExp <= 0)
		{
			return;
		}
		if (TotalExp < 3)
		{
			OutSpecs.Add({ TotalExp, EExpOrbTier::Small });
			return;
		}

		// 按经验量级拆分出高观赏性的“大魂核 + 中灵晶 + 小灵珠”组合，保证每颗经验总和精确等于 TotalExp
		int32 LargeCount = 0;
		int32 MediumCount = 0;
		int32 SmallCount = 0;

		if (TotalExp <= 45)
		{
			SmallCount = 3;
		}
		else if (TotalExp <= 160)
		{
			MediumCount = 1;
			SmallCount = 3;
		}
		else if (TotalExp <= 550)
		{
			MediumCount = 2;
			SmallCount = 4;
		}
		else if (TotalExp <= 1600)
		{
			LargeCount = 1;
			MediumCount = 3;
			SmallCount = 4;
		}
		else
		{
			LargeCount = 2;
			MediumCount = 3;
			SmallCount = 4;
		}

		// 按权重分配经验：Large=5, Medium=2.5, Small=1
		const float TotalWeight = LargeCount * 5.0f + MediumCount * 2.5f + SmallCount * 1.0f;
		int32 Remaining = TotalExp;

		auto AddGroup = [&](int32 Count, EExpOrbTier Tier, float Weight)
		{
			for (int32 i = 0; i < Count; ++i)
			{
				const int32 Share = FMath::Max(1, FMath::RoundToInt(static_cast<float>(TotalExp) * (Weight / TotalWeight)));
				OutSpecs.Add({ Share, Tier });
				Remaining -= Share;
			}
		};

		AddGroup(LargeCount, EExpOrbTier::Large, 5.0f);
		AddGroup(MediumCount, EExpOrbTier::Medium, 2.5f);
		AddGroup(SmallCount, EExpOrbTier::Small, 1.0f);

		// 把舍入误差精准修正到第一颗（最大档位）球上，确保 1 点不差
		if (OutSpecs.Num() > 0 && Remaining != 0)
		{
			OutSpecs[0].Amount = FMath::Max(1, OutSpecs[0].Amount + Remaining);
		}
	}
}

void ULootWorldSubsystem::EnsureOrbSoundsLoaded()
{
	if (bLoadedOrbSounds)
	{
		return;
	}
	bLoadedOrbSounds = true;
	if (const ULootSettings* Settings = GetDefault<ULootSettings>())
	{
		CachedOrbSpawnSound = Settings->ExpOrbSpawnSound.LoadSynchronous();
		CachedOrbPickupSound = Settings->ExpOrbPickupSound.LoadSynchronous();
		CachedGoldSpawnSound = Settings->GoldOrbSpawnSound.LoadSynchronous();
		CachedGoldPickupSound = Settings->GoldOrbPickupSound.LoadSynchronous();
	}
}

int32 ULootWorldSubsystem::SpawnExpOrbs(const FVector& Origin, int32 TotalExp, const AActor* SourceActor, AActor* PreferredCollector)
{
	UWorld* World = GetWorld();
	if (!World || TotalExp <= 0)
	{
		return 0;
	}

	EnsureOrbSoundsLoaded();

	TArray<FExpOrbSpec> Specs;
	SplitExpIntoOrbs(TotalExp, Specs);
	if (Specs.Num() == 0)
	{
		return 0;
	}

	UClass* OrbClass = AExpOrbActor::ResolveOrbClass();
	const int32 Count = Specs.Num();
	const float BaseAngle = FMath::FRandRange(0.0f, TWO_PI);
	int32 SpawnedCount = 0;

	for (int32 i = 0; i < Count; ++i)
	{
		const FExpOrbSpec& Spec = Specs[i];
		const float Angle = BaseAngle + (TWO_PI * static_cast<float>(i) / static_cast<float>(Count)) + FMath::FRandRange(-0.28f, 0.28f);
		const float SpreadRadius = (Spec.Tier == EExpOrbTier::Large)
			? FMath::FRandRange(75.0f, 130.0f)
			: FMath::FRandRange(105.0f, 215.0f);

		const FVector GroundLoc = ALootPickupActor::FindGroundPoint(World, Origin, Angle, SpreadRadius, SourceActor, -55.0f);
		const float ArcHeight = (Spec.Tier == EExpOrbTier::Large)
			? FMath::FRandRange(120.0f, 155.0f)
			: FMath::FRandRange(85.0f, 140.0f);
		const float LaunchDur = FMath::FRandRange(0.42f, 0.58f);
		// 错峰保护期：既完整展示怪物倒地+爆球抛物，又让连吸呈现“叮-叮-叮-叮”的节奏瀑布感
		const float GraceSec = 0.56f + static_cast<float>(i) * 0.065f + FMath::FRandRange(0.0f, 0.05f);

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AExpOrbActor* Orb = World->SpawnActor<AExpOrbActor>(OrbClass, Origin, FRotator::ZeroRotator, Params))
		{
			Orb->InitializeOrb(Spec.Amount, Spec.Tier, Origin, GroundLoc, ArcHeight, LaunchDur, GraceSec, PreferredCollector);
			++SpawnedCount;
		}
	}

	if (SpawnedCount > 0 && CachedOrbSpawnSound)
	{
		UGameplayStatics::PlaySoundAtLocation(World, CachedOrbSpawnSound, Origin, 0.72f, FMath::FRandRange(0.94f, 1.08f));
	}

	return SpawnedCount;
}

int32 ULootWorldSubsystem::SpawnGoldOrbs(const FVector& Origin, int32 TotalGold, const AActor* SourceActor, AActor* PreferredCollector)
{
	UWorld* World = GetWorld();
	if (!World || TotalGold <= 0)
	{
		return 0;
	}

	EnsureOrbSoundsLoaded();

	TArray<FExpOrbSpec> Specs;
	SplitExpIntoOrbs(TotalGold, Specs);
	if (Specs.Num() == 0)
	{
		return 0;
	}

	UClass* GoldClass = AExpOrbActor::ResolveGoldOrbClass();
	const int32 Count = Specs.Num();
	const float BaseAngle = FMath::FRandRange(0.0f, TWO_PI);
	int32 SpawnedCount = 0;

	for (int32 i = 0; i < Count; ++i)
	{
		const FExpOrbSpec& Spec = Specs[i];
		const float Angle = BaseAngle + (TWO_PI * static_cast<float>(i) / static_cast<float>(Count)) + FMath::FRandRange(-0.30f, 0.30f);
		const float SpreadRadius = (Spec.Tier == EExpOrbTier::Large)
			? FMath::FRandRange(80.0f, 145.0f)
			: FMath::FRandRange(115.0f, 230.0f);

		const FVector GroundLoc = ALootPickupActor::FindGroundPoint(World, Origin, Angle, SpreadRadius, SourceActor, -55.0f);
		const float ArcHeight = (Spec.Tier == EExpOrbTier::Large)
			? FMath::FRandRange(115.0f, 155.0f)
			: FMath::FRandRange(80.0f, 138.0f);
		const float LaunchDur = FMath::FRandRange(0.40f, 0.56f);
		const float GraceSec = 0.52f + static_cast<float>(i) * 0.06f + FMath::FRandRange(0.0f, 0.05f);

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AExpOrbActor* Orb = World->SpawnActor<AExpOrbActor>(GoldClass, Origin, FRotator::ZeroRotator, Params))
		{
			Orb->PayloadType = EExpOrbPayloadType::Gold;
			Orb->InitializeOrb(Spec.Amount, Spec.Tier, Origin, GroundLoc, ArcHeight, LaunchDur, GraceSec, PreferredCollector);
			++SpawnedCount;
		}
	}

	if (SpawnedCount > 0 && CachedGoldSpawnSound)
	{
		UGameplayStatics::PlaySoundAtLocation(World, CachedGoldSpawnSound, Origin, 0.78f, FMath::FRandRange(0.95f, 1.07f));
	}

	return SpawnedCount;
}

void ULootWorldSubsystem::NotifyExpOrbAbsorbed(EExpOrbTier Tier, const FVector& Location)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	EnsureOrbSoundsLoaded();

	const double Now = World->GetTimeSeconds();
	if (Now - LastOrbPickupTime <= 0.90)
	{
		OrbPickupStreak = FMath::Min(OrbPickupStreak + 1, 9);
	}
	else
	{
		OrbPickupStreak = 0;
	}
	LastOrbPickupTime = Now;

	if (!CachedOrbPickupSound)
	{
		return;
	}
	// 极高密度同帧连吸时轻微限频，避免音频爆音
	if (Now - LastOrbSoundPlayTime < 0.032)
	{
		return;
	}
	LastOrbSoundPlayTime = Now;

	// 五声音阶连续升调，越吸越爽（大魂核略低沉厚重且音量更饱满）
	static constexpr float PentatonicPitchTable[10] = {
		0.96f, 1.078f, 1.210f, 1.438f, 1.615f,
		1.920f, 2.034f, 2.156f, 2.284f, 2.420f
	};
	float Pitch = PentatonicPitchTable[FMath::Clamp(OrbPickupStreak, 0, 9)];
	float Volume = 0.78f;
	if (Tier == EExpOrbTier::Large)
	{
		Pitch *= 0.84f;
		Volume = 0.98f;
	}
	else if (Tier == EExpOrbTier::Medium)
	{
		Pitch *= 0.93f;
		Volume = 0.86f;
	}

	UGameplayStatics::PlaySoundAtLocation(World, CachedOrbPickupSound, Location, Volume, Pitch);
}

void ULootWorldSubsystem::NotifyGoldOrbAbsorbed(EExpOrbTier Tier, const FVector& Location)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	EnsureOrbSoundsLoaded();

	const double Now = World->GetTimeSeconds();
	if (Now - LastGoldPickupTime <= 0.90)
	{
		GoldPickupStreak = FMath::Min(GoldPickupStreak + 1, 9);
	}
	else
	{
		GoldPickupStreak = 0;
	}
	LastGoldPickupTime = Now;

	if (!CachedGoldPickupSound)
	{
		return;
	}
	if (Now - LastGoldSoundPlayTime < 0.032)
	{
		return;
	}
	LastGoldSoundPlayTime = Now;

	static constexpr float CoinPitchTable[10] = {
		0.94f, 1.02f, 1.10f, 1.19f, 1.28f,
		1.38f, 1.48f, 1.58f, 1.68f, 1.80f
	};
	float Pitch = CoinPitchTable[FMath::Clamp(GoldPickupStreak, 0, 9)] * FMath::FRandRange(0.985f, 1.015f);
	float Volume = 0.80f;
	if (Tier == EExpOrbTier::Large)
	{
		Pitch *= 0.85f;
		Volume = 1.0f;
	}
	else if (Tier == EExpOrbTier::Medium)
	{
		Pitch *= 0.93f;
		Volume = 0.88f;
	}

	UGameplayStatics::PlaySoundAtLocation(World, CachedGoldPickupSound, Location, Volume, Pitch);
}

bool ULootWorldSubsystem::GrantGoldToPlayer(APawn* Collector, int32 GoldAmount)
{
	if (GoldAmount <= 0)
	{
		return false;
	}

	UInventoryGridComponent* Bag = nullptr;
	if (Collector)
	{
		if (APlayerController* PC = Cast<APlayerController>(Collector->GetController()))
		{
			Bag = PC->FindComponentByClass<UInventoryGridComponent>();
			if (!Bag)
			{
				Bag = NewObject<UInventoryGridComponent>(PC, TEXT("ItemSystem_Bag"));
				if (Bag)
				{
					Bag->RegisterComponent();
					PC->AddInstanceComponent(Bag);
				}
			}
		}
		if (!Bag)
		{
			Bag = Collector->FindComponentByClass<UInventoryGridComponent>();
		}
	}
	if (!Bag)
	{
		Bag = FindOrCreatePlayerBag();
	}
	if (!Bag)
	{
		return false;
	}

	Bag->AddGold(GoldAmount);
	return true;
}

UInventoryGridComponent* ULootWorldSubsystem::FindOrCreatePlayerBag() const
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	APawn* PlayerPawn = PC ? static_cast<APawn*>(PC->GetPawn()) : UGameplayStatics::GetPlayerPawn(World, 0);

	UInventoryGridComponent* Bag = nullptr;
	if (PC)
	{
		Bag = PC->FindComponentByClass<UInventoryGridComponent>();
		if (!Bag)
		{
			Bag = NewObject<UInventoryGridComponent>(PC, TEXT("ItemSystem_Bag"));
			if (Bag)
			{
				Bag->RegisterComponent();
				PC->AddInstanceComponent(Bag);
			}
		}
	}
	if (!Bag && PlayerPawn)
	{
		Bag = PlayerPawn->FindComponentByClass<UInventoryGridComponent>();
	}
	return Bag;
}

bool ULootWorldSubsystem::GiveElementWeaponToPlayerBag(int32 Fire, int32 Ice, int32 Lightning, int32 BaseID)
{
	auto Report = [](const FString& Msg, const FColor& Color)
	{
		UE_LOG(LogLootWorld, Display, TEXT("%s"), *Msg);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.0f, Color, Msg);
		}
	};

	UWorld* World = GetWorld();
	UItemDatabaseSubsystem* DB = World ? UItemDatabaseSubsystem::Get(World) : nullptr;
	const FItemBaseRow* Row = DB ? DB->Find(BaseID) : nullptr;
	if (!Row || !Row->IsWeapon())
	{
		Report(FString::Printf(TEXT("[prop.elem] BaseID=%d 不是武器"), BaseID), FColor::Red);
		return false;
	}
	UInventoryGridComponent* Bag = FindOrCreatePlayerBag();
	if (!Bag)
	{
		Report(TEXT("[prop.elem] 找不到玩家背包组件 UInventoryGridComponent"), FColor::Red);
		return false;
	}

	// 白装底子（没有随机词缀），只写入附加元素伤害；按魔法品质显示，名字带上词缀前后缀
	FItemInstance Item = DB->CreateInstanceWithQuality(BaseID, 0);
	if (!Item.IsValid()) return false;
	Item.DynamicAttributes.Reset();
	const int32 KeyBase = Row->EquipType * 1000;
	if (Fire > 0) Item.DynamicAttributes.Add(KeyBase + static_cast<int32>(EItemAffixAttr::ElementFire), Fire);
	if (Ice > 0) Item.DynamicAttributes.Add(KeyBase + static_cast<int32>(EItemAffixAttr::ElementIce), Ice);
	if (Lightning > 0) Item.DynamicAttributes.Add(KeyBase + static_cast<int32>(EItemAffixAttr::ElementLightning), Lightning);
	Item.Quality = Item.DynamicAttributes.Num() > 0 ? static_cast<int32>(EItemQuality::Magic) : static_cast<int32>(EItemQuality::Normal);

	if (Bag->AddItem(Item) < 0)
	{
		Report(TEXT("[prop.elem] 背包空间不足"), FColor::Red);
		return false;
	}
	Report(FString::Printf(TEXT("[prop.elem] 已发放 %s：附加火焰 %d / 冰霜 %d / 闪电 %d"), *DB->GetItemDisplayName(Item), Fire, Ice, Lightning),
		UItemDatabaseSubsystem::GetQualityColor(Item.Quality).ToFColor(true));
	return true;
}

bool ULootWorldSubsystem::GiveItemToPlayerBag(int32 BaseID, int32 TargetQuality, int32 Count)
{
	UWorld* World = GetWorld();
	if (!World) return false;

	UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(World);
	if (!DB)
	{
		UE_LOG(LogLootWorld, Warning, TEXT("[prop] 找不到 UItemDatabaseSubsystem"));
		return false;
	}

	const FItemBaseRow* Row = DB->Find(BaseID);
	if (!Row)
	{
		const FString ErrMsg = FString::Printf(TEXT("[prop] 无效道具 BaseID=%d（ItemBase.csv 中不存在）"), BaseID);
		UE_LOG(LogLootWorld, Warning, TEXT("%s"), *ErrMsg);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Red, ErrMsg);
		}
		return false;
	}

	UInventoryGridComponent* Bag = FindOrCreatePlayerBag();
	if (!Bag)
	{
		UE_LOG(LogLootWorld, Warning, TEXT("[prop] 找不到玩家背包组件 UInventoryGridComponent"));
		return false;
	}

	const int32 ClampedCount = FMath::Clamp(Count, 1, 20);
	int32 AddedCount = 0;
	FItemInstance LastAdded;

	for (int32 i = 0; i < ClampedCount; ++i)
	{
		FItemInstance Instance = (TargetQuality >= 0)
			? DB->CreateInstanceWithQuality(BaseID, FMath::Clamp(TargetQuality, 0, 3))
			: DB->CreateInstance(BaseID);

		if (!Instance.IsValid())
		{
			break;
		}
		if (Bag->AddItem(Instance) < 0)
		{
			const FString FullMsg = FString::Printf(TEXT("[prop] 背包空间不足，仅发放 %d/%d 件 %s"), AddedCount, ClampedCount, *Row->Name);
			UE_LOG(LogLootWorld, Warning, TEXT("%s"), *FullMsg);
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Red, FullMsg);
			}
			return AddedCount > 0;
		}
		LastAdded = Instance;
		++AddedCount;
	}

	if (AddedCount > 0)
	{
		const FString DisplayName = DB->GetItemDisplayName(LastAdded);
		const FString QualityName = UItemDatabaseSubsystem::GetQualityDisplayName(LastAdded.Quality);
		const FString OkMsg = (AddedCount > 1)
			? FString::Printf(TEXT("[prop] 已发放 %d 件 [%s] %s (BaseID=%d) 到背包"), AddedCount, *QualityName, *DisplayName, BaseID)
			: FString::Printf(TEXT("[prop] 已发放 [%s] %s (BaseID=%d) 到背包"), *QualityName, *DisplayName, BaseID);
		UE_LOG(LogLootWorld, Display, TEXT("%s"), *OkMsg);
		if (GEngine)
		{
			const FColor MsgColor = UItemDatabaseSubsystem::GetQualityColor(LastAdded.Quality).ToFColor(true);
			GEngine->AddOnScreenDebugMessage(-1, 3.0f, MsgColor, OkMsg);
		}
		return true;
	}
	return false;
}

void ULootWorldSubsystem::RegisterConsoleCommands()
{
	UnregisterConsoleCommands();
	TWeakObjectPtr<ULootWorldSubsystem> WeakThis(this);

	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Loot.SpawnHere"),
		TEXT("在玩家前方爆一地装备测试表现: Loot.SpawnHere [ProfileId=Boss_SkeletonKing] [Level=35] [MF=0] [BaseGold=1000]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			ULootWorldSubsystem* Self = WeakThis.Get();
			if (!Self) return;
			const FName ProfileId = Args.Num() >= 1 ? FName(*Args[0]) : FName(TEXT("Boss_SkeletonKing"));
			const int32 Lvl = Args.Num() >= 2 ? FCString::Atoi(*Args[1]) : 35;
			const float MF = Args.Num() >= 3 ? FCString::Atof(*Args[2]) : 0.0f;
			const int32 Gold = Args.Num() >= 4 ? FCString::Atoi(*Args[3]) : 1000;
			Self->SpawnTestLootAtPlayer(ProfileId, Lvl, MF, Gold);
		}),
		ECVF_Default));

	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Loot.SpawnExpOrbs"),
		TEXT("在玩家前方爆出一簇技能经验球测试材质、呼吸、磁吸与升调音效: Loot.SpawnExpOrbs [TotalExp=600]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			ULootWorldSubsystem* Self = WeakThis.Get();
			if (!Self) return;
			UWorld* World = Self->GetWorld();
			APawn* PlayerPawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
			if (!PlayerPawn) return;
			const int32 Exp = (Args.Num() >= 1 && FCString::IsNumeric(*Args[0])) ? FCString::Atoi(*Args[0]) : 600;
			const FVector Origin = PlayerPawn->GetActorLocation() + PlayerPawn->GetActorForwardVector() * 240.0f + FVector(0.f, 0.f, 55.f);
			const int32 Spawned = Self->SpawnExpOrbs(Origin, FMath::Max(1, Exp), nullptr, PlayerPawn);
			UE_LOG(LogLootWorld, Display, TEXT("[Loot.SpawnExpOrbs] Exp=%d -> 生成 %d 颗经验球"), Exp, Spawned);
		}),
		ECVF_Default));

	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Loot.SpawnGoldOrbs"),
		TEXT("在玩家前方爆出一簇立体旋转金币测试材质、磁吸与金属连响音效: Loot.SpawnGoldOrbs [TotalGold=600]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			ULootWorldSubsystem* Self = WeakThis.Get();
			if (!Self) return;
			UWorld* World = Self->GetWorld();
			APawn* PlayerPawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
			if (!PlayerPawn) return;
			const int32 Gold = (Args.Num() >= 1 && FCString::IsNumeric(*Args[0])) ? FCString::Atoi(*Args[0]) : 600;
			const FVector Origin = PlayerPawn->GetActorLocation() + PlayerPawn->GetActorForwardVector() * 240.0f + FVector(0.f, 0.f, 55.f);
			const int32 Spawned = Self->SpawnGoldOrbs(Origin, FMath::Max(1, Gold), nullptr, PlayerPawn);
			UE_LOG(LogLootWorld, Display, TEXT("[Loot.SpawnGoldOrbs] Gold=%d -> 生成 %d 枚金币"), Gold, Spawned);
		}),
		ECVF_Default));

	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("prop"),
		TEXT("GM 获取道具到背包: prop <BaseID> [Quality:0白/1蓝/2黄/3暗金] [Count=1]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			ULootWorldSubsystem* Self = WeakThis.Get();
			if (!Self) return;
			if (Args.Num() < 1 || !FCString::IsNumeric(*Args[0]))
			{
				const FString Usage = TEXT("用法: prop <BaseID> [Quality:0白/1蓝/2黄/3暗金] [Count=1]（例: prop 205 或 prop 201 2）");
				UE_LOG(LogLootWorld, Warning, TEXT("%s"), *Usage);
				if (GEngine)
				{
					GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Yellow, Usage);
				}
				return;
			}
			const int32 BaseID = FCString::Atoi(*Args[0]);
			const int32 Quality = (Args.Num() >= 2 && FCString::IsNumeric(*Args[1])) ? FCString::Atoi(*Args[1]) : -1;
			const int32 Count = (Args.Num() >= 3 && FCString::IsNumeric(*Args[2])) ? FCString::Atoi(*Args[2]) : 1;
			Self->GiveItemToPlayerBag(BaseID, Quality, Count);
		}),
		ECVF_Default));

	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("props"),
		TEXT("GM 批量获取多个道具到背包（空格隔开多个 ID，仅传 ID）: props <BaseID1> [BaseID2] ..."),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			ULootWorldSubsystem* Self = WeakThis.Get();
			if (!Self) return;
			if (Args.Num() < 1)
			{
				const FString Usage = TEXT("用法: props <BaseID1> [BaseID2] ...（空格隔开多个道具 ID，例: props 11071 12071 11072）");
				UE_LOG(LogLootWorld, Warning, TEXT("%s"), *Usage);
				if (GEngine)
				{
					GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Yellow, Usage);
				}
				return;
			}
			for (const FString& RawArg : Args)
			{
				const FString Arg = RawArg.TrimStartAndEnd();
				if (Arg.IsEmpty()) continue;
				const int32 BaseID = FCString::IsNumeric(*Arg) ? FCString::Atoi(*Arg) : 0;
				if (BaseID <= 0)
				{
					const FString ErrMsg = FString::Printf(TEXT("[props] 忽略无效道具 ID: %s"), *Arg);
					UE_LOG(LogLootWorld, Warning, TEXT("%s"), *ErrMsg);
					if (GEngine)
					{
						GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Red, ErrMsg);
					}
					continue;
				}
				Self->GiveItemToPlayerBag(BaseID, -1, 1);
			}
		}),
		ECVF_Default));

	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("prop.elem"),
		TEXT("GM 获取附加元素伤害的武器（武器只带一种元素）: prop.elem <fire|ice|lightning|火|冰|电> [数值=100] [BaseID=201]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			ULootWorldSubsystem* Self = WeakThis.Get();
			if (!Self) return;
			auto ArgInt = [&Args](int32 Index, int32 Default)
			{
				return (Args.IsValidIndex(Index) && FCString::IsNumeric(*Args[Index])) ? FCString::Atoi(*Args[Index]) : Default;
			};

			// prop.elem <fire|ice|lightning> [数值] [BaseID]
			int32 Fire = 0, Ice = 0, Lightning = 0;
			const FString Mode = Args.Num() > 0 ? Args[0].ToLower() : FString();
			const int32 Value = ArgInt(1, 100);
			const int32 BaseID = ArgInt(2, 201);
			if (Mode == TEXT("fire") || Mode == TEXT("火")) Fire = Value;
			else if (Mode == TEXT("ice") || Mode == TEXT("冰")) Ice = Value;
			else if (Mode == TEXT("lightning") || Mode == TEXT("电")) Lightning = Value;
			if (Fire <= 0 && Ice <= 0 && Lightning <= 0)
			{
				const FString Usage = TEXT("用法: prop.elem <fire|ice|lightning|火|冰|电> [数值=100] [BaseID=201]（武器只带一种元素；例: prop.elem ice 200 / prop.elem 火 50 205）");
				UE_LOG(LogLootWorld, Warning, TEXT("%s"), *Usage);
				if (GEngine)
				{
					GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Yellow, Usage);
				}
				return;
			}
			Self->GiveElementWeaponToPlayerBag(Fire, Ice, Lightning, BaseID);
		}),
		ECVF_Default));

	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("money"),
		TEXT("GM 增加玩家金币测试。用法: money [数量=10000]（支持负数扣减）"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			ULootWorldSubsystem* Self = WeakThis.Get();
			if (!Self) return;

			int32 Amount = 10000;
			if (Args.Num() > 0 && !LexTryParseString(Amount, *Args[0]))
			{
				const FString Usage = TEXT("用法: money [数量=10000]（例: money / money 50000 / money -1000）");
				UE_LOG(LogLootWorld, Warning, TEXT("%s"), *Usage);
				if (GEngine)
				{
					GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Yellow, Usage);
				}
				return;
			}

			UInventoryGridComponent* Bag = Self->FindOrCreatePlayerBag();
			if (!Bag)
			{
				UE_LOG(LogLootWorld, Warning, TEXT("money 失败：未找到玩家背包"));
				if (GEngine)
				{
					GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Red, TEXT("money 失败：未找到玩家背包"));
				}
				return;
			}

			Bag->AddGold(Amount);
			const FString Msg = FString::Printf(TEXT("金币 %+d | 当前金币: %d"), Amount, Bag->Gold);
			UE_LOG(LogLootWorld, Display, TEXT("%s"), *Msg);
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor(255, 215, 80), Msg);
			}
		}),
		ECVF_Default));
}

void ULootWorldSubsystem::UnregisterConsoleCommands()
{
	for (IConsoleObject* Cmd : ConsoleCommands)
	{
		if (Cmd)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Cmd);
		}
	}
	ConsoleCommands.Empty();
}
