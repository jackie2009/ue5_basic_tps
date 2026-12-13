#include "SkillProgressionSubsystem.h"

#include "SkillSystemConfigDataAsset.h"
#include "SkillSystemSettings.h"
#include "UI/SkillPickWidget.h"
#include "UI/SkillScreenWidget.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "basic_tps/Core/ItemSystem/UI/Subsystem/ItemSystemUISubsystem.h"
#include "basic_tps/Core/Loot/ExpOrbActor.h"
#include "basic_tps/Core/TableData/SkillBaseVo.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "UObject/UObjectGlobals.h"

namespace SkillConsoleCommands
{
	static USkillProgressionSubsystem* ResolveSubsystem(UWorld* World)
	{
		if (!World) return nullptr;
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
		{
			if (ULocalPlayer* LP = PC->GetLocalPlayer())
			{
				return LP->GetSubsystem<USkillProgressionSubsystem>();
			}
		}
		return nullptr;
	}

	static void NotifyScreenAndLog(const FString& Msg, FColor Color = FColor::Yellow)
	{
		UE_LOG(LogTemp, Display, TEXT("[SkillSystem] %s"), *Msg);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.0f, Color, Msg);
		}
	}

	static FAutoConsoleCommandWithWorldAndArgs CmdAddSkillExp(
		TEXT("Skill.AddExp"),
		TEXT("增加总技能经验并自动按阈值转化为技能点。用法: Skill.AddExp [数量，默认1000]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			USkillProgressionSubsystem* Sub = ResolveSubsystem(World);
			if (!Sub)
			{
				NotifyScreenAndLog(TEXT("Skill.AddExp 失败：未找到本地玩家技能子系统（请在 PIE 中使用）"), FColor::Red);
				return;
			}
			const int32 Amount = (Args.Num() > 0 && Args[0].IsNumeric()) ? FCString::Atoi(*Args[0]) : 1000;
			if (Amount <= 0)
			{
				NotifyScreenAndLog(TEXT("Skill.AddExp 需要正整数参数，例如: Skill.AddExp 1000"), FColor::Red);
				return;
			}
			const int32 GainedPts = Sub->AddSkillExp(Amount);
			NotifyScreenAndLog(FString::Printf(
				TEXT("获得技能经验 +%d（转化技能点 +%d）| 总经验: %lld | 可用技能点: %d"),
				Amount, GainedPts, Sub->GetTotalSkillExp(), Sub->GetAvailableSkillPoints()),
				FColor(245, 210, 100));
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdAddSkillPoints(
		TEXT("Skill.AddPoints"),
		TEXT("直接增加技能点。用法: Skill.AddPoints [数量，默认5]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			USkillProgressionSubsystem* Sub = ResolveSubsystem(World);
			if (!Sub)
			{
				NotifyScreenAndLog(TEXT("Skill.AddPoints 失败：未找到本地玩家技能子系统（请在 PIE 中使用）"), FColor::Red);
				return;
			}
			const int32 Amount = (Args.Num() > 0 && Args[0].IsNumeric()) ? FCString::Atoi(*Args[0]) : 5;
			if (Amount <= 0)
			{
				NotifyScreenAndLog(TEXT("Skill.AddPoints 需要正整数参数，例如: Skill.AddPoints 5"), FColor::Red);
				return;
			}
			Sub->AddBonusSkillPoints(Amount);
			NotifyScreenAndLog(FString::Printf(
				TEXT("获得技能点 +%d | 当前可用技能点: %d"),
				Amount, Sub->GetAvailableSkillPoints()),
				FColor(140, 235, 140));
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdLearnSkill(
		TEXT("Skill.Learn"),
		TEXT("直接学会（不花点）并装备。用法: Skill.Learn <技能ID> [0 = 忘掉]，例如 Skill.Learn 100010"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			USkillProgressionSubsystem* Sub = ResolveSubsystem(World);
			if (!Sub || Args.Num() < 1 || !Args[0].IsNumeric())
			{
				NotifyScreenAndLog(TEXT("用法: Skill.Learn <技能ID> [0]（请在 PIE 中使用）"), FColor::Red);
				return;
			}
			const int32 SkillID = FCString::Atoi(*Args[0]);
			const bool bLearn = !(Args.Num() > 1 && Args[1] == TEXT("0"));
			const bool bOk = Sub->DebugSetLearned(SkillID, bLearn);
			NotifyScreenAndLog(FString::Printf(TEXT("Skill.Learn %d %s：%s"), SkillID, bLearn ? TEXT("学会") : TEXT("忘掉"),
				bOk ? TEXT("成功") : TEXT("失败（技能不在配置里？）")), bOk ? FColor(140, 235, 140) : FColor::Red);
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdSetMastery(
		TEXT("Skill.Mastery"),
		TEXT("直接设槽位精通（不花点）。用法: Skill.Mastery <槽位 0~3> <等级>，例如 Skill.Mastery 1 5"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			USkillProgressionSubsystem* Sub = ResolveSubsystem(World);
			if (!Sub || Args.Num() < 2 || !Args[0].IsNumeric() || !Args[1].IsNumeric())
			{
				NotifyScreenAndLog(TEXT("用法: Skill.Mastery <槽位> <等级>（请在 PIE 中使用）"), FColor::Red);
				return;
			}
			const int32 SlotIndex = FCString::Atoi(*Args[0]);
			const bool bOk = Sub->DebugSetSlotMastery(SlotIndex, FCString::Atoi(*Args[1]));
			NotifyScreenAndLog(FString::Printf(TEXT("Skill.Mastery 槽 %d → Lv%d：%s"), SlotIndex, Sub->GetSlotMastery(SlotIndex),
				bOk ? TEXT("成功") : TEXT("失败")), bOk ? FColor(140, 235, 140) : FColor::Red);
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdSetRune(
		TEXT("Skill.Rune"),
		TEXT("直接给本局战纹。用法: Skill.Rune <战纹ID> [等级 0~2，默认 1]，例如 Skill.Rune HeavyShockwave 2；不带参数列出全部战纹"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			USkillProgressionSubsystem* Sub = ResolveSubsystem(World);
			const USkillSystemConfigDataAsset* Config = Sub ? Sub->GetConfig() : nullptr;
			if (!Config)
			{
				NotifyScreenAndLog(TEXT("Skill.Rune 失败：请在 PIE 中使用"), FColor::Red);
				return;
			}
			if (Args.Num() < 1)
			{
				for (const FWarRuneEntry& Rune : Config->WarRunes)
				{
					NotifyScreenAndLog(FString::Printf(TEXT("%s  %s  Lv%d"), *Rune.RuneID.ToString(), *Rune.DisplayName.ToString(), Sub->GetRuneLevel(Rune.RuneID)));
				}
				return;
			}
			const int32 Level = (Args.Num() > 1 && Args[1].IsNumeric()) ? FCString::Atoi(*Args[1]) : 1;
			const bool bOk = Sub->DebugSetRune(FName(*Args[0]), Level);
			NotifyScreenAndLog(FString::Printf(TEXT("Skill.Rune %s → Lv%d：%s"), *Args[0], Level, bOk ? TEXT("成功") : TEXT("失败（没有这个战纹）")),
				bOk ? FColor(140, 235, 140) : FColor::Red);
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdRunePick(
		TEXT("Skill.RunePick"),
		TEXT("直接弹战纹三选一。用法: Skill.RunePick [次数，默认 1]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (USkillProgressionSubsystem* Sub = ResolveSubsystem(World))
			{
				Sub->DebugAddRunePicks((Args.Num() > 0 && Args[0].IsNumeric()) ? FMath::Max(1, FCString::Atoi(*Args[0])) : 1);
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdResetSkills(
		TEXT("Skill.Reset"),
		TEXT("重置技能经验、技能点、已学技能与槽位精通（回到开局状态）"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			USkillProgressionSubsystem* Sub = ResolveSubsystem(World);
			if (!Sub) return;
			Sub->ResetProgression();
			NotifyScreenAndLog(TEXT("技能系统已重置：只剩开局技能，经验、技能点、槽位精通归零"), FColor::Silver);
		}));
}

class FSkillSystemInputProcessor : public IInputProcessor
{
public:
	explicit FSkillSystemInputProcessor(USkillProgressionSubsystem* InOwner) : Owner(InOwner) {}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		USkillProgressionSubsystem* S = Owner.Get();
		return S && S->HandleKeyDown(InKeyEvent.GetKey(), InKeyEvent.IsRepeat());
	}

private:
	TWeakObjectPtr<USkillProgressionSubsystem> Owner;
};

void USkillProgressionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (FSlateApplication::IsInitialized())
	{
		InputProcessor = MakeShared<FSkillSystemInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor);
	}
	PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &USkillProgressionSubsystem::HandlePreLoadMap);
	EnsureInitialized();
}

void USkillProgressionSubsystem::Deinitialize()
{
	if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();
	StopPickDelay();
	FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
	if (SkillScreen)
	{
		SkillScreen->RemoveFromParent();
		SkillScreen = nullptr;
	}
	if (PickScreen)
	{
		PickScreen->RemoveFromParent();
		PickScreen = nullptr;
	}
	Super::Deinitialize();
}

USkillProgressionSubsystem* USkillProgressionSubsystem::GetForActor(const AActor* WorldContextActor)
{
	if (!IsValid(WorldContextActor))
	{
		return nullptr;
	}
	if (const APlayerController* PC = Cast<APlayerController>(WorldContextActor))
	{
		if (ULocalPlayer* LP = PC->GetLocalPlayer())
		{
			return LP->GetSubsystem<USkillProgressionSubsystem>();
		}
	}
	if (const APawn* Pawn = Cast<APawn>(WorldContextActor))
	{
		if (const APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
		{
			if (ULocalPlayer* LP = PC->GetLocalPlayer())
			{
				return LP->GetSubsystem<USkillProgressionSubsystem>();
			}
		}
	}
	if (const UWorld* World = WorldContextActor->GetWorld())
	{
		if (APlayerController* FirstPC = UGameplayStatics::GetPlayerController(World, 0))
		{
			if (ULocalPlayer* LP = FirstPC->GetLocalPlayer())
			{
				return LP->GetSubsystem<USkillProgressionSubsystem>();
			}
		}
	}
	return nullptr;
}

const USkillSystemConfigDataAsset* USkillProgressionSubsystem::GetConfig() const
{
	if (IsValid(CachedConfig))
	{
		return CachedConfig;
	}

	if (const USkillSystemSettings* Settings = GetDefault<USkillSystemSettings>())
	{
		if (!Settings->SkillConfigAsset.IsNull())
		{
			CachedConfig = Settings->SkillConfigAsset.LoadSynchronous();
		}
	}

	if (!IsValid(CachedConfig))
	{
		USkillSystemConfigDataAsset* Fallback = NewObject<USkillSystemConfigDataAsset>(const_cast<USkillProgressionSubsystem*>(this));
		CachedConfig = Fallback;
	}
	return CachedConfig;
}

void USkillProgressionSubsystem::OverrideConfigForTest(USkillSystemConfigDataAsset* InConfig)
{
	CachedConfig = InConfig;
	ResetProgression();
}

void USkillProgressionSubsystem::EnsureInitialized()
{
	if (bProgressionInitialized)
	{
		return;
	}
	bProgressionInitialized = true;
	ApplyDefaultUnlocks();
}

void USkillProgressionSubsystem::ApplyDefaultUnlocks()
{
	LearnedSkills.Reset();
	SlotMastery.Reset();
	EquippedSkillSlots.Reset();
	PickChoices.Reset();

	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config)
	{
		return;
	}

	const int32 NumSlots = Config->GetSlotCount();
	EquippedSkillSlots.SetNumZeroed(NumSlots);
	SlotMastery.SetNumZeroed(NumSlots);

	for (int32 SlotIdx = 0; SlotIdx < NumSlots; ++SlotIdx)
	{
		const FSkillSlotCatalog& Slot = Config->SlotCatalogs[SlotIdx];
		for (const FSkillUnlockEntry& Entry : Slot.Skills)
		{
			if (Entry.SkillID > 0 && Entry.bUnlockedByDefault)
			{
				LearnedSkills.Add(Entry.SkillID);
				if (EquippedSkillSlots[SlotIdx] == 0)
				{
					EquippedSkillSlots[SlotIdx] = Entry.SkillID;
				}
			}
		}
	}
}

void USkillProgressionSubsystem::ResetRun()
{
	StopPickDelay();
	ClosePickScreen();
	PickChoices.Reset();
	RuneLevels.Reset();
	RunExp = 0;
	RunExpConsumed = 0;
	RunePicksEarned = 0;
	RunePicksUsed = 0;
}

void USkillProgressionSubsystem::ResetProgression()
{
	TotalSkillExp = 0;
	ExpConsumedForEarnedPoints = 0;
	EarnedSkillPoints = 0;
	BonusSkillPoints = 0;
	SpentSkillPoints = 0;
	bProgressionInitialized = true;
	ResetRun();
	ApplyDefaultUnlocks();
	SyncToCurrentLocalHero();
	UpdatePickPause();
	OnSkillProgressionChanged.Broadcast();
}

int32 USkillProgressionSubsystem::AddSkillExp(int32 RawExpAmount)
{
	EnsureInitialized();
	if (RawExpAmount <= 0)
	{
		return 0;
	}

	const USkillSystemSettings* Settings = GetDefault<USkillSystemSettings>();
	const float Mult = Settings ? FMath::Max(0.0f, Settings->SkillExpMultiplier) : 1.0f;
	const int32 FinalExp = FMath::RoundToInt(static_cast<float>(RawExpAmount) * Mult);
	if (FinalExp <= 0)
	{
		return 0;
	}

	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config)
	{
		return 0;
	}

	TotalSkillExp += FinalExp;
	int32 GainedPoints = 0;

	while (true)
	{
		const int32 Required = Config->GetExpRequiredForPointIndex(EarnedSkillPoints);
		const int64 Remaining = TotalSkillExp - ExpConsumedForEarnedPoints;
		if (Remaining < Required)
		{
			break;
		}
		ExpConsumedForEarnedPoints += Required;
		++EarnedSkillPoints;
		++GainedPoints;
	}

	// 同一份经验也算进本局战纹进度
	RunExp += FinalExp;
	int32 GainedPicks = 0;
	while (true)
	{
		const int32 RuneRequired = Config->GetRuneExpRequired(RunePicksEarned);
		if (RunExp - RunExpConsumed < RuneRequired)
		{
			break;
		}
		RunExpConsumed += RuneRequired;
		++RunePicksEarned;
		++GainedPicks;
	}

	OnSkillProgressionChanged.Broadcast();
	if (GainedPoints > 0)
	{
		OnSkillPointsEarned.Broadcast(GainedPoints, GetAvailableSkillPoints());
	}
	if (GainedPicks > 0)
	{
		OfferPickIfNeeded();
	}
	return GainedPoints;
}

void USkillProgressionSubsystem::AddBonusSkillPoints(int32 BonusPoints)
{
	EnsureInitialized();
	if (BonusPoints <= 0)
	{
		return;
	}
	BonusSkillPoints += BonusPoints;
	OnSkillProgressionChanged.Broadcast();
	OnSkillPointsEarned.Broadcast(BonusPoints, GetAvailableSkillPoints());
}

bool USkillProgressionSubsystem::DebugSetLearned(int32 SkillID, bool bLearn)
{
	EnsureInitialized();
	const USkillSystemConfigDataAsset* Config = GetConfig();
	int32 SlotIndex = INDEX_NONE;
	if (!Config || !Config->FindSkillEntry(SkillID, &SlotIndex) || SlotIndex == INDEX_NONE)
	{
		return false;
	}
	if (EquippedSkillSlots.Num() <= SlotIndex)
	{
		EquippedSkillSlots.SetNumZeroed(SlotIndex + 1);
	}
	if (bLearn)
	{
		LearnedSkills.Add(SkillID);
		EquippedSkillSlots[SlotIndex] = SkillID;
	}
	else
	{
		LearnedSkills.Remove(SkillID);
		if (EquippedSkillSlots[SlotIndex] == SkillID)
		{
			EquippedSkillSlots[SlotIndex] = 0;
		}
	}
	SyncToCurrentLocalHero();
	OnSkillSlotEquippedChanged.Broadcast(SlotIndex, EquippedSkillSlots[SlotIndex]);
	OnSkillProgressionChanged.Broadcast();
	return true;
}

bool USkillProgressionSubsystem::DebugSetSlotMastery(int32 SlotIndex, int32 Level)
{
	EnsureInitialized();
	if (SlotIndex < 0 || SlotIndex >= GetSlotCount())
	{
		return false;
	}
	if (SlotMastery.Num() <= SlotIndex)
	{
		SlotMastery.SetNumZeroed(SlotIndex + 1);
	}
	SlotMastery[SlotIndex] = FMath::Clamp(Level, 0, GetMasteryMaxLevel());
	OnSkillProgressionChanged.Broadcast();
	return true;
}

int32 USkillProgressionSubsystem::GetAvailableSkillPoints() const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const int32 Starting = Config ? FMath::Max(0, Config->StartingSkillPoints) : 0;
	return FMath::Max(0, Starting + EarnedSkillPoints + BonusSkillPoints - SpentSkillPoints);
}

void USkillProgressionSubsystem::GetNextPointExpProgress(int32& OutExpInCurrentStep, int32& OutExpRequiredForNext, float& OutPercent) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	OutExpRequiredForNext = Config ? Config->GetExpRequiredForPointIndex(EarnedSkillPoints) : 500;
	OutExpInCurrentStep = static_cast<int32>(FMath::Max<int64>(0, TotalSkillExp - ExpConsumedForEarnedPoints));
	OutPercent = (OutExpRequiredForNext > 0)
		? FMath::Clamp(static_cast<float>(OutExpInCurrentStep) / static_cast<float>(OutExpRequiredForNext), 0.0f, 1.0f)
		: 0.0f;
}

int32 USkillProgressionSubsystem::GetSlotCount() const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	return Config ? Config->GetSlotCount() : EquippedSkillSlots.Num();
}

bool USkillProgressionSubsystem::IsSkillUnlocked(int32 SkillID) const
{
	return LearnedSkills.Contains(SkillID);
}

int32 USkillProgressionSubsystem::GetSkillLearnCost() const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	return Config ? FMath::Max(0, Config->SkillLearnCost) : 1;
}

bool USkillProgressionSubsystem::CanLearnSkill(int32 SkillID) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const FSkillUnlockEntry* Entry = Config ? Config->FindSkillEntry(SkillID) : nullptr;
	if (!Entry || IsSkillUnlocked(SkillID) || GetAvailableSkillPoints() < GetSkillLearnCost())
	{
		return false;
	}
	return Entry->PrerequisiteSkillID <= 0 || IsSkillUnlocked(Entry->PrerequisiteSkillID);
}

bool USkillProgressionSubsystem::LearnSkill(int32 SkillID)
{
	EnsureInitialized();
	if (!CanLearnSkill(SkillID))
	{
		return false;
	}
	int32 SlotIndex = INDEX_NONE;
	GetConfig()->FindSkillEntry(SkillID, &SlotIndex);
	LearnedSkills.Add(SkillID);
	SpentSkillPoints += GetSkillLearnCost();

	if (EquippedSkillSlots.Num() <= SlotIndex)
	{
		EquippedSkillSlots.SetNumZeroed(SlotIndex + 1);
	}
	const bool bAutoEquipped = (EquippedSkillSlots[SlotIndex] == 0);
	if (bAutoEquipped)
	{
		EquippedSkillSlots[SlotIndex] = SkillID;
		SyncToCurrentLocalHero();
		OnSkillSlotEquippedChanged.Broadcast(SlotIndex, SkillID);
	}
	OnSkillProgressionChanged.Broadcast();
	return true;
}

int32 USkillProgressionSubsystem::GetSlotMastery(int32 SlotIndex) const
{
	return SlotMastery.IsValidIndex(SlotIndex) ? SlotMastery[SlotIndex] : 0;
}

int32 USkillProgressionSubsystem::GetMasteryMaxLevel() const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	return Config ? FMath::Max(0, Config->MasteryMaxLevel) : 5;
}

int32 USkillProgressionSubsystem::GetSkillMastery(int32 SkillID) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	int32 SlotIndex = INDEX_NONE;
	return (Config && Config->FindSkillEntry(SkillID, &SlotIndex)) ? GetSlotMastery(SlotIndex) : 0;
}

bool USkillProgressionSubsystem::CanUpgradeSlotMastery(int32 SlotIndex) const
{
	return SlotIndex >= 0 && SlotIndex < GetSlotCount()
		&& GetSlotMastery(SlotIndex) < GetMasteryMaxLevel()
		&& GetAvailableSkillPoints() >= 1;
}

bool USkillProgressionSubsystem::UpgradeSlotMastery(int32 SlotIndex)
{
	EnsureInitialized();
	if (!CanUpgradeSlotMastery(SlotIndex))
	{
		return false;
	}
	if (SlotMastery.Num() <= SlotIndex)
	{
		SlotMastery.SetNumZeroed(SlotIndex + 1);
	}
	++SlotMastery[SlotIndex];
	++SpentSkillPoints;
	OnSkillProgressionChanged.Broadcast();
	return true;
}

FString USkillProgressionSubsystem::DescribeMastery(int32 MasteryLevel) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config || MasteryLevel <= 0)
	{
		return FString();
	}
	const int32 DamagePct = FMath::RoundToInt((Config->GetMasteryDamageMultiplier(MasteryLevel) - 1.0f) * 100.0f);
	const int32 CooldownPct = FMath::RoundToInt((1.0f - Config->GetMasteryCooldownMultiplier(MasteryLevel)) * 100.0f);
	return FString::Printf(TEXT("伤害 +%d%%  ·  冷却 −%d%%"), DamagePct, CooldownPct);
}

int32 USkillProgressionSubsystem::GetRuneLevel(FName RuneID) const
{
	const int32* Level = RuneLevels.Find(RuneID);
	return Level ? *Level : 0;
}

void USkillProgressionSubsystem::GetRuneExpProgress(int32& OutExpInCurrentStep, int32& OutExpRequiredForNext, float& OutPercent) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	OutExpRequiredForNext = Config ? Config->GetRuneExpRequired(RunePicksEarned) : 1000;
	OutExpInCurrentStep = static_cast<int32>(FMath::Max<int64>(0, RunExp - RunExpConsumed));
	OutPercent = OutExpRequiredForNext > 0
		? FMath::Clamp(static_cast<float>(OutExpInCurrentStep) / static_cast<float>(OutExpRequiredForNext), 0.0f, 1.0f)
		: 0.0f;
}

bool USkillProgressionSubsystem::DoesRuneApplyTo(const FWarRuneEntry& Rune, int32 SkillID, int32 SlotIndex) const
{
	if (Rune.IsExclusive())
	{
		return Rune.SkillID == SkillID;
	}
	return Rune.SlotIndex < 0 || Rune.SlotIndex == SlotIndex;
}

bool USkillProgressionSubsystem::IsRuneRelevantToEquipped(const FWarRuneEntry& Rune) const
{
	if (Rune.IsExclusive())
	{
		const USkillSystemConfigDataAsset* Config = GetConfig();
		int32 SlotIndex = INDEX_NONE;
		return Config && Config->FindSkillEntry(Rune.SkillID, &SlotIndex) && GetEquippedSkill(SlotIndex) == Rune.SkillID;
	}
	if (Rune.SlotIndex >= 0)
	{
		return GetEquippedSkill(Rune.SlotIndex) > 0;
	}
	for (const int32 Equipped : EquippedSkillSlots)
	{
		if (Equipped > 0)
		{
			return true;
		}
	}
	return false;
}

void USkillProgressionSubsystem::CollectRuneBonuses(int32 SkillID, int32 SlotIndex, TArray<const TMap<FName, float>*>& OutBonuses) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config)
	{
		return;
	}
	for (const FWarRuneEntry& Rune : Config->WarRunes)
	{
		const int32 Level = GetRuneLevel(Rune.RuneID);
		if (Level > 0 && DoesRuneApplyTo(Rune, SkillID, SlotIndex))
		{
			OutBonuses.Add(&Rune.GetBonus(Level));
		}
	}
}

FString USkillProgressionSubsystem::DescribeSkillRunes(int32 SkillID) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	int32 SlotIndex = INDEX_NONE;
	if (!Config || !Config->FindSkillEntry(SkillID, &SlotIndex))
	{
		return FString();
	}
	TArray<FString> Names;
	for (const FWarRuneEntry& Rune : Config->WarRunes)
	{
		const int32 Level = GetRuneLevel(Rune.RuneID);
		if (Level > 0 && DoesRuneApplyTo(Rune, SkillID, SlotIndex))
		{
			Names.Add(Rune.DisplayName.ToString() + (Level >= 2 ? TEXT("（强化）") : TEXT("")));
		}
	}
	return FString::Join(Names, TEXT("、"));
}

FString USkillProgressionSubsystem::DescribeRuneTarget(const FWarRuneEntry& Rune) const
{
	if (Rune.IsExclusive())
	{
		const USkillSystemConfigDataAsset* Config = GetConfig();
		int32 SlotIndex = INDEX_NONE;
		const FSkillUnlockEntry* Entry = Config ? Config->FindSkillEntry(Rune.SkillID, &SlotIndex) : nullptr;
		return FString::Printf(TEXT("%s  %s"), *GetSlotKeyCapLabel(SlotIndex).ToString(),
			*ResolveSkillName(Rune.SkillID, Entry ? Entry->DisplayNameOverride : FText::GetEmpty()));
	}
	return Rune.SlotIndex >= 0 ? FString::Printf(TEXT("%s 槽技能"), *GetSlotKeyCapLabel(Rune.SlotIndex).ToString()) : FString(TEXT("所有技能"));
}

bool USkillProgressionSubsystem::DebugSetRune(FName RuneID, int32 Level)
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config || !Config->FindRune(RuneID))
	{
		return false;
	}
	if (Level <= 0)
	{
		RuneLevels.Remove(RuneID);
	}
	else
	{
		RuneLevels.Add(RuneID, FMath::Min(Level, 2));
	}
	OnSkillProgressionChanged.Broadcast();
	return true;
}

void USkillProgressionSubsystem::DebugAddRunePicks(int32 Count)
{
	if (Count <= 0)
	{
		return;
	}
	RunePicksEarned += Count;
	OnSkillProgressionChanged.Broadcast();
	OfferPickIfNeeded();
}

void USkillProgressionSubsystem::RollPickChoices()
{
	static constexpr int32 ChoiceCount = 3;
	PickChoices.Reset();
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config || RunePicksUsed >= RunePicksEarned)
	{
		return;
	}

	// 候选：没强化满；专属战纹要已学会该技能。权重：专属 已装备 ×3 / 已学会 ×1，通用 ×2
	struct FCandidate
	{
		FName RuneID;
		float Weight = 0.0f;
		bool bRelevant = false;
	};
	TArray<FCandidate> Pool;
	for (const FWarRuneEntry& Rune : Config->WarRunes)
	{
		if (Rune.RuneID.IsNone() || GetRuneLevel(Rune.RuneID) >= 2 || (Rune.IsExclusive() && !IsSkillUnlocked(Rune.SkillID)))
		{
			continue;
		}
		const bool bRelevant = IsRuneRelevantToEquipped(Rune);
		const float Mult = Rune.IsExclusive() ? (bRelevant ? 3.0f : 1.0f) : 2.0f;
		const float W = FMath::Max(0.0f, Rune.Weight) * Mult;
		if (W > 0.0f)
		{
			Pool.Add({ Rune.RuneID, W, bRelevant });
		}
	}

	bool bHasRelevant = false;
	while (PickChoices.Num() < ChoiceCount && Pool.Num() > 0)
	{
		float Total = 0.0f;
		for (const FCandidate& C : Pool)
		{
			Total += C.Weight;
		}
		float Roll = FMath::FRandRange(0.0f, Total);
		int32 Chosen = Pool.Num() - 1;
		for (int32 i = 0; i < Pool.Num(); ++i)
		{
			Roll -= Pool[i].Weight;
			if (Roll <= 0.0f)
			{
				Chosen = i;
				break;
			}
		}
		PickChoices.Add(Pool[Chosen].RuneID);
		bHasRelevant |= Pool[Chosen].bRelevant;
		Pool.RemoveAtSwap(Chosen);
	}

	// 保底：至少 1 张作用于当前已装备的技能
	if (!bHasRelevant && PickChoices.Num() > 0)
	{
		TArray<FName> Relevant;
		for (const FCandidate& C : Pool)
		{
			if (C.bRelevant)
			{
				Relevant.Add(C.RuneID);
			}
		}
		if (Relevant.Num() > 0)
		{
			PickChoices.Last() = Relevant[FMath::RandRange(0, Relevant.Num() - 1)];
		}
	}
}

void USkillProgressionSubsystem::OfferPickIfNeeded()
{
	if (!HasPendingPick())
	{
		RollPickChoices();
		if (!HasPendingPick())
		{
			RunePicksUsed = RunePicksEarned;  // 战纹池抽空了（全部强化满）：这次作废
		}
	}
	// 不马上弹：等附近会自己飞过来的球都吸完（TickPickDelay），吸收特效播完再弹，不打断拾取
	if (HasPendingPick() && !IsPickScreenOpen() && !PickDelayTicker.IsValid())
	{
		PickDelayElapsed = 0.0f;
		PickDelayQuietTime = 0.0f;
		PickDelayTicker = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &USkillProgressionSubsystem::TickPickDelay));
	}
}

bool USkillProgressionSubsystem::AreOrbsIncoming() const
{
	const APlayerController* PC = GetPlayerController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;
	if (!World)
	{
		return false;
	}
	for (TActorIterator<AExpOrbActor> It(World); It; ++It)
	{
		if (It->IsHeadingTo(Pawn))
		{
			return true;
		}
	}
	return false;
}

bool USkillProgressionSubsystem::TickPickDelay(float DeltaTime)
{
	if (IsPickScreenOpen() || !HasPendingPick())
	{
		PickDelayTicker.Reset();
		return false;
	}
	// 别的界面暂停了游戏：球不会动，也不计时
	const APlayerController* PC = GetPlayerController();
	if (!PC || UGameplayStatics::IsGamePaused(PC))
	{
		return true;
	}
	const USkillSystemSettings* Settings = GetDefault<USkillSystemSettings>();
	const float Settle = Settings ? Settings->PickOrbSettleSeconds : 0.3f;
	const float MaxWait = Settings ? Settings->PickOrbMaxWaitSeconds : 3.0f;
	PickDelayElapsed += DeltaTime;
	PickDelayQuietTime = AreOrbsIncoming() ? 0.0f : PickDelayQuietTime + DeltaTime;
	if (PickDelayQuietTime < Settle && PickDelayElapsed < MaxWait)
	{
		return true;
	}
	PickDelayTicker.Reset();
	OpenPickScreen();
	return false;
}

void USkillProgressionSubsystem::StopPickDelay()
{
	if (PickDelayTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PickDelayTicker);
		PickDelayTicker.Reset();
	}
}

void USkillProgressionSubsystem::RequestPickPause()
{
	if (!bPickPauseRequested)
	{
		bPickPauseRequested = true;
		UpdatePickPause();
	}
}

void USkillProgressionSubsystem::UpdatePickPause()
{
	// 三选一入场动画期间游戏照常跑，动画快结束时（界面调 RequestPickPause）才暂停
	const bool bWantPause = IsPickScreenOpen() && bPickPauseRequested;
	if (bWantPause == bPausedForPick)
	{
		return;
	}
	if (APlayerController* PC = GetPlayerController())
	{
		UGameplayStatics::SetGamePaused(PC, bWantPause);
	}
	bPausedForPick = bWantPause;
}

TArray<FSkillPickCardView> USkillProgressionSubsystem::BuildPickCardViews() const
{
	TArray<FSkillPickCardView> Views;
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config)
	{
		return Views;
	}
	for (const FName& RuneID : PickChoices)
	{
		const FWarRuneEntry* Rune = Config->FindRune(RuneID);
		if (!Rune)
		{
			continue;
		}
		const int32 Level = GetRuneLevel(RuneID);
		FSkillPickCardView& V = Views.AddDefaulted_GetRef();
		V.Category = FText::FromString(FString::Printf(TEXT("%s    /    %s"),
			Rune->IsExclusive() ? TEXT("专属战纹") : TEXT("通用战纹"), *DescribeRuneTarget(*Rune)));
		V.Title = Rune->DisplayName;
		V.Description = Level >= 1 && !Rune->DescLv2.IsEmpty() ? Rune->DescLv2 : Rune->DescLv1;
		V.bUpgrade = Level >= 1;
		V.Tag = FText::FromString(V.bUpgrade ? TEXT("强化    2 / 2") : TEXT("新战纹"));
		V.PickedTag = FText::FromString(V.bUpgrade ? TEXT("已强化！") : TEXT("获得！"));
		V.Fallback = FText::FromString(Rune->DisplayName.ToString().Left(1));

		int32 SlotIndex = Rune->SlotIndex;
		if (Rune->IsExclusive())
		{
			const FSkillUnlockEntry* Entry = Config->FindSkillEntry(Rune->SkillID, &SlotIndex);
			V.Icon = Entry ? Entry->Icon : TSoftObjectPtr<UTexture2D>();
			if (GetEquippedSkill(SlotIndex) != Rune->SkillID)
			{
				V.Requirement = FText::FromString(FString::Printf(TEXT("需在菜单把 %s 槽切换为 %s"),
					*GetSlotKeyCapLabel(SlotIndex).ToString(), *ResolveSkillName(Rune->SkillID, Entry ? Entry->DisplayNameOverride : FText::GetEmpty())));
			}
		}
		else if (SlotIndex >= 0)
		{
			const FString Equipped = GetEquippedSkillDisplayName(SlotIndex);
			V.Meta = FText::FromString(Equipped.IsEmpty() ? FString(TEXT("这个槽还没有装备技能")) : FString::Printf(TEXT("当前：%s"), *Equipped));
			if (const FSkillUnlockEntry* Entry = Config->FindSkillEntry(GetEquippedSkill(SlotIndex)))
			{
				V.Icon = Entry->Icon;
			}
		}
	}
	return Views;
}

int32 USkillProgressionSubsystem::GetPendingPickCount() const
{
	return FMath::Max(0, RunePicksEarned - RunePicksUsed);
}

bool USkillProgressionSubsystem::PickChoice(int32 Index)
{
	if (!PickChoices.IsValidIndex(Index))
	{
		return false;
	}
	int32& Level = RuneLevels.FindOrAdd(PickChoices[Index]);
	Level = FMath::Min(Level + 1, 2);
	++RunePicksUsed;
	PickChoices.Reset();
	RollPickChoices();
	OnSkillProgressionChanged.Broadcast();
	return true;
}

bool USkillProgressionSubsystem::EquipSkillToSlot(int32 SlotIndex, int32 SkillID)
{
	EnsureInitialized();
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config || !Config->FindSlotCatalog(SlotIndex))
	{
		return false;
	}

	int32 OwningSlot = INDEX_NONE;
	const FSkillUnlockEntry* Entry = Config->FindSkillEntry(SkillID, &OwningSlot);
	if (!Entry || OwningSlot != SlotIndex || !IsSkillUnlocked(SkillID))
	{
		return false;
	}

	if (EquippedSkillSlots.Num() <= SlotIndex)
	{
		EquippedSkillSlots.SetNumZeroed(SlotIndex + 1);
	}

	if (EquippedSkillSlots[SlotIndex] == SkillID)
	{
		return true;
	}

	EquippedSkillSlots[SlotIndex] = SkillID;
	SyncToCurrentLocalHero();
	OnSkillSlotEquippedChanged.Broadcast(SlotIndex, SkillID);
	OnSkillProgressionChanged.Broadcast();
	return true;
}

int32 USkillProgressionSubsystem::GetEquippedSkill(int32 SlotIndex) const
{
	return EquippedSkillSlots.IsValidIndex(SlotIndex) ? EquippedSkillSlots[SlotIndex] : 0;
}

FString USkillProgressionSubsystem::GetEquippedSkillDisplayName(int32 SlotIndex) const
{
	const int32 SkillID = GetEquippedSkill(SlotIndex);
	if (SkillID <= 0)
	{
		return FString();
	}
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const FSkillUnlockEntry* Entry = Config ? Config->FindSkillEntry(SkillID) : nullptr;
	return ResolveSkillName(SkillID, Entry ? Entry->DisplayNameOverride : FText::GetEmpty());
}

FText USkillProgressionSubsystem::GetSlotKeyCapLabel(int32 SlotIndex) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (const FSkillSlotCatalog* Catalog = Config ? Config->FindSlotCatalog(SlotIndex) : nullptr)
	{
		if (!Catalog->KeyCapLabel.IsEmpty())
		{
			return Catalog->KeyCapLabel;
		}
	}
	return FText::FromString(FString::Printf(TEXT("槽%d"), SlotIndex + 1));
}

FText USkillProgressionSubsystem::GetSlotTitle(int32 SlotIndex) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (const FSkillSlotCatalog* Catalog = Config ? Config->FindSlotCatalog(SlotIndex) : nullptr)
	{
		if (!Catalog->SlotTitle.IsEmpty())
		{
			return Catalog->SlotTitle;
		}
	}
	return FText::FromString(FString::Printf(TEXT("技能槽位 %d"), SlotIndex + 1));
}

void USkillProgressionSubsystem::SyncEquippedSkillsToHero(AHeroCharacter* Hero) const
{
	if (!IsValid(Hero))
	{
		return;
	}
	Hero->EquippedSkillSlots = EquippedSkillSlots;
}

void USkillProgressionSubsystem::SyncToCurrentLocalHero() const
{
	if (AHeroCharacter* Hero = GetCurrentLocalHero())
	{
		SyncEquippedSkillsToHero(Hero);
	}
}

void USkillProgressionSubsystem::GetSlotUnlockCount(int32 SlotIndex, int32& OutUnlockedCount, int32& OutTotalCount) const
{
	OutUnlockedCount = 0;
	OutTotalCount = 0;
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const FSkillSlotCatalog* Slot = Config ? Config->FindSlotCatalog(SlotIndex) : nullptr;
	if (!Slot)
	{
		return;
	}
	OutTotalCount = Slot->Skills.Num();
	for (const FSkillUnlockEntry& Entry : Slot->Skills)
	{
		if (IsSkillUnlocked(Entry.SkillID))
		{
			++OutUnlockedCount;
		}
	}
}

TArray<FSkillNodeViewState> USkillProgressionSubsystem::BuildSlotSkillStates(int32 SlotIndex) const
{
	TArray<FSkillNodeViewState> Result;
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const FSkillSlotCatalog* Slot = Config ? Config->FindSlotCatalog(SlotIndex) : nullptr;
	if (!Slot)
	{
		return Result;
	}

	for (const FSkillUnlockEntry& Entry : Slot->Skills)
	{
		FSkillNodeViewState State;
		if (BuildSkillViewState(Entry.SkillID, State))
		{
			Result.Add(MoveTemp(State));
		}
	}

	Result.Sort([](const FSkillNodeViewState& A, const FSkillNodeViewState& B)
	{
		if (A.Tier != B.Tier) return A.Tier < B.Tier;
		return A.SkillID < B.SkillID;
	});
	return Result;
}

bool USkillProgressionSubsystem::BuildSkillViewState(int32 SkillID, FSkillNodeViewState& OutState) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	int32 SlotIndex = INDEX_NONE;
	const FSkillUnlockEntry* Entry = Config ? Config->FindSkillEntry(SkillID, &SlotIndex) : nullptr;
	if (!Entry || SlotIndex == INDEX_NONE)
	{
		return false;
	}

	OutState = FSkillNodeViewState();
	OutState.SlotIndex = SlotIndex;
	OutState.SkillID = Entry->SkillID;
	OutState.DisplayName = FText::FromString(ResolveSkillName(Entry->SkillID, Entry->DisplayNameOverride));
	OutState.Icon = Entry->Icon;
	OutState.Tier = FMath::Clamp(Entry->Tier, 1, 4);
	OutState.PrerequisiteSkillID = Entry->PrerequisiteSkillID;
	OutState.MasteryLevel = GetSlotMastery(SlotIndex);
	OutState.Description = FText::FromString(ResolveSkillDescription(Entry->SkillID, Entry->DescriptionOverride));
	if (Entry->PrerequisiteSkillID > 0)
	{
		const FSkillUnlockEntry* PreEntry = Config->FindSkillEntry(Entry->PrerequisiteSkillID);
		OutState.PrerequisiteName = FText::FromString(
			ResolveSkillName(Entry->PrerequisiteSkillID, PreEntry ? PreEntry->DisplayNameOverride : FText::GetEmpty()));
	}

	const FSkillBaseVo* Vo = nullptr;
	if (UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::Get())
	{
		if (const TArray<FSkillBaseVo*>* Rows = Tables->SkillBaseMap.Find(Entry->SkillID))
		{
			Vo = Rows->Num() > 0 ? (*Rows)[0] : nullptr;
		}
	}
	if (Vo)
	{
		OutState.CooldownSeconds = FMath::Max(0.0f, Vo->CD * 0.001f) * Config->GetMasteryCooldownMultiplier(OutState.MasteryLevel);
		OutState.StaminaCost = FMath::Max(0, Vo->Spell);
	}

	const AHeroCharacter* Hero = GetCurrentLocalHero();
	if (Hero)
	{
		OutState.RageCost = Hero->GetSkillRageCostByID(Entry->SkillID);
		const USkillLogicBase* Logic = (Hero->SkillComp && Vo) ? Hero->SkillComp->FindSkillLogicTemplate(Vo, 1) : nullptr;
		OutState.bMissingRequiredShield = IsValid(Logic) && Logic->bRequireShield && !USkillLogicBase::HasEquippedShield(Hero);
	}

	OutState.bIsUnlocked = IsSkillUnlocked(Entry->SkillID);
	OutState.bIsEquipped = OutState.bIsUnlocked && (GetEquippedSkill(SlotIndex) == Entry->SkillID);
	OutState.bCanLearn = CanLearnSkill(Entry->SkillID);
	return true;
}

FString USkillProgressionSubsystem::ResolveSkillName(int32 SkillID, const FText& OverrideName) const
{
	if (!OverrideName.IsEmpty())
	{
		return OverrideName.ToString();
	}
	if (UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::Get())
	{
		if (const TArray<FSkillBaseVo*>* Levels = Tables->SkillBaseMap.Find(SkillID))
		{
			if (Levels->Num() > 0 && (*Levels)[0] && !(*Levels)[0]->MagName.TrimStartAndEnd().IsEmpty())
			{
				return (*Levels)[0]->MagName.TrimStartAndEnd();
			}
		}
	}
	return FString::Printf(TEXT("技能 %d"), SkillID);
}

FString USkillProgressionSubsystem::ResolveSkillDescription(int32 SkillID, const FText& OverrideDesc) const
{
	// 技能表里的描述优先，没有再用配置表的描述覆盖
	FString Desc;
	const FSkillBaseVo* LevelVo = nullptr;
	if (UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::Get())
	{
		if (const TArray<FSkillBaseVo*>* Rows = Tables->SkillBaseMap.Find(SkillID))
		{
			LevelVo = Rows->Num() > 0 ? (*Rows)[0] : nullptr;
			if (LevelVo)
			{
				Desc = LevelVo->desc.TrimStartAndEnd();
			}
		}
	}
	if (Desc.IsEmpty())
	{
		Desc = !OverrideDesc.IsEmpty() ? OverrideDesc.ToString() : FString(TEXT("用技能点学会后可在同槽随时切换。"));
	}

	// 技能破甲直接取技能逻辑蓝图上的“技能破甲%”自动补在描述后面，不用在表里手写（改数值不会漏改描述）
	if (const USkillLogicBase* Logic = USkillComponent::LoadSkillLogicCDO(LevelVo))
	{
		const int32 Pen = FMath::Clamp(Logic->ArmorPenetrationPercent, 0, 100);
		if (Pen > 0 && !Desc.Contains(TEXT("破甲")))
		{
			Desc += FString::Printf(TEXT("破甲 %d%%：对方护甲和格挡只剩 %d%% 效果（和武器破甲叠乘）。"), Pen, 100 - Pen);
		}
	}
	return Desc;
}

APlayerController* USkillProgressionSubsystem::GetPlayerController() const
{
	const ULocalPlayer* LP = GetLocalPlayer();
	return (LP && LP->GetWorld()) ? LP->GetPlayerController(LP->GetWorld()) : nullptr;
}

AHeroCharacter* USkillProgressionSubsystem::GetCurrentLocalHero() const
{
	APlayerController* PC = GetPlayerController();
	return PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
}

bool USkillProgressionSubsystem::IsGameViewportFocused() const
{
	const ULocalPlayer* LP = GetLocalPlayer();
	return LP && LP->ViewportClient && LP->ViewportClient->Viewport && LP->ViewportClient->Viewport->HasFocus();
}

bool USkillProgressionSubsystem::IsSkillScreenOpen() const
{
	return SkillScreen && SkillScreen->IsInViewport();
}

bool USkillProgressionSubsystem::HandleKeyDown(const FKey& Key, bool bIsRepeat)
{
	if (bIsRepeat) return false;
	const USkillSystemSettings* Settings = GetDefault<USkillSystemSettings>();
	if (!Settings) return false;

	if (IsPickScreenOpen())
	{
		// 三选一必须选一个：1/2/3 选择，K / Esc 吞掉不关
		const int32 Index = (Key == EKeys::One || Key == EKeys::NumPadOne) ? 0
			: (Key == EKeys::Two || Key == EKeys::NumPadTwo) ? 1
			: (Key == EKeys::Three || Key == EKeys::NumPadThree) ? 2 : INDEX_NONE;
		if (Index != INDEX_NONE)
		{
			PickScreen->RequestPick(Index);
			return true;
		}
		return Key == Settings->ToggleKey || Key == EKeys::Escape;
	}
	if (IsSkillScreenOpen())
	{
		if (Key == Settings->ToggleKey || Key == EKeys::Escape)
		{
			CloseSkillScreen();
			return true;
		}
		return false;
	}
	if (Key == Settings->ToggleKey && IsGameViewportFocused())
	{
		if (APlayerController* PC = GetPlayerController())
		{
			if (const ACombatCharacter* CombatPawn = Cast<ACombatCharacter>(PC->GetPawn()))
			{
				if (!CombatPawn->IsAlive()) return false;
			}
			OpenSkillScreen();
			return true;
		}
	}
	return false;
}

void USkillProgressionSubsystem::ToggleSkillScreen()
{
	IsSkillScreenOpen() ? CloseSkillScreen() : OpenSkillScreen();
}

void USkillProgressionSubsystem::OpenSkillScreen()
{
	EnsureInitialized();
	APlayerController* PC = GetPlayerController();
	if (!PC || IsSkillScreenOpen()) return;
	if (const ACombatCharacter* CombatPawn = Cast<ACombatCharacter>(PC->GetPawn()))
	{
		if (!CombatPawn->IsAlive()) return;
	}

	if (HasPendingPick())
	{
		OpenPickScreen();  // 还有没选的战纹：K 打开三选一
		return;
	}

	if (ULocalPlayer* LP = GetLocalPlayer())
	{
		if (UItemSystemUISubsystem* InvSub = LP->GetSubsystem<UItemSystemUISubsystem>())
		{
			if (InvSub->IsInventoryOpen())
			{
				InvSub->CloseInventory();
			}
		}
	}

	const USkillSystemSettings* Settings = GetDefault<USkillSystemSettings>();
	TSubclassOf<USkillScreenWidget> ScreenClass = Settings ? Settings->SkillScreenWidgetClass.LoadSynchronous() : nullptr;
	if (!ScreenClass)
	{
		UE_LOG(LogTemp, Error, TEXT("SkillSystemSettings.SkillScreenWidgetClass 未配置或加载失败"));
		return;
	}

	SkillScreen = CreateWidget<USkillScreenWidget>(PC, ScreenClass);
	if (!SkillScreen) return;
	SkillScreen->Setup(this);
	SkillScreen->AddToViewport(Settings ? Settings->ZOrder : 55);

	bPrevShowCursor = PC->bShowMouseCursor;
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(SkillScreen->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	PC->SetIgnoreLookInput(true);
}

void USkillProgressionSubsystem::CloseSkillScreen()
{
	if (!SkillScreen) return;
	SkillScreen->RemoveFromParent();
	SkillScreen = nullptr;

	if (APlayerController* PC = GetPlayerController())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(bPrevShowCursor);
		PC->SetIgnoreLookInput(false);
	}
}

bool USkillProgressionSubsystem::IsPickScreenOpen() const
{
	return PickScreen && PickScreen->IsInViewport();
}

void USkillProgressionSubsystem::OpenPickScreen()
{
	APlayerController* PC = GetPlayerController();
	if (!PC || IsPickScreenOpen() || !HasPendingPick())
	{
		return;
	}
	if (const ACombatCharacter* CombatPawn = Cast<ACombatCharacter>(PC->GetPawn()))
	{
		if (!CombatPawn->IsAlive()) return;
	}
	CloseSkillScreen();
	if (ULocalPlayer* LP = GetLocalPlayer())
	{
		if (UItemSystemUISubsystem* InvSub = LP->GetSubsystem<UItemSystemUISubsystem>())
		{
			if (InvSub->IsInventoryOpen())
			{
				InvSub->CloseInventory();
			}
		}
	}

	UClass* PickClass = LoadClass<USkillPickWidget>(nullptr, TEXT("/Game/UI/Skill/WBP_SkillPick.WBP_SkillPick_C"));
	if (!PickClass) return;
	PickScreen = CreateWidget<USkillPickWidget>(PC, PickClass);
	if (!PickScreen)
	{
		return;
	}
	bPickPauseRequested = false;
	PickScreen->Setup(this);
	const USkillSystemSettings* Settings = GetDefault<USkillSystemSettings>();
	PickScreen->AddToViewport((Settings ? Settings->ZOrder : 55) + 5);

	bPrevShowCursor = PC->bShowMouseCursor;
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(PickScreen->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	PC->SetIgnoreLookInput(true);
	UpdatePickPause();
}

void USkillProgressionSubsystem::ClosePickScreen()
{
	if (!PickScreen)
	{
		return;
	}
	PickScreen->RemoveFromParent();
	PickScreen = nullptr;
	bPickPauseRequested = false;
	if (APlayerController* PC = GetPlayerController())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(bPrevShowCursor);
		PC->SetIgnoreLookInput(false);
	}
	UpdatePickPause();
}

void USkillProgressionSubsystem::HandlePreLoadMap(const FString& MapName)
{
	StopPickDelay();
	ClosePickScreen();
	CloseSkillScreen();
	const USkillSystemSettings* Settings = GetDefault<USkillSystemSettings>();
	const FString TargetMap = FPackageName::GetShortName(UWorld::RemovePIEPrefix(MapName));
	if (Settings && !Settings->CampLevel.IsNull() && TargetMap == Settings->CampLevel.GetAssetName())
	{
		ResetRun();  // 只清局内（战纹），学会的技能、技能点、槽位精通都保留
		OnSkillProgressionChanged.Broadcast();
	}
}
