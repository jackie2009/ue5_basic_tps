#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"

#include "FVfxSpawnConfig.h"
 
#include "MagicEffect.generated.h"
 
 
UCLASS()
class BASIC_TPS_API AMagicEffect : public AActor
{
	GENERATED_BODY()
    
public:	
	AMagicEffect();

	/** 驻场判定半径（厘米）。仅在真正持续存在的区域上设置。 */
	UPROPERTY(EditDefaultsOnly, Category="Config", meta=(ClampMin="0"))
	float FieldRadius = 0.f;

	/** 由蓝图选择参与齐射的首发弹体，后续派生效果不会递归分裂。 */
	UPROPERTY(EditDefaultsOnly, Category="Config")
	bool bVolleySource = false;

	/** 直线弹道命中不同目标的上限。0 由蓝图自己判定。 */
	UPROPERTY(EditDefaultsOnly, Category="Config", meta=(ClampMin="0"))
	int32 ProjectileHitLimit = 0;

	UPROPERTY(EditDefaultsOnly, Category="Config", meta=(ClampMin="0"))
	float ImpactRadius = 0.f;

	bool IsCentralHit(const AActor* Target) const;

	UFUNCTION(BlueprintPure, Category="MagicEffect")
	double ModifiedEffectValue(double BaseValue, FName PercentKey, FName AddKey) const;

	const FEffectContext& GetEffectContext() const { return MyContext; }

	// 核心初始化接口（值传递）
 
	virtual void InitializeEffect(FEffectContext InContext,USceneComponent* InAttachComp,FTransform & SpawnTransform);
	UFUNCTION(BlueprintCallable, Category = "MagicEffect")
	static AMagicEffect* SpawnMagicEffect(
		const UObject* WorldContextObject, const TSubclassOf<AMagicEffect> ClassToSpawn,
		const FEffectContext& InContext,const FVector& location=FVector(0.f, 0.f, 0.f),const FQuat& rotation=FQuat(),const bool ForceUseParamsTransform=false);

 

	// 在 Actor 类内部
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config", meta = (ShowOnlyInnerProperties))
	FSkillVfxConfig EffectConfig;
	
	
protected:
  
	virtual void PostInitializeComponents() override;
	virtual void Tick(float DeltaTime) override;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MagicEffect")
	UPrimitiveComponent* MainCollision;
	// 特效挂点（在蓝图子类里可以调整位置）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MagicEffect")
	USceneComponent* EffectAnchor;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MagicEffect")
	UAudioComponent* AudioComp;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MagicEffect")
	FEffectContext MyContext;


	/** 核心影响逻辑：无论是射线命中还是组件重叠，最终都调这个 */
	UFUNCTION(BlueprintCallable, Category = "MagicEffect")
	void ProcessImpact(AActor* OtherActor, UPrimitiveComponent* OtherComp, const FHitResult& HitResult);
	UFUNCTION()
	void OnFlySphereHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
	
	UFUNCTION()
	void OnEffectOverlap(UPrimitiveComponent* OverlappedComponent, 
						 AActor* OtherActor, 
						 UPrimitiveComponent* OtherComp, 
						 int32 OtherBodyIndex, 
						 bool bFromSweep, 
						 const FHitResult& SweepResult);
	
	// 有效目标撞击之后 做连锁闪电类再次发射
	UFUNCTION(BlueprintImplementableEvent, BlueprintCallable, Category = "MagicEffect")
	void OnValidHit(ACombatCharacter *hitTarget);
	//动画事件通知
	UFUNCTION(BlueprintImplementableEvent, BlueprintCallable, Category = "MagicEffect" ,meta=(ToolTip="技能动画事件通知"))
	void OnSkillAnimNotify(const   FGameplayTag tag);
private:
 
};