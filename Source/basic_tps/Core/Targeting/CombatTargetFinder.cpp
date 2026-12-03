#include "CombatTargetFinder.h"

#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/SkillSystem/Notifies/SkillAreaHit.h"

namespace CombatTargetFinderInternal
{
	// 目标选择规则：改这里的权重即可统一调整所有使用该函数的技能。
	constexpr float DistanceWeight = 1.0f;
	constexpr float AngleWeight = 0.0f;
	// 距离完全相同时用角度决胜，保证结果稳定
	constexpr float AngleTieBreak = 0.001f;
}

float UCombatTargetFinder::ScoreTarget(float DistanceRatio, float AngleRatio)
{
	using namespace CombatTargetFinderInternal;
	const float D = FMath::Clamp(DistanceRatio, 0.0f, 1.0f);
	const float A = FMath::Clamp(AngleRatio, 0.0f, 1.0f);
	return DistanceWeight * D + AngleWeight * A + AngleTieBreak * A;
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
	UWorld* World = IsValid(Source) ? Source->GetWorld() : nullptr;
	if (!World || MaxDistance <= 0.0f) return nullptr;

	const FVector Origin = Source->GetActorLocation();
	if (Forward.IsNearlyZero()) Forward = Source->GetActorForwardVector();

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CombatTargetFinder), false, Source);
	World->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(MaxDistance), Params);

	ACombatCharacter* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		ACombatCharacter* Candidate = Cast<ACombatCharacter>(Overlap.GetActor());
		if (!IsValid(Candidate) || Candidate == Source || Ignore.Contains(Candidate)) continue;
		if (!Candidate->IsAlive() || !SkillAreaHit::IsHostile(Source, Candidate)) continue;

		float Distance = 0.0f;
		float Angle = 0.0f;
		if (!IsInCone(Origin, Forward, Candidate->GetActorLocation(), MaxDistance, HalfAngleDegrees, Distance, Angle)) continue;

		const float AngleRatio = HalfAngleDegrees >= 180.0f ? Angle / 180.0f : Angle / FMath::Max(HalfAngleDegrees, 1.0f);
		const float Score = ScoreTarget(Distance / MaxDistance, AngleRatio);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Candidate;
		}
	}
	return Best;
}
