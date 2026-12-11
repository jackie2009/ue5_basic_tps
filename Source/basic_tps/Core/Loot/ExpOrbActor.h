#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ExpOrbActor.generated.h"

class UExpOrbTrailComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EExpOrbPayloadType : uint8
{
	/** 技能经验球：入账 USkillProgressionSubsystem */
	SkillExp = 0,
	/** 金币球：入账玩家背包 UInventoryGridComponent::AddGold */
	Gold = 1
};

UENUM(BlueprintType)
enum class EExpOrbTier : uint8
{
	/** 小灵珠：翡翠青 */
	Small = 0,
	/** 中灵晶：苍蓝星青（带旋环） */
	Medium = 1,
	/** 大魂核：秘法鎏金（精英/Boss，带双层光辉与强反光） */
	Large = 2
};

UENUM(BlueprintType)
enum class EExpOrbState : uint8
{
	Burst = 0,
	Hover = 1,
	Anticipation = 2,
	Magnetizing = 3,
	Absorbing = 4
};

USTRUCT(BlueprintType)
struct FExpOrbVisualStyle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual")
	FLinearColor CoreColor = FLinearColor(0.74f, 1.0f, 0.96f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual")
	FLinearColor BodyColor = FLinearColor(0.04f, 0.90f, 0.72f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual")
	FLinearColor RimColor = FLinearColor(0.28f, 1.0f, 0.98f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual")
	FLinearColor AuraColor = FLinearColor(0.08f, 0.88f, 0.80f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual")
	float BaseMeshScale = 0.17f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual")
	float TrailWidth = 14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual")
	float LightIntensity = 18.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual")
	float LightRadius = 170.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual")
	int32 MoteCount = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visual")
	bool bShowOrbitalRing = false;
};

/**
 * 肉鸽高品质技能经验球 Actor。
 * 表现分层：晶核自发光流体球 + 半透明菲涅尔能量外罩 + 面向相机星芒辉光 + 轨道环 + 环绕光尘 + 彗星丝带拖尾 + 吸收冲击环与点光闪烁。
 * 动感状态机：抛物爆出与弹性回弹 -> 有机呼吸悬停与靠近预激活 -> 回撤蓄力顿挫 -> 弧线加速拉伸磁吸 -> 胸口爆发吸收与经验入账。
 */
UCLASS(Blueprintable)
class BASIC_TPS_API AExpOrbActor : public AActor
{
	GENERATED_BODY()

public:
	AExpOrbActor();

	// ==================== 视觉组件 ====================

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ExpOrb|Components")
	TObjectPtr<USceneComponent> RootScene = nullptr;

	/** 承载呼吸挤压、速度拉伸与旋转的子节点 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ExpOrb|Components")
	TObjectPtr<USceneComponent> VisualPivot = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ExpOrb|Components")
	TObjectPtr<UStaticMeshComponent> CoreMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ExpOrb|Components")
	TObjectPtr<UStaticMeshComponent> AuraMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ExpOrb|Components")
	TObjectPtr<UStaticMeshComponent> HaloPlane = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ExpOrb|Components")
	TObjectPtr<UStaticMeshComponent> OrbitalRingMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ExpOrb|Components")
	TObjectPtr<UStaticMeshComponent> BurstRingMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ExpOrb|Components")
	TObjectPtr<UInstancedStaticMeshComponent> SparkMotes = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ExpOrb|Components")
	TObjectPtr<UExpOrbTrailComponent> TrailComp = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ExpOrb|Components")
	TObjectPtr<UPointLightComponent> OrbLight = nullptr;

	// ==================== 材质资产配置（蓝图子类可覆写） ====================

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Materials")
	TObjectPtr<UMaterialInterface> CoreMaterial = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Materials")
	TObjectPtr<UMaterialInterface> AuraMaterial = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Materials")
	TObjectPtr<UMaterialInterface> HaloMaterial = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Materials")
	TObjectPtr<UMaterialInterface> RingMaterial = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Materials")
	TObjectPtr<UMaterialInterface> TrailMaterial = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Materials")
	TObjectPtr<UMaterialInterface> BurstMaterial = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Materials")
	TObjectPtr<UMaterialInterface> MoteMaterial = nullptr;

	// ==================== 载体类型与形态参数（支持经验球与金币无缝复用同一套系统） ====================

	/** 吸收后入账的资源类型（BP_ExpOrb=SkillExp，BP_GoldOrb=Gold） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Payload")
	EExpOrbPayloadType PayloadType = EExpOrbPayloadType::SkillExp;

	/** 核心网格纵横比缩放（球体经验珠为 1,1,1；竖立金币为 1,1,0.18） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Style")
	FVector CoreMeshAspectScale = FVector(1.0f, 1.0f, 1.0f);

	/** 核心网格基础朝向（竖立金币设为 Roll=90°） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Style")
	FRotator CoreMeshBaseRotation = FRotator::ZeroRotator;

	/** 是否显示外层半透明球罩（能量经验球开启；硬质金属金币关闭以保持锐利硬币轮廓） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Style")
	bool bUseAuraShell = true;

	/** 悬停阶段自转角速度（度/秒；金币可设高一些呈现经典亮金自旋） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Motion", meta = (ClampMin = "0.0"))
	float HoverSpinSpeed = 48.0f;

	/** 磁吸高速飞行时是否按速度拉伸变形（液态能量球开启；金属硬币关闭保持硬币形态并高速旋转） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Motion")
	bool bStretchOnMagnetize = true;

	// ==================== 三档外观风格（Small / Medium / Large） ====================

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Style")
	FExpOrbVisualStyle SmallStyle;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Style")
	FExpOrbVisualStyle MediumStyle;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ExpOrb|Style")
	FExpOrbVisualStyle LargeStyle;

	// ==================== 运动与吸附手感参数 ====================

	/** 落地后距离地面的基准悬停高度（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ExpOrb|Motion", meta = (ClampMin = "10.0"))
	float HoverHeight = 44.0f;

	/** 悬停上下呼吸幅度（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ExpOrb|Motion", meta = (ClampMin = "0.0"))
	float HoverBobAmplitude = 10.5f;

	/** 悬停呼吸频率（rad/s） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ExpOrb|Motion", meta = (ClampMin = "0.5"))
	float HoverBobSpeed = 3.2f;

	/** 磁吸触发半径（cm），运行时可由 Project Settings > Game > Loot 覆写 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ExpOrb|Magnet", meta = (ClampMin = "80.0"))
	float MagnetRadius = 460.0f;

	/** 外圈感应预激活倍率（球体提前亮起并加速呼吸） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ExpOrb|Magnet", meta = (ClampMin = "1.0"))
	float AwarenessRadiusMultiplier = 1.48f;

	/** 吸收判定半径（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ExpOrb|Magnet", meta = (ClampMin = "15.0"))
	float AbsorbRadius = 58.0f;

	/** 吸附前蓄力回撤时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ExpOrb|Magnet", meta = (ClampMin = "0.0"))
	float AnticipationDuration = 0.125f;

	/** 磁吸初速度（cm/s） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ExpOrb|Magnet", meta = (ClampMin = "100.0"))
	float MagnetInitialSpeed = 480.0f;

	/** 磁吸加速度（cm/s²） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ExpOrb|Magnet", meta = (ClampMin = "200.0"))
	float MagnetAcceleration = 4800.0f;

	/** 磁吸最大速度（cm/s） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ExpOrb|Magnet", meta = (ClampMin = "400.0"))
	float MagnetMaxSpeed = 2850.0f;

	/** 弧线偏航强度（0=直线，0.6=灵动弧线） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ExpOrb|Magnet", meta = (ClampMin = "0.0", ClampMax = "1.5"))
	float MagnetSwirlStrength = 0.64f;

	// ==================== 初始化与查询接口 ====================

	static UClass* ResolveOrbClass(UClass* Override = nullptr);
	static UClass* ResolveGoldOrbClass(UClass* Override = nullptr);

	/** 初始化经验球：设置经验值、视觉档位、抛物起点/落点与磁吸保护期 */
	UFUNCTION(BlueprintCallable, Category = "ExpOrb")
	void InitializeOrb(int32 InExpAmount, EExpOrbTier InTier, const FVector& InStartLocation,
		const FVector& InGroundTarget, float InArcHeight, float InLaunchDuration, float InMagnetGraceSeconds,
		AActor* InPreferredCollector = nullptr);

	/** 供编辑器可视化预览或调试强制进入某档位悬停状态 */
	UFUNCTION(BlueprintCallable, Category = "ExpOrb")
	void SetPreviewTier(EExpOrbTier InTier, float InMagnetCharge = 0.0f);

	UFUNCTION(BlueprintPure, Category = "ExpOrb")
	EExpOrbPayloadType GetPayloadType() const { return PayloadType; }

	UFUNCTION(BlueprintPure, Category = "ExpOrb")
	int32 GetExpAmount() const { return ExpAmount; }

	UFUNCTION(BlueprintPure, Category = "ExpOrb")
	EExpOrbTier GetOrbTier() const { return OrbTier; }

	UFUNCTION(BlueprintPure, Category = "ExpOrb")
	EExpOrbState GetOrbState() const { return OrbState; }

	/** 不用 Collector 移动也会自己飞过去：正在蓄力 / 飞行，或落点已在磁吸半径内（还在爆出、悬停保护期） */
	bool IsHeadingTo(const AActor* Collector) const;

	// ==================== 蓝图扩展事件 ====================

	UFUNCTION(BlueprintImplementableEvent, Category = "ExpOrb")
	void OnOrbSpawned(int32 InExpAmount, EExpOrbTier InTier);

	UFUNCTION(BlueprintImplementableEvent, Category = "ExpOrb")
	void OnOrbMagnetized(AActor* Collector, EExpOrbTier InTier);

	UFUNCTION(BlueprintImplementableEvent, Category = "ExpOrb")
	void OnOrbAbsorbed(AActor* Collector, int32 InExpAmount, EExpOrbTier InTier);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

private:
	struct FMoteOrbitData
	{
		float Radius = 24.0f;
		float Speed = 2.6f;
		float Phase = 0.0f;
		float TiltPitch = 0.0f;
		float TiltYaw = 0.0f;
		float Scale = 0.032f;
		FVector BurstPos = FVector::ZeroVector;
		FVector BurstVel = FVector::ZeroVector;
	};

	const FExpOrbVisualStyle& GetStyleForTier(EExpOrbTier InTier) const;
	void ApplyVisualStyle(const FExpOrbVisualStyle& Style);
	void InitializeSparkMotes(int32 Count, float BaseOrbRadius);
	void UpdateSparkMotes(float DeltaTime, float TimeSec, float ChargeAlpha);
	void UpdateBillboardsAndMaterials(float DeltaTime, float TimeSec, float ChargeAlpha);
	void UpdateBurstState(float DeltaTime, float TimeSec);
	void UpdateHoverState(float DeltaTime, float TimeSec);
	void UpdateAnticipationState(float DeltaTime, float TimeSec);
	void UpdateMagnetizingState(float DeltaTime, float TimeSec);
	void UpdateAbsorbingState(float DeltaTime, float TimeSec);

	APawn* ResolveCollectorPawn() const;
	FVector GetCollectorChestLocation(const AActor* Collector) const;
	void TriggerAbsorption(APawn* Collector);

	UPROPERTY(BlueprintReadOnly, Category = "ExpOrb", meta = (AllowPrivateAccess = "true"))
	int32 ExpAmount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "ExpOrb", meta = (AllowPrivateAccess = "true"))
	EExpOrbTier OrbTier = EExpOrbTier::Small;

	UPROPERTY(BlueprintReadOnly, Category = "ExpOrb", meta = (AllowPrivateAccess = "true"))
	EExpOrbState OrbState = EExpOrbState::Hover;

	FExpOrbVisualStyle ActiveStyle;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CoreMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> AuraMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HaloMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RingMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BurstMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MoteMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TrailMID = nullptr;

	TWeakObjectPtr<AActor> PreferredCollector;
	TWeakObjectPtr<APawn> AbsorbingCollector;

	// 抛射与弹跳参数
	FVector BurstStartLoc = FVector::ZeroVector;
	FVector GroundLandingLoc = FVector::ZeroVector;
	FVector HoverAnchorLoc = FVector::ZeroVector;
	float BurstArcHeight = 110.0f;
	float BurstDuration = 0.50f;
	float BounceDuration = 0.21f;
	float BounceHeight = 28.0f;
	float StateElapsed = 0.0f;
	bool bInBounceSubPhase = false;
	bool bVisualsInitialized = false;

	// 呼吸、预激活与磁吸参数
	float PhaseOffset = 0.0f;
	float MagnetGraceRemaining = 0.55f;
	float CurrentMagnetCharge = 0.0f;
	float HaloSpinAngle = 0.0f;
	float RingSpinAngle = 0.0f;

	FVector AnticipationKickDir = FVector::UpVector;
	FVector FlightVelocity = FVector::ZeroVector;
	float CurrentFlightSpeed = 0.0f;
	float MagnetStartDistance = 400.0f;
	float SwirlSign = 1.0f;
	FVector AbsorbWorldOrigin = FVector::ZeroVector;

	TArray<FMoteOrbitData> Motes;
};
