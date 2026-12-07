#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "MonsterAnimInstance.generated.h"

class UBlendSpace;
class UAnimSequence;

/**
 * 小怪动画蓝图的父类：算好移动速度和相对朝向的移动方向，动画蓝图里接到二维混合空间（方向 × 速度）。
 * SkeletonArmy 的动作都是原地动作，横移 / 后退 / 跑步靠混合空间按方向切换。
 */
UCLASS()
class BASIC_TPS_API UMonsterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** 水平速度（cm/s） */
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	float Speed = 0.0f;

	/** 移动方向相对身体朝向的角度：0 前，90 右，-90 左，±180 后 */
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion")
	float Direction = 0.0f;

	/**
	 * 编辑器脚本用：把混合空间设成 X = Direction（-180～180，循环）、Y = Speed（0～MaxSpeed），
	 * 清空原有采样后按顺序加入采样（Anims[i] 放在 Points[i]，播放速度 Rates[i]）。Python 读写不了混合空间的这些受保护属性。
	 */
	UFUNCTION(BlueprintCallable, Category = "Monster|Editor")
	static int32 SetupLocomotionBlendSpace(UBlendSpace* BlendSpace, float MaxSpeed, const TArray<UAnimSequence*>& Anims,
		const TArray<FVector2D>& Points, const TArray<float>& Rates);

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
};
