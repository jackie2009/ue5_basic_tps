#include "MagicEffect.h"
#include "SkillLogicBase.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"

#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Kismet/GameplayStatics.h"

#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Character/CombatComponent.h"
#include "basic_tps/Core/TableData/SkillBaseVo.h"
#include "basic_tps/Core/Utils/CombatCameraUtils.h"
#include "Components/AudioComponent.h"
#include "Components/SphereComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "Components/PrimitiveComponent.h"

double AMagicEffect::ModifiedEffectValue(double BaseValue, FName PercentKey, FName AddKey) const
{
	const auto* Logic = MyContext.SkillLogic.Get();
	if (!IsValid(Logic)) return BaseValue;
	return BaseValue * (1. + Logic->Bonus(PercentKey) / 100.) + Logic->Bonus(AddKey);
}

bool AMagicEffect::IsCentralHit(const AActor* Target) const
{
	return Target && ImpactRadius > 0.f && FVector::DistSquared2D(GetActorLocation(), Target->GetActorLocation()) <= FMath::Square(ImpactRadius * .5f);
}

AMagicEffect::AMagicEffect()
{
	PrimaryActorTick.bCanEverTick = true;
  
}
void AMagicEffect::PostInitializeComponents()
{
	Super::PostInitializeComponents();
  
	 
 
 

		EffectAnchor = GetRootComponent();
	
		AudioComp = Cast<UAudioComponent>(GetComponentByClass(UAudioComponent::StaticClass()));

	 
		// 默认设置为不自动播放，由我们逻辑控制
		if (AudioComp)
		{
			AudioComp->bAutoActivate = false;
	 
		}
	
	// 技能特效与弹道的所有碰撞体均忽略相机避让
	TArray<UPrimitiveComponent*> AllPrims;
	GetComponents<UPrimitiveComponent>(AllPrims);
	for (UPrimitiveComponent* Prim : AllPrims)
	{
		if (IsValid(Prim))
		{
			Prim->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		}
	}

	MainCollision=nullptr;
	// 获取所有带 Tag 的组件（通常我们只需要第一个）
	TArray<UActorComponent*> Components = GetComponentsByTag(UPrimitiveComponent::StaticClass(), FName("MainCollision"));

	if (Components.Num() > 0)
	{
		MainCollision = Cast<UPrimitiveComponent>(Components[0]);
        
		 
	}
	 auto Config=&EffectConfig;
	if (IsValid( Config->Sound)&&IsValid(AudioComp))
	{
		AudioComp->SetSound(Config->Sound);
        
		// 关键设置：当绑定的 Actor 销毁时，音效是否停止
		AudioComp->bStopWhenOwnerDestroyed = true;
        
		AudioComp->Play();
		 
	}

	if (bVolleySource && IsValid(MyContext.SkillLogic))
	{
		if (auto* Movement = FindComponentByClass<UProjectileMovementComponent>())
		{
			const float SpeedScale = 1.f + MyContext.SkillLogic->Bonus(TEXT("FlightSpeedPercent")) / 100.f;
			Movement->Velocity *= SpeedScale;
			Movement->MaxSpeed *= SpeedScale;
		}
	}
	if (MainCollision)
	{
		 
		MainCollision->IgnoreActorWhenMoving(MyContext.Instigator,true);
		for (auto ignoreTarget : 	MyContext.IgnoreTargetSet)
		{
			MainCollision->IgnoreActorWhenMoving(ignoreTarget,true);
		}
		
		
		// 3. 执行逻辑配置
		MainCollision->SetNotifyRigidBodyCollision(true);
		MainCollision->SetCanEverAffectNavigation(false); // 弹丸不需要影响寻路
			
		// 1. 核心设置：开启重叠事件产生
		MainCollision->SetGenerateOverlapEvents(true);

		
		MainCollision->OnComponentHit.AddDynamic(this, &AMagicEffect::OnFlySphereHit);
		MainCollision->OnComponentBeginOverlap.AddDynamic(this, &AMagicEffect::OnEffectOverlap);

		if (Config->AlwaysRotationWithSpaceActor)
		{
			EffectAnchor->SetUsingAbsoluteRotation(true);
		}
			
	} 
		 
		 
	      
	 
}
void AMagicEffect::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// 关键点 2：实时同步 Owner（角色）的旋转
	if (EffectConfig.AlwaysRotationWithSpaceActor)
	{
		if(AActor* MyOwner = GetOwner())
		{
			// 直接让特效的世界旋转等于角色的世界旋转
			// 这样角色转身，特效就跟着转；角色摆手，特效方向不动
			SetActorRotation(MyOwner->GetActorRotation());
		}
	}
}

AMagicEffect* AMagicEffect::SpawnMagicEffect(const UObject* WorldContextObject,TSubclassOf<AMagicEffect> ClassToSpawn, const FEffectContext& InContext,const FVector& location,const FQuat& rotation,const bool ForceUseParamsTransform)
{
	if (!WorldContextObject || ClassToSpawn==nullptr) return nullptr;
  
	//GEngine->AddOnScreenDebugMessage(-1,10,FColor::Yellow,FString::Printf( TEXT("SpawnMagicEffect")));

	
	UWorld* World = WorldContextObject->GetWorld();

	UClass* EffectClass = ClassToSpawn;
	FSkillVfxConfig* Config=&EffectClass->GetDefaultObject<AMagicEffect>()->EffectConfig;

	// 计算初始化位置的参考对象
	USceneComponent* AttachToComp = nullptr;
	if (Config->SpawnSpace == EVfxSpawnSpace::AttachToInstigator || Config->SpawnSpace ==
		EVfxSpawnSpace::WorldSpaceInstigator)
	{
		AttachToComp = InContext.Instigator ? InContext.Instigator->GetMesh() : nullptr;
	}
	else if (Config->SpawnSpace == EVfxSpawnSpace::AttachToVictim || Config->SpawnSpace ==
		EVfxSpawnSpace::WorldSpaceVictim)
	{
		AttachToComp = InContext.TargetActor ? InContext.TargetActor->GetMesh() : nullptr;
	}

	if (!AttachToComp&&(Config->SpawnSpace != EVfxSpawnSpace::WorldSpace&&Config->SpawnSpace != EVfxSpawnSpace::CameraViewHitLocation
	&&Config->SpawnSpace != EVfxSpawnSpace::CameraViewHitGroundLocation
	) ) return nullptr;




	// 2. 计算生成位置 (如果没传 AttachComp，默认在 Instigator 位置)
	FTransform SpawnTransform = FTransform::Identity;
	//没有初始化挂点 需要指定坐标与朝向
	if (ForceUseParamsTransform||Config->SpawnSpace==EVfxSpawnSpace::WorldSpace)
	{
		SpawnTransform.SetLocation(location);
		SpawnTransform.SetRotation(rotation);
	}else if (Config->SpawnSpace== EVfxSpawnSpace::CameraViewHitLocation)
	{
	 
		FVector CameraHitPoint;
		// 2. MaxRange: 20米 = 2000厘米
		float MaxRange = 2000.0f;
		if (!UCombatCameraUtils::GetCameraViewHitLocation(WorldContextObject,MaxRange,CameraHitPoint))return nullptr;
		SpawnTransform.SetLocation(CameraHitPoint);
		SpawnTransform.SetRotation( InContext.Instigator->GetActorRotation().Quaternion());
		
	}
	else if (Config->SpawnSpace== EVfxSpawnSpace::CameraViewHitGroundLocation)
	{
	 
		FVector CameraHitPoint;
		// 2. MaxRange: 20米 = 2000厘米
		float MaxRange = 2000.0f;
		if (!UCombatCameraUtils::ProjectLocationToGround(WorldContextObject,MaxRange,CameraHitPoint))return nullptr;
		SpawnTransform.SetLocation(CameraHitPoint);
		SpawnTransform.SetRotation( InContext.Instigator->GetActorRotation().Quaternion());
	}
	
	if (ForceUseParamsTransform==false)
	{
		if (Config->SpawnSpace == EVfxSpawnSpace::WorldSpaceInstigator ||Config->SpawnSpace ==
			EVfxSpawnSpace::WorldSpaceVictim
			||Config->SpawnSpace == EVfxSpawnSpace::AttachToInstigator ||Config->SpawnSpace == EVfxSpawnSpace::AttachToVictim)
		{
			auto CombatComp=Cast<UCombatComponent>(AttachToComp->GetOwner()->GetComponentByClass(UCombatComponent::StaticClass()));
			SpawnTransform.SetLocation(  CombatComp->GetEffectAttachSource(Config->SocketName)->GetSocketLocation(Config->SocketName));
		
		}
		if (Config->InitRotationWithSpaceActor&&AttachToComp!=nullptr)
			SpawnTransform.SetRotation(AttachToComp->GetOwner()->GetActorRotation().Quaternion());
	}
	FActorSpawnParameters Params;
	Params.Instigator = InContext.Instigator;

	// 仅蓝图指定的首发弹体参与齐射，沿用同一次施放和消耗。
	const auto* Defaults = EffectClass->GetDefaultObject<AMagicEffect>();
	const auto* Logic = InContext.SkillLogic.Get();
	const int32 ExtraVolley = (Defaults->bVolleySource && (!InContext.SourceEffect.IsValid() || !InContext.SourceEffect->bVolleySource) && IsValid(Logic))
		? FMath::Max(0, FMath::RoundToInt(Logic->Bonus(TEXT("VolleyCount"))))
		: 0;
	const int32 ShotCount = 1 + ExtraVolley;
	AMagicEffect* NewEffect = nullptr;
	const FTransform Initial = SpawnTransform;
	for (int32 Index = 0; Index < ShotCount; ++Index)
	{
		FTransform Shot = Initial;
		if (ShotCount > 1)
		{
			const float Offset = static_cast<float>(Index) - static_cast<float>(ShotCount - 1) * 0.5f;
			Shot.SetRotation(FRotator(0.f, Offset * 12.f, 0.f).Quaternion() * Initial.GetRotation());
			Shot.AddToTranslation(Initial.GetUnitAxis(EAxis::Y) * (Offset * 32.f));
		}
		if (auto* Effect = World->SpawnActorDeferred<AMagicEffect>(ClassToSpawn, Shot))
		{
			Effect->InitializeEffect(InContext, AttachToComp, Shot);
			if (!NewEffect) NewEffect = Effect;
		}
	}

	return NewEffect;
}

//不用依赖组件 这时候还没准备好组件 
void AMagicEffect::InitializeEffect(FEffectContext InContext, USceneComponent* InAttachComp,FTransform & SpawnTransform)
{
	MyContext = InContext;
	MyContext.Generation++;
	MyContext.SourceEffect = this;
	if (IsValid(MyContext.SkillLogic))
	{
		float FieldScale = 1.f;
		float ImpactScale = 1.f;
		if (ProjectileHitLimit > 0)
		{
			ProjectileHitLimit += FMath::RoundToInt(MyContext.SkillLogic->Bonus(TEXT("ExtraHits")));
		}
		if (FieldRadius > 0.f)
		{
			FieldScale += MyContext.SkillLogic->Bonus(TEXT("FieldRadiusPercent")) / 100.f;
			FieldRadius *= FieldScale;
			if (EffectConfig.LifeSpan > 0.f) EffectConfig.LifeSpan += MyContext.SkillLogic->Bonus(TEXT("FieldSeconds"));
			if (MyContext.Instigator && MyContext.Instigator->SkillComp) MyContext.Instigator->SkillComp->TrackField(this);
		}
		if (ImpactRadius > 0.f)
		{
			ImpactScale += MyContext.SkillLogic->Bonus(TEXT("ImpactRadiusPercent")) / 100.f;
			ImpactRadius *= ImpactScale;
		}
		SpawnTransform.SetScale3D(SpawnTransform.GetScale3D() * (FieldScale * ImpactScale));
	}
	// 先做组件初始化处理 在做 依赖组件的逻辑
	 FinishSpawning(SpawnTransform);
	auto Config = &EffectConfig;
	
   if (Config->LifeSpan>0) SetLifeSpan(Config->LifeSpan);
	
	// 如果需要吸附，则将容器本身挂载过去
	if (InAttachComp && (Config->SpawnSpace == EVfxSpawnSpace::AttachToInstigator || Config->
		SpawnSpace == EVfxSpawnSpace::AttachToVictim))
	{
		auto CombatComp=Cast<UCombatComponent>(InAttachComp->GetOwner()->GetComponentByClass(UCombatComponent::StaticClass()));
		const bool bKeepScaledRadius = (FieldRadius > 0.f || ImpactRadius > 0.f);
		AttachToComponent(CombatComp->GetEffectAttachSource( Config->SocketName), bKeepScaledRadius ? FAttachmentTransformRules::SnapToTargetNotIncludingScale : FAttachmentTransformRules::SnapToTargetIncludingScale,
		                 Config->SocketName);
		SetOwner(InAttachComp->GetOwner());
 
	}
	 
	 

}

 
 

void AMagicEffect::OnEffectOverlap(UPrimitiveComponent* OverlappedComponent, 
						 AActor* OtherActor, 
						 UPrimitiveComponent* OtherComp, 
						 int32 OtherBodyIndex, 
						 bool bFromSweep, 
						 const FHitResult& SweepResult)
{

	 
    
	// 调用抽离后的核心逻辑
	ProcessImpact(OtherActor, OtherComp, SweepResult);
//	GEngine->AddOnScreenDebugMessage(-1,5,FColor::Green,FString::Printf( TEXT("hit by c++,%s"),*OtherActor->GetName()));
 
 
	
	 
	 
}
void   AMagicEffect::ProcessImpact(AActor* OtherActor, UPrimitiveComponent* OtherComp, const FHitResult& HitResult)
{
	if (MyContext.Instigator==nullptr)return;
	
	 
	if (OtherActor==MyContext.Instigator)return;
	if (MyContext.IgnoreTargetSet.Contains(OtherActor))return;
	// 同阵营不互相伤害（怪物出招打到挡在前面的同伴、冰矢穿过友军）：直接忽略，不算命中
	if (const ACombatCharacter* OtherCombat = Cast<ACombatCharacter>(OtherActor))
	{
		const UCharacterDataComponent* MyData = MyContext.Instigator->CharacterDataComp;
		const UCharacterDataComponent* OtherData = OtherCombat->CharacterDataComp;
		if (MyData && OtherData && MyData->Faction != ECombatFaction::Neutral
			&& (MyData->Faction == OtherData->Faction
				|| (IsMonsterSideFaction(MyData->Faction) && IsMonsterSideFaction(OtherData->Faction))))
		{
			return;
		}
	}
	const bool bCountHit = ProjectileHitLimit > 0 && Cast<ACombatCharacter>(OtherActor);
	if (bCountHit)
	{
		MyContext.IgnoreTargetSet.Add(OtherActor);
		--ProjectileHitLimit;
	}
	if ((bCountHit && ProjectileHitLimit == 0) || (!bCountHit && EffectConfig.HitFirstTarget != EHitFirstTargetHandle::Keep))
	{
		
		if (IsValid(MainCollision)) MainCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);

		if (EffectConfig.HitFirstTarget == EHitFirstTargetHandle::Destroy) SetLifeSpan(0.3f);

	}
	auto targetActor = Cast<ACombatCharacter>(OtherActor);
	if (EffectConfig.HurtTargetWhenHit)
	{
		
		if (IsValid(targetActor) && IsValid(MyContext.Instigator))
		{
			MyContext.TargetActor = targetActor;

			MyContext.Instigator->CombatComp->TryHurtTarget(targetActor, MyContext);
		}
	}
	if (EffectConfig.ChildMode == ECreateChildMode::Hit)
	{
		FVector ImpactPoint=HitResult.ImpactPoint;
	 
		// 获取敌人碰撞体上距离我（子弹/火球）中心最近的点
		OtherComp->GetClosestPointOnCollision(GetActorLocation(), ImpactPoint, HitResult.BoneName);
	
	
		auto effect=SpawnMagicEffect(this,EffectConfig.NextEffect,MyContext, ImpactPoint,UKismetMathLibrary::MakeRotFromX(HitResult.ImpactNormal).Quaternion());
	}
	OnValidHit(targetActor);
}
void AMagicEffect::OnFlySphereHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (MyContext.Instigator==nullptr)return;
 
		
	 if (IsValid(MainCollision)) MainCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	 SetLifeSpan(0.3f);

 
	auto effect=SpawnMagicEffect(this,EffectConfig.NextEffect,MyContext, Hit.ImpactPoint,UKismetMathLibrary::MakeRotFromX(Hit.ImpactNormal).Quaternion());
	
}
