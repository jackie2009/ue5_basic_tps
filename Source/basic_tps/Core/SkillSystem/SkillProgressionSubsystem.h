#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "SkillSystemTypes.h"
#include "SkillProgressionSubsystem.generated.h"

class AHeroCharacter;
class APlayerController;
class FSkillSystemInputProcessor;
class USkillScreenWidget;
class USkillPickWidget;
class USkillSystemConfigDataAsset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSkillProgressionChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSkillPointsEarned, int32, PointsGained, int32, TotalAvailablePoints);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSkillSlotEquippedChanged, int32, SlotIndex, int32, NewSkillID);

/**
 * 技能成长与槽位数组（SlotIndex = 0, 1, 2, ...）管理子系统（规则见 游戏设计/11_技能与战纹.md）。
 * 永久部分：技能经验 → 技能点；技能点用来学技能（每个 1 点）和升槽位精通（每级 1 点，同槽所有技能伤害↑、冷却↓）。技能本身没有等级。
 * 永久部分和装备一样在这次运行里一直保留（切关卡、回营地都不清），以后做存档时一起存。
 * 局内部分（战纹三选一）进入营地关卡（USkillSystemSettings::CampLevel）时清空。
 */
UCLASS()
class BASIC_TPS_API USkillProgressionSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 从任意 Actor（如英雄、玩家控制器）便捷取得本地玩家的技能子系统 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem", meta = (DefaultToSelf = "WorldContextActor"))
	static USkillProgressionSubsystem* GetForActor(const AActor* WorldContextActor);

	/** 获取当前生效的技能配置资产 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem")
	const USkillSystemConfigDataAsset* GetConfig() const;

	/** 允许测试或蓝图覆盖配置资产并重置初始状态 */
	void OverrideConfigForTest(USkillSystemConfigDataAsset* InConfig);

	// ==================== 技能经验与技能点 ====================

	/** 增加总技能经验（击杀怪物调用），自动按阈值转化为技能点；返回本次新获得的技能点数 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Progression")
	int32 AddSkillExp(int32 RawExpAmount);

	/** 调试/测试用：直接学会（bLearn = false 则忘掉）并装备到所属槽，不花点 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Progression")
	bool DebugSetLearned(int32 SkillID, bool bLearn = true);

	/** 调试/测试用：直接设槽位精通等级，不花点 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Progression")
	bool DebugSetSlotMastery(int32 SlotIndex, int32 Level);

	/** 调试/测试用：直接增加可用技能点 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Progression")
	void AddBonusSkillPoints(int32 BonusPoints);

	/** 重置技能成长（用于新建角色或单元测试） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Progression")
	void ResetProgression();

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Progression")
	int64 GetTotalSkillExp() const { return TotalSkillExp; }

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Progression")
	int32 GetEarnedSkillPoints() const { return EarnedSkillPoints; }

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Progression")
	int32 GetSpentSkillPoints() const { return SpentSkillPoints; }

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Progression")
	int32 GetAvailableSkillPoints() const;

	/** 查询当前距下一点技能点的经验进度（当前阶内已累计经验 / 本阶所需总经验 / 0~1 百分比） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Progression")
	void GetNextPointExpProgress(int32& OutExpInCurrentStep, int32& OutExpRequiredForNext, float& OutPercent) const;

	// ==================== 学技能与槽位精通 ====================

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetLearnedSkillCount() const { return LearnedSkills.Num(); }

	/** 学会这个技能要花的点数 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetSkillLearnCost() const;

	/** 还没学会、点数够、前置已学 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	bool CanLearnSkill(int32 SkillID) const;

	/** 花点学会技能；所属槽位为空时自动装备 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Skills")
	bool LearnSkill(int32 SkillID);

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetSlotMastery(int32 SlotIndex) const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetMasteryMaxLevel() const;

	/** 技能所在槽位的精通等级（技能不在配置里 = 0） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetSkillMastery(int32 SkillID) const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	bool CanUpgradeSlotMastery(int32 SlotIndex) const;

	/** 花 1 点把槽位精通升 1 级 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Skills")
	bool UpgradeSlotMastery(int32 SlotIndex);

	/** 精通 Lv 的效果说明，例如 "伤害 +16%  ·  冷却 −8%"（Lv0 返回空） */
	FString DescribeMastery(int32 MasteryLevel) const;

	// ==================== 三选一（战纹） ====================

	/** 战纹等级（0 = 本局没拿到，1 = 第 1 级，2 = 强化） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Rune")
	int32 GetRuneLevel(FName RuneID) const;

	/** 本局战纹进度：当前档内已累计 / 本档所需 / 0~1 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Rune")
	void GetRuneExpProgress(int32& OutExpInCurrentStep, int32& OutExpRequiredForNext, float& OutPercent) const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Rune")
	int32 GetRunePicksEarned() const { return RunePicksEarned; }

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Rune")
	int64 GetRunExp() const { return RunExp; }

	/** 这个技能（在 SlotIndex 槽）施放时要加上的所有战纹加成 */
	void CollectRuneBonuses(int32 SkillID, int32 SlotIndex, TArray<const TMap<FName, float>*>& OutBonuses) const;

	/** 作用到这个技能的本局战纹，例如 "震地余波（强化）、追猎"；没有返回空 */
	FString DescribeSkillRunes(int32 SkillID) const;

	/** 调试/测试用：直接给战纹（Level 0 = 去掉） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Rune")
	bool DebugSetRune(FName RuneID, int32 Level);

	/** 调试/测试用：直接加一次战纹三选一 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Rune")
	void DebugAddRunePicks(int32 Count);

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Pick")
	bool HasPendingPick() const { return PickChoices.Num() > 0; }

	/** 当前这一组三选一每张框要显示的内容 */
	TArray<FSkillPickCardView> BuildPickCardViews() const;

	/** 剩余还要选几次（含当前这一组） */
	int32 GetPendingPickCount() const;

	/** 选中当前这一组的第 Index 张 */
	bool PickChoice(int32 Index);

	// ==================== 槽位数组管理 ====================

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetSlotCount() const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	const TArray<int32>& GetEquippedSkillSlots() const { return EquippedSkillSlots; }

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	bool IsSkillUnlocked(int32 SkillID) const;

	/** 将已学习的技能装备到所属槽位（SlotIndex = 0, 1, 2, ...） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Skills")
	bool EquipSkillToSlot(int32 SlotIndex, int32 SkillID);

	/** 获取某个槽位当前装备的技能 ID（0 表示该槽位尚未装备技能） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetEquippedSkill(int32 SlotIndex) const;

	/** 获取某个槽位当前装备技能的显示名称（空字符串表示未配置） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	FString GetEquippedSkillDisplayName(int32 SlotIndex) const;

	/** 获取某个槽位的展示键帽文案（从 DA_SkillSystemConfig 读取，纯展示用途） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	FText GetSlotKeyCapLabel(int32 SlotIndex) const;

	/** 获取某个槽位的展示主题标题 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	FText GetSlotTitle(int32 SlotIndex) const;

	/** 将当前槽位数组同步到指定英雄实例 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Skills")
	void SyncEquippedSkillsToHero(AHeroCharacter* Hero) const;

	/** 构造某个槽位下全部可选技能的 UI 视图列表 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	TArray<FSkillNodeViewState> BuildSlotSkillStates(int32 SlotIndex) const;

	/** 构造单个技能的 UI 视图详情 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	bool BuildSkillViewState(int32 SkillID, FSkillNodeViewState& OutState) const;

	/** 查询某槽位下已学数量 / 总配置数量 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	void GetSlotUnlockCount(int32 SlotIndex, int32& OutUnlockedCount, int32& OutTotalCount) const;

	// ==================== 技能 UI 开关控制（K 键 / Esc） ====================

	UFUNCTION(BlueprintCallable, Category = "SkillSystem|UI")
	void ToggleSkillScreen();

	UFUNCTION(BlueprintCallable, Category = "SkillSystem|UI")
	void OpenSkillScreen();

	UFUNCTION(BlueprintCallable, Category = "SkillSystem|UI")
	void CloseSkillScreen();

	/** 三选一界面（有待选时才打开；打开期间游戏暂停） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|UI")
	void OpenPickScreen();

	UFUNCTION(BlueprintCallable, Category = "SkillSystem|UI")
	void ClosePickScreen();

	/** 三选一入场动画快结束（或玩家已经点了）时由界面调用：这时才暂停游戏 */
	void RequestPickPause();

	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	bool IsPickScreenOpen() const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	bool IsSkillScreenOpen() const;

	bool HandleKeyDown(const FKey& Key, bool bIsRepeat);

	// ==================== 事件委托 ====================

	UPROPERTY(BlueprintAssignable, Category = "SkillSystem|Events")
	FOnSkillProgressionChanged OnSkillProgressionChanged;

	UPROPERTY(BlueprintAssignable, Category = "SkillSystem|Events")
	FOnSkillPointsEarned OnSkillPointsEarned;

	UPROPERTY(BlueprintAssignable, Category = "SkillSystem|Events")
	FOnSkillSlotEquippedChanged OnSkillSlotEquippedChanged;

private:
	void EnsureInitialized();
	void ApplyDefaultUnlocks();
	void SyncToCurrentLocalHero() const;
	APlayerController* GetPlayerController() const;
	AHeroCharacter* GetCurrentLocalHero() const;
	bool IsGameViewportFocused() const;
	void HandlePreLoadMap(const FString& MapName);
	void OfferPickIfNeeded();
	void RollPickChoices();
	void UpdatePickPause();
	bool AreOrbsIncoming() const;
	bool TickPickDelay(float DeltaTime);
	void StopPickDelay();
	FString ResolveSkillName(int32 SkillID, const FText& OverrideName) const;
	FString ResolveSkillDescription(int32 SkillID, const FText& OverrideDesc) const;
	void ResetRun();

	UPROPERTY(Transient)
	mutable TObjectPtr<USkillSystemConfigDataAsset> CachedConfig;

	UPROPERTY(Transient)
	TObjectPtr<USkillScreenWidget> SkillScreen;

	UPROPERTY(Transient)
	TObjectPtr<USkillPickWidget> PickScreen;

	TSharedPtr<FSkillSystemInputProcessor> InputProcessor;
	FDelegateHandle PreLoadMapHandle;

	bool bProgressionInitialized = false;
	bool bPrevShowCursor = false;
	bool bPausedForPick = false;
	bool bPickPauseRequested = false;

	/** 等附近经验球吸完再弹三选一 */
	FTSTicker::FDelegateHandle PickDelayTicker;
	float PickDelayElapsed = 0.0f;
	float PickDelayQuietTime = 0.0f;

	int64 TotalSkillExp = 0;
	int64 ExpConsumedForEarnedPoints = 0;
	int32 EarnedSkillPoints = 0;
	int32 BonusSkillPoints = 0;
	int32 SpentSkillPoints = 0;

	/** 已学会的技能（永久） */
	TSet<int32> LearnedSkills;

	/** 各槽位精通等级（下标即 SlotIndex，永久） */
	TArray<int32> SlotMastery;

	/** 当前这一组三选一的候选（战纹 ID；空 = 没有待选） */
	TArray<FName> PickChoices;

	/** 本局战纹（RuneID → 1 / 2），回营地清空 */
	TMap<FName, int32> RuneLevels;

	/** 本局战纹经验与次数，回营地清空 */
	int64 RunExp = 0;
	int64 RunExpConsumed = 0;
	int32 RunePicksEarned = 0;
	int32 RunePicksUsed = 0;

	bool DoesRuneApplyTo(const FWarRuneEntry& Rune, int32 SkillID, int32 SlotIndex) const;
	bool IsRuneRelevantToEquipped(const FWarRuneEntry& Rune) const;
	FString DescribeRuneTarget(const FWarRuneEntry& Rune) const;

	/** 各槽位当前装备的技能 ID 数组（下标即 SlotIndex，0 = 空槽） */
	TArray<int32> EquippedSkillSlots;
};
