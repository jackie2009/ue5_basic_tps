#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HeroFacingComponent.generated.h"

class AHeroCharacter;

/**
 * 英雄朝向控制组件（待机自由环视 + 非待机对齐相机）：
 * - 待机静止时关闭控制器强制 Yaw 旋转，旋转鼠标仅旋转镜头、人物保持站立不动，方便观察环境与角色正面；
 * - 一旦发生移动、跳跃/滞空、攻击、技能、闪避等非待机行为，快速平滑对齐相机朝向，并在对齐后严格保持与相机一致；
 * - 回到待机静止后立即恢复自由环视。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class BASIC_TPS_API UHeroFacingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHeroFacingComponent();

	/** 是否启用待机自由环视（关闭时退回传统的全程绑定控制器 Yaw） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Facing")
	bool bEnableIdleFreeOrbit = true;

	/** 从待机切入行动时对齐相机朝向的角速度（度/秒；1200°/s 约 0.15 秒完成 180° 转身） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Facing", meta = (ClampMin = "180.0", ClampMax = "3600.0"))
	float AlignTurnSpeedDegPerSec = 1200.0f;

	/** 夹角小于该阈值（度）后视为已对齐，持续行动期间严格同步相机朝向 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Facing", meta = (ClampMin = "0.1", ClampMax = "15.0"))
	float AlignSnapThresholdDeg = 1.5f;

	/** 瞬发非待机动作触发时请求转向相机（如起跳、施放技能/攻击，确保无蒙太奇动作也会对齐） */
	UFUNCTION(BlueprintCallable, Category = "Facing")
	void NotifyActionTriggered();

	/** 当前是否处于待机自由环视（人物不跟随镜头转向） */
	UFUNCTION(BlueprintPure, Category = "Facing")
	bool IsIdleFreeOrbiting() const { return bEnableIdleFreeOrbit && !bAligningActive; }

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool ShouldAlignToCamera(const AHeroCharacter* Hero) const;
	bool HasActiveActionMontage(const AHeroCharacter* Hero) const;

	bool bAligningActive = false;
	bool bAlignedToCamera = false;
	float PendingActionAlignTime = 0.0f;
};
