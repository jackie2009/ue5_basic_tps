// Fill out your copyright notice in the Description page of Project Settings.


#include "MonsterDataComponent.h"

#include "CharacterDataComponent.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/TableData/MonsterBaseVo.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "Kismet/GameplayStatics.h"

 
UMonsterDataComponent::UMonsterDataComponent()
{
 
	PrimaryComponentTick.bCanEverTick = false;


	 
 
}

void UMonsterDataComponent::BeginPlay()
{
	Super::BeginPlay();
     
	 
 }
 
  void UMonsterDataComponent::InitWithBaseID(int32 BaseID)
{
	auto* TableManager = UTableDataManagerSubsystem::Get();
    
	if (!TableManager) return; // 如果在构造函数或非法时机调用，这里会直接拦截
 
	 auto dataPtr=TableManager->MonsterBaseMap.Find(BaseID);
	 if (!dataPtr) return;
	  baseVo= *dataPtr;
	 
	CalBaseAttributes();

	auto* BaseDataComp = GetOwner() ? GetOwner()->FindComponentByClass<UCharacterDataComponent>() : nullptr;
    
	 
	if (!BaseDataComp) return;
	BaseDataComp->displayName=baseVo->Name;
	BaseDataComp->SetCurrentHP(BaseDataComp->GetMaxHP());
}
void UMonsterDataComponent::CalBaseAttributes()
{
	auto* BaseDataComp = GetOwner() ? GetOwner()->FindComponentByClass<UCharacterDataComponent>() : nullptr;
	if (!BaseDataComp || !baseVo) return;

	// Attributes 数组第 i 位 = 属性 i+1（统一属性 ID 表）
	int32 NewBase[AttributeEnum::MAX];
	FMemory::Memzero(NewBase, sizeof(NewBase));
	const int32 CopyCount = FMath::Min((int32)AttributeEnum::MAX - 1, baseVo->Attributes.Num());
	for (int32 i = 0; i < CopyCount; ++i)
	{
		NewBase[i + 1] = baseVo->Attributes[i];
	}
	BaseDataComp->ApplyBaseAttributes(NewBase, AttributeEnum::MAX);

	// 怪物等级 = 区域等级（护甲公式 K 用）；nameColor #A335EE = Boss（不会被冻结）
	BaseDataComp->Level = FMath::Max(1, baseVo->Lvl);
	BaseDataComp->bIsElite = baseVo->nameColor.Contains(TEXT("0070DD"), ESearchCase::IgnoreCase);
	BaseDataComp->bIsBoss = baseVo->nameColor.Contains(TEXT("A335EE"), ESearchCase::IgnoreCase);
}
