#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "basic_tps/Core/Data/CombatTypes.h"

#include "FVfxSpawnConfig.h"
 
#include "SkillLogicBase.generated.h"


class UAnimMontage;
class UBuffLogicBase;
struct FEffectContext;
 
UCLASS(Blueprintable, Abstract, EditInlineNew, DefaultToInstanced)
class USkillLogicBase : public UObject
{
	GENERATED_BODY()
protected:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Visual",
		meta = (BlueprintProtected, ToolTip = "技能启动时选择一次蒙太奇，默认返回 SkillMontage。返回空值则跳过播放。"))
	UAnimMontage* SelectSkillMontage();

	UFUNCTION(BlueprintImplementableEvent ,meta=(ToolTip="伤害公式计算前修正参数 比如 忽视目标防御"))
	void PreDamageProcess();
	UFUNCTION(BlueprintImplementableEvent ,meta=(ToolTip="伤害公式计算后修正结果 伤害抵扣"))
	void AdjustFinalDamage();
	UFUNCTION(BlueprintImplementableEvent ,meta=(ToolTip="扣除目标血量后做处理 比如吸血"))
	void PostDamageProcess();
public:
	UPROPERTY(BlueprintReadOnly)
	FCombatResult    CombatResult;
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<ACombatCharacter> Owner;
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<USkillComponent> SkillComp;
	UPROPERTY(BlueprintReadOnly)
	FEffectContext   InitEffectContext;

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<AMagicEffect> 	MagicEffectEmitterInstance;
	
 

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Cast",
		meta = (ToolTip = "施放条件检查（在扣除资源/进入冷却前及 HUD 可用状态刷新时调用），默认返回 true。"))
	bool CanCastSkill(ACombatCharacter* InOwner) const;

	/** 本次施放的技能等级（1 起，UseSkill 按已学等级写入） */
	UPROPERTY(BlueprintReadOnly, Category = "Level")
	int32 SkillLevel = 1;

	/**
	 * 每升一级给本技能变量加多少（变量名 → 每级增量），例如 DamagePercent → 40、BannerDuration → 2。
	 * 施放时按 (等级 - 1) 倍加到这次的技能实例上；只支持整数 / 浮点变量。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Level", meta = (DisplayName = "每级加成"))
	TMap<FName, float> LevelBonus;

	void ApplySkillLevel(int32 InSkillLevel);

	UFUNCTION(BlueprintImplementableEvent ,meta=(ToolTip="技能被创建出来时 这时还没碰撞到目标"))
	void ExecuteOnStart();
	
	
	UFUNCTION(BlueprintImplementableEvent ,meta=(ToolTip="开始处理每个目标对象"))
 
	void ExecuteOnDealSigleTarget(const  FEffectContext& EffectContext);
	
	
	void PreDamageProcess_Ref( FCombatResult& InOutResult);
	void AdjustFinalDamage_Ref( FCombatResult& InOutResult);
	void PostDamageProcess_Ref( FCombatResult& InOutResult);
	//以下函数 不能在 start里调用 这时候还没 CombatResult
	/** 这次对当前目标的技能固定伤害（覆盖类默认值“技能固定伤害”），在 ExecuteOnDealSigleTarget 里调用 */
	UFUNCTION(BlueprintCallable, meta = (DisplayName = "设置技能固定伤害"))
	void SetSkillBaseHarm(int32 attackPoint);

	/** 这次对当前目标的技能倍率 %（覆盖类默认值“技能倍率%”），在 ExecuteOnDealSigleTarget 里调用 */
	UFUNCTION(BlueprintCallable, meta = (DisplayName = "设置技能倍率"))
	void SetSkillDamagePercent(int32 Percent);

	/**
	 * 技能伤害设置（原来在技能表 Power 列，已删除）：
	 * 物理技能 =（武器伤害 + 攻击力 + 固定伤害）× 倍率；元素技能 =（本元素装备附加 + 固定伤害）× 倍率。
	 * 需要按目标、按条件变化时，在 ExecuteOnDealSigleTarget 里用“设置技能倍率 / 设置技能固定伤害”覆盖。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage", meta = (DisplayName = "技能倍率%", ClampMin = "0"))
	int32 DamagePercent = 100;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage", meta = (DisplayName = "技能固定伤害", ClampMin = "0"))
	int32 BaseHarm = 0;

	/** 元素状态判定结果（在 PostDamageProcess 里读）：触发了返回 true，并给出持续时间与 Buff 的值 */
	UFUNCTION(BlueprintPure, meta = (DisplayName = "元素状态判定"))
	bool GetElementProc(EElementProc Type, float& Duration, float& Value) const { return CombatResult.GetElementProc(Type, Duration, Value); }

	/**
	 * 伤害计算时是否带上攻击方装备的附加火焰 / 冰霜 / 闪电伤害。
	 * 用武器打的技能保持勾选；盾击、盾牌冲锋这类不是用武器打的技能取消勾选。
	 * 元素技能（EffectType 2～4）取消勾选时，只算技能自带的元素伤害。元素伤害% 不受影响。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage", meta = (DisplayName = "计算装备元素伤害"))
	bool bUseGearElements = true;
	void Init(ACombatCharacter* InOwner, USkillComponent* InSkillComp,FEffectContext InInitEffectContext);
 

	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	TObjectPtr<UAnimMontage> SkillMontage;
	
 
 

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual",meta=(ToolTip="特效发射器类型"))
	TSubclassOf<AMagicEffect> MagicEffectEmitterClass;
	 
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual",meta=(ToolTip="发射器需要的特效类型"))
	TArray<TSubclassOf<AMagicEffect>> MagicEffectClassList;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement", meta = (ClampMin = "0", DisplayName = "跳跃距离"))
	float LeapDistance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement", meta = (DisplayName = "跳跃方向（零向量则用角色朝向）"))
	FVector LeapDirection = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement", meta = (ClampMin = "0", ClampMax = "85", DisplayName = "弹射角度（度，0则用通知默认）"))
	float LeapLaunchAngle = 0.0f;
	

	
 
};