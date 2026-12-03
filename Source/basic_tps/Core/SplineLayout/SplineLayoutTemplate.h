#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SplineLayoutTypes.h"
#include "SplineLayoutTemplate.generated.h"

/**
 * 直线过道模板。只保存网格、材质、碰撞和模板空间 Transform，不引用关卡里的源 Actor。
 * 长度必须由使用者显式填写，工具不会拿最后一个模型的 X 当作长度。
 */
UCLASS(BlueprintType)
class BASIC_TPS_API USplineLayoutTemplate : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Template", meta = (ClampMin = "1.0", Units = "cm"))
	float TemplateLengthCm = 2000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Template")
	TArray<FSplineLayoutElement> Elements;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Template")
	FString SourceDescription;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Template")
	FString CapturedAtUtc;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Template")
	int32 CapturedElementCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Template")
	int32 SkippedCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Template")
	int32 UnsupportedCount = 0;
};
