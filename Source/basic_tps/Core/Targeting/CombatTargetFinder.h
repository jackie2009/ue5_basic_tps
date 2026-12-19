#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CombatTargetFinder.generated.h"

class ACombatCharacter;

/**
 * 技能用的通用"最优目标查找"：以施法者为原点，在 距离 + 左右夹角 范围内挑一个敌对存活角色。
 * 挑选规则只在 ScoreTarget 里一处定义（主角朝向 0.6 + 距离 0.3 + 镜头朝向 0.1）。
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

	/** 与原索敌规则一致，但允许单次指定朝向和距离权重；镜头权重仍为 0.1。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Targeting", meta = (DefaultToSelf = "Source", AutoCreateRefTerm = "Ignore"))
	static ACombatCharacter* FindBestHostileInConeWeighted(ACombatCharacter* Source, float MaxDistance, float HalfAngleDegrees,
		FVector Forward, const TSet<AActor*>& Ignore, float AngleWeight = 0.6f, float DistanceWeight = 0.3f);

	/** 从调用者提供的候选 Actor 中按相同的范围、视线和权重选目标；调用者负责敌我和存活过滤。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Targeting", meta = (AutoCreateRefTerm = "Candidates"))
	static AActor* FindBestCandidateInConeWeighted(AActor* Source, const TArray<AActor*>& Candidates,
		float MaxDistance, float HalfAngleDegrees, FVector Forward, float AngleWeight = 0.6f, float DistanceWeight = 0.3f);

	/**
	 * 候选目标评分，越低越优。权重：主角朝向重合度 0.6 + 敌人距离 0.3 + 镜头朝向重合度 0.1。
	 * @param DistanceRatio     距离 / 最大距离，0~1
	 * @param AngleRatio        偏离主角/施法朝向的角度 / 半角，0~1
	 * @param CameraAngleRatio  偏离镜头朝向的角度 / 180°，0~1（无本地玩家镜头时传 0）
	 */
	UFUNCTION(BlueprintPure, Category = "Combat|Targeting")
	static float ScoreTarget(float DistanceRatio, float AngleRatio, float CameraAngleRatio = 0.0f);

	/** 目标是否落在 水平距离 MaxDistance、偏离朝向 HalfAngleDegrees 之内；输出实际距离与偏角 */
	static bool IsInCone(const FVector& Origin, const FVector& Forward, const FVector& TargetLocation,
		float MaxDistance, float HalfAngleDegrees, float& OutDistance, float& OutAngleDegrees);
};
