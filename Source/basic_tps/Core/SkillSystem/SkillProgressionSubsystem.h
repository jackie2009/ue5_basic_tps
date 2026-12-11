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
 * 技能成长与槽位数组（SlotIndex = 0, 1, 2, ...）管理子系统。
 * 肉鸽式成长：每得 1 点技能点就暂停并弹出三选一界面（USkillPickWidget），首次选中 = 掌握（1 级），再选中 = 升级（最高 = 技能表等级行数）。
 * 切战斗关卡保留；进入营地关卡（USkillSystemSettings::CampLevel）时清空。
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

	/** 调试/测试用：直接把技能设为某一级（0 = 未掌握）并装备到所属槽；Lv4 起按 Branch（1 = A，2 = B，0 = 默认 A）记录分支 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Progression")
	bool DebugSetSkill(int32 SkillID, int32 Level, int32 Branch = 0);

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

	// ==================== 三选一：掌握与升级 ====================

	/** 技能当前等级（0 = 未掌握） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetSkillLevel(int32 SkillID) const;

	/** 技能最高等级 = SkillBaseVo 里该技能的等级行数 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetSkillMaxLevel(int32 SkillID) const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetMasteredSkillCount() const;

	/** 当前三选一的候选技能（空 = 没有待选） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	const TArray<int32>& GetPickChoices() const { return PickChoices; }

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	bool HasPendingPick() const { return PickChoices.Num() > 0; }

	/**
	 * 选中一个候选：未掌握则掌握（所属槽位为空时自动装备），已掌握则升 1 级。
	 * 升到 Lv4 的那一次（IsBranchPick）必须带分支 Branch = 1（A）或 2（B），另一条本局关闭；其他时候 Branch 被忽略。
	 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Skills")
	bool PickSkill(int32 SkillID, int32 Branch = 0);

	/** 技能升到这一级时选分支（之后再升 1 级 = 分支 Lv2） */
	static constexpr int32 BranchUnlockLevel = 4;

	/** 这个技能下一次被选中时是否要选分支（配置了 2 条分支、当前 Lv3、还没选过） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	bool IsBranchPick(int32 SkillID) const;

	/** 已选分支：0 = 未选，1 = A，2 = B */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetSkillBranch(int32 SkillID) const;

	/** 分支等级：0 = 未选，1 = 技能 Lv4，2 = 技能 Lv5 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetSkillBranchLevel(int32 SkillID) const;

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

	/** 构造单个技能的 UI 视图详情（bPreviewNextLevel：冷却 / 体力 / 描述显示选中后的下一级） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	bool BuildSkillViewState(int32 SkillID, FSkillNodeViewState& OutState, bool bPreviewNextLevel = false) const;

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
	FString ResolveSkillDescription(int32 SkillID, const FText& OverrideDesc, int32 Level = 1) const;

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

	/** 已掌握技能的等级（SkillID → 1..最高等级） */
	TMap<int32, int32> SkillLevels;

	/** 已选分支（SkillID → 1 / 2） */
	TMap<int32, int32> SkillBranches;

	TArray<int32> PickChoices;

	/** 各槽位当前装备的技能 ID 数组（下标即 SlotIndex，0 = 空槽） */
	TArray<int32> EquippedSkillSlots;
};
