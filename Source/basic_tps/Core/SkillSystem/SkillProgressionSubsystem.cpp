#include "SkillProgressionSubsystem.h"
#include "basic_tps/Core/Effect/SkillModifier.h"
#include "basic_tps/Core/Effect/BuffLogicBase.h"

#include "SkillSystemConfigDataAsset.h"
#include "SkillSystemSettings.h"
#include "Equipment/EquipmentComponent.h"
#include "UI/SkillScreenWidget.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/CharacterLevel/CharacterLevelSubsystem.h"
#include "basic_tps/Core/Effect/SkillLogicBase.h"
#include "basic_tps/Core/ItemSystem/UI/Subsystem/ItemSystemUISubsystem.h"
#include "basic_tps/Core/TableData/SkillBaseVo.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UObjectGlobals.h"

namespace SkillConsoleCommands
{
	static USkillProgressionSubsystem* ResolveSubsystem(UWorld* InWorld)
	{
		if (!InWorld) return nullptr;
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(InWorld, 0))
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

	static FAutoConsoleCommandWithWorldAndArgs CmdSetWarRune(
		TEXT("Skill.Rune"),
		TEXT("调试覆盖首饰战纹（-1 恢复穿戴值，0 关闭，1 T1，2 T2）。用法: Skill.Rune [战纹ID] [状态，默认1]；不带参数列出全部"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* InWorld)
		{
			USkillProgressionSubsystem* Sub = ResolveSubsystem(InWorld);
			const USkillSystemConfigDataAsset* Config = Sub ? Sub->GetConfig() : nullptr;
			if (!Config)
			{
				NotifyScreenAndLog(TEXT("Skill.Rune 失败：请在 PIE 中使用"), FColor::Red);
				return;
			}
			if (Args.Num() < 1)
			{
				for (const FWarRuneEntry& Rune : Config->GeneralWarRunes)
				{
					NotifyScreenAndLog(FString::Printf(TEXT("[首饰战纹] %s  %s  档位:%d"),
						*Rune.RuneID.ToString(), *Rune.DisplayName.ToString(),
						Sub->JewelryTier(Rune.RuneID)));
				}
				return;
			}
			const int32 State = (Args.Num() > 1 && Args[1].IsNumeric()) ? FCString::Atoi(*Args[1]) : 1;
			const bool bOk = Sub->DebugSetWarRune(FName(*Args[0]), State);
			NotifyScreenAndLog(FString::Printf(TEXT("Skill.Rune %s → %s：%s"),
				*Args[0], State < 0 ? TEXT("恢复穿戴") : (State >= 2 ? TEXT("T2") : (State == 1 ? TEXT("T1") : TEXT("关闭"))),
				bOk ? TEXT("成功") : TEXT("失败（没有这个战纹）")),
				bOk ? FColor(140, 235, 140) : FColor::Red);
		}));

	static void AddSkillPoints(const TArray<FString>& Args, UWorld* InWorld)
	{
		USkillProgressionSubsystem* Sub = ResolveSubsystem(InWorld);
		if (!Sub)
		{
			NotifyScreenAndLog(TEXT("请在进入游戏后使用 Skill.AddPoints"), FColor::Red);
			return;
		}
		int32 Points = 1;
		if (Args.Num() > 1 || (Args.Num() == 1 && !LexTryParseString(Points, *Args[0])))
		{
			NotifyScreenAndLog(TEXT("用法: Skill.AddPoints [整数，默认 1]"), FColor::Red);
			return;
		}
		const int32 Before = Sub->GetAvailableSkillPoints();
		Sub->AddDebugSkillPoints(Points);
		const int32 Available = Sub->GetAvailableSkillPoints();
		NotifyScreenAndLog(FString::Printf(TEXT("技能点 %+d | 当前可用: %d"), Available - Before, Available), FColor(140, 235, 140));
	}

	static FAutoConsoleCommandWithWorldAndArgs CmdAddSkillPoints(
		TEXT("Skill.AddPoints"),
		TEXT("增加调试技能点。用法: Skill.AddPoints [数量=1]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AddSkillPoints));

	static FAutoConsoleCommandWithWorldAndArgs CmdAddSkillPoint(
		TEXT("Skill.AddPoint"),
		TEXT("增加调试技能点。用法: Skill.AddPoint [数量=1]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AddSkillPoints));

	static FAutoConsoleCommandWithWorldAndArgs CmdSetSkillLevel(
		TEXT("Skill.Learn"),
		TEXT("直接设置技能等级（调试用）。用法: Skill.Learn <技能ID> [等级=1]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* InWorld)
		{
			USkillProgressionSubsystem* Sub = ResolveSubsystem(InWorld);
			if (!Sub || Args.Num() < 1 || !Args[0].IsNumeric())
			{
				NotifyScreenAndLog(TEXT("用法: Skill.Learn <技能ID> [等级=1]"), FColor::Red);
				return;
			}
			const int32 SkillID = FCString::Atoi(*Args[0]);
			const int32 TargetLevel = (Args.Num() > 1 && Args[1].IsNumeric()) ? FCString::Atoi(*Args[1]) : 1;
			const bool bOk = Sub->DebugSetSkillLevel(SkillID, TargetLevel);
			NotifyScreenAndLog(FString::Printf(TEXT("Skill.Learn %d → Lv.%d：%s"), SkillID, Sub->GetSkillLevel(SkillID), bOk ? TEXT("成功") : TEXT("失败")),
				bOk ? FColor(140, 235, 140) : FColor::Red);
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdResetSkills(
		TEXT("Skill.Reset"),
		TEXT("重置技能加点、槽位装备与调试覆盖（角色等级请用 Hero.ResetLevel）"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* InWorld)
		{
			USkillProgressionSubsystem* Sub = ResolveSubsystem(InWorld);
			if (!Sub) return;
			Sub->ResetProgression();
			NotifyScreenAndLog(TEXT("技能加点与槽位装备已重置"), FColor::Silver);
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
	Collection.InitializeDependency<UCharacterLevelSubsystem>();

	if (UCharacterLevelSubsystem* LevelSub = GetCharacterLevelSubsystem())
	{
		LevelSub->OnCharacterLevelUp.AddUniqueDynamic(this, &USkillProgressionSubsystem::HandleCharacterLevelUp);
		LevelSub->OnCharacterExpChanged.AddUniqueDynamic(this, &USkillProgressionSubsystem::HandleCharacterExpChanged);
	}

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
	if (UCharacterLevelSubsystem* LevelSub = GetCharacterLevelSubsystem())
	{
		LevelSub->OnCharacterLevelUp.RemoveDynamic(this, &USkillProgressionSubsystem::HandleCharacterLevelUp);
		LevelSub->OnCharacterExpChanged.RemoveDynamic(this, &USkillProgressionSubsystem::HandleCharacterExpChanged);
	}
	if (PreLoadMapHandle.IsValid())
	{
		FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
		PreLoadMapHandle.Reset();
	}
	if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();
	CloseSkillScreen();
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
	if (UWorld* ActorWorld = WorldContextActor->GetWorld())
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(ActorWorld, 0))
		{
			if (ULocalPlayer* LP = PC->GetLocalPlayer())
			{
				return LP->GetSubsystem<USkillProgressionSubsystem>();
			}
		}
	}
	return nullptr;
}

const USkillSystemConfigDataAsset* USkillProgressionSubsystem::GetConfig() const
{
	if (!CachedConfig)
	{
		if (const USkillSystemSettings* Settings = GetDefault<USkillSystemSettings>())
		{
			if (!Settings->SkillConfigAsset.IsNull())
			{
				CachedConfig = Settings->SkillConfigAsset.LoadSynchronous();
			}
		}
		if (!CachedConfig)
		{
			CachedConfig = NewObject<USkillSystemConfigDataAsset>(GetTransientPackage());
			CachedConfig->PopulateDefaults();
		}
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
	ReconcileSlotsWithCurrentLevel(true);
}

void USkillProgressionSubsystem::ResetProgression()
{
	bProgressionInitialized = true;
	bHasUnseenUnlocks = false;
	DebugBonusSkillPoints = 0;
	EquippedSkillSlots.Reset();
	SkillLevels.Reset();
	LearnedSkillRunes.Reset();
	ActiveSkillRunes.Reset();
	DebugWarRunes.Reset();
	ReconcileSlotsWithCurrentLevel(true);
	SyncToCurrentLocalHero();
	OnSkillProgressionChanged.Broadcast();
}

void USkillProgressionSubsystem::RestoreLoadout(const TArray<int32>& SavedSlots, const TMap<int32, int32>& SavedLevels,
	const TArray<FName>& SavedLearnedRunes, const TMap<int32, FName>& SavedActiveRunes)
{
	bProgressionInitialized = true;
	EquippedSkillSlots = SavedSlots;
	SkillLevels = SavedLevels;
	LearnedSkillRunes = TSet<FName>(SavedLearnedRunes);
	ActiveSkillRunes = SavedActiveRunes;
	const int32 MaxLv = GetMaxSkillLevel();
	for (auto It = SkillLevels.CreateIterator(); It; ++It)
	{
		if (It.Value() <= 0 || !GetConfig() || !GetConfig()->FindSkillEntry(It.Key()))
		{
			It.RemoveCurrent();
		}
		else
		{
			It.Value() = FMath::Clamp(It.Value(), 1, MaxLv);
		}
	}
	PruneSkillRunes();
	ReconcileSlotsWithCurrentLevel(true);
	SyncToCurrentLocalHero();
	OnSkillProgressionChanged.Broadcast();
}

void USkillProgressionSubsystem::PruneSkillRunes()
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const int32 ReqLv = GetRuneUnlockSkillLevel();
	auto IsUsable = [this, Config, ReqLv](FName RuneID)
	{
		const FWarRuneEntry* Rune = Config ? Config->FindSkillRune(RuneID) : nullptr;
		return Rune && Rune->IsSkillRune() && GetSkillLevel(Rune->SkillID) >= ReqLv;
	};
	for (auto It = LearnedSkillRunes.CreateIterator(); It; ++It)
	{
		if (!IsUsable(*It)) It.RemoveCurrent();
	}
	for (auto It = ActiveSkillRunes.CreateIterator(); It; ++It)
	{
		const FWarRuneEntry* Rune = Config ? Config->FindSkillRune(It.Value()) : nullptr;
		if (!Rune || Rune->SkillID != It.Key() || !LearnedSkillRunes.Contains(It.Value())) It.RemoveCurrent();
	}
}

void USkillProgressionSubsystem::ReconcileSlotsWithCurrentLevel(bool bAutoFillEmptySlots)
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const int32 NumSlots = Config ? Config->GetSlotCount() : 0;
	EquippedSkillSlots.SetNumZeroed(NumSlots);

	for (int32 SlotIdx = 0; SlotIdx < NumSlots; ++SlotIdx)
	{
		const int32 CurSkill = EquippedSkillSlots[SlotIdx];
		if (CurSkill > 0 && !IsSkillUnlocked(CurSkill))
		{
			EquippedSkillSlots[SlotIdx] = 0;
		}
		if (EquippedSkillSlots[SlotIdx] == 0 && bAutoFillEmptySlots && Config)
		{
			if (const FSkillSlotCatalog* Catalog = Config->FindSlotCatalog(SlotIdx))
			{
				// 优先自动装备开放等级最低的已学技能
				int32 BestSkillID = 0;
				int32 BestUnlockLv = MAX_int32;
				for (const FSkillUnlockEntry& Entry : Catalog->Skills)
				{
					if (Entry.SkillID > 0 && IsSkillUnlocked(Entry.SkillID) && Entry.UnlockLevel < BestUnlockLv)
					{
						BestUnlockLv = Entry.UnlockLevel;
						BestSkillID = Entry.SkillID;
					}
				}
				if (BestSkillID > 0)
				{
					EquippedSkillSlots[SlotIdx] = BestSkillID;
				}
			}
		}
	}
}

void USkillProgressionSubsystem::HandleCharacterLevelUp(int32 OldLevel, int32 NewLevel, int32 GainedHP, int32 GainedConstitution)
{
	EnsureInitialized();
	TArray<FString> NewSkills;
	TArray<FString> NewRunes;
	CollectUnlocksForLevelRange(OldLevel, NewLevel, NewSkills, NewRunes);
	if (NewLevel > OldLevel || !NewSkills.IsEmpty())
	{
		bHasUnseenUnlocks = true;
	}

	const TArray<int32> PrevSlots = EquippedSkillSlots;
	ReconcileSlotsWithCurrentLevel(true);
	SyncToCurrentLocalHero();

	for (int32 SlotIdx = 0; SlotIdx < EquippedSkillSlots.Num(); ++SlotIdx)
	{
		const int32 OldID = PrevSlots.IsValidIndex(SlotIdx) ? PrevSlots[SlotIdx] : 0;
		if (EquippedSkillSlots[SlotIdx] != OldID)
		{
			OnSkillSlotEquippedChanged.Broadcast(SlotIdx, EquippedSkillSlots[SlotIdx]);
		}
	}
	OnSkillProgressionChanged.Broadcast();
}

void USkillProgressionSubsystem::HandleCharacterExpChanged()
{
	EnsureInitialized();
	const TArray<int32> PrevSlots = EquippedSkillSlots;
	ReconcileSlotsWithCurrentLevel(true);
	SyncToCurrentLocalHero();
	for (int32 SlotIdx = 0; SlotIdx < EquippedSkillSlots.Num(); ++SlotIdx)
	{
		const int32 OldID = PrevSlots.IsValidIndex(SlotIdx) ? PrevSlots[SlotIdx] : 0;
		if (EquippedSkillSlots[SlotIdx] != OldID)
		{
			OnSkillSlotEquippedChanged.Broadcast(SlotIdx, EquippedSkillSlots[SlotIdx]);
		}
	}
	OnSkillProgressionChanged.Broadcast();
}

int32 USkillProgressionSubsystem::GetCharacterLevel() const
{
	const UCharacterLevelSubsystem* LevelSub = GetCharacterLevelSubsystem();
	return LevelSub ? LevelSub->GetCurrentLevel() : 1;
}

int32 USkillProgressionSubsystem::GetMaxSkillLevel() const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	return Config ? FMath::Max(1, Config->MaxSkillLevel) : 10;
}

int32 USkillProgressionSubsystem::GetSkillLevel(int32 SkillID) const
{
	if (const int32* Lv = SkillLevels.Find(SkillID))
	{
		return FMath::Max(0, *Lv);
	}
	return 0;
}

bool USkillProgressionSubsystem::IsSkillUnlocked(int32 SkillID) const
{
	return GetSkillLevel(SkillID) > 0;
}

int32 USkillProgressionSubsystem::GetSkillUnlockLevel(int32 SkillID) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const FSkillUnlockEntry* Entry = Config ? Config->FindSkillEntry(SkillID) : nullptr;
	return Entry ? FMath::Max(1, Entry->UnlockLevel) : 1;
}

int32 USkillProgressionSubsystem::GetTotalSkillPoints() const
{
	return FMath::Max(0, GetCharacterLevel() - 1) + DebugBonusSkillPoints;
}

int32 USkillProgressionSubsystem::GetSpentSkillPoints() const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config) return 0;
	int32 Spent = 0;
	for (const TPair<int32, int32>& Pair : SkillLevels)
	{
		if (Pair.Value <= 0) continue;
		const FSkillUnlockEntry* Entry = Config->FindSkillEntry(Pair.Key);
		if (!Entry) continue;
		Spent += Pair.Value;
	}
	for (const FName RuneID : LearnedSkillRunes)
	{
		if (Config->FindSkillRune(RuneID)) ++Spent;
	}
	return Spent;
}

int32 USkillProgressionSubsystem::GetAvailableSkillPoints() const
{
	return FMath::Max(0, GetTotalSkillPoints() - GetSpentSkillPoints());
}

bool USkillProgressionSubsystem::CanLearnOrUpgradeSkill(int32 SkillID) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const FSkillUnlockEntry* Entry = Config ? Config->FindSkillEntry(SkillID) : nullptr;
	if (!Entry || GetAvailableSkillPoints() <= 0)
	{
		return false;
	}
	const int32 CurLv = GetSkillLevel(SkillID);
	if (CurLv >= GetMaxSkillLevel())
	{
		return false;
	}
	if (CurLv <= 0 && GetCharacterLevel() < FMath::Max(1, Entry->UnlockLevel))
	{
		return false;
	}
	return true;
}

bool USkillProgressionSubsystem::LearnOrUpgradeSkill(int32 SkillID)
{
	EnsureInitialized();
	const USkillSystemConfigDataAsset* Config = GetConfig();
	int32 OwningSlot = INDEX_NONE;
	const FSkillUnlockEntry* Entry = Config ? Config->FindSkillEntry(SkillID, &OwningSlot) : nullptr;
	if (!Entry || !CanLearnOrUpgradeSkill(SkillID))
	{
		return false;
	}

	const int32 OldLv = GetSkillLevel(SkillID);
	const int32 NewLv = OldLv + 1;
	SkillLevels.Add(SkillID, NewLv);

	bool bAutoEquipped = false;
	if (OldLv == 0 && OwningSlot != INDEX_NONE)
	{
		if (EquippedSkillSlots.Num() <= OwningSlot)
		{
			EquippedSkillSlots.SetNumZeroed(OwningSlot + 1);
		}
		if (EquippedSkillSlots[OwningSlot] <= 0)
		{
			EquippedSkillSlots[OwningSlot] = SkillID;
			bAutoEquipped = true;
		}
	}

	SyncToCurrentLocalHero();
	if (bAutoEquipped)
	{
		OnSkillSlotEquippedChanged.Broadcast(OwningSlot, SkillID);
	}
	OnSkillProgressionChanged.Broadcast();
	return true;
}

void USkillProgressionSubsystem::AddDebugSkillPoints(int32 Points)
{
	EnsureInitialized();
	// 技能等级会存档，调试点不会。再次加点时先补齐已学技能的缺口。
	const int32 Total = GetTotalSkillPoints();
	const int32 Deficit = Points > 0 ? FMath::Max(0, GetSpentSkillPoints() - Total) : 0;
	const int64 Delta = static_cast<int64>(Points) + Deficit;
	DebugBonusSkillPoints += static_cast<int32>(FMath::Clamp<int64>(Delta, -DebugBonusSkillPoints, MAX_int32 - Total));
	OnSkillProgressionChanged.Broadcast();
}

bool USkillProgressionSubsystem::DebugSetSkillLevel(int32 SkillID, int32 TargetLevel)
{
	EnsureInitialized();
	const USkillSystemConfigDataAsset* Config = GetConfig();
	int32 OwningSlot = INDEX_NONE;
	if (!Config || !Config->FindSkillEntry(SkillID, &OwningSlot))
	{
		return false;
	}
	const int32 Clamped = FMath::Clamp(TargetLevel, 0, GetMaxSkillLevel());
	if (Clamped <= 0)
	{
		SkillLevels.Remove(SkillID);
	}
	else
	{
		SkillLevels.Add(SkillID, Clamped);
		if (OwningSlot != INDEX_NONE && GetEquippedSkill(OwningSlot) <= 0)
		{
			if (EquippedSkillSlots.Num() <= OwningSlot) EquippedSkillSlots.SetNumZeroed(OwningSlot + 1);
			EquippedSkillSlots[OwningSlot] = SkillID;
			OnSkillSlotEquippedChanged.Broadcast(OwningSlot, SkillID);
		}
	}
	PruneSkillRunes();
	ReconcileSlotsWithCurrentLevel(true);
	SyncToCurrentLocalHero();
	OnSkillProgressionChanged.Broadcast();
	return true;
}

int32 USkillProgressionSubsystem::GetRuneUnlockSkillLevel() const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	return Config ? FMath::Max(1, Config->RuneUnlockSkillLevel) : 5;
}

bool USkillProgressionSubsystem::IsSkillRuneLearned(FName RuneID) const
{
	return !RuneID.IsNone() && LearnedSkillRunes.Contains(RuneID);
}

bool USkillProgressionSubsystem::CanLearnSkillRune(FName RuneID) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const FWarRuneEntry* Rune = (Config && !RuneID.IsNone()) ? Config->FindSkillRune(RuneID) : nullptr;
	return Rune && Rune->IsSkillRune()
		&& !IsSkillRuneLearned(RuneID)
		&& GetSkillLevel(Rune->SkillID) >= GetRuneUnlockSkillLevel()
		&& GetAvailableSkillPoints() > 0;
}

bool USkillProgressionSubsystem::LearnSkillRune(FName RuneID)
{
	EnsureInitialized();
	if (!CanLearnSkillRune(RuneID))
	{
		return false;
	}
	LearnedSkillRunes.Add(RuneID);
	ActiveSkillRunes.Add(GetConfig()->FindSkillRune(RuneID)->SkillID, RuneID);
	OnSkillProgressionChanged.Broadcast();
	return true;
}

bool USkillProgressionSubsystem::ActivateSkillRune(FName RuneID)
{
	EnsureInitialized();
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const FWarRuneEntry* Rune = (Config && IsSkillRuneLearned(RuneID)) ? Config->FindSkillRune(RuneID) : nullptr;
	if (!Rune || !Rune->IsSkillRune())
	{
		return false;
	}
	if (GetActiveSkillRune(Rune->SkillID) != RuneID)
	{
		ActiveSkillRunes.Add(Rune->SkillID, RuneID);
		OnSkillProgressionChanged.Broadcast();
	}
	return true;
}

FName USkillProgressionSubsystem::GetActiveSkillRune(int32 SkillID) const
{
	const FName* Found = ActiveSkillRunes.Find(SkillID);
	return (Found && IsSkillRuneLearned(*Found)) ? *Found : NAME_None;
}

void USkillProgressionSubsystem::CollectUnlocksForLevelRange(int32 OldLevel, int32 NewLevel, TArray<FString>& OutSkillNames, TArray<FString>& OutRuneNames) const
{
	OutSkillNames.Reset();
	OutRuneNames.Reset();
	if (NewLevel <= OldLevel)
	{
		return;
	}
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config)
	{
		return;
	}

	for (const FSkillSlotCatalog& Catalog : Config->SlotCatalogs)
	{
		for (const FSkillUnlockEntry& Entry : Catalog.Skills)
		{
			const int32 Req = FMath::Max(1, Entry.UnlockLevel);
			if (Req > OldLevel && Req <= NewLevel)
			{
				OutSkillNames.Add(ResolveSkillName(Entry.SkillID, Entry.DisplayNameOverride));
			}
		}
	}
}

void USkillProgressionSubsystem::MarkUnlocksSeen()
{
	if (bHasUnseenUnlocks)
	{
		bHasUnseenUnlocks = false;
		OnSkillProgressionChanged.Broadcast();
	}
}

FString USkillProgressionSubsystem::GetActiveSkillRuneDisplayName(int32 SkillID) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const FName RuneID = GetActiveSkillRune(SkillID);
	const FWarRuneEntry* Rune = (Config && !RuneID.IsNone()) ? Config->FindSkillRune(RuneID) : nullptr;
	if (!Rune)
	{
		return FString();
	}
	return Rune->DisplayName.IsEmpty() ? Rune->RuneID.ToString() : Rune->DisplayName.ToString();
}

FString USkillProgressionSubsystem::GetEquippedSlotRuneDisplayName(int32 SlotIndex) const
{
	const int32 SkillID = GetEquippedSkill(SlotIndex);
	return SkillID > 0 ? GetActiveSkillRuneDisplayName(SkillID) : FString();
}

bool USkillProgressionSubsystem::HasJewelryWarRune(FName RuneID) const
{
	return JewelryTier(RuneID) > 0;
}

int32 USkillProgressionSubsystem::JewelryTier(FName RuneID) const
{
	const auto* Config = GetConfig();
	if (RuneID.IsNone() || !Config || !Config->FindGeneralWarRune(RuneID)) return 0;
	if (const int32* Forced = DebugWarRunes.Find(RuneID)) return *Forced;
	const APlayerController* PC = GetPlayerController();
	const UEquipmentComponent* Gear = PC ? PC->FindComponentByClass<UEquipmentComponent>() : nullptr;
	if (!Gear) return 0;
	int32 Tier = 0;
	for (const EEquipSlot JewelrySlot : JewelrySlots)
	{
		const auto& Equipped = Gear->GetAllSlots();
		const int32 Index = static_cast<int32>(JewelrySlot);
		if (!Equipped.IsValidIndex(Index)) continue;
		const auto& Item = Equipped[Index];
		if (!Item.IsValid() || Item.Quality < 1 || Item.PassiveIDs.IsEmpty() || Item.PassiveIDs[0] != RuneID) continue;
		if (Item.Quality >= static_cast<int32>(EItemQuality::Unique)) return 2;
		Tier = 1;
	}
	return Tier;
}

float USkillProgressionSubsystem::EquippedBonus(FName Key) const
{
	float Total = 0.f;
	if (const auto* Config = GetConfig())
	{
		for (const auto& Rune : Config->GeneralWarRunes)
		{
			if (!Rune.BonusLv1.Contains(Key) && !Rune.BonusLv2.Contains(Key)) continue;
			const int32 Tier = JewelryTier(Rune.RuneID);
			if (Tier) Total += Rune.GetBonus(Tier).FindRef(Key);
		}
	}
	return Total;
}

void USkillProgressionSubsystem::CollectActiveRunes(int32 SkillID, int32 SlotIndex, TArray<TPair<const FWarRuneEntry*, int32>>& OutRunes, const USkillLogicBase* Logic) const
{
	OutRunes.Reset();
	const auto* Config = GetConfig();
	if (!Config) return;
	const bool bPassive = Logic && Logic->bEquipmentCast;
	const bool bSkipSkillRunes = Logic && Logic->bIgnoreSkillRunes;
	ESkillMechanic ActiveRuneTag = ESkillMechanic::None;
	if (!bPassive && !bSkipSkillRunes && SkillID > 0)
	{
		const FName ActiveRuneID = GetActiveSkillRune(SkillID);
		const FWarRuneEntry* ActiveRune = ActiveRuneID.IsNone() ? nullptr : Config->FindSkillRune(ActiveRuneID);
		if (ActiveRune && ActiveRune->SkillID == SkillID && GetSkillLevel(SkillID) >= GetRuneUnlockSkillLevel())
		{
			OutRunes.Emplace(ActiveRune, 1);
			ActiveRuneTag = ActiveRune->RequiredTag;
		}
		if (!Logic)
		{
			if (const auto* Tables = UTableDataManagerSubsystem::Get())
			{
				const auto* Rows = Tables->SkillBaseMap.Find(SkillID);
				if (Rows && !Rows->IsEmpty()) Logic = USkillComponent::LoadSkillLogicCDO((*Rows)[0]);
			}
		}
	}
	for (const auto& Rune : Config->GeneralWarRunes)
	{
		if (Rune.bPassiveOnly && !bPassive) continue;
		if (Rune.SlotIndex >= 0 && Rune.SlotIndex != SlotIndex) continue;
		const bool bHasTag = (Logic && Logic->SkillTags.Contains(Rune.RequiredTag))
			|| (ActiveRuneTag != ESkillMechanic::None && ActiveRuneTag == Rune.RequiredTag);
		if (Rune.RequiredTag != ESkillMechanic::None && !bHasTag) continue;
		const int32 Tier = JewelryTier(Rune.RuneID);
		if (Tier) OutRunes.Emplace(&Rune, Tier);
	}
}

void USkillProgressionSubsystem::ApplyCastBuffs(AHeroCharacter* Hero, const USkillLogicBase* Logic) const
{
	const auto* Config = GetConfig();
	if (!Config || !Hero || !Hero->BuffComp) return;
	for (const auto& Rune : Config->GeneralWarRunes)
	{
		if (!Rune.CastBuff || Rune.bPassiveOnly) continue;
		if (Logic ? !Logic->SkillTags.Contains(Rune.RequiredTag) : Rune.RequiredTag != ESkillMechanic::Movement) continue;
		const int32 Tier = JewelryTier(Rune.RuneID);
		if (!Tier) continue;
		const auto& Values = Rune.GetBonus(Tier);
		const float Duration = Values.FindRef(TEXT("CastBuffDuration"));
		if (Duration <= 0.f) continue;
		auto* Buff = NewObject<UBuffLogicBase>(Hero, Rune.CastBuff);
		Buff->InitBaseData(Hero, Hero, Duration, FMath::RoundToInt(Values.FindRef(TEXT("CastBuffValue"))));
		Hero->BuffComp->AddBuff(Buff);
	}
}

void USkillProgressionSubsystem::ApplyCastRunes(USkillLogicBase& Logic, int32 SkillID) const
{
	if (SkillID > 0 && !Logic.bEquipmentCast)
	{
		Logic.ApplySkillLevel(GetSkillLevel(SkillID));
	}
	int32 SlotIndex = INDEX_NONE;
	if (SkillID > 0 && GetConfig()) GetConfig()->FindSkillEntry(SkillID, &SlotIndex);
	TArray<TPair<const FWarRuneEntry*, int32>> Active;
	CollectActiveRunes(SkillID, SlotIndex, Active, &Logic);
	for (const auto& Pair : Active)
	{
		const auto& Values = Pair.Key->GetBonus(Pair.Value);
		if (Pair.Key->IsSkillRune() || (Pair.Key->ModifierClass && !Values.Contains(TEXT("CastBuffDuration"))))
		{
			Logic.ApplyVariableBonus(Values, Pair.Key->ModifierClass);
		}
		if (Pair.Key->IsGeneralWarRune())
		{
			for (const auto& Value : Values) Logic.CastBonuses.FindOrAdd(Value.Key) += Value.Value;
		}
	}
	Logic.ApplyCastParameters();
}

TArray<FSkillRuneViewState> USkillProgressionSubsystem::BuildSkillRuneStates(int32 SkillID) const
{
	TArray<FSkillRuneViewState> Result;
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config || SkillID <= 0)
	{
		return Result;
	}

	const int32 ReqLv = GetRuneUnlockSkillLevel();
	const bool bMeetsLv = GetSkillLevel(SkillID) >= ReqLv;
	const FName ActiveRuneID = GetActiveSkillRune(SkillID);
	TArray<const FWarRuneEntry*> SkillRunes;
	Config->GetSkillRunesForSkill(SkillID, SkillRunes);

	// 卡片至少有 2 个符文位，不足时填充占位
	const int32 NumEntries = FMath::Max(2, SkillRunes.Num());
	for (int32 RuneIdx = 0; RuneIdx < NumEntries; ++RuneIdx)
	{
		const FWarRuneEntry* Rune = SkillRunes.IsValidIndex(RuneIdx) ? SkillRunes[RuneIdx] : nullptr;
		FSkillRuneViewState Opt;
		Opt.UnlockLevel = ReqLv;
		Opt.bMeetsSkillLevel = bMeetsLv;
		if (Rune)
		{
			Opt.RuneID = Rune->RuneID;
			Opt.DisplayName = Rune->DisplayName.IsEmpty() ? FText::FromName(Rune->RuneID) : Rune->DisplayName;
			Opt.Description = Rune->DescLv1;
			Opt.bIsLearned = IsSkillRuneLearned(Rune->RuneID);
			Opt.bIsActive = Opt.bIsLearned && Rune->RuneID == ActiveRuneID;
			Opt.bCanLearn = CanLearnSkillRune(Rune->RuneID);
			Opt.bIsPlaceholder = false;
			const FString IconPath = FString::Printf(TEXT("/Game/UI/Skill/Art/T_Skill_Rune_%s.T_Skill_Rune_%s"),
				*Rune->RuneID.ToString(), *Rune->RuneID.ToString());
			Opt.Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(IconPath));
		}
		else
		{
			Opt.bIsPlaceholder = true;
		}
		Result.Add(MoveTemp(Opt));
	}
	return Result;
}

FString USkillProgressionSubsystem::DescribeActiveGeneralWarRunes(int32 SkillID) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	int32 SlotIndex = INDEX_NONE;
	if (!Config || !Config->FindSkillEntry(SkillID, &SlotIndex))
	{
		return FString();
	}
	TArray<FString> Names;
	TArray<TPair<const FWarRuneEntry*, int32>> Active;
	CollectActiveRunes(SkillID, SlotIndex, Active);
	for (const auto& Pair : Active)
	{
		if (Pair.Key->IsGeneralWarRune()) Names.Add(FString::Printf(TEXT("%s T%d"), *Pair.Key->DisplayName.ToString(), Pair.Value));
	}
	return FString::Join(Names, TEXT("、"));
}

FString USkillProgressionSubsystem::DescribeAllEquippedJewelryWarRunes() const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config)
	{
		return FString();
	}
	TArray<FString> Parts;
	for (const auto& Rune : Config->GeneralWarRunes)
	{
		if (const int32 Tier = JewelryTier(Rune.RuneID))
		{
			Parts.Add(FString::Printf(TEXT("◆%s T%d %s%s"), *Rune.DisplayName.ToString(), Tier,
				*SkillTagLabel(Rune.RequiredTag), *(Tier == 2 ? Rune.DescLv2 : Rune.DescLv1).ToString()));
		}
	}
	return FString::Join(Parts, TEXT("      "));
}

bool USkillProgressionSubsystem::DebugSetWarRune(FName RuneID, int32 State)
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config || !Config->FindGeneralWarRune(RuneID))
	{
		return false;
	}
	if (State < 0)
	{
		DebugWarRunes.Remove(RuneID);
	}
	else
	{
		DebugWarRunes.Add(RuneID, FMath::Clamp(State, 0, 2));
	}
	OnSkillProgressionChanged.Broadcast();
	return true;
}

int32 USkillProgressionSubsystem::GetSlotCount() const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	return Config ? Config->GetSlotCount() : EquippedSkillSlots.Num();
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

	const int32 PrevSkillID = EquippedSkillSlots[SlotIndex];
	if (PrevSkillID == SkillID)
	{
		return true;
	}

	EquippedSkillSlots[SlotIndex] = SkillID;
	SyncToCurrentLocalHero();

	// 11 号文档 §2.1：战斗中切换不同技能后，新技能先进入一次自身冷却，防止切技能刷 CD（营地自由试招不罚冷却）
	if (PrevSkillID > 0 && !IsInCampLevel())
	{
		if (AHeroCharacter* Hero = GetCurrentLocalHero(); IsValid(Hero) && IsValid(Hero->SkillComp))
		{
			Hero->SkillComp->StartSkillCooldown(SkillID);
		}
	}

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

TSoftObjectPtr<UTexture2D> USkillProgressionSubsystem::GetEquippedSkillIcon(int32 SlotIndex) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config)
	{
		return TSoftObjectPtr<UTexture2D>();
	}
	const int32 SkillID = GetEquippedSkill(SlotIndex);
	if (SkillID > 0)
	{
		if (const FSkillUnlockEntry* Entry = Config->FindSkillEntry(SkillID))
		{
			return Entry->Icon;
		}
	}
	if (const FSkillSlotCatalog* Catalog = Config->FindSlotCatalog(SlotIndex))
	{
		const FSkillUnlockEntry* Earliest = nullptr;
		for (const FSkillUnlockEntry& Entry : Catalog->Skills)
		{
			if (!Earliest || Entry.UnlockLevel < Earliest->UnlockLevel)
			{
				Earliest = &Entry;
			}
		}
		if (Earliest)
		{
			return Earliest->Icon;
		}
	}
	return TSoftObjectPtr<UTexture2D>();
}

int32 USkillProgressionSubsystem::GetSlotEarliestUnlockLevel(int32 SlotIndex) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const FSkillSlotCatalog* Catalog = Config ? Config->FindSlotCatalog(SlotIndex) : nullptr;
	if (!Catalog || Catalog->Skills.IsEmpty())
	{
		return 1;
	}
	int32 Best = MAX_int32;
	for (const FSkillUnlockEntry& Entry : Catalog->Skills)
	{
		Best = FMath::Min(Best, FMath::Max(1, Entry.UnlockLevel));
	}
	return Best == MAX_int32 ? 1 : Best;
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
	const FSkillSlotCatalog* Catalog = Config ? Config->FindSlotCatalog(SlotIndex) : nullptr;
	if (!Catalog)
	{
		return;
	}
	OutTotalCount = Catalog->Skills.Num();
	for (const FSkillUnlockEntry& Entry : Catalog->Skills)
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
	const FSkillSlotCatalog* Catalog = Config ? Config->FindSlotCatalog(SlotIndex) : nullptr;
	if (!Catalog)
	{
		return Result;
	}

	for (const FSkillUnlockEntry& Entry : Catalog->Skills)
	{
		FSkillNodeViewState State;
		if (BuildSkillViewState(Entry.SkillID, State))
		{
			Result.Add(MoveTemp(State));
		}
	}

	Result.Sort([](const FSkillNodeViewState& A, const FSkillNodeViewState& B)
	{
		if (A.UnlockLevel != B.UnlockLevel) return A.UnlockLevel < B.UnlockLevel;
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
	OutState.UnlockLevel = FMath::Max(1, Entry->UnlockLevel);
	OutState.Description = FText::FromString(ResolveSkillDescription(Entry->SkillID, Entry->DescriptionOverride));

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
		OutState.CooldownSeconds = FMath::Max(0.0f, Vo->CD * 0.001f);
		OutState.StaminaCost = FMath::Max(0, Vo->Spell);
	}

	const AHeroCharacter* Hero = GetCurrentLocalHero();
	if (Hero)
	{
		OutState.RageCost = Hero->GetSkillRageCostByID(Entry->SkillID);
		const USkillLogicBase* Logic = (Hero->SkillComp && Vo) ? Hero->SkillComp->FindSkillLogicTemplate(Vo, 1) : nullptr;
		OutState.bMissingRequiredShield = IsValid(Logic) && Logic->bRequireShield && !USkillLogicBase::HasEquippedShield(Hero);
	}

	OutState.Level = GetSkillLevel(Entry->SkillID);
	OutState.MaxLevel = GetMaxSkillLevel();
	OutState.bMeetsUnlockLevel = (GetCharacterLevel() >= OutState.UnlockLevel);
	OutState.bIsUnlocked = OutState.Level > 0;
	OutState.bCanUpgrade = CanLearnOrUpgradeSkill(Entry->SkillID);
	OutState.bIsEquipped = OutState.bIsUnlocked && (GetEquippedSkill(SlotIndex) == Entry->SkillID);
	OutState.Runes = BuildSkillRuneStates(Entry->SkillID);
	if (const auto* Template = USkillComponent::LoadSkillLogicCDO(Vo))
	{
		OutState.LevelBonusSummary = FormatLevelBonusSummary(Template);
		TArray<ESkillMechanic> EffectiveTags = Template->SkillTags;
		const FName ActiveRuneID = GetActiveSkillRune(Entry->SkillID);
		const FWarRuneEntry* ActiveRune = ActiveRuneID.IsNone() ? nullptr : Config->FindSkillRune(ActiveRuneID);
		if (ActiveRune && ActiveRune->RequiredTag != ESkillMechanic::None && !EffectiveTags.Contains(ActiveRune->RequiredTag))
		{
			EffectiveTags.Add(ActiveRune->RequiredTag);
		}
		for (ESkillMechanic Tag : EffectiveTags)
		{
			OutState.TagLabels += SkillTagLabel(Tag);
			for (const auto& Rune : Config->GeneralWarRunes)
			{
				if (Rune.RequiredTag == Tag && HasJewelryWarRune(Rune.RuneID)) OutState.bTagEnhanced = true;
			}
		}
	}
	return true;
}

FString USkillProgressionSubsystem::FormatLevelBonusSummary(const USkillLogicBase* Logic) const
{
	if (!Logic || Logic->LevelBonus.IsEmpty())
	{
		return FString();
	}
	TArray<FString> Parts;
	for (const TPair<FName, float>& Pair : Logic->LevelBonus)
	{
		const FString Key = Pair.Key.ToString();
		if (Key == TEXT("DamagePercent"))
		{
			Parts.Add(FString::Printf(TEXT("伤害 +%g%%"), Pair.Value));
		}
		else if (Key == TEXT("BaseHarm"))
		{
			Parts.Add(FString::Printf(TEXT("固定伤害 +%g"), Pair.Value));
		}
		else if (Key == TEXT("BaseShieldAmount"))
		{
			Parts.Add(FString::Printf(TEXT("护盾 +%g"), Pair.Value));
		}
		else if (Key == TEXT("BannerDuration"))
		{
			Parts.Add(FString::Printf(TEXT("持续时间 +%g 秒"), Pair.Value));
		}
		else
		{
			Parts.Add(FString::Printf(TEXT("%s +%g"), *Key, Pair.Value));
		}
	}
	return FString::Printf(TEXT("每级提升    %s"), *FString::Join(Parts, TEXT("、")));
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
	if (!OverrideDesc.IsEmpty()) return OverrideDesc.ToString();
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
		Desc = TEXT("达到学习等级后可消耗技能点学习。");
	}

	if (const USkillLogicBase* Logic = USkillComponent::LoadSkillLogicCDO(LevelVo))
	{
		const int32 Pen = FMath::Clamp(Logic->ArmorPenetrationPercent, 0, 100);
		if (Pen > 0 && !Desc.Contains(TEXT("破甲")))
		{
			Desc += FString::Printf(TEXT("破甲 %d%%：对方护甲只剩 %d%% 效果（和武器破甲叠乘）。"), Pen, 100 - Pen);
		}
		if (Logic->bBreakGuard && !Desc.Contains(TEXT("破盾")))
		{
			Desc += TEXT("破盾：击破举盾格挡。");
		}
	}
	return Desc;
}

UCharacterLevelSubsystem* USkillProgressionSubsystem::GetCharacterLevelSubsystem() const
{
	const ULocalPlayer* LP = GetLocalPlayer();
	return LP ? LP->GetSubsystem<UCharacterLevelSubsystem>() : nullptr;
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

bool USkillProgressionSubsystem::IsInCampLevel() const
{
	const APlayerController* PC = GetPlayerController();
	const UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::GetFromWorld(PC);
	return Tables && PC && Tables->IsCampWorld(PC);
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

	MarkUnlocksSeen();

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

void USkillProgressionSubsystem::HandlePreLoadMap(const FString& MapName)
{
	CloseSkillScreen();
	DebugWarRunes.Reset();
}
