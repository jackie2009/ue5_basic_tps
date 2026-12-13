#pragma once

#include "CoreMinimal.h"
#include "BuffLogicBase.h"
#include "BuffLogic_RuneHaste.generated.h"

/** 战纹「追猎」：英雄纯移动速度 +Value%（同类重复获得时刷新时间） */
UCLASS()
class BASIC_TPS_API UBuffLogic_RuneHaste : public UBuffLogicBase
{
	GENERATED_BODY()

public:
	UBuffLogic_RuneHaste()
	{
		BuffAddMode = EBuffAddMode::Replace;
	}

	virtual void ApplyAttributesModify_Implementation() override
	{
		if (OwnerBuff)
		{
			OwnerBuff->MultiplyMoveSpeed(1.0f + FMath::Max(0, Value) / 100.0f);
		}
	}
};
