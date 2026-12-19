#pragma once

#include "CoreMinimal.h"
#include "SkillSystemTypes.generated.h"

class UTexture2D;
class USkillModifier;
class UBuffLogicBase;

UENUM(BlueprintType)
enum class ESkillMechanic : uint8
{
	None UMETA(DisplayName="不限标签"),
	Projectile UMETA(DisplayName="投射"),
	Field UMETA(DisplayName="驻场"),
	Boon UMETA(DisplayName="增益"),
	Impact UMETA(DisplayName="震击"),
	Movement UMETA(DisplayName="位移")
};

inline FString SkillTagLabel(ESkillMechanic Tag)
{
	switch (Tag)
	{
	case ESkillMechanic::Projectile: return TEXT("[投射]");
	case ESkillMechanic::Field: return TEXT("[驻场]");
	case ESkillMechanic::Boon: return TEXT("[增益]");
	case ESkillMechanic::Impact: return TEXT("[震击]");
	case ESkillMechanic::Movement: return TEXT("[位移]");
	default: return {};
	}
}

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

	/** 解锁/学习该技能所需的人物等级（Lv.1 表示开局可学；避免 1 级点到高级技能） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill", meta = (DisplayName = "学习所需人物等级", ClampMin = "1"))
	int32 UnlockLevel = 1;
};

/** 单技能符文只读第一档。首饰战纹按标签、槽位和来源过滤，同名取最高档。 */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FWarRuneEntry
{
	GENERATED_BODY()

	/** 唯一 ID（英文，不要改，首饰实例与面板选择按它存） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune")
	FName RuneID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune")
	ESkillMechanic RequiredTag = ESkillMechanic::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune")
	bool bPassiveOnly = false;

	/** 施放时施加给自身的增益，时长和数值由当前档的 CastBuffDuration / CastBuffValue 控制。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune")
	TSubclassOf<UBuffLogicBase> CastBuff;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune")
	FText DisplayName;

	/** 基础效果描述（技能符文默认效果 / 通用战纹效果） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "基础效果描述", MultiLine = "true"))
	FText DescLv1;

	/** 暗金首饰描述 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "暗金战纹描述", MultiLine = "true"))
	FText DescLv2;

	/** 技能符文所属技能 ID（> 0 为技能符文，忽略 SlotIndex；0 为首饰通用战纹） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "所属技能 ID（>0 为技能符文）"))
	int32 SkillID = 0;

	/** 首饰通用战纹作用的槽位（0 右键 1 Q 2 E 3 R；-1 = 所有技能） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "通用：槽位（-1 全部）"))
	int32 SlotIndex = -1;

	/** 技能符文的激活技能等级（3 或 6）；首饰战纹不使用 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "激活所需技能等级", ClampMin = "1"))
	int32 UnlockLevel = 3;

	/** 留空时调整技能蓝图自身的参数。指定时参数只写入本次独立创建的效果蓝图。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "施放效果蓝图（可选）"))
	TSubclassOf<USkillModifier> ModifierClass;

	/** 基础加成：施放时给变量加多少（变量名 → 值；布尔变量填非 0 = 打开） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "基础加成"))
	TMap<FName, float> BonusLv1;

	/** 强化后加成：填总量（不是增量）；留空 = 和基础一样 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune", meta = (DisplayName = "暗金战纹加成"))
	TMap<FName, float> BonusLv2;

	/** 首饰生成权重（仅首饰战纹使用；0 表示不进首饰池） */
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

	/** 阵地内冷却加速战纹是否作用于此槽位 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot", meta = (DisplayName = "受阵地冷却加速影响"))
	bool bFieldCooldownRecovery = false;

	/** 该槽位下按等级解锁并自由切换装备的多个技能 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Slot")
	TArray<FSkillUnlockEntry> Skills;
};

/** 供 UI 展示的单个技能符文快照（暗黑2 式：技能达到 3 / 6 级自动激活并同时生效） */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FSkillRuneViewState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	FName RuneID;

	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	FText Description;

	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	TSoftObjectPtr<UTexture2D> Icon;

	/** 激活所需技能等级（3 或 6） */
	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	int32 UnlockLevel = 3;

	/** 技能等级是否已达到激活门槛 */
	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	bool bIsUnlocked = false;

	/** 当前是否生效（等同 bIsUnlocked） */
	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	bool bIsSelected = false;

	/** true = 预留空槽（符文待设计） */
	UPROPERTY(BlueprintReadOnly, Category = "Rune")
	bool bIsPlaceholder = false;
};

/** 供 UI 展示的单个技能运行时快照 */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FSkillNodeViewState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	FString TagLabels;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	bool bTagEnhanced = false;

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

	/** 供 UI 展示的技能符文（固定按技能 3 / 6 级顺序） */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	TArray<FSkillRuneViewState> Runes;

	/** 当前技能等级（0 = 未学习） */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 Level = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 MaxLevel = 10;

	/** 当前是否满足学习条件（人物等级够且有可用技能点）或可升级 */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	bool bCanUpgrade = false;

	/** 人物等级是否已满足学习前置 */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	bool bMeetsUnlockLevel = false;

	/** 每级成长简要说明（如 "每级：伤害 +15%、固定伤害 +2"） */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	FString LevelBonusSummary;
};
