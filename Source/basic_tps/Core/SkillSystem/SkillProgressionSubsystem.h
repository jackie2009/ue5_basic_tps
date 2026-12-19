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
 * 暗黑3 式技能与符文选择子系统（规则见 游戏设计/11_技能与战纹.md v6.0）。
 * - 角色经验与等级归独立子系统 UCharacterLevelSubsystem；本子系统只读当前等级判断解锁，不管理经验与技能点；
 * - 没有技能点、技能没有等级、没有槽位精通；技能与技能符文随人物等级自动解锁，在面板自由组合；
 * - 首饰战纹由穿戴的戒指和项链提供：按机制标签强化主动与装备被动（同名取最高档）；
 * - 切关卡、回营地、死亡均在本次运行内保留，以后接存档时一起存。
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

	/** 允许测试覆盖配置资产并重置槽位与符文选择 */
	void OverrideConfigForTest(USkillSystemConfigDataAsset* InConfig);

	/** 重置槽位装备、符文选择与调试覆盖（不重置角色等级，角色等级用 Hero.ResetLevel） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Progression")
	void ResetProgression();

	// ==================== 等级解锁查询（单向读取 UCharacterLevelSubsystem） ====================

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Unlock")
	int32 GetCharacterLevel() const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Unlock")
	bool IsSkillUnlocked(int32 SkillID) const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Unlock")
	int32 GetSkillUnlockLevel(int32 SkillID) const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Unlock")
	bool IsSkillRuneUnlocked(FName RuneID) const;

	/** 查询在 (OldLevel, NewLevel] 区间内新解锁的技能名与技能符文名（供升级横幅展示） */
	void CollectUnlocksForLevelRange(int32 OldLevel, int32 NewLevel, TArray<FString>& OutSkillNames, TArray<FString>& OutRuneNames) const;

	/** 是否有尚未查看的新解锁技能 / 符文（用于 HUD 右上「Tab 菜单」提示点，打开技能面板后清零） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Unlock")
	bool HasUnseenUnlocks() const { return bHasUnseenUnlocks; }

	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Unlock")
	void MarkUnlocksSeen();

	// ==================== 技能符文选择与首饰战纹 ====================

	/** 获取某个技能当前选中的符文 ID（None = 原版技能） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Rune")
	FName GetSelectedSkillRune(int32 SkillID) const;

	/** 为某个已解锁技能选择符文（传 NAME_None 恢复原版技能） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Rune")
	bool SelectSkillRune(int32 SkillID, FName RuneID);

	/** 获取某个技能当前选中符文的显示名（空字符串 = 无符文） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Rune")
	FString GetSelectedSkillRuneDisplayName(int32 SkillID) const;

	/** 获取某槽位当前装备技能的选中符文名（空字符串 = 无符文） */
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

	/** 构造某个技能的所有可选符文视图列表（首项为「无符文（原版技能）」，后按解锁等级升序） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	TArray<FSkillRuneViewState> BuildSkillRuneStates(int32 SkillID) const;

	/** 作用到这个技能的首饰通用战纹文案（例如 "追猎、乘隙"；没有返回空） */
	FString DescribeActiveGeneralWarRunes(int32 SkillID) const;

	/** 汇总当前穿戴首饰上全部生效的战纹（符文强化 + 通用战纹），用于技能总览页底部栏 */
	FString DescribeAllEquippedJewelryWarRunes() const;

	/** 调试/测试用：临时覆盖首饰战纹状态（State < 0 恢复穿戴值，0 强制关闭，>0 强制生效） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Rune")
	bool DebugSetWarRune(FName RuneID, int32 State);

	// ==================== 槽位数组管理 ====================

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetSlotCount() const;

	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	const TArray<int32>& GetEquippedSkillSlots() const { return EquippedSkillSlots; }

	/** 每个技能选中的符文（技能 ID → 符文 ID） */
	const TMap<int32, FName>& GetSelectedSkillRunes() const { return SelectedSkillRunes; }

	/** 读档用：恢复技能栏和符文选择（先恢复角色等级再调用）；没解锁的技能 / 符文会被清掉，空槽自动补 */
	void RestoreLoadout(const TArray<int32>& SavedSlots, const TMap<int32, FName>& SavedRunes);

	/** 将已解锁的技能装备到所属槽位（战斗中切换为不同技能时触发新技能自身冷却） */
	UFUNCTION(BlueprintCallable, Category = "SkillSystem|Skills")
	bool EquipSkillToSlot(int32 SlotIndex, int32 SkillID);

	/** 获取某个槽位当前装备的技能 ID（0 表示该槽位尚未解锁任何技能） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	int32 GetEquippedSkill(int32 SlotIndex) const;

	/** 获取某个槽位当前装备技能的显示名称（空字符串表示空槽） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|Skills")
	FString GetEquippedSkillDisplayName(int32 SlotIndex) const;

	/** 获取某个槽位当前装备技能的图标（未装备时返回该槽首个技能图标或空） */
	TSoftObjectPtr<UTexture2D> GetEquippedSkillIcon(int32 SlotIndex) const;

	/** 获取某个槽位下最早的解锁等级（供空槽显示「Lv.N 解锁」） */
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

	/** 构造某个槽位下全部技能的 UI 视图列表（按解锁等级升序） */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	TArray<FSkillNodeViewState> BuildSlotSkillStates(int32 SlotIndex) const;

	/** 构造单个技能的 UI 视图详情 */
	UFUNCTION(BlueprintPure, Category = "SkillSystem|UI")
	bool BuildSkillViewState(int32 SkillID, FSkillNodeViewState& OutState) const;

	/** 查询某槽位下已解锁数量 / 总配置数量 */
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

	/** 各槽位当前装备的技能 ID 数组（下标即 SlotIndex，0 = 空槽） */
	TArray<int32> EquippedSkillSlots;

	/** 每个技能当前选中的技能符文（SkillID -> RuneID；缺省或 None = 原版技能） */
	TMap<int32, FName> SelectedSkillRunes;

	/** 调试用首饰战纹覆盖（RuneID -> 1 或 2 强制档位 / 0 强制关闭） */
	TMap<FName, int32> DebugWarRunes;
};
