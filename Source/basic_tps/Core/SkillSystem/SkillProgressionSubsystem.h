#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "SkillSystemTypes.h"
#include "SkillProgressionSubsystem.generated.h"

class AHeroCharacter;
class USkillLogicBase;
class APlayerController;
class FSkillSystemInputProcessor;
class UCharacterLevelSubsystem;
class USkillScreenWidget;
class USkillSystemConfigDataAsset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSkillProgressionChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSkillSlotEquippedChanged, int32, SlotIndex, int32, NewSkillID);

/**
 * 暗黑2 式技能点与自动符文子系统：
 * - 角色经验与等级归独立子系统 UCharacterLevelSubsystem；本子系统按等级计算总技能点（每升 1 级 +1 点）；
 * - 开局技能槽为空，达到人物开放等级并花 1 点学习技能；
 * - 技能升级（1..MaxSkillLevel）每级花 1 点，提供适度的「每级加成」（USkillLogicBase::LevelBonus）；
 * - 技能达到 3 级 / 6 级自动激活对应符文（最多 2 个），全部激活符文同时生效，不再多选一；
 * - 首饰战纹由穿戴的戒指和项链提供：按机制标签强化主动与装备被动（同名取最高档）。
 */
UCLASS()
class BASIC_TPS_API USkillProgressionSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 从任意 Actor（英雄、控制器等）取得本地玩家的技能子系统 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem", meta = (DefaultToSelf = "WorldContextActor"))
	static USkillProgressionSubsystem* GetForActor(const AActor* WorldContextActor);

	/** 获取当前生效的技能配置资产 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem")
	const USkillSystemConfigDataAsset* GetConfig() const;

	/** 允许测试覆盖配置资产并重置槽位与加点 */
	void OverrideConfigForTest(USkillSystemConfigDataAsset* InConfig);

	/** 重置技能加点、槽位装备与调试覆盖（不重置角色等级，角色等级用 Hero.ResetLevel） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Progression")
	void ResetProgression();

	// ==================== 等级、技能点与加点 ====================

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Unlock")
	int32 GetCharacterLevel() const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Unlock")
	int32 GetMaxSkillLevel() const;

	/** 当前技能等级（0 = 未学习） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Unlock")
	int32 GetSkillLevel(int32 SkillID) const;

	/** 技能是否已学习（等级 > 0） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Unlock")
	bool IsSkillUnlocked(int32 SkillID) const;

	/** 学习该技能所需的人物等级前置 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Unlock")
	int32 GetSkillUnlockLevel(int32 SkillID) const;

	/** 角色等级累计获得的技能点（含调试加点） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Points")
	int32 GetTotalSkillPoints() const;

	/** 当前已投入的技能点 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Points")
	int32 GetSpentSkillPoints() const;

	/** 当前可用技能点 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Points")
	int32 GetAvailableSkillPoints() const;

	/** 是否可以学习（未学、人物等级达标、有可用技能点）或升级（已学、未满级、有可用技能点） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Points")
	bool CanLearnOrUpgradeSkill(int32 SkillID) const;

	/** 花 1 点技能点学习或升级指定技能（首次学习时若所属槽位为空则自动装备） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Points")
	bool LearnOrUpgradeSkill(int32 SkillID);

	/** 调试用：增加/减少额外技能点 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Points")
	void AddDebugSkillPoints(int32 Points);

	/** 调试用：直接把指定技能设为目标等级（0..MaxSkillLevel），不扣技能点限制 */
	bool DebugSetSkillLevel(int32 SkillID, int32 TargetLevel);

	/** 某个技能符文是否已随技能等级自动激活 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Unlock")
	bool IsSkillRuneUnlocked(FName RuneID) const;

	/** 查询在 (OldLevel, NewLevel] 区间内新达到学习等级条件的技能名 */
	void CollectUnlocksForLevelRange(int32 OldLevel, int32 NewLevel, TArray<FString>& OutSkillNames, TArray<FString>& OutRuneNames) const;

	/** 是否有尚未查看的新解锁技能或可用技能点（用于 HUD 提醒点） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Unlock")
	bool HasUnseenUnlocks() const { return bHasUnseenUnlocks || GetAvailableSkillPoints() > 0; }

	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Unlock")
	void MarkUnlocksSeen();

	// ==================== 技能符文（自动生效）与首饰战纹 ====================

	/** 获取某个技能当前已激活的全部符文显示名（用「·」连接，空 = 无） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Rune")
	FString GetActiveSkillRunesDisplayName(int32 SkillID) const;

	/** 获取某槽位当前装备技能的已激活符文名（空字符串 = 无） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Rune")
	FString GetEquippedSlotRuneDisplayName(int32 SlotIndex) const;

	/** 当前穿戴的首饰（戒指×2 + 项链）是否带有指定战纹（同名取最高档） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Rune")
	bool HasJewelryWarRune(FName RuneID) const;

	int32 JewelryTier(FName RuneID) const;
	float EquippedBonus(FName Key) const;
	void CollectActiveRunes(int32 SkillID, int32 SlotIndex, TArray<TPair<const FWarRuneEntry*, int32>>& OutRunes, const USkillLogicBase* Logic = nullptr) const;
	void ApplyCastBuffs(AHeroCharacter* Hero, const USkillLogicBase* Logic) const;
	void ApplyCastRunes(USkillLogicBase& Logic, int32 SkillID = 0) const;

	/** 构造某个技能的 2 个固定符文槽视图（技能 Lv.3 / Lv.6，未设计则标记 bIsPlaceholder） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	TArray<FSkillRuneViewState> BuildSkillRuneStates(int32 SkillID) const;

	/** 作用到这个技能的首饰通用战纹文案（例如 "追猎、乘隙"；没有返回空） */
	FString DescribeActiveGeneralWarRunes(int32 SkillID) const;

	/** 汇总当前穿戴首饰上全部生效的战纹（符文强化 + 通用战纹） */
	FString DescribeAllEquippedJewelryWarRunes() const;

	/** 调试/测试用：临时覆盖首饰战纹状态（State < 0 恢复穿戴值，0 强制关闭，>0 强制生效） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Rune")
	bool DebugSetWarRune(FName RuneID, int32 State);

	// ==================== 槽位数组管理 ====================

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetSlotCount() const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	const TArray<int32>& GetEquippedSkillSlots() const { return EquippedSkillSlots; }

	/** 每个技能的已加等级（技能 ID → 等级） */
	const TMap<int32, int32>& GetSkillLevels() const { return SkillLevels; }

	/** 读档用：恢复技能栏和技能等级；已学习的技能自动补空槽 */
	void RestoreLoadout(const TArray<int32>& SavedSlots, const TMap<int32, int32>& SavedLevels);

	/** 将已学会的技能装备到所属槽位（战斗中切换为不同技能时触发新技能自身冷却） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Skills")
	bool EquipSkillToSlot(int32 SlotIndex, int32 SkillID);

	/** 获取某个槽位当前装备的技能 ID（0 表示空槽） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetEquippedSkill(int32 SlotIndex) const;

	/** 获取某个槽位当前装备技能的显示名称（空字符串表示空槽） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	FString GetEquippedSkillDisplayName(int32 SlotIndex) const;

	/** 获取某个槽位当前装备技能的图标（未装备时返回该槽首个技能图标或空） */
	TSoftObjectPtr<UTexture2D> GetEquippedSkillIcon(int32 SlotIndex) const;

	/** 获取某个槽位下最早的开放等级（供空槽显示「Lv.N 可学」） */
	int32 GetSlotEarliestUnlockLevel(int32 SlotIndex) const;

	/** 获取某个槽位的展示键帽文案（从 DA_SkillSystemConfig 读取，纯展示用途） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	FText GetSlotKeyCapLabel(int32 SlotIndex) const;

	/** 获取某个槽位的展示主题标题 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	FText GetSlotTitle(int32 SlotIndex) const;

	/** 将当前槽位数组同步到指定英雄实例 */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Skills")
	void SyncEquippedSkillsToHero(AHeroCharacter* Hero) const;

	/** 构造某个槽位下全部技能的 UI 视图列表（按开放等级升序） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	TArray<FSkillNodeViewState> BuildSlotSkillStates(int32 SlotIndex) const;

	/** 构造单个技能的 UI 视图详情 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	bool BuildSkillViewState(int32 SkillID, FSkillNodeViewState& OutState) const;

	/** 查询某槽位下已学习数量 / 总配置数量 */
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
	FOnSkillSlotEquippedChanged OnSkillSlotEquippedChanged;

private:
	void EnsureInitialized();
	void ReconcileSlotsWithCurrentLevel(bool bAutoFillEmptySlots);
	void SyncToCurrentLocalHero() const;
	UCharacterLevelSubsystem* GetCharacterLevelSubsystem() const;
	APlayerController* GetPlayerController() const;
	AHeroCharacter* GetCurrentLocalHero() const;
	bool IsGameViewportFocused() const;
	bool IsInCampLevel() const;
	void HandlePreLoadMap(const FString& MapName);
	FString ResolveSkillName(int32 SkillID, const FText& OverrideName) const;
	FString ResolveSkillDescription(int32 SkillID, const FText& OverrideDesc) const;
	FString FormatLevelBonusSummary(const USkillLogicBase* Logic) const;

	UFUNCTION()
	void HandleCharacterLevelUp(int32 OldLevel, int32 NewLevel, int32 GainedHP, int32 GainedConstitution);

	UFUNCTION()
	void HandleCharacterExpChanged();

	UPROPERTY(Transient)
	mutable TObjectPtr<USkillSystemConfigDataAsset> CachedConfig;

	UPROPERTY(Transient)
	TObjectPtr<USkillScreenWidget> SkillScreen;

	TSharedPtr<FSkillSystemInputProcessor> InputProcessor;
	FDelegateHandle PreLoadMapHandle;

	bool bProgressionInitialized = false;
	bool bPrevShowCursor = false;
	bool bHasUnseenUnlocks = false;
	int32 DebugBonusSkillPoints = 0;

	/** 各槽位当前装备的技能 ID 数组（下标即 SlotIndex，0 = 空槽） */
	TArray<int32> EquippedSkillSlots;

	/** 已学习技能的等级（SkillID -> 1..MaxSkillLevel；不存在或 0 = 未学习） */
	TMap<int32, int32> SkillLevels;

	/** 调试用首饰战纹覆盖（RuneID -> 1 或 2 强制档位 / 0 强制关闭） */
	TMap<FName, int32> DebugWarRunes;
};
