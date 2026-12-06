#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "ExpOrbTrailComponent.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;

struct FExpOrbTrailSample
{
	FVector Position = FVector::ZeroVector;
	float Timestamp = 0.0f;
};

/**
 * 轻量面向相机的能量拖尾组件（无需额外插件）。
 * 通过 ring-buffer 采样世界空间轨迹并在 SceneProxy 中实时生成面向视角的渐细光带，
 * 用于经验球抛射与磁吸冲刺阶段的丝滑彗星尾迹。
 */
UCLASS(ClassGroup = (Loot), meta = (BlueprintSpawnableComponent))
class BASIC_TPS_API UExpOrbTrailComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UExpOrbTrailComponent();

	/** 拖尾材质（推荐 Additive Unlit，使用 U=0(头)->1(尾)、V=0..1(宽) 与 VertexColor） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	TObjectPtr<UMaterialInterface> TrailMaterial = nullptr;

	/** 头部基准宽度（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail", meta = (ClampMin = "1.0"))
	float BaseWidth = 16.0f;

	/** 轨迹节点存续时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail", meta = (ClampMin = "0.05"))
	float TrailLifetime = 0.28f;

	/** 采样最小间距（cm），越小弧线越平滑 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail", meta = (ClampMin = "0.5"))
	float MinVertexDistance = 4.5f;

	/** 最大采样点数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail", meta = (ClampMin = "4", ClampMax = "64"))
	int32 MaxSamples = 28;

	/** 拖尾颜色（驱动 VertexColor） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail")
	FLinearColor TrailColor = FLinearColor(0.12f, 0.95f, 0.78f, 1.0f);

	/** 动态宽度/亮度倍率（悬停时低调，吸附冲刺时拉满） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trail", meta = (ClampMin = "0.0"))
	float TrailIntensity = 0.6f;

	void SetEmitting(bool bInEmit) { bEmitSamples = bInEmit; }
	void SetTrailColor(const FLinearColor& InColor) { TrailColor = InColor; }
	void SetTrailIntensity(float InIntensity) { TrailIntensity = FMath::Max(0.0f, InIntensity); }
	void ResetTrail(const FVector& InitialLocation);

	// UPrimitiveComponent interface
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	virtual int32 GetNumMaterials() const override { return 1; }
	virtual UMaterialInterface* GetMaterial(int32 ElementIndex) const override;
	virtual void SetMaterial(int32 ElementIndex, UMaterialInterface* Material) override;
	virtual void GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool bGetDebugMaterials = false) const override;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void PushRenderDataToProxy();

	TArray<FExpOrbTrailSample> Samples;
	FBox CachedWorldBounds = FBox(ForceInit);
	bool bEmitSamples = true;
};
