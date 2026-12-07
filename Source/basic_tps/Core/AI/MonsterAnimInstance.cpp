#include "MonsterAnimInstance.h"

#include "GameFramework/Pawn.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"

void UMonsterAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	const APawn* Pawn = TryGetPawnOwner();
	if (!Pawn)
	{
		return;
	}
	const FVector Velocity = Pawn->GetVelocity();
	Speed = Velocity.Size2D();
	if (Speed > 5.0f)
	{
		const FRotator Facing(0.0f, Pawn->GetActorRotation().Yaw, 0.0f);
		const FVector Local = Facing.UnrotateVector(FVector(Velocity.X, Velocity.Y, 0.0f));
		Direction = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
	}
}

int32 UMonsterAnimInstance::SetupLocomotionBlendSpace(UBlendSpace* BlendSpace, float MaxSpeed, const TArray<UAnimSequence*>& Anims,
	const TArray<FVector2D>& Points, const TArray<float>& Rates)
{
#if WITH_EDITOR
	if (!BlendSpace)
	{
		return -1;
	}
	BlendSpace->Modify();

	// 坐标轴：BlendParameters[3]（受保护，用反射写）
	if (FProperty* ParamProp = FindFProperty<FProperty>(UBlendSpace::StaticClass(), TEXT("BlendParameters")))
	{
		FBlendParameter* Params = ParamProp->ContainerPtrToValuePtr<FBlendParameter>(BlendSpace, 0);
		Params[0].DisplayName = TEXT("Direction");
		Params[0].Min = -180.0f;
		Params[0].Max = 180.0f;
		Params[0].GridNum = 4;
		Params[0].bSnapToGrid = false;
		Params[0].bWrapInput = true;
		Params[1].DisplayName = TEXT("Speed");
		Params[1].Min = 0.0f;
		Params[1].Max = MaxSpeed;
		Params[1].GridNum = 6;
		Params[1].bSnapToGrid = false;
		Params[1].bWrapInput = false;
	}
	// 输入平滑
	if (FProperty* InterpProp = FindFProperty<FProperty>(UBlendSpace::StaticClass(), TEXT("InterpolationParam")))
	{
		FInterpolationParameter* Interp = InterpProp->ContainerPtrToValuePtr<FInterpolationParameter>(BlendSpace, 0);
		Interp[0].InterpolationTime = 0.25f;
		Interp[1].InterpolationTime = 0.15f;
	}

	while (BlendSpace->GetBlendSamples().Num() > 0)
	{
		BlendSpace->DeleteSample(BlendSpace->GetBlendSamples().Num() - 1);
	}
	int32 Added = 0;
	for (int32 i = 0; i < Anims.Num() && i < Points.Num(); ++i)
	{
		if (!Anims[i])
		{
			continue;
		}
		const int32 Index = BlendSpace->AddSample(Anims[i], FVector(Points[i].X, Points[i].Y, 0.0f));
		if (Index != INDEX_NONE)
		{
			if (Rates.IsValidIndex(i))
			{
				const_cast<FBlendSample&>(BlendSpace->GetBlendSample(Index)).RateScale = Rates[i];
			}
			++Added;
		}
	}
	BlendSpace->PostEditChange();
	BlendSpace->MarkPackageDirty();
	return Added;
#else
	return -1;
#endif
}
