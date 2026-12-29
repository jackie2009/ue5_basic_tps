#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FoliageOcclusionComponent.generated.h"

class UMaterialParameterCollection;

/**
 * 植被/树叶视线镂空组件：
 * 每帧在相机更新之后将当前相机位置与主角胸口位置写入全局 MPC，
 * 供树叶 Masked 母材质执行「相机近距淡出 + 相机→主角视线通道 DitherTemporalAA 镂空」。
 * 表现参数（半径、柔和度、淡出距离等）直接保存在 MPC 资产中，不在 C++ 硬编码。
 */
UCLASS(ClassGroup = (Presentation), meta = (BlueprintSpawnableComponent))
class BASIC_TPS_API UFoliageOcclusionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFoliageOcclusionComponent();

	/** 全局材质参数集合（在角色蓝图中指定，如 MPC_FoliageOcclusion） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoliageOcclusion")
	TObjectPtr<UMaterialParameterCollection> OcclusionMPC = nullptr;

	/** 是否启用视线通道树叶淡出 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoliageOcclusion")
	bool bEnableOcclusion = true;

	/** 优先跟踪的胸口骨骼名（找不到时自动回退到 ActorLocation + ChestHeightOffset） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoliageOcclusion")
	FName ChestBoneName = TEXT("spine_02");

	/** 无胸口骨骼时的高度偏移（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FoliageOcclusion")
	float ChestHeightOffset = 42.0f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void PushOcclusionParams(bool bActive, const FVector& CameraLocation, const FVector& HeroChestLocation);
	bool ResolveCameraLocation(FVector& OutLocation) const;
	FVector ResolveHeroChestLocation() const;
};
