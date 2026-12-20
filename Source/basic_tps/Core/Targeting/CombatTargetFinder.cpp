#include "CombatTargetFinder.h"

#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/SkillSystem/Notifies/SkillAreaHit.h"

namespace CombatTargetFinderInternal
{
	// 原有索敌接口使用的默认权重；可加权接口允许调用方覆盖前两项。
	constexpr float HeroAngleWeight = 0.6f;
	constexpr float DistanceWeight = 0.3f;
	constexpr float CameraAngleWeight = 0.1f;
	// 综合评分完全相同时用距离决胜，保证结果稳定
	constexpr float DistanceTieBreak = 0.001f;

	float ScoreWeighted(float DistanceRatio, float AngleRatio, float CameraRatio, float InAngleWeight, float InDistanceWeight)
	{
		const float D = FMath::Clamp(DistanceRatio, 0.0f, 1.0f);
		const float H = FMath::Clamp(AngleRatio, 0.0f, 1.0f);
		const float C = FMath::Clamp(CameraRatio, 0.0f, 1.0f);
		return FMath::Max(0.0f, InAngleWeight) * H + FMath::Max(0.0f, InDistanceWeight) * D
			+ CameraAngleWeight * C + DistanceTieBreak * D;
	}
}

float UCombatTargetFinder::ScoreTarget(float DistanceRatio, float AngleRatio, float CameraAngleRatio)
{
	using namespace CombatTargetFinderInternal;
	return ScoreWeighted(DistanceRatio, AngleRatio, CameraAngleRatio, HeroAngleWeight, DistanceWeight);
}

bool UCombatTargetFinder::IsInCone(const FVector& Origin, const FVector& Forward, const FVector& TargetLocation,
	float MaxDistance, float HalfAngleDegrees, float& OutDistance, float& OutAngleDegrees)
{
	FVector ToTarget = TargetLocation - Origin;
	ToTarget.Z = 0.0;
	FVector Facing = Forward;
	Facing.Z = 0.0;
	OutDistance = static_cast<float>(ToTarget.Size());
	OutAngleDegrees = 0.0f;
	if (OutDistance > MaxDistance) return false;
	// 贴脸（水平重合）时没有方向可比，视为正对
	if (OutDistance < KINDA_SMALL_NUMBER || Facing.IsNearlyZero()) return true;
	const double Cos = FVector::DotProduct(ToTarget / OutDistance, Facing.GetSafeNormal());
	OutAngleDegrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Cos, -1.0, 1.0)));
	return HalfAngleDegrees >= 180.0f || OutAngleDegrees <= HalfAngleDegrees;
}

ACombatCharacter* UCombatTargetFinder::FindBestHostileInCone(ACombatCharacter* Source, float MaxDistance, float HalfAngleDegrees,
	FVector Forward, const TSet<AActor*>& Ignore)
{
	return FindBestHostileInConeWeighted(Source, MaxDistance, HalfAngleDegrees, Forward, Ignore,
		CombatTargetFinderInternal::HeroAngleWeight, CombatTargetFinderInternal::DistanceWeight);
}

AActor* UCombatTargetFinder::FindBestCandidateInConeWeighted(AActor* Source, const TArray<AActor*>& Candidates,
	float MaxDistance, float HalfAngleDegrees, FVector Forward, float AngleWeight, float DistanceWeight)
{
	UWorld* World = IsValid(Source) ? Source->GetWorld() : nullptr;
	if (!World || MaxDistance <= 0.0f) return nullptr;
	if (Forward.IsNearlyZero()) Forward = Source->GetActorForwardVector();
	const FVector Origin = Source->GetActorLocation();
	FVector CameraForward = FVector::ZeroVector;
	if (const APawn* SourcePawn = Cast<APawn>(Source))
	{
		if (const APlayerController* PC = Cast<APlayerController>(SourcePawn->GetController()))
		{
			FVector CameraLocation;
			FRotator CameraRotation;
			PC->GetPlayerViewPoint(CameraLocation, CameraRotation);
			CameraForward = CameraRotation.Vector().GetSafeNormal2D();
		}
	}
	FVector EyeLocation;
	FRotator EyeRotation;
	Source->GetActorEyesViewPoint(EyeLocation, EyeRotation);
	AActor* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (AActor* Candidate : Candidates)
	{
		if (!IsValid(Candidate) || Candidate == Source) continue;
		float Distance = 0.0f;
		float Angle = 0.0f;
		const FVector CandidateLocation = Candidate->GetActorLocation();
		if (!IsInCone(Origin, Forward, CandidateLocation, MaxDistance, HalfAngleDegrees, Distance, Angle)) continue;
		FCollisionQueryParams SightParams(SCENE_QUERY_STAT(CombatTargetFinderWeightedSight), false, Source);
		SightParams.AddIgnoredActor(Candidate);
		FVector TargetEyeLocation;
		FRotator TargetEyeRotation;
		Candidate->GetActorEyesViewPoint(TargetEyeLocation, TargetEyeRotation);
		if (World->LineTraceTestByChannel(EyeLocation, TargetEyeLocation, ECC_Visibility, SightParams)) continue;
		const float AngleRatio = HalfAngleDegrees >= 180.0f ? Angle / 180.0f : Angle / FMath::Max(HalfAngleDegrees, 1.0f);
		float CameraRatio = 0.0f;
		if (!CameraForward.IsNearlyZero() && Distance >= KINDA_SMALL_NUMBER)
		{
			FVector ToTarget = CandidateLocation - Origin;
			ToTarget.Z = 0.0;
			const double CamCos = FVector::DotProduct(ToTarget / Distance, CameraForward);
			const float CamAngleDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(CamCos, -1.0, 1.0)));
			CameraRatio = CamAngleDeg / 180.0f;
		}
		const float Score = CombatTargetFinderInternal::ScoreWeighted(Distance / MaxDistance, AngleRatio, CameraRatio,
			AngleWeight, DistanceWeight);
		if (Score < BestScore) { BestScore = Score; Best = Candidate; }
	}
	return Best;
}

ACombatCharacter* UCombatTargetFinder::FindBestHostileInConeWeighted(ACombatCharacter* Source, float MaxDistance,
	float HalfAngleDegrees, FVector Forward, const TSet<AActor*>& Ignore, float AngleWeight, float DistanceWeight)
{
	UWorld* World = IsValid(Source) ? Source->GetWorld() : nullptr;
	if (!World || MaxDistance <= 0.0f) return nullptr;
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CombatTargetFinderWeighted), false, Source);
	World->OverlapMultiByObjectType(Overlaps, Source->GetActorLocation(), FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(MaxDistance), Params);
	TArray<AActor*> Candidates;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		ACombatCharacter* Candidate = Cast<ACombatCharacter>(Overlap.GetActor());
		if (IsValid(Candidate) && Candidate != Source && !Ignore.Contains(Candidate)
			&& Candidate->IsAlive() && SkillAreaHit::IsHostile(Source, Candidate))
		{
			Candidates.AddUnique(Candidate);
		}
	}
	return Cast<ACombatCharacter>(FindBestCandidateInConeWeighted(Source, Candidates, MaxDistance,
		HalfAngleDegrees, Forward, AngleWeight, DistanceWeight));
}
