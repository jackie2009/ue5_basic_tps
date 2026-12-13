#include "SkillLogicBase.h"

#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "BuffLogicBase.h"
#include "BuffLogic_RuneHaste.h"
#include "MagicEffect.h"
#include "basic_tps/Core/Character/BuffComponent.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Character/MonsterCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/ItemSystem/Equipment/EquipmentComponent.h"
#include "basic_tps/Core/SkillSystem/Notifies/SkillAreaHit.h"
#include "basic_tps/Core/SkillSystem/SkillSystemSettings.h"
#include "basic_tps/Core/Utils/CombatCalculator.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"

namespace SkillRuneEffect
{
	constexpr float StunRepeatCooldown = 6.0f;   // 同一目标多久内不重复眩晕
	constexpr float ShockwaveForward = 300.0f;   // 冲击波圆心在攻击者前方多远
	constexpr float ShockwaveRadius = 300.0f;

	/** 各目标上次被战纹眩晕的时间（只在当局内有意义，弱引用，目标死了自动失效） */
	static TMap<TWeakObjectPtr<const AActor>, double> LastStunTime;

	static void AddTimedBuff(const TSoftClassPtr<UBuffLogicBase>& BuffClassPtr, ACombatCharacter* Victim, ACombatCharacter* From, float Seconds, int32 Value)
	{
		UClass* BuffClass = BuffClassPtr.LoadSynchronous();
		if (!BuffClass || !IsValid(Victim) || !Victim->IsAlive() || !Victim->BuffComp || Seconds <= 0.0f)
		{
			return;
		}
		UBuffLogicBase* Buff = NewObject<UBuffLogicBase>(Victim, BuffClass);
		Buff->InitBaseData(Victim, From, Seconds, Value);
		Victim->BuffComp->AddBuff(Buff);
	}
}

void USkillLogicBase::SetSkillBaseHarm(int32 attackPoint)
{
	CombatResult.SkillBaseHarm=attackPoint;
}

void USkillLogicBase::SetSkillDamagePercent(int32 Percent)
{
	CombatResult.Calc.SkillMultiplier = FMath::Max(0, Percent) / 100.0f;
}

void USkillLogicBase::Init(ACombatCharacter* InOwner, USkillComponent* InSkillComp,FEffectContext InInitEffectContext)
{
	Owner=InOwner;
	SkillComp=InSkillComp;
	InitEffectContext=InInitEffectContext;
	MagicEffectEmitterInstance=nullptr;
	if (MagicEffectEmitterClass!=nullptr)
	{
		MagicEffectEmitterInstance= AMagicEffect::SpawnMagicEffect(Owner,MagicEffectEmitterClass,InitEffectContext);
	}
	
	UAnimMontage* Montage = SelectSkillMontage();
	if (!Montage)
	{
		return;
	}

	USkeletalMeshComponent* Mesh = Owner->GetMesh();
	if (UAnimInstance* AnimInst = Mesh ? Mesh->GetAnimInstance() : nullptr)
	{
		AnimInst->Montage_Play(Montage, 1.0f, EMontagePlayReturnType::MontageLength, 0.0f, true);
	}
}

UAnimMontage* USkillLogicBase::SelectSkillMontage_Implementation()
{
	return SkillMontage.Get();
}

bool USkillLogicBase::HasEquippedShield(const ACombatCharacter* InOwner)
{
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(InOwner);
	if (!Hero)
	{
		return true;
	}
	const AController* Controller = Hero->GetController();
	const UEquipmentComponent* Equipment = Controller ? Controller->FindComponentByClass<UEquipmentComponent>() : nullptr;
	return Equipment && Equipment->GetItem(EEquipSlot::SubHand).IsValid();
}

bool USkillLogicBase::CanCastSkill_Implementation(ACombatCharacter* InOwner) const
{
	if (bRequireShield && !HasEquippedShield(InOwner))
	{
		return false;
	}
	return true;
}

void USkillLogicBase::AddToVariable(FName VarName, double Add, const TCHAR* Source)
{
	FProperty* Prop = GetClass()->FindPropertyByName(VarName);
	void* Ptr = Prop ? Prop->ContainerPtrToValuePtr<void>(this) : nullptr;
	if (const FIntProperty* IntProp = CastField<FIntProperty>(Prop))
	{
		IntProp->SetPropertyValue(Ptr, IntProp->GetPropertyValue(Ptr) + FMath::RoundToInt(Add));
	}
	else if (const FFloatProperty* FloatProp = CastField<FFloatProperty>(Prop))
	{
		FloatProp->SetPropertyValue(Ptr, FloatProp->GetPropertyValue(Ptr) + static_cast<float>(Add));
	}
	else if (const FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Prop))
	{
		DoubleProp->SetPropertyValue(Ptr, DoubleProp->GetPropertyValue(Ptr) + Add);
	}
	else if (const FBoolProperty* BoolProp = CastField<FBoolProperty>(Prop))
	{
		if (Add != 0.0)
		{
			BoolProp->SetPropertyValue(Ptr, true);
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("%s 的%s：找不到变量 %s"), *GetClass()->GetName(), Source, *VarName.ToString());
	}
}

void USkillLogicBase::ApplyMastery(int32 InMasteryLevel, float InDamageMultiplier)
{
	MasteryLevel = FMath::Max(0, InMasteryLevel);
	MasteryDamageMultiplier = FMath::Max(0.0f, InDamageMultiplier);
	if (MasteryLevel <= 0)
	{
		return;
	}
	for (const TPair<FName, float>& Bonus : MasteryBonus)
	{
		AddToVariable(Bonus.Key, static_cast<double>(Bonus.Value) * MasteryLevel, TEXT("精通每级效果加成"));
	}
}

void USkillLogicBase::ApplyVariableBonus(const TMap<FName, float>& Values, const TCHAR* Source)
{
	for (const TPair<FName, float>& Pair : Values)
	{
		AddToVariable(Pair.Key, Pair.Value, Source);
	}
}

void USkillLogicBase::ApplyRunePostHit(FCombatResult& Result)
{
	using namespace SkillRuneEffect;
	ACombatCharacter* Attacker = Result.Attacker;
	ACombatCharacter* Victim = Result.Victim;
	if (Result.Calc.bIsExtraDamage || !IsValid(Attacker) || !IsValid(Victim))
	{
		return;
	}
	const bool bFirstHit = !bRuneFirstHitDone;
	bRuneFirstHitDone = true;
	const USkillSystemSettings* Settings = GetDefault<USkillSystemSettings>();
	AMonsterCharacter* Monster = Cast<AMonsterCharacter>(Victim);

	if (bBackstabInterrupt && Result.Calc.bBackstab && Monster)
	{
		Monster->InterruptAttack();
	}

	// 战纹「破招重击」：打断正在出招的怪物
	if (bInterruptOpening && Monster && Monster->IsAlive() && Monster->IsInAttackOpening())
	{
		Monster->InterruptAttack();
	}

	// 战纹「追猎」：命中后自己加速（每次命中刷新时间）
	if (HitSelfSpeedPercent > 0 && HitSelfSpeedSeconds > 0.0f && Cast<AHeroCharacter>(Attacker) && Attacker->BuffComp)
	{
		UBuffLogicBase* Haste = NewObject<UBuffLogic_RuneHaste>(Attacker);
		Haste->InitBaseData(Attacker, Attacker, HitSelfSpeedSeconds, HitSelfSpeedPercent);
		Attacker->BuffComp->AddBuff(Haste);
	}

	// 战纹「怒涌」：这一下打死了敌人，返还怒气
	if (KillRageRefund > 0.0f && !Victim->IsAlive())
	{
		if (AHeroCharacter* HeroAttacker = Cast<AHeroCharacter>(Attacker))
		{
			HeroAttacker->AddRage(KillRageRefund);
		}
	}

	if (HitSlowSeconds > 0.0f && Settings)
	{
		AddTimedBuff(Settings->SlowBuffClass, Victim, Attacker, HitSlowSeconds, FMath::Clamp(HitSlowPercent, 0, 90));
	}

	if ((bFirstHit || bStunAllHits) && StunSeconds > 0.0f && Monster && Monster->IsAlive())
	{
		const bool bBoss = Monster->CharacterDataComp && Monster->CharacterDataComp->bIsBoss;
		const UWorld* World = Monster->GetWorld();
		const double Now = World ? World->GetTimeSeconds() : 0.0;
		const double* Last = LastStunTime.Find(Monster);
		if (bBoss)
		{
			Monster->InterruptAttack();
		}
		else if (!Last || Now - *Last >= StunRepeatCooldown || Now < *Last)
		{
			LastStunTime.Add(Monster, Now);
			Monster->InterruptAttack();
			if (Settings)
			{
				AddTimedBuff(Settings->StunBuffClass, Monster, Attacker, StunSeconds, 0);
			}
		}
	}

	if (bFirstHit && ShockwavePercent > 0 && Result.FinalDamage > 0)
	{
		UWorld* World = Attacker->GetWorld();
		const float WaveDamage = Result.FinalDamage * ShockwavePercent / 100.0f;
		const FVector Center = Attacker->GetActorLocation() + Attacker->GetActorForwardVector() * ShockwaveForward;
		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(SkillShockwave), false, Attacker);
		if (World)
		{
			// 返回值只表示有没有“阻挡”结果，不能拿来判断有没有重叠
			World->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
				FCollisionShape::MakeSphere(ShockwaveRadius), Params);
			TSet<ACombatCharacter*> Hit;
			for (const FOverlapResult& O : Overlaps)
			{
				ACombatCharacter* Other = Cast<ACombatCharacter>(O.GetActor());
				if (IsValid(Other) && Other != Victim && Other->IsAlive() && SkillAreaHit::IsHostile(Attacker, Other) && !Hit.Contains(Other))
				{
					Hit.Add(Other);
					UCombatCalculator::ApplyExtraDamage(Attacker, Other, -1, WaveDamage);
				}
			}
		}
	}
}

 
void USkillLogicBase::PreDamageProcess_Ref(FCombatResult& InOutResult)
{
	// 这种赋值操作在 C++ 层面是内存拷贝（Memcpy）
	this->CombatResult = InOutResult;
	this->PreDamageProcess();
	InOutResult = this->CombatResult;

	// 战纹：背击必定暴击（背击倍率在后面的 AdjustFinalDamage 里乘）
	if (bBackstabCrit && !InOutResult.Calc.bIsExtraDamage && Cast<AHeroCharacter>(InOutResult.Attacker))
	{
		if (const AMonsterCharacter* Monster = Cast<AMonsterCharacter>(InOutResult.Victim))
		{
			if (Monster->IsAttackFromBehind(InOutResult.Attacker))
			{
				InOutResult.bIsCritical = true;
			}
		}
	}
}

void USkillLogicBase::AdjustFinalDamage_Ref(FCombatResult& InOutResult)
{
	// 这种赋值操作在 C++ 层面是内存拷贝（Memcpy）
	this->CombatResult = InOutResult;
	this->AdjustFinalDamage();
	InOutResult = this->CombatResult;

	// 槽位精通：直接命中伤害加成
	if (MasteryDamageMultiplier > 1.0f && !InOutResult.Calc.bIsExtraDamage && InOutResult.FinalDamage > 0)
	{
		InOutResult.Calc.DamageValue *= MasteryDamageMultiplier;
		InOutResult.FinalDamage = FMath::Max(1, FMath::RoundToInt32(InOutResult.FinalDamage * MasteryDamageMultiplier));
	}

	// 战纹「乘隙」「破招重击」：命中正在出招或刚出完招的怪物（不要求背击）
	if (OpeningBonusPercent > 0 && !InOutResult.Calc.bIsExtraDamage && InOutResult.FinalDamage > 0)
	{
		const AMonsterCharacter* OpeningMonster = Cast<AMonsterCharacter>(InOutResult.Victim);
		if (OpeningMonster && OpeningMonster->IsInAttackOpening())
		{
			const float OpeningMult = 1.0f + OpeningBonusPercent / 100.0f;
			InOutResult.Calc.DamageValue *= OpeningMult;
			InOutResult.FinalDamage = FMath::Max(1, FMath::RoundToInt32(InOutResult.FinalDamage * OpeningMult));
		}
	}

	// 战纹「破军」：这次施放第一个命中的目标（首次命中标记在命中后处理里才置上）
	if (FirstHitBonusPercent > 0 && !bRuneFirstHitDone && !InOutResult.Calc.bIsExtraDamage && InOutResult.FinalDamage > 0)
	{
		const float FirstMult = 1.0f + FirstHitBonusPercent / 100.0f;
		InOutResult.Calc.DamageValue *= FirstMult;
		InOutResult.FinalDamage = FMath::Max(1, FMath::RoundToInt32(InOutResult.FinalDamage * FirstMult));
	}

	// 战纹：背击额外伤害
	if (BackstabBonusPercent > 0 && InOutResult.Calc.bBackstab && InOutResult.FinalDamage > 0)
	{
		const float Mult = 1.0f + BackstabBonusPercent / 100.0f;
		InOutResult.Calc.DamageValue *= Mult;
		InOutResult.FinalDamage = FMath::Max(1, FMath::RoundToInt32(InOutResult.FinalDamage * Mult));
	}
}

void USkillLogicBase::PostDamageProcess_Ref(FCombatResult& InOutResult)
{
	// 这种赋值操作在 C++ 层面是内存拷贝（Memcpy）
	this->CombatResult = InOutResult;
	this->PostDamageProcess();
	InOutResult = this->CombatResult;
	ApplyRunePostHit(InOutResult);
}


 