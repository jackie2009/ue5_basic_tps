#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "SplineLayoutTypes.generated.h"

class UMaterialInterface;
class UStaticMesh;

/** 本工具生成的组件标记。清除、重建和捕获都靠它识别，避免动到样条线或用户手工加的组件。 */
inline FName SplineLayoutGeneratedTag()
{
	static const FName Tag(TEXT("SplineLayoutGenerated"));
	return Tag;
}

/** 直线关卡的起点。捕获时用它的变换当地基。 */
inline FName SplineLayoutOriginTag()
{
	static const FName Tag(TEXT("SplineLayoutOrigin"));
	return Tag;
}

/** 直线关卡的结束点。模板长度是起点到这个点沿起点前方的距离。 */
inline FName SplineLayoutEndTag()
{
	static const FName Tag(TEXT("SplineLayoutEnd"));
	return Tag;
}

UENUM(BlueprintType)
enum class ESplineLayoutLengthMode : uint8
{
	Repeat UMETA(DisplayName = "Repeat"),
	Fit UMETA(DisplayName = "Fit"),
	Once UMETA(DisplayName = "Once")
};

UENUM(BlueprintType)
enum class ESplineLayoutOrientationMode : uint8
{
	YawOnly UMETA(DisplayName = "Yaw Only"),
	FullSpline UMETA(DisplayName = "Full Spline")
};

/** 模板里的一个网格实例。Transform 在模板空间：+X 向前，+Y 向右，+Z 向上。 */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FSplineLayoutElement
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Element")
	TObjectPtr<UStaticMesh> Mesh = nullptr;

	UPROPERTY(EditAnywhere, Category = "Element")
	FTransform TemplateTransform = FTransform::Identity;

	/** 每个材质槽实际生效的材质。空槽表示沿用网格默认材质。 */
	UPROPERTY(EditAnywhere, Category = "Element")
	TArray<TObjectPtr<UMaterialInterface>> Materials;

	UPROPERTY(EditAnywhere, Category = "Element")
	TEnumAsByte<ECollisionEnabled::Type> CollisionEnabled = ECollisionEnabled::QueryAndPhysics;

	UPROPERTY(EditAnywhere, Category = "Element")
	TEnumAsByte<ECollisionChannel> CollisionObjectType = ECC_WorldStatic;

	UPROPERTY(EditAnywhere, Category = "Element")
	FName CollisionProfileName = NAME_None;

	UPROPERTY(EditAnywhere, Category = "Element")
	FCollisionResponseContainer CollisionResponses;

	UPROPERTY(EditAnywhere, Category = "Element")
	bool bCastShadow = true;

	UPROPERTY(EditAnywhere, Category = "Element")
	bool bCastDynamicShadow = true;

	UPROPERTY(EditAnywhere, Category = "Element")
	bool bCastStaticShadow = true;

	UPROPERTY(EditAnywhere, Category = "Element")
	bool bCastContactShadow = false;

	UPROPERTY(EditAnywhere, Category = "Element")
	bool bReceivesDecals = true;

	UPROPERTY(EditAnywhere, Category = "Element")
	bool bVisible = true;

	UPROPERTY(EditAnywhere, Category = "Element")
	FLightingChannels LightingChannels;

	UPROPERTY(EditAnywhere, Category = "Element")
	bool bRenderCustomDepth = false;

	UPROPERTY(EditAnywhere, Category = "Element")
	int32 CustomDepthStencilValue = 0;

	/** 源 ISM 的 Per Instance Custom Data。数量相同的实例可以进同一组。 */
	UPROPERTY(EditAnywhere, Category = "Element")
	TArray<float> PerInstanceCustomData;
};

/** 已经映射好、准备写进关卡的一组实例。Transform 是相对 SplineLayoutActor 的局部变换。 */
USTRUCT()
struct BASIC_TPS_API FSplineLayoutGeneratedGroup
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UStaticMesh> Mesh = nullptr;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> Materials;

	UPROPERTY()
	TEnumAsByte<ECollisionEnabled::Type> CollisionEnabled = ECollisionEnabled::QueryAndPhysics;

	UPROPERTY()
	TEnumAsByte<ECollisionChannel> CollisionObjectType = ECC_WorldStatic;

	UPROPERTY()
	FName CollisionProfileName = NAME_None;

	UPROPERTY()
	FCollisionResponseContainer CollisionResponses;

	UPROPERTY()
	bool bCastShadow = true;

	UPROPERTY()
	bool bCastDynamicShadow = true;

	UPROPERTY()
	bool bCastStaticShadow = true;

	UPROPERTY()
	bool bCastContactShadow = false;

	UPROPERTY()
	bool bReceivesDecals = true;

	UPROPERTY()
	bool bVisible = true;

	UPROPERTY()
	FLightingChannels LightingChannels;

	UPROPERTY()
	bool bRenderCustomDepth = false;

	UPROPERTY()
	int32 CustomDepthStencilValue = 0;

	UPROPERTY()
	int32 NumCustomDataFloats = 0;

	/** 镜像缩放无法安全放进 ISM 时，每个实例单独用 Static Mesh Component。 */
	UPROPERTY()
	bool bIndividualStaticMesh = false;

	UPROPERTY()
	TArray<FTransform> LocalTransforms;

	/** 与 LocalTransforms 顺序一致，每个实例 NumCustomDataFloats 个浮点。 */
	UPROPERTY()
	TArray<float> CustomData;
};
