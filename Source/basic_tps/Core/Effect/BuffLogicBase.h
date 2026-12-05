#pragma once
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "BuffEffect_Base.h"
#include "GameFramework/Actor.h"
#include "basic_tps/Core/Data/CombatTypes.h"

#include "FVfxSpawnConfig.h"
#include "Algo/Replace.h"
#include "basic_tps/Core/Character/BuffComponent.h"

#include "BuffLogicBase.generated.h"


 
struct FEffectContext;
 
UCLASS(Blueprintable, Abstract, EditInlineNew, DefaultToInstanced)
class UBuffLogicBase : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<ACombatCharacter> Owner;
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UBuffComponent> OwnerBuff;
	
	
	 
	UPROPERTY(EditAnywhere)
	int32  group;//分组，同组替换
 
	/** 勾选后每 1.5 秒调用一次 OnIntervalTick（间隔全局统一，见 UBuffComponent::IntervalTickSeconds） */
	UPROPERTY(EditAnywhere, meta = (DisplayName = "周期作用（每 1.5 秒）"))
	bool bIntervalTick = false;
	 
	 
	UPROPERTY(EditAnywhere)
	TSubclassOf<ABuffEffect_Base>  buffEffectRes;//buff 效果

	UFUNCTION(BlueprintCallable)
	void InitBaseData(ACombatCharacter* InEffectRole,ACombatCharacter* InFromRole,float InDuration,int InValue)
	{
		this->EffectRole = InEffectRole;
		this->FromRole = InFromRole;
	 
		this->Duration = InDuration;
		this->Value = InValue;
		 
		 
	}
	
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<AActor> View;

	UPROPERTY(BlueprintReadWrite)
	TObjectPtr<ACombatCharacter> EffectRole;

	UPROPERTY(BlueprintReadWrite)
	TObjectPtr<ACombatCharacter> FromRole;

	 
	const FSkillBaseVo* FromSkill;

 

	UPROPERTY(BlueprintReadOnly)
	float DieTime;

	UPROPERTY(BlueprintReadOnly)
	float NextEffectTime;

	UPROPERTY(BlueprintReadWrite)
	float Duration; // 建议用 float，UE 时间轴全是 float

	UPROPERTY(BlueprintReadWrite)
	int32 Value;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EBuffAddMode BuffAddMode= EBuffAddMode::Replace;

	/** 该 Buff 激活期间同步到角色 ActionTags 的独立状态标签（如 State.Status.Mark / Vulnerable / Stun / Bleed） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Status", meta = (DisplayName = "附加状态标签"))
	FGameplayTagContainer GrantedStatusTags;

	/** 勾选后不在英雄属性面板的 Buff 栏显示（用于内部冷却或动作过程控制等辅助 Buff） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI", meta = (DisplayName = "隐藏于属性面板"))
	bool bHiddenInStats = false;
	
	// 功能函数
	int32 UseAmount(int32 Amount)
	{
		Value -= Amount;
		return Value;
	}

	// 辅助逻辑
	bool IsExpired(float CurrentTime) const 
	{ 
		return CurrentTime > DieTime; 
	}
	
	//给蓝图子类扩展
	
	UFUNCTION(BlueprintImplementableEvent ,meta=(ToolTip="每 1.5 秒执行一次效果（需勾选“周期作用”）。这里造成的伤害自动不播受击动作"))
	void OnIntervalTick();
	UFUNCTION(BlueprintImplementableEvent ,meta=(ToolTip="受到伤害时执行"))
	void OnTakeDamage();
	UFUNCTION(BlueprintNativeEvent ,meta=(ToolTip="对角色属性的修改"))
	void ApplyAttributesModify();
	
	UFUNCTION(BlueprintImplementableEvent ,meta=(ToolTip="特殊同组合并buff处理"))
	void CustomMergeBuff(UBuffLogicBase* NewBuff);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Damage")
	bool bModifyDamageProcess = false;

	// Each hook returns the next result in the pipeline; the default is a no-op.
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Damage")
	FCombatResult PreDamageProcess(const FCombatResult& InResult);
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Damage")
	FCombatResult AdjustFinalDamage(const FCombatResult& InResult);
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Damage")
	FCombatResult PostDamageProcess(const FCombatResult& InResult);
	
};

inline void UBuffLogicBase::ApplyAttributesModify_Implementation()
{
}

inline FCombatResult UBuffLogicBase::PreDamageProcess_Implementation(const FCombatResult& InResult)
{
	return InResult;
}

inline FCombatResult UBuffLogicBase::AdjustFinalDamage_Implementation(const FCombatResult& InResult)
{
	return InResult;
}

inline FCombatResult UBuffLogicBase::PostDamageProcess_Implementation(const FCombatResult& InResult)
{
	return InResult;
}
