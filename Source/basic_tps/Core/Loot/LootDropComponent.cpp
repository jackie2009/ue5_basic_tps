#include "basic_tps/Core/Loot/LootDropComponent.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Loot/LootGeneratorSubsystem.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Character/MonsterCharacter.h"
#include "basic_tps/Core/Data/MonsterDataComponent.h"
#include "basic_tps/Core/Loot/LootPickupActor.h"
#include "basic_tps/Core/Loot/LootWorldSubsystem.h"
#include "basic_tps/Core/TableData/MonsterBaseVo.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Data/CombatTypes.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogLootDropComp, Log, All);

ULootDropComponent::ULootDropComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PickupActorClass = nullptr; // 留空 = 使用 Project Settings > Game > Loot 里的通用掉落物蓝图
}

TArray<FString> ULootDropComponent::GetAvailableLootProfileIds()
{
	return ULootGeneratorSubsystem::GetAvailableProfileIdsFromDisk();
}

void ULootDropComponent::AssignLevelGuarantees(UWorld& World)
{
	const ULootGeneratorSubsystem* LootSub = ULootGeneratorSubsystem::Get(&World);
	if (!LootSub) return;

	TMap<FName, TArray<ULootDropComponent*>> Groups;
	for (TActorIterator<AMonsterCharacter> It(&World); It; ++It)
	{
		ULootDropComponent* Drop = It->LootDropComp;
		if (!Drop || !Drop->bEnableDrop || Drop->bHasDropped) continue;
		FLootContext Ctx;
		int32 DropId = 0;
		Drop->BuildLootContext(0.f, false, Ctx, DropId, 0.f);
		const FName ProfileId = LootSub->ResolveProfileId(Drop->LootProfileId, DropId, Ctx.MonsterTier);
		const FMonsterLootProfileConfig* Profile = LootSub->FindProfile(ProfileId);
		if (Profile && Profile->RandomMonsterGuarantee.Count > 0)
		{
			Groups.FindOrAdd(ProfileId).Add(Drop);
		}
	}

	for (auto& Pair : Groups)
	{
		TArray<ULootDropComponent*>& Candidates = Pair.Value;
		const int32 Count = FMath::Min(Candidates.Num(), LootSub->FindProfile(Pair.Key)->RandomMonsterGuarantee.Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Candidates.Swap(Index, FMath::RandRange(Index, Candidates.Num() - 1));
			Candidates[Index]->GuaranteedProfileId = Pair.Key;
		}
	}
}

void ULootDropComponent::BeginPlay()
{
	Super::BeginPlay();

	if (ACombatCharacter* CombatOwner = Cast<ACombatCharacter>(GetOwner()))
	{
		DeathDelegateHandle = CombatOwner->OnCharacterDeath.AddUObject(this, &ULootDropComponent::HandleOwnerDeath);
	}
}

void ULootDropComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (DeathDelegateHandle.IsValid())
	{
		if (ACombatCharacter* CombatOwner = Cast<ACombatCharacter>(GetOwner()))
		{
			CombatOwner->OnCharacterDeath.Remove(DeathDelegateHandle);
		}
		DeathDelegateHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void ULootDropComponent::HandleOwnerDeath(ACombatCharacter* DeadCharacter)
{
	if (!bEnableDrop || bHasDropped) return;

	// 玩家英雄的魔法物品找寻% 与金币获取%（装备属性）
	float MagicFind = 0.0f;
	float GoldFind = 0.0f;
	if (const APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		if (const ACombatCharacter* Hero = Cast<ACombatCharacter>(PlayerPawn))
		{
			if (Hero->CharacterDataComp)
			{
				MagicFind = static_cast<float>(FMath::Max(0, Hero->CharacterDataComp->GetAttr(AttributeEnum::MagicFind)));
				GoldFind = static_cast<float>(FMath::Max(0, Hero->CharacterDataComp->GetAttr(AttributeEnum::MoreMoney)));
			}
		}
	}
	// 首杀判定：同一次游戏里第一次杀这种怪（按 MonsterBaseID），用于 bFirstKillOnly 的首杀保底
	bool bFirstKill = false;
	if (ULootGeneratorSubsystem* LootSub = ULootGeneratorSubsystem::Get(this))
	{
		if (const AMonsterCharacter* Monster = Cast<AMonsterCharacter>(GetOwner()))
		{
			if (const UMonsterDataComponent* DataComp = Monster->FindComponentByClass<UMonsterDataComponent>())
			{
				if (DataComp->baseVo)
				{
					bFirstKill = LootSub->RegisterKill(DataComp->baseVo->ID);
				}
			}
		}
	}
	TriggerDrop(MagicFind, bFirstKill, GoldFind);
}

void ULootDropComponent::BuildLootContext(float MagicFind, bool bIsFirstKill, FLootContext& OutContext, int32& OutDropId, float GoldFindPercent) const
{
	OutContext.MonsterLevel = FMath::Max(1, FallbackMonsterLevel);
	OutContext.BaseGold = FMath::Max(0, FallbackBaseGold);
	OutContext.MonsterTier = bOverrideTier ? TierOverride : EMonsterLootTier::Normal;
	OutContext.MagicFind = MagicFind;
	OutContext.bIsFirstKill = bIsFirstKill;
	OutContext.ExtraGuaranteedDrops = ExtraGuaranteedDrops;
	OutDropId = 0;

	if (const AMonsterCharacter* Monster = Cast<AMonsterCharacter>(GetOwner()))
	{
		if (const UMonsterDataComponent* DataComp = Monster->FindComponentByClass<UMonsterDataComponent>())
		{
			if (const FMonsterBaseVo* Vo = DataComp->baseVo)
			{
				OutContext.MonsterLevel = FMath::Max(1, Vo->Lvl);
				OutContext.BaseGold = FMath::Max(0, Vo->dropMoney);
				OutDropId = Vo->dropID;

				if (!bOverrideTier)
				{
					// 根据 MonsterBaseVo.nameColor 自动识别稀有度阶级（#A335EE=Boss, #0070DD=领主）
					if (Vo->nameColor.Contains(TEXT("A335EE"), ESearchCase::IgnoreCase))
					{
						OutContext.MonsterTier = EMonsterLootTier::Boss;
					}
					else if (Vo->nameColor.Contains(TEXT("0070DD"), ESearchCase::IgnoreCase))
					{
						OutContext.MonsterTier = EMonsterLootTier::Champion;
					}
					else
					{
						OutContext.MonsterTier = EMonsterLootTier::Normal;
					}
				}
			}
		}
	}

	// 金币获取%
	if (GoldFindPercent > 0.0f)
	{
		OutContext.BaseGold = FMath::RoundToInt(OutContext.BaseGold * (1.0f + GoldFindPercent / 100.0f));
	}
}

TArray<FLootDropResult> ULootDropComponent::TriggerDrop(float MagicFind, bool bIsFirstKill, float GoldFindPercent)
{
	TArray<FLootDropResult> Results;
	if (!bEnableDrop || bHasDropped) return Results;
	bHasDropped = true;

	ULootGeneratorSubsystem* LootSub = ULootGeneratorSubsystem::Get(this);
	if (!LootSub)
	{
		UE_LOG(LogLootDropComp, Warning, TEXT("触发掉落失败：找不到 ULootGeneratorSubsystem"));
		return Results;
	}

	FLootContext Ctx;
	int32 DropId = 0;
	BuildLootContext(MagicFind, bIsFirstKill, Ctx, DropId, GoldFindPercent);

	const FName ResolvedProfile = LootSub->ResolveProfileId(LootProfileId, DropId, Ctx.MonsterTier);
	Ctx.bRandomMonsterGuarantee = GuaranteedProfileId == ResolvedProfile;
	LootSub->RollLoot(ResolvedProfile, Ctx, Results);

	if (Results.Num() > 0 && GetOwner())
	{
		const FVector Origin = GetOwner()->GetActorLocation() + FVector(0.f, 0.f, 35.f);
		SpawnDropActorsAt(Origin, Results);
	}

	OnLootDropped.Broadcast(Results);
	return Results;
}

void ULootDropComponent::SpawnDropActorsAt(const FVector& Origin, const TArray<FLootDropResult>& Results) const
{
	UWorld* World = GetWorld();
	if (!World || Results.Num() == 0) return;

	// 金币统一走高质感磁吸金币球体系；装备/道具继续走地面战利品袋（ALootPickupActor）
	int32 TotalGold = 0;
	TArray<FLootDropResult> ItemResults;
	ItemResults.Reserve(Results.Num());
	ULootWorldSubsystem* LootWorldSub = ULootWorldSubsystem::Get(this);

	for (const FLootDropResult& R : Results)
	{
		if (R.bIsGold && LootWorldSub)
		{
			TotalGold += FMath::Max(0, R.GoldAmount);
		}
		else
		{
			ItemResults.Add(R);
		}
	}

	if (TotalGold > 0 && LootWorldSub)
	{
		APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0);
		LootWorldSub->SpawnGoldOrbs(Origin + FVector(0.f, 0.f, 15.f), TotalGold, GetOwner(), PlayerPawn);
	}

	if (ItemResults.Num() == 0) return;

	UClass* SpawnClass = ALootPickupActor::ResolvePickupClass();
	const int32 Count = ItemResults.Num();
	const float BaseAngle = FMath::FRandRange(0.f, TWO_PI);

	for (int32 i = 0; i < Count; ++i)
	{
		// 按圆环均匀扇形错开落点 + 轻微抖动，防止多件装备叠在一起点不到
		const float Angle = BaseAngle + (TWO_PI * static_cast<float>(i) / static_cast<float>(Count)) + FMath::FRandRange(-0.22f, 0.22f);
		const float Radius = FMath::FRandRange(SpreadRadiusMin, FMath::Max(SpreadRadiusMin, SpreadRadiusMax));
		const FVector TargetLoc = ALootPickupActor::FindGroundPoint(this, Origin, Angle, Radius, GetOwner());

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ALootPickupActor* Pickup = World->SpawnActor<ALootPickupActor>(SpawnClass, Origin, FRotator::ZeroRotator, Params))
		{
			Pickup->InitializeLoot(ItemResults[i], Origin, TargetLoc, LaunchArcHeight + FMath::FRandRange(-12.f, 18.f));
		}
	}
}
