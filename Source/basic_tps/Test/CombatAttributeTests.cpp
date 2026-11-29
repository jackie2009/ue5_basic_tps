#if WITH_DEV_AUTOMATION_TESTS
// 《游戏设计/04_战斗属性与伤害公式_概念设计.md》的属性与伤害公式自动化测试
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

#include "Data/ItemDatabaseSubsystem.h"
#include "Data/ItemSystemTypes.h"
#include "Equipment/EquipmentComponent.h"
#include "Stats/EquipmentStatsLibrary.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Character/CombatStatusComponent.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Data/CombatTypes.h"
#include "basic_tps/Core/Data/HeroStaminaTypes.h"
#include "basic_tps/Core/Effect/FVfxSpawnConfig.h"
#include "basic_tps/Core/TableData/SkillBaseVo.h"
#include "basic_tps/Core/Utils/CombatCalculator.h"

namespace CombatAttributeTests
{
struct FCombatTestScene
{
	UWorld* World = nullptr;
	UGameInstance* GI = nullptr;

	explicit FCombatTestScene(bool bWithGameInstance)
	{
		if (bWithGameInstance)
		{
			GI = NewObject<UGameInstance>(GEngine);
			GI->Init();
		}
		const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false)
			.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
		World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
		FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
		Ctx.SetCurrentWorld(World);
		if (GI)
		{
			World->SetGameInstance(GI);
			Ctx.OwningGameInstance = GI;
		}
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		World->SetBegunPlay(true);
	}
	~FCombatTestScene()
	{
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		if (GI)
		{
			GI->Shutdown();
		}
	}

	static void ResetAttrs(ACombatCharacter* C, int32 HP)
	{
		UCharacterDataComponent* D = C->CharacterDataComp;
		FMemory::Memzero(D->Attributes, sizeof(D->Attributes));
		FMemory::Memzero(D->BaseAttributes, sizeof(D->BaseAttributes));
		D->Attributes[AttributeEnum::HP] = HP;
		D->SetCurrentHP(HP);
		D->WeaponDamageMin = D->WeaponDamageMax = 0;
		D->WeaponPhysType = 0;
		D->Level = 1;
		D->bIsBoss = false;
		if (C->StatusComp)
		{
			C->StatusComp->ClearAllStatus();
		}
	}

	AHeroCharacter* SpawnHero()
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AHeroCharacter* Hero = World->SpawnActor<AHeroCharacter>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		Hero->GetCharacterMovement()->DisableMovement();
		if (!Hero->HasActorBegunPlay())
		{
			Hero->DispatchBeginPlay();
		}
		ResetAttrs(Hero, 1000);
		Hero->SyncStaminaZoneConfig();
		Hero->CharacterDataComp->SetCurrentMP(Hero->GetNormalStaminaCap()); // 普通区
		return Hero;
	}

	ACombatCharacter* SpawnEnemy(const FVector& Location, int32 HP = 1000)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ACombatCharacter* Enemy = World->SpawnActor<ACombatCharacter>(Location, FRotator::ZeroRotator, Params);
		Enemy->CharacterDataComp->Faction = ECombatFaction::Monster;
		Enemy->GetCharacterMovement()->DisableMovement();
		if (!Enemy->HasActorBegunPlay())
		{
			Enemy->DispatchBeginPlay();
		}
		ResetAttrs(Enemy, HP);
		return Enemy;
	}

	void Advance(float Seconds)
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Seconds / 0.05f));
		const float StepDt = Seconds / static_cast<float>(Steps);
		for (int32 i = 0; i < Steps; ++i)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, StepDt);
		}
	}
};

/** 用一个临时技能打一次，返回伤害结果（扣血前的最终伤害在 DamageBeforeCommit） */
static FCombatResult Hit(ACombatCharacter* Attacker, ACombatCharacter* Victim, int32 EffectType, const TArray<int32>& Power,
	int32 SkillID = 900001, const TCHAR* Visual = TEXT(""))
{
	FSkillBaseVo Vo;
	Vo.ID = SkillID;
	Vo.skillVisualDataID = Visual;
	Vo.EffectType = EffectType;
	Vo.Power = Power;
	FEffectContext Ctx;
	Ctx.Instigator = Attacker;
	Ctx.TargetActor = Victim;
	Ctx.SkillBaseVo = &Vo;
	Ctx.distanceToEffect = 0.0f;
	return UCombatCalculator::DamagePipeline(Attacker, Victim, Ctx);
}

static void SetAttr(ACombatCharacter* C, int32 AttributeID, int32 Value)
{
	C->CharacterDataComp->Attributes[AttributeID] = Value;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatDamageFormulaByType, "BasicTPS.Combat.DamageFormulaByType",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCombatDamageFormulaByType::RunTest(const FString& Parameters)
{
	using namespace CombatAttributeTests;
	FCombatTestScene Scene(false);
	AHeroCharacter* Hero = Scene.SpawnHero();
	ACombatCharacter* Enemy = Scene.SpawnEnemy(FVector(200, 0, 0));
	using namespace SkillEffectTypeEnum;

	// 1. 物理吃护甲：50 ×（1 − 20 /（20 + 4 + 7×1））= 17.7 → 18
	SetAttr(Hero, AttributeEnum::AttackLow, 50);
	SetAttr(Hero, AttributeEnum::AttackHigh, 50);
	SetAttr(Enemy, AttributeEnum::Defence, 20);
	TestEqual(TEXT("Physical vs armor at area level 1"), Hit(Hero, Enemy, Physical, { 100, 0 }).DamageBeforeCommit, 18);

	// 2. K 随区域等级增长：怪物 10 级 → K = 74，50 ×（1 − 20/94）= 39.4 → 39
	Enemy->CharacterDataComp->Level = 10;
	TestEqual(TEXT("Armor K uses monster level"), Hit(Hero, Enemy, Physical, { 100, 0 }).DamageBeforeCommit, 39);
	Enemy->CharacterDataComp->Level = 1;
	SetAttr(Enemy, AttributeEnum::Defence, 0);

	// 3. 物理增伤只有物理伤害%：50 ×（1 + 36%）= 68；钝器/锐器伤害%已停用，设了也不生效
	Hero->CharacterDataComp->WeaponPhysType = static_cast<int32>(EWeaponPhysType::Blunt);
	SetAttr(Hero, AttributeEnum::PhysicalHarm, 36);
	SetAttr(Hero, AttributeEnum::BluntHarm, 100);
	SetAttr(Hero, AttributeEnum::SharpHarm, 100);
	TestEqual(TEXT("Physical% applies, blunt% is retired"), Hit(Hero, Enemy, Physical, { 100, 0 }).DamageBeforeCommit, 68);
	TestEqual(TEXT("PhysicalSharp skill uses the same Physical%"), Hit(Hero, Enemy, PhysicalSharp, { 100, 0 }).DamageBeforeCommit, 68);
	SetAttr(Hero, AttributeEnum::BluntHarm, 0);
	SetAttr(Hero, AttributeEnum::PhysicalHarm, 0);
	SetAttr(Hero, AttributeEnum::SharpHarm, 0);

	// 4. 技能倍率与技能固定伤害：（50 + 10）× 150% = 90
	TestEqual(TEXT("Skill multiplier and flat damage"), Hit(Hero, Enemy, Physical, { 150, 10 }).DamageBeforeCommit, 90);

	// 5. 武器伤害（已含武器伤害强化）+ 攻击力
	Hero->CharacterDataComp->WeaponDamageMin = Hero->CharacterDataComp->WeaponDamageMax = 30;
	TestEqual(TEXT("Weapon damage + attack power"), Hit(Hero, Enemy, Physical, { 100, 0 }).DamageBeforeCommit, 80);
	Hero->CharacterDataComp->WeaponDamageMin = Hero->CharacterDataComp->WeaponDamageMax = 0;

	// 6. 元素技能：（附加火焰 20 + 技能 100）×（1 + 元素 20%）= 144（火焰伤害%已停用，不生效）；抗性 90 封顶 75% → 36
	SetAttr(Hero, AttributeEnum::ElementFire, 20);
	SetAttr(Hero, AttributeEnum::FireHarm, 100);
	SetAttr(Hero, AttributeEnum::ElementHarm, 20);
	SetAttr(Enemy, AttributeEnum::FireDefence, 90);
	FCombatResult FireRes = Hit(Hero, Enemy, Fire, { 100, 100 });
	TestEqual(TEXT("Fire skill ignores attack power"), FireRes.AttackPoint, 0);
	TestEqual(TEXT("Fire resist capped at 75%"), FireRes.DamageBeforeCommit, 36);
	// 全元素抗性与单项抗性相加：30 + 20 = 50% → 72
	SetAttr(Enemy, AttributeEnum::FireDefence, 30);
	SetAttr(Enemy, AttributeEnum::AllResist, 20);
	TestEqual(TEXT("All resist adds to fire resist"), Hit(Hero, Enemy, Fire, { 100, 100 }).DamageBeforeCommit, 72);
	// 护甲不减元素伤害
	SetAttr(Enemy, AttributeEnum::FireDefence, 0);
	SetAttr(Enemy, AttributeEnum::AllResist, 0);
	SetAttr(Enemy, AttributeEnum::Defence, 1000);
	TestEqual(TEXT("Armor does not reduce elemental damage"), Hit(Hero, Enemy, Fire, { 100, 100 }).DamageBeforeCommit, 144);
	SetAttr(Enemy, AttributeEnum::Defence, 0);
	Scene.ResetAttrs(Enemy, 1000);

	// 7. 物理技能带上装备附加元素：物理 50 + 冰霜 10 = 60
	Scene.ResetAttrs(Hero, 1000);
	SetAttr(Hero, AttributeEnum::AttackLow, 50);
	SetAttr(Hero, AttributeEnum::AttackHigh, 50);
	SetAttr(Hero, AttributeEnum::ElementIce, 10);
	TestEqual(TEXT("Physical skill adds gear elemental damage"), Hit(Hero, Enemy, Physical, { 100, 0 }).DamageBeforeCommit, 60);
	SetAttr(Hero, AttributeEnum::ElementIce, 0);
	Scene.ResetAttrs(Enemy, 1000);

	// 8. 暴击：1.5 + 暴击伤害 50% = 2.0 倍
	SetAttr(Hero, AttributeEnum::Critical, 100);
	SetAttr(Hero, AttributeEnum::CriticalDamage, 50);
	FCombatResult CritRes = Hit(Hero, Enemy, Physical, { 100, 0 });
	TestTrue(TEXT("100% crit chance always crits"), CritRes.bIsCritical);
	TestEqual(TEXT("Crit multiplier = 1.5 + CritDamage%"), CritRes.DamageBeforeCommit, 100);
	SetAttr(Hero, AttributeEnum::Critical, 0);
	SetAttr(Hero, AttributeEnum::CriticalDamage, 0);

	// 9. 格挡只对英雄受击生效
	SetAttr(Enemy, AttributeEnum::Block, 100);
	FCombatResult NoBlock = Hit(Hero, Enemy, Physical, { 100, 0 });
	TestFalse(TEXT("Monster never blocks hero attacks"), NoBlock.bIsBlock);
	TestEqual(TEXT("Unblocked hero attack"), NoBlock.DamageBeforeCommit, 50);
	SetAttr(Enemy, AttributeEnum::Block, 0);
	SetAttr(Enemy, AttributeEnum::AttackLow, 40);
	SetAttr(Enemy, AttributeEnum::AttackHigh, 40);
	SetAttr(Hero, AttributeEnum::Block, 100);
	FCombatResult Blocked = Hit(Enemy, Hero, Physical, { 100, 0 });
	TestTrue(TEXT("Hero blocks with 100% block chance"), Blocked.bIsBlock);
	TestEqual(TEXT("Block reduces damage to 25%"), Blocked.DamageBeforeCommit, 10);
	SetAttr(Hero, AttributeEnum::Block, 0);

	// 10. 中毒：输出 × 0.8；与疲劳相乘后不低于 0.5
	Hero->StatusComp->ApplyPoison();
	TestTrue(TEXT("Hero is poisoned"), Hero->StatusComp->IsPoisoned());
	TestEqual(TEXT("Poison reduces output to 80%"), Hit(Hero, Enemy, Physical, { 100, 0 }).DamageBeforeCommit, 40);
	Hero->FatiguedAttackDamageMultiplier = 0.5f;
	Hero->CharacterDataComp->SetCurrentMP(30); // 疲劳区
	TestEqual(TEXT("Fatigue x poison floors at 0.5"), Hit(Hero, Enemy, Physical, { 100, 0 }).DamageBeforeCommit, 25);
	Hero->FatiguedAttackDamageMultiplier = 0.7f;
	Hero->CharacterDataComp->SetCurrentMP(Hero->GetNormalStaminaCap());
	Hero->StatusComp->ClearAllStatus();

	// 11. 命中回血、击杀回血
	SetAttr(Hero, AttributeEnum::LifeOnHit, 7);
	SetAttr(Hero, AttributeEnum::LifeOnKill, 20);
	Hero->CharacterDataComp->SetCurrentHP(500);
	Hit(Hero, Enemy, Physical, { 100, 0 });
	TestEqual(TEXT("Life on hit"), Hero->CharacterDataComp->GetCurrentHP(), 507);
	ACombatCharacter* Weak = Scene.SpawnEnemy(FVector(0, 300, 0), 10);
	Hit(Hero, Weak, Physical, { 100, 0 });
	TestFalse(TEXT("Weak enemy died"), Weak->IsAlive());
	TestEqual(TEXT("Life on hit + life on kill"), Hero->CharacterDataComp->GetCurrentHP(), 534);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatElementStatusAndChain, "BasicTPS.Combat.ElementStatusAndChain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCombatElementStatusAndChain::RunTest(const FString& Parameters)
{
	using namespace CombatAttributeTests;
	using namespace SkillEffectTypeEnum;
	FCombatTestScene Scene(false);
	AHeroCharacter* Hero = Scene.SpawnHero();

	// 1. 灼烧：3 秒内额外造成这次火焰伤害的 50%
	ACombatCharacter* BurnTarget = Scene.SpawnEnemy(FVector(200, 0, 0), 1000);
	Hit(Hero, BurnTarget, Fire, { 100, 100 });
	TestEqual(TEXT("Fire hit deals 100"), BurnTarget->CharacterDataComp->GetCurrentHP(), 900);
	TestTrue(TEXT("Fire hit applies burn"), BurnTarget->StatusComp->IsBurning());
	Scene.Advance(3.3f);
	const int32 BurnDealt = 900 - BurnTarget->CharacterDataComp->GetCurrentHP();
	TestTrue(TEXT("Burn deals ~50% of the fire damage over 3s"), BurnDealt >= 45 && BurnDealt <= 50);
	TestFalse(TEXT("Burn expired"), BurnTarget->StatusComp->IsBurning());

	// 2. 冰缓叠 3 次冻结；Boss 只减速不冻结
	ACombatCharacter* IceTarget = Scene.SpawnEnemy(FVector(200, 300, 0), 1000);
	Hit(Hero, IceTarget, Ice, { 100, 10 });
	TestTrue(TEXT("Ice hit chills"), IceTarget->StatusComp->IsChilled());
	TestTrue(TEXT("Chill slows by 30%"), FMath::IsNearlyEqual(IceTarget->CustomTimeDilation, 0.7f, 1e-3f));
	Hit(Hero, IceTarget, Ice, { 100, 10 });
	Hit(Hero, IceTarget, Ice, { 100, 10 });
	TestTrue(TEXT("3 chill stacks freeze a normal monster"), IceTarget->StatusComp->IsFrozen());

	ACombatCharacter* Boss = Scene.SpawnEnemy(FVector(200, -300, 0), 1000);
	Boss->CharacterDataComp->bIsBoss = true;
	for (int32 i = 0; i < 4; ++i)
	{
		Hit(Hero, Boss, Ice, { 100, 10 });
	}
	TestFalse(TEXT("Boss is never frozen"), Boss->StatusComp->IsFrozen());
	TestTrue(TEXT("Boss is still slowed"), Boss->StatusComp->IsChilled());

	Scene.Advance(2.5f);
	TestFalse(TEXT("Freeze expires"), IceTarget->StatusComp->IsFrozen());
	TestTrue(TEXT("Time dilation restored"), FMath::IsNearlyEqual(IceTarget->CustomTimeDilation, 1.0f, 1e-3f));

	// 3. 闪电连锁：普攻带附加闪电 50，跳到附近敌人（衰减 30%），连锁不产怒气
	ACombatCharacter* ChainA = Scene.SpawnEnemy(FVector(2000, 0, 0), 1000);
	ACombatCharacter* ChainB = Scene.SpawnEnemy(FVector(2300, 0, 0), 1000);
	ACombatCharacter* ChainFar = Scene.SpawnEnemy(FVector(5000, 0, 0), 1000);
	SetAttr(Hero, AttributeEnum::ElementLightning, 50);
	const float RageBefore = Hero->GetCurrentRage();
	Hit(Hero, ChainA, Physical, { 100, 0 }, Hero->NormalAttackSkillID, TEXT("weapon"));
	TestEqual(TEXT("Primary target takes 50 lightning"), ChainA->CharacterDataComp->GetCurrentHP(), 950);
	TestEqual(TEXT("Chained target takes 70%"), ChainB->CharacterDataComp->GetCurrentHP(), 965);
	TestEqual(TEXT("Far target is not chained"), ChainFar->CharacterDataComp->GetCurrentHP(), 1000);
	TestTrue(TEXT("Only the primary normal-attack hit gives +0.2 rage"), FMath::IsNearlyEqual(Hero->GetCurrentRage(), RageBefore + 0.2f, 1e-3f));

	// 4. 中毒：怪物命中施毒几率 100% → 英雄中毒，体力恢复减半
	ACombatCharacter* Spider = Scene.SpawnEnemy(FVector(0, 600, 0), 1000);
	SetAttr(Spider, AttributeEnum::AttackLow, 5);
	SetAttr(Spider, AttributeEnum::AttackHigh, 5);
	SetAttr(Spider, AttributeEnum::PoisonOnHit, 100);
	const float RegenBefore = Hero->GetEffectiveStaminaRegenRate();
	Hit(Spider, Hero, Physical, { 100, 0 });
	TestTrue(TEXT("Poison on hit"), Hero->StatusComp->IsPoisoned());
	TestTrue(TEXT("Poison halves stamina regen"), FMath::IsNearlyEqual(Hero->GetEffectiveStaminaRegenRate(), RegenBefore * 0.5f, 1e-3f));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatResourceAttributes, "BasicTPS.Combat.ResourceAttributes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCombatResourceAttributes::RunTest(const FString& Parameters)
{
	using namespace CombatAttributeTests;
	FCombatTestScene Scene(false);
	AHeroCharacter* Hero = Scene.SpawnHero();

	SetAttr(Hero, AttributeEnum::VigorousCapacity, 10);
	SetAttr(Hero, AttributeEnum::ExhaustedCapacityReduce, 5);
	Hero->SyncStaminaZoneConfig();
	TestEqual(TEXT("Vigorous capacity +10"), Hero->GetStaminaZoneCapacity(EStaminaZone::Vigorous), 30);
	TestEqual(TEXT("Exhausted capacity -5"), Hero->GetStaminaZoneCapacity(EStaminaZone::Exhausted), 15);
	TestEqual(TEXT("Total stamina max follows zones"), Hero->GetTotalStaminaMax(), 125);
	TestEqual(TEXT("MaxMP synced"), Hero->CharacterDataComp->GetMaxMP(), 125);

	SetAttr(Hero, AttributeEnum::AttackStaminaCostReduce, 50);
	TestEqual(TEXT("Attack stamina cost -50%"), Hero->GetAdjustedAttackStaminaCost(10), 5);
	SetAttr(Hero, AttributeEnum::DodgeStaminaCostReduce, 100);
	TestEqual(TEXT("Dodge stamina cost reduction capped at 75%"), Hero->GetAdjustedDodgeStaminaCost(), 5);

	SetAttr(Hero, AttributeEnum::FatiguePenaltyReduce, 50);
	TestTrue(TEXT("Fatigue penalty halved: 0.7 -> 0.85"),
		FMath::IsNearlyEqual(Hero->GetAttackDamageMultiplierForZone(EStaminaZone::Fatigued), 0.85f, 1e-3f));

	SetAttr(Hero, AttributeEnum::StaminaRegenPercent, 50);
	TestTrue(TEXT("Stamina regen +50%"), FMath::IsNearlyEqual(Hero->GetEffectiveStaminaRegenRate(), Hero->StaminaRegenRate * 1.5f, 1e-3f));

	SetAttr(Hero, AttributeEnum::RageMax, 2);
	TestEqual(TEXT("Rage max +2"), Hero->GetMaxRageCharges(), 7);
	SetAttr(Hero, AttributeEnum::RageGainPercent, 50);
	Hero->SetCurrentRage(0.0f);
	Hero->OnNormalAttackAccumulateRage();
	TestTrue(TEXT("Rage gain +50%: 0.2 -> 0.3"), FMath::IsNearlyEqual(Hero->GetCurrentRage(), 0.3f, 1e-3f));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatEquipmentSummary, "BasicTPS.Combat.EquipmentSummaryToHero",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCombatEquipmentSummary::RunTest(const FString& Parameters)
{
	using namespace CombatAttributeTests;
	FCombatTestScene Scene(true);
	UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(Scene.World);
	TestNotNull(TEXT("ItemDatabase exists"), DB);
	if (!DB) return false;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APlayerController* PC = Scene.World->SpawnActor<APlayerController>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	AHeroCharacter* Hero = Scene.SpawnHero();
	PC->Possess(Hero);
	UEquipmentComponent* Equipment = NewObject<UEquipmentComponent>(PC, TEXT("ItemSystem_Equipment"));
	Equipment->RegisterComponent();
	PC->AddInstanceComponent(Equipment);

	// 先用空装备栏刷新一次，得到“表格基础属性”的基准值
	Hero->RefreshEquipmentAttributes();
	const int32 HpBefore = Hero->CharacterDataComp->GetAttr(AttributeEnum::HP);
	const int32 DefBefore = Hero->CharacterDataComp->GetAttr(AttributeEnum::Defence);

	// Affixes：X = 词缀键（部位 × 1000 + 属性 ID），Y = 数值
	auto MakeItem = [DB](int32 BaseID, const TArray<FIntPoint>& Affixes)
	{
		FRandomStream Rng(7);
		FItemInstance Item = DB->CreateRolledInstance(BaseID, 0, Rng); // 白装，没有随机词缀
		for (const FIntPoint& A : Affixes)
		{
			Item.DynamicAttributes.Add(A.X, A.Y);
		}
		return Item;
	};

	FItemInstance Replaced;
	// 佣兵巨剑 4-14（锐器），武器伤害强化 +50%，物理伤害 +10%
	Equipment->Equip(MakeItem(201, { FIntPoint(7020, 50), FIntPoint(7012, 10) }), EEquipSlot::MainHand, Replaced);
	// 皮盔 Ac 4，防御强化 +100%，生命 +30
	Equipment->Equip(MakeItem(402, { FIntPoint(1021, 100), FIntPoint(1001, 30) }), EEquipSlot::Head, Replaced);
	// 小木盾 Ac 2，格挡 12
	Equipment->Equip(MakeItem(801, TArray<FIntPoint>()), EEquipSlot::SubHand, Replaced);

	const FEquipmentStatSummary S = UEquipmentStatsLibrary::Summarize(Equipment);
	TestEqual(TEXT("Active weapon is MainHand"), S.ActiveWeaponSlot, EEquipSlot::MainHand);
	TestEqual(TEXT("Weapon min x (1 + 50%)"), S.WeaponDamageMin, 6);
	TestEqual(TEXT("Weapon max x (1 + 50%)"), S.WeaponDamageMax, 21);
	TestEqual(TEXT("Weapon is sharp"), S.WeaponPhysType, static_cast<int32>(EWeaponPhysType::Sharp));
	TestEqual(TEXT("Local percent does not leak into attributes"), S.Get(EItemAffixAttr::WeaponDamagePercent), 0);
	TestEqual(TEXT("Physical% counted"), S.Get(EItemAffixAttr::PhysicalHarm), 10);
	TestEqual(TEXT("HP from helm"), S.Get(EItemAffixAttr::HpMax), 30);
	TestEqual(TEXT("Defence = helm 4x2 + shield 2"), S.Get(EItemAffixAttr::Defence), 10);
	TestEqual(TEXT("Block from shield"), S.Get(EItemAffixAttr::Block), 12);

	// 应用到英雄：按差值加，重复刷新不会叠加
	Hero->RefreshEquipmentAttributes();
	Hero->RefreshEquipmentAttributes();
	TestEqual(TEXT("Hero HP +30 from equipment"), Hero->CharacterDataComp->GetAttr(AttributeEnum::HP) - HpBefore, 30);
	TestEqual(TEXT("Hero defence +10 from equipment"), Hero->CharacterDataComp->GetAttr(AttributeEnum::Defence) - DefBefore, 10);
	TestEqual(TEXT("Hero weapon damage min"), Hero->CharacterDataComp->WeaponDamageMin, 6);
	TestEqual(TEXT("Hero weapon type"), Hero->CharacterDataComp->WeaponPhysType, static_cast<int32>(EWeaponPhysType::Sharp));

	// 卸下头盔：属性回退
	FItemInstance Removed;
	Equipment->Unequip(EEquipSlot::Head, Removed);
	Hero->RefreshEquipmentAttributes();
	TestEqual(TEXT("Unequip removes HP"), Hero->CharacterDataComp->GetAttr(AttributeEnum::HP) - HpBefore, 0);
	TestEqual(TEXT("Unequip removes helm defence"), Hero->CharacterDataComp->GetAttr(AttributeEnum::Defence) - DefBefore, 2);

	// 换成钢制战锤 205（钝器 6-13）
	Equipment->Equip(MakeItem(205, TArray<FIntPoint>()), EEquipSlot::MainHand, Replaced);
	TestEqual(TEXT("Replaced item is the sword"), Replaced.BaseID, 201);
	Hero->RefreshEquipmentAttributes();
	TestEqual(TEXT("Hammer is a blunt weapon"), Hero->CharacterDataComp->WeaponPhysType, static_cast<int32>(EWeaponPhysType::Blunt));
	TestEqual(TEXT("Hammer weapon damage"), Hero->CharacterDataComp->WeaponDamageMax, 13);

	return true;
}
#endif
