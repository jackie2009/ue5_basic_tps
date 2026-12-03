#include "SplineLayoutMath.h"

namespace SplineLayoutMath
{
	namespace
	{
		bool IsUsableDirection(const FVector& Direction)
		{
			return Direction.SizeSquared() > KINDA_SMALL_NUMBER && !Direction.ContainsNaN();
		}

		FVector FlattenOrFallback(FVector Direction, const FVector& FallbackForward, bool& bUsedFallback)
		{
			Direction.Z = 0.f;
			if (!IsUsableDirection(Direction))
			{
				bUsedFallback = true;
				Direction = FallbackForward;
				Direction.Z = 0.f;
			}
			if (!IsUsableDirection(Direction))
			{
				bUsedFallback = true;
				Direction = FVector::ForwardVector;
			}
			return Direction.GetSafeNormal();
		}
	}

	FDistanceBuild BuildDistances(float TemplateLengthCm, float SplineLengthCm, ESplineLayoutLengthMode Mode, int32 MaxInstances, const TArray<float>& ElementX)
	{
		FDistanceBuild Result;
		const int32 Limit = FMath::Clamp(MaxInstances, 1, AbsoluteMaxInstances);
		if (!(TemplateLengthCm > DistanceToleranceCm) || !FMath::IsFinite(TemplateLengthCm))
		{
			Result.Status = EBuildStatus::InvalidTemplateLength;
			Result.Error = TEXT("模板长度必须大于 0。");
			return Result;
		}
		if (!(SplineLengthCm > DistanceToleranceCm) || !FMath::IsFinite(SplineLengthCm))
		{
			Result.Status = EBuildStatus::InvalidSplineLength;
			Result.Error = TEXT("样条长度接近 0，没有生成实例。");
			return Result;
		}

		TArray<int32> OutOfRange;
		for (int32 Index = 0; Index < ElementX.Num(); ++Index)
		{
			const float X = ElementX[Index];
			if (!FMath::IsFinite(X) || X < -DistanceToleranceCm || X >= TemplateLengthCm)
			{
				OutOfRange.Add(Index);
			}
		}
		if (OutOfRange.Num() > 0)
		{
			Result.Status = EBuildStatus::ElementOutOfRange;
			FString Listed;
			const int32 ShowCount = FMath::Min(OutOfRange.Num(), 12);
			for (int32 i = 0; i < ShowCount; ++i)
			{
				Listed += FString::Printf(TEXT("\n  元素 %d 的 X = %.2f"), OutOfRange[i], ElementX[OutOfRange[i]]);
			}
			if (OutOfRange.Num() > ShowCount)
			{
				Listed += FString::Printf(TEXT("\n  另有 %d 个"), OutOfRange.Num() - ShowCount);
			}
			Result.Error = FString::Printf(TEXT("有 %d 个元素的纵向位置不在 [0, %.2f) 内，已拒绝生成，没有把它们夹到端点。%s"),
				OutOfRange.Num(), TemplateLengthCm, *Listed);
			return Result;
		}

		auto Accept = [SplineLengthCm](float Distance)
		{
			return Distance >= -DistanceToleranceCm && Distance < SplineLengthCm;
		};

		if (Mode == ESplineLayoutLengthMode::Fit)
		{
			if (ElementX.Num() > Limit)
			{
				Result.Status = EBuildStatus::ExceedsMaxInstances;
				Result.Error = FString::Printf(TEXT("预计生成 %d 个实例，超过上限 %d。请提高 Max Generated Instances 或缩短模板。"), ElementX.Num(), Limit);
				return Result;
			}
			Result.FullCycleCount = 1;
			Result.RemainderCm = 0.f;
			for (int32 Index = 0; Index < ElementX.Num(); ++Index)
			{
				const float Distance = ElementX[Index] / TemplateLengthCm * SplineLengthCm;
				if (Accept(Distance))
				{
					FPlacement& Placement = Result.Placements.AddDefaulted_GetRef();
					Placement.ElementIndex = Index;
					Placement.RepeatIndex = 0;
					Placement.Distance = FMath::Max(0.f, Distance);
				}
			}
			return Result;
		}

		if (Mode == ESplineLayoutLengthMode::Once)
		{
			if (ElementX.Num() > Limit)
			{
				Result.Status = EBuildStatus::ExceedsMaxInstances;
				Result.Error = FString::Printf(TEXT("预计生成 %d 个实例，超过上限 %d。"), ElementX.Num(), Limit);
				return Result;
			}
			Result.FullCycleCount = SplineLengthCm + DistanceToleranceCm >= TemplateLengthCm ? 1 : 0;
			Result.RemainderCm = FMath::Max(0.f, SplineLengthCm - Result.FullCycleCount * TemplateLengthCm);
			for (int32 Index = 0; Index < ElementX.Num(); ++Index)
			{
				if (Accept(ElementX[Index]))
				{
					FPlacement& Placement = Result.Placements.AddDefaulted_GetRef();
					Placement.ElementIndex = Index;
					Placement.RepeatIndex = 0;
					Placement.Distance = FMath::Max(0.f, ElementX[Index]);
				}
			}
			return Result;
		}

		const double CycleEstimate = static_cast<double>(SplineLengthCm) / static_cast<double>(TemplateLengthCm);
		const int64 Estimated = static_cast<int64>(FMath::CeilToDouble(CycleEstimate)) * static_cast<int64>(FMath::Max(ElementX.Num(), 1));
		if (CycleEstimate > AbsoluteMaxInstances || Estimated > Limit)
		{
			Result.Status = EBuildStatus::ExceedsMaxInstances;
			Result.Error = FString::Printf(TEXT("Repeat 预计最多 %lld 个实例，超过上限 %d。请加长模板、缩短样条，或提高上限。"), Estimated, Limit);
			return Result;
		}

		Result.FullCycleCount = FMath::FloorToInt((SplineLengthCm + DistanceToleranceCm) / TemplateLengthCm);
		Result.RemainderCm = FMath::Max(0.f, SplineLengthCm - Result.FullCycleCount * TemplateLengthCm);
		const int32 MaxRepeat = FMath::Max(0, FMath::CeilToInt(SplineLengthCm / TemplateLengthCm));
		for (int32 Repeat = 0; Repeat <= MaxRepeat; ++Repeat)
		{
			for (int32 Index = 0; Index < ElementX.Num(); ++Index)
			{
				const float Distance = Repeat * TemplateLengthCm + ElementX[Index];
				if (!Accept(Distance))
				{
					continue;
				}
				if (Result.Placements.Num() >= Limit)
				{
					Result.Status = EBuildStatus::ExceedsMaxInstances;
					Result.Error = FString::Printf(TEXT("生成数量达到上限 %d，已拒绝本次重建。"), Limit);
					Result.Placements.Reset();
					return Result;
				}
				FPlacement& Placement = Result.Placements.AddDefaulted_GetRef();
				Placement.ElementIndex = Index;
				Placement.RepeatIndex = Repeat;
				Placement.Distance = FMath::Max(0.f, Distance);
			}
		}
		return Result;
	}

	bool BuildYawOnlyFrame(const FVector& Position, FVector Tangent, const FVector& FallbackForward, FSplineLayoutFrame& OutFrame)
	{
		bool bUsedFallback = false;
		const FVector Forward = FlattenOrFallback(Tangent, FallbackForward, bUsedFallback);
		if (!IsUsableDirection(Forward) || Position.ContainsNaN())
		{
			return false;
		}
		OutFrame.Position = Position;
		OutFrame.Forward = Forward;
		OutFrame.Up = FVector::UpVector;
		OutFrame.Right = FVector::CrossProduct(OutFrame.Up, OutFrame.Forward).GetSafeNormal();
		if (!IsUsableDirection(OutFrame.Right))
		{
			return false;
		}
		OutFrame.PathRotation = FRotationMatrix::MakeFromXZ(OutFrame.Forward, OutFrame.Up).ToQuat().GetNormalized();
		OutFrame.bUsedFallback = bUsedFallback;
		return !OutFrame.PathRotation.ContainsNaN();
	}

	bool BuildFullSplineFrame(const FVector& Position, FVector Forward, FVector Up, const FVector& FallbackForward, FSplineLayoutFrame& OutFrame)
	{
		bool bUsedFallback = false;
		Forward = Forward.GetSafeNormal();
		Up = Up.GetSafeNormal();
		const bool bDegenerate = !IsUsableDirection(Forward) || !IsUsableDirection(Up) || FMath::Abs(FVector::DotProduct(Forward, Up)) > 0.999f;
		if (bDegenerate)
		{
			const bool bOk = BuildYawOnlyFrame(Position, FallbackForward, FVector::ForwardVector, OutFrame);
			OutFrame.bUsedFallback = true;
			return bOk;
		}

		const FVector OrthogonalUp = (Up - (Up | Forward) * Forward).GetSafeNormal();
		if (!IsUsableDirection(OrthogonalUp))
		{
			const bool bOk = BuildYawOnlyFrame(Position, FallbackForward, FVector::ForwardVector, OutFrame);
			OutFrame.bUsedFallback = true;
			return bOk;
		}
		OutFrame.Position = Position;
		OutFrame.Forward = Forward;
		OutFrame.Up = OrthogonalUp;
		OutFrame.Right = FVector::CrossProduct(OutFrame.Up, OutFrame.Forward).GetSafeNormal();
		OutFrame.PathRotation = FRotationMatrix::MakeFromXZ(OutFrame.Forward, OutFrame.Up).ToQuat().GetNormalized();
		OutFrame.bUsedFallback = bUsedFallback;
		return IsUsableDirection(OutFrame.Right) && !OutFrame.PathRotation.ContainsNaN() && !Position.ContainsNaN();
	}

	FTransform MakeMappedTransform(const FSplineLayoutFrame& Frame, const FVector& TemplateLocation, const FQuat& SourceRotation, const FVector& SourceScale, bool bFollowRotation)
	{
		// 直线上离中线的左右距离 Y、高度 Z，变成曲线对应点的同样偏移。左右两侧各自保持这条等宽轨迹。
		const FVector Position = Frame.Position + Frame.Right * TemplateLocation.Y + Frame.Up * TemplateLocation.Z;
		const FQuat Rotation = bFollowRotation ? (Frame.PathRotation * SourceRotation).GetNormalized() : SourceRotation.GetNormalized();
		return FTransform(Rotation, Position, SourceScale);
	}

	bool HasUnrepresentableShear(const FTransform& Transform)
	{
		const FMatrix Source = Transform.ToMatrixWithScale();
		const FMatrix RoundTrip = FTransform(Source).ToMatrixWithScale();
		return !Source.Equals(RoundTrip, 0.05f);
	}

	bool IsUnitScale(const FVector& Scale)
	{
		return Scale.Equals(FVector::OneVector, 0.001f);
	}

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
		TArray<FMappedInstance>& OutInstances)
	{
		OutInstances.Reset();
		TArray<float> ElementX;
		ElementX.Reserve(Elements.Num());
		for (const FSplineLayoutElement& Element : Elements)
		{
			ElementX.Add(Element.TemplateTransform.GetLocation().X);
		}

		FDistanceBuild Distances = BuildDistances(TemplateLengthCm, SplineLengthCm, Mode, MaxInstances, ElementX);
		if (Distances.Status != EBuildStatus::Ok)
		{
			return Distances;
		}

		FVector Fallback = InitialFallbackForward.GetSafeNormal();
		if (!IsUsableDirection(Fallback))
		{
			Fallback = FVector::ForwardVector;
		}
		Fallback.Z = 0.f;
		Fallback = Fallback.GetSafeNormal();
		if (!IsUsableDirection(Fallback))
		{
			Fallback = FVector::ForwardVector;
		}

		OutInstances.Reserve(Distances.Placements.Num());
		for (const FPlacement& Placement : Distances.Placements)
		{
			FPathSample Sample;
			if (!Sampler(Placement.Distance, Sample) || Sample.Position.ContainsNaN() || Sample.Tangent.ContainsNaN())
			{
				Distances.Status = EBuildStatus::NumericalError;
				Distances.Error = FString::Printf(TEXT("距离 %.2f cm 处的样条采样无效，已中止。"), Placement.Distance);
				OutInstances.Reset();
				return Distances;
			}

			FSplineLayoutFrame Frame;
			const bool bFrameOk = Orientation == ESplineLayoutOrientationMode::FullSpline
				? BuildFullSplineFrame(Sample.Position, Sample.Rotation.GetForwardVector(), Sample.Rotation.GetUpVector(), Fallback, Frame)
				: BuildYawOnlyFrame(Sample.Position, Sample.Tangent, Fallback, Frame);
			if (!bFrameOk)
			{
				Distances.Status = EBuildStatus::NumericalError;
				Distances.Error = FString::Printf(TEXT("距离 %.2f cm 处无法构成方向，已中止。"), Placement.Distance);
				OutInstances.Reset();
				return Distances;
			}
			if (!Frame.bUsedFallback)
			{
				Fallback = Orientation == ESplineLayoutOrientationMode::YawOnly ? Frame.Forward : Frame.Forward.GetSafeNormal2D();
				if (!IsUsableDirection(Fallback))
				{
					Fallback = Frame.Forward;
				}
			}

			const FSplineLayoutElement& Element = Elements[Placement.ElementIndex];
			const FTransform World = MakeMappedTransform(Frame, Element.TemplateTransform.GetLocation(), Element.TemplateTransform.GetRotation(), Element.TemplateTransform.GetScale3D(), bFollowRotation);
			if (World.ContainsNaN())
			{
				Distances.Status = EBuildStatus::NumericalError;
				Distances.Error = TEXT("映射产生了 NaN，已中止并保留上一次结果。");
				OutInstances.Reset();
				return Distances;
			}

			FMappedInstance& Instance = OutInstances.AddDefaulted_GetRef();
			Instance.ElementIndex = Placement.ElementIndex;
			Instance.RepeatIndex = Placement.RepeatIndex;
			Instance.Distance = Placement.Distance;
			Instance.WorldTransform = World;
			Instance.bUsedFallback = Frame.bUsedFallback;
		}
		return Distances;
	}
}
