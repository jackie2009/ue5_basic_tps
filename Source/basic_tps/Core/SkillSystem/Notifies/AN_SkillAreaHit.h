#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AN_SkillAreaHit.generated.h"

/**
 * 技能范围命中（跳斩落地等）：在角色前方 ForwardOffset 处、半径 Radius 内的敌人各打一下，
 * 伤害按当前技能逻辑蓝图（技能倍率%、元素状态）结算。英雄打中至少一个时获得 RageOnHit 怒气（只加一次）。
 */
UCLASS(meta = (DisplayName = "技能范围命中"))
class BASIC_TPS_API UAN_SkillAreaHit : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "AreaHit", meta = (ClampMin = "10", DisplayName = "半径"))
	float Radius = 200.0f;

	UPROPERTY(EditAnywhere, Category = "AreaHit", meta = (DisplayName = "圆心前移"))
	float ForwardOffset = 60.0f;

	UPROPERTY(EditAnywhere, Category = "AreaHit", meta = (ClampMin = "0", DisplayName = "命中得怒气"))
	float RageOnHit = 0.5f;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override { return TEXT("范围命中"); }
};
