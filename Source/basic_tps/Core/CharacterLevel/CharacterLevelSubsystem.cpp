#include "CharacterLevelSubsystem.h"

#include "CharacterLevelSettings.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

namespace CharacterLevelConsoleCommands
{
	static UCharacterLevelSubsystem* ResolveSubsystem(UWorld* InWorld)
	{
		if (!InWorld) return nullptr;
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(InWorld, 0))
		{
			if (ULocalPlayer* LP = PC->GetLocalPlayer())
			{
				return LP->GetSubsystem<UCharacterLevelSubsystem>();
			}
		}
		return nullptr;
	}

	static void NotifyScreenAndLog(const FString& Msg, FColor Color = FColor::Yellow)
	{
		UE_LOG(LogTemp, Display, TEXT("[CharacterLevel] %s"), *Msg);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.0f, Color, Msg);
		}
	}

	static FAutoConsoleCommandWithWorldAndArgs CmdHeroAddExp(
		TEXT("Hero.AddExp"),
		TEXT("增加角色经验并触发升级。用法: Hero.AddExp [数量，默认1500]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* InWorld)
		{
			UCharacterLevelSubsystem* Sub = ResolveSubsystem(InWorld);
			if (!Sub)
			{
				NotifyScreenAndLog(TEXT("Hero.AddExp 失败：未找到角色等级子系统（请在 PIE 中使用）"), FColor::Red);
				return;
			}
			const int32 Amount = (Args.Num() > 0 && Args[0].IsNumeric()) ? FCString::Atoi(*Args[0]) : 1500;
			if (Amount <= 0)
			{
				NotifyScreenAndLog(TEXT("Hero.AddExp 需要正整数参数，例如: Hero.AddExp 1500"), FColor::Red);
				return;
			}
			const int32 GainedLevels = Sub->AddExp(Amount);
			NotifyScreenAndLog(FString::Printf(
				TEXT("获得角色经验 +%d（升级 +%d）| 当前 Lv.%d | 经验 %d / %d | 生命 +%d | 体质 +%d"),
				Amount, GainedLevels, Sub->GetCurrentLevel(),
				Sub->GetCurrentLevelExp(), Sub->GetExpRequiredForNextLevel(),
				Sub->GetLevelBonusHP(), Sub->GetLevelBonusConstitution()),
				FColor(245, 210, 100));
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdHeroSetLevel(
		TEXT("Hero.SetLevel"),
		TEXT("直接设置角色等级。用法: Hero.SetLevel <等级 1~MaxLevel>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* InWorld)
		{
			UCharacterLevelSubsystem* Sub = ResolveSubsystem(InWorld);
			if (!Sub || Args.Num() < 1 || !Args[0].IsNumeric())
			{
				NotifyScreenAndLog(TEXT("用法: Hero.SetLevel <等级>（请在 PIE 中使用）"), FColor::Red);
				return;
			}
			const int32 Target = FCString::Atoi(*Args[0]);
			Sub->SetLevel(Target);
			NotifyScreenAndLog(FString::Printf(
				TEXT("角色等级已设为 Lv.%d | 生命 +%d | 体质 +%d"),
				Sub->GetCurrentLevel(), Sub->GetLevelBonusHP(), Sub->GetLevelBonusConstitution()),
				FColor(140, 235, 140));
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdHeroResetLevel(
		TEXT("Hero.ResetLevel"),
		TEXT("重置角色等级为 Lv.1（0 经验）"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* InWorld)
		{
			UCharacterLevelSubsystem* Sub = ResolveSubsystem(InWorld);
			if (!Sub)
			{
				NotifyScreenAndLog(TEXT("Hero.ResetLevel 失败：请在 PIE 中使用"), FColor::Red);
				return;
			}
			Sub->ResetLevel();
			NotifyScreenAndLog(TEXT("角色等级已重置为 Lv.1（0 经验）"), FColor::Silver);
		}));
}

TArray<FCharacterLevelRow> UCharacterLevelSubsystem::BuildDefaultLevelRows()
{
	struct FSeedRow
	{
		int32 Level;
		int32 ExpRequired;
		int32 BonusHP;
		int32 BonusCon;
		const TCHAR* Note;
	};

	// 与 游戏设计/17_角色升级系统设计.md §4.3 示范表一致（Lv.1~Lv.35）
	static const FSeedRow Seed[] = {
		{  1,     0,  0, 0, TEXT("初始状态") },
		{  2,  1500, 15, 0, TEXT("1-1 前期") },
		{  3,  2000, 10, 2, TEXT("1-1 通关附近，首次体感体质提升") },
		{  4,  2500, 15, 0, TEXT("1-2 前段") },
		{  5,  3000, 15, 3, TEXT("小里程碑") },
		{  6,  4000, 15, 0, TEXT("1-2 通关附近") },
		{  7,  5000, 10, 2, TEXT("1-3 前段") },
		{  8,  6000, 15, 0, TEXT("1-3 中段") },
		{  9,  6500, 15, 3, TEXT("第一章收官：10 个技能全部解锁") },
		{ 10,  7500, 25, 3, TEXT("整十里程碑") },
		{ 11,  8500, 15, 0, TEXT("") },
		{ 12,  9500,  0, 2, TEXT("体能级（本级不加血）") },
		{ 13, 10500, 20, 0, TEXT("生存级") },
		{ 14, 12000, 15, 0, TEXT("") },
		{ 15, 13500, 25, 3, TEXT("半十里程碑") },
		{ 16, 15000, 20, 0, TEXT("") },
		{ 17, 16500,  0, 2, TEXT("体能级（本级不加血）") },
		{ 18, 18000, 20, 0, TEXT("生存级") },
		{ 19, 20000, 20, 0, TEXT("") },
		{ 20, 22000, 30, 5, TEXT("整十里程碑") },
		{ 21, 24000, 20, 0, TEXT("") },
		{ 22, 26000,  0, 2, TEXT("体能级（本级不加血）") },
		{ 23, 28000, 25, 0, TEXT("生存级") },
		{ 24, 30000, 20, 0, TEXT("") },
		{ 25, 33000, 30, 3, TEXT("半十里程碑") },
		{ 26, 36000, 25, 0, TEXT("生存级") },
		{ 27, 39000, 20, 2, TEXT("") },
		{ 28, 42000, 25, 0, TEXT("") },
		{ 29, 46000, 25, 0, TEXT("生存级") },
		{ 30, 50000, 40, 3, TEXT("整十里程碑") },
		{ 31, 55000, 25, 0, TEXT("") },
		{ 32, 60000,  0, 2, TEXT("体能级（本级不加血）") },
		{ 33, 66000, 30, 0, TEXT("生存级") },
		{ 34, 72000, 30, 0, TEXT("") },
		{ 35, 80000, 35, 3, TEXT("满级") },
	};

	TArray<FCharacterLevelRow> Out;
	Out.Reserve(static_cast<int32>(UE_ARRAY_COUNT(Seed)));
	for (const FSeedRow& S : Seed)
	{
		FCharacterLevelRow Row;
		Row.Level = S.Level;
		Row.ExpRequired = S.ExpRequired;
		Row.BonusHP = S.BonusHP;
		Row.BonusConstitution = S.BonusCon;
		Row.MilestoneNote = FText::FromString(S.Note);
		Out.Add(MoveTemp(Row));
	}
	return Out;
}

void UCharacterLevelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	EnsureTableLoaded();
	RecalculateCumulativeBonuses();
}

void UCharacterLevelSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

UCharacterLevelSubsystem* UCharacterLevelSubsystem::GetForActor(const AActor* WorldContextActor)
{
	if (!IsValid(WorldContextActor))
	{
		return nullptr;
	}
	if (const APlayerController* PC = Cast<APlayerController>(WorldContextActor))
	{
		if (ULocalPlayer* LP = PC->GetLocalPlayer())
		{
			return LP->GetSubsystem<UCharacterLevelSubsystem>();
		}
	}
	if (const APawn* Pawn = Cast<APawn>(WorldContextActor))
	{
		if (const APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
		{
			if (ULocalPlayer* LP = PC->GetLocalPlayer())
			{
				return LP->GetSubsystem<UCharacterLevelSubsystem>();
			}
		}
	}
	if (UWorld* ActorWorld = WorldContextActor->GetWorld())
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(ActorWorld, 0))
		{
			if (ULocalPlayer* LP = PC->GetLocalPlayer())
			{
				return LP->GetSubsystem<UCharacterLevelSubsystem>();
			}
		}
	}
	return nullptr;
}

void UCharacterLevelSubsystem::EnsureTableLoaded() const
{
	if (bTableLoaded)
	{
		return;
	}
	bTableLoaded = true;
	CachedRows.Reset();

	const UCharacterLevelSettings* Settings = GetDefault<UCharacterLevelSettings>();
	if (Settings && !Settings->LevelTableAsset.IsNull())
	{
		if (UDataTable* Table = Settings->LevelTableAsset.LoadSynchronous())
		{
			TArray<FCharacterLevelRow*> TableRows;
			Table->GetAllRows<FCharacterLevelRow>(TEXT("CharacterLevelSubsystem"), TableRows);
			for (const FCharacterLevelRow* Row : TableRows)
			{
				if (Row && Row->Level >= 1)
				{
					CachedRows.Add(*Row);
				}
			}
		}
	}

	if (CachedRows.IsEmpty())
	{
		CachedRows = BuildDefaultLevelRows();
	}

	CachedRows.Sort([](const FCharacterLevelRow& A, const FCharacterLevelRow& B)
	{
		return A.Level < B.Level;
	});
}

void UCharacterLevelSubsystem::ReloadLevelTable()
{
	bTableLoaded = false;
	EnsureTableLoaded();
	const int32 MaxLv = GetMaxLevel();
	CurrentLevel = FMath::Clamp(CurrentLevel, 1, MaxLv);
	if (CurrentLevel >= MaxLv)
	{
		CurrentLevelExp = 0;
	}
	RecalculateCumulativeBonuses();
	OnCharacterExpChanged.Broadcast();
}

void UCharacterLevelSubsystem::OverrideLevelRowsForTest(const TArray<FCharacterLevelRow>& InRows)
{
	bTableLoaded = true;
	CachedRows = InRows;
	CachedRows.Sort([](const FCharacterLevelRow& A, const FCharacterLevelRow& B)
	{
		return A.Level < B.Level;
	});
	ResetLevel();
}

int32 UCharacterLevelSubsystem::GetMaxLevel() const
{
	EnsureTableLoaded();
	return CachedRows.Num() > 0 ? FMath::Max(1, CachedRows.Last().Level) : 1;
}

const FCharacterLevelRow* UCharacterLevelSubsystem::FindRowForLevel(int32 InLevel) const
{
	EnsureTableLoaded();
	return CachedRows.FindByPredicate([InLevel](const FCharacterLevelRow& Row)
	{
		return Row.Level == InLevel;
	});
}

int32 UCharacterLevelSubsystem::GetExpRequiredForNextLevel() const
{
	EnsureTableLoaded();
	if (IsMaxLevel())
	{
		return 0;
	}
	if (const FCharacterLevelRow* NextRow = FindRowForLevel(CurrentLevel + 1))
	{
		return FMath::Max(1, NextRow->ExpRequired);
	}
	return 0;
}

void UCharacterLevelSubsystem::GetLevelExpProgress(int32& OutCurrentExp, int32& OutRequiredExp, float& OutPercent, bool& OutIsMaxLevel) const
{
	OutIsMaxLevel = IsMaxLevel();
	if (OutIsMaxLevel)
	{
		OutCurrentExp = 0;
		OutRequiredExp = 0;
		OutPercent = 1.0f;
		return;
	}
	OutRequiredExp = GetExpRequiredForNextLevel();
	OutCurrentExp = FMath::Max(0, CurrentLevelExp);
	OutPercent = (OutRequiredExp > 0)
		? FMath::Clamp(static_cast<float>(OutCurrentExp) / static_cast<float>(OutRequiredExp), 0.0f, 1.0f)
		: 1.0f;
}

void UCharacterLevelSubsystem::RecalculateCumulativeBonuses()
{
	EnsureTableLoaded();
	int32 TotalHP = 0;
	int32 TotalCon = 0;
	for (const FCharacterLevelRow& Row : CachedRows)
	{
		if (Row.Level >= 2 && Row.Level <= CurrentLevel)
		{
			TotalHP += FMath::Max(0, Row.BonusHP);
			TotalCon += FMath::Max(0, Row.BonusConstitution);
		}
	}
	LevelBonusHP = TotalHP;
	LevelBonusConstitution = TotalCon;
}

int32 UCharacterLevelSubsystem::AddExp(int32 RawExpAmount)
{
	EnsureTableLoaded();
	if (RawExpAmount <= 0 || IsMaxLevel())
	{
		return 0;
	}

	const UCharacterLevelSettings* Settings = GetDefault<UCharacterLevelSettings>();
	const float Mult = Settings ? FMath::Max(0.0f, Settings->ExpMultiplier) : 1.0f;
	const int32 FinalExp = FMath::RoundToInt(static_cast<float>(RawExpAmount) * Mult);
	if (FinalExp <= 0)
	{
		return 0;
	}

	TotalExp += FinalExp;
	CurrentLevelExp += FinalExp;

	const int32 OldLevel = CurrentLevel;
	const int32 MaxLv = GetMaxLevel();
	int32 TotalGainedHP = 0;
	int32 TotalGainedCon = 0;

	while (CurrentLevel < MaxLv)
	{
		const FCharacterLevelRow* NextRow = FindRowForLevel(CurrentLevel + 1);
		if (!NextRow)
		{
			break;
		}
		const int32 Required = FMath::Max(1, NextRow->ExpRequired);
		if (CurrentLevelExp < Required)
		{
			break;
		}
		CurrentLevelExp -= Required;
		++CurrentLevel;
		TotalGainedHP += FMath::Max(0, NextRow->BonusHP);
		TotalGainedCon += FMath::Max(0, NextRow->BonusConstitution);
	}

	if (CurrentLevel >= MaxLv)
	{
		CurrentLevelExp = 0;
	}

	const int32 LevelsGained = CurrentLevel - OldLevel;
	if (LevelsGained > 0)
	{
		RecalculateCumulativeBonuses();
		OnCharacterLevelUp.Broadcast(OldLevel, CurrentLevel, TotalGainedHP, TotalGainedCon);
	}
	OnCharacterExpChanged.Broadcast();
	return LevelsGained;
}

void UCharacterLevelSubsystem::RestoreFromSave(int32 SavedLevel, int32 SavedLevelExp)
{
	EnsureTableLoaded();
	CurrentLevel = FMath::Clamp(SavedLevel, 1, GetMaxLevel());
	const int32 NeedForNext = GetExpRequiredForNextLevel();
	CurrentLevelExp = (IsMaxLevel() || NeedForNext <= 0) ? 0 : FMath::Clamp(SavedLevelExp, 0, NeedForNext - 1);

	int64 CumExp = 0;
	for (const FCharacterLevelRow& Row : CachedRows)
	{
		if (Row.Level >= 2 && Row.Level <= CurrentLevel)
		{
			CumExp += FMath::Max(0, Row.ExpRequired);
		}
	}
	TotalExp = CumExp + CurrentLevelExp;
	RecalculateCumulativeBonuses();
	OnCharacterExpChanged.Broadcast();
}

bool UCharacterLevelSubsystem::SetLevel(int32 TargetLevel)
{
	EnsureTableLoaded();
	const int32 Clamped = FMath::Clamp(TargetLevel, 1, GetMaxLevel());
	const int32 OldLevel = CurrentLevel;
	const int32 OldHP = LevelBonusHP;
	const int32 OldCon = LevelBonusConstitution;

	CurrentLevel = Clamped;
	CurrentLevelExp = 0;

	int64 CumExp = 0;
	for (const FCharacterLevelRow& Row : CachedRows)
	{
		if (Row.Level >= 2 && Row.Level <= CurrentLevel)
		{
			CumExp += FMath::Max(0, Row.ExpRequired);
		}
	}
	TotalExp = CumExp;
	RecalculateCumulativeBonuses();

	if (CurrentLevel > OldLevel)
	{
		const int32 GainedHP = FMath::Max(0, LevelBonusHP - OldHP);
		const int32 GainedCon = FMath::Max(0, LevelBonusConstitution - OldCon);
		OnCharacterLevelUp.Broadcast(OldLevel, CurrentLevel, GainedHP, GainedCon);
	}
	OnCharacterExpChanged.Broadcast();
	return true;
}

void UCharacterLevelSubsystem::ResetLevel()
{
	EnsureTableLoaded();
	CurrentLevel = 1;
	CurrentLevelExp = 0;
	TotalExp = 0;
	RecalculateCumulativeBonuses();
	OnCharacterExpChanged.Broadcast();
}
