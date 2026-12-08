// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "CombatCharacter.h"
#include "basic_tps/Core/Data/HeroStaminaTypes.h"
#include "basic_tps/Core/SkillSystem/SkillSystemTypes.h"
#include "Stats/CharacterStatsProvider.h"

#include "HeroCharacter.generated.h"

class UAnimMontage;
class USkillVisualDataAsset;
class UHeroDataComponent;
class UTargetOutlineComponent;
class USkillLogicBase;
class UEquipmentComponent;
class UInputAction;
class UNiagaraSystem;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnHeroStaminaZoneChanged, EStaminaZone, PreviousZone, EStaminaZone, NewZone);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnHeroRageChanged, float, NewRage, int32, AvailableCharges);

struct FSkillBaseVo;

UCLASS()
class BASIC_TPS_API AHeroCharacter : public ACombatCharacter, public ICharacterStatsProvider
{
	GENERATED_BODY()

public:
	// Sets default values for this character's properties
	AHeroCharacter();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat|Targeting")
	TObjectPtr<UTargetOutlineComponent> TargetOutlineComp;

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PreInitializeComponents() override;
	virtual void PostInitializeComponents() override;

	virtual bool CanJumpInternal_Implementation() const override;
	virtual void OnJumped_Implementation() override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UHeroDataComponent> HeroDataComp = nullptr;

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Config")
	TMap<int32, TObjectPtr<USkillLogicBase>> WeaponVisualCollection;

	/** 当前由装备系统动态穿戴的副手盾牌 Actor（英雄蓝图本身不内置盾牌模型） */
	UPROPERTY(BlueprintReadOnly, Category = "Equipment")
	TObjectPtr<AActor> EquippedShieldActor;

	// ==================== 英雄专属：体力（能量）四段区域系统 ====================

	/**
	 * 体力四段区域容量配置（4位 int 数组，与 EStaminaZone 枚举一一对应）
	 * 索引 0 = 无力区(20), 1 = 疲劳区(30), 2 = 普通区(50), 3 = 活力区(20)
	 * 总上限 = 四段之和；自然恢复上限 = 无力 + 疲劳 + 普通
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Stamina", meta = (ClampMin = "0"))
	TArray<int32> StaminaZoneCapacities;

	/** 疲劳区攻击伤害倍率（约七成收益） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Stamina", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float FatiguedAttackDamageMultiplier = 0.7f;

	/** 普通区攻击伤害倍率（100% 正常收益） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Stamina", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float NormalAttackDamageMultiplier = 1.0f;

	/** 活力区攻击伤害倍率（额外攻击力奖励，默认 +15%） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Stamina", meta = (ClampMin = "0.0", ClampMax = "3.0"))
	float VigorousAttackDamageMultiplier = 1.15f;

	/** 当进攻技能表格 Spell <= 0（如普攻）时使用的默认体力消耗 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Stamina", meta = (ClampMin = "0"))
	int32 DefaultAttackStaminaCost = 10;

	/** 跳跃消耗的体力 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Stamina", meta = (ClampMin = "0"))
	int32 JumpStaminaCost = 15;

	/** 闪避消耗的体力 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Stamina", meta = (ClampMin = "0"))
	int32 DodgeStaminaCost = 20;

	/** 站立与普通移动时的自然体力恢复速率（点/秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Stamina", meta = (ClampMin = "0.0"))
	float StaminaRegenRate = 22.0f;

	/** 消耗体力后的恢复延迟（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Stamina", meta = (ClampMin = "0.0"))
	float StaminaRegenDelay = 0.8f;

	/** 可选显式配置的闪避蒙太奇（未配置时自动识别名称包含 Dodge 的蒙太奇） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Stamina")
	TArray<TSoftObjectPtr<UAnimMontage>> DodgeMontages;

	/** 体力区域变化委托 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Stamina")
	FOnHeroStaminaZoneChanged OnStaminaZoneChanged;

	// ==================== 英雄专属：怒气系统（敌人无怒气） ====================

	/** 最大怒气点数（对应 HUD 火焰上限，默认 5 点） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Rage", meta = (ClampMin = "1", ClampMax = "10"))
	int32 MaxRageCharges = 5;

	/** 当前精确怒气值（整数部分为已激活可用点数，小数部分为下一格积累进度，如 2.4 = 2 点可用 + 第 3 格积累 40%） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Rage", meta = (ClampMin = "0.0"))
	float CurrentRage = 0.0f;

	/** 每次普通攻击积累的怒气值（默认 0.2，5 次普攻激活 1 点） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Rage", meta = (ClampMin = "0.0"))
	float NormalAttackRageGain = 0.2f;

	/** 是否仅在普攻有效命中敌人时积累怒气（默认 true；关闭则普攻出手即积累） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Rage")
	bool bGainRageOnlyOnHit = true;

	/** 普通攻击技能 ID（对应 IA_Fire，默认 100003） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Rage")
	int32 NormalAttackSkillID = 100003;

	/** 现有技能默认消耗怒气点数（默认 0；需要耗怒的技能在 SkillRageCostOverrides 中显式配置） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Rage", meta = (ClampMin = "0"))
	int32 DefaultSkillRageCost = 0;

	/** 可选按 SkillID 覆盖单个技能的怒气消耗 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Rage")
	TMap<int32, int32> SkillRageCostOverrides;

	/** 怒气变化委托 */
	UPROPERTY(BlueprintAssignable, Category = "Combat|Rage")
	FOnHeroRageChanged OnRageChanged;

	/** 当前精确怒气值 */
	UFUNCTION(BlueprintPure, Category = "Combat|Rage")
	float GetCurrentRage() const;

	/** 当前已完整激活、可直接消耗的整数怒气点数 */
	UFUNCTION(BlueprintPure, Category = "Combat|Rage")
	int32 GetAvailableRageCharges() const;

	/** 下一格未激活怒气点的当前积累进度 [0, 1) */
	UFUNCTION(BlueprintPure, Category = "Combat|Rage")
	float GetChargingRageProgress() const;

	/** 检查是否拥有足够的已激活怒气点数 */
	UFUNCTION(BlueprintPure, Category = "Combat|Rage")
	bool HasEnoughRage(int32 Cost) const;

	/** 检查是否拥有足够的精确怒气值（支持小数，如 0.5） */
	UFUNCTION(BlueprintPure, Category = "Combat|Rage")
	bool HasEnoughRageFloat(float Cost) const;

	/** 设置当前怒气值（自动钳制在 [0, MaxRageCharges]） */
	UFUNCTION(BlueprintCallable, Category = "Combat|Rage")
	void SetCurrentRage(float NewRage);

	/** 增加怒气（例如普攻 +0.2） */
	UFUNCTION(BlueprintCallable, Category = "Combat|Rage")
	void AddRage(float Amount);

	/** 消耗整数点怒气（保留未满一格的积累进度） */
	UFUNCTION(BlueprintCallable, Category = "Combat|Rage")
	bool ConsumeRage(int32 Cost);

	/** 消耗小数怒气（如持续技能每圈消耗 0.5 怒气，剩余小数保留） */
	UFUNCTION(BlueprintCallable, Category = "Combat|Rage")
	bool ConsumeRageFloat(float Cost);

	/** 判断给定技能是否为普通攻击 */
	bool IsNormalAttackSkill(const FSkillBaseVo* SkillVo) const;

	/** 查询指定技能 ID 需要消耗的怒气点数（普攻为 0，其他技能默认 1） */
	UFUNCTION(BlueprintPure, Category = "Combat|Rage")
	int32 GetSkillRageCostByID(int32 SkillID) const;

	int32 GetSkillRageCost(int32 SkillID, const FSkillBaseVo* SkillVo) const;

	/** 普通攻击触发怒气积累（+NormalAttackRageGain） */
	void OnNormalAttackAccumulateRage();

	// ==================== 装备资源属性（《04_战斗属性与伤害公式》资源类属性） ====================

	/** 装备加成后的怒气上限：MaxRageCharges + 怒气上限属性，限制在 1~10 */
	UFUNCTION(BlueprintPure, Category = "Combat|Rage")
	int32 GetMaxRageCharges() const;

	/** 应用“攻击体力消耗降低%”后的攻击体力消耗（降低最多 75%） */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	int32 GetAdjustedAttackStaminaCost(int32 BaseCost) const;

	/** 应用“闪避体力消耗降低%”后的闪避体力消耗（降低最多 75%） */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	int32 GetAdjustedDodgeStaminaCost() const;

	/** 实际体力恢复速度：StaminaRegenRate ×（1 + 体力恢复速度%）× 中毒系数 */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	float GetEffectiveStaminaRegenRate() const;

	/** 装备栏变化时重算英雄属性（自动绑定玩家控制器上的装备栏，也可手动调用） */
	UFUNCTION(BlueprintCallable, Category = "Combat|Attributes")
	void RefreshEquipmentAttributes();

	/** 背包界面左侧属性面板的数据：当前总属性 + 状态，按分类整理（实现在 HeroCharacterStats.cpp） */
	virtual void GetCharacterStatSections(TArray<FCharacterStatSection>& OutSections) override;

	// ==================== 技能槽位数组（按槽位下标 0, 1, 2, ... 管理，与具体快捷键解耦） ====================

	/** 各技能槽位当前装备的技能 ID 数组（0 表示空槽；由技能系统自动同步，蓝图按 SlotIndex 读取或释放） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Skills")
	TArray<int32> EquippedSkillSlots;

	/** 当前技能槽位总数 */
	UFUNCTION(BlueprintPure, Category = "Combat|Skills")
	int32 GetSkillSlotCount() const { return EquippedSkillSlots.Num(); }

	/** 读取指定槽位下标（0, 1, 2, ...）当前装备的技能 ID */
	UFUNCTION(BlueprintPure, Category = "Combat|Skills")
	int32 GetEquippedSkillID(int32 SlotIndex) const;

	/** 设置指定槽位下标的技能 ID（自动扩容数组；通常由技能系统同步或测试调用） */
	UFUNCTION(BlueprintCallable, Category = "Combat|Skills")
	void SetEquippedSkillID(int32 SlotIndex, int32 SkillID);

	/** 释放指定槽位下标（0, 1, 2, ...）当前装备的已学技能（蓝图输入直接传下标，不耦合具体按键名） */
	UFUNCTION(BlueprintCallable, Category = "Combat|Skills", meta = (ExpandBoolAsExecs = "ReturnValue"))
	bool UseSkillSlot(int32 SlotIndex, int32 CurrentWeaponType = 1, ACombatCharacter* TryToTarget = nullptr);

	/** 从 SkillBaseVo 技能表动态查询技能显示名称 */
	UFUNCTION(BlueprintPure, Category = "Combat|Skills")
	FString GetSkillDisplayNameByID(int32 SkillID, int32 SkillLevel = 1) const;

	/** 读取指定槽位下标当前装备技能的显示名称 */
	UFUNCTION(BlueprintPure, Category = "Combat|Skills")
	FString GetEquippedSkillDisplayName(int32 SlotIndex) const;

	// ==================== 体力区域查询与控制 API ====================

	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	UHeroDataComponent* GetHeroDataComp() const { return HeroDataComp; }

	/** 确保数组固定为 4 位且非负，并同步最大能量（MP）到基础属性 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Stamina")
	void SyncStaminaZoneConfig();

	/** 按枚举读取对应区域的长度/容量 */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	int32 GetStaminaZoneCapacity(EStaminaZone Zone) const;

	/** 按枚举修改单个区域的容量，并同步最大体力与 HUD 比例 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Stamina")
	void SetStaminaZoneCapacity(EStaminaZone Zone, int32 NewCapacity);

	/** 一次性设置全部 4 个区域的容量（自动规整为 4 位） */
	UFUNCTION(BlueprintCallable, Category = "Combat|Stamina")
	void SetStaminaZoneCapacities(const TArray<int32>& NewCapacities);

	/** 获取规范化后的 4 位区域容量数组 */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	TArray<int32> GetNormalizedStaminaZoneCapacities() const;

	/** 普通体力上限（无力 + 疲劳 + 普通），即自然恢复终点 */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	int32 GetNormalStaminaCap() const;

	/** 总体力上限（无力 + 疲劳 + 普通 + 活力），对应 MaxMP */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	int32 GetTotalStaminaMax() const;

	/** 获取某一区域的起始与结束体力阈值 [OutStart, OutEnd] */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	void GetStaminaZoneBounds(EStaminaZone Zone, int32& OutStart, int32& OutEnd) const;

	/** 获取给定体力值所属的区域 */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	EStaminaZone GetStaminaZoneForValue(float StaminaValue) const;

	/** 获取英雄当前所处的体力区域 */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	EStaminaZone GetCurrentStaminaZone() const;

	/** 获取当前平滑体力值（用于 HUD 平滑刷新） */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	float GetCurrentStaminaFloat() const;

	/** 获取某区域当前填充进度 [0, 1]（供 HUD 四段分段进度条使用） */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	float GetStaminaZoneFillPercent(EStaminaZone Zone) const;

	/** 获取某区域在整条体力条中的宽度占比 [0, 1] */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	float GetStaminaZoneWidthRatio(EStaminaZone Zone) const;

	/** 当前体力状态是否允许攻击 */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	bool CanHeroAttack() const;

	/** 当前体力状态是否允许跳跃 */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	bool CanHeroJump() const;

	/** 当前体力状态是否允许闪避 */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	bool CanHeroDodge() const;

	/** 获取指定体力区域对应的攻击伤害倍率 */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	float GetAttackDamageMultiplierForZone(EStaminaZone Zone) const;

	/** 获取本次攻击结算应使用的伤害倍率（优先使用出手瞬间的区域快照） */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	float GetCurrentAttackDamageMultiplier() const;

	/** 消耗体力（允许在非无力区透支归零并落入无力区），同时重置自然恢复延迟 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Stamina")
	bool ConsumeStamina(int32 Cost, bool bAllowInExhausted = false);

	/** 尝试执行闪避体力判定并扣除体力（蓝图可直接调用） */
	UFUNCTION(BlueprintCallable, Category = "Combat|Stamina")
	bool TryConsumeDodgeStamina();

	/** 额外补充体力（药水/增益用，可突破普通上限进入活力区，上限为 TotalStaminaMax） */
	UFUNCTION(BlueprintCallable, Category = "Combat|Stamina")
	void AddBonusStamina(int32 Amount);

	/** 记录本次攻击出手时的体力区域，避免攻击消耗体力后命中瞬间误按更低区间结算 */
	void CaptureAttackStaminaZoneSnapshot();

	/** 当前是否处于阻止体力自然恢复的动作中（攻击、跳跃、闪避） */
	UFUNCTION(BlueprintPure, Category = "Combat|Stamina")
	bool IsStaminaRegenBlocked() const;

	// Called every frame
	virtual void Tick(float DeltaTime) override;

	// ---------------- 持续举盾（按住 Ctrl）：需装备盾牌，挡住正面远程与直线攻击，纯减免伤害无额外格挡奖励 ----------------

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Guard", meta = (DisplayName = "举盾按键"))
	TObjectPtr<UInputAction> ParryInputAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Guard", meta = (DisplayName = "持续举盾动作（UpperBody）"))
	TObjectPtr<UAnimMontage> ParryMontage = nullptr;

	/** 举盾挡住攻击时的上半身震盾动作（播完自动回到持续举盾姿态） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Guard", meta = (DisplayName = "挡住时震盾动作（UpperBody）"))
	TObjectPtr<UAnimMontage> ParryImpactMontage = nullptr;

	/** 体力打空触发破盾时的短暂硬直动作 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Guard", meta = (DisplayName = "破盾硬直动作"))
	TObjectPtr<UAnimMontage> GuardBreakMontage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Guard", meta = (DisplayName = "举盾防护角度（度）", ClampMin = "0.0", ClampMax = "360.0"))
	float ParryAngle = 150.0f;

	/** 举盾移动时的移速倍率（由蓝图 Move 乘算） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Guard", meta = (DisplayName = "举盾移速倍率", ClampMin = "0.1", ClampMax = "1.0"))
	float GuardMoveSpeedScale = 0.65f;

	/** 震盾结束后无缝回到举盾循环段的起始时间（秒，跳过举盾抬手段） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Guard", meta = (DisplayName = "举盾循环段起始时间（秒）", ClampMin = "0.0"))
	float GuardLoopStartTime = 0.14f;

	/** 距离小于等于此值按近战/直线突进扣体力，大于此值按远程投射物扣体力 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Guard", meta = (DisplayName = "近战判定距离", ClampMin = "0.0"))
	float GuardMeleeRange = 350.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Guard", meta = (DisplayName = "格挡近战消耗体力", ClampMin = "0"))
	int32 GuardMeleeStaminaCost = 14;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Guard", meta = (DisplayName = "格挡远程消耗体力", ClampMin = "0"))
	int32 GuardRangedStaminaCost = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Guard", meta = (DisplayName = "破盾后不可举盾时长（秒）", ClampMin = "0.0"))
	float GuardBreakRecoverySeconds = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Guard", meta = (DisplayName = "格挡音效"))
	TObjectPtr<USoundBase> ParrySound = nullptr;

	UFUNCTION(BlueprintCallable, Category = "Combat|Guard")
	bool StartGuard();

	UFUNCTION(BlueprintCallable, Category = "Combat|Guard")
	void StopGuard(bool bPlayBlendOut = true);

	UFUNCTION(BlueprintPure, Category = "Combat|Guard")
	bool IsGuarding() const;

	UFUNCTION(BlueprintPure, Category = "Combat|Guard")
	float GetGuardMoveSpeedScale() const { return IsGuarding() ? GuardMoveSpeedScale : 1.0f; }

	/** 伤害流水线调用：正面举盾挡住攻击（免伤并扣少量体力，不做弹反硬直或伤害加成） */
	bool TryGuardHit(ACombatCharacter* Attacker);

	// ---------------- 药水（1 键）：每次进关卡补满；喝的动作挨打会被打断（没喝到不扣瓶） ----------------

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Potion", meta = (DisplayName = "药水按键"))
	TObjectPtr<UInputAction> PotionInputAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Potion", meta = (DisplayName = "喝药动作"))
	TObjectPtr<UAnimMontage> DrinkMontage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Potion", meta = (DisplayName = "药水数量上限", ClampMin = "0"))
	int32 PotionMaxCharges = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Potion", meta = (DisplayName = "回复（最大生命%）", ClampMin = "0.0"))
	float PotionHealPercent = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Potion", meta = (DisplayName = "回复时长（秒）", ClampMin = "0.0"))
	float PotionHealDuration = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Potion", meta = (DisplayName = "药水冷却（秒）", ClampMin = "0.0"))
	float PotionCooldown = 12.0f;

	/** 喝药动作播到这个时间才算喝下（扣瓶、开始回血）；之前挨打会被打断 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Potion", meta = (DisplayName = "喝下时间点（秒）", ClampMin = "0.0"))
	float PotionSipTime = 0.6f;

	UPROPERTY(BlueprintReadOnly, Category = "Combat|Potion")
	int32 PotionCharges = 3;

	UFUNCTION(BlueprintCallable, Category = "Combat|Potion")
	bool TryDrinkPotion();

	UFUNCTION(BlueprintPure, Category = "Combat|Potion")
	float GetPotionCooldownRemaining() const;

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void SelfOnHurt(float Damage, FVector HitLocation, bool bHitReact = true) override;

private:
	void HandleGuardPressed();
	void HandleGuardReleased();
	void HandlePotionInput() { TryDrinkPotion(); }
	bool CanGuard() const;
	void TickGuard(float DeltaTime);
	void TickPotion(float DeltaTime);
	bool bGuardInputHeld = false;
	bool bIsGuarding = false;
	double GuardBreakRecoveryTime = 0.0;
	double PotionReadyTime = 0.0;
	bool bDrinking = false;
	bool bSipped = false;
	float HealRemaining = 0.0f;
	float HealRate = 0.0f;
	float HealAccum = 0.0f;

	void EnsureStaminaArrayNormalized();
	void UpdateStaminaRegen(float DeltaTime);
	void CheckAndBroadcastZoneChange();
	bool IsDodgeMontage(const UAnimMontage* Montage) const;
	int32 GetHeroAttr(int32 AttributeID) const;
	void TryBindEquipment();

	UFUNCTION()
	void HandleEquipmentChanged();

	/** 已绑定的装备栏（挂在玩家控制器上，打开背包时才会创建，所以在 Tick 里定期尝试绑定） */
	TWeakObjectPtr<UEquipmentComponent> BoundEquipment;
	float EquipmentBindRetryTimer = 0.0f;

	/** 从上一关带过来的生命 / 体力 / 怒气：等装备属性上身后再写入（装备会改上限、按差值加血） */
	bool bPendingCarriedVitals = false;
	int32 CarriedHP = 0;
	int32 CarriedStamina = 0;
	float CarriedRage = 0.0f;
	float CarriedVitalsWait = 0.0f;
	void ApplyCarriedVitals();

	UFUNCTION()
	void HandleMontageStarted(UAnimMontage* Montage);

	UFUNCTION()
	void HandleMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	float StaminaRegenAccumulator = 0.0f;
	double LastStaminaConsumeTime = -1000.0;
	bool bIsDodging = false;
	TWeakObjectPtr<UAnimMontage> ActiveDodgeMontage;

	EStaminaZone LastBroadcastZone = EStaminaZone::Normal;
	EStaminaZone LastAttackZoneSnapshot = EStaminaZone::Normal;
	double LastAttackSnapshotTime = -1000.0;

	int32 CachedZoneCapacities[HeroStaminaDefaults::ZoneCount] = {
		HeroStaminaDefaults::DefaultExhaustedCapacity,
		HeroStaminaDefaults::DefaultFatiguedCapacity,
		HeroStaminaDefaults::DefaultNormalCapacity,
		HeroStaminaDefaults::DefaultVigorousCapacity
	};
};
