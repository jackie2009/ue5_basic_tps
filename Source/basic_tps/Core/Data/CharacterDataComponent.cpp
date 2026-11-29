// Fill out your copyright notice in the Description page of Project Settings.


#include "CharacterDataComponent.h"
 
#include "Kismet/GameplayStatics.h"

 
UCharacterDataComponent::UCharacterDataComponent()
{
 
	PrimaryComponentTick.bCanEverTick = false;
	FMemory::Memzero(Attributes, sizeof(Attributes));
	FMemory::Memzero(BaseAttributes, sizeof(BaseAttributes));
	// 未初始化前的占位血量 1。同时记进 BaseAttributes，第一次 ApplyBaseAttributes 按差值写入时会被替换掉，
	// 否则所有角色的最大生命都会多 1（例如表里 999 显示成 1000）
	Attributes[AttributeEnum::HP]=1;
	BaseAttributes[AttributeEnum::HP]=1;
	SetCurrentHP(Attributes[AttributeEnum::HP]);
 
}

int32 UCharacterDataComponent::GetCurrentHP() 
{
	return  Hp;
}

int32 UCharacterDataComponent::GetMaxHP() 
{
	return Attributes[AttributeEnum::HP];
}

void UCharacterDataComponent::SetCurrentHP(int value) 
{
	Hp=value;
 
}

void UCharacterDataComponent::AddCurrentHP(int value) 
{
	Hp = FMath::Clamp(Hp + value, 0, GetMaxHP());
 
}

bool UCharacterDataComponent::CostCurrentHP(int value) 
{
	 
	Hp = FMath::Clamp(Hp - value, 0, GetMaxHP());
	return true;
 }

int32 UCharacterDataComponent::GetCurrentMP() 
{
	return  Mp;
}

int32 UCharacterDataComponent::GetMaxMP() 
{
	return Attributes[AttributeEnum::MP];
}

void UCharacterDataComponent::SetCurrentMP(int value) 
{
	Mp=value;
 
}

void UCharacterDataComponent::AddCurrentMP(int value) 
{
	Mp = FMath::Clamp(Mp + value, 0, GetMaxMP());
 
}

bool UCharacterDataComponent::CostCurrentMP(int value) 
{
	 if (Mp<value) return false;
	Mp = FMath::Clamp(Mp - value, 0, GetMaxMP());
	return  true;
}

int32 UCharacterDataComponent::GetAttribute(int32 AttributeID)
{
	 
	// 检查：不能小于0，且必须小于枚举的最大值
	if (AttributeID >= 0 && AttributeID <  AttributeEnum::MAX)
	{
		 
		 return Attributes[AttributeID];
	}
	return 0;
}

 
int32 UCharacterDataComponent::AddAttribute(int32 AttributeID,int32 value)
{
	 
	// 检查：不能小于0，且必须小于枚举的最大值
	if (AttributeID >= 0 && AttributeID <  AttributeEnum::MAX)
	{
		Attributes[AttributeID]+=value;
		return Attributes[AttributeID];
	}
	return 0;
}

void UCharacterDataComponent::ApplyBaseAttributes(const int32* NewBase, int32 Count)
{
	if (!NewBase) return;
	const int32 OldMaxHP = GetMaxHP();
	const int32 N = FMath::Clamp(Count, 0, (int32)AttributeEnum::MAX);
	for (int32 i = 0; i < AttributeEnum::MAX; ++i)
	{
		const int32 NewValue = i < N ? NewBase[i] : 0;
		Attributes[i] += NewValue - BaseAttributes[i];
		BaseAttributes[i] = NewValue;
	}
	const int32 NewMaxHP = GetMaxHP();
	if (NewMaxHP > OldMaxHP)
	{
		Hp += NewMaxHP - OldMaxHP;
	}
	Hp = FMath::Clamp(Hp, 0, NewMaxHP);
}
