#pragma once

#include "CoreMinimal.h"
#include "basic_tps/Core/Effect/BuffLogicBase.h"
#include "ActionSpeedBuffTests.generated.h"

/** 仅用于自动化测试的冰缓减速 Buff（调用 OwnerBuff->ApplyActionSlow） */
UCLASS(Transient, NotBlueprintable, Hidden)
class UTestActionSlowBuff : public UBuffLogicBase
{
	GENERATED_BODY()
public:
	float SlowRatio = 0.3f;

	virtual void ApplyAttributesModify_Implementation() override
	{
		if (OwnerBuff)
		{
			OwnerBuff->ApplyActionSlow(SlowRatio);
		}
	}
};

/** 仅用于自动化测试的二层乘算减速 Buff（测试叠乘与 MinActionSpeed 下限） */
UCLASS(Transient, NotBlueprintable, Hidden)
class UTestActionMultiplyBuff : public UBuffLogicBase
{
	GENERATED_BODY()
public:
	float SpeedMultiplier = 0.5f;

	virtual void ApplyAttributesModify_Implementation() override
	{
		if (OwnerBuff)
		{
			OwnerBuff->MultiplyActionSpeed(SpeedMultiplier);
		}
	}
};

/** 仅用于自动化测试的直接赋值 ActionSpeed Buff（模拟蓝图直接 Set OwnerBuff->ActionSpeed） */
UCLASS(Transient, NotBlueprintable, Hidden)
class UTestDirectActionSpeedBuff : public UBuffLogicBase
{
	GENERATED_BODY()
public:
	float TargetActionSpeed = 0.6f;

	virtual void ApplyAttributesModify_Implementation() override
	{
		if (OwnerBuff)
		{
			OwnerBuff->ActionSpeed = TargetActionSpeed;
		}
	}
};

/** 仅用于自动化测试的冻结硬控 Buff（禁用移动与攻击） */
UCLASS(Transient, NotBlueprintable, Hidden)
class UTestFreezeControlBuff : public UBuffLogicBase
{
	GENERATED_BODY()
public:
	virtual void ApplyAttributesModify_Implementation() override
	{
		if (OwnerBuff)
		{
			OwnerBuff->bIsAttackAllowed = false;
			OwnerBuff->bIsMovementAllowed = false;
		}
	}
};
