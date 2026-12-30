// Fill out your copyright notice in the Description page of Project Settings.

#include "MonsterTelegraphComponent.h"

#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "basic_tps/Core/Character/BuffComponent.h"
#include "basic_tps/Core/Character/MonsterCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Effect/MagicEffect.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"

UMonsterTelegraphComponent::UMonsterTelegraphComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UMonsterTelegraphComponent::BeginPlay()
{
	Super::BeginPlay();

	bHpThresholdTriggered = false;
	bPendingThresholdTelegraph = false;
	if (HpThresholdMax > 0.0f && HpThresholdMax >= HpThresholdMin)
	{
		const float MinR = FMath::Clamp(HpThresholdMin, 0.05f, 0.95f);
		const float MaxR = FMath::Clamp(HpThresholdMax, MinR, 0.95f);
		HpThresholdRatio = FMath::FRandRange(MinR, MaxR);
	}
	else
	{
		HpThresholdRatio = -1.0f;
	}
}

void UMonsterTelegraphComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearTelegraph();
	Super::EndPlay(EndPlayReason);
}

AMonsterCharacter* UMonsterTelegraphComponent::GetMonsterOwner() const
{
	return Cast<AMonsterCharacter>(GetOwner());
}

int32 UMonsterTelegraphComponent::FindTelegraphMove(
	const AMonsterCharacter* Monster,
	float Distance,
	bool bIgnoreDistance,
	float MinRangeSlack,
	float MaxRangeSlack) const
{
	if (!Monster || !Monster->SkillComp || Monster->AttackMoves.IsEmpty())
	{
		return -1;
	}
	int32 BestIdx = -1;
	float BestScore = -1.0f;
	for (int32 Idx = 0; Idx < Monster->AttackMoves.Num(); ++Idx)
	{
		const FMonsterAttackMove& Move = Monster->AttackMoves[Idx];
		if (Move.SkillID <= 0 || Move.bComboOnly || !Move.bSuperArmor || !Move.bTelegraphOnSuperArmor)
		{
			continue;
		}
		if (!bIgnoreDistance)
		{
			const float MinAllowed = FMath::Max(0.0f, Move.MinRange - MinRangeSlack);
			const float MaxAllowed = Move.MaxRange + (Move.bRanged ? 0.0f : MaxRangeSlack);
			if (Distance < MinAllowed || Distance > MaxAllowed)
			{
				continue;
			}
		}
		if (!Monster->SkillComp->IsSkillReady(Move.SkillID))
		{
			continue;
		}
		const float Score = Move.Weight + ((Move.bRanged == Monster->bRangedFighter) ? 10.0f : 0.0f);
		if (Score > BestScore)
		{
			BestScore = Score;
			BestIdx = Idx;
		}
	}
	return BestIdx;
}

int32 UMonsterTelegraphComponent::PickPendingThresholdMove(float Distance) const
{
	if (!bPendingThresholdTelegraph)
	{
		return -1;
	}
	// 与普通选招保持一致：严格校验 MinRange / MaxRange，确保通过 AIController::TryAttack 的距离检查
	return FindTelegraphMove(GetMonsterOwner(), Distance, false, 0.0f, 0.0f);
}

bool UMonsterTelegraphComponent::HandleOwnerHurt(float IncomingDamage)
{
	AMonsterCharacter* Monster = GetMonsterOwner();
	if (!Monster || bHpThresholdTriggered || HpThresholdRatio <= 0.0f
		|| IncomingDamage <= 0.0f || !IsValid(Monster->CharacterDataComp) || Monster->AttackMoves.IsEmpty())
	{
		return false;
	}

	const int32 MaxHP = Monster->CharacterDataComp->GetMaxHP();
	if (MaxHP <= 0)
	{
		return false;
	}
	// SelfOnHurt 在扣血前调用：OldHP 为扣血前，NewHP 为扣血后
	const int32 OldHP = Monster->CharacterDataComp->GetCurrentHP();
	const int32 NewHP = OldHP - FMath::RoundToInt(IncomingDamage);
	if (NewHP <= 0)
	{
		return false;
	}

	const float OldRatio = static_cast<float>(OldHP) / static_cast<float>(MaxHP);
	const float NewRatio = static_cast<float>(NewHP) / static_cast<float>(MaxHP);
	if (!(OldRatio > HpThresholdRatio && NewRatio <= HpThresholdRatio))
	{
		return false;
	}

	// 必须拥有至少一招带预警的不可打断招式（木桩、蝙蝠、无霸体招的普通远程怪不触发）
	if (FindTelegraphMove(Monster, 0.0f, true, 0.0f, 0.0f) < 0)
	{
		bHpThresholdTriggered = true;
		return false;
	}

	bHpThresholdTriggered = true;

	// 若此刻已经在放不可打断霸体招，本次阈值需求已满足，不打断当前霸体招
	if (Monster->IsInSuperArmorMove())
	{
		return false;
	}

	AActor* Target = Monster->GetAttackTargetActor();
	if (!IsValid(Target))
	{
		if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(Monster, 0))
		{
			Monster->SetAttackTarget(PlayerPawn);
			Target = PlayerPawn;
		}
	}

	const bool bHardCC = (Monster->BuffComp && Monster->BuffComp->GetEffectiveActionSpeed() <= 0.0f);
	const float Dist = IsValid(Target) ? FVector::Dist2D(Target->GetActorLocation(), Monster->GetActorLocation()) : 0.0f;
	// 立即原地反击仍校验 MinRange（允许 40cm 容差），避免贴脸时误选远程/突进重招
	const int32 MoveIdx = (!bHardCC && IsValid(Target)) ? FindTelegraphMove(Monster, Dist, false, 40.0f, 100.0f) : -1;

	if (MoveIdx < 0)
	{
		bPendingThresholdTelegraph = true;
		Monster->RequestCounter(6.0f, true);
		return false;
	}

	if (Monster->HitSound)
	{
		UGameplayStatics::PlaySoundAtLocation(Monster, Monster->HitSound, Monster->GetActorLocation());
	}
	Monster->ResetHitReactForCounter();
	if (Monster->StartAttackMove(MoveIdx, Target))
	{
		return true;
	}

	bPendingThresholdTelegraph = true;
	Monster->RequestCounter(6.0f, true);
	return false;
}

void UMonsterTelegraphComponent::NotifyMoveStarted(
	const FMonsterAttackMove& Move,
	bool bFromCounterSuperArmor,
	bool& OutSuperArmor,
	float& InOutWindupDuration,
	float& InOutWindupPlayRate)
{
	const bool bFromThresholdTelegraph = bPendingThresholdTelegraph && Move.bSuperArmor && Move.bTelegraphOnSuperArmor;
	if (bFromThresholdTelegraph)
	{
		bPendingThresholdTelegraph = false;
	}

	OutSuperArmor = Move.bSuperArmor || bFromCounterSuperArmor || bFromThresholdTelegraph;
	if (bFromCounterSuperArmor && InOutWindupDuration <= 0.0f && FallbackCounterWindupDuration > 0.0f)
	{
		InOutWindupDuration = FallbackCounterWindupDuration;
		InOutWindupPlayRate = FallbackCounterWindupPlayRate;
	}

	if (OutSuperArmor && (Move.bTelegraphOnSuperArmor || bFromCounterSuperArmor || bFromThresholdTelegraph))
	{
		TriggerTelegraph();

		// 红光出招统一按标准普攻的 250% 结算。只覆盖本次施放，临时反击不会改变后续普攻。
		const AMonsterCharacter* Monster = GetMonsterOwner();
		if (ActiveTelegraphEffect.IsValid() && Monster && Monster->SkillComp)
		{
			if (USkillLogicBase* Logic = Monster->SkillComp->ActiveSkillLogic.Get(); IsValid(Logic))
			{
				Logic->DamagePercent = 250;
			}
		}
	}
}

void UMonsterTelegraphComponent::ResolveWeaponTipAttachment(
	const AMonsterCharacter* Monster,
	USceneComponent*& OutParent,
	FName& OutSocket,
	FVector& OutRelativeOffset) const
{
	OutParent = Monster ? Monster->GetMesh() : nullptr;
	OutSocket = NAME_None;
	OutRelativeOffset = FVector(55.0f, 0.0f, 125.0f);
	if (!Monster)
	{
		return;
	}

	USkeletalMeshComponent* SkelMesh = Monster->GetMesh();
	if (SkelMesh && !TelegraphWeaponSocket.IsNone() && SkelMesh->DoesSocketExist(TelegraphWeaponSocket))
	{
		OutParent = SkelMesh;
		OutSocket = TelegraphWeaponSocket;
		OutRelativeOffset = FVector::ZeroVector;
		return;
	}

	// 自动查找手持武器 StaticMeshComponent（排除盾牌、箭袋、箭矢），取包围盒最长轴远离握柄的一端作为武器尖点
	TArray<UStaticMeshComponent*> StaticMeshes;
	Monster->GetComponents<UStaticMeshComponent>(StaticMeshes);
	UStaticMeshComponent* BestWeapon = nullptr;
	int32 BestScore = -1;
	for (UStaticMeshComponent* SM : StaticMeshes)
	{
		if (!IsValid(SM) || !SM->IsVisible() || !SM->GetStaticMesh())
		{
			continue;
		}
		const FString CompName = SM->GetName();
		if (CompName.Contains(TEXT("Shield")) || CompName.Contains(TEXT("Quiver")) || CompName.Contains(TEXT("Arrow")))
		{
			continue;
		}
		int32 Score = 0;
		if (CompName.Contains(TEXT("Weapon")) || CompName.Contains(TEXT("Sword")) || CompName.Contains(TEXT("Blade"))
			|| CompName.Contains(TEXT("Axe")) || CompName.Contains(TEXT("Staff")) || CompName.Contains(TEXT("Mace"))
			|| CompName.Contains(TEXT("Spear")) || CompName.Contains(TEXT("Scythe")))
		{
			Score += 10;
		}
		const FName AttachedSock = SM->GetAttachSocketName();
		if (AttachedSock.ToString().Contains(TEXT("Weapon")) || AttachedSock.ToString().Contains(TEXT("hand_r")))
		{
			Score += 5;
		}
		if (SM->ComponentHasTag(TEXT("DropOnDeath")))
		{
			Score += 2;
		}
		if (Score > BestScore)
		{
			BestScore = Score;
			BestWeapon = SM;
		}
	}

	if (BestWeapon && BestScore > 0)
	{
		const FBox LocalBox = BestWeapon->GetStaticMesh()->GetBoundingBox();
		const FVector Extent = LocalBox.GetExtent();
		const FVector Center = LocalBox.GetCenter();
		FVector TipLocal = Center;
		if (Extent.Z >= Extent.X && Extent.Z >= Extent.Y)
		{
			const double FarZ = FMath::Abs(LocalBox.Max.Z) >= FMath::Abs(LocalBox.Min.Z) ? LocalBox.Max.Z : LocalBox.Min.Z;
			TipLocal.Z = FMath::Lerp(Center.Z, FarZ, 0.90);
		}
		else if (Extent.X >= Extent.Y)
		{
			const double FarX = FMath::Abs(LocalBox.Max.X) >= FMath::Abs(LocalBox.Min.X) ? LocalBox.Max.X : LocalBox.Min.X;
			TipLocal.X = FMath::Lerp(Center.X, FarX, 0.90);
		}
		else
		{
			const double FarY = FMath::Abs(LocalBox.Max.Y) >= FMath::Abs(LocalBox.Min.Y) ? LocalBox.Max.Y : LocalBox.Min.Y;
			TipLocal.Y = FMath::Lerp(Center.Y, FarY, 0.90);
		}
		OutParent = BestWeapon;
		OutSocket = NAME_None;
		OutRelativeOffset = TipLocal;
		return;
	}

	// 无独立武器模型时回退至右手骨骼或武器插槽
	if (SkelMesh)
	{
		static const FName FallbackSockets[] = {
			FName(TEXT("WeaponRight_Socket")),
			FName(TEXT("hand_r")),
			FName(TEXT("REAPER_-R-Hand")),
			FName(TEXT("Bip001-R-Hand"))
		};
		for (const FName& SockName : FallbackSockets)
		{
			if (SkelMesh->DoesSocketExist(SockName))
			{
				OutParent = SkelMesh;
				OutSocket = SockName;
				OutRelativeOffset = FVector(0.0f, 0.0f, 20.0f);
				return;
			}
		}
	}
}

void UMonsterTelegraphComponent::TriggerTelegraph()
{
	ClearTelegraph();

	AMonsterCharacter* Monster = GetMonsterOwner();
	UWorld* WorldRef = GetWorld();
	if (!Monster || !Monster->IsAlive() || !WorldRef || !TelegraphEffectClass)
	{
		return;
	}

	USceneComponent* AttachParent = nullptr;
	FName AttachSocket = NAME_None;
	FVector RelativeOffset = FVector::ZeroVector;
	ResolveWeaponTipAttachment(Monster, AttachParent, AttachSocket, RelativeOffset);
	if (!IsValid(AttachParent))
	{
		return;
	}

	const FTransform BaseXform = AttachSocket.IsNone()
		? AttachParent->GetComponentTransform()
		: AttachParent->GetSocketTransform(AttachSocket);
	FTransform SpawnTransform(BaseXform.GetRotation(), BaseXform.TransformPosition(RelativeOffset));

	FEffectContext Ctx;
	Ctx.Instigator = Monster;

	AMagicEffect* Effect = WorldRef->SpawnActorDeferred<AMagicEffect>(
		TelegraphEffectClass,
		SpawnTransform,
		Monster,
		Monster,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Effect)
	{
		return;
	}

	// 表现层（星芒/粒子、点光源颜色与亮度、闪光曲线、提示音与时长）完全由 AMagicEffect 蓝图子类自身驱动
	Effect->InitializeEffect(Ctx, nullptr, SpawnTransform);
	Effect->AttachToComponent(AttachParent, FAttachmentTransformRules::KeepRelativeTransform, AttachSocket);
	Effect->SetActorRelativeLocation(RelativeOffset);
	Effect->SetActorRelativeRotation(FRotator::ZeroRotator);
	ActiveTelegraphEffect = Effect;
}

void UMonsterTelegraphComponent::ClearTelegraph()
{
	if (AMagicEffect* Effect = ActiveTelegraphEffect.Get())
	{
		Effect->Destroy();
	}
	ActiveTelegraphEffect.Reset();
}
