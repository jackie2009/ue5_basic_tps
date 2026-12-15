#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/DataTable.h"
#include "CharacterLevelSettings.generated.h"

/** Project Settings > Game > Character Level */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Character Level"))
class BASIC_TPS_API UCharacterLevelSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 角色逐级经验与属性提升配置表（行结构 FCharacterLevelRow） */
	UPROPERTY(Config, EditAnywhere, Category = "Config", meta = (DisplayName = "角色升级表 (DT_CharacterLevel)"))
	TSoftObjectPtr<UDataTable> LevelTableAsset =
		TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/TableData/DT_CharacterLevel.DT_CharacterLevel")));

	/** 角色经验获取倍率（默认 1.0；调试/测试可临时调大） */
	UPROPERTY(Config, EditAnywhere, Category = "Progression", meta = (DisplayName = "经验倍率", ClampMin = "0.0", ClampMax = "100.0"))
	float ExpMultiplier = 1.0f;
};
