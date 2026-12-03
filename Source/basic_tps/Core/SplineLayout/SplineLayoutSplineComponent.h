#pragma once

#include "CoreMinimal.h"
#include "Components/SplineComponent.h"
#include "SplineLayoutSplineComponent.generated.h"

class ASplineLayoutActor;

/** 沿用引擎样条线编辑器。控制点改动通过 PostEditChangeProperty 通知所有者，拖拽中带 Interactive 标记。 */
UCLASS(ClassGroup = (SplineLayout), meta = (BlueprintSpawnableComponent))
class BASIC_TPS_API USplineLayoutSplineComponent : public USplineComponent
{
	GENERATED_BODY()

public:
	USplineLayoutSplineComponent();

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif
};
