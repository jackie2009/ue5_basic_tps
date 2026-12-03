#include "SplineLayoutSplineComponent.h"

#include "SplineLayoutActor.h"

USplineLayoutSplineComponent::USplineLayoutSplineComponent()
{
	bInputSplinePointsToConstructionScript = false;
	SetMobility(EComponentMobility::Static);
}

#if WITH_EDITOR
void USplineLayoutSplineComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	if (ASplineLayoutActor* Layout = Cast<ASplineLayoutActor>(GetOwner()))
	{
		const bool bInteractive = (PropertyChangedEvent.ChangeType & EPropertyChangeType::Interactive) != 0;
		Layout->NotifySplineEdited(bInteractive);
	}
}
#endif
