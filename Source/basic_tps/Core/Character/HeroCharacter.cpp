// Fill out your copyright notice in the Description page of Project Settings.


#include "HeroCharacter.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "basic_tps/Core/Targeting/CombatTargetingComponent.h"
#include "basic_tps/Core/Presentation/TargetOutlineComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Data/HeroDataComponent.h"
#include "basic_tps/Core/NotifyState/CombatGameplayTags.h"
#include "basic_tps/Core/TableData/SkillBaseVo.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "Engine/DataTable.h"
#include "basic_tps/Core/Data/CombatTypes.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "Equipment/EquipmentComponent.h"
#include "basic_tps/Core/World/StageFlow.h"
#include "GameFramework/Controller.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "basic_tps/Core/Character/MonsterCharacter.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"


// Sets default values
AHeroCharacter::AHeroCharacter()
{
	TargetOutlineComp = CreateDefaultSubobject<UTargetOutlineComponent>(TEXT("TargetOutline"));
	TargetOutlineComp->bShowOutline = false;
	TargetOutlineComp->AddTickPrerequisiteComponent(TargetingComp);

	StaminaZoneCapacities = {
		HeroStaminaDefaults::DefaultExhaustedCapacity,
		HeroStaminaDefaults::DefaultFatiguedCapacity,
		HeroStaminaDefaults::DefaultNormalCapacity,
		HeroStaminaDefaults::DefaultVigorousCapacity
	};

	EquippedSkillSlots = { 0, 0, 0, 0 };
}

// Called when the game starts or when spawned
void AHeroCharacter::BeginPlay()
{
	Super::BeginPlay();

	// 血瓶数量跨场景不自动恢复，仅在离开营地切关（或首次进入）时补满
	PotionCharges = PotionMaxCharges;
	if (UStageFlowSubsystem* Flow = UStageFlowSubsystem::Get(this))
	{
		int32 CarriedPotions = 0;
		if (Flow->TakePotionCharges(CarriedPotions))
		{
			PotionCharges = FMath::Clamp(CarriedPotions, 0, PotionMaxCharges);
		}
	}

	SyncStaminaZoneConfig();
	LastBroadcastZone = GetCurrentStaminaZone();
	LastAttackZoneSnapshot = LastBroadcastZone;

	// 进入关卡立即从技能子系统同步 4 个键位（默认全部未学习时为 0）
	if (USkillProgressionSubsystem* SkillSub = USkillProgressionSubsystem::GetForActor(this))
	{
		SkillSub->SyncEquippedSkillsToHero(this);
	}

	// 从上一个战斗关卡传送过来：生命 / 体力 / 怒气接着用，不补满
	if (UStageFlowSubsystem* Flow = UStageFlowSubsystem::Get(this))
	{
		FHeroVitalsCarry Carry;
		if (Flow->TakeHeroVitals(Carry))
		{
			bPendingCarriedVitals = true;
			CarriedHP = Carry.HP;
			CarriedStamina = Carry.Stamina;
			CarriedRage = Carry.Rage;
			CarriedVitalsWait = 2.0f;
		}
	}

	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		if (UAnimInstance* AnimInst = MeshComp->GetAnimInstance())
		{
			AnimInst->OnMontageStarted.AddUniqueDynamic(this, &AHeroCharacter::HandleMontageStarted);
			AnimInst->OnMontageEnded.AddUniqueDynamic(this, &AHeroCharacter::HandleMontageEnded);
		}
	}
}

void AHeroCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		if (UAnimInstance* AnimInst = MeshComp->GetAnimInstance())
		{
			AnimInst->OnMontageStarted.RemoveDynamic(this, &AHeroCharacter::HandleMontageStarted);
			AnimInst->OnMontageEnded.RemoveDynamic(this, &AHeroCharacter::HandleMontageEnded);
		}
	}
	if (UEquipmentComponent* Equipment = BoundEquipment.Get())
	{
		Equipment->OnEquipmentChanged.RemoveDynamic(this, &AHeroCharacter::HandleEquipmentChanged);
	}
	BoundEquipment.Reset();

	Super::EndPlay(EndPlayReason);
}

void AHeroCharacter::PreInitializeComponents()
{
	Super::PreInitializeComponents();
	CharacterDataComp->Faction = ECombatFaction::Hero;
	HeroDataComp = NewObject<UHeroDataComponent>(this);
	HeroDataComp->RegisterComponent();
}

void AHeroCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	SyncStaminaZoneConfig();
}

#if WITH_EDITOR
void AHeroCharacter::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	EnsureStaminaArrayNormalized();
	SyncStaminaZoneConfig();
	SetCurrentRage(CurrentRage);
}
#endif

bool AHeroCharacter::CanJumpInternal_Implementation() const
{
	if (!CanHeroJump())
	{
		return false;
	}
	return Super::CanJumpInternal_Implementation();
}

void AHeroCharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();
	if (JumpStaminaCost > 0)
	{
		ConsumeStamina(JumpStaminaCost, false);
	}
}

void AHeroCharacter::EnsureStaminaArrayNormalized()
{
	static const int32 DefaultValues[HeroStaminaDefaults::ZoneCount] = {
		HeroStaminaDefaults::DefaultExhaustedCapacity,
		HeroStaminaDefaults::DefaultFatiguedCapacity,
		HeroStaminaDefaults::DefaultNormalCapacity,
		HeroStaminaDefaults::DefaultVigorousCapacity
	};

	if (StaminaZoneCapacities.Num() < HeroStaminaDefaults::ZoneCount)
	{
		const int32 OldNum = StaminaZoneCapacities.Num();
		StaminaZoneCapacities.SetNum(HeroStaminaDefaults::ZoneCount);
		for (int32 i = OldNum; i < HeroStaminaDefaults::ZoneCount; ++i)
		{
			StaminaZoneCapacities[i] = DefaultValues[i];
		}
	}
	else if (StaminaZoneCapacities.Num() > HeroStaminaDefaults::ZoneCount)
	{
		StaminaZoneCapacities.SetNum(HeroStaminaDefaults::ZoneCount);
	}

	for (int32 i = 0; i < HeroStaminaDefaults::ZoneCount; ++i)
	{
		StaminaZoneCapacities[i] = FMath::Max(0, StaminaZoneCapacities[i]);
	}
}

void AHeroCharacter::SyncStaminaZoneConfig()
{
	EnsureStaminaArrayNormalized();

	for (int32 i = 0; i < HeroStaminaDefaults::ZoneCount; ++i)
	{
		CachedZoneCapacities[i] = StaminaZoneCapacities[i];
	}

	if (IsValid(CharacterDataComp))
	{
		const int32 TotalMax = GetTotalStaminaMax();
		CharacterDataComp->Attributes[AttributeEnum::MP] = TotalMax;
		if (CharacterDataComp->GetCurrentMP() > TotalMax)
		{
			CharacterDataComp->SetCurrentMP(TotalMax);
			StaminaRegenAccumulator = 0.0f;
		}
	}

	CheckAndBroadcastZoneChange();
}

TArray<int32> AHeroCharacter::GetNormalizedStaminaZoneCapacities() const
{
	static const int32 DefaultValues[HeroStaminaDefaults::ZoneCount] = {
		HeroStaminaDefaults::DefaultExhaustedCapacity,
		HeroStaminaDefaults::DefaultFatiguedCapacity,
		HeroStaminaDefaults::DefaultNormalCapacity,
		HeroStaminaDefaults::DefaultVigorousCapacity
	};

	TArray<int32> Result;
	Result.SetNum(HeroStaminaDefaults::ZoneCount);
	for (int32 i = 0; i < HeroStaminaDefaults::ZoneCount; ++i)
	{
		Result[i] = StaminaZoneCapacities.IsValidIndex(i) ? FMath::Max(0, StaminaZoneCapacities[i]) : DefaultValues[i];
	}
	// 装备：活力区容量 +、无力区容量 −
	Result[static_cast<int32>(EStaminaZone::Vigorous)] += FMath::Max(0, GetHeroAttr(AttributeEnum::VigorousCapacity));
	int32& Exhausted = Result[static_cast<int32>(EStaminaZone::Exhausted)];
	Exhausted = FMath::Max(0, Exhausted - FMath::Max(0, GetHeroAttr(AttributeEnum::ExhaustedCapacityReduce)));
	return Result;
}

int32 AHeroCharacter::GetStaminaZoneCapacity(EStaminaZone Zone) const
{
	const int32 Index = static_cast<int32>(Zone);
	if (Index < 0 || Index >= HeroStaminaDefaults::ZoneCount)
	{
		return 0;
	}
	const TArray<int32> Normalized = GetNormalizedStaminaZoneCapacities();
	return Normalized[Index];
}

void AHeroCharacter::SetStaminaZoneCapacity(EStaminaZone Zone, int32 NewCapacity)
{
	const int32 Index = static_cast<int32>(Zone);
	if (Index < 0 || Index >= HeroStaminaDefaults::ZoneCount)
	{
		return;
	}
	EnsureStaminaArrayNormalized();
	StaminaZoneCapacities[Index] = FMath::Max(0, NewCapacity);
	SyncStaminaZoneConfig();
}

void AHeroCharacter::SetStaminaZoneCapacities(const TArray<int32>& NewCapacities)
{
	StaminaZoneCapacities = NewCapacities;
	SyncStaminaZoneConfig();
}

int32 AHeroCharacter::GetNormalStaminaCap() const
{
	const TArray<int32> Z = GetNormalizedStaminaZoneCapacities();
	return Z[static_cast<int32>(EStaminaZone::Exhausted)]
		+ Z[static_cast<int32>(EStaminaZone::Fatigued)]
		+ Z[static_cast<int32>(EStaminaZone::Normal)];
}

int32 AHeroCharacter::GetTotalStaminaMax() const
{
	const TArray<int32> Z = GetNormalizedStaminaZoneCapacities();
	return Z[static_cast<int32>(EStaminaZone::Exhausted)]
		+ Z[static_cast<int32>(EStaminaZone::Fatigued)]
		+ Z[static_cast<int32>(EStaminaZone::Normal)]
		+ Z[static_cast<int32>(EStaminaZone::Vigorous)];
}

void AHeroCharacter::GetStaminaZoneBounds(EStaminaZone Zone, int32& OutStart, int32& OutEnd) const
{
	const TArray<int32> Z = GetNormalizedStaminaZoneCapacities();
	const int32 TargetIdx = FMath::Clamp(static_cast<int32>(Zone), 0, HeroStaminaDefaults::ZoneCount - 1);

	int32 Running = 0;
	for (int32 i = 0; i < TargetIdx; ++i)
	{
		Running += Z[i];
	}
	OutStart = Running;
	OutEnd = Running + Z[TargetIdx];
}

EStaminaZone AHeroCharacter::GetStaminaZoneForValue(float StaminaValue) const
{
	const TArray<int32> Z = GetNormalizedStaminaZoneCapacities();
	const int32 ExhaustedCap = Z[static_cast<int32>(EStaminaZone::Exhausted)];
	const int32 FatiguedCap  = Z[static_cast<int32>(EStaminaZone::Fatigued)];
	const int32 NormalCap    = Z[static_cast<int32>(EStaminaZone::Normal)];
	const int32 VigorousCap  = Z[static_cast<int32>(EStaminaZone::Vigorous)];

	const float ExhaustedEnd = static_cast<float>(ExhaustedCap);
	const float FatiguedEnd  = static_cast<float>(ExhaustedCap + FatiguedCap);
	const float NormalEnd    = static_cast<float>(ExhaustedCap + FatiguedCap + NormalCap);

	// 严格大于普通上限才进入活力区，保证自然恢复至普通上限时留在普通区
	if (VigorousCap > 0 && StaminaValue > NormalEnd)
	{
		return EStaminaZone::Vigorous;
	}
	if (NormalCap > 0 && StaminaValue > FatiguedEnd)
	{
		return EStaminaZone::Normal;
	}
	if (FatiguedCap > 0 && StaminaValue > ExhaustedEnd)
	{
		return EStaminaZone::Fatigued;
	}
	if (ExhaustedCap > 0)
	{
		return EStaminaZone::Exhausted;
	}
	if (FatiguedCap > 0)
	{
		return EStaminaZone::Fatigued;
	}
	if (NormalCap > 0)
	{
		return EStaminaZone::Normal;
	}
	return EStaminaZone::Vigorous;
}

EStaminaZone AHeroCharacter::GetCurrentStaminaZone() const
{
	const float CurrentStamina = IsValid(CharacterDataComp) ? static_cast<float>(CharacterDataComp->GetCurrentMP()) : 0.0f;
	return GetStaminaZoneForValue(CurrentStamina);
}

float AHeroCharacter::GetCurrentStaminaFloat() const
{
	if (!IsValid(CharacterDataComp))
	{
		return 0.0f;
	}
	const float BaseMP = static_cast<float>(CharacterDataComp->GetCurrentMP());
	const float NormalCap = static_cast<float>(GetNormalStaminaCap());
	if (BaseMP < NormalCap && StaminaRegenAccumulator > 0.0f)
	{
		return FMath::Min(BaseMP + StaminaRegenAccumulator, NormalCap);
	}
	return BaseMP;
}

float AHeroCharacter::GetStaminaZoneFillPercent(EStaminaZone Zone) const
{
	int32 Start = 0;
	int32 End = 0;
	GetStaminaZoneBounds(Zone, Start, End);
	const int32 Cap = End - Start;
	if (Cap <= 0)
	{
		return 0.0f;
	}
	const float Stamina = GetCurrentStaminaFloat();
	return FMath::Clamp((Stamina - static_cast<float>(Start)) / static_cast<float>(Cap), 0.0f, 1.0f);
}

float AHeroCharacter::GetStaminaZoneWidthRatio(EStaminaZone Zone) const
{
	const int32 Total = GetTotalStaminaMax();
	if (Total <= 0)
	{
		return 0.25f;
	}
	return static_cast<float>(GetStaminaZoneCapacity(Zone)) / static_cast<float>(Total);
}

bool AHeroCharacter::CanHeroAttack() const
{
	return IsAlive() && GetCurrentStaminaZone() != EStaminaZone::Exhausted;
}

bool AHeroCharacter::CanHeroJump() const
{
	return IsAlive() && GetCurrentStaminaZone() != EStaminaZone::Exhausted;
}

bool AHeroCharacter::CanHeroDodge() const
{
	return IsAlive() && GetCurrentStaminaZone() != EStaminaZone::Exhausted;
}

float AHeroCharacter::GetAttackDamageMultiplierForZone(EStaminaZone Zone) const
{
	switch (Zone)
	{
	case EStaminaZone::Exhausted:
	case EStaminaZone::Fatigued:
	{
		// 正常情况下无力区无法起手攻击；若外部直接触发，按疲劳倍率保底
		// 装备“疲劳惩罚减轻%”：惩罚部分（1 − 疲劳倍率）按百分比减少
		const float Reduce = FMath::Clamp(GetHeroAttr(AttributeEnum::FatiguePenaltyReduce), 0, 100) / 100.0f;
		const float Penalty = FMath::Max(0.0f, 1.0f - FatiguedAttackDamageMultiplier);
		return 1.0f - Penalty * (1.0f - Reduce);
	}
	case EStaminaZone::Normal:
		return NormalAttackDamageMultiplier;
	case EStaminaZone::Vigorous:
		return VigorousAttackDamageMultiplier;
	default:
		return NormalAttackDamageMultiplier;
	}
}

float AHeroCharacter::GetCurrentAttackDamageMultiplier() const
{
	// 若 3 秒内有攻击起手快照，优先按出手瞬间的体力区间结算（防止普攻耗尽体力跌入下区后伤害误降）
	if (const UWorld* World = GetWorld())
	{
		if ((World->GetTimeSeconds() - LastAttackSnapshotTime) <= 3.0)
		{
			return GetAttackDamageMultiplierForZone(LastAttackZoneSnapshot);
		}
	}
	return GetAttackDamageMultiplierForZone(GetCurrentStaminaZone());
}

void AHeroCharacter::CaptureAttackStaminaZoneSnapshot()
{
	LastAttackZoneSnapshot = GetCurrentStaminaZone();
	if (const UWorld* World = GetWorld())
	{
		LastAttackSnapshotTime = World->GetTimeSeconds();
	}
}

bool AHeroCharacter::ConsumeStamina(int32 Cost, bool bAllowInExhausted)
{
	if (!IsValid(CharacterDataComp))
	{
		return false;
	}
	if (!bAllowInExhausted && GetCurrentStaminaZone() == EStaminaZone::Exhausted)
	{
		return false;
	}
	if (Cost <= 0)
	{
		return true;
	}

	const int32 CurrentMP = CharacterDataComp->GetCurrentMP();
	const int32 NewMP = FMath::Clamp(CurrentMP - Cost, 0, GetTotalStaminaMax());
	CharacterDataComp->SetCurrentMP(NewMP);
	StaminaRegenAccumulator = 0.0f;

	if (const UWorld* World = GetWorld())
	{
		LastStaminaConsumeTime = World->GetTimeSeconds();
	}

	CheckAndBroadcastZoneChange();
	return true;
}

bool AHeroCharacter::TryConsumeDodgeStamina()
{
	if (!CanHeroDodge())
	{
		return false;
	}
	return ConsumeStamina(GetAdjustedDodgeStaminaCost(), false);
}

void AHeroCharacter::AddBonusStamina(int32 Amount)
{
	if (!IsValid(CharacterDataComp) || Amount <= 0)
	{
		return;
	}
	const int32 TotalMax = GetTotalStaminaMax();
	const int32 NewMP = FMath::Clamp(CharacterDataComp->GetCurrentMP() + Amount, 0, TotalMax);
	CharacterDataComp->SetCurrentMP(NewMP);
	if (NewMP >= GetNormalStaminaCap())
	{
		StaminaRegenAccumulator = 0.0f;
	}
	CheckAndBroadcastZoneChange();
}

bool AHeroCharacter::IsStaminaRegenBlocked() const
{
	if (!IsAlive())
	{
		return true;
	}
	if (bIsDodging || bIsGuarding)
	{
		return true;
	}
	if (const UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		if (MoveComp->IsFalling())
		{
			return true;
		}
	}
	if (IsValid(CharacterDataComp))
	{
		// 攻击 / 技能硬直期间不恢复体力
		if (CharacterDataComp->ActionTags.HasTag(FCombatTags::State_LockSkill)
			|| CharacterDataComp->ActionTags.HasTag(FCombatTags::State_LockMove))
		{
			return true;
		}
	}
	return false;
}

void AHeroCharacter::UpdateStaminaRegen(float DeltaTime)
{
	const float RegenRate = GetEffectiveStaminaRegenRate();
	if (!IsValid(CharacterDataComp) || RegenRate <= 0.0f || DeltaTime <= 0.0f)
	{
		return;
	}

	if (IsStaminaRegenBlocked())
	{
		StaminaRegenAccumulator = 0.0f;
		return;
	}

	if (const UWorld* World = GetWorld())
	{
		if ((World->GetTimeSeconds() - LastStaminaConsumeTime) < StaminaRegenDelay)
		{
			return;
		}
	}

	const int32 NormalCap = GetNormalStaminaCap();
	const int32 CurrentMP = CharacterDataComp->GetCurrentMP();

	// 自然恢复的终点是普通体力上限，不会自然进入活力区，也不会清除已激活的活力区体力
	if (CurrentMP >= NormalCap)
	{
		StaminaRegenAccumulator = 0.0f;
		return;
	}

	StaminaRegenAccumulator += RegenRate * DeltaTime;
	if (StaminaRegenAccumulator >= 1.0f)
	{
		const int32 WholeGain = FMath::FloorToInt(StaminaRegenAccumulator);
		StaminaRegenAccumulator -= static_cast<float>(WholeGain);
		const int32 NewMP = FMath::Min(CurrentMP + WholeGain, NormalCap);
		CharacterDataComp->SetCurrentMP(NewMP);
		if (NewMP >= NormalCap)
		{
			StaminaRegenAccumulator = 0.0f;
		}
		CheckAndBroadcastZoneChange();
	}
}

void AHeroCharacter::CheckAndBroadcastZoneChange()
{
	const EStaminaZone NewZone = GetCurrentStaminaZone();
	if (NewZone != LastBroadcastZone)
	{
		const EStaminaZone Prev = LastBroadcastZone;
		LastBroadcastZone = NewZone;
		OnStaminaZoneChanged.Broadcast(Prev, NewZone);
	}
}

bool AHeroCharacter::IsDodgeMontage(const UAnimMontage* Montage) const
{
	if (!Montage)
	{
		return false;
	}

	for (const TSoftObjectPtr<UAnimMontage>& Entry : DodgeMontages)
	{
		if (Entry.Get() == Montage)
		{
			return true;
		}
	}

	return Montage->GetName().Contains(TEXT("Dodge"), ESearchCase::IgnoreCase);
}

void AHeroCharacter::HandleMontageStarted(UAnimMontage* Montage)
{
	if (bIsGuarding && Montage && Montage != ParryMontage && Montage != ParryImpactMontage)
	{
		StopGuard(false);
	}

	if (!IsDodgeMontage(Montage))
	{
		return;
	}

	if (!TryConsumeDodgeStamina())
	{
		if (USkeletalMeshComponent* MeshComp = GetMesh())
		{
			if (UAnimInstance* AnimInst = MeshComp->GetAnimInstance())
			{
				AnimInst->Montage_Stop(0.0f, Montage);
			}
		}
		return;
	}

	bIsDodging = true;
	ActiveDodgeMontage = Montage;
}

void AHeroCharacter::HandleMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (bIsDodging && (ActiveDodgeMontage.Get() == Montage || IsDodgeMontage(Montage)))
	{
		bIsDodging = false;
		ActiveDodgeMontage = nullptr;
	}
}

FString AHeroCharacter::GetSkillDisplayNameByID(int32 SkillID, int32 SkillLevel) const
{
	if (SkillID <= 0)
	{
		return FString();
	}

	if (UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::Get())
	{
		if (const TArray<FSkillBaseVo*>* SkillLevels = Tables->SkillBaseMap.Find(SkillID))
		{
			if (SkillLevels->Num() > 0)
			{
				const int32 Index = FMath::Clamp(SkillLevel - 1, 0, SkillLevels->Num() - 1);
				if (const FSkillBaseVo* Vo = (*SkillLevels)[Index])
				{
					return Vo->MagName.TrimStartAndEnd();
				}
			}
		}
	}

	// 回退：当 TableDataManagerSubsystem 尚未初始化时（如编辑器预览或单元测试）直接查 SkillBaseVo 数据表
	if (UDataTable* SkillTable = Cast<UDataTable>(StaticLoadObject(UDataTable::StaticClass(), nullptr, TEXT("/Game/TableData/SkillBaseVo.SkillBaseVo"))))
	{
		TArray<FSkillBaseVo*> AllRows;
		SkillTable->GetAllRows<FSkillBaseVo>(TEXT("GetSkillDisplayNameByID"), AllRows);
		const FSkillBaseVo* Matched = nullptr;
		for (const FSkillBaseVo* Row : AllRows)
		{
			if (!Row || Row->ID != SkillID)
			{
				continue;
			}
			if (Row->level == SkillLevel)
			{
				return Row->MagName.TrimStartAndEnd();
			}
			if (!Matched)
			{
				Matched = Row;
			}
		}
		if (Matched)
		{
			return Matched->MagName.TrimStartAndEnd();
		}
	}

	return FString();
}

int32 AHeroCharacter::GetEquippedSkillID(int32 SlotIndex) const
{
	return EquippedSkillSlots.IsValidIndex(SlotIndex) ? EquippedSkillSlots[SlotIndex] : 0;
}

void AHeroCharacter::SetEquippedSkillID(int32 SlotIndex, int32 SkillID)
{
	if (SlotIndex < 0)
	{
		return;
	}
	if (EquippedSkillSlots.Num() <= SlotIndex)
	{
		EquippedSkillSlots.SetNumZeroed(SlotIndex + 1);
	}
	EquippedSkillSlots[SlotIndex] = FMath::Max(0, SkillID);
}

bool AHeroCharacter::UseSkillSlot(int32 SlotIndex, int32 CurrentWeaponType, ACombatCharacter* TryToTarget)
{
	if (!IsValid(SkillComp) || SlotIndex < 0)
	{
		return false;
	}
	int32 SkillID = GetEquippedSkillID(SlotIndex);
	int32 SkillLevel = 1;
	if (USkillProgressionSubsystem* SkillSub = USkillProgressionSubsystem::GetForActor(this))
	{
		SkillSub->SyncEquippedSkillsToHero(this);
		SkillID = SkillSub->GetEquippedSkill(SlotIndex);
		SkillLevel = SkillSub->GetSkillLevel(SkillID);
		if (SkillID <= 0 || SkillLevel <= 0)
		{
			return false;
		}
	}
	if (SkillID <= 0)
	{
		return false;
	}
	return SkillComp->UseSkill(SkillID, CurrentWeaponType, SkillLevel, TryToTarget);
}

FString AHeroCharacter::GetEquippedSkillDisplayName(int32 SlotIndex) const
{
	const int32 SkillID = GetEquippedSkillID(SlotIndex);
	if (SkillID <= 0)
	{
		return FString();
	}
	if (const USkillProgressionSubsystem* SkillSub = USkillProgressionSubsystem::GetForActor(this))
	{
		if (SkillSub->GetEquippedSkill(SlotIndex) == SkillID)
		{
			return SkillSub->GetEquippedSkillDisplayName(SlotIndex);
		}
	}
	return GetSkillDisplayNameByID(SkillID, 1);
}

// ==================== 英雄专属：怒气系统实现 ====================

static float SanitizeHeroRage(float InRage, int32 MaxCharges)
{
	const float Clamped = FMath::Clamp(InRage, 0.0f, static_cast<float>(FMath::Max(1, MaxCharges)));
	const float NearestInt = FMath::RoundToFloat(Clamped);
	// 消除 0.2 * 5 等浮点累加产生的 0.9999999 误差，确保满 5 次普攻稳定激活 1 点
	if (FMath::Abs(Clamped - NearestInt) < 1e-4f)
	{
		return NearestInt;
	}
	return Clamped;
}

float AHeroCharacter::GetCurrentRage() const
{
	return SanitizeHeroRage(CurrentRage, GetMaxRageCharges());
}

int32 AHeroCharacter::GetAvailableRageCharges() const
{
	const float CleanRage = GetCurrentRage();
	return FMath::Clamp(FMath::FloorToInt(CleanRage + 1e-4f), 0, GetMaxRageCharges());
}

float AHeroCharacter::GetChargingRageProgress() const
{
	const int32 MaxC = GetMaxRageCharges();
	const int32 FullCharges = GetAvailableRageCharges();
	if (FullCharges >= MaxC)
	{
		return 0.0f;
	}
	const float Frac = GetCurrentRage() - static_cast<float>(FullCharges);
	return FMath::Clamp(Frac, 0.0f, 1.0f);
}

bool AHeroCharacter::HasEnoughRage(int32 Cost) const
{
	if (Cost <= 0)
	{
		return true;
	}
	return GetAvailableRageCharges() >= Cost;
}

bool AHeroCharacter::HasEnoughRageFloat(float Cost) const
{
	if (Cost <= 0.0f)
	{
		return true;
	}
	return (GetCurrentRage() + 1e-4f) >= Cost;
}

void AHeroCharacter::SetCurrentRage(float NewRage)
{
	const float Sanitized = SanitizeHeroRage(NewRage, GetMaxRageCharges());
	if (!FMath::IsNearlyEqual(CurrentRage, Sanitized, 1e-5f))
	{
		CurrentRage = Sanitized;
		OnRageChanged.Broadcast(CurrentRage, GetAvailableRageCharges());
	}
	else
	{
		CurrentRage = Sanitized;
	}
}

void AHeroCharacter::AddRage(float Amount)
{
	if (Amount <= 0.0f || !IsAlive())
	{
		return;
	}
	SetCurrentRage(GetCurrentRage() + Amount);
}

bool AHeroCharacter::ConsumeRage(int32 Cost)
{
	if (Cost <= 0)
	{
		return true;
	}
	if (!HasEnoughRage(Cost))
	{
		return false;
	}
	SetCurrentRage(GetCurrentRage() - static_cast<float>(Cost));
	return true;
}

bool AHeroCharacter::ConsumeRageFloat(float Cost)
{
	if (Cost <= 0.0f)
	{
		return true;
	}
	if (!HasEnoughRageFloat(Cost))
	{
		return false;
	}
	SetCurrentRage(GetCurrentRage() - Cost);
	return true;
}

bool AHeroCharacter::IsNormalAttackSkill(const FSkillBaseVo* SkillVo) const
{
	if (!SkillVo)
	{
		return false;
	}
	if (SkillVo->ID == NormalAttackSkillID)
	{
		return true;
	}
	return SkillVo->skillVisualDataID.Equals(TEXT("weapon"), ESearchCase::IgnoreCase);
}

int32 AHeroCharacter::GetSkillRageCostByID(int32 SkillID) const
{
	if (SkillID == NormalAttackSkillID)
	{
		return 0;
	}
	if (const int32* OverrideCost = SkillRageCostOverrides.Find(SkillID))
	{
		return FMath::Max(0, *OverrideCost);
	}
	return FMath::Max(0, DefaultSkillRageCost);
}

int32 AHeroCharacter::GetSkillRageCost(int32 SkillID, const FSkillBaseVo* SkillVo) const
{
	if (IsNormalAttackSkill(SkillVo))
	{
		return 0;
	}
	return GetSkillRageCostByID(SkillID);
}

void AHeroCharacter::OnNormalAttackAccumulateRage()
{
	if (NormalAttackRageGain > 0.0f)
	{
		// 装备“怒气获取%”
		const float GainScale = FMath::Max(0.0f, 1.0f + GetHeroAttr(AttributeEnum::RageGainPercent) / 100.0f);
		AddRage(NormalAttackRageGain * GainScale);
	}
}

// Called every frame
void AHeroCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	TickGuard(DeltaTime);
	TickPotion(DeltaTime);

	// 监测运行时或编辑器 Details 面板直接修改 StaminaZoneCapacities 数组
	bool bZoneConfigChanged = (StaminaZoneCapacities.Num() != HeroStaminaDefaults::ZoneCount);
	if (!bZoneConfigChanged)
	{
		for (int32 i = 0; i < HeroStaminaDefaults::ZoneCount; ++i)
		{
			if (FMath::Max(0, StaminaZoneCapacities[i]) != CachedZoneCapacities[i])
			{
				bZoneConfigChanged = true;
				break;
			}
		}
	}
	if (bZoneConfigChanged)
	{
		SyncStaminaZoneConfig();
	}

	UpdateStaminaRegen(DeltaTime);

	// 装备栏挂在玩家控制器上，打开背包时才会创建：没绑定时每 0.5 秒尝试一次
	if (!BoundEquipment.IsValid())
	{
		EquipmentBindRetryTimer -= DeltaTime;
		if (EquipmentBindRetryTimer <= 0.0f)
		{
			EquipmentBindRetryTimer = 0.5f;
			TryBindEquipment();
		}
	}

	// 带过来的状态：装备绑定后立即写入；万一一直没装备栏，2 秒后也写入
	if (bPendingCarriedVitals)
	{
		CarriedVitalsWait -= DeltaTime;
		if (BoundEquipment.IsValid() || CarriedVitalsWait <= 0.0f)
		{
			ApplyCarriedVitals();
		}
	}
}

void AHeroCharacter::ApplyCarriedVitals()
{
	bPendingCarriedVitals = false;
	if (!IsValid(CharacterDataComp)) return;
	CharacterDataComp->SetCurrentHP(FMath::Clamp(CarriedHP, 1, FMath::Max(1, CharacterDataComp->GetMaxHP())));
	CharacterDataComp->SetCurrentMP(FMath::Clamp(CarriedStamina, 0, GetTotalStaminaMax()));
	StaminaRegenAccumulator = 0.0f;
	SetCurrentRage(CarriedRage);
	CheckAndBroadcastZoneChange();
}

// ==================== 装备资源属性 ====================

int32 AHeroCharacter::GetHeroAttr(int32 AttributeID) const
{
	return IsValid(CharacterDataComp) ? CharacterDataComp->GetAttr(AttributeID) : 0;
}

int32 AHeroCharacter::GetMaxRageCharges() const
{
	return FMath::Clamp(MaxRageCharges + GetHeroAttr(AttributeEnum::RageMax), 1, 10);
}

int32 AHeroCharacter::GetAdjustedAttackStaminaCost(int32 BaseCost) const
{
	if (BaseCost <= 0) return BaseCost;
	const float Reduce = FMath::Clamp(GetHeroAttr(AttributeEnum::AttackStaminaCostReduce), 0, 75) / 100.0f;
	return FMath::Max(1, FMath::RoundToInt(BaseCost * (1.0f - Reduce)));
}

int32 AHeroCharacter::GetAdjustedDodgeStaminaCost() const
{
	if (DodgeStaminaCost <= 0) return DodgeStaminaCost;
	const float Reduce = FMath::Clamp(GetHeroAttr(AttributeEnum::DodgeStaminaCostReduce), 0, 75) / 100.0f;
	return FMath::Max(1, FMath::RoundToInt(DodgeStaminaCost * (1.0f - Reduce)));
}

float AHeroCharacter::GetEffectiveStaminaRegenRate() const
{
	// 中毒等 Buff 对体力恢复的影响通过“体力恢复速度%”属性体现（Buff 蓝图的 ApplyAttributesModify）
	return StaminaRegenRate * FMath::Max(0.0f, 1.0f + GetHeroAttr(AttributeEnum::StaminaRegenPercent) / 100.0f);
}

void AHeroCharacter::RefreshEquipmentAttributes()
{
	if (IsValid(HeroDataComp))
	{
		HeroDataComp->CalBaseAttributes();
	}
}

void AHeroCharacter::TryBindEquipment()
{
	if (USkillProgressionSubsystem* SkillSub = USkillProgressionSubsystem::GetForActor(this))
	{
		SkillSub->SyncEquippedSkillsToHero(this);
	}

	const AController* MyController = GetController();
	UEquipmentComponent* Equipment = MyController ? MyController->FindComponentByClass<UEquipmentComponent>() : nullptr;
	if (!Equipment || BoundEquipment.Get() == Equipment)
	{
		return;
	}
	if (UEquipmentComponent* Old = BoundEquipment.Get())
	{
		Old->OnEquipmentChanged.RemoveDynamic(this, &AHeroCharacter::HandleEquipmentChanged);
	}
	BoundEquipment = Equipment;
	Equipment->OnEquipmentChanged.AddUniqueDynamic(this, &AHeroCharacter::HandleEquipmentChanged);
	RefreshEquipmentAttributes();
}

void AHeroCharacter::HandleEquipmentChanged()
{
	RefreshEquipmentAttributes();
}

// ---------------- 持续举盾 / 药水 ----------------

void AHeroCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// 蓝图没配就按默认路径找（按键映射在 IMC_Default：Ctrl = IA_Parry，C = IA_Potion）
	if (!ParryInputAction)
	{
		ParryInputAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/Actions/IA_Parry.IA_Parry"));
	}
	if (!PotionInputAction)
	{
		PotionInputAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/Actions/IA_Potion.IA_Potion"));
	}
	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		if (ParryInputAction)
		{
			EIC->BindAction(ParryInputAction.Get(), ETriggerEvent::Started, this, &AHeroCharacter::HandleGuardPressed);
			EIC->BindAction(ParryInputAction.Get(), ETriggerEvent::Completed, this, &AHeroCharacter::HandleGuardReleased);
			EIC->BindAction(ParryInputAction.Get(), ETriggerEvent::Canceled, this, &AHeroCharacter::HandleGuardReleased);
		}
		if (PotionInputAction)
		{
			EIC->BindAction(PotionInputAction.Get(), ETriggerEvent::Started, this, &AHeroCharacter::HandlePotionInput);
		}
	}
}

void AHeroCharacter::HandleGuardPressed()
{
	bGuardInputHeld = true;
	StartGuard();
}

void AHeroCharacter::HandleGuardReleased()
{
	bGuardInputHeld = false;
	StopGuard(true);
}

bool AHeroCharacter::CanGuard() const
{
	const UWorld* World = GetWorld();
	if (!World || !IsAlive() || bIsDodging || bDrinking || !CharacterDataComp)
	{
		return false;
	}
	if (!USkillLogicBase::HasEquippedShield(this))
	{
		return false;
	}
	if (CharacterDataComp->GetCurrentMP() <= 0 || World->GetTimeSeconds() < GuardBreakRecoveryTime)
	{
		return false;
	}
	// 出招起手 / 判定段（LockSkill）不能用举盾取消，后摇可以
	if (CharacterDataComp->ActionTags.HasTag(FCombatTags::State_LockSkill))
	{
		return false;
	}
	if (const UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		if (Move->IsFalling())
		{
			return false;
		}
	}
	return true;
}

bool AHeroCharacter::StartGuard()
{
	if (bIsGuarding)
	{
		return true;
	}
	if (!CanGuard())
	{
		return false;
	}

	bIsGuarding = true;
	if (UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		// 若正处于普攻/技能后摇（已离开 LockSkill），立刻淡出后摇动作以迅速举盾
		if (UAnimMontage* Active = AnimInst->GetCurrentActiveMontage())
		{
			if (Active != ParryMontage && Active != ParryImpactMontage)
			{
				AnimInst->Montage_Stop(0.10f, Active);
			}
		}
		if (ParryMontage)
		{
			AnimInst->Montage_Play(ParryMontage);
		}
	}
	return true;
}

void AHeroCharacter::StopGuard(bool bPlayBlendOut)
{
	if (!bIsGuarding)
	{
		return;
	}
	bIsGuarding = false;

	if (UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		const float BlendOut = bPlayBlendOut ? 0.14f : 0.06f;
		if (ParryMontage && AnimInst->Montage_IsPlaying(ParryMontage))
		{
			AnimInst->Montage_Stop(BlendOut, ParryMontage);
		}
		if (ParryImpactMontage && AnimInst->Montage_IsPlaying(ParryImpactMontage))
		{
			AnimInst->Montage_Stop(BlendOut, ParryImpactMontage);
		}
	}
}

bool AHeroCharacter::IsGuarding() const
{
	return bIsGuarding && IsAlive();
}

void AHeroCharacter::TickGuard(float DeltaTime)
{
	if (bIsGuarding)
	{
		if (!bGuardInputHeld)
		{
			StopGuard(true);
			return;
		}
		if (!CanGuard())
		{
			StopGuard(false);
			return;
		}

		// 震盾动作播完后，若仍按住 Ctrl 则无缝回到持续举盾循环段
		if (ParryMontage)
		{
			if (UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
			{
				const bool bPlayingGuard = AnimInst->Montage_IsPlaying(ParryMontage);
				const bool bPlayingImpact = ParryImpactMontage && AnimInst->Montage_IsPlaying(ParryImpactMontage);
				if (!bPlayingGuard && !bPlayingImpact)
				{
					AnimInst->Montage_Play(ParryMontage, 1.0f, EMontagePlayReturnType::MontageLength, GuardLoopStartTime);
				}
			}
		}
	}
	else if (bGuardInputHeld && CanGuard())
	{
		StartGuard();
	}
}

bool AHeroCharacter::TryGuardHit(ACombatCharacter* Attacker)
{
	if (!IsGuarding() || !IsValid(Attacker) || Attacker == this)
	{
		return false;
	}
	const FVector ToAttacker = (Attacker->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (FVector::DotProduct(GetActorForwardVector().GetSafeNormal2D(), ToAttacker) < FMath::Cos(FMath::DegreesToRadians(ParryAngle * 0.5f)))
	{
		return false;
	}

	const bool bIsRanged = FVector::Dist2D(Attacker->GetActorLocation(), GetActorLocation()) > GuardMeleeRange;
	const int32 StaminaCost = bIsRanged ? GuardRangedStaminaCost : GuardMeleeStaminaCost;
	if (StaminaCost > 0)
	{
		ConsumeStamina(StaminaCost, true);
	}

	const FVector FxLoc = GetActorLocation() + GetActorForwardVector() * 45.0f + FVector(0.0f, 0.0f, 30.0f);
	if (ParrySound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ParrySound, FxLoc);
	}

	if (CharacterDataComp && CharacterDataComp->GetCurrentMP() <= 0)
	{
		// 体力耗尽触发破盾（本次仍挡住伤害，但强制收盾并短暂硬直）
		StopGuard(false);
		if (const UWorld* World = GetWorld())
		{
			GuardBreakRecoveryTime = World->GetTimeSeconds() + GuardBreakRecoverySeconds;
		}
		if (GuardBreakMontage)
		{
			if (UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
			{
				AnimInst->Montage_Play(GuardBreakMontage);
			}
		}
		return true;
	}

	if (ParryImpactMontage)
	{
		if (UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
		{
			AnimInst->Montage_Play(ParryImpactMontage);
		}
	}
	return true;
}

bool AHeroCharacter::TryDrinkPotion()
{
	UWorld* World = GetWorld();
	if (!World || !IsAlive() || bDrinking || bIsDodging || PotionCharges <= 0 || World->GetTimeSeconds() < PotionReadyTime)
	{
		return false;
	}
	if (const UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		if (Move->IsFalling())
		{
			return false;
		}
	}
	UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!AnimInst || !DrinkMontage)
	{
		return false;
	}
	if (bIsGuarding)
	{
		StopGuard(false);
	}
	// 出招、闪避等非举盾动作中不能喝（要先找空档）
	if (const UAnimMontage* CurMontage = AnimInst->GetCurrentActiveMontage())
	{
		if (CurMontage != ParryMontage && CurMontage != ParryImpactMontage)
		{
			return false;
		}
	}
	if (AnimInst->Montage_Play(DrinkMontage) <= 0.0f)
	{
		return false;
	}
	bDrinking = true;
	bSipped = false;
	return true;
}

float AHeroCharacter::GetPotionCooldownRemaining() const
{
	const UWorld* World = GetWorld();
	return World ? FMath::Max(0.0f, static_cast<float>(PotionReadyTime - World->GetTimeSeconds())) : 0.0f;
}

void AHeroCharacter::TickPotion(float DeltaTime)
{
	if (bDrinking)
	{
		UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
		const bool bPlaying = AnimInst && DrinkMontage && AnimInst->Montage_IsPlaying(DrinkMontage);
		if (!bPlaying)
		{
			bDrinking = false;   // 被打断 / 被别的动作顶掉：没喝到就不扣瓶
		}
		else if (!bSipped && AnimInst->Montage_GetPosition(DrinkMontage) >= PotionSipTime)
		{
			bSipped = true;
			PotionCharges = FMath::Max(0, PotionCharges - 1);
			PotionReadyTime = GetWorld()->GetTimeSeconds() + PotionCooldown;
			if (CharacterDataComp)
			{
				HealRemaining += CharacterDataComp->GetMaxHP() * PotionHealPercent / 100.0f;
				HealRate = HealRemaining / FMath::Max(0.05f, PotionHealDuration);
			}
		}
	}
	// 喝下后的持续回血
	if (HealRemaining > 0.0f && CharacterDataComp && IsAlive())
	{
		const float Step = FMath::Min(HealRemaining, HealRate * DeltaTime);
		HealRemaining -= Step;
		HealAccum += Step;
		const int32 Whole = FMath::FloorToInt(HealAccum);
		if (Whole > 0 || HealRemaining <= 0.0f)
		{
			const int32 Amount = HealRemaining <= 0.0f ? FMath::RoundToInt(HealAccum) : Whole;
			HealAccum -= Amount;
			if (Amount > 0)
			{
				CharacterDataComp->SetCurrentHP(FMath::Min(CharacterDataComp->GetMaxHP(), CharacterDataComp->GetCurrentHP() + Amount));
			}
		}
	}
}

void AHeroCharacter::SelfOnHurt(float Damage, FVector HitLocation, bool bHitReact)
{
	if (bIsGuarding && bHitReact)
	{
		StopGuard(false);
	}
	// 喝药还没喝下就挨打：动作打断，不扣瓶
	if (bDrinking && !bSipped && bHitReact && DrinkMontage)
	{
		if (UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
		{
			AnimInst->Montage_Stop(0.1f, DrinkMontage);
		}
		bDrinking = false;
	}
	Super::SelfOnHurt(Damage, HitLocation, bHitReact);
}
