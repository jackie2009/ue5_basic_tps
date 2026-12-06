// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BuffEffect_Base.generated.h"

class ACharacter;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/**
 * Buff 特效 Actor 基类。挂点逻辑在蓝图 BP_BuffEffect_Base（BeginPlay 按 E_BuffEffect_Socket 挂到角色骨骼插槽）。
 *
 * bBodyBubble = true 时改为“随身护盾球”：不挂骨骼，每帧按角色身体骨骼拟合一个椭球把人罩住——
 * - 位置 = 胶囊体位置 + 平滑后的身体中心偏移（跟移动零延迟，跟动作姿势柔和过渡）；
 * - 只跟角色朝向，不跟脊柱弯曲和翻滚，所以不会歪；
 * - 大小按头、手、脚等骨骼实时拟合，跳跃收腿、挥砍伸手时会撑大（变大快、缩回慢），常规动作里人不会穿出球面。
 * 蓝图里的静态网格（如 SM_Ball）会被自动居中并缩放；Niagara 等其他组件不缩放。
 */
UCLASS()
class BASIC_TPS_API ABuffEffect_Base : public AActor
{
	GENERATED_BODY()

public:
	ABuffEffect_Base();

	/** 随身护盾球：按身体骨骼拟合椭球罩住角色，不挂骨骼插槽（神圣护盾这类“魔法球”特效打开） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff Effect|Body Bubble")
	bool bBodyBubble = false;

	/** 骨骼拟合后的额外留白（cm），让球面离身体有一点距离 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff Effect|Body Bubble", meta = (EditCondition = "bBodyBubble", ClampMin = "0.0"))
	float BubblePadding = 16.0f;

	/** 水平半径下限 / 上限（cm）。超过上限的极端姿势允许少量穿出 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff Effect|Body Bubble", meta = (EditCondition = "bBodyBubble", ClampMin = "10.0"))
	float MinHorizontalRadius = 58.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff Effect|Body Bubble", meta = (EditCondition = "bBodyBubble", ClampMin = "10.0"))
	float MaxHorizontalRadius = 120.0f;

	/** 竖直半径下限 / 上限（cm） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff Effect|Body Bubble", meta = (EditCondition = "bBodyBubble", ClampMin = "10.0"))
	float MinVerticalRadius = 80.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff Effect|Body Bubble", meta = (EditCondition = "bBodyBubble", ClampMin = "10.0"))
	float MaxVerticalRadius = 125.0f;

	/** 宽高比下限：太瘦的椭球会把护盾纹理拉得太长，水平半径至少是竖直半径的这么多倍 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff Effect|Body Bubble", meta = (EditCondition = "bBodyBubble", ClampMin = "0.2", ClampMax = "1.0"))
	float MinWidthToHeight = 0.62f;

	/** 撑大 / 缩回的平滑速度（越大越快）。撑大要快，避免伸手、跳跃时穿出；缩回慢一点，球不会“抖” */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff Effect|Body Bubble", meta = (EditCondition = "bBodyBubble", ClampMin = "0.1"))
	float GrowSpeed = 16.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff Effect|Body Bubble", meta = (EditCondition = "bBodyBubble", ClampMin = "0.1"))
	float ShrinkSpeed = 3.0f;

	/** 球心跟随身体中心的平滑速度 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff Effect|Body Bubble", meta = (EditCondition = "bBodyBubble", ClampMin = "0.1"))
	float CenterFollowSpeed = 14.0f;

	/** 出现时从小变大的时长（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Buff Effect|Body Bubble", meta = (EditCondition = "bBodyBubble", ClampMin = "0.0"))
	float AppearDuration = 0.28f;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FBubbleMesh
	{
		TWeakObjectPtr<UStaticMeshComponent> Comp;
		FVector BaseLocation = FVector::ZeroVector;
		FVector BaseScale = FVector::OneVector;
	};

	void SetupBodyBubble();
	void UpdateBodyBubble(float DeltaSeconds, bool bSnap);
	bool FitBody(FVector& OutCenter, float& OutRadiusXY, float& OutRadiusZ) const;

	TWeakObjectPtr<ACharacter> BubbleOwner;
	TWeakObjectPtr<USkeletalMeshComponent> BubbleBodyMesh;
	TArray<FName> BubbleBones;
	TArray<FBubbleMesh> BubbleMeshes;

	/** 主网格（最大的那个）在缩放 1 时的半轴长与中心（Actor 空间） */
	FVector BubbleMeshExtent = FVector(50.0f);
	FVector BubbleMeshCenter = FVector::ZeroVector;

	FVector SmoothedOffset = FVector::ZeroVector;
	float SmoothedRadiusXY = 0.0f;
	float SmoothedRadiusZ = 0.0f;
	float BubbleAge = 0.0f;
	bool bBubbleActive = false;
};
