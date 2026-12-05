#include "SkillLogicBase.h"

#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "BuffLogicBase.h"
#include "MagicEffect.h"
#include "basic_tps/Core/Character/BuffComponent.h"
#include "basic_tps/Core/Character/SkillComponent.h"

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

bool USkillLogicBase::CanCastSkill_Implementation(ACombatCharacter* InOwner) const
{
	return true;
}

void USkillLogicBase::ApplySkillLevel(int32 InSkillLevel)
{
	SkillLevel = FMath::Max(1, InSkillLevel);
	const int32 Steps = SkillLevel - 1;
	if (Steps <= 0)
	{
		return;
	}
	for (const TPair<FName, float>& Bonus : LevelBonus)
	{
		FProperty* Prop = GetClass()->FindPropertyByName(Bonus.Key);
		void* Ptr = Prop ? Prop->ContainerPtrToValuePtr<void>(this) : nullptr;
		const double Add = static_cast<double>(Bonus.Value) * Steps;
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
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("%s 的每级加成：找不到数值变量 %s"), *GetClass()->GetName(), *Bonus.Key.ToString());
		}
	}
}

 
void USkillLogicBase::PreDamageProcess_Ref(FCombatResult& InOutResult)
{
	// 这种赋值操作在 C++ 层面是内存拷贝（Memcpy）
	this->CombatResult = InOutResult;
	this->PreDamageProcess();
	InOutResult = this->CombatResult;
}

void USkillLogicBase::AdjustFinalDamage_Ref(FCombatResult& InOutResult)
{
	// 这种赋值操作在 C++ 层面是内存拷贝（Memcpy）
	this->CombatResult = InOutResult;
	this->AdjustFinalDamage();
	InOutResult = this->CombatResult;
}

void USkillLogicBase::PostDamageProcess_Ref(FCombatResult& InOutResult)
{
	// 这种赋值操作在 C++ 层面是内存拷贝（Memcpy）
	this->CombatResult = InOutResult;
	this->PostDamageProcess();
	InOutResult = this->CombatResult;
}


 