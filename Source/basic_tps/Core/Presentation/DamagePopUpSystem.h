#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "DamagePopUpSystem.generated.h"

class ACombatCharacter;
class UFont;
class UImage;
class UOverlay;
class UTextBlock;
class UTexture2D;
struct FCombatResult;

/** 中世纪写实 3D 受伤飘字视觉样式 */
UENUM(BlueprintType)
enum class EDamagePopUpStyle : uint8
{
	PhysicalNormal	UMETA(DisplayName = "普通物理（暖象牙白）"),
	Critical		UMETA(DisplayName = "暴击（古熔金 + 砸弹停顿 + 斩击微光）"),
	BurnDoT			UMETA(DisplayName = "火焰灼烧（余烬橘红，小字慢飘）"),
	Ice				UMETA(DisplayName = "冰霜伤害（寒霜青白）"),
	Lightning		UMETA(DisplayName = "闪电直伤（苍银蓝）"),
	LightningChain	UMETA(DisplayName = "闪电连锁（淡银蓝，次跳小字）"),
	PlayerHurt		UMETA(DisplayName = "玩家受击（暗铁锈血红）"),
	Blocked			UMETA(DisplayName = "盾牌格挡（暗钢灰）"),
	GoldPickup		UMETA(DisplayName = "金币拾取（皇家亮金 +xxx 金币 上浮淡出）")
};

/** 伤害飘字全局外观配置（Project Settings > Game > Damage PopUp） */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Damage PopUp"))
class BASIC_TPS_API UDamagePopUpSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 中世纪衬线体字体资产（含 Bold / Black 字重）；留空时回退引擎默认字体 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Appearance", meta = (DisplayName = "伤害飘字字体"))
	TSoftObjectPtr<UFont> DamageFont =
		TSoftObjectPtr<UFont>(FSoftObjectPath(TEXT("/Game/UI/Fonts/F_MedievalDamage.F_MedievalDamage")));

	/** 启用 C++ 写实伤害飘字 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Appearance", meta = (DisplayName = "启用伤害飘字"))
	bool bEnableDamageNumbers = true;

	/** 暴击时在数字背后叠加一层暗金横向斩击微光（0.26s 闪现消散） */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Appearance", meta = (DisplayName = "暴击背后微光底纹"))
	bool bEnableCritBackGlow = true;

	/** 全局飘字缩放系数 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Appearance", meta = (DisplayName = "全局缩放", ClampMin = "0.5", ClampMax = "2.5"))
	float GlobalScale = 1.0f;

	static const UDamagePopUpSettings* Get() { return GetDefault<UDamagePopUpSettings>(); }
};

/** 单条 Screen-Space 中世纪写实飘字控件（由 UDamagePopUpSubsystem 自动创建与回收） */
UCLASS()
class BASIC_TPS_API UDamagePopUpWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void InitPopUp(const FVector& InWorldAnchor, int32 InAmount, EDamagePopUpStyle InStyle, UFont* InFont, UTexture2D* InCritGlowTex);

	EDamagePopUpStyle GetStyle() const { return Style; }
	int32 GetAmount() const { return Amount; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void ApplyStyleVisuals();
	void UpdateMotionAndProjection();

	UPROPERTY(Transient)
	TObjectPtr<UOverlay> RootOverlay = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UImage> CritGlowImage = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DamageText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UFont> CachedFont = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> CachedCritGlowTex = nullptr;

	FVector WorldAnchor = FVector::ZeroVector;
	int32 Amount = 0;
	EDamagePopUpStyle Style = EDamagePopUpStyle::PhysicalNormal;

	float Elapsed = 0.0f;
	float Duration = 0.65f;
	float BaseFontSize = 24.0f;
	float DriftDirX = 1.0f;
	float DriftSpeedX = 34.0f;
	float PeakRiseY = 52.0f;
	FLinearColor PrimaryColor = FLinearColor::White;
	FLinearColor ImpactFlashColor = FLinearColor::White;
	bool bInitialized = false;
};

/**
 * 写实中世纪伤害飘字世界子系统：
 * - 统一承接 CombatComponent::HandleHurt 的伤害结果（支持暴击、三元素、灼烧 DoT、连锁、玩家受击、格挡）
 * - 使用 Screen-Space 实时 3D→2D 投影与真实 ZOrder 分层（暴击 Z=10 永远压在普通白字前面）
 * - 提供 PIE 调试命令：Combat.TestDamagePopUp [all|crit|normal|burn|ice|lightning|player|block]
 */
UCLASS()
class BASIC_TPS_API UDamagePopUpSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 根据本次伤害结算结果自动推导样式与 3D 锚点并弹出飘字 */
	static void SpawnFromCombatResult(ACombatCharacter* Victim, const FCombatResult& Result, const FVector& HitLocation = FVector::ZeroVector);

	/** 手动在指定世界坐标弹出一条伤害数字（蓝图 / 调试命令可用） */
	UFUNCTION(BlueprintCallable, Category = "Combat|UI", meta = (WorldContext = "WorldContext"))
	static UDamagePopUpWidget* SpawnDamagePopUp(const UObject* WorldContext, const FVector& WorldLocation, int32 Amount, EDamagePopUpStyle Style);

	/** 在指定世界坐标弹出“+xxx 金币”上浮淡出飘字（不受伤害数字开关影响） */
	UFUNCTION(BlueprintCallable, Category = "Loot|UI", meta = (WorldContext = "WorldContext"))
	static UDamagePopUpWidget* SpawnGoldPopUp(const UObject* WorldContext, const FVector& WorldLocation, int32 GoldAmount);

	/** 根据受击者阵营与 FCombatResult 决定飘字视觉样式（纯函数，便于测试） */
	static EDamagePopUpStyle ResolveStyle(const ACombatCharacter* Victim, const FCombatResult& Result);

	/** 获取样式对应的渲染层级 ZOrder（暴击最高，灼烧垫底） */
	static int32 GetZOrderForStyle(EDamagePopUpStyle Style);

	/** 编辑器辅助：从 SourceArt/Fonts/Cinzel-Bold.ttf 与 Cinzel-Black.ttf 生成 /Game/UI/Fonts/F_MedievalDamage 复合字体资产 */
	UFUNCTION(BlueprintCallable, Category = "Combat|UI|Editor")
	static bool ImportMedievalDamageFontAssets();

private:
	UDamagePopUpWidget* SpawnInternal(const FVector& WorldLocation, int32 Amount, EDamagePopUpStyle Style);
	UFont* GetOrLoadFont();
	UTexture2D* GetOrCreateCritGlowTexture();
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();

	UPROPERTY(Transient)
	TObjectPtr<UFont> CachedFont = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> CritGlowTexture = nullptr;

	bool bAttemptedFontLoad = false;
	IConsoleObject* TestPopUpCmd = nullptr;
};
