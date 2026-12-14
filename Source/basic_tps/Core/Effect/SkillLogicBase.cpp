#include "SkillLogicBase.h"

#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "MagicEffect.h"
#include "SkillModifier.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/ItemSystem/Equipment/EquipmentComponent.h"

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
	for (USkillModifier* Modifier : Modifiers)
	{
		Modifier->OnCast();
	}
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

static void AddToVariable(UObject& Target, FName VarName, double Add, const TCHAR* Source)
{
	FProperty* Prop = Target.GetClass()->FindPropertyByName(VarName);
	void* Ptr = Prop ? Prop->ContainerPtrToValuePtr<void>(&Target) : nullptr;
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
		UE_LOG(LogTemp, Warning, TEXT("%s 的%s：找不到变量 %s"), *Target.GetClass()->GetName(), Source, *VarName.ToString());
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
		AddToVariable(*this, Bonus.Key, static_cast<double>(Bonus.Value) * MasteryLevel, TEXT("精通每级效果加成"));
	}
}

void USkillLogicBase::ApplyVariableBonus(const TMap<FName, float>& Values, TSubclassOf<USkillModifier> ModifierClass)
{
	UObject* Target = this;
	if (ModifierClass)
	{
		USkillModifier* Modifier = NewObject<USkillModifier>(this, ModifierClass);
		Modifier->Skill = this;
		Modifiers.Add(Modifier);
		Target = Modifier;
	}
	for (const TPair<FName, float>& Pair : Values)
	{
		AddToVariable(*Target, Pair.Key, Pair.Value, TEXT("施放加成"));
	}
}

void USkillLogicBase::PreDamageProcess_Ref(FCombatResult& InOutResult)
{
	CombatResult = InOutResult;
	PreDamageProcess();
	if (!CombatResult.Calc.bIsExtraDamage)
	{
		for (USkillModifier* Modifier : Modifiers)
		{
			Modifier->BeforeDamage(CombatResult);
		}
	}
	InOutResult = CombatResult;
}

void USkillLogicBase::AdjustFinalDamage_Ref(FCombatResult& InOutResult)
{
	CombatResult = InOutResult;
	AdjustFinalDamage();
	InOutResult = CombatResult;
	if (InOutResult.Calc.bIsExtraDamage || InOutResult.FinalDamage <= 0)
	{
		return;
	}

	const auto ApplyMultiplier = [&InOutResult](float Multiplier)
	{
		InOutResult.Calc.DamageValue *= Multiplier;
		InOutResult.FinalDamage = Multiplier > 0.0f
			? FMath::Max(1, FMath::RoundToInt32(InOutResult.FinalDamage * Multiplier)) : 0;
	};
	if (MasteryDamageMultiplier > 1.0f)
	{
		ApplyMultiplier(MasteryDamageMultiplier);
	}

	float BonusPercent = 0.0f;
	float IndependentMultiplier = 1.0f;
	for (USkillModifier* Modifier : Modifiers)
	{
		const float Percent = Modifier->DamageBonusPercent(InOutResult);
		if (Modifier->bMultiplicative)
		{
			IndependentMultiplier *= FMath::Max(0.0f, 1.0f + Percent / 100.0f);
		}
		else
		{
			BonusPercent += Percent;
		}
	}
	if (BonusPercent != 0.0f)
	{
		ApplyMultiplier(FMath::Max(0.0f, 1.0f + BonusPercent / 100.0f));
	}
	if (IndependentMultiplier != 1.0f && InOutResult.FinalDamage > 0)
	{
		ApplyMultiplier(IndependentMultiplier);
	}
}

void USkillLogicBase::PostDamageProcess_Ref(FCombatResult& InOutResult, bool bKilled)
{
	CombatResult = InOutResult;
	PostDamageProcess();
	InOutResult = CombatResult;
	if (!InOutResult.Calc.bIsExtraDamage && !InOutResult.bIsMiss && IsValid(InOutResult.Attacker) && IsValid(InOutResult.Victim))
	{
		for (USkillModifier* Modifier : Modifiers)
		{
			Modifier->AfterHit(InOutResult, bKilled);
		}
	}
}
