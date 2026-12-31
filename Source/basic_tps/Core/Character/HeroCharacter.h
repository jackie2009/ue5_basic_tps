// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "CombatCharacter.h"
#include "basic_tps/Core/SkillSystem/SkillSystemTypes.h"
#include "Stats/CharacterStatsProvider.h"

#include "HeroCharacter.generated.h"

class UAnimMontage;
class UCharacterLevelSubsystem;
class USkillVisualDataAsset;
class UHeroDataComponent;
class UHeroStaminaComponent;
class UHeroFacingComponent;
class UFoliageOcclusionComponent;
class UTargetOutlineComponent;
class USkillLogicBase;
class UEquipmentComponent;
class UInputAction;
class UNiagaraSystem;
class USoundBase;
class USkeleton;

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

	/** 轻量体力与 Shift 短按闪避 / 长按冲刺组件 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Stamina")
	TObjectPtr<UHeroStaminaComponent> StaminaComp;

	/** 待机自由环视与非待机相机朝向对齐组件 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Facing")
	TObjectPtr<UHeroFacingComponent> FacingComp;

	/** 树叶/植被视线通道镂空组件（每帧同步相机与角色胸口位置到 MPC） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Presentation|Camera")
	TObjectPtr<UFoliageOcclusionComponent> FoliageOcclusionComp;

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PreInitializeComponents() override;
	virtual void PostInitializeComponents() override;

	virtual bool CanJumpInternal_Implementation() const override;
	virtual void OnJumped_Implementation() override;
	virtual void Landed(const FHitResult& Hit) override;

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

	// ---------------- 跳跃（空格）与加速跑（按住 Shift） ----------------

	/** 跳跃按键（没配就用 /Game/Input/Actions/IA_Jump，IMC_Default 里是空格） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Jump", meta = (DisplayName = "跳跃按键"))
	TObjectPtr<UInputAction> JumpInputAction = nullptr;

	/** 按着方向起跳时，水平速度直接设成这个值（跳得远），空中不减速；不按方向就原地跳。高度看移动组件的 JumpZVelocity */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Jump", meta = (DisplayName = "方向跳水平速度", ClampMin = "0.0"))
	float JumpHorizontalSpeed = 950.0f;

	/** 加速跑按键（没配就用 /Game/Input/Actions/IA_Sprint，IMC_Default 里是左 Shift，按住生效） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Sprint", meta = (DisplayName = "加速跑按键"))
	TObjectPtr<UInputAction> SprintInputAction = nullptr;

	/** 按住加速跑时的移速倍率（蓝图 Move 乘到 MaxWalkSpeed 上） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Sprint", meta = (DisplayName = "加速跑移速倍率", ClampMin = "1.0", ClampMax = "3.0"))
	float SprintSpeedScale = 1.5f;

	/** 地面普攻从起手速度过渡到动画水平根运动的时间。跳攻保留空中轨迹，落地后再过渡。0 = 关。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Movement", meta = (DisplayName = "出招保留惯性时间（秒）", ClampMin = "0.0", ClampMax = "1.0"))
	float AttackMomentumCarryTime = 0.25f;

	/** 过渡开始时移动速度的混合权重，1 表示完全继承，0 表示只使用动画。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Movement", meta = (DisplayName = "出招保留惯性比例", ClampMin = "0.0", ClampMax = "1.0"))
	float AttackMomentumCarryScale = 1.0f;

	UFUNCTION(BlueprintPure, Category = "Combat|Sprint")
	bool IsSprinting() const;

	/** 移速倍率（冲刺），蓝图 Move 乘到 MaxWalkSpeed 上（旧名 GetGuardMoveSpeedScale，有函数重定向） */
	UFUNCTION(BlueprintPure, Category = "Combat|Sprint")
	float GetMoveSpeedScale() const;

	UFUNCTION(BlueprintPure, Category = "Combat|Potion")
	bool IsDrinkingPotion() const { return bDrinking; }

	const UAnimMontage* GetHeavyHitMontage() const { return HeavyHitMontage.Get(); }

	// ==================== 英雄专属：怒气系统（敌人无怒气） ====================

	/** 最大怒气点数（对应 HUD 怒气格上限，默认及上限均为 5 点；攒满后再获得的怒气直接浪费） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Rage", meta = (ClampMin = "1", ClampMax = "5"))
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

	/** 装备加成后的怒气上限：MaxRageCharges + 怒气上限属性，限制在 1~5 */
	UFUNCTION(BlueprintPure, Category = "Combat|Rage")
	int32 GetMaxRageCharges() const;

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

	// ==================== 行动与数据查询 API ====================

	UFUNCTION(BlueprintPure, Category = "Combat")
	UHeroDataComponent* GetHeroDataComp() const { return HeroDataComp; }

	/** 当前是否允许发起攻击（存活且不在重受击硬直锁中） */
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool CanHeroAttack() const;

	bool CanHeroJump() const;

	// Called every frame
	virtual void Tick(float DeltaTime) override;

	// ---------------- 被动格挡（暗黑2式，2026-12-11 定）：没有格挡按键 ----------------
	// 受到能格挡的攻击时按“格挡几率”（属性 8，只来自盾牌）判定，挡住这一下免伤（破甲不再穿透格挡）。
	// 判定在 UCombatCalculator::DamagePipeline 开头；不可格挡 / 破盾技能、附加伤害 / 持续伤害不判定。

	/** 格挡时左臂插入的小幅格挡动作（动画蓝图 LeftArm 插槽，只动左臂，任何状态下都能叠上去、不打断动作） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Block", meta = (DisplayName = "格挡动作（左臂）"))
	TObjectPtr<UAnimMontage> BlockArmMontage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Block", meta = (DisplayName = "格挡音效"))
	TObjectPtr<USoundBase> BlockSound = nullptr;

	/** 格挡几率上限（全游戏目标区间 30%～60%） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Block", meta = (DisplayName = "格挡几率上限%", ClampMin = "0.0", ClampMax = "100.0"))
	float BlockChanceCap = 60.0f;

	/** 当前格挡几率 %（装了盾牌才有，已按上限截断） */
	UFUNCTION(BlueprintPure, Category = "Combat|Block")
	float GetBlockChance() const;

	/** 伤害流水线调用：按格挡几率判定这一下有没有被盾挡住，挡住就播左臂格挡动作和音效 */
	bool RollPassiveBlock(const ACombatCharacter* Attacker);

	/** 编辑器脚本用：把骨架上的插槽放进指定插槽组（Python 改不了插槽组）。左臂格挡插槽要单独一组，播放时才不会停掉攻击动作 */
	UFUNCTION(BlueprintCallable, Category = "Hero|Editor")
	static bool SetSkeletonSlotGroup(USkeleton* Skeleton, FName SlotName, FName GroupName);

	// ---------------- 药水（C 键）：每次进关卡补满；喝的动作挨打会被打断（没喝到不扣瓶） ----------------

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

	/** 改血瓶数（夹在 0～上限），同时记到 StageFlow，切关卡 / 回营地不丢。喝药、药水商人都走这里。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Potion")
	void SetPotionCharges(int32 NewCharges);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Level", meta = (DisplayName = "升级光效"))
	TObjectPtr<UNiagaraSystem> LevelUpVfx = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Level", meta = (DisplayName = "升级音效"))
	TObjectPtr<USoundBase> LevelUpSound = nullptr;

	/** 角色升级后触发，供英雄蓝图挂接升级表现 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Combat|Level")
	void OnHeroLevelUp(int32 NewLevel, int32 GainedHP);

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void SelfOnHurt(float Damage, FVector HitLocation, bool bHitReact = true) override;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact", meta = (DisplayName = "重受击动作"))
	TObjectPtr<UAnimMontage> HeavyHitMontage = nullptr;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact", meta = (DisplayName = "重受击单次损血阈值（最大生命%）", ClampMin = "0", ClampMax = "100"))
	float HeavyHitHealthPercent = 15.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact", meta = (DisplayName = "重受击间隔（秒）", ClampMin = "0.32"))
	float HeavyHitInterval = 2.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|HitReact", meta = (DisplayName = "轻受击间隔（秒）", ClampMin = "0.32"))
	float LightHitInterval = 0.55f;

	double NextLightHitTime = 0.0;
	double NextHeavyHitTime = 0.0;
	double LightHitEndTime = 0.0;
	void PlayHurtReaction(float Damage);

	// 普攻根运动只对本次蒙太奇实例生效。
	UFUNCTION()
	void HandleMontageStartedForMomentum(UAnimMontage* Montage);
	FTransform ProcessRootMotionMomentum(const FTransform& InRootMotion, UCharacterMovementComponent* MoveComp, float DeltaSeconds);

	FVector MomentumCarryVelocity = FVector::ZeroVector;
	int32 MomentumMontageInstanceID = INDEX_NONE;
	float MomentumCarryElapsed = 0.0f;
	float MomentumCarryDuration = 0.0f;

	void HandlePotionInput() { TryDrinkPotion(); }
	void HandleJumpPressed() { Jump(); }
	void HandleJumpReleased() { StopJumping(); }
	bool bLeapJump = false;
	float SavedBrakingDecelFalling = 0.0f;
	bool bSavedSeparateBrakingFriction = false;
	void TickPotion(float DeltaTime);
	double PotionReadyTime = 0.0;
	bool bDrinking = false;
	bool bSipped = false;
	float HealRemaining = 0.0f;
	float HealRate = 0.0f;
	float HealAccum = 0.0f;

	int32 GetHeroAttr(int32 AttributeID) const;
	void TryBindEquipment();
	void TryBindCharacterLevel();

	UFUNCTION()
	void HandleEquipmentChanged();

	UFUNCTION()
	void HandleCharacterLevelUp(int32 OldLevel, int32 NewLevel, int32 GainedHP);

	UFUNCTION()
	void HandleCharacterExpChanged();

	/** 已绑定的装备栏（挂在玩家控制器上，打开背包时才会创建，所以在 Tick 里定期尝试绑定） */
	TWeakObjectPtr<UEquipmentComponent> BoundEquipment;
	TWeakObjectPtr<UCharacterLevelSubsystem> BoundLevelSubsystem;
	int32 LastAppliedHeroLevel = 1;
	float EquipmentBindRetryTimer = 0.0f;

	/** 从上一关带过来的生命 / 怒气：等装备属性上身后再写入（装备会改上限、按差值加血） */
	bool bPendingCarriedVitals = false;
	int32 CarriedHP = 0;
	float CarriedRage = 0.0f;
	float CarriedVitalsWait = 0.0f;
	void ApplyCarriedVitals();
};
