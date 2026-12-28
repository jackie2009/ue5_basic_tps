#include "HeroSaveSubsystem.h"

#include "HeroSaveGame.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UObjectGlobals.h"
#include "basic_tps/Core/CharacterLevel/CharacterLevelSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/World/StageFlow.h"
#if WITH_EDITOR
#include "Editor.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogHeroSave, Log, All);

const TCHAR* UHeroSaveSubsystem::SlotName = TEXT("EditorHero");

namespace HeroSaveInternal
{
	static TAutoConsoleVariable<int32> CVarEditorHeroSave(
		TEXT("Save.EditorHero"), 1,
		TEXT("编辑器自动存盘英雄数据（1 开 / 0 关）。打包版本始终不存盘。"));

	constexpr float AutoSaveInterval = 15.0f;

	static UHeroSaveSubsystem* FindForWorld(UWorld* World)
	{
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UHeroSaveSubsystem>() : nullptr;
	}

	static FAutoConsoleCommandWithWorld CmdSaveNow(
		TEXT("Save.Now"), TEXT("立刻存一次英雄数据（编辑器）"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UHeroSaveSubsystem* Sub = FindForWorld(World))
			{
				Sub->SaveNow();
			}
		}));

	static FAutoConsoleCommandWithWorld CmdSaveReset(
		TEXT("Save.Reset"), TEXT("删除英雄存档，本次游戏不再自动存，下次开始就是新角色（编辑器）"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UHeroSaveSubsystem* Sub = FindForWorld(World))
			{
				Sub->ResetSave();
			}
			else
			{
				UGameplayStatics::DeleteGameInSlot(UHeroSaveSubsystem::SlotName, 0);
			}
		}));
}

bool UHeroSaveSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if WITH_EDITOR
	return Super::ShouldCreateSubsystem(Outer);
#else
	// 打包的游戏不存盘：每次启动都是新角色，方便玩家反复体验 Demo
	return false;
#endif
}

void UHeroSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (UGameInstance* GI = GetGameInstance())
	{
		LocalPlayerAddedHandle = GI->OnLocalPlayerAddedEvent.AddUObject(this, &UHeroSaveSubsystem::HandleLocalPlayerAdded);
	}
	PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UHeroSaveSubsystem::HandlePreLoadMap);
	TearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &UHeroSaveSubsystem::HandleWorldBeginTearDown);
#if WITH_EDITOR
	// 结束 PIE 时先走 EndPlayOnLocalPc（玩家和背包会先销毁），世界 BeginTearDown 时已经拿不到数据，所以在 PrePIEEnded 存
	PrePIEEndedHandle = FEditorDelegates::PrePIEEnded.AddUObject(this, &UHeroSaveSubsystem::HandlePrePIEEnded);
#endif
	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UHeroSaveSubsystem::HandleAutoSaveTick), HeroSaveInternal::AutoSaveInterval);

	// 本地玩家已经存在（极少见）时直接读档
	if (ULocalPlayer* LP = GetPrimaryLocalPlayer())
	{
		HandleLocalPlayerAdded(LP);
	}
}

void UHeroSaveSubsystem::Deinitialize()
{
	if (UGameInstance* GI = GetGameInstance())
	{
		GI->OnLocalPlayerAddedEvent.Remove(LocalPlayerAddedHandle);
	}
	FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
	FWorldDelegates::OnWorldBeginTearDown.Remove(TearDownHandle);
#if WITH_EDITOR
	FEditorDelegates::PrePIEEnded.Remove(PrePIEEndedHandle);
#endif
	FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
	Super::Deinitialize();
}

bool UHeroSaveSubsystem::IsSavingEnabled() const
{
	return bReadyToSave && !bDisabledThisSession && HeroSaveInternal::CVarEditorHeroSave.GetValueOnGameThread() != 0;
}

ULocalPlayer* UHeroSaveSubsystem::GetPrimaryLocalPlayer() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetFirstGamePlayer() : nullptr;
}

void UHeroSaveSubsystem::HandleLocalPlayerAdded(ULocalPlayer* LocalPlayer)
{
	if (bReadyToSave || !LocalPlayer || LocalPlayer != GetPrimaryLocalPlayer())
	{
		return;
	}
	if (HeroSaveInternal::CVarEditorHeroSave.GetValueOnGameThread() != 0
		&& UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		if (const UHeroSaveGame* Save = Cast<UHeroSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0)))
		{
			ApplySave(LocalPlayer, Save);
		}
	}
	bReadyToSave = true;
}

void UHeroSaveSubsystem::ApplySave(ULocalPlayer* LocalPlayer, const UHeroSaveGame* Save)
{
	// 先等级（决定技能 / 符文解锁），再技能栏，最后道具和血瓶
	if (UCharacterLevelSubsystem* LevelSub = LocalPlayer->GetSubsystem<UCharacterLevelSubsystem>())
	{
		LevelSub->RestoreFromSave(Save->Level, Save->LevelExp);
	}
	if (USkillProgressionSubsystem* SkillSub = LocalPlayer->GetSubsystem<USkillProgressionSubsystem>())
	{
		SkillSub->RestoreLoadout(Save->EquippedSkillSlots, Save->SkillLevels, Save->LearnedSkillRunes, Save->ActiveSkillRunes);
	}
	if (Save->bHasItems)
	{
		LastItems = FItemSystemCarryOver();
		LastItems.bValid = true;
		LastItems.bHadEquipment = true;
		LastItems.Gold = Save->Gold;
		for (const FHeroSaveBagItem& Entry : Save->BagItems)
		{
			LastItems.BagItems.Emplace(Entry.Anchor, Entry.Item);
		}
		LastItems.Equipment = Save->Equipment;
		if (UItemSystemUISubsystem* ItemSub = LocalPlayer->GetSubsystem<UItemSystemUISubsystem>())
		{
			// 交给背包系统：玩家进关卡时按跨关快照还原（和传送门切关同一条路）
			ItemSub->SetCarryOver(LastItems);
		}
	}
	if (UStageFlowSubsystem* Flow = GetGameInstance()->GetSubsystem<UStageFlowSubsystem>())
	{
		Flow->RestoreCompletedQuestLevels(Save->CompletedQuestLevels);
		if (Save->PotionCharges >= 0)
		{
			LastPotionCharges = Save->PotionCharges;
			Flow->SavePotionCharges(Save->PotionCharges);
		}
	}
	UE_LOG(LogHeroSave, Log, TEXT("读档：Lv.%d（%d 经验），道具 %s，血瓶 %d"),
		Save->Level, Save->LevelExp, Save->bHasItems ? TEXT("有") : TEXT("无"), Save->PotionCharges);
}

bool UHeroSaveSubsystem::SaveNow()
{
	if (!IsSavingEnabled())
	{
		return false;
	}
	ULocalPlayer* LP = GetPrimaryLocalPlayer();
	if (!LP)
	{
		return false;
	}

	UHeroSaveGame* Save = Cast<UHeroSaveGame>(UGameplayStatics::CreateSaveGameObject(UHeroSaveGame::StaticClass()));
	if (!Save)
	{
		return false;
	}
	if (const UCharacterLevelSubsystem* LevelSub = LP->GetSubsystem<UCharacterLevelSubsystem>())
	{
		Save->Level = LevelSub->GetCurrentLevel();
		Save->LevelExp = LevelSub->GetCurrentLevelExp();
	}
	if (const USkillProgressionSubsystem* SkillSub = LP->GetSubsystem<USkillProgressionSubsystem>())
	{
		Save->EquippedSkillSlots = SkillSub->GetEquippedSkillSlots();
		Save->SkillLevels = SkillSub->GetSkillLevels();
		Save->LearnedSkillRunes = SkillSub->GetLearnedSkillRunes().Array();
		Save->ActiveSkillRunes = SkillSub->GetActiveSkillRunes();
	}
	if (const UItemSystemUISubsystem* ItemSub = LP->GetSubsystem<UItemSystemUISubsystem>())
	{
		FItemSystemCarryOver Current;
		if (ItemSub->CaptureCurrentItems(Current))
		{
			LastItems = MoveTemp(Current);
		}
	}
	if (LastItems.bValid)
	{
		Save->bHasItems = true;
		Save->Gold = LastItems.Gold;
		for (const TPair<int32, FItemInstance>& Entry : LastItems.BagItems)
		{
			FHeroSaveBagItem& Out = Save->BagItems.AddDefaulted_GetRef();
			Out.Anchor = Entry.Key;
			Out.Item = Entry.Value;
		}
		Save->Equipment = LastItems.Equipment;
	}
	if (const UStageFlowSubsystem* Flow = GetGameInstance()->GetSubsystem<UStageFlowSubsystem>())
	{
		if (Flow->GetSavedPotionCharges() >= 0)
		{
			LastPotionCharges = Flow->GetSavedPotionCharges();
		}
		Save->CompletedQuestLevels = Flow->GetCompletedQuestLevels();
	}
	Save->PotionCharges = LastPotionCharges;

	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotName, 0);
	UE_LOG(LogHeroSave, Verbose, TEXT("存档 %s：Lv.%d，背包 %d 件"), bOk ? TEXT("成功") : TEXT("失败"), Save->Level, Save->BagItems.Num());
	return bOk;
}

void UHeroSaveSubsystem::ResetSave()
{
	UGameplayStatics::DeleteGameInSlot(SlotName, 0);
	bDisabledThisSession = true;
	UE_LOG(LogHeroSave, Log, TEXT("已删除英雄存档，本次游戏不再自动存；下次开始游戏是新角色"));
}

void UHeroSaveSubsystem::HandlePreLoadMap(const FString& MapName)
{
	SaveNow();
}

void UHeroSaveSubsystem::HandleWorldBeginTearDown(UWorld* World)
{
	// 结束游戏 / 切关卡时，在关卡里的角色和背包被销毁之前存一次
	if (World && World->IsGameWorld() && World->GetGameInstance() == GetGameInstance())
	{
		SaveNow();
	}
}

void UHeroSaveSubsystem::HandlePrePIEEnded(const bool bIsSimulating)
{
	SaveNow();
}

bool UHeroSaveSubsystem::HandleAutoSaveTick(float DeltaTime)
{
	SaveNow();
	return true;
}
