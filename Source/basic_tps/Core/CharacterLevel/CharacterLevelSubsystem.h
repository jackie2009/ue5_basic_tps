#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "CharacterLevelRow.h"
#include "CharacterLevelSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCharacterExpChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnCharacterLevelUp, int32, OldLevel, int32, NewLevel, int32, GainedHP, int32, GainedConstitution);

/**
 * 角色等级与经验子系统（独立于技能系统，规则见 游戏设计/17_角色升级系统设计.md）。
 * - 经验球入账到这里，按 DT_CharacterLevel 逐级表升级并汇总血量与体质增量；
 * - 切关卡、回营地、死亡均在本次运行内永久保留（以后接存档）；
 * - 技能系统单向读取本子系统的等级与升级委托，本子系统不依赖技能系统。
 */
UCLASS()
class BASIC_TPS_API UCharacterLevelSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 从任意 Actor（英雄、控制器等）取得本地玩家的角色等级子系统 */
	UFUNCTION(BlueprintPure, Category = "CharacterLevel", meta = (DefaultToSelf = "WorldContextActor"))
	static UCharacterLevelSubsystem* GetForActor(const AActor* WorldContextActor);

	/** 增加角色经验，支持溢出与一次连升多级；返回本次提升的级数 */
	UFUNCTION(BlueprintCallable, Category = "CharacterLevel")
	int32 AddExp(int32 RawExpAmount);

	/** 调试/测试用：直接设置角色等级（1..MaxLevel），重新累计属性并在升级时广播 */
	UFUNCTION(BlueprintCallable, Category = "CharacterLevel")
	bool SetLevel(int32 TargetLevel);

	/** 读档用：直接恢复等级和本级经验，重新累计血量 / 体质；不广播升级（不回血、不弹横幅） */
	void RestoreFromSave(int32 SavedLevel, int32 SavedLevelExp);

	/** 重置回 Lv.1（0 经验） */
	UFUNCTION(BlueprintCallable, Category = "CharacterLevel")
	void ResetLevel();

	/** 重新从数据表加载等级配置（编辑器改表后可热刷新） */
	UFUNCTION(BlueprintCallable, Category = "CharacterLevel")
	void ReloadLevelTable();

	/** 单元测试用：注入自定义等级表并重置回 Lv.1 */
	void OverrideLevelRowsForTest(const TArray<FCharacterLevelRow>& InRows);

	/** 返回 17 号文档初版 1~35 级默认配置行（供回退与编辑器建表脚本共用） */
	static TArray<FCharacterLevelRow> BuildDefaultLevelRows();

	UFUNCTION(BlueprintPure, Category = "CharacterLevel")
	int32 GetCurrentLevel() const { return CurrentLevel; }

	UFUNCTION(BlueprintPure, Category = "CharacterLevel")
	int32 GetMaxLevel() const;

	UFUNCTION(BlueprintPure, Category = "CharacterLevel")
	bool IsMaxLevel() const { return CurrentLevel >= GetMaxLevel(); }

	UFUNCTION(BlueprintPure, Category = "CharacterLevel")
	int32 GetCurrentLevelExp() const { return CurrentLevelExp; }

	/** 从当前等级升到下一级所需的经验（满级返回 0） */
	UFUNCTION(BlueprintPure, Category = "CharacterLevel")
	int32 GetExpRequiredForNextLevel() const;

	UFUNCTION(BlueprintPure, Category = "CharacterLevel")
	int64 GetTotalExp() const { return TotalExp; }

	/** 查询当前升级进度（本级已累计 / 升下级所需 / 0~1 百分比 / 是否满级） */
	UFUNCTION(BlueprintPure, Category = "CharacterLevel")
	void GetLevelExpProgress(int32& OutCurrentExp, int32& OutRequiredExp, float& OutPercent, bool& OutIsMaxLevel) const;

	/** 由 Lv.2..CurrentLevel 累计获得的最大生命值加成 */
	UFUNCTION(BlueprintPure, Category = "CharacterLevel")
	int32 GetLevelBonusHP() const { return LevelBonusHP; }

	/** 由 Lv.2..CurrentLevel 累计获得的体质加成（1 点 = 体力正常区容量 +1） */
	UFUNCTION(BlueprintPure, Category = "CharacterLevel")
	int32 GetLevelBonusConstitution() const { return LevelBonusConstitution; }

	/** 查询某等级的配置行（找不到返回 nullptr） */
	const FCharacterLevelRow* FindRowForLevel(int32 InLevel) const;

	/** 经验、等级或重置变化时广播 */
	UPROPERTY(BlueprintAssignable, Category = "CharacterLevel|Events")
	FOnCharacterExpChanged OnCharacterExpChanged;

	/** 升级时广播（单次连升多级汇总 OldLevel -> NewLevel 与总增益） */
	UPROPERTY(BlueprintAssignable, Category = "CharacterLevel|Events")
	FOnCharacterLevelUp OnCharacterLevelUp;

private:
	void EnsureTableLoaded() const;
	void RecalculateCumulativeBonuses();

	mutable bool bTableLoaded = false;
	mutable TArray<FCharacterLevelRow> CachedRows;

	int32 CurrentLevel = 1;
	int32 CurrentLevelExp = 0;
	int64 TotalExp = 0;
	int32 LevelBonusHP = 0;
	int32 LevelBonusConstitution = 0;
};
