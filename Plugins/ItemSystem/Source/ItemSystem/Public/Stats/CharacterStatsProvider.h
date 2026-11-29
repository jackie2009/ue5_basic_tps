#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "CharacterStatsProvider.generated.h"

/** 属性面板的一行（名称 + 已格式化好的数值） */
USTRUCT(BlueprintType)
struct ITEMSYSTEM_API FCharacterStatLine
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Stats")
	FString Name;

	UPROPERTY(BlueprintReadWrite, Category = "Stats")
	FString Value;

	/** 显示强调：0 = 普通，1 = 数值为 0（灰显），2 = 需要注意（中毒、抗性封顶等） */
	UPROPERTY(BlueprintReadWrite, Category = "Stats")
	uint8 Emphasis = 0;

	FCharacterStatLine() = default;
	FCharacterStatLine(const FString& InName, const FString& InValue, uint8 InEmphasis = 0)
		: Name(InName), Value(InValue), Emphasis(InEmphasis)
	{
	}
};

/** 属性面板的一个分类框（状态、输出、防御……） */
USTRUCT(BlueprintType)
struct ITEMSYSTEM_API FCharacterStatSection
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Stats")
	FString Title;

	UPROPERTY(BlueprintReadWrite, Category = "Stats")
	TArray<FCharacterStatLine> Lines;
};

/**
 * 角色属性数据来源。插件不认识游戏里的角色类，由角色（例如英雄）实现这个接口，
 * 把“当前总属性 + 状态”整理成分类好的文字行，交给背包界面左侧的属性面板显示。
 */
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UCharacterStatsProvider : public UInterface
{
	GENERATED_BODY()
};

class ITEMSYSTEM_API ICharacterStatsProvider
{
	GENERATED_BODY()

public:
	/** 按显示顺序填充分类与行；每次刷新面板都会调用，数值要取当前值 */
	virtual void GetCharacterStatSections(TArray<FCharacterStatSection>& OutSections) = 0;
};
