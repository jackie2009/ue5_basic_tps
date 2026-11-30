#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/ItemSystemTypes.h"
#include "WeaponFireEnchantComponent.generated.h"

class APawn;
class UEquipmentComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;

UENUM(BlueprintType)
enum class EWeaponFireFxMode : uint8
{
	/** C++ 分析网格轮廓，沿武器摆放多个火焰粒子（任意现成火焰 Niagara 都能用） */
	MeshProfile UMETA(DisplayName = "按轮廓摆放火焰"),
	/** 一个 Niagara 从网格表面采样发射（需要支持网格采样的 Niagara，见 SurfaceFireSystem） */
	SurfaceSampling UMETA(DisplayName = "Niagara 网格表面采样"),
};

/** 轮廓上的一个火焰点（网格组件局部空间，未缩放） */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FWeaponFirePoint
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WeaponFire")
	FVector Location = FVector::ZeroVector;

	/** 这个点覆盖的区域边长（cm） */
	UPROPERTY(BlueprintReadOnly, Category = "WeaponFire")
	float Size = 0.f;
};

/** 武器轮廓分析结果（网格组件局部空间） */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FWeaponFireProfile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WeaponFire")
	TArray<FWeaponFirePoint> Points;

	UPROPERTY(BlueprintReadOnly, Category = "WeaponFire")
	FVector Center = FVector::ZeroVector;

	/** 武器长轴方向（单位向量） */
	UPROPERTY(BlueprintReadOnly, Category = "WeaponFire")
	FVector MainAxis = FVector::ForwardVector;

	UPROPERTY(BlueprintReadOnly, Category = "WeaponFire")
	float Length = 0.f;

	/** 参与燃烧部分的表面积（cm²） */
	UPROPERTY(BlueprintReadOnly, Category = "WeaponFire")
	float SurfaceArea = 0.f;

	/** true = 读取了网格三角面；false = 网格数据不可读（打包且未开 Allow CPU Access），退化为包围盒 */
	UPROPERTY(BlueprintReadOnly, Category = "WeaponFire")
	bool bFromGeometry = false;
};

USTRUCT(BlueprintType)
struct BASIC_TPS_API FWeaponFireProfileSettings
{
	GENERATED_BODY()

	/** 沿武器长轴大约切多少格（越大火焰点越密） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponFire", meta = (ClampMin = "2", ClampMax = "40"))
	int32 PointsAlongLength = 9;

	/** 火焰点上限，超过时自动加大格子 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponFire", meta = (ClampMin = "1", ClampMax = "64"))
	int32 MaxPoints = 12;

	/** 表面随机采样数（只影响轮廓分析精度，不影响运行时开销） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponFire", meta = (ClampMin = "64", ClampMax = "16384"))
	int32 SurfaceSamples = 2048;

	/** 分析用的 LOD（低 LOD 轮廓差不多，面数少） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponFire", meta = (ClampMin = "0"))
	int32 LODIndex = 0;

	/** 刃部起止插槽：两个都存在时只让刃部燃烧，手柄不着火。留空则读取武器 Actor 的同名 FName 变量 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponFire")
	FName BladeStartSocket;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponFire")
	FName BladeEndSocket;

	/** 刃部区间向两端各延伸的比例（插槽通常不在刃尖） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponFire", meta = (ClampMin = "0", ClampMax = "1"))
	float BladeExtension = 0.15f;
};

/**
 * 暗黑2式元素武器外观：武器带“附加火焰伤害”时，整把武器按轮廓燃烧。
 * 挂在武器 Actor（BP_WeaponBase）上，自动找 StaticMesh / SkeletalMesh 中有资源且可见的那个网格。
 * 默认跟随持有者装备栏（控制器上的 UEquipmentComponent）对应槽位的词缀开关，纯表现，不参与战斗计算。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent, DisplayName = "Weapon Fire Enchant"))
class BASIC_TPS_API UWeaponFireEnchantComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWeaponFireEnchantComponent();

	// ---------------- 开关
	/** 根据持有者装备栏里该槽位道具的词缀自动开关（远程武器等不需要的子类关掉） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Trigger")
	bool bSyncWithEquipment = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Trigger", meta = (EditCondition = "bSyncWithEquipment"))
	EEquipSlot EquipSlot = EEquipSlot::MainHand;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Trigger", meta = (EditCondition = "bSyncWithEquipment"))
	EItemAffixAttr TrackedAffix = EItemAffixAttr::ElementFire;

	/** 词缀数值达到这个值时火焰最旺 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Trigger", meta = (ClampMin = "1"))
	float AffixValueForFullIntensity = 40.f;

	/** 有词缀时的最低强度（数值很小也要一眼看得出来） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Trigger", meta = (ClampMin = "0.05", ClampMax = "1"))
	float MinIntensity = 0.4f;

	/** 强制燃烧（怪物、测试用），优先于装备栏 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Trigger")
	bool bForceFire = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Trigger", meta = (ClampMin = "0", ClampMax = "1"))
	float ForcedIntensity = 1.f;

	// ---------------- 网格
	/** 指定网格组件名；None = 自动选可见、有资源、包围盒最大的网格 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Mesh")
	FName TargetMeshName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Mesh")
	FWeaponFireProfileSettings ProfileSettings;

	// ---------------- 粒子
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|FX")
	EWeaponFireFxMode Mode = EWeaponFireFxMode::MeshProfile;

	/**
	 * MeshProfile 模式：每个火焰点生成一个该系统。
	 * Niagara 的 Sprite 大小不受组件缩放影响，系统必须用 float User 参数 FireScale 乘到 Sprite Size 上（NS_WeaponFire 已接好），
	 * 否则火焰大小调不动。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|FX")
	TSoftObjectPtr<UNiagaraSystem> FireSystem;

	/** FireSystem 在 User.FireScale = 1 时的火焰宽度（cm）。NS_WeaponFire 为 125 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|FX", meta = (ClampMin = "1"))
	float FireSystemReferenceSize = 125.f;

	/** 每团火焰宽度 / 火焰点间距。>1 时相邻火焰重叠连成一片，调小火焰更贴武器 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|FX", meta = (ClampMin = "0.05"))
	float FireSizeScale = 1.5f;

	/** 火焰始终朝世界上方，不随挥砍翻转 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|FX")
	bool bFireUpright = true;

	/**
	 * SurfaceSampling 模式的 Niagara。需要的 User 参数（名字可改）：
	 * Static Mesh 数据接口 StaticMeshParam、Skeletal Mesh 数据接口 SkeletalMeshParam、bool IsSkeletalMesh、float SpawnRate。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|FX")
	TSoftObjectPtr<UNiagaraSystem> SurfaceFireSystem;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|FX")
	FName StaticMeshParam = TEXT("WeaponStaticMesh");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|FX")
	FName SkeletalMeshParam = TEXT("WeaponSkeletalMesh");

	/** SurfaceSampling 模式：每平方米表面每秒发射数（乘强度后写入 User.SpawnRate） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|FX", meta = (ClampMin = "0"))
	float SurfaceSpawnRatePerSquareMeter = 1500.f;

	/** 写入所有火焰 Niagara 的 User.FireColor */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|FX")
	FLinearColor FireColor = FLinearColor(1.f, 0.42f, 0.08f);

	// ---------------- 发光
	/** 可选：叠加到武器上的发光材质（Overlay Material），会收到 Intensity / FireColor 参数 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Glow")
	TObjectPtr<UMaterialInterface> OverlayMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Glow")
	bool bAddLight = true;

	/** 强度 1 时的亮度（坎德拉） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Glow", meta = (EditCondition = "bAddLight", ClampMin = "0"))
	float LightIntensity = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Glow", meta = (EditCondition = "bAddLight", ClampMin = "0", ClampMax = "1"))
	float LightFlicker = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WeaponFire|Glow", meta = (EditCondition = "bAddLight", ClampMin = "0"))
	float LightFlickerSpeed = 9.f;

	// ---------------- 接口
	/** 重新读取装备栏 / 强制开关并更新表现 */
	UFUNCTION(BlueprintCallable, Category = "WeaponFire")
	void RefreshFire();

	/** 网格换了资源后调用，重新分析轮廓 */
	UFUNCTION(BlueprintCallable, Category = "WeaponFire")
	void RebuildFire();

	UFUNCTION(BlueprintCallable, Category = "WeaponFire")
	void SetForcedFire(bool bEnable, float Intensity = 1.f);

	UFUNCTION(BlueprintPure, Category = "WeaponFire")
	bool IsFireActive() const { return CurrentIntensity > 0.f; }

	UFUNCTION(BlueprintPure, Category = "WeaponFire")
	float GetFireIntensity() const { return CurrentIntensity; }

	UFUNCTION(BlueprintPure, Category = "WeaponFire")
	FWeaponFireProfile GetFireProfile() const { return Profile; }

	/** 道具实例上某个属性的词缀合计（随机词缀 + 固定额外属性） */
	UFUNCTION(BlueprintPure, Category = "WeaponFire")
	static int32 GetItemAffixValue(const FItemInstance& Item, EItemAffixAttr Attr);

	/** 分析网格组件的燃烧轮廓 */
	UFUNCTION(BlueprintCallable, Category = "WeaponFire")
	static bool BuildFireProfile(const UMeshComponent* Mesh, const FWeaponFireProfileSettings& Settings, FWeaponFireProfile& OutProfile);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UFUNCTION()
	void HandleEquipmentChanged();

	void TryBindEquipment();
	float ComputeTargetIntensity() const;
	void ApplyIntensity(float Intensity);
	UMeshComponent* FindTargetMesh() const;
	FWeaponFireProfileSettings ResolveProfileSettings() const;
	void SpawnFx(UMeshComponent* Mesh);
	void UpdateFxParams();
	void DestroyFx();

	FWeaponFireProfile Profile;
	float CurrentIntensity = 0.f;
	float FlickerSeed = 0.f;
	FTimerHandle BindTimer;

	TWeakObjectPtr<UEquipmentComponent> BoundEquipment;
	TWeakObjectPtr<UMeshComponent> ActiveMesh;
	TWeakObjectPtr<const UObject> ActiveMeshAsset;
	TWeakObjectPtr<UMaterialInterface> PreviousOverlay;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> FxComponents;

	/** 与 FxComponents 一一对应：强度 1 时的世界缩放 */
	TArray<float> FxBaseScale;

	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> OverlayInstance;
};
