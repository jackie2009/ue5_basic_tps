#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ANS_SkillChannel.generated.h"

/**
 * 按住持续释放（旋风斩）：放在蒙太奇的循环段（Loop 段自己接自己）上。
 * - 每 TickInterval 秒对身边 Radius 内的敌人各打一下（伤害按技能逻辑蓝图结算，带元素状态），
 *   每次至少打中一个时获得 RagePerTick 怒气（不管打中几个，防止怪多时刷怒）。
 * - 第一下的体力在释放时按技能表扣过；之后每下扣 StaminaPerTick，体力进入无力区就停。
 * - 松开这个技能槽的按键（英雄）就跳到 EndSection 收招；AI 没有按键，转一圈就收。
 * - SpinDegreesPerSecond > 0 时在循环期间让模型原地转圈（没有旋风斩动作时的占位，找到动作后设 0）。
 */
UCLASS(meta = (DisplayName = "按住持续释放"))
class BASIC_TPS_API UANS_SkillChannel : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Channel", meta = (ClampMin = "0.1", DisplayName = "判定间隔(秒)"))
	float TickInterval = 0.5f;

	UPROPERTY(EditAnywhere, Category = "Channel", meta = (ClampMin = "0", DisplayName = "每下体力"))
	int32 StaminaPerTick = 8;

	UPROPERTY(EditAnywhere, Category = "Channel", meta = (ClampMin = "10", DisplayName = "半径"))
	float Radius = 250.0f;

	UPROPERTY(EditAnywhere, Category = "Channel", meta = (ClampMin = "0", DisplayName = "每下最多怒气"))
	float RagePerTick = 0.1f;

	UPROPERTY(EditAnywhere, Category = "Channel", meta = (DisplayName = "循环段名"))
	FName LoopSection = TEXT("Loop");

	UPROPERTY(EditAnywhere, Category = "Channel", meta = (DisplayName = "收招段名"))
	FName EndSection = TEXT("End");

	UPROPERTY(EditAnywhere, Category = "Channel", meta = (ClampMin = "0", DisplayName = "占位转圈速度(度/秒)"))
	float SpinDegreesPerSecond = 720.0f;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override { return TEXT("按住持续释放"); }

private:
	struct FChannelState
	{
		float TimeToNextTick = 0.0f;
		bool bFirstTickPaid = true;   // 第一下的体力释放时已扣
		bool bEnding = false;
		FRotator BaseMeshRotation = FRotator::ZeroRotator;
		float SpinYaw = 0.0f;
	};
	/** 通知对象被同一蒙太奇的所有实例共用，按网格分开记状态；循环段绕回时会 End 再 Begin，状态要跨过去 */
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, FChannelState> States;

	void StopChannel(USkeletalMeshComponent* MeshComp, class UAnimMontage* Montage, FChannelState& S) const;
	void Cleanup(USkeletalMeshComponent* MeshComp);
};
