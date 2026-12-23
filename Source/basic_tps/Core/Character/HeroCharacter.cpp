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
#include "basic_tps/Core/NotifyState/ANS_CombatActionLock.h"
#include "basic_tps/Core/NotifyState/CombatGameplayTags.h"
#include "basic_tps/Core/TableData/SkillBaseVo.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "Engine/DataTable.h"
#include "basic_tps/Core/Data/CombatTypes.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/CharacterLevel/CharacterLevelSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "NiagaraFunctionLibrary.h"
#include "Equipment/EquipmentComponent.h"
#include "Equipment/EquipmentPassive.h"
#include "basic_tps/Core/World/StageFlow.h"
#include "GameFramework/Controller.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "basic_tps/Core/Character/MonsterCharacter.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "Animation/Skeleton.h"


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

	// 血瓶数量整次游戏保留，不自动补满（营地药水商人买）；刚开游戏给满瓶
	PotionCharges = PotionMaxCharges;
	if (const UStageFlowSubsystem* Flow = UStageFlowSubsystem::Get(this))
	{
		PotionCharges = FMath::Clamp(Flow->LoadPotionCharges(PotionMaxCharges), 0, PotionMaxCharges);
	}

	SyncStaminaZoneConfig();
	LastBroadcastZone = GetCurrentStaminaZone();
	LastAttackZoneSnapshot = LastBroadcastZone;

	// 进入关卡立即从技能子系统同步 4 个键位
	if (USkillProgressionSubsystem* SkillSub = USkillProgressionSubsystem::GetForActor(this))
	{
		SkillSub->SyncEquippedSkillsToHero(this);
	}

	TryBindCharacterLevel();

	// 只有能接管根运动转换时才监听出招，已有的根运动处理器保持原样。
	UCharacterMovementComponent* HeroMovement = GetCharacterMovement();
	UAnimInstance* HeroAnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (HeroMovement && HeroAnimInstance && !HeroMovement->ProcessRootMotionPostConvertToWorld.IsBound())
	{
		HeroMovement->ProcessRootMotionPostConvertToWorld.BindUObject(this, &AHeroCharacter::ProcessRootMotionMomentum);
		HeroAnimInstance->OnMontageStarted.AddUniqueDynamic(this, &AHeroCharacter::HandleMontageStartedForMomentum);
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
}

void AHeroCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UEquipmentComponent* Equipment = BoundEquipment.Get())
	{
		Equipment->OnEquipmentChanged.RemoveDynamic(this, &AHeroCharacter::HandleEquipmentChanged);
	}
	BoundEquipment.Reset();

	if (UCharacterLevelSubsystem* LevelSub = BoundLevelSubsystem.Get())
	{
		LevelSub->OnCharacterLevelUp.RemoveDynamic(this, &AHeroCharacter::HandleCharacterLevelUp);
		LevelSub->OnCharacterExpChanged.RemoveDynamic(this, &AHeroCharacter::HandleCharacterExpChanged);
	}
	BoundLevelSubsystem.Reset();

	if (UCharacterMovementComponent* HeroMovement = GetCharacterMovement();
		HeroMovement && HeroMovement->ProcessRootMotionPostConvertToWorld.IsBoundToObject(this))
	{
		HeroMovement->ProcessRootMotionPostConvertToWorld.Unbind();
	}
	if (UAnimInstance* HeroAnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		HeroAnimInstance->OnMontageStarted.RemoveDynamic(this, &AHeroCharacter::HandleMontageStartedForMomentum);
	}

	Super::EndPlay(EndPlayReason);
}

static bool HasSkillLockNotify(const UAnimMontage& Montage)
{
	return Montage.Notifies.ContainsByPredicate([](const FAnimNotifyEvent& Event)
	{
		const auto* Lock = Cast<UANS_CombatActionLock>(Event.NotifyStateClass);
		return Lock && Lock->LockTag == FCombatTags::State_LockSkill;
	});
}

void AHeroCharacter::HandleMontageStartedForMomentum(UAnimMontage* Montage)
{
	const FAnimMontageInstance* Instance = GetRootMotionAnimMontageInstance();
	if (!Instance || Instance->Montage != Montage)
	{
		// 独立的上肢槽不打断正在进行的速度过渡。
		return;
	}
	MomentumMontageInstanceID = INDEX_NONE;
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	const USkillLogicBase* Logic = SkillComp ? SkillComp->ActiveSkillLogic.Get() : nullptr;
	if (!MoveComp || !Logic || !IsNormalAttackSkill(Logic->InitEffectContext.SkillBaseVo)
		|| !HasSkillLockNotify(*Montage) || AttackMomentumCarryTime <= 0.0f || AttackMomentumCarryScale <= 0.0f)
	{
		return;
	}
	MomentumMontageInstanceID = Instance->GetInstanceID();
	MomentumCarryVelocity = MoveComp->Velocity;
	MomentumCarryElapsed = 0.0f;
	MomentumCarryDuration = AttackMomentumCarryTime;
}

FTransform AHeroCharacter::ProcessRootMotionMomentum(const FTransform& InRootMotion, UCharacterMovementComponent* MoveComp, float DeltaSeconds)
{
	if (MomentumMontageInstanceID == INDEX_NONE || DeltaSeconds <= 0.0f)
	{
		return InRootMotion;
	}
	const FAnimMontageInstance* Instance = GetRootMotionAnimMontageInstance();
	if (!Instance || Instance->GetInstanceID() != MomentumMontageInstanceID)
	{
		MomentumMontageInstanceID = INDEX_NONE;
		return InRootMotion;
	}

	float Weight = 1.0f;
	if (MoveComp->IsFalling())
	{
		// 跳攻沿用物理速度（含撞墙结果），落地后短暂卸力，避免空中刹停或落地滑步。
		MomentumCarryVelocity = MoveComp->Velocity;
		MomentumCarryElapsed = 0.0f;
		MomentumCarryDuration = FMath::Min(MomentumCarryDuration, 0.12f);
	}
	else
	{
		// 用帧中点采样；慢走时逐渐减弱，原地出刀保留动画本身的跨步。
		const float MidTime = MomentumCarryElapsed + DeltaSeconds * 0.5f;
		const float Speed = static_cast<float>(MomentumCarryVelocity.Size2D());
		Weight = FMath::Clamp(AttackMomentumCarryScale, 0.0f, 1.0f) * FMath::SmoothStep(0.0f, 100.0f, Speed)
			* (1.0f - FMath::SmoothStep(0.0f, MomentumCarryDuration, MidTime));
		MomentumCarryElapsed += DeltaSeconds;
		if (MomentumCarryElapsed >= MomentumCarryDuration)
		{
			MomentumMontageInstanceID = INDEX_NONE;
		}
	}

	// 水平位移交叉混合，防止跑速与跨步速度相加。高度与转向仍由原根运动和移动组件处理。
	FTransform Out = InRootMotion;
	const FVector RootDelta = InRootMotion.GetTranslation();
	FVector MoveDelta = MomentumCarryVelocity * DeltaSeconds;
	MoveDelta.Z = RootDelta.Z;
	Out.SetTranslation(FMath::Lerp(RootDelta, MoveDelta, Weight));
	return Out;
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
	// 类默认对象只是配置模板；每个角色需要独立实例来保存武器连招状态。
	for (auto& WeaponEntry : WeaponVisualCollection)
	{
		USkillLogicBase* SkillTemplate = WeaponEntry.Value.Get();
		if (IsValid(SkillTemplate) && SkillTemplate->HasAnyFlags(RF_ClassDefaultObject))
		{
			WeaponEntry.Value = NewObject<USkillLogicBase>(this, SkillTemplate->GetClass());
		}
	}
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
	// 体质：1 点体质 = 正常区（普通区）容量 +1；装备：活力区容量 +、无力区容量 −
	Result[static_cast<int32>(EStaminaZone::Normal)] += FMath::Max(0, GetHeroAttr(AttributeEnum::Constitution));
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
	// 普攻没有 CD，可在连段期间再次输入，但不能跳过重受击的动作锁。
	if (HeavyHitMontage && CharacterDataComp && CharacterDataComp->ActionTags.HasTag(FCombatTags::State_LockSkill))
	{
		const UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
		if (AnimInst && AnimInst->GetActiveInstanceForMontage(HeavyHitMontage))
		{
			return false;
		}
	}
	return IsAlive() && GetCurrentStaminaZone() != EStaminaZone::Exhausted;
}

bool AHeroCharacter::CanHeroJump() const
{
	if (!IsAlive() || bDrinking)
	{
		return false;
	}
	// 技能锁结束就允许起跳，移动锁可以持续到更晚的收招阶段。
	return !(CharacterDataComp && CharacterDataComp->ActionTags.HasTag(FCombatTags::State_LockSkill));
}

bool AHeroCharacter::CanJumpInternal_Implementation() const
{
	return CanHeroJump() && Super::CanJumpInternal_Implementation();
}

void AHeroCharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();
	if (const auto* Progress = USkillProgressionSubsystem::GetForActor(this))
	{
		Progress->ApplyCastBuffs(this, nullptr);
	}
	UEquipmentComponent::TriggerPassives(this, EEquipmentTrigger::Jump);
	// 实际离地后才淡出已解锁的出招动作，保留举盾等无技能锁的蒙太奇。
	if (UAnimMontage* Montage = GetCurrentMontage(); Montage && HasSkillLockNotify(*Montage))
	{
		GetMesh()->GetAnimInstance()->Montage_Stop(0.08f, Montage);
	}

	const int32 JumpCost = GetAdjustedJumpStaminaCost();
	if (JumpCost > 0)
	{
		ConsumeStamina(JumpCost, true);
	}
	// 按着方向起跳：水平速度设成 JumpHorizontalSpeed，空中不减速（跳得远、落点在起跳时就定了）
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Dir = GetLastMovementInputVector().GetSafeNormal2D();
	if (!Move || Dir.IsNearlyZero() || JumpHorizontalSpeed <= 0.0f)
	{
		return;
	}
	const float Speed = FMath::Max(JumpHorizontalSpeed, static_cast<float>(Move->Velocity.Size2D()));
	Move->Velocity.X = Dir.X * Speed;
	Move->Velocity.Y = Dir.Y * Speed;
	if (!bLeapJump)
	{
		SavedBrakingDecelFalling = Move->BrakingDecelerationFalling;
		bSavedSeparateBrakingFriction = Move->bUseSeparateBrakingFriction;
		bLeapJump = true;
	}
	// 空中速度超过 MaxWalkSpeed 时引擎会刹车（BrakingDecelerationFalling + 单独的刹车摩擦 BrakingFriction），跳远期间都关掉；
	// 关掉单独刹车摩擦后空中用 FallingLateralFriction（0）
	Move->BrakingDecelerationFalling = 0.0f;
	Move->bUseSeparateBrakingFriction = false;
}

void AHeroCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (bLeapJump)
	{
		bLeapJump = false;
		if (UCharacterMovementComponent* Move = GetCharacterMovement())
		{
			Move->BrakingDecelerationFalling = SavedBrakingDecelFalling;
			Move->bUseSeparateBrakingFriction = bSavedSeparateBrakingFriction;
		}
	}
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
	if (IsSprinting())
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
	if (USkillProgressionSubsystem* SkillSub = USkillProgressionSubsystem::GetForActor(this))
	{
		SkillSub->SyncEquippedSkillsToHero(this);
		SkillID = SkillSub->GetEquippedSkill(SlotIndex);
		if (SkillID <= 0 || !SkillSub->IsSkillUnlocked(SkillID))
		{
			return false;
		}
	}
	if (SkillID <= 0)
	{
		return false;
	}
	return SkillComp->UseSkill(SkillID, CurrentWeaponType, 0, TryToTarget);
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
	TickPotion(DeltaTime);
	if (LightHitEndTime > 0.0 && (GetWorld()->GetTimeSeconds() >= LightHitEndTime || !IsAlive()
		|| CharacterDataComp->ActionTags.HasTag(FCombatTags::State_SuperArmor)))
	{
		CharacterDataComp->ActionTags.RemoveTag(FCombatTags::State_LightHit);
		LightHitEndTime = 0.0;
	}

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

	TickSprint(DeltaTime);
	UpdateStaminaRegen(DeltaTime);

	// 装备栏挂在玩家控制器上，打开背包时才会创建：没绑定时每 0.5 秒尝试一次
	if (!BoundEquipment.IsValid() || !BoundLevelSubsystem.IsValid())
	{
		EquipmentBindRetryTimer -= DeltaTime;
		if (EquipmentBindRetryTimer <= 0.0f)
		{
			EquipmentBindRetryTimer = 0.5f;
			TryBindEquipment();
			TryBindCharacterLevel();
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

int32 AHeroCharacter::GetAdjustedJumpStaminaCost() const
{
	if (JumpStaminaCost <= 0) return JumpStaminaCost;
	const float Reduce = FMath::Clamp(GetHeroAttr(AttributeEnum::JumpStaminaCostReduce), 0, 75) / 100.0f;
	return FMath::Max(1, FMath::RoundToInt(JumpStaminaCost * (1.0f - Reduce)));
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

void AHeroCharacter::TryBindCharacterLevel()
{
	UCharacterLevelSubsystem* LevelSub = UCharacterLevelSubsystem::GetForActor(this);
	if (!LevelSub || BoundLevelSubsystem.Get() == LevelSub)
	{
		return;
	}
	if (UCharacterLevelSubsystem* OldSub = BoundLevelSubsystem.Get())
	{
		OldSub->OnCharacterLevelUp.RemoveDynamic(this, &AHeroCharacter::HandleCharacterLevelUp);
		OldSub->OnCharacterExpChanged.RemoveDynamic(this, &AHeroCharacter::HandleCharacterExpChanged);
	}
	BoundLevelSubsystem = LevelSub;
	LevelSub->OnCharacterLevelUp.AddUniqueDynamic(this, &AHeroCharacter::HandleCharacterLevelUp);
	LevelSub->OnCharacterExpChanged.AddUniqueDynamic(this, &AHeroCharacter::HandleCharacterExpChanged);
	LastAppliedHeroLevel = LevelSub->GetCurrentLevel();
	RefreshEquipmentAttributes();
}

void AHeroCharacter::HandleCharacterLevelUp(int32 OldLevel, int32 NewLevel, int32 GainedHP, int32 GainedConstitution)
{
	LastAppliedHeroLevel = NewLevel;
	RefreshEquipmentAttributes();

	// 17 号文档已定：升级瞬间回满生命，体力补到新的普通上限（已在活力区的不回落）
	if (IsValid(CharacterDataComp) && IsAlive())
	{
		CharacterDataComp->SetCurrentHP(CharacterDataComp->GetMaxHP());
		const int32 NormalCap = GetNormalStaminaCap();
		if (CharacterDataComp->GetCurrentMP() < NormalCap)
		{
			CharacterDataComp->SetCurrentMP(NormalCap);
			StaminaRegenAccumulator = 0.0f;
		}
		CheckAndBroadcastZoneChange();
	}

	if (LevelUpVfx)
	{
		UNiagaraFunctionLibrary::SpawnSystemAttached(
			LevelUpVfx, GetRootComponent(), NAME_None, FVector::ZeroVector, FRotator::ZeroRotator,
			EAttachLocation::SnapToTarget, true);
	}
	if (LevelUpSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, LevelUpSound, GetActorLocation());
	}
	OnHeroLevelUp(NewLevel, GainedHP, GainedConstitution);
}

void AHeroCharacter::HandleCharacterExpChanged()
{
	const UCharacterLevelSubsystem* LevelSub = BoundLevelSubsystem.Get();
	if (!LevelSub)
	{
		return;
	}
	const int32 CurLv = LevelSub->GetCurrentLevel();
	if (CurLv != LastAppliedHeroLevel)
	{
		LastAppliedHeroLevel = CurLv;
		RefreshEquipmentAttributes();
	}
}

// ---------------- 持续举盾 / 药水 ----------------

void AHeroCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// 蓝图没配就按默认路径找（按键映射在 IMC_Default：空格 / 手柄 A = IA_Jump，左 Shift = IA_Sprint，C = IA_Potion）
	if (!JumpInputAction)
	{
		JumpInputAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/Actions/IA_Jump.IA_Jump"));
	}
	if (!SprintInputAction)
	{
		SprintInputAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/Actions/IA_Sprint.IA_Sprint"));
	}
	if (!PotionInputAction)
	{
		PotionInputAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/Actions/IA_Potion.IA_Potion"));
	}
	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		if (JumpInputAction)
		{
			EIC->BindAction(JumpInputAction.Get(), ETriggerEvent::Started, this, &AHeroCharacter::HandleJumpPressed);
			EIC->BindAction(JumpInputAction.Get(), ETriggerEvent::Completed, this, &AHeroCharacter::HandleJumpReleased);
			EIC->BindAction(JumpInputAction.Get(), ETriggerEvent::Canceled, this, &AHeroCharacter::HandleJumpReleased);
		}
		if (SprintInputAction)
		{
			EIC->BindAction(SprintInputAction.Get(), ETriggerEvent::Started, this, &AHeroCharacter::HandleSprintPressed);
			EIC->BindAction(SprintInputAction.Get(), ETriggerEvent::Completed, this, &AHeroCharacter::HandleSprintReleased);
			EIC->BindAction(SprintInputAction.Get(), ETriggerEvent::Canceled, this, &AHeroCharacter::HandleSprintReleased);
		}
		if (PotionInputAction)
		{
			EIC->BindAction(PotionInputAction.Get(), ETriggerEvent::Started, this, &AHeroCharacter::HandlePotionInput);
		}
	}
}

float AHeroCharacter::GetBlockChance() const
{
	if (!USkillLogicBase::HasEquippedShield(this))
	{
		return 0.0f;
	}
	return FMath::Clamp(static_cast<float>(GetHeroAttr(AttributeEnum::Block)), 0.0f, BlockChanceCap);
}

bool AHeroCharacter::RollPassiveBlock(const ACombatCharacter* Attacker)
{
	if (!IsAlive() || !IsValid(Attacker) || Attacker == this)
	{
		return false;
	}
	const float Chance = GetBlockChance();
	if (Chance <= 0.0f || FMath::FRand() * 100.0f >= Chance)
	{
		return false;
	}
	// 左臂插一个小幅格挡动作（LeftArm 插槽，不打断当前动作）+ 盾牌音效
	if (BlockArmMontage)
	{
		if (UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
		{
			AnimInst->Montage_Play(BlockArmMontage, 1.f, EMontagePlayReturnType::MontageLength, 0.f, false);
		}
	}
	if (BlockSound)
	{
		const FVector SoundLoc = GetActorLocation() + GetActorForwardVector() * 45.0f + FVector(0.0f, 0.0f, 30.0f);
		UGameplayStatics::PlaySoundAtLocation(this, BlockSound, SoundLoc);
	}
	return true;
}

bool AHeroCharacter::SetSkeletonSlotGroup(USkeleton* Skeleton, FName SlotName, FName GroupName)
{
#if WITH_EDITOR
	if (!Skeleton || SlotName.IsNone() || GroupName.IsNone())
	{
		return false;
	}
	Skeleton->Modify();
	Skeleton->AddSlotGroupName(GroupName);
	Skeleton->SetSlotGroupName(SlotName, GroupName);
	Skeleton->MarkPackageDirty();
	return Skeleton->GetSlotGroupName(SlotName) == GroupName;
#else
	return false;
#endif
}

bool AHeroCharacter::HasSprintStamina() const
{
	const EStaminaZone Zone = GetCurrentStaminaZone();
	return Zone == EStaminaZone::Normal || Zone == EStaminaZone::Vigorous;
}

bool AHeroCharacter::IsSprinting() const
{
	if (!bSprintHeld || bSprintLockedOut || !IsAlive() || bDrinking || !HasSprintStamina())
	{
		return false;
	}
	// 站着按 Shift 不算跑（不扣体力、照常恢复）
	if (GetVelocity().SizeSquared2D() < 50.0f * 50.0f)
	{
		return false;
	}
	// 出招 / 硬直中不加速
	return !(CharacterDataComp && (CharacterDataComp->ActionTags.HasTag(FCombatTags::State_LockSkill)
		|| CharacterDataComp->ActionTags.HasTag(FCombatTags::State_LockMove)));
}

void AHeroCharacter::TickSprint(float DeltaTime)
{
	if (!IsSprinting())
	{
		SprintDrainAccumulator = 0.0f;
		// 按着 Shift 但体力已不够：锁住，松开再按才能再跑（防止回到普通区又自动跑起来、一顿一顿）
		if (bSprintHeld && !HasSprintStamina())
		{
			bSprintLockedOut = true;
		}
		return;
	}
	SprintDrainAccumulator += SprintStaminaPerSecond * DeltaTime;
	if (SprintDrainAccumulator >= 1.0f)
	{
		const int32 Cost = FMath::FloorToInt(SprintDrainAccumulator);
		SprintDrainAccumulator -= static_cast<float>(Cost);
		ConsumeStamina(Cost, false);
	}
	if (!HasSprintStamina())
	{
		bSprintLockedOut = true;
	}
}

// 格挡使用独立的左臂插槽。只看最新蒙太奇会漏掉同时播放的出招和硬直。
static bool HasMainAction(const UAnimInstance& AnimInst, const UAnimMontage* ArmOverlay)
{
	return AnimInst.MontageInstances.ContainsByPredicate([ArmOverlay](const FAnimMontageInstance* Instance)
	{
		return Instance && Instance->IsActive() && Instance->Montage != ArmOverlay;
	});
}

bool AHeroCharacter::TryDrinkPotion()
{
	UWorld* World = GetWorld();
	if (!World || !IsAlive() || bDrinking || PotionCharges <= 0 || World->GetTimeSeconds() < PotionReadyTime)
	{
		return false;
	}
	// 满血时不让喝药，避免浪费药水
	if (CharacterDataComp && CharacterDataComp->GetCurrentHP() >= CharacterDataComp->GetMaxHP())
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
	// 出招等动作中不能喝（要先找空档）；左臂格挡动作不算
	if (HasMainAction(*AnimInst, BlockArmMontage))
	{
		return false;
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

void AHeroCharacter::SetPotionCharges(int32 NewCharges)
{
	PotionCharges = FMath::Clamp(NewCharges, 0, PotionMaxCharges);
	if (UStageFlowSubsystem* Flow = UStageFlowSubsystem::Get(this))
	{
		Flow->SavePotionCharges(PotionCharges);
	}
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
			SetPotionCharges(PotionCharges - 1);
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
	// HandleHurt 在扣血前调用这里。全吸收或致死都不插入受击动作。
	if (bHitReact && Damage > 0.f && CharacterDataComp && Damage < CharacterDataComp->GetCurrentHP())
	{
		PlayHurtReaction(Damage);
	}
}

void AHeroCharacter::PlayHurtReaction(float Damage)
{
	UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!AnimInst || !GetCharacterMovement()->IsMovingOnGround())
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	// 重受击可覆盖轻受击。主动技能执行中只允许局部反应，不能用上一次残留的技能记录判断待机。
	if (HeavyHitMontage && Now >= NextHeavyHitTime && Damage * 100.f >= HeavyHitHealthPercent * CharacterDataComp->GetMaxHP())
	{
		const USkillLogicBase* Logic = SkillComp ? SkillComp->ActiveSkillLogic.Get() : nullptr;
		const bool bNormalAttack = Logic && IsNormalAttackSkill(Logic->InitEffectContext.SkillBaseVo);
		if ((!HasMainAction(*AnimInst, BlockArmMontage) || (bNormalAttack && !bDrinking)) && AnimInst->Montage_Play(HeavyHitMontage) > 0.f)
		{
			CharacterDataComp->ActionTags.RemoveTag(FCombatTags::State_LightHit);
			LightHitEndTime = 0.0;
			NextHeavyHitTime = Now + HeavyHitInterval;
			NextLightHitTime = Now + LightHitInterval;
			return;
		}
	}

	if (Now >= NextLightHitTime)
	{
		// ABP_Basic 再用 0.07 秒淡出。轻受击不播放蒙太奇，保留挥刀判定与连段。
		CharacterDataComp->ActionTags.AddTag(FCombatTags::State_LightHit);
		LightHitEndTime = Now + 0.13;
		NextLightHitTime = Now + LightHitInterval;
	}
}
