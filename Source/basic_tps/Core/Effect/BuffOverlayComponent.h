#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BuffOverlayComponent.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;

/**
 * 挂在 Buff 特效 Actor（BP_BuffEffect_* ）上：生效期间给中 Buff 的角色所有网格叠一层 Overlay Material，特效销毁时还原。
 * 中 Buff 的角色 = 特效 Actor 的 Owner（UBuffComponent 生成特效时传入），没有 Owner 时取 Attach 的父 Actor。
 * 多个 Buff 同时带 Overlay 时显示最后加上的那个，移除时回退到仍在生效的上一个，全部移除后还原角色原本的 Overlay。
 * 材质会收到标量参数 Intensity（淡入淡出 0→1）。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent, DisplayName = "Buff Overlay"))
class BASIC_TPS_API UBuffOverlayComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBuffOverlayComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BuffOverlay")
	TObjectPtr<UMaterialInterface> OverlayMaterial;

	/** 淡入时长（秒），0 = 立即满强度 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BuffOverlay", meta = (ClampMin = "0"))
	float FadeInTime = 0.25f;

	/** 也给角色身上的静态网格（头盔、挂件等）叠加 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BuffOverlay")
	bool bIncludeStaticMeshes = true;

	UFUNCTION(BlueprintPure, Category = "BuffOverlay")
	AActor* GetBuffTarget() const;

	UFUNCTION(BlueprintPure, Category = "BuffOverlay")
	bool IsOverlayApplied() const { return Applied.Num() > 0; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FAppliedMesh
	{
		TWeakObjectPtr<UMeshComponent> Mesh;
		/** 所有 Buff Overlay 都移除后要还原的材质（角色原本的 Overlay） */
		TWeakObjectPtr<UMaterialInterface> Original;
	};

	void ApplyOverlay();
	void RemoveOverlay();
	const FAppliedMesh* FindApplied(const UMeshComponent* Mesh) const;
	UBuffOverlayComponent* FindOwnerOfOverlay(const UMeshComponent* Mesh) const;
	UBuffOverlayComponent* FindLatestOtherActive() const;
	void ForEachActiveOnTarget(TFunctionRef<void(UBuffOverlayComponent*)> Fn) const;

	TArray<FAppliedMesh> Applied;
	TWeakObjectPtr<AActor> Target;
	double ApplyTime = 0.0;
	float FadeElapsed = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> OverlayInstance;
};
