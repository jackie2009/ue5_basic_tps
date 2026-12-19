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
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Data/CombatTypes.h"
#include "basic_tps/Core/Data/HeroStaminaTypes.h"
#include "basic_tps/Core/Effect/FVfxSpawnConfig.h"
#include "basic_tps/Core/TableData/SkillBaseVo.h"
#include "basic_tps/Core/Utils/CombatCalculator.h"
#include "basic_tps/Core/Utils/CombatElementSettings.h"
#include "CombatTestSkillLogic.h"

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

/** 用一个临时技能打一次，返回伤害结果（扣血前的最终伤害在 DamageBeforeCommit）。SkillDamage = { 技能倍率%, 技能固定伤害 } */
static FCombatResult Hit(ACombatCharacter* Attacker, ACombatCharacter* Victim, int32 EffectType, const TArray<int32>& SkillDamage,
	int32 SkillID = 900001, const TCHAR* Visual = TEXT(""))
{
	FSkillBaseVo Vo;
	Vo.ID = SkillID;
	Vo.skillVisualDataID = Visual;
	Vo.EffectType = EffectType;
	FEffectContext Ctx;
	Ctx.Instigator = Attacker;
	Ctx.TargetActor = Victim;
	Ctx.SkillBaseVo = &Vo;
	Ctx.SkillLogic = UCombatTestSkillLogic::Make(SkillDamage.Num() > 0 ? SkillDamage[0] : 100, SkillDamage.Num() > 1 ? SkillDamage[1] : 0);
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
	FCombatTestScene Scene(true);
	AHeroCharacter* Hero = Scene.SpawnHero();
	ACombatCharacter* Enemy = Scene.SpawnEnemy(FVector(200, 0, 0));
	using namespace SkillEffectTypeEnum;

	// 1. 物理吃护甲：50 ×（1 − 20 /（20 + 4 + 7×1））= 17.7 → 18
	SetAttr(Hero, AttributeEnum::AttackLow, 50);
	SetAttr(Hero, AttributeEnum::AttackHigh, 50);
	SetAttr(Enemy, AttributeEnum::Defence, 20);
	TestEqual(TEXT("Physical vs armor at area level 1"), Hit(Hero, Enemy, Physical, { 100, 0 }).Calc.DamageBeforeCommit, 18);

	// 2. K 随区域等级增长：怪物 10 级 → K = 74，50 ×（1 − 20/94）= 39.4 → 39
	Enemy->CharacterDataComp->Level = 10;
	TestEqual(TEXT("Armor K uses monster level"), Hit(Hero, Enemy, Physical, { 100, 0 }).Calc.DamageBeforeCommit, 39);
	Enemy->CharacterDataComp->Level = 1;
	SetAttr(Enemy, AttributeEnum::Defence, 0);

	// 3. 物理增伤只有物理伤害%：50 ×（1 + 36%）= 68；钝器/锐器伤害%已停用，设了也不生效
	Hero->CharacterDataComp->WeaponPhysType = static_cast<int32>(EWeaponPhysType::Blunt);
	SetAttr(Hero, AttributeEnum::PhysicalHarm, 36);
	SetAttr(Hero, AttributeEnum::BluntHarm, 100);
	SetAttr(Hero, AttributeEnum::SharpHarm, 100);
	TestEqual(TEXT("Physical% applies, blunt% is retired"), Hit(Hero, Enemy, Physical, { 100, 0 }).Calc.DamageBeforeCommit, 68);
	TestEqual(TEXT("PhysicalSharp skill uses the same Physical%"), Hit(Hero, Enemy, PhysicalSharp, { 100, 0 }).Calc.DamageBeforeCommit, 68);
	SetAttr(Hero, AttributeEnum::BluntHarm, 0);
	SetAttr(Hero, AttributeEnum::PhysicalHarm, 0);
	SetAttr(Hero, AttributeEnum::SharpHarm, 0);

	// 4. 技能倍率与技能固定伤害：（50 + 10）× 150% = 90
	TestEqual(TEXT("Skill multiplier and flat damage"), Hit(Hero, Enemy, Physical, { 150, 10 }).Calc.DamageBeforeCommit, 90);

	// 5. 武器伤害（已含武器伤害强化）+ 攻击力
	Hero->CharacterDataComp->WeaponDamageMin = Hero->CharacterDataComp->WeaponDamageMax = 30;
	TestEqual(TEXT("Weapon damage + attack power"), Hit(Hero, Enemy, Physical, { 100, 0 }).Calc.DamageBeforeCommit, 80);
	Hero->CharacterDataComp->WeaponDamageMin = Hero->CharacterDataComp->WeaponDamageMax = 0;

	// 6. 元素技能（用冰霜测；火焰不进这一下，见元素状态测试）：（附加冰霜 20 + 技能 100）×（1 + 元素 20%）= 144（冰霜伤害%已停用，不生效）；抗性 90 封顶 75% → 36
	SetAttr(Hero, AttributeEnum::ElementIce, 20);
	SetAttr(Hero, AttributeEnum::IceHarm, 100);
	SetAttr(Hero, AttributeEnum::ElementHarm, 20);
	SetAttr(Enemy, AttributeEnum::IceDefence, 90);
	FCombatResult IceRes = Hit(Hero, Enemy, Ice, { 100, 100 });
	TestEqual(TEXT("Ice skill ignores attack power"), IceRes.AttackPoint, 0);
	TestEqual(TEXT("Ice resist capped at 75%"), IceRes.Calc.DamageBeforeCommit, 36);
	// 全元素抗性与单项抗性相加：30 + 20 = 50% → 72
	SetAttr(Enemy, AttributeEnum::IceDefence, 30);
	SetAttr(Enemy, AttributeEnum::AllResist, 20);
	TestEqual(TEXT("All resist adds to ice resist"), Hit(Hero, Enemy, Ice, { 100, 100 }).Calc.DamageBeforeCommit, 72);
	// 护甲不减元素伤害
	SetAttr(Enemy, AttributeEnum::IceDefence, 0);
	SetAttr(Enemy, AttributeEnum::AllResist, 0);
	SetAttr(Enemy, AttributeEnum::Defence, 1000);
	TestEqual(TEXT("Armor does not reduce elemental damage"), Hit(Hero, Enemy, Ice, { 100, 100 }).Calc.DamageBeforeCommit, 144);
	SetAttr(Enemy, AttributeEnum::Defence, 0);
	Scene.ResetAttrs(Enemy, 1000);

	// 7. 物理技能带上装备附加元素：物理 50 + 冰霜 10 = 60
	Scene.ResetAttrs(Hero, 1000);
	SetAttr(Hero, AttributeEnum::AttackLow, 50);
	SetAttr(Hero, AttributeEnum::AttackHigh, 50);
	SetAttr(Hero, AttributeEnum::ElementIce, 10);
	TestEqual(TEXT("Physical skill adds gear elemental damage"), Hit(Hero, Enemy, Physical, { 100, 0 }).Calc.DamageBeforeCommit, 60);
	SetAttr(Hero, AttributeEnum::ElementIce, 0);
	Scene.ResetAttrs(Enemy, 1000);

	// 8. 暴击：1.5 + 暴击伤害 50% = 2.0 倍
	SetAttr(Hero, AttributeEnum::Critical, 100);
	SetAttr(Hero, AttributeEnum::CriticalDamage, 50);
	FCombatResult CritRes = Hit(Hero, Enemy, Physical, { 100, 0 });
	TestTrue(TEXT("100% crit chance always crits"), CritRes.bIsCritical);
	TestEqual(TEXT("Crit multiplier = 1.5 + CritDamage%"), CritRes.Calc.DamageBeforeCommit, 100);
	SetAttr(Hero, AttributeEnum::Critical, 0);
	SetAttr(Hero, AttributeEnum::CriticalDamage, 0);

	// 9. 格挡只对英雄受击生效
	SetAttr(Enemy, AttributeEnum::Block, 100);
	FCombatResult NoBlock = Hit(Hero, Enemy, Physical, { 100, 0 });
	TestFalse(TEXT("Monster never blocks hero attacks"), NoBlock.bIsBlock);
	TestEqual(TEXT("Unblocked hero attack"), NoBlock.Calc.DamageBeforeCommit, 50);
	SetAttr(Enemy, AttributeEnum::Block, 0);
	SetAttr(Enemy, AttributeEnum::AttackLow, 40);
	SetAttr(Enemy, AttributeEnum::AttackHigh, 40);
	APlayerController* PC = Scene.World->SpawnActor<APlayerController>();
	PC->Possess(Hero);
	UEquipmentComponent* Equipment = NewObject<UEquipmentComponent>(PC);
	Equipment->RegisterComponent();
	PC->AddInstanceComponent(Equipment);
	FRandomStream Rng(7);
	FItemInstance Replaced;
	TestTrue(TEXT("Equip shield"), Equipment->Equip(UItemDatabaseSubsystem::Get(Scene.World)->CreateRolledInstance(11110, 0, Rng), EEquipSlot::SubHand, Replaced));
	Hero->BlockChanceCap = 100.f;
	SetAttr(Hero, AttributeEnum::Defence, 0);
	SetAttr(Hero, AttributeEnum::Block, 100);
	const int32 HpBeforeBlock = Hero->CharacterDataComp->GetCurrentHP();
	FCombatResult Blocked = Hit(Enemy, Hero, Physical, { 100, 0 });
	TestTrue(TEXT("Hero blocks with 100% block chance"), Blocked.bIsBlock);
	TestTrue(TEXT("Full block cancels the hit"), Blocked.bIsMiss);
	TestEqual(TEXT("Full block prevents HP loss"), Hero->CharacterDataComp->GetCurrentHP(), HpBeforeBlock);
	// 破甲与格挡/破盾已独立：破甲 60% 仍被英雄 100% 格挡完整挡下
	SetAttr(Enemy, AttributeEnum::ArmorPenetration, 60);
	FCombatResult BlockedWithPen = Hit(Enemy, Hero, Physical, { 100, 0 });
	TestTrue(TEXT("Armor penetration no longer bypasses block"), BlockedWithPen.bIsBlock);
	TestTrue(TEXT("Armor penetration still fully blocked"), BlockedWithPen.bIsMiss);
	TestEqual(TEXT("Blocked hit with armor pen prevents HP loss"), Hero->CharacterDataComp->GetCurrentHP(), HpBeforeBlock);
	// 破盾技能可以穿透格挡
	{
		FSkillBaseVo BreakVo;
		BreakVo.ID = 900001;
		BreakVo.EffectType = Physical;
		FEffectContext BreakCtx;
		BreakCtx.Instigator = Enemy;
		BreakCtx.TargetActor = Hero;
		BreakCtx.SkillBaseVo = &BreakVo;
		UCombatTestSkillLogic* BreakLogic = UCombatTestSkillLogic::Make(100, 0);
		BreakLogic->bBreakGuard = true;
		BreakCtx.SkillLogic = BreakLogic;
		FCombatResult BreakResult = UCombatCalculator::DamagePipeline(Enemy, Hero, BreakCtx);
		TestFalse(TEXT("BreakGuard bypasses hero block"), BreakResult.bIsBlock);
		TestEqual(TEXT("BreakGuard deals full damage"), BreakResult.Calc.DamageBeforeCommit, 40);
	}
	SetAttr(Enemy, AttributeEnum::ArmorPenetration, 0);
	SetAttr(Hero, AttributeEnum::Block, 0);

	// 破甲 60%：护甲 20 只算 8，50 ×（1 − 8 /（8 + 11））= 28.9 → 29（不破甲是 18）
	SetAttr(Enemy, AttributeEnum::Defence, 20);
	SetAttr(Hero, AttributeEnum::ArmorPenetration, 60);
	TestEqual(TEXT("Armor penetration reduces effective armor"), Hit(Hero, Enemy, Physical, { 100, 0 }).Calc.DamageBeforeCommit, 29);
	SetAttr(Hero, AttributeEnum::ArmorPenetration, 35);
	// 护甲 20 × 0.65 = 13，50 ×（1 − 13/24）= 22.9 → 23
	TestEqual(TEXT("Axe armor penetration 35%"), Hit(Hero, Enemy, Physical, { 100, 0 }).Calc.DamageBeforeCommit, 23);
	SetAttr(Hero, AttributeEnum::ArmorPenetration, 0);
	SetAttr(Enemy, AttributeEnum::Defence, 0);

	// 10. 中毒的输出降低由中毒 Buff 蓝图处理，C++ 公式里不再有中毒倍率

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

	// C++ 只做判定：是否触发、持续时间、Buff 的值；不施加任何状态。测试时把规则设成固定值，结束后还原。
	UCombatElementSettings* Cfg = GetMutableDefault<UCombatElementSettings>();
	// UObject 不能拷贝，逐项记下原值
	const TArray<float> SavedFloats = { Cfg->BurnDuration, Cfg->ChillSlow, Cfg->ChillDuration, Cfg->FreezeHpPercent, Cfg->FreezeDuration, Cfg->PoisonDuration };
	const int32 SavedPoisonReduce = Cfg->PoisonOutputReduce;
	Cfg->BurnDuration = 6.0f;
	Cfg->ChillSlow = 0.3f;
	Cfg->ChillDuration = 3.0f;
	Cfg->FreezeHpPercent = 15.0f;
	Cfg->FreezeDuration = 1.5f;
	Cfg->PoisonDuration = 5.0f;
	Cfg->PoisonOutputReduce = 20;

	auto On = [](const FCombatResult& R, EElementProc T) { float D, V; return R.GetElementProc(T, D, V); };
	auto Dur = [](const FCombatResult& R, EElementProc T) { float D, V; R.GetElementProc(T, D, V); return D; };
	auto Val = [](const FCombatResult& R, EElementProc T) { float D, V; R.GetElementProc(T, D, V); return V; };
	const EElementProc BurnP = EElementProc::Burn, ChillP = EElementProc::Chill, LightningP = EElementProc::Lightning, PoisonP = EElementProc::Poison;

	// 1. 火焰 → 灼烧（= 暗黑2的毒）：火焰不进这一下；必定触发；6 秒 / 1.5 秒一跳 = 4 跳，总伤害 = 火焰 100 → 每跳 25
	ACombatCharacter* BurnTarget = Scene.SpawnEnemy(FVector(200, 0, 0), 1000);
	FCombatResult FireHit = Hit(Hero, BurnTarget, Fire, { 100, 100 });
	TestEqual(TEXT("Fire is not part of the hit"), BurnTarget->CharacterDataComp->GetCurrentHP(), 1000);
	TestTrue(TEXT("Burn always triggers"), On(FireHit, BurnP));
	TestTrue(TEXT("Burn duration 6s"), FMath::IsNearlyEqual(Dur(FireHit, BurnP), 6.0f, 1e-3f));
	TestTrue(TEXT("Burn per tick = 100 / 4"), FMath::IsNearlyEqual(Val(FireHit, BurnP), 25.0f, 1e-3f));
	TestFalse(TEXT("Fire hit does not chill"), On(FireHit, ChillP));
	Scene.Advance(6.6f);
	TestEqual(TEXT("C++ does not apply burn by itself"), BurnTarget->CharacterDataComp->GetCurrentHP(), 1000);

	// 火抗 40% → 总灼烧 60 → 每跳 15
	SetAttr(BurnTarget, AttributeEnum::FireDefence, 40);
	TestTrue(TEXT("Fire resist lowers burn"), FMath::IsNearlyEqual(Val(Hit(Hero, BurnTarget, Fire, { 100, 100 }), BurnP), 15.0f, 1e-3f));
	SetAttr(BurnTarget, AttributeEnum::FireDefence, 0);

	// 状态抵抗 50% → 3 秒 = 2 跳，总伤害不变 → 每跳 50；状态抵抗 100% → 不灼烧
	SetAttr(BurnTarget, AttributeEnum::StatusResist, 50);
	FCombatResult Resisted = Hit(Hero, BurnTarget, Fire, { 100, 100 });
	TestTrue(TEXT("Status resist shortens burn"), FMath::IsNearlyEqual(Dur(Resisted, BurnP), 3.0f, 1e-3f));
	TestTrue(TEXT("Shorter burn hits harder per tick"), FMath::IsNearlyEqual(Val(Resisted, BurnP), 50.0f, 1e-3f));
	SetAttr(BurnTarget, AttributeEnum::StatusResist, 100);
	TestFalse(TEXT("100% status resist blocks burn"), On(Hit(Hero, BurnTarget, Fire, { 100, 100 }), BurnP));
	SetAttr(BurnTarget, AttributeEnum::StatusResist, 0);

	// 总量不够每跳 1 点就提前结束：火焰 3 → 3 跳、4.5 秒，每跳 1；火焰 28 → 4 跳、每跳 7
	TestTrue(TEXT("Small burn ends early"), FMath::IsNearlyEqual(Dur(Hit(Hero, BurnTarget, Fire, { 100, 3 }), BurnP), 4.5f, 1e-3f));
	TestTrue(TEXT("Small burn 1 per tick"), FMath::IsNearlyEqual(Val(Hit(Hero, BurnTarget, Fire, { 100, 3 }), BurnP), 1.0f, 1e-3f));
	TestTrue(TEXT("Burn 28 = 4 ticks x 7"), FMath::IsNearlyEqual(Val(Hit(Hero, BurnTarget, Fire, { 100, 28 }), BurnP), 7.0f, 1e-3f));

	// 物理武器带附加火焰：这一下只有物理 50，火焰 60 全部进灼烧 → 每跳 15
	SetAttr(Hero, AttributeEnum::AttackLow, 50);
	SetAttr(Hero, AttributeEnum::AttackHigh, 50);
	SetAttr(Hero, AttributeEnum::ElementFire, 60);
	FCombatResult FireWeapon = Hit(Hero, BurnTarget, Physical, { 100, 0 });
	TestEqual(TEXT("Weapon fire is not added to the hit"), FireWeapon.Calc.DamageBeforeCommit, 50);
	TestTrue(TEXT("Weapon fire becomes burn"), FMath::IsNearlyEqual(Val(FireWeapon, BurnP), 15.0f, 1e-3f));
	SetAttr(Hero, AttributeEnum::AttackLow, 0);
	SetAttr(Hero, AttributeEnum::AttackHigh, 0);
	SetAttr(Hero, AttributeEnum::ElementFire, 0);

	// 2. 冰霜 → 冰缓 0.3 / 3 秒；一下打掉 15% 最大生命 → 冻结 1.0 / 1.5 秒；Boss 不冻结
	ACombatCharacter* IceTarget = Scene.SpawnEnemy(FVector(200, 300, 0), 1000);
	FCombatResult Chill = Hit(Hero, IceTarget, Ice, { 100, 10 });
	TestTrue(TEXT("Ice hit triggers chill"), On(Chill, ChillP));
	TestTrue(TEXT("Chill slow 0.3"), FMath::IsNearlyEqual(Val(Chill, ChillP), 0.3f, 1e-3f));
	TestTrue(TEXT("Chill duration 3s"), FMath::IsNearlyEqual(Dur(Chill, ChillP), 3.0f, 1e-3f));
	TestTrue(TEXT("C++ does not slow the target"), FMath::IsNearlyEqual(IceTarget->CustomTimeDilation, 1.0f, 1e-3f));
	FCombatResult Freeze = Hit(Hero, IceTarget, Ice, { 100, 200 });
	TestTrue(TEXT("Big ice hit freezes (slow 1.0)"), FMath::IsNearlyEqual(Val(Freeze, ChillP), 1.0f, 1e-3f));
	TestTrue(TEXT("Freeze duration 1.5s"), FMath::IsNearlyEqual(Dur(Freeze, ChillP), 1.5f, 1e-3f));

	ACombatCharacter* Boss = Scene.SpawnEnemy(FVector(200, -300, 0), 1000);
	Boss->CharacterDataComp->bIsBoss = true;
	FCombatResult BossHit = Hit(Hero, Boss, Ice, { 100, 200 });
	TestTrue(TEXT("Boss is only slowed, never frozen"), On(BossHit, ChillP) && FMath::IsNearlyEqual(Val(BossHit, ChillP), 0.3f, 1e-3f));

	// 3. 闪电 → 只给连锁判定，C++ 不自动连锁；蓝图调 TriggerLightningChain 才跳（衰减 30%），连锁不产怒气
	ACombatCharacter* ChainA = Scene.SpawnEnemy(FVector(2000, 0, 0), 1000);
	ACombatCharacter* ChainB = Scene.SpawnEnemy(FVector(2300, 0, 0), 1000);
	ACombatCharacter* ChainFar = Scene.SpawnEnemy(FVector(5000, 0, 0), 1000);
	SetAttr(Hero, AttributeEnum::ElementLightning, 50);
	const float RageBefore = Hero->GetCurrentRage();
	FCombatResult Zap = Hit(Hero, ChainA, Physical, { 100, 0 }, Hero->NormalAttackSkillID, TEXT("weapon"));
	TestEqual(TEXT("Primary target takes 50 lightning"), ChainA->CharacterDataComp->GetCurrentHP(), 950);
	TestTrue(TEXT("Chain triggered"), On(Zap, LightningP));
	TestTrue(TEXT("Chain value is the lightning damage dealt"), FMath::IsNearlyEqual(Val(Zap, LightningP), 50.0f, 0.01f));
	TestFalse(TEXT("Lightning has no burn/chill"), On(Zap, BurnP) || On(Zap, ChillP));
	TestEqual(TEXT("No automatic chain"), ChainB->CharacterDataComp->GetCurrentHP(), 1000);
	TestEqual(TEXT("Chain helper hits one nearby target"), UCombatCalculator::TriggerLightningChain(Hero, ChainA, Val(Zap, LightningP)), 1);
	TestEqual(TEXT("Chained target takes 70%"), ChainB->CharacterDataComp->GetCurrentHP(), 965);
	TestEqual(TEXT("Far target is not chained"), ChainFar->CharacterDataComp->GetCurrentHP(), 1000);
	TestTrue(TEXT("Only the primary normal-attack hit gives +0.2 rage"), FMath::IsNearlyEqual(Hero->GetCurrentRage(), RageBefore + 0.2f, 1e-3f));
	SetAttr(Hero, AttributeEnum::ElementLightning, 0);

	// 4. 毒：命中施毒几率 100%，锐器命中 → 中毒 5 秒、值 20；钝器命中不施毒
	ACombatCharacter* Spider = Scene.SpawnEnemy(FVector(0, 600, 0), 1000);
	SetAttr(Spider, AttributeEnum::AttackLow, 5);
	SetAttr(Spider, AttributeEnum::AttackHigh, 5);
	SetAttr(Spider, AttributeEnum::PoisonOnHit, 100);
	Spider->CharacterDataComp->WeaponPhysType = static_cast<int32>(EWeaponPhysType::Sharp);
	FCombatResult Bite = Hit(Spider, Hero, Physical, { 100, 0 });
	TestTrue(TEXT("Sharp hit poisons"), On(Bite, PoisonP));
	TestTrue(TEXT("Poison duration 5s"), FMath::IsNearlyEqual(Dur(Bite, PoisonP), 5.0f, 1e-3f));
	TestTrue(TEXT("Poison value = output -20%"), FMath::IsNearlyEqual(Val(Bite, PoisonP), 20.0f, 1e-3f));
	Spider->CharacterDataComp->WeaponPhysType = static_cast<int32>(EWeaponPhysType::Blunt);
	TestFalse(TEXT("Blunt hit never poisons"), On(Hit(Spider, Hero, Physical, { 100, 0 }), PoisonP));

	// 还原项目设置
	Cfg->BurnDuration = SavedFloats[0];
	Cfg->ChillSlow = SavedFloats[1];
	Cfg->ChillDuration = SavedFloats[2];
	Cfg->FreezeHpPercent = SavedFloats[3];
	Cfg->FreezeDuration = SavedFloats[4];
	Cfg->PoisonDuration = SavedFloats[5];
	Cfg->PoisonOutputReduce = SavedPoisonReduce;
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
	SetAttr(Hero, AttributeEnum::JumpStaminaCostReduce, 100);
	TestEqual(TEXT("Jump stamina cost reduction capped at 75%"), Hero->GetAdjustedJumpStaminaCost(), FMath::Max(1, FMath::RoundToInt(Hero->JumpStaminaCost * 0.25f)));

	SetAttr(Hero, AttributeEnum::FatiguePenaltyReduce, 50);
	TestTrue(TEXT("Fatigue penalty halved: 0.7 -> 0.85"),
		FMath::IsNearlyEqual(Hero->GetAttackDamageMultiplierForZone(EStaminaZone::Fatigued), 0.85f, 1e-3f));

	SetAttr(Hero, AttributeEnum::StaminaRegenPercent, 50);
	TestTrue(TEXT("Stamina regen +50%"), FMath::IsNearlyEqual(Hero->GetEffectiveStaminaRegenRate(), Hero->StaminaRegenRate * 1.5f, 1e-3f));

	const int32 BaseRage = Hero->GetMaxRageCharges();
	SetAttr(Hero, AttributeEnum::RageMax, 2);
	TestEqual(TEXT("Rage max +2"), Hero->GetMaxRageCharges(), BaseRage + 2);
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
	// 短剑 4-9（锐器），武器伤害强化 +50%，物理伤害 +10%
	Equipment->Equip(MakeItem(11071, { FIntPoint(7020, 50), FIntPoint(7012, 10) }), EEquipSlot::MainHand, Replaced);
	// 皮帽 Ac 4，防御强化 +100%，生命 +30
	Equipment->Equip(MakeItem(12010, { FIntPoint(1021, 100), FIntPoint(1001, 30) }), EEquipSlot::Head, Replaced);
	// 小圆盾 Ac 2，格挡 12
	Equipment->Equip(MakeItem(11110, TArray<FIntPoint>()), EEquipSlot::SubHand, Replaced);

	const FEquipmentStatSummary S = UEquipmentStatsLibrary::Summarize(Equipment);
	TestEqual(TEXT("Active weapon is MainHand"), S.ActiveWeaponSlot, EEquipSlot::MainHand);
	TestEqual(TEXT("Weapon min x (1 + 50%)"), S.WeaponDamageMin, 6);
	TestEqual(TEXT("Weapon max x (1 + 50%)"), S.WeaponDamageMax, 14);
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

	// 换成钉头锤 12074（钝器 10-14）
	Equipment->Equip(MakeItem(12074, TArray<FIntPoint>()), EEquipSlot::MainHand, Replaced);
	TestEqual(TEXT("Replaced item is the sword"), Replaced.BaseID, 11071);
	Hero->RefreshEquipmentAttributes();
	TestEqual(TEXT("Hammer is a blunt weapon"), Hero->CharacterDataComp->WeaponPhysType, static_cast<int32>(EWeaponPhysType::Blunt));
	TestEqual(TEXT("Hammer weapon damage"), Hero->CharacterDataComp->WeaponDamageMax, 14);

	return true;
}
#endif
