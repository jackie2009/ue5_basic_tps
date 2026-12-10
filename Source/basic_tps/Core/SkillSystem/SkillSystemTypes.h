#pragma once

#include "CoreMinimal.h"
#include "SkillSystemTypes.generated.h"

class UTexture2D;

/** 技能分支（第 4 次选中这个技能时二选一，第 5 次强化所选分支）。效果数值在技能逻辑蓝图的“分支 A / B 加成”里 */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FSkillBranchEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Branch")
	FText DisplayName;

	/** 分支 Lv1 效果描述（第 4 次选中时） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Branch", meta = (MultiLine = "true"))
	FText DescLv1;

	/** 分支 Lv2 效果描述（第 5 次选中时） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Branch", meta = (MultiLine = "true"))
	FText DescLv2;
};

/** 单个技能的配置条目（三选一抽到即掌握，再抽到升级；最高等级 = SkillBaseVo 里该技能的等级行数） */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FSkillUnlockEntry
{
	GENERATED_BODY()

	/** 对应 SkillBaseVo 数据表中的技能 ID */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill")
	int32 SkillID = 0;

	/** 可选显示名覆盖；留空时自动读取 SkillBaseVo.MagName */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill")
	FText DisplayNameOverride;

	/** 可选描述覆盖；留空时自动读取 SkillBaseVo.desc */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill", meta = (MultiLine = "true"))
	FText DescriptionOverride;

	/** 可选技能图标贴图；留空时在 UI 中显示技能首字徽章 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill")
	TSoftObjectPtr<UTexture2D> Icon;

	/** 技能阶位（1=基础，2=进阶，3=高阶，4=精通），用于 UI 排序 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill", meta = (ClampMin = "1", ClampMax = "4"))
	int32 Tier = 1;

	/** 可选前置技能 ID（0 = 无前置；掌握前置技能后才会出现在三选一里） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill")
	int32 PrerequisiteSkillID = 0;

	/** 每局开始时是否已掌握（1 级） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill")
	bool bUnlockedByDefault = false;

	/** 两条分支 [A, B]；不足 2 条 = 这个技能没有分支，Lv4、Lv5 只升数值 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill", meta = (DisplayName = "分支 A / B"))
	TArray<FSkillBranchEntry> Branches;

	bool HasBranches() const { return Branches.Num() >= 2; }
};

/** 单个技能槽位下的技能池（槽位由数组下标 SlotIndex = 0, 1, 2, ... 标识，不绑定具体按键） */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FSkillSlotCatalog
{
	GENERATED_BODY()

	/** 槽位显示标题（纯展示，例如 "重击 · 战术"） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot")
	FText SlotTitle;

	/** 槽位当前快捷键展示文案（纯展示配置，例如 "右键" / "Q" / "E" / "C"，C++ 逻辑不依赖此值） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot")
	FText KeyCapLabel;

	/** 已掌握技能数达到这个值后，本槽位的技能才进入三选一（如 R 槽终极技填 2） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot", meta = (ClampMin = "0", DisplayName = "进池需已掌握技能数"))
	int32 RequiredMasteredSkills = 0;

	/** 该槽位下允许学习与切换装备的多个技能 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot")
	TArray<FSkillUnlockEntry> Skills;
};

/** 供 UI 展示的单个技能运行时快照 */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FSkillNodeViewState
{
	GENERATED_BODY()

	/** 归属技能槽位下标（0, 1, 2, ...） */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 SlotIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 SkillID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	FText Description;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 Tier = 1;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 PrerequisiteSkillID = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	FText PrerequisiteName;

	/** 当前等级（0 = 未掌握） */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 Level = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 MaxLevel = 1;

	/** 冷却 / 体力 / 描述对应的等级（三选一里显示选中后的下一级） */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 ShownLevel = 1;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	float CooldownSeconds = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 StaminaCost = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 RageCost = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	bool bIsUnlocked = false;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	bool bIsEquipped = false;

	/** 已选分支（0 = 未选，1 = A，2 = B） */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 Branch = 0;

	/** 需要盾牌且当前未装备盾牌 */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	bool bMissingRequiredShield = false;

};
