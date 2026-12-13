#pragma once

#include "CoreMinimal.h"
#include "SkillSystemTypes.generated.h"

class UTexture2D;

/** 单个技能的配置条目（用技能点永久学会，技能本身没有等级；强度来自所在槽位的精通等级） */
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

	/** 可选前置技能 ID（0 = 无前置；学会前置技能后才能学） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill")
	int32 PrerequisiteSkillID = 0;

	/** 开局就会（不花技能点） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill")
	bool bUnlockedByDefault = false;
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

	/** 所在槽位的精通等级（0 = 未精通） */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	int32 MasteryLevel = 0;

	/** 冷却已按槽位精通缩短 */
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

	/** 还没学会，并且现在就能学（技能点够、前置已学） */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	bool bCanLearn = false;

	/** 需要盾牌且当前未装备盾牌 */
	UPROPERTY(BlueprintReadOnly, Category = "Skill")
	bool bMissingRequiredShield = false;

};

/** 三选一里一张框要显示的内容（战纹三选一用；界面只认这个，不关心背后是什么） */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FSkillPickCardView
{
	GENERATED_BODY()

	/** 顶部小字，例如 "专属战纹    /    Q  跳斩" */
	UPROPERTY(BlueprintReadOnly, Category = "Pick")
	FText Category;

	UPROPERTY(BlueprintReadOnly, Category = "Pick")
	FText Title;

	UPROPERTY(BlueprintReadOnly, Category = "Pick")
	FText Description;

	/** 例如 "新战纹" / "强化   2 / 2" */
	UPROPERTY(BlueprintReadOnly, Category = "Pick")
	FText Tag;

	/** 选中时 Tag 换成这句，例如 "获得！" */
	UPROPERTY(BlueprintReadOnly, Category = "Pick")
	FText PickedTag;

	/** 红字提示，例如 "需在菜单把 Q 槽切换为 跳斩" */
	UPROPERTY(BlueprintReadOnly, Category = "Pick")
	FText Requirement;

	UPROPERTY(BlueprintReadOnly, Category = "Pick")
	FText Meta;

	UPROPERTY(BlueprintReadOnly, Category = "Pick")
	TSoftObjectPtr<UTexture2D> Icon;

	/** 图标缺省时显示的字 */
	UPROPERTY(BlueprintReadOnly, Category = "Pick")
	FText Fallback;

	/** 强化（不是第一次拿到） */
	UPROPERTY(BlueprintReadOnly, Category = "Pick")
	bool bUpgrade = false;
};
