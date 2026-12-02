#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_LeapToAim.generated.h"

/**
 * 跳跃位移通知（跳斩等）：通知开始时读取当前技能蓝图（USkillLogicBase）的 LeapDirection、LeapDistance 与 LeapLaunchAngle，
 * 按弹射角度与通知时长反推抛物线初速度，用 LaunchCharacter 弹射角色（移动组件负责飞行、碰撞与落地），动画只需原地。
 * 滞空期间临时调整重力倍率，使角色按设定仰角起跳并正好在通知结束时落地。
 * 期间角色无敌（State.Invulnerable）。通知开头应对齐起跳动画的蹬地帧，结尾对齐落地帧。
 * 蒙太奇里同一段要配 DisableRootMotion，避免动画根运动覆盖弹射速度。
 */
UCLASS(meta = (DisplayName = "跳向准星落点"))
class BASIC_TPS_API UANS_LeapToAim : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Leap", meta = (ClampMin = "5", ClampMax = "85", DisplayName = "弹射角度（度）"))
	float LaunchAngle = 45.0f;

	UPROPERTY(EditAnywhere, Category = "Leap", meta = (ClampMin = "0", DisplayName = "默认跳跃距离（蓝图未设时）"))
	float FallbackDistance = 500.0f;

	UPROPERTY(EditAnywhere, Category = "Leap", meta = (DisplayName = "滞空无敌"))
	bool bInvulnerable = true;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override { return TEXT("跳向准星落点"); }

private:
	struct FLeapState
	{
		FVector Velocity = FVector::ZeroVector;
		float SavedGravityScale = 1.0f;
	};
	/** 通知对象被同一蒙太奇的所有实例共用，按网格分开记状态 */
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, FLeapState> States;

	FVector ResolveTarget(class ACharacter* Owner) const;
};
