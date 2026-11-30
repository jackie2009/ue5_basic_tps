#include "ActionSpeedBuffTests.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "basic_tps/Core/Character/BuffComponent.h"
#include "basic_tps/Core/Character/CombatCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FActionSpeedBuffTest, "BasicTPS.Combat.ActionSpeedBuff",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FActionSpeedBuffTest::RunTest(const FString& Parameters)
{
	// 1. 校验现有冰/冻结蓝图 Buff 在 ApplyAttributesModify 升级为 BlueprintNativeEvent 后仍可正常加载
	UClass* IceBuffCls = LoadClass<UBuffLogicBase>(nullptr, TEXT("/Game/TableDataExtra/Buffs/BP_BFLG_Ice.BP_BFLG_Ice_C"));
	UClass* FrozenBuffCls = LoadClass<UBuffLogicBase>(nullptr, TEXT("/Game/TableDataExtra/Buffs/BP_BFLG_Frozen.BP_BFLG_Frozen_C"));
	TestNotNull(TEXT("BP_BFLG_Ice_C loaded"), IceBuffCls);
	TestNotNull(TEXT("BP_BFLG_Frozen_C loaded"), FrozenBuffCls);

	// 2. 创建隔离测试世界与 CombatCharacter
	const auto InitVals = UWorld::InitializationValues()
		.AllowAudioPlayback(false)
		.CreatePhysicsScene(false)
		.CreateNavigation(false)
		.CreateAISystem(false)
		.ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &InitVals);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->SetBegunPlay(true);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACombatCharacter* Char = World->SpawnActor<ACombatCharacter>(ACombatCharacter::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	TestNotNull(TEXT("Spawned ACombatCharacter"), Char);
	if (!Char || !Char->BuffComp || !Char->GetCharacterMovement() || !Char->GetMesh())
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}

	Char->GetCharacterMovement()->MaxWalkSpeed = 500.0f;
	if (!Char->HasActorBegunPlay())
	{
		Char->DispatchBeginPlay();
	}

	UBuffComponent* BuffComp = Char->BuffComp;
	TestTrue(TEXT("Initial ActionSpeed == 1.0"), FMath::IsNearlyEqual(BuffComp->ActionSpeed, 1.0f, 1e-3f));
	TestTrue(TEXT("Initial MaxWalkSpeed == 500"), FMath::IsNearlyEqual(Char->GetCharacterMovement()->MaxWalkSpeed, 500.0f, 1e-2f));
	TestTrue(TEXT("Initial GlobalAnimRateScale == 1.0"), FMath::IsNearlyEqual(Char->GetMesh()->GlobalAnimRateScale, 1.0f, 1e-3f));

	// 3. 挂上 30% 冰缓（ApplyActionSlow(0.3)）→ ActionSpeed=0.7，动画与移速均降为 0.7 倍，CustomTimeDilation 保持 1.0
	UTestActionSlowBuff* ChillBuff = NewObject<UTestActionSlowBuff>(Char);
	ChillBuff->InitBaseData(Char, Char, 3.0f, 30);
	ChillBuff->SlowRatio = 0.3f;
	BuffComp->AddBuff(ChillBuff);

	TestTrue(TEXT("Chill ActionSpeed == 0.7"), FMath::IsNearlyEqual(BuffComp->ActionSpeed, 0.7f, 1e-3f));
	TestTrue(TEXT("Chill EffectiveActionSpeed == 0.7"), FMath::IsNearlyEqual(BuffComp->GetEffectiveActionSpeed(), 0.7f, 1e-3f));
	TestTrue(TEXT("Chill GlobalAnimRateScale == 0.7"), FMath::IsNearlyEqual(Char->GetMesh()->GlobalAnimRateScale, 0.7f, 1e-3f));
	TestTrue(TEXT("Chill MaxWalkSpeed == 350"), FMath::IsNearlyEqual(Char->GetCharacterMovement()->MaxWalkSpeed, 350.0f, 1e-2f));
	TestTrue(TEXT("CustomTimeDilation untouched == 1.0"), FMath::IsNearlyEqual(Char->CustomTimeDilation, 1.0f, 1e-3f));

	auto AdvanceWorld = [&](float Seconds)
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Seconds / 0.05f));
		const float StepDt = Seconds / static_cast<float>(Steps);
		for (int32 i = 0; i < Steps; ++i)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, StepDt);
		}
	};

	// 4. 冰缓期间外部切换基础速度（如疾跑 500 -> 600），Tick 后应按 0.7 缩放为 420，不漂移
	Char->GetCharacterMovement()->MaxWalkSpeed = 600.0f;
	AdvanceWorld(0.2f);
	TestTrue(TEXT("Sprint while chilled scales to 420"), FMath::IsNearlyEqual(Char->GetCharacterMovement()->MaxWalkSpeed, 420.0f, 1e-2f));

	// 5. 叠加第二层减速（乘 0.3 → 0.7 * 0.3 = 0.21，被下限 MinActionSpeed=0.25 钳位）
	UTestActionMultiplyBuff* HeavySlow = NewObject<UTestActionMultiplyBuff>(Char);
	HeavySlow->InitBaseData(Char, Char, 3.0f, 70);
	HeavySlow->SpeedMultiplier = 0.3f;
	BuffComp->AddBuff(HeavySlow);

	TestTrue(TEXT("Stacked slow clamped to MinActionSpeed 0.25"), FMath::IsNearlyEqual(BuffComp->ActionSpeed, 0.25f, 1e-3f));
	TestTrue(TEXT("Stacked slow GlobalAnimRateScale == 0.25"), FMath::IsNearlyEqual(Char->GetMesh()->GlobalAnimRateScale, 0.25f, 1e-3f));
	TestTrue(TEXT("Stacked slow MaxWalkSpeed == 150 (600*0.25)"), FMath::IsNearlyEqual(Char->GetCharacterMovement()->MaxWalkSpeed, 150.0f, 1e-2f));

	BuffComp->RemoveBuff(HeavySlow);
	TestTrue(TEXT("After removing HeavySlow -> back to 0.7"), FMath::IsNearlyEqual(BuffComp->ActionSpeed, 0.7f, 1e-3f));
	TestTrue(TEXT("After removing HeavySlow -> MaxWalkSpeed == 420"), FMath::IsNearlyEqual(Char->GetCharacterMovement()->MaxWalkSpeed, 420.0f, 1e-2f));

	// 6. 同时叠加冻结硬控 → 动画=0、移速=0；移除冻结后无缝回到 0.7 冰缓（不会跳回 1.0）
	UTestFreezeControlBuff* FreezeBuff = NewObject<UTestFreezeControlBuff>(Char);
	FreezeBuff->InitBaseData(Char, Char, 1.5f, 100);
	BuffComp->AddBuff(FreezeBuff);

	TestTrue(TEXT("Frozen EffectiveActionSpeed == 0"), FMath::IsNearlyEqual(BuffComp->GetEffectiveActionSpeed(), 0.0f, 1e-3f));
	TestTrue(TEXT("Frozen GlobalAnimRateScale == 0"), FMath::IsNearlyEqual(Char->GetMesh()->GlobalAnimRateScale, 0.0f, 1e-3f));
	TestTrue(TEXT("Frozen MaxWalkSpeed == 0"), FMath::IsNearlyEqual(Char->GetCharacterMovement()->MaxWalkSpeed, 0.0f, 1e-2f));

	BuffComp->RemoveBuff(FreezeBuff);
	TestTrue(TEXT("After thaw with chill active -> GlobalAnimRateScale == 0.7"), FMath::IsNearlyEqual(Char->GetMesh()->GlobalAnimRateScale, 0.7f, 1e-3f));
	TestTrue(TEXT("After thaw with chill active -> MaxWalkSpeed == 420"), FMath::IsNearlyEqual(Char->GetCharacterMovement()->MaxWalkSpeed, 420.0f, 1e-2f));

	// 7. 移除冰缓后完全恢复到新基线 600 与 1.0
	BuffComp->RemoveBuff(ChillBuff);
	TestTrue(TEXT("After all buffs removed -> ActionSpeed == 1.0"), FMath::IsNearlyEqual(BuffComp->ActionSpeed, 1.0f, 1e-3f));
	TestTrue(TEXT("After all buffs removed -> GlobalAnimRateScale == 1.0"), FMath::IsNearlyEqual(Char->GetMesh()->GlobalAnimRateScale, 1.0f, 1e-3f));
	TestTrue(TEXT("After all buffs removed -> MaxWalkSpeed restored to 600"), FMath::IsNearlyEqual(Char->GetCharacterMovement()->MaxWalkSpeed, 600.0f, 1e-2f));

	// 8. 测试蓝图直接 Set OwnerBuff->ActionSpeed = 0.6 并测试到期自动还原
	UTestDirectActionSpeedBuff* DirectBuff = NewObject<UTestDirectActionSpeedBuff>(Char);
	DirectBuff->InitBaseData(Char, Char, 0.25f, 40);
	DirectBuff->TargetActionSpeed = 0.6f;
	BuffComp->AddBuff(DirectBuff);
	TestTrue(TEXT("Direct Set ActionSpeed == 0.6"), FMath::IsNearlyEqual(Char->GetMesh()->GlobalAnimRateScale, 0.6f, 1e-3f));
	TestTrue(TEXT("Direct Set MaxWalkSpeed == 360"), FMath::IsNearlyEqual(Char->GetCharacterMovement()->MaxWalkSpeed, 360.0f, 1e-2f));

	AdvanceWorld(0.5f);
	TestTrue(TEXT("Expired buff restores ActionSpeed == 1.0"), FMath::IsNearlyEqual(BuffComp->ActionSpeed, 1.0f, 1e-3f));
	TestTrue(TEXT("Expired buff restores GlobalAnimRateScale == 1.0"), FMath::IsNearlyEqual(Char->GetMesh()->GlobalAnimRateScale, 1.0f, 1e-3f));
	TestTrue(TEXT("Expired buff restores MaxWalkSpeed == 600"), FMath::IsNearlyEqual(Char->GetCharacterMovement()->MaxWalkSpeed, 600.0f, 1e-2f));

	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
