// Fill out your copyright notice in the Description page of Project Settings.


#include "HeroDataComponent.h"

#include "CharacterDataComponent.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/CharacterLevel/CharacterLevelSubsystem.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Equipment/EquipmentComponent.h"
#include "GameFramework/Controller.h"
#include "Stats/EquipmentStatsLibrary.h"


UHeroDataComponent::UHeroDataComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UHeroDataComponent::BeginPlay()
{
	Super::BeginPlay();
	UpdateLevel(1);
	auto* BaseDataComp = GetOwner() ? GetOwner()->FindComponentByClass<UCharacterDataComponent>() : nullptr;
	auto* Hero = Cast<AHeroCharacter>(GetOwner());

	if (BaseDataComp)
	{
		BaseDataComp->SetCurrentHP(BaseDataComp->Attributes[AttributeEnum::HP]);
		if (Hero)
		{
			Hero->SyncStaminaZoneConfig();
			// 英雄以普通区满体力进入战斗（活力区需通过药水或增益激活）
			BaseDataComp->SetCurrentMP(Hero->GetNormalStaminaCap());
		}
		else
		{
			BaseDataComp->SetCurrentMP(BaseDataComp->Attributes[AttributeEnum::MP]);
		}
	}
}

void UHeroDataComponent::UpdateLevel(int32 level)
{
	// 传入 this，函数会自动判断当前环境是否能拿 Subsystem
	auto* TableManager = UTableDataManagerSubsystem::Get();

	if (!TableManager) return; // 如果在构造函数或非法时机调用，这里会直接拦截

	if (auto dataPtr = TableManager->RoleLevelBaseMap.Find(Job * 1000 + level))
	{
		levelBaseVo = *dataPtr;
	}
	CalBaseAttributes();
}

void UHeroDataComponent::CalBaseAttributes()
{
	auto* BaseDataComp = GetOwner() ? GetOwner()->FindComponentByClass<UCharacterDataComponent>() : nullptr;
	if (!BaseDataComp) return;

	// 1. 表格基础属性：Attributes 数组第 i 位 = 属性 i+1（统一属性 ID 表）
	int32 NewBase[AttributeEnum::MAX];
	FMemory::Memzero(NewBase, sizeof(NewBase));
	if (levelBaseVo)
	{
		const int32 CopyCount = FMath::Min((int32)AttributeEnum::MAX - 1, levelBaseVo->Attributes.Num());
		for (int32 i = 0; i < CopyCount; ++i)
		{
			NewBase[i + 1] = levelBaseVo->Attributes[i];
		}
	}

	// 1.5 角色升级成长：只累加生命（属性 1）与体质（属性 45），不随等级加攻防
	if (const UCharacterLevelSubsystem* LevelSub = UCharacterLevelSubsystem::GetForActor(GetOwner()))
	{
		NewBase[AttributeEnum::HP] += LevelSub->GetLevelBonusHP();
		NewBase[AttributeEnum::Constitution] += LevelSub->GetLevelBonusConstitution();
	}

	// 2. 装备属性（装备栏挂在玩家控制器上，由 ItemSystemUI 创建）
	FEquipmentStatSummary Equip;
	const UEquipmentComponent* Equipment = nullptr;
	if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		if (const AController* Controller = OwnerPawn->GetController())
		{
			Equipment = Controller->FindComponentByClass<UEquipmentComponent>();
			if (Equipment)
			{
				Equip = UEquipmentStatsLibrary::Summarize(Equipment);
			}
		}
	}
	const int32 EquipCount = FMath::Min((int32)AttributeEnum::MAX, Equip.Attributes.Num());
	for (int32 i = 0; i < EquipCount; ++i)
	{
		NewBase[i] += Equip.Attributes[i];
	}

	// 元素总开关：武器带哪种附加元素伤害，全身（装备 + 表格）的这种元素才生效；武器没有的元素不起作用。
	// 所以不用武器打的技能（取消“计算装备元素伤害”的盾击等）、空手，都不带元素。Buff 加的元素属性不受影响。
	{
		const FItemInstance Weapon = (Equipment && Equip.ActiveWeaponSlot != EEquipSlot::None) ? Equipment->GetItem(Equip.ActiveWeaponSlot) : FItemInstance();
		auto WeaponHas = [&Weapon](int32 AttrID)
		{
			for (const TPair<int32, int32>& Pair : Weapon.DynamicAttributes)
			{
				if (Pair.Key % 1000 == AttrID && Pair.Value > 0) return true;
			}
			return false;
		};
		for (const int32 ElementAttr : { (int32)AttributeEnum::ElementFire, (int32)AttributeEnum::ElementIce, (int32)AttributeEnum::ElementLightning })
		{
			if (!WeaponHas(ElementAttr))
			{
				NewBase[ElementAttr] = 0;
			}
		}
	}

	BaseDataComp->ApplyBaseAttributes(NewBase, AttributeEnum::MAX);
	BaseDataComp->WeaponDamageMin = Equip.WeaponDamageMin;
	BaseDataComp->WeaponDamageMax = Equip.WeaponDamageMax;
	BaseDataComp->WeaponPhysType = Equip.WeaponPhysType;

	// 3. 英雄能量(MP)作为体力使用：总上限由四段体力区决定（活力区 / 无力区容量受装备影响）；怒气上限受装备影响
	if (AHeroCharacter* Hero = Cast<AHeroCharacter>(GetOwner()))
	{
		Hero->SyncStaminaZoneConfig();
		Hero->SetCurrentRage(Hero->GetCurrentRage());
	}
}

int32 UHeroDataComponent::GetStaminaZoneCapacity(EStaminaZone Zone) const
{
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(GetOwner());
	return Hero ? Hero->GetStaminaZoneCapacity(Zone) : 0;
}

EStaminaZone UHeroDataComponent::GetCurrentStaminaZone() const
{
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(GetOwner());
	return Hero ? Hero->GetCurrentStaminaZone() : EStaminaZone::Normal;
}

int32 UHeroDataComponent::GetNormalStaminaCap() const
{
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(GetOwner());
	return Hero ? Hero->GetNormalStaminaCap() : 0;
}

int32 UHeroDataComponent::GetTotalStaminaMax() const
{
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(GetOwner());
	return Hero ? Hero->GetTotalStaminaMax() : 0;
}
