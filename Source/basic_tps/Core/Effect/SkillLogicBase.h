#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "basic_tps/Core/Data/CombatTypes.h"

#include "FVfxSpawnConfig.h"
 
#include "basic_tps/Core/SkillSystem/SkillSystemTypes.h"
#include "SkillLogicBase.generated.h"


class UAnimMontage;
class USkillModifier;

UENUM(BlueprintType)
enum class ESkillAttackSource : uint8
{
	None UMETA(DisplayName = "非武器出招"),
	Weapon UMETA(DisplayName = "主手挥砍")
};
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
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast")
	TArray<ESkillMechanic> SkillTags;

	// 只属于本次施放。技能符文仍用 ApplyVariableBonus 写入技能或独立 Modifier。
	TMap<FName, float> CastBonuses;
	float Bonus(FName Key) const { return CastBonuses.FindRef(Key); }
	bool bEquipmentCast = false;
	void ApplyCastParameters();
	float HitScale(ACombatCharacter* Victim, bool bCenter, bool bDirect = true);
	bool bFirstImpact = true;
	bool bOpeningRageGranted = false;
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

	/** 按当前武器类型（E_EquipType 数值）替换为对应技能逻辑蓝图类 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast", meta = (DisplayName = "按武器类型替换技能逻辑"))
	TMap<int32, TSubclassOf<USkillLogicBase>> WeaponTypeSkillLogicOverrides;

	/** 大于 0 时覆盖本次施法的体力消耗（用于区分单手/双手武器普攻耗体等） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast", meta = (DisplayName = "体力消耗覆写", ClampMin = "0"))
	int32 StaminaCostOverride = 0;

	/** 为真时跳过该技能专属符文加成（仍保留按标签生效的首饰通用战纹） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast", meta = (DisplayName = "忽略技能专属符文"))
	bool bIgnoreSkillRunes = false;

	/** 出招成功时使用。命中事件由伤害流程另行处理。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cast", meta = (DisplayName = "攻击来源"))
	ESkillAttackSource AttackSource = ESkillAttackSource::None;

	/** 检查目标角色当前是否持有盾牌（英雄检查副手槽 SubHand；非英雄角色默认返回 true） */
	UFUNCTION(BlueprintPure, Category = "Cast")
	static bool HasEquippedShield(const ACombatCharacter* InOwner);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Cast",
		meta = (ToolTip = "施放条件检查（在扣除资源/进入冷却前及 HUD 可用状态刷新时调用），默认检查需要持有盾牌等通用条件。"))
	bool CanCastSkill(ACombatCharacter* InOwner) const;

	/** 本次施放的技能等级（1 起，ApplyCastRunes 按已学等级写入） */
	UPROPERTY(BlueprintReadOnly, Category = "Level")
	int32 SkillLevel = 1;

	/**
	 * 每升一级给本技能变量加多少（变量名 → 每级增量），例如 DamagePercent → 15、BaseHarm → 2。
	 * 施放时按 (等级 - 1) 倍加到这次的技能实例上；支持整数 / 浮点 / 布尔。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Level", meta = (DisplayName = "每级加成"))
	TMap<FName, float> LevelBonus;

	void ApplySkillLevel(int32 InSkillLevel);

	/** 直接调整本次技能，或创建独立效果并把参数写入该效果。 */
	void ApplyVariableBonus(const TMap<FName, float>& Values, TSubclassOf<USkillModifier> ModifierClass);

	/** 通用范围命中通知读取的半径加成。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (DisplayName = "范围命中半径加成%"))
	int32 AreaRadiusPercent = 0;

	/** 通用范围命中通知的最大目标数（0 表示不限，>0 时按距离圆心从近到远截断）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (DisplayName = "范围命中最大目标数", ClampMin = "0"))
	int32 AreaMaxTargets = 0;

	UFUNCTION(BlueprintImplementableEvent ,meta=(ToolTip="技能被创建出来时 这时还没碰撞到目标"))
	void ExecuteOnStart();
	
	
	UFUNCTION(BlueprintImplementableEvent ,meta=(ToolTip="开始处理每个目标对象"))
 
	void ExecuteOnDealSigleTarget(const  FEffectContext& EffectContext);
	
	
	void PreDamageProcess_Ref( FCombatResult& InOutResult);
	void AdjustFinalDamage_Ref( FCombatResult& InOutResult);
	void PostDamageProcess_Ref(FCombatResult& InOutResult, bool bKilled);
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
	 * 继承主手元素的技能保持勾选，独立结算的技能可取消勾选。
	 * 元素技能（EffectType 2～4）取消勾选时，只算技能自带的元素伤害。元素伤害% 不受影响。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage", meta = (DisplayName = "计算装备元素伤害"))
	bool bUseGearElements = true;

	/**
	 * 技能自带破甲 %（0～100）。和角色属性 44“破甲%”不是相加，而是两次 (1 − x) 相乘：
	 * 对方护甲只按 (1 − 角色破甲) × (1 − 技能破甲) 生效（不再影响格挡/盾防）。例：角色 60%、技能 40% → 只剩 24%。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (DisplayName = "技能破甲%", ClampMin = "0", ClampMax = "100"))
	int32 ArmorPenetrationPercent = 0;

	/** 破盾：命中举盾怪物直接击破盾防（无视格挡、触发破防动作并短暂禁用格挡）；同时无视英雄被动格挡 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (DisplayName = "破盾"))
	bool bBreakGuard = false;

	/** 高削韧打断：忽略目标普通韧性累计上限（PoiseHits），强行打断非霸体/非不可打断目标的出招 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (DisplayName = "高削韧打断"))
	bool bHeavyStagger = false;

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
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Skill", meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<USkillModifier>> Modifiers;
};
