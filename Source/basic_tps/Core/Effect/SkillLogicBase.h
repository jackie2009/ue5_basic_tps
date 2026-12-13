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
	
 

	/** 施放该技能是否必须持有盾牌（英雄副手槽 SubHand 装备盾牌） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cast", meta = (DisplayName = "需要持有盾牌"))
	bool bRequireShield = false;

	/** 检查目标角色当前是否持有盾牌（英雄检查副手槽 SubHand；非英雄角色默认返回 true） */
	UFUNCTION(BlueprintPure, Category = "Cast")
	static bool HasEquippedShield(const ACombatCharacter* InOwner);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Cast",
		meta = (ToolTip = "施放条件检查（在扣除资源/进入冷却前及 HUD 可用状态刷新时调用），默认检查需要持有盾牌等通用条件。"))
	bool CanCastSkill(ACombatCharacter* InOwner) const;

	/** 本次施放时所在槽位的精通等级（0 = 未精通，英雄技能由 UseSkill 写入） */
	UPROPERTY(BlueprintReadOnly, Category = "Mastery")
	int32 MasteryLevel = 0;

	/** 精通带来的直接伤害倍率（只乘这个技能的直接命中，附加伤害不乘） */
	UPROPERTY(BlueprintReadOnly, Category = "Mastery")
	float MasteryDamageMultiplier = 1.0f;

	/**
	 * 槽位精通每级给本技能变量加多少（变量名 → 每级增量），只用于伤害以外的效果，例如护盾吸收量、战旗持续时间。
	 * 伤害和冷却由精通统一加，不要在这里填伤害。施放时按精通等级倍加到这次的技能实例上；只支持整数 / 浮点变量。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mastery", meta = (DisplayName = "精通每级效果加成"))
	TMap<FName, float> MasteryBonus;

	void ApplyMastery(int32 InMasteryLevel, float InDamageMultiplier);

	/** 把一组 变量名 → 增量 加到这次的技能实例上（战纹加成用；布尔变量填非 0 = 打开） */
	void ApplyVariableBonus(const TMap<FName, float>& Values, const TCHAR* Source);

	// 战纹效果：默认全关，一般只靠战纹的变量加成打开；由 C++ 伤害流程统一处理，只对直接命中生效（附加伤害不触发）

	/** 背击命中时伤害再乘 (1 + X%)（在背击 ×1.6 之后） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "背击额外伤害%"))
	int32 BackstabBonusPercent = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "背击必定暴击"))
	bool bBackstabCrit = false;

	/** 背击命中时打断怪物当前出招（没有受击动作的怪物也会被打断） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "背击打断出招"))
	bool bBackstabInterrupt = false;

	/** “技能范围命中”通知（跳斩落地等）的半径加成 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "范围命中半径加成%"))
	int32 AreaRadiusPercent = 0;

	/** 命中后减速（Project Settings > Skill System 的减速 Buff），0 = 不减速 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "命中减速秒数"))
	float HitSlowSeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "命中减速%"))
	int32 HitSlowPercent = 30;

	/** 这次施放第一次命中时，向前方放出冲击波：对前方其他敌人造成这一下伤害的 X%（附加伤害，不打断） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "冲击波伤害%"))
	int32 ShockwavePercent = 0;

	/** 这次施放第一个命中的目标眩晕 X 秒；同一目标 6 秒内不重复晕；Boss 改为打断出招 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "首个目标眩晕秒数"))
	float StunSeconds = 0.0f;

	/** 眩晕这次施放命中的所有目标（不只第一个；同一目标 6 秒内不重复晕，Boss 改为打断出招） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "眩晕所有命中目标"))
	bool bStunAllHits = false;

	/** 命中后英雄自己移速 +X%（持续“命中加速秒数”，战纹「追猎」） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "命中加速%"))
	int32 HitSelfSpeedPercent = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "命中加速秒数"))
	float HitSelfSpeedSeconds = 2.0f;

	/** 命中正在出招或刚出完招的怪物时，伤害再乘 (1 + X%)，不要求背击（战纹「乘隙」「破招重击」） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "出招破绽伤害%"))
	int32 OpeningBonusPercent = 0;

	/** 命中正在出招的怪物时打断它的出招（战纹「破招重击」） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "打断出招中的敌人"))
	bool bInterruptOpening = false;

	/** 这次施放第一个命中的目标伤害再乘 (1 + X%)（战纹「破军」） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "首个目标额外伤害%"))
	int32 FirstHitBonusPercent = 0;

	/** 这个技能击杀敌人时返还多少怒气（战纹「怒涌」） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RuneEffect", meta = (DisplayName = "击杀返还怒气"))
	float KillRageRefund = 0.0f;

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

	/**
	 * 技能自带破甲 %（0～100）。和角色属性 44“破甲%”不是相加，而是两次 (1 − x) 相乘：
	 * 对方护甲、格挡减伤只按 (1 − 角色破甲) × (1 − 技能破甲) 生效。例：角色 60%、技能 40% → 只剩 24%。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (DisplayName = "技能破甲%", ClampMin = "0", ClampMax = "100"))
	int32 ArmorPenetrationPercent = 0;

	/** 不可被英雄的盾牌被动格挡（Boss 冲击波这类要靠跳跃 / 走位躲开的大招） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage", meta = (DisplayName = "不可格挡"))
	bool bUnblockable = false;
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

private:
	/** 给本技能实例的数值变量加 Add（int / float / double；bool 在 Add ≠ 0 时打开） */
	void AddToVariable(FName VarName, double Add, const TCHAR* Source);
	void ApplyRunePostHit(FCombatResult& Result);

	/** 这次施放是否已经命中过（冲击波、眩晕只对第一次命中） */
	bool bRuneFirstHitDone = false;
	

	
 
};