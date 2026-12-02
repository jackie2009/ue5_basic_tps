#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_LeapToAim.generated.h"

/**
 * 跳向准星落点（跳斩）：通知开始时取准星指向的地面点（最远 MaxDistance，可以是空地，用来撤离或换位），
 * 通知期间沿弧线把角色移过去，结束时落地。期间角色无敌（State.Invulnerable）。
 * 非玩家（AI）没有准星时，跳向当前技能目标；没有目标就向前跳 FallbackDistance。
 * 蒙太奇里同一段要配 DisableRootMotion，避免动画根运动和弧线位移打架。
 */
UCLASS(meta = (DisplayName = "跳向准星落点"))
class BASIC_TPS_API UANS_LeapToAim : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Leap", meta = (ClampMin = "100", DisplayName = "最远距离"))
	float MaxDistance = 1000.0f;

	UPROPERTY(EditAnywhere, Category = "Leap", meta = (ClampMin = "0", DisplayName = "弧线高度"))
	float ArcHeight = 160.0f;

	UPROPERTY(EditAnywhere, Category = "Leap", meta = (ClampMin = "0", DisplayName = "没有准星时向前跳"))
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
		FVector Start = FVector::ZeroVector;
		FVector Target = FVector::ZeroVector;
		float Elapsed = 0.0f;
		float Duration = 0.1f;
	};
	/** 通知对象被同一蒙太奇的所有实例共用，按网格分开记状态 */
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, FLeapState> States;

	FVector ResolveTarget(class ACharacter* Owner) const;
};
