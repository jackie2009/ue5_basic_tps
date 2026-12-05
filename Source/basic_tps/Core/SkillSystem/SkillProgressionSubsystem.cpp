#include "SkillProgressionSubsystem.h"

#include "SkillSystemConfigDataAsset.h"
#include "SkillSystemSettings.h"
#include "UI/SkillScreenWidget.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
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
		TEXT("直接增加可用技能点数。用法: Skill.AddPoints [数量，默认5]"),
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

	static FAutoConsoleCommandWithWorldAndArgs CmdResetSkills(
		TEXT("Skill.Reset"),
		TEXT("重置技能经验、技能点与已学技能（回到全部未学习初始状态）"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			USkillProgressionSubsystem* Sub = ResolveSubsystem(World);
			if (!Sub) return;
			Sub->ResetProgression();
			NotifyScreenAndLog(TEXT("技能系统已重置：所有技能恢复为未学习，总经验、区域进度与技能点归零"), FColor::Silver);
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdSetRegion(
		TEXT("Skill.SetRegion"),
		TEXT("设置当前已通关的最高区域编号（0~3）。用法: Skill.SetRegion [区域号]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			USkillProgressionSubsystem* Sub = ResolveSubsystem(World);
			if (!Sub)
			{
				NotifyScreenAndLog(TEXT("Skill.SetRegion 失败：未找到本地玩家技能子系统（请在 PIE 中使用）"), FColor::Red);
				return;
			}
			const int32 Region = (Args.Num() > 0 && Args[0].IsNumeric()) ? FCString::Atoi(*Args[0]) : 0;
			Sub->SetHighestClearedRegion(Region);
			NotifyScreenAndLog(FString::Printf(TEXT("已设置最高通关区域为：%d"), Sub->GetHighestClearedRegion()), FColor(140, 215, 255));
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
	FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
	if (SkillScreen)
	{
		SkillScreen->RemoveFromParent();
		SkillScreen = nullptr;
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
	UnlockedSkillIDs.Reset();
	EquippedSkillSlots.Reset();

	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config)
	{
		return;
	}

	const int32 NumSlots = Config->GetSlotCount();
	EquippedSkillSlots.SetNumZeroed(NumSlots);

	for (int32 SlotIdx = 0; SlotIdx < NumSlots; ++SlotIdx)
	{
		const FSkillSlotCatalog& Slot = Config->SlotCatalogs[SlotIdx];
		for (const FSkillUnlockEntry& Entry : Slot.Skills)
		{
			if (Entry.SkillID > 0 && Entry.bUnlockedByDefault)
			{
				UnlockedSkillIDs.Add(Entry.SkillID);
				if (EquippedSkillSlots[SlotIdx] == 0)
				{
					EquippedSkillSlots[SlotIdx] = Entry.SkillID;
				}
			}
		}
	}
}

void USkillProgressionSubsystem::ResetProgression()
{
	TotalSkillExp = 0;
	ExpConsumedForEarnedPoints = 0;
	EarnedSkillPoints = 0;
	BonusSkillPoints = 0;
	SpentSkillPoints = 0;
	HighestClearedRegion = 0;
	bProgressionInitialized = true;
	ApplyDefaultUnlocks();
	SyncToCurrentLocalHero();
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

	OnSkillProgressionChanged.Broadcast();
	if (GainedPoints > 0)
	{
		OnSkillPointsEarned.Broadcast(GainedPoints, GetAvailableSkillPoints());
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

int32 USkillProgressionSubsystem::GetAvailableSkillPoints() const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	const int32 Starting = Config ? FMath::Max(0, Config->StartingSkillPoints) : 0;
	return FMath::Max(0, Starting + EarnedSkillPoints + BonusSkillPoints - SpentSkillPoints);
}

void USkillProgressionSubsystem::SetHighestClearedRegion(int32 NewRegion)
{
	EnsureInitialized();
	const int32 Clamped = FMath::Max(0, NewRegion);
	if (HighestClearedRegion != Clamped)
	{
		HighestClearedRegion = Clamped;
		OnSkillProgressionChanged.Broadcast();
	}
}

void USkillProgressionSubsystem::MarkRegionCleared(int32 RegionIndex)
{
	if (RegionIndex > HighestClearedRegion)
	{
		SetHighestClearedRegion(RegionIndex);
	}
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
	return SkillID > 0 && UnlockedSkillIDs.Contains(SkillID);
}

bool USkillProgressionSubsystem::CanLearnSkill(int32 SkillID, FText& OutFailureReason) const
{
	const USkillSystemConfigDataAsset* Config = GetConfig();
	if (!Config)
	{
		OutFailureReason = FText::FromString(TEXT("技能配置表未加载"));
		return false;
	}

	const FSkillUnlockEntry* Entry = Config->FindSkillEntry(SkillID);
	if (!Entry)
	{
		OutFailureReason = FText::FromString(TEXT("未在技能配置表中找到该技能"));
		return false;
	}

	if (IsSkillUnlocked(SkillID))
	{
		OutFailureReason = FText::FromString(TEXT("已学习"));
		return false;
	}

	if (Entry->RequiredClearedRegion > 0 && HighestClearedRegion < Entry->RequiredClearedRegion)
	{
		OutFailureReason = FText::FromString(FString::Printf(TEXT("需先通关区域 %d"), Entry->RequiredClearedRegion));
		return false;
	}

	if (Entry->PrerequisiteSkillID > 0 && !IsSkillUnlocked(Entry->PrerequisiteSkillID))
	{
		FString PreName = ResolveSkillName(Entry->PrerequisiteSkillID, FText::GetEmpty());
		if (const FSkillUnlockEntry* PreEntry = Config->FindSkillEntry(Entry->PrerequisiteSkillID))
		{
			PreName = ResolveSkillName(PreEntry->SkillID, PreEntry->DisplayNameOverride);
		}
		OutFailureReason = FText::FromString(FString::Printf(TEXT("需先学习：%s"), *PreName));
		return false;
	}

	const int32 Cost = FMath::Max(0, Entry->PointCost);
	if (GetAvailableSkillPoints() < Cost)
	{
		OutFailureReason = FText::FromString(FString::Printf(TEXT("需要 %d 点技能点（当前 %d）"), Cost, GetAvailableSkillPoints()));
		return false;
	}

	OutFailureReason = FText::GetEmpty();
	return true;
}

bool USkillProgressionSubsystem::LearnSkill(int32 SkillID)
{
	EnsureInitialized();
	FText Reason;
	if (!CanLearnSkill(SkillID, Reason))
	{
		return false;
	}

	const USkillSystemConfigDataAsset* Config = GetConfig();
	int32 SlotIndex = INDEX_NONE;
	const FSkillUnlockEntry* Entry = Config ? Config->FindSkillEntry(SkillID, &SlotIndex) : nullptr;
	if (!Entry || SlotIndex == INDEX_NONE)
	{
		return false;
	}

	SpentSkillPoints += FMath::Max(0, Entry->PointCost);
	UnlockedSkillIDs.Add(SkillID);

	if (EquippedSkillSlots.Num() <= SlotIndex)
	{
		EquippedSkillSlots.SetNumZeroed(SlotIndex + 1);
	}

	bool bAutoEquipped = false;
	if (EquippedSkillSlots[SlotIndex] == 0)
	{
		EquippedSkillSlots[SlotIndex] = SkillID;
		bAutoEquipped = true;
	}

	SyncToCurrentLocalHero();
	if (bAutoEquipped)
	{
		OnSkillSlotEquippedChanged.Broadcast(SlotIndex, SkillID);
	}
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
		if (A.PointCost != B.PointCost) return A.PointCost < B.PointCost;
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
	OutState.Description = FText::FromString(ResolveSkillDescription(Entry->SkillID, Entry->DescriptionOverride));
	OutState.Icon = Entry->Icon;
	OutState.PointCost = FMath::Max(0, Entry->PointCost);
	OutState.Tier = FMath::Clamp(Entry->Tier, 1, 4);
	OutState.PrerequisiteSkillID = Entry->PrerequisiteSkillID;
	OutState.RequiredClearedRegion = FMath::Max(0, Entry->RequiredClearedRegion);
	if (Entry->PrerequisiteSkillID > 0)
	{
		const FSkillUnlockEntry* PreEntry = Config->FindSkillEntry(Entry->PrerequisiteSkillID);
		OutState.PrerequisiteName = FText::FromString(
			ResolveSkillName(Entry->PrerequisiteSkillID, PreEntry ? PreEntry->DisplayNameOverride : FText::GetEmpty()));
	}

	if (UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::Get())
	{
		if (const TArray<FSkillBaseVo*>* Levels = Tables->SkillBaseMap.Find(Entry->SkillID))
		{
			if (Levels->Num() > 0 && (*Levels)[0])
			{
				const FSkillBaseVo* Vo = (*Levels)[0];
				OutState.CooldownSeconds = FMath::Max(0.0f, Vo->CD * 0.001f);
				OutState.StaminaCost = FMath::Max(0, Vo->Spell);
			}
		}
	}

	if (const AHeroCharacter* Hero = GetCurrentLocalHero())
	{
		OutState.RageCost = Hero->GetSkillRageCostByID(Entry->SkillID);
	}
	else
	{
		OutState.RageCost = 0;
	}

	OutState.bIsUnlocked = IsSkillUnlocked(Entry->SkillID);
	OutState.bIsEquipped = OutState.bIsUnlocked && (GetEquippedSkill(SlotIndex) == Entry->SkillID);
	if (!OutState.bIsUnlocked)
	{
		OutState.bCanLearn = CanLearnSkill(Entry->SkillID, OutState.LockReason);
	}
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
	if (!OverrideDesc.IsEmpty())
	{
		return OverrideDesc.ToString();
	}
	if (UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::Get())
	{
		if (const TArray<FSkillBaseVo*>* Levels = Tables->SkillBaseMap.Find(SkillID))
		{
			if (Levels->Num() > 0 && (*Levels)[0] && !(*Levels)[0]->desc.TrimStartAndEnd().IsEmpty())
			{
				return (*Levels)[0]->desc.TrimStartAndEnd();
			}
		}
	}
	return TEXT("点击学习激活后，可装备至对应技能槽位在战斗中释放。");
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

	if (IsSkillScreenOpen())
	{
		if (Key == Settings->ToggleKey || Key == EKeys::Escape)
		{
			CloseSkillScreen();
			return true;
		}
		return false;
	}
	if (Key == Settings->ToggleKey && IsGameViewportFocused() && GetPlayerController())
	{
		OpenSkillScreen();
		return true;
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
}
