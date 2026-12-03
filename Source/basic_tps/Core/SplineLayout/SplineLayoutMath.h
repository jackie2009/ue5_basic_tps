#pragma once

#include "CoreMinimal.h"
#include "SplineLayoutTypes.h"

/** 端点容差：0.1 mm。起点附近的负误差算在内，距离 >= 样条长度的实例不生成，也不夹到终点。 */
namespace SplineLayoutMath
{
	inline constexpr float DistanceToleranceCm = 0.01f;
	inline constexpr int32 AbsoluteMaxInstances = 100000;

	enum class EBuildStatus : uint8
	{
		Ok,
		InvalidTemplateLength,
		InvalidSplineLength,
		ElementOutOfRange,
		ExceedsMaxInstances,
		NumericalError
	};

	struct FPlacement
	{
		int32 ElementIndex = INDEX_NONE;
		int32 RepeatIndex = 0;
		float Distance = 0.f;
	};

	struct FDistanceBuild
	{
		EBuildStatus Status = EBuildStatus::Ok;
		FString Error;
		TArray<FPlacement> Placements;
		int32 FullCycleCount = 0;
		float RemainderCm = 0.f;
	};

	struct FSplineLayoutFrame
	{
		FVector Position = FVector::ZeroVector;
		FVector Forward = FVector::ForwardVector;
		FVector Right = FVector::RightVector;
		FVector Up = FVector::UpVector;
		FQuat PathRotation = FQuat::Identity;
		bool bUsedFallback = false;
	};

	struct FMappedInstance
	{
		int32 ElementIndex = INDEX_NONE;
		int32 RepeatIndex = 0;
		float Distance = 0.f;
		FTransform WorldTransform = FTransform::Identity;
		bool bUsedFallback = false;
	};

	struct FPathSample
	{
		FVector Position = FVector::ZeroVector;
		FVector Tangent = FVector::ForwardVector;
		FQuat Rotation = FQuat::Identity;
	};

	FDistanceBuild BuildDistances(float TemplateLengthCm, float SplineLengthCm, ESplineLayoutLengthMode Mode, int32 MaxInstances, const TArray<float>& ElementX);

	bool BuildYawOnlyFrame(const FVector& Position, FVector Tangent, const FVector& FallbackForward, FSplineLayoutFrame& OutFrame);
	bool BuildFullSplineFrame(const FVector& Position, FVector Forward, FVector Up, const FVector& FallbackForward, FSplineLayoutFrame& OutFrame);

	FTransform MakeMappedTransform(const FSplineLayoutFrame& Frame, const FVector& TemplateLocation, const FQuat& SourceRotation, const FVector& SourceScale, bool bFollowRotation);

	bool HasUnrepresentableShear(const FTransform& Transform);
	bool IsUnitScale(const FVector& Scale);

	/** Sampler 返回 false 表示这个距离采不到。任一实例出现 NaN 时整次失败，调用方必须保留上一份结果。 */
	FDistanceBuild BuildMappedInstances(
		const TArray<FSplineLayoutElement>& Elements,
		float TemplateLengthCm,
		float SplineLengthCm,
		ESplineLayoutLengthMode Mode,
		ESplineLayoutOrientationMode Orientation,
		bool bFollowRotation,
		int32 MaxInstances,
		const FVector& InitialFallbackForward,
		const TFunctionRef<bool(float Distance, FPathSample& OutSample)>& Sampler,
		TArray<FMappedInstance>& OutInstances);
}
