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

	// 从上一个战斗关卡传送过来：生命 / 怒气接着用，不补满
	if (UStageFlowSubsystem* Flow = UStageFlowSubsystem::Get(this))
	{
		FHeroVitalsCarry Carry;
		if (Flow->TakeHeroVitals(Carry))
		{
			bPendingCarriedVitals = true;
			CarriedHP = Carry.HP;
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
}

#if WITH_EDITOR
void AHeroCharacter::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	SetCurrentRage(CurrentRage);
}
#endif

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
	return IsAlive();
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
	SetCurrentRage(CarriedRage);
}

// ==================== 装备资源属性 ====================

int32 AHeroCharacter::GetHeroAttr(int32 AttributeID) const
{
	return IsValid(CharacterDataComp) ? CharacterDataComp->GetAttr(AttributeID) : 0;
}

int32 AHeroCharacter::GetMaxRageCharges() const
{
	return FMath::Clamp(MaxRageCharges + GetHeroAttr(AttributeEnum::RageMax), 1, 5);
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

void AHeroCharacter::HandleCharacterLevelUp(int32 OldLevel, int32 NewLevel, int32 GainedHP)
{
	LastAppliedHeroLevel = NewLevel;
	RefreshEquipmentAttributes();

	// 升级瞬间回满生命
	if (IsValid(CharacterDataComp) && IsAlive())
	{
		CharacterDataComp->SetCurrentHP(CharacterDataComp->GetMaxHP());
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
	OnHeroLevelUp(NewLevel, GainedHP);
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

bool AHeroCharacter::IsSprinting() const
{
	if (!bSprintHeld || !IsAlive() || bDrinking)
	{
		return false;
	}
	// 站着按 Shift 不算跑
	if (GetVelocity().SizeSquared2D() < 50.0f * 50.0f)
	{
		return false;
	}
	// 出招 / 硬直中不加速
	return !(CharacterDataComp && (CharacterDataComp->ActionTags.HasTag(FCombatTags::State_LockSkill)
		|| CharacterDataComp->ActionTags.HasTag(FCombatTags::State_LockMove)));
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
