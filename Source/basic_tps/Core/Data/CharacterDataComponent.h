#pragma once

#include "CoreMinimal.h"
 
#include "CombatTypes.h"
#include "GameplayTagContainer.h"
#include "CharacterDataComponent.generated.h"

UCLASS()
class BASIC_TPS_API UCharacterDataComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UCharacterDataComponent();
    UFUNCTION(BlueprintCallable,BlueprintPure, Category = "CharacterData")
    int32 GetCurrentHP();
    UFUNCTION(BlueprintCallable,BlueprintPure, Category = "CharacterData")
    int32 GetMaxHP();
    UFUNCTION(BlueprintCallable, Category = "CharacterData")
    void SetCurrentHP(int value);
    UFUNCTION(BlueprintCallable, Category = "CharacterData")
    void AddCurrentHP(int value);
    UFUNCTION(BlueprintCallable, Category = "CharacterData")
    bool CostCurrentHP(int value);

    UFUNCTION(BlueprintCallable,BlueprintPure, Category = "CharacterData")
    int32 GetCurrentMP();
    UFUNCTION(BlueprintCallable,BlueprintPure, Category = "CharacterData")
    int32 GetMaxMP();
    UFUNCTION(BlueprintCallable, Category = "CharacterData")
    void SetCurrentMP(int value);
    UFUNCTION(BlueprintCallable, Category = "CharacterData")
    void AddCurrentMP(int value);
    UFUNCTION(BlueprintCallable, Category = "CharacterData")
    bool CostCurrentMP(int value);
    
    UFUNCTION(BlueprintCallable,BlueprintPure, Category = "CharacterData")
    int32 GetAttribute(int32 AttributeID);
    
    UFUNCTION(BlueprintCallable, Category = "CharacterData")
    int32 AddAttribute(int32 AttributeID,int32 value);

    /** 只读查询（越界返回 0） */
    int32 GetAttr(int32 AttributeID) const
    {
        return (AttributeID >= 0 && AttributeID < AttributeEnum::MAX) ? Attributes[AttributeID] : 0;
    }

    /**
     * 写入新的基础属性（表格 + 装备），按“新基础 − 旧基础”的差值调整 Attributes，
     * 这样 Buff 通过 AddAttribute 加上去的数值不会被覆盖。
     * 生命上限变大时当前生命同步增加，变小时截到上限。
     */
    void ApplyBaseAttributes(const int32* NewBase, int32 Count);
   
   
private:
   
    int32 Hp = 100;
    int32 Mp = 100;
    
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat")
    ECombatFaction Faction = ECombatFaction::Neutral;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat")
    FGameplayTagContainer ActionTags;
    int32 Attributes[AttributeEnum::MAX];
    /** 上一次写入的基础属性（表格 + 装备），用于按差值更新 Attributes */
    int32 BaseAttributes[AttributeEnum::MAX];

    /** 生效武器的底材伤害（已乘武器伤害强化%），怪物为 0 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Attributes")
    int32 WeaponDamageMin = 0;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Attributes")
    int32 WeaponDamageMax = 0;
    /** 生效武器的物理子类型（EWeaponPhysType：0 无，1 钝器，2 锐器） */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Attributes")
    int32 WeaponPhysType = 0;

    /** Boss 不会被冻结（怪物表 nameColor 为 #A335EE 时自动设置） */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
    bool bIsBoss = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
    bool bIsElite = false;
      
    UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Combat")
    int32 Level = 1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite, Category = "Combat")
 
    
    FString displayName ="???";
 

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat")
    float AttackRange = 180.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat")
    float AutoAttackInterval = 1.0f;

    
};
