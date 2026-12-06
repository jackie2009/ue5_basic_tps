#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PortalActor.generated.h"

class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;
class UWidgetComponent;
class UWorld;

/**
 * 传送门：玩家英雄走进触发球就切换到目标关卡（OpenLevel，非无缝切换）。
 * 外观（门框、光面、材质）放在蓝图子类 BP_Portal 里配。
 * 背包/装备跨关卡由 ItemSystemUISubsystem 自动带过去，传送门不管。
 */
UCLASS(Blueprintable)
class BASIC_TPS_API APortalActor : public AActor
{
	GENERATED_BODY()

public:
	APortalActor();

	/** 目标关卡 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Portal")
	TSoftObjectPtr<UWorld> TargetLevel;

	/** 门上显示的名字（空 = 用目标关卡名） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Portal")
	FText DisplayName;

	/** 名字颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Portal")
	FLinearColor LabelColor = FLinearColor(1.0f, 0.85f, 0.55f);

	/** 关卡开始后多少秒内不触发（防止出生在门口被立刻传走） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Portal", meta = (ClampMin = "0"))
	float ArmDelay = 1.0f;

	/** 传送时把英雄当前生命 / 体力 / 怒气带到目标关卡（Boss 传送门去下一关时开） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Portal")
	bool bCarryHeroVitals = false;

	/** 传送（也可在蓝图里手动调用） */
	UFUNCTION(BlueprintCallable, Category = "Portal")
	void Travel();

	/** 换光面材质（运行时生成的门用，颜色区分去向） */
	void SetSurfaceMaterial(class UMaterialInterface* Material);

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<USceneComponent> Root;

	/** 触发范围 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<USphereComponent> Trigger;

	/** 门框 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> Frame;

	/** 光面 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> Surface;

	/** 门上名字（UMG 文字，支持中文；TextRender 的离线字体没有中文字形） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UWidgetComponent> LabelWidget;

private:
	FText GetShownName() const;

	double ArmedTime = 0.0;
	bool bTraveling = false;
};
