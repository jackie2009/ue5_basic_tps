#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ItemSystemTypes.generated.h"

/** 装备槽位。数值与 Unity PropEquipEnum 保持一致（Finger2 = 第二个戒指位）。
 * 本作只有一把单手武器 + 盾：旧版的长柄（9）、远程（10）武器槽已删除，编号空着不复用。 */
UENUM(BlueprintType)
enum class EEquipSlot : uint8
{
	None = 0 UMETA(Hidden),
	Head = 1 UMETA(DisplayName = "头盔"),
	Body = 2 UMETA(DisplayName = "衣服"),
	Wrist = 3 UMETA(DisplayName = "手套"),
	Feet = 4 UMETA(DisplayName = "鞋子"),
	Finger1 = 5 UMETA(DisplayName = "戒指1"),
	Finger2 = 6 UMETA(DisplayName = "戒指2"),
	MainHand = 7 UMETA(DisplayName = "武器"),
	Neck = 8 UMETA(DisplayName = "项链"),
	SubHand = 11 UMETA(DisplayName = "盾牌"),
	Belt = 12 UMETA(DisplayName = "腰带"),
	MAX UMETA(Hidden)
};

// 首饰的被动栏存战纹 ID。两个戒指位共用同一底材。
inline constexpr EEquipSlot JewelrySlots[] = { EEquipSlot::Finger1, EEquipSlot::Finger2, EEquipSlot::Neck };

/** 道具品质（对应暗黑2与旧项目 quality 枚举） */
UENUM(BlueprintType)
enum class EItemQuality : uint8
{
	Normal = 0 UMETA(DisplayName = "普通"),
	Magic = 1 UMETA(DisplayName = "魔法"),
	Rare = 2 UMETA(DisplayName = "稀有"),
	Unique = 3 UMETA(DisplayName = "暗金"),
	Set = 4 UMETA(DisplayName = "套装")
};

/**
 * 统一属性 ID 表（随机词缀、装备固定属性、角色/怪物属性共用同一套编号）。
 * 沿用旧 Unity 项目 AttributeEnum 的编号；改名/改用途见《04_战斗属性与伤害公式_概念设计》第二节。
 * AffixKey = EquipType * 1000 + AttrID。游戏模块的 AttributeEnum 与本枚举数值必须一一对应。
 */
UENUM(BlueprintType)
enum class EItemAffixAttr : uint8
{
	None = 0 UMETA(Hidden),
	HpMax = 1 UMETA(DisplayName = "生命"),
	MpMax = 2 UMETA(DisplayName = "体力上限"),
	AttackLow = 3 UMETA(DisplayName = "攻击力下限"),
	AttackHigh = 4 UMETA(DisplayName = "攻击力上限"),
	Defence = 5 UMETA(DisplayName = "防御"),
	Critical = 7 UMETA(DisplayName = "暴击率%"),
	Block = 8 UMETA(DisplayName = "格挡几率%"),
	Proficient = 9 UMETA(DisplayName = "熟练（停用）"),
	BluntHarm = 10 UMETA(DisplayName = "钝器伤害（停用）"),     // 钝器/锐器只是武器类型标签，增伤统一走物理伤害%
	SharpHarm = 11 UMETA(DisplayName = "锐器伤害（停用）"),
	PhysicalHarm = 12 UMETA(DisplayName = "物理伤害%"),
	LightningDefence = 13 UMETA(DisplayName = "闪电抗性%"),
	ElementLightning = 14 UMETA(DisplayName = "附加闪电伤害"),
	ElementFire = 15 UMETA(DisplayName = "附加火焰伤害"),
	ElementIce = 16 UMETA(DisplayName = "附加冰霜伤害"),
	MoreMoney = 17 UMETA(DisplayName = "金币获取%"),
	Puncture = 18 UMETA(DisplayName = "穿刺（停用）"),
	Stagger = 19 UMETA(DisplayName = "硬直力"),
	WeaponDamagePercent = 20 UMETA(DisplayName = "武器伤害强化%"),
	DefencePercent = 21 UMETA(DisplayName = "防御强化%"),
	BlockPercent = 22 UMETA(DisplayName = "格挡强化%"),
	FireDefence = 23 UMETA(DisplayName = "火焰抗性%"),
	IceDefence = 24 UMETA(DisplayName = "冰霜抗性%"),
	CriticalDamage = 25 UMETA(DisplayName = "暴击伤害%"),
	FireHarm = 26 UMETA(DisplayName = "火焰伤害（停用）"),      // 元素增伤统一走元素伤害%
	IceHarm = 27 UMETA(DisplayName = "冰霜伤害（停用）"),
	LightningHarm = 28 UMETA(DisplayName = "闪电伤害（停用）"),
	ElementHarm = 29 UMETA(DisplayName = "元素伤害%"),
	AllResist = 30 UMETA(DisplayName = "全元素抗性%"),
	StatusResist = 31 UMETA(DisplayName = "状态抵抗%"),
	LifeOnHit = 32 UMETA(DisplayName = "命中回血"),
	LifeOnKill = 33 UMETA(DisplayName = "击杀回血"),
	StaminaRegenPercent = 34 UMETA(DisplayName = "体力恢复速度%"),
	AttackStaminaCostReduce = 35 UMETA(DisplayName = "攻击体力消耗降低%"),
	JumpStaminaCostReduce = 36 UMETA(DisplayName = "跳跃体力消耗降低%"),
	VigorousCapacity = 37 UMETA(DisplayName = "活力区容量"),
	ExhaustedCapacityReduce = 38 UMETA(DisplayName = "无力区容量缩减"),
	FatiguePenaltyReduce = 39 UMETA(DisplayName = "疲劳惩罚减轻%"),
	RageGainPercent = 40 UMETA(DisplayName = "怒气获取%"),
	RageMax = 41 UMETA(DisplayName = "怒气上限"),
	MagicFind = 42 UMETA(DisplayName = "魔法物品找寻%"),
	PoisonOnHit = 43 UMETA(DisplayName = "命中施毒几率%"),
	ArmorPenetration = 44 UMETA(DisplayName = "破甲%"),
	Constitution = 45 UMETA(DisplayName = "体质"),
	MAX UMETA(Hidden)
};

/** 武器的物理伤害子类型（ItemBase.csv 的 PhysType 列） */
UENUM(BlueprintType)
enum class EWeaponPhysType : uint8
{
	None = 0 UMETA(DisplayName = "无"),
	Blunt = 1 UMETA(DisplayName = "钝器"),
	Sharp = 2 UMETA(DisplayName = "锐器")
};

/** 随机词缀配置行（对应旧项目 RandomPropBaseVo，数据放在 Content/Data/RandomAffixes.json） */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FRandomAffixRow
{
	GENERATED_BODY()

	/** 唯一键 = EquipType * 1000 + AttrID */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Affix")
	int32 ID = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Affix")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Affix")
	bool bEnable = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Affix")
	bool bPercentData = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Affix")
	FString PreName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Affix")
	FString LastName;

	/** 9 档等级区间（0, 10, 20, ..., 80 级）的最小值 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Affix")
	TArray<int32> MinValues;

	/** 9 档等级区间（0, 10, 20, ..., 80 级）的最大值 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Affix")
	TArray<int32> MaxValues;

	int32 GetEquipType() const { return ID / 1000; }
	int32 GetAttrID() const { return ID % 1000; }
};

/** 道具配置行（对应 Unity PropBaseVo 的子集）。可直接作为 DataTable 行结构导入同一份 CSV。 */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FItemBaseRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 ID = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FString Name;

	/** 佩戴类型，数值同 EEquipSlot（戒指为 5，可放 Finger1/Finger2）；0 = 非装备 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 EquipType = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 Level = 0;

	/** 防御 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 Ac = 0;

	/** 最低攻击 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 Dc = 0;

	/** 最高攻击 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 Dc2 = 0;

	/** 格挡 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 Block = 0;

	/** 武器的物理伤害子类型：0 = 无，1 = 钝器，2 = 锐器（见 EWeaponPhysType） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 PhysType = 0;

	/** 背包占格宽 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 CellSizeX = 1;

	/** 背包占格高 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 CellSizeY = 1;

	/** 图标路径（相对 ItemSystem Content 目录的 PNG）。以后改为导入的贴图资源时，换成 TSoftObjectPtr<UTexture2D>。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FString Icon;

	/** 外显 Avatar 资产名或相对路径（武器与盾牌均从 /Game/Items/Weapons/RT_Resources 加载，例：BP_Sword_01 / BP_Shield_01） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FString Avatar;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FString Desc;

	/** 最低品质（0=白，1=蓝，2=黄，3=暗金/橙） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Loot")
	int32 QualityMin = 0;

	/** 暗金/高品质随机词缀数值缩放百分比（默认 100，暗金常用 150） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Loot")
	int32 HiQualityScale = 100;

	/** 固定额外属性列表（X = AttrID，Y = Value），暗金或特殊装备自带 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Loot")
	TArray<FIntPoint> ExtraAttributes;

	/** 动态装备池内的相对掉落权重（默认 100） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Loot")
	int32 DropWeight = 100;

	/** 是否允许进入通用动态装备池（Boss 专属暗金/任务品填 false） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item|Loot")
	bool bCanWorldDrop = true;

	/** 是否为双手武器（仅对主手武器有效；穿戴时占用副手盾牌位） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	bool bTwoHanded = false;

	FIntPoint GetCellSize() const { return FIntPoint(FMath::Max(1, CellSizeX), FMath::Max(1, CellSizeY)); }
	bool IsWeapon() const { return EquipType == static_cast<int32>(EEquipSlot::MainHand); }
	bool IsTwoHandedWeapon() const { return IsWeapon() && bTwoHanded; }
	bool IsShield() const { return EquipType == static_cast<int32>(EEquipSlot::SubHand); }
	bool IsEquipment() const { return EquipType > 0; }
};

/** 道具实例（对应 Unity PropInstVo 的子集）。值类型，方便存档。 */
USTRUCT(BlueprintType)
struct BASIC_TPS_API FItemInstance
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FGuid InstanceId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 BaseID = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 Quality = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 Durability = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 Count = 1;

	/** 随机词缀与额外属性（Key = EquipType * 1000 + AttrID, Value = 数值） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	TMap<int32, int32> DynamicAttributes;

	/** 首饰存战纹 ID，其他装备存独立被动 ID。生成后随物品实例移动。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	TArray<FName> PassiveIDs;

	bool IsValid() const { return BaseID > 0 && InstanceId.IsValid(); }
	bool HasAffixes() const { return DynamicAttributes.Num() > 0; }
	int32 GetDynamicAttr(int32 EquipType, int32 AttrID) const
	{
		const int32* Found = DynamicAttributes.Find(EquipType * 1000 + AttrID);
		return Found ? *Found : 0;
	}
	void Reset() { *this = FItemInstance(); }
};
