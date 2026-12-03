#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CombatTargetFinder.generated.h"

class ACombatCharacter;

/**
 * 技能用的通用"最优目标查找"：以施法者为原点，在 距离 + 左右夹角 范围内挑一个敌对存活角色。
 * 挑选规则只在 ScoreTarget 里一处定义，以后调整 距离/角度 的权重只改它。
 * 不依赖锁定目标，也不会转动角色（要不要转向由调用的技能蓝图自己决定）。
 */
UCLASS()
class BASIC_TPS_API UCombatTargetFinder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 在 Source 前方锥形范围内找最优敌对目标（分数最低者）。
	 * @param MaxDistance  最大距离（cm），按水平面上 Source 到目标中心的距离算
	 * @param HalfAngleDegrees  朝向左右各多少度（45 = 左右各 45°，总共 90°）；>= 180 不限角度
	 * @param Forward  朝向；零向量则用 Source 当前朝向（只取水平分量）
	 * @param Ignore  需要排除的角色
	 * @return 没有符合条件的目标返回空
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Targeting", meta = (DefaultToSelf = "Source", AutoCreateRefTerm = "Ignore"))
	static ACombatCharacter* FindBestHostileInCone(ACombatCharacter* Source, float MaxDistance, float HalfAngleDegrees,
		FVector Forward, const TSet<AActor*>& Ignore);

	/**
	 * 候选目标评分，越低越优。距离与角度的权重规则集中在这里：目前只看距离（最近的优先），
	 * 角度只在距离相同时拿来决胜；以后想让"更正对面前"的优先，调这里的两个权重即可。
	 * @param DistanceRatio  距离 / 最大距离，0~1
	 * @param AngleRatio  偏离朝向的角度 / 半角，0~1
	 */
	UFUNCTION(BlueprintPure, Category = "Combat|Targeting")
	static float ScoreTarget(float DistanceRatio, float AngleRatio);

	/** 目标是否落在 水平距离 MaxDistance、偏离朝向 HalfAngleDegrees 之内；输出实际距离与偏角 */
	static bool IsInCone(const FVector& Origin, const FVector& Forward, const FVector& TargetLocation,
		float MaxDistance, float HalfAngleDegrees, float& OutDistance, float& OutAngleDegrees);
};
