#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/Actor.h"
#include "Loot/LootTypes.h"
#include "LootPickupActor.generated.h"

class USphereComponent;
class USceneComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UPointLightComponent;
class UWidgetComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UInventoryGridComponent;
class USoundBase;
class UBorder;
class UTextBlock;

/** 轻量内置地面名牌 Widget（非 Abstract，支持中文显示，无需额外建 WBP 即可开箱使用） */
UCLASS()
class BASIC_TPS_API ULootLabelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetLabelData(const FString& InText, const FLinearColor& InColor, int32 InFontSize = 13);

	/** 高亮程度 0～1：底框从暗色过渡到文字颜色的暗调，表示“按 F 会捡这件” */
	void SetHighlight(float InAlpha);

	/** 鼠标悬停在名牌上时额外加亮描边 */
	void SetHovered(bool bInHovered);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void ApplyLabelStyle();
	void ApplyBorderStyle();

	UPROPERTY(Transient)
	TObjectPtr<UBorder> RootBorder = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> LabelText = nullptr;

	FString CachedText;
	FLinearColor CachedColor = FLinearColor::White;
	int32 CachedFontSize = 13;
	float HighlightAlpha = 0.0f;
	bool bHovered = false;
};

/** 掉落物的符号模型（按部位 / 武器类型） */
UENUM(BlueprintType)
enum class ELootGlyph : uint8
{
	Generic,
	Sword,
	Axe,
	Mace,
	Hammer,
	Scepter,
	Shield,
	Helmet,
	Armor,
	Gloves,
	Boots,
	Belt,
	Ring,
	Amulet
};

/**
 * 地面装备掉落物（全游戏装备共用一个 Actor，金币和经验球走 AExpOrbActor）。
 * 表现：符号化 lowpoly 模型 + 金色圣光材质（菲涅尔描边、扫光、全息扫描线），地面法阵，魔法以上品质有品质色光柱，名字标签。
 * 动画：翻滚抛出 → 落地插地 + 法阵盖章 → 弹性浮起 → 悬浮慢转；最近可拾取的那件高亮；
 *       拾取时原地被光柱向上收走（不飞向角色）；背包满时原地抖动变红。
 */
UCLASS()
class BASIC_TPS_API ALootPickupActor : public AActor
{
	GENERATED_BODY()

public:
	ALootPickupActor();

	/** 根：拾取 / 鼠标点击检测，位于落点地面 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot")
	TObjectPtr<USphereComponent> PickupSphere;

	/** 承载符号模型的位移、翻滚、挤压 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot")
	TObjectPtr<USceneComponent> GlyphPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot")
	TObjectPtr<UStaticMeshComponent> GlyphMesh;

	/** 地面法阵 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot")
	TObjectPtr<UStaticMeshComponent> SigilMesh;

	/** 品质光柱（魔法以上） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot")
	TObjectPtr<UStaticMeshComponent> PillarMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot")
	TObjectPtr<UPointLightComponent> GlowLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot")
	TObjectPtr<UWidgetComponent> LabelWidgetComp;

	// ==================== 资产（默认值在构造函数里按路径加载，蓝图可覆盖） ====================

	UPROPERTY(EditDefaultsOnly, Category = "Loot|Assets")
	TMap<ELootGlyph, TObjectPtr<UStaticMesh>> GlyphMeshes;

	UPROPERTY(EditDefaultsOnly, Category = "Loot|Assets")
	TObjectPtr<UMaterialInterface> GlyphMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Loot|Assets")
	TObjectPtr<UMaterialInterface> SigilMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Loot|Assets")
	TObjectPtr<UMaterialInterface> PillarMaterial;

	/** 落地音效（普通 / 魔法） */
	UPROPERTY(EditDefaultsOnly, Category = "Loot|Assets")
	TObjectPtr<USoundBase> LandSound;

	/** 落地音效（稀有及以上） */
	UPROPERTY(EditDefaultsOnly, Category = "Loot|Assets")
	TObjectPtr<USoundBase> RareLandSound;

	UPROPERTY(EditDefaultsOnly, Category = "Loot|Assets")
	TObjectPtr<USoundBase> PickupSound;

	/** 背包满拾取失败 */
	UPROPERTY(EditDefaultsOnly, Category = "Loot|Assets")
	TObjectPtr<USoundBase> DenySound;

	/** 可选自定义地面名牌 WBP（留空时自动用 C++ 创建带底框与品质色的中文名牌） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Loot|UI")
	TSubclassOf<UUserWidget> CustomLabelWidgetClass;

	// ==================== 外观与动画参数 ====================

	/** 符号模型最长边尺寸（cm），所有符号统一到这个大小 */
	UPROPERTY(EditDefaultsOnly, Category = "Loot|Visual", meta = (ClampMin = "10.0"))
	float GlyphSize = 58.0f;

	/** 悬浮时模型底部离地高度（cm） */
	UPROPERTY(EditDefaultsOnly, Category = "Loot|Visual", meta = (ClampMin = "0.0"))
	float HoverClearance = 18.0f;

	/** 抛物线飞行时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot|Motion")
	float LaunchDuration = 0.62f;

	/** 抛物线最高点高度（cm，InitializeLoot 传入的值优先） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot|Motion")
	float LaunchArcHeight = 110.0f;

	/** 落地到稳定悬浮的时长（秒） */
	UPROPERTY(EditDefaultsOnly, Category = "Loot|Motion")
	float SettleDuration = 0.75f;

	/** 悬浮自转速度（度/秒） */
	UPROPERTY(EditDefaultsOnly, Category = "Loot|Motion")
	float IdleSpinSpeed = 52.0f;

	/** 悬浮上下浮动幅度（cm） */
	UPROPERTY(EditDefaultsOnly, Category = "Loot|Motion")
	float BobAmplitude = 4.5f;

	/** 拾取（原地升华）时长（秒） */
	UPROPERTY(EditDefaultsOnly, Category = "Loot|Motion")
	float CollectDuration = 0.5f;

	/** 金币是否在玩家靠近时自动拾取（正常金币走金币球，这里只是兜底） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot|Pickup")
	bool bAutoPickupGold = true;

	/** 金币自动拾取半径（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Loot|Pickup")
	float AutoPickupRadius = 150.0f;

	/** 解析要生成的掉落物类：Override 为空或就是本基类时，使用 Project Settings > Game > Loot 里配置的通用掉落物蓝图 */
	static UClass* ResolvePickupClass(UClass* Override = nullptr);

	/** 计算掉落物地面落点：沿射线向下检测地面，自动忽略角色/Pawn、其附着物体、物理体与已有掉落物 */
	static FVector FindGroundPoint(const UObject* WorldContext, const FVector& Origin, float AngleRad, float Radius, const AActor* IgnoredActor = nullptr, float FallbackZOffset = -35.0f);

	/** 按道具底材决定符号模型 */
	static ELootGlyph ResolveGlyph(const UObject* WorldContext, const FLootDropResult& Result);

	/** 初始化掉落数据并启动抛出动画 */
	UFUNCTION(BlueprintCallable, Category = "Loot")
	void InitializeLoot(const FLootDropResult& InDropResult, const FVector& InStartLocation, const FVector& InTargetLocation, float InArcHeight = 110.0f);

	/** 尝试由指定 Pawn 拾取（装备放入 PlayerController 的 UInventoryGridComponent） */
	UFUNCTION(BlueprintCallable, Category = "Loot")
	bool TryPickupBy(APawn* Picker);

	UFUNCTION(BlueprintPure, Category = "Loot")
	const FLootDropResult& GetDropResult() const { return DropResult; }

	UFUNCTION(BlueprintPure, Category = "Loot")
	bool HasLanded() const { return bHasLanded; }

	UFUNCTION(BlueprintPure, Category = "Loot")
	bool IsPickedUp() const { return bPickedUp; }

	UFUNCTION(BlueprintPure, Category = "Loot")
	FString GetDisplayLabelText() const;

	UFUNCTION(BlueprintPure, Category = "Loot")
	FLinearColor GetDisplayColor() const;

	/** 蓝图扩展事件 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Loot")
	void OnLootInitialized(const FLootDropResult& Result);

	UFUNCTION(BlueprintImplementableEvent, Category = "Loot")
	void OnLootLanded(const FLootDropResult& Result);

	UFUNCTION(BlueprintImplementableEvent, Category = "Loot")
	void OnLootPickedUp(APawn* Picker, const FLootDropResult& Result);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	virtual void NotifyActorOnClicked(FKey ButtonPressed = EKeys::LeftMouseButton) override;

private:
	enum class EPhase : uint8 { Launch, Settle, Idle, Collect };

	void SetupVisuals();
	void SetupLabelWidget();
	void TickLaunch(float DeltaTime);
	void TickSettle(float DeltaTime);
	void TickIdle(float DeltaTime);
	void TickCollect(float DeltaTime);
	void UpdateFocus(float DeltaTime);
	void ApplyCommon(float DeltaTime);
	void BeginLanding();
	void BeginCollect();
	void PlayDeny();
	void SetLabelOpacity(float Alpha);
	UInventoryGridComponent* FindOrCreatePlayerBag(APawn* Picker) const;

	UPROPERTY(BlueprintReadOnly, Category = "Loot", meta = (AllowPrivateAccess = "true"))
	FLootDropResult DropResult;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlyphMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SigilMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PillarMID = nullptr;

	EPhase Phase = EPhase::Launch;
	float PhaseTime = 0.0f;
	float TotalTime = 0.0f;
	bool bHasLanded = false;
	bool bPickedUp = false;

	// 落点与飞行
	FVector StartLoc = FVector::ZeroVector;
	FVector GroundLoc = FVector::ZeroVector;
	float TravelYaw = 0.0f;
	float TumbleTurns = 1.0f;

	// 模型尺寸（已按 GlyphSize 缩放）
	float GlyphScale = 1.0f;
	float GlyphHalfHeight = 29.0f;
	float GlyphHoverZ = 50.0f;

	// 悬浮状态
	float SpinYaw = 0.0f;
	float SpinRate = 0.0f;
	float BobPhase = 0.0f;
	float FocusAlpha = 0.0f;
	float DenyTime = -1.0f;
	float LabelAlpha = -1.0f;

	// 品质相关
	FLinearColor AccentColor = FLinearColor(1.0f, 0.72f, 0.28f);
	float PillarHeight = 0.0f;
	float SigilBaseScale = 1.0f;
	float LightBase = 6.0f;

	// 最近一帧写给模型的姿态（拾取动画从这里接续）
	FVector GlyphOffset = FVector::ZeroVector;
	FRotator GlyphRot = FRotator::ZeroRotator;
	FVector GlyphScale3D = FVector::OneVector;
};
