// Fill out your copyright notice in the Description page of Project Settings.


#include "SkillComponent.h"

#include "Equipment/EquipmentComponent.h"
#include "Equipment/EquipmentPassive.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Components/SkeletalMeshComponent.h"
#include "CombatCharacter.h"
#include "CombatComponent.h"
#include "HeroCharacter.h"
#include "basic_tps/Core/Targeting/CombatTargetingComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Effect/MagicEffect.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "basic_tps/Core/NotifyState/CombatGameplayTags.h"
#include "basic_tps/Core/SkillSystem/Notifies/AN_SkillAreaHit.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillSystemConfigDataAsset.h"
#include "basic_tps/Core/TableData/SkillBaseVo.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "basic_tps/Core/Utils/CombatCalculator.h"


// Sets default values for this component's properties
USkillComponent::USkillComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}


// Called when the game starts
void USkillComponent::BeginPlay()
{
	Super::BeginPlay();

	// ...
	
}

namespace SkillComponentInternal
{
	static int32 ReadOwnerWeaponType(const AActor* OwnerActor, int32 Fallback = 1)
	{
		if (!OwnerActor) return Fallback;
		if (const FProperty* Prop = FindFProperty<FProperty>(OwnerActor->GetClass(), TEXT("CurrentWeaponType")))
		{
			const void* Ptr = Prop->ContainerPtrToValuePtr<void>(OwnerActor);
			if (const FEnumProperty* EP = CastField<FEnumProperty>(Prop))
			{
				return static_cast<int32>(EP->GetUnderlyingProperty()->GetSignedIntPropertyValue(Ptr));
			}
			if (const FNumericProperty* NP = CastField<FNumericProperty>(Prop))
			{
				return static_cast<int32>(NP->GetSignedIntPropertyValue(Ptr));
			}
		}
		return Fallback;
	}

	bool ResolveWeaponSwingFinishTime(const UAnimMontage* Montage, float& OutTime)
	{
		if (!Montage) return false;
		for (const FAnimNotifyEvent& Event : Montage->Notifies)
		{
			if (Event.NotifyStateClass && Event.NotifyStateClass->GetClass()->GetName().Contains(TEXT("WeaponTrace")))
			{
				const float EndTime = Event.GetEndTriggerTime();
				if (EndTime > 0.0f)
				{
					OutTime = EndTime;
					return true;
				}
			}
		}
		for (const FAnimNotifyEvent& Event : Montage->Notifies)
		{
			if (Cast<UAN_SkillAreaHit>(Event.Notify.Get()))
			{
				const float HitTime = Event.GetTriggerTime();
				if (HitTime > 0.0f)
				{
					OutTime = HitTime;
					return true;
				}
			}
		}
		return false;
	}
}

void USkillComponent::CancelPendingWeaponAttackPassive()
{
	bPendingWeaponAttackPassive = false;
	PendingWeaponPassiveHero.Reset();
	PendingWeaponPassiveTarget.Reset();
	PendingWeaponPassiveMontage.Reset();
	PendingWeaponPassiveTriggerTime = 0.0f;
	SetComponentTickEnabled(!ActiveFields.IsEmpty());
}

bool USkillComponent::TryScheduleWeaponAttackPassive(AHeroCharacter* HeroAttacker, ACombatCharacter* PassiveTarget)
{
	CancelPendingWeaponAttackPassive();
	USkeletalMeshComponent* HeroMesh = HeroAttacker ? HeroAttacker->GetMesh() : nullptr;
	UAnimInstance* AnimInst = HeroMesh ? HeroMesh->GetAnimInstance() : nullptr;
	const UAnimMontage* ActiveMontage = AnimInst ? AnimInst->GetCurrentActiveMontage() : nullptr;
	float SwingFinishTime = 0.0f;
	if (!ActiveMontage || !SkillComponentInternal::ResolveWeaponSwingFinishTime(ActiveMontage, SwingFinishTime))
	{
		return false;
	}

	const FAnimMontageInstance* MontageInst = AnimInst->GetActiveInstanceForMontage(ActiveMontage);
	if (!MontageInst || MontageInst->GetPosition() >= SwingFinishTime)
	{
		return false;
	}

	PendingWeaponPassiveHero = HeroAttacker;
	PendingWeaponPassiveTarget = PassiveTarget;
	PendingWeaponPassiveMontage = ActiveMontage;
	PendingWeaponPassiveTriggerTime = SwingFinishTime;
	bPendingWeaponAttackPassive = true;
	SetComponentTickEnabled(true);
	return true;
}

void USkillComponent::TrackField(AMagicEffect* Field)
{
	ActiveFields.Add(Field);
	SetComponentTickEnabled(true);
}

bool USkillComponent::IsInsideField() const
{
	if (!GetOwner()) return false;
	const FVector Point = GetOwner()->GetActorLocation();
	for (const auto& Weak : ActiveFields)
	{
		const AMagicEffect* Field = Weak.Get();
		if (!Field) continue;
		const FVector Offset = Point - Field->GetActorLocation();
		if (FMath::Abs(Offset.Z) < 200.f && Offset.SizeSquared2D() <= FMath::Square(Field->FieldRadius)) return true;
	}
	return false;
}

void USkillComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ActiveFields.RemoveAllSwap([](const auto& Weak) { return !Weak.IsValid(); });
	if (IsInsideField())
	{
		const auto* Progress = USkillProgressionSubsystem::GetForActor(GetOwner());
		const float Rate = Progress ? Progress->EquippedBonus(TEXT("FieldRecoveryPercent")) / 100.f : 0.f;
		if (Rate > 0.f && Progress->GetConfig())
		{
			const float Now = GetWorld()->GetTimeSeconds();
			for (auto& Pair : SkillChargeStateMap)
			{
				int32 SlotIndex = INDEX_NONE;
				Progress->GetConfig()->FindSkillEntry(Pair.Key, &SlotIndex);
				const auto& Catalogs = Progress->GetConfig()->SlotCatalogs;
				if (!Catalogs.IsValidIndex(SlotIndex) || !Catalogs[SlotIndex].bFieldCooldownRecovery) continue;
				auto& Charge = Pair.Value;
				const float Full = Now - Charge.MaxCharges * Charge.RechargeDuration;
				if (Charge.LastRechargeStartTime > Full)
					Charge.LastRechargeStartTime = FMath::Max(Full, Charge.LastRechargeStartTime - DeltaTime * Rate);
			}
		}
	}
	if (!bPendingWeaponAttackPassive)
	{
		SetComponentTickEnabled(!ActiveFields.IsEmpty());
		return;
	}

	AHeroCharacter* Hero = PendingWeaponPassiveHero.Get();
	const UAnimMontage* Montage = PendingWeaponPassiveMontage.Get();
	const USkeletalMeshComponent* HeroMesh = Hero ? Hero->GetMesh() : nullptr;
	const UAnimInstance* AnimInst = HeroMesh ? HeroMesh->GetAnimInstance() : nullptr;
	const FAnimMontageInstance* MontageInst = (AnimInst && Montage) ? AnimInst->GetActiveInstanceForMontage(Montage) : nullptr;
	// 左臂格挡可能是最新播放的蒙太奇，挥刀是否中断只看挥刀本身。
	if (!IsValid(Hero) || !Hero->IsAlive() || !MontageInst)
	{
		CancelPendingWeaponAttackPassive();
		return;
	}

	if (MontageInst->GetPosition() >= PendingWeaponPassiveTriggerTime)
	{
		ACombatCharacter* TargetActor = PendingWeaponPassiveTarget.Get();
		CancelPendingWeaponAttackPassive();
		UEquipmentComponent::TriggerPassives(Hero, EEquipmentTrigger::WeaponAttack, TargetActor);
	}
}

bool USkillComponent::UseSkill(int32 SkillID, int32 CurrentWeaponType, int32 ReservedLevel, ACombatCharacter* TryToTarget)
{
    auto* Attacker = Cast<ACombatCharacter>(GetOwner());
    auto* Tables = UTableDataManagerSubsystem::Get();
    if (!IsValid(Attacker) || !IsValid(Attacker->CharacterDataComp) || !Tables || !GetWorld()) return false;

    // 技能没有等级：只用技能表里的第一行
    const auto* SkillRows = Tables->SkillBaseMap.Find(SkillID);
    if (!SkillRows || SkillRows->Num() == 0) return false;
    auto* SkillVo = (*SkillRows)[0];
    if (!SkillVo || !IsSkillReady(SkillID)) return false;
    if (SkillVo->CD > 0 && Attacker->CharacterDataComp->ActionTags.HasTag(FCombatTags::State_LockSkill)) return false;

    USkillLogicBase* SkillLogicTemplate = FindSkillLogicTemplate(SkillVo, CurrentWeaponType);

    auto* HeroAttacker = Cast<AHeroCharacter>(Attacker);
    const bool bIsOffensiveSkill = SkillVo->EffectType > 0;
    int32 HeroStaminaCost = FMath::Max(0, SkillVo->Spell);
    int32 HeroRageCost = 0;
    if (HeroAttacker)
    {
        const bool bIsNormalAttack = HeroAttacker->IsNormalAttackSkill(SkillVo);
        // 非普通攻击技能：按人物等级解锁后方可释放
        if (!bIsNormalAttack)
        {
            if (const USkillProgressionSubsystem* SkillSub = USkillProgressionSubsystem::GetForActor(HeroAttacker))
            {
                if (!SkillSub->IsSkillUnlocked(SkillID))
                {
                    return false;
                }
            }
        }
        // 技能逻辑覆写体力消耗优先；否则仅普攻在表格 Spell <= 0 时回落到默认普攻体力消耗
        if (SkillLogicTemplate && SkillLogicTemplate->StaminaCostOverride > 0)
        {
            HeroStaminaCost = SkillLogicTemplate->StaminaCostOverride;
        }
        else if (HeroStaminaCost <= 0 && bIsNormalAttack)
        {
            HeroStaminaCost = HeroAttacker->DefaultAttackStaminaCost;
        }
        // 消耗体力的进攻技能：无力区禁止发起攻击
        if (bIsOffensiveSkill && HeroStaminaCost > 0 && !HeroAttacker->CanHeroAttack())
        {
            return false;
        }
        // 怒气判定：现有技能默认消耗 1 点怒气，普攻为 0
        HeroRageCost = HeroAttacker->GetSkillRageCost(SkillID, SkillVo);
        if (HeroRageCost > 0 && !HeroAttacker->HasEnoughRage(HeroRageCost))
        {
            return false;
        }
        // 装备“攻击体力消耗降低%”只作用于消耗体力的进攻技能
        if (bIsOffensiveSkill && HeroStaminaCost > 0)
        {
            HeroStaminaCost = HeroAttacker->GetAdjustedAttackStaminaCost(HeroStaminaCost);
        }
        if (!bIsOffensiveSkill && HeroStaminaCost > 0 && HeroAttacker->CharacterDataComp->GetCurrentMP() < HeroStaminaCost)
        {
            return false;
        }
    }

    // Resolve and validate the logic before committing mana or a charge.
    USkillLogicBase* SkillLogicData = SkillLogicTemplate;
    if (IsValid(SkillLogicData) && SkillLogicData->HasAnyFlags(RF_ClassDefaultObject))
    {
        SkillLogicData = NewObject<USkillLogicBase>(Attacker, SkillLogicData->GetClass());
        if (HeroAttacker)
        {
            if (const auto* SkillSub = USkillProgressionSubsystem::GetForActor(HeroAttacker))
            {
                SkillSub->ApplyCastRunes(*SkillLogicData, SkillID);
            }
        }
    }
    if (!IsValid(SkillLogicData)) return false;
    if (SkillLogicData->bRequireShield && !USkillLogicBase::HasEquippedShield(Attacker)) return false;
    if (!SkillLogicData->CanCastSkill(Attacker)) return false;

    if (HeroAttacker)
    {
        if (HeroRageCost > 0 && !HeroAttacker->ConsumeRage(HeroRageCost))
        {
            return false;
        }
        if (bIsOffensiveSkill && HeroStaminaCost > 0)
        {
            // 记录攻击出手瞬间的体力区域，供本次攻击命中时的伤害倍率结算（只有耗体力的普攻会用到）
            HeroAttacker->CaptureAttackStaminaZoneSnapshot();
        }
        if (HeroStaminaCost > 0 && !HeroAttacker->ConsumeStamina(HeroStaminaCost, !bIsOffensiveSkill))
        {
            return false;
        }
        // 若配置为普攻出手即积累怒气，在此增加 0.2（默认仅在有效命中时于 PostDamageProcess 积累）
        if (!HeroAttacker->bGainRageOnlyOnHit && HeroAttacker->IsNormalAttackSkill(SkillVo))
        {
            HeroAttacker->OnNormalAttackAccumulateRage();
        }
    }

    FSkillChargeState& State = SkillChargeStateMap.FindOrAdd(SkillID);
    State.MaxCharges = FMath::Max(1, SkillVo->MaxCharges);
    State.RechargeDuration = SkillVo->CD * 0.001f;
    const float CurrentTime = GetWorld()->GetTimeSeconds();
    if (State.LastRechargeStartTime <= 0.0f)
    {
        State.LastRechargeStartTime = CurrentTime - State.RechargeDuration;
    }
    const float MaxAccumulatedTime = State.MaxCharges * State.RechargeDuration;
    if (CurrentTime - State.LastRechargeStartTime >= MaxAccumulatedTime)
    {
        State.LastRechargeStartTime = CurrentTime - MaxAccumulatedTime;
    }
    State.LastRechargeStartTime += State.RechargeDuration;

    FEffectContext InitSkillVfxContext{};
    InitSkillVfxContext.Instigator = Attacker;
    InitSkillVfxContext.TargetActor = TryToTarget;
    // TargetType uses the DATA TABLE convention: 0 enemy, 1 self, 2 friendly.
    // Capture once. Explicit AI/Blueprint targets still take precedence.
    if (!TryToTarget && SkillVo->TargetType == 0 && Attacker->TargetingComp)
    {
        InitSkillVfxContext.TargetActor = Cast<ACombatCharacter>(Attacker->TargetingComp->GetActionTarget());
    }
    InitSkillVfxContext.SkillBaseVo = SkillVo;
    InitSkillVfxContext.SkillLogic = SkillLogicData;
    if (HeroAttacker)
    {
        // 新的一次出招：清掉这个技能逻辑实例的“已判定命中被动”记录（普攻会复用同一个实例）
        UEquipmentComponent::NotifyCastStarted(HeroAttacker, SkillLogicData);
    }
    ActiveSkillLogic = SkillLogicData;
    ActiveSkillLogic->Init(Attacker, this, InitSkillVfxContext);
    ActiveSkillLogic->ExecuteOnStart();
    if (HeroAttacker)
    {
        if (const auto* Progress = USkillProgressionSubsystem::GetForActor(HeroAttacker))
        {
            Progress->ApplyCastBuffs(HeroAttacker, SkillLogicData);
        }
        if (SkillLogicData->Bonus(TEXT("TriggerJump")) > 0.f)
        {
            UEquipmentComponent::TriggerPassives(HeroAttacker, EEquipmentTrigger::Jump, nullptr, nullptr, true);
        }
        if (SkillLogicData->AttackSource == ESkillAttackSource::Weapon || HeroAttacker->IsNormalAttackSkill(SkillVo))
        {
            if (!TryScheduleWeaponAttackPassive(HeroAttacker, InitSkillVfxContext.TargetActor))
            {
                UEquipmentComponent::TriggerPassives(HeroAttacker, EEquipmentTrigger::WeaponAttack, InitSkillVfxContext.TargetActor);
            }
        }
    }
    return true;
}
void USkillComponent::StartSkillCooldown(int32 SkillID)
{
	if (!GetWorld() || SkillID <= 0)
	{
		return;
	}
	UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::Get();
	const TArray<FSkillBaseVo*>* SkillRows = Tables ? Tables->SkillBaseMap.Find(SkillID) : nullptr;
	const FSkillBaseVo* SkillVo = (SkillRows && SkillRows->Num() > 0) ? (*SkillRows)[0] : nullptr;
	if (!SkillVo || SkillVo->CD <= 0)
	{
		return;
	}
	FSkillChargeState& State = SkillChargeStateMap.FindOrAdd(SkillID);
	State.MaxCharges = FMath::Max(1, SkillVo->MaxCharges);
	State.RechargeDuration = SkillVo->CD * 0.001f;
	State.LastRechargeStartTime = GetWorld()->GetTimeSeconds();
}

void USkillComponent::ResetSkillCooldown(int32 SkillID)
{
	if (SkillID <= 0)
	{
		return;
	}
	if (FSkillChargeState* State = SkillChargeStateMap.Find(SkillID))
	{
		const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
		const float FullTime = Now - static_cast<float>(FMath::Max(1, State->MaxCharges)) * State->RechargeDuration;
		if (FullTime > 0.0f)
		{
			State->LastRechargeStartTime = FullTime;
		}
		else
		{
			SkillChargeStateMap.Remove(SkillID);
		}
	}
}

bool USkillComponent::IsSkillReady(int32 SkillID) const
{
	// 如果没有记录，默认技能是好的
	if (!SkillChargeStateMap.Contains(SkillID))
	{
		return true;
	}

	const FSkillChargeState& State = SkillChargeStateMap[SkillID];
	float CurrentTime = GetWorld()->GetTimeSeconds();

	// 逻辑：计算从起始点到现在一共攒了多少秒
	float TimePassed = CurrentTime - State.LastRechargeStartTime;

	// 只要攒的时间能够抵扣 1 次 CD，技能就是 Ready 的
	// (TimePassed / State.RechargeDuration) >= 1.0f
	return TimePassed >= State.RechargeDuration;
}

bool USkillComponent::CanCastSkillNow(int32 SkillID) const
{
	ACombatCharacter* Attacker = Cast<ACombatCharacter>(GetOwner());
	UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::Get();
	const TArray<FSkillBaseVo*>* SkillLevels = Tables ? Tables->SkillBaseMap.Find(SkillID) : nullptr;
	if (!IsValid(Attacker) || !SkillLevels || SkillLevels->Num() == 0)
	{
		return false;
	}
	const int32 CurrentWeaponType = SkillComponentInternal::ReadOwnerWeaponType(Attacker, 1);
	const USkillLogicBase* Logic = FindSkillLogicTemplate((*SkillLevels)[0], CurrentWeaponType);
	return IsValid(Logic)
		&& (!Logic->bRequireShield || USkillLogicBase::HasEquippedShield(Attacker))
		&& Logic->CanCastSkill(Attacker);
}

USkillLogicBase* USkillComponent::FindSkillLogicTemplate(const FSkillBaseVo* SkillVo, int32 CurrentWeaponType) const
{
	if (!SkillVo || SkillVo->skillVisualDataID.IsEmpty())
	{
		return nullptr;
	}
	if (SkillVo->skillVisualDataID.Equals(TEXT("weapon")))
	{
		const AHeroCharacter* Hero = Cast<AHeroCharacter>(GetOwner());
		const TObjectPtr<USkillLogicBase>* WeaponLogic = Hero ? Hero->WeaponVisualCollection.Find(CurrentWeaponType) : nullptr;
		return WeaponLogic ? WeaponLogic->Get() : nullptr;
	}
	USkillLogicBase* BaseLogic = LoadSkillLogicCDO(SkillVo);
	if (BaseLogic)
	{
		if (const TSubclassOf<USkillLogicBase>* OverrideClass = BaseLogic->WeaponTypeSkillLogicOverrides.Find(CurrentWeaponType))
		{
			if (*OverrideClass && !(*OverrideClass)->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
			{
				return (*OverrideClass)->GetDefaultObject<USkillLogicBase>();
			}
		}
	}
	return BaseLogic;
}

USkillLogicBase* USkillComponent::LoadSkillLogicCDO(const FSkillBaseVo* SkillVo)
{
	if (!SkillVo || SkillVo->skillVisualDataID.IsEmpty() || SkillVo->skillVisualDataID.Equals(TEXT("weapon")))
	{
		return nullptr;
	}
	const FString FullPackagePath = TEXT("/Game/TableDataExtra/Skills") / SkillVo->skillVisualDataID;
	const FString AssetName = FPaths::GetBaseFilename(FullPackagePath);
	const FString AssetPath = FString::Printf(TEXT("%s.%s_C"), *FullPackagePath, *AssetName);
	UClass* SkillClass = LoadClass<USkillLogicBase>(nullptr, *AssetPath);
	if (!SkillClass || SkillClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
	{
		return nullptr;
	}
	return SkillClass->GetDefaultObject<USkillLogicBase>();
}
// 核心函数定义
float USkillComponent::GetSkillCDDetails(int32 SkillID, int32& OutCharges) const
{
	OutCharges = 0; // 初始化默认值
	if (!GetWorld()) return 0.f;

	const FSkillChargeState* State = SkillChargeStateMap.Find(SkillID);
	if (!State)
	{
		OutCharges = 1; 
		return 0.f;
	}

	float CurrentTime = GetWorld()->GetTimeSeconds();
	float TimePassed = CurrentTime - State->LastRechargeStartTime;

	// 计算可用次数并通过引用“传出”
	OutCharges = FMath::Clamp(FMath::FloorToInt(TimePassed / State->RechargeDuration), 0, State->MaxCharges);

	// 返回剩余时间
	if (OutCharges < State->MaxCharges)
	{
		float CurrentElapsed = FMath::Fmod(TimePassed, State->RechargeDuration);
		return State->RechargeDuration - CurrentElapsed;
	}

	return 0.f;
}

float USkillComponent::GetSkillCooldownFraction(int32 SkillID) const
{
	const FSkillChargeState* State = SkillChargeStateMap.Find(SkillID);
	if (!State || !GetWorld() || State->RechargeDuration <= KINDA_SMALL_NUMBER) return 0.0f;
	int32 Charges = 0;
	const float Remaining = GetSkillCDDetails(SkillID, Charges);
	if (Charges > 0) return 0.0f;
	return FMath::Clamp(Remaining / State->RechargeDuration, 0.0f, 1.0f);
}
