#include "CombatStatusComponent.h"

#include "CombatCharacter.h"
#include "Engine/World.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Data/CombatTypes.h"
#include "basic_tps/Core/Utils/CombatCalculator.h"

UCombatStatusComponent::UCombatStatusComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

ACombatCharacter* UCombatStatusComponent::GetOwnerCharacter() const
{
	return Cast<ACombatCharacter>(GetOwner());
}

double UCombatStatusComponent::Now() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

float UCombatStatusComponent::GetStatusDurationScale() const
{
	const ACombatCharacter* Owner = GetOwnerCharacter();
	const int32 Resist = (Owner && Owner->CharacterDataComp) ? Owner->CharacterDataComp->GetAttr(AttributeEnum::StatusResist) : 0;
	return 1.0f - FMath::Clamp(Resist, 0, 75) / 100.0f;
}

bool UCombatStatusComponent::IsBurning() const { return Now() < BurnEndTime; }
bool UCombatStatusComponent::IsChilled() const { return Now() < ChillEndTime; }
bool UCombatStatusComponent::IsFrozen() const { return Now() < FrozenEndTime; }
bool UCombatStatusComponent::IsPoisoned() const { return Now() < PoisonEndTime; }

void UCombatStatusComponent::ApplyBurn(ACombatCharacter* Instigator, float FireDamage)
{
	const ACombatCharacter* Owner = GetOwnerCharacter();
	if (!Owner || !Owner->IsAlive() || FireDamage <= 0.0f || BurnDamageRatio <= 0.0f) return;

	const float NewDps = FireDamage * BurnDamageRatio / FMath::Max(0.1f, BurnDuration);
	if (IsBurning() && NewDps < BurnDamagePerSecond)
	{
		return; // 已有更强的灼烧
	}
	const double T = Now();
	if (!IsBurning())
	{
		NextBurnTickTime = T + BurnTickInterval;
		BurnDamageCarry = 0.0f;
	}
	BurnDamagePerSecond = NewDps;
	BurnEndTime = T + BurnDuration;
	BurnInstigator = Instigator;
	UpdateTickEnabled();
}

void UCombatStatusComponent::ApplyChill()
{
	const ACombatCharacter* Owner = GetOwnerCharacter();
	if (!Owner || !Owner->IsAlive()) return;
	if (IsFrozen()) return; // 冻结期间不再叠冰缓

	const double T = Now();
	const float Scale = GetStatusDurationScale();
	if (!IsChilled())
	{
		ChillStackCount = 0;
	}
	++ChillStackCount;

	const bool bIsBoss = Owner->CharacterDataComp && Owner->CharacterDataComp->bIsBoss;
	if (!bIsBoss && ChillStackCount >= FreezeStacks)
	{
		FrozenEndTime = T + FreezeDuration * Scale;
		ChillEndTime = -1.0;
		ChillStackCount = 0;
	}
	else
	{
		ChillEndTime = T + ChillDuration * Scale;
	}
	UpdateTimeDilation();
	UpdateTickEnabled();
}

void UCombatStatusComponent::ApplyPoison()
{
	const ACombatCharacter* Owner = GetOwnerCharacter();
	if (!Owner || !Owner->IsAlive()) return;
	PoisonEndTime = Now() + PoisonDuration * GetStatusDurationScale();
	UpdateTickEnabled();
}

void UCombatStatusComponent::ClearAllStatus()
{
	BurnEndTime = ChillEndTime = FrozenEndTime = PoisonEndTime = -1.0;
	BurnDamagePerSecond = 0.0f;
	BurnDamageCarry = 0.0f;
	ChillStackCount = 0;
	BurnInstigator.Reset();
	UpdateTimeDilation();
	UpdateTickEnabled();
}

void UCombatStatusComponent::UpdateTimeDilation()
{
	AActor* Owner = GetOwner();
	if (!Owner) return;

	float Target = 1.0f;
	if (IsFrozen())
	{
		Target = FreezeTimeDilation;
	}
	else if (IsChilled())
	{
		Target = 1.0f - FMath::Clamp(ChillSlowPercent, 0.0f, 90.0f) / 100.0f;
	}

	// 只在本组件的目标值变化时写入，避免覆盖别的系统设置的时间膨胀
	if (!FMath::IsNearlyEqual(Target, AppliedTimeDilation))
	{
		Owner->CustomTimeDilation = Target;
		AppliedTimeDilation = Target;
	}
}

void UCombatStatusComponent::UpdateTickEnabled()
{
	const bool bNeedTick = IsBurning() || IsChilled() || IsFrozen() || IsPoisoned() || !FMath::IsNearlyEqual(AppliedTimeDilation, 1.0f);
	SetComponentTickEnabled(bNeedTick);
}

void UCombatStatusComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	ACombatCharacter* Owner = GetOwnerCharacter();
	if (!Owner || !Owner->IsAlive())
	{
		ClearAllStatus();
		return;
	}

	// 灼烧：按固定间隔结算，计时用世界时间（冻结也照样掉血）
	const double T = Now();
	while (NextBurnTickTime > 0.0 && T >= NextBurnTickTime && NextBurnTickTime <= BurnEndTime + KINDA_SMALL_NUMBER)
	{
		BurnDamageCarry += BurnDamagePerSecond * BurnTickInterval;
		const int32 Whole = FMath::FloorToInt(BurnDamageCarry);
		if (Whole > 0)
		{
			BurnDamageCarry -= Whole;
			UCombatCalculator::ApplyExtraDamage(BurnInstigator.Get(), Owner, -1, static_cast<float>(Whole));
			if (!Owner->IsAlive())
			{
				ClearAllStatus();
				return;
			}
		}
		NextBurnTickTime += BurnTickInterval;
	}
	if (!IsBurning())
	{
		NextBurnTickTime = -1.0;
		BurnDamagePerSecond = 0.0f;
	}

	UpdateTimeDilation();
	UpdateTickEnabled();
}
