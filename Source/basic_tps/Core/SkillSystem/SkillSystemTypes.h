#pragma once

#include "CoreMinimal.h"
#include "SkillSystemTypes.generated.h"

class UTexture2D;
class USkillModifier;

/** 单个主动技能配置条目（暗黑3 式：随人物等级自动解锁，没有技能点与技能等级，规则见 游戏设计/11_技能与战纹.md） */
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

	/** 技能阶位（用于辅助排序） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill", meta = (ClampMin = "1", ClampMax = "4"))
	int32 Tier = 1;

	/** 解锁所需的人物等级（Lv.1 表示开局自动可用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill", meta = (DisplayName = "解锁等级", ClampMin = "1"))
	int32 UnlockLevel = 1;
};

/**
 * 技能符文 / 首饰通用战纹条目（规则见 游戏设计/11_技能与战纹.md v5.0）：
 * - SkillID > 0：技能符文。随人物等级 UnlockLevel 解锁，在技能面板给该技能选 1 个（生效 BonusLv1 / DescLv1）；
 *   若佩戴的首饰（戒指/项链）抽到同名 RuneID（即「符文强化」战纹），则升级为 BonusLv2 / DescLv2。
 * - SkillID <= 0：首饰通用战纹。由戒指/项链提供，按 SlotIndex（-1 全部）生效，同名不叠加（始终使用 BonusLv1 / DescLv1）。
 */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FWarRuneEntry
{
	GENERATED_BODY()

	/** 唯一 ID（英文，不要改，首饰实例与面板选择按它存） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune")
	FName RuneID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune")
	FText DisplayName;

	/** 基础效果描述（技能符文默认效果 / 通用战纹效果） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "基础效果描述", MultiLine = "true"))
	FText DescLv1;

	/** 首饰「符文强化」生效后的效果描述（仅技能符文使用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "首饰强化后描述", MultiLine = "true"))
	FText DescLv2;

	/** 技能符文所属技能 ID（> 0 为技能符文，忽略 SlotIndex；0 为首饰通用战纹） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "所属技能 ID（>0 为技能符文）"))
	int32 SkillID = 0;

	/** 首饰通用战纹作用的槽位（0 右键 1 Q 2 E 3 R；-1 = 所有技能） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "通用：槽位（-1 全部）"))
	int32 SlotIndex = -1;

	/** 技能符文的解锁等级（仅技能符文使用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "解锁等级", ClampMin = "1"))
	int32 UnlockLevel = 1;

	/** 留空时调整技能蓝图自身的参数。指定时参数只写入本次独立创建的效果蓝图。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "施放效果蓝图（可选）"))
	TSubclassOf<USkillModifier> ModifierClass;

	/** 基础加成：施放时给变量加多少（变量名 → 值；布尔变量填非 0 = 打开） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "基础加成"))
	TMap<FName, float> BonusLv1;

	/** 强化后加成：填总量（不是增量）；留空 = 和基础一样 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "首饰强化后加成"))
	TMap<FName, float> BonusLv2;

	/** 首饰生成权重（技能符文 = 符文强化战纹权重；通用战纹 = 自身权重；0 表示不进首饰池） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (ClampMin = "0.0"))
	float Weight = 1.0f;

	bool IsSkillRune() const { return SkillID > 0; }
	bool IsGeneralWarRune() const { return SkillID <= 0; }
	bool IsExclusive() const { return IsSkillRune(); }
	const TMap<FName, float>& GetBonus(int32 Level) const { return (Level >= 2 && BonusLv2.Num() > 0) ? BonusLv2 : BonusLv1; }
};

/** 单个技能槽位下的技能池（槽位由数组下标 SlotIndex = 0, 1, 2, ... 标识，不绑定具体按键） */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FSkillSlotCatalog
{
	GENERATED_BODY()

	/** 槽位显示标题（纯展示，例如 "重击"） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot")
	FText SlotTitle;

	/** 槽位当前快捷键展示文案（纯展示配置，例如 "右键" / "Q" / "E" / "R"，C++ 逻辑不依赖此值） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot")
	FText KeyCapLabel;

	/** 该槽位下按等级解锁并自由切换装备的多个技能 */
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
	int32 UnlockLevel = 1;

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

	/** 需要盾牌且当前未装备盾牌 */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	bool bMissingRequiredShield = false;

	/** 当前为该技能选中的符文 ID（None = 原版技能） */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	FName SelectedRuneID;

	/** 当前选中符文的显示名（空 = 无符文） */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	FString SelectedRuneName;

	/** 当前选中符文是否正被穿戴的首饰战纹强化 */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	bool bSelectedRuneEmpowered = false;
};

/** 供 UI 展示的单个技能符文选项快照 */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FSkillRuneViewState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	FName RuneID;

	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	FText DisplayName;

	/** 当前生效描述（若被首饰强化则包含强化后效果，否则基础效果） */
	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	FText Description;

	/** 首饰强化后的描述（用于提示可强化方向） */
	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	FText EmpoweredDescription;

	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	int32 UnlockLevel = 1;

	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	bool bIsUnlocked = false;

	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	bool bIsSelected = false;

	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	bool bIsEmpoweredByJewelry = false;

	/** true = 「无符文（原版技能）」选项 */
	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	bool bIsNoneOption = false;
};
