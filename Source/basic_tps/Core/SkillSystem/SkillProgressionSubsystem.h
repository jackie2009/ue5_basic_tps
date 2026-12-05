#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "SkillSystemTypes.h"
#include "SkillProgressionSubsystem.generated.h"

class AHeroCharacter;
class APlayerController;
class FSkillSystemInputProcessor;
class USkillScreenWidget;
class USkillSystemConfigDataAsset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSkillProgressionChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSkillPointsEarned, int32, PointsGained, int32, TotalAvailablePoints);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSkillSlotEquippedChanged, int32, SlotIndex, int32, NewSkillID);

/**
 * 技能成长与槽位数组（SlotIndex = 0, 1, 2, ...）管理子系统。
 * 底层完全按数组下标管理槽位，不感知具体快捷键映射；切关卡自动保留经验、点数、已学技能与装备槽位。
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

	/** 当前已通关的最高区域编号（0 = 未通关任何区域，1/2/3 = 已通关区域 1/2/3） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Progression")
	int32 GetHighestClearedRegion() const { return HighestClearedRegion; }

	/** 设置当前已通关的最高区域编号（测试/存档恢复用） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Progression")
	void SetHighestClearedRegion(int32 NewRegion);

	/** 记录通关指定区域（仅向前推进，不回退） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Progression")
	void MarkRegionCleared(int32 RegionIndex);

	/** 查询当前距下一点技能点的经验进度（当前阶内已累计经验 / 本阶所需总经验 / 0~1 百分比） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Progression")
	void GetNextPointExpProgress(int32& OutExpInCurrentStep, int32& OutExpRequiredForNext, float& OutPercent) const;

	// ==================== 技能学习（仅解锁激活，无升级）与槽位数组管理 ====================

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetSlotCount() const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	const TArray<int32>& GetEquippedSkillSlots() const { return EquippedSkillSlots; }

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	bool IsSkillUnlocked(int32 SkillID) const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	bool CanLearnSkill(int32 SkillID, FText& OutFailureReason) const;

	/** 学习（激活）指定技能，扣除对应技能点；若所属槽位为空则自动装备 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Skills")
	bool LearnSkill(int32 SkillID);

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
	FString ResolveSkillName(int32 SkillID, const FText& OverrideName) const;
	FString ResolveSkillDescription(int32 SkillID, const FText& OverrideDesc) const;

	UPROPERTY(Transient)
	mutable TObjectPtr<USkillSystemConfigDataAsset> CachedConfig;

	UPROPERTY(Transient)
	TObjectPtr<USkillScreenWidget> SkillScreen;

	TSharedPtr<FSkillSystemInputProcessor> InputProcessor;
	FDelegateHandle PreLoadMapHandle;

	bool bProgressionInitialized = false;
	bool bPrevShowCursor = false;

	int64 TotalSkillExp = 0;
	int64 ExpConsumedForEarnedPoints = 0;
	int32 EarnedSkillPoints = 0;
	int32 BonusSkillPoints = 0;
	int32 SpentSkillPoints = 0;
	int32 HighestClearedRegion = 0;

	TSet<int32> UnlockedSkillIDs;

	/** 各槽位当前装备的技能 ID 数组（下标即 SlotIndex，0 = 空槽） */
	TArray<int32> EquippedSkillSlots;
};
