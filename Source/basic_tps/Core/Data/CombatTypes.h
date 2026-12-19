#pragma once
#include "CoreMinimal.h"
#include "../Character/CombatCharacter.h"
#include "../TableData/BuffBaseVo.h"
#include "../TableData/SkillBaseVo.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "Data/ItemSystemTypes.h"
#include "CombatTypes.generated.h"

class UBuffLogicBase;
class ACombatCharacter;

 
/**
 * 角色属性 ID。与 ItemSystem 插件的 EItemAffixAttr 是同一套编号（统一属性 ID 表），
 * 装备汇总、随机词缀、角色/怪物表格的 Attributes 数组都按这套编号存放（数组第 i 位 = 属性 i+1）。
 * 详见《04_战斗属性与伤害公式_概念设计》。
 */
namespace AttributeEnum
{
	constexpr int8 HP = 1;                       // 生命
	constexpr int8 MP = 2;                       // 体力上限（英雄由四段体力区决定）
	constexpr int8 AttackLow = 3;                // 攻击力下限
	constexpr int8 AttackHigh = 4;               // 攻击力上限
	constexpr int8 Defence = 5;                  // 防御（护甲，只减物理）
	constexpr int8 Critical = 7;                 // 暴击率 %
	constexpr int8 Block = 8;                    // 格挡几率 %（暗黑2式被动格挡，只在盾牌，只对英雄受击生效，上限 75%）
	constexpr int8 Proficient = 9;               // 熟练（停用）
	constexpr int8 BluntHarm = 10;               // 停用（钝器/锐器只是武器类型标签，增伤统一走物理伤害 %）
	constexpr int8 SharpHarm = 11;               // 停用
	constexpr int8 PhysicalHarm = 12;            // 物理伤害 %（唯一的物理增伤）
	constexpr int8 LightningDefence = 13;        // 闪电抗性
	constexpr int8 ElementLightning = 14;        // 附加闪电伤害
	constexpr int8 ElementFire = 15;             // 附加火焰伤害
	constexpr int8 ElementIce = 16;              // 附加冰霜伤害
	constexpr int8 MoreMoney = 17;               // 金币获取 %
	constexpr int8 Puncture = 18;                // 穿刺（停用）
	constexpr int8 Stagger = 19;                 // 硬直力
	constexpr int8 WeaponDamagePercent = 20;     // 武器伤害强化 %（只作用于所在武器，已在装备汇总里结算）
	constexpr int8 DefencePercent = 21;          // 防御强化 %（只作用于所在装备，已在装备汇总里结算）
	constexpr int8 BlockPercent = 22;            // 格挡强化 %（只作用于所在装备，已在装备汇总里结算）
	constexpr int8 FireDefence = 23;             // 火焰抗性
	constexpr int8 IceDefence = 24;              // 冰霜抗性
	constexpr int8 CriticalDamage = 25;          // 暴击伤害 %（在基础 1.5 倍上相加）
	constexpr int8 FireHarm = 26;                // 停用（元素增伤统一走元素伤害 %）
	constexpr int8 IceHarm = 27;                 // 停用
	constexpr int8 LightningHarm = 28;           // 停用
	constexpr int8 ElementHarm = 29;             // 元素伤害 %（唯一的元素增伤，火、冰、电同时加）
	constexpr int8 AllResist = 30;               // 全元素抗性
	constexpr int8 StatusResist = 31;            // 状态抵抗 %
	constexpr int8 LifeOnHit = 32;               // 命中回血
	constexpr int8 LifeOnKill = 33;              // 击杀回血
	constexpr int8 StaminaRegenPercent = 34;     // 体力恢复速度 %
	constexpr int8 AttackStaminaCostReduce = 35; // 攻击体力消耗降低 %
	constexpr int8 JumpStaminaCostReduce = 36;   // 跳跃体力消耗降低 %（12-11 前是闪避）
	constexpr int8 VigorousCapacity = 37;        // 活力区容量 +
	constexpr int8 ExhaustedCapacityReduce = 38; // 无力区容量 −
	constexpr int8 FatiguePenaltyReduce = 39;    // 疲劳惩罚减轻 %
	constexpr int8 RageGainPercent = 40;         // 怒气获取 %
	constexpr int8 RageMax = 41;                 // 怒气上限 +
	constexpr int8 MagicFind = 42;               // 魔法物品找寻 %
	constexpr int8 PoisonOnHit = 43;             // 命中施毒几率 %（主要给怪物）
	constexpr int8 ArmorPenetration = 44;        // 破甲 %：只削减对方护甲，使其按 (1 − 破甲%) 生效（不再影响格挡/盾防）
	constexpr int8 Constitution = 45;            // 体质：1 点 = 体力条正常区（普通区）容量 +1
	constexpr int8 MAX = 48;
}

static_assert(AttributeEnum::HP == static_cast<int32>(EItemAffixAttr::HpMax), "属性 ID 表与 EItemAffixAttr 不一致");
static_assert(AttributeEnum::Critical == static_cast<int32>(EItemAffixAttr::Critical), "属性 ID 表与 EItemAffixAttr 不一致");
static_assert(AttributeEnum::Block == static_cast<int32>(EItemAffixAttr::Block), "属性 ID 表与 EItemAffixAttr 不一致");
static_assert(AttributeEnum::PhysicalHarm == static_cast<int32>(EItemAffixAttr::PhysicalHarm), "属性 ID 表与 EItemAffixAttr 不一致");
static_assert(AttributeEnum::IceDefence == static_cast<int32>(EItemAffixAttr::IceDefence), "属性 ID 表与 EItemAffixAttr 不一致");
static_assert(AttributeEnum::PoisonOnHit == static_cast<int32>(EItemAffixAttr::PoisonOnHit), "属性 ID 表与 EItemAffixAttr 不一致");
static_assert(AttributeEnum::ArmorPenetration == static_cast<int32>(EItemAffixAttr::ArmorPenetration), "属性 ID 表与 EItemAffixAttr 不一致");
static_assert(AttributeEnum::Constitution == static_cast<int32>(EItemAffixAttr::Constitution), "属性 ID 表与 EItemAffixAttr 不一致");
static_assert(AttributeEnum::MAX > static_cast<int32>(EItemAffixAttr::MAX), "AttributeEnum::MAX 必须大于 EItemAffixAttr::MAX");

/** 元素伤害下标（FCombatResult 的元素数组、状态效果用） */
namespace DamageElementEnum
{
	constexpr int32 Fire = 0;
	constexpr int32 Ice = 1;
	constexpr int32 Lightning = 2;
	constexpr int32 Count = 3;
}

/**
 * 技能表 EffectType：> 0 为伤害技能，同时决定伤害类型。
 * 技能倍率 % 和技能固定伤害在技能逻辑蓝图（SKLG）上配置：类默认值“技能倍率%”“技能固定伤害”，可用“设置技能倍率 / 设置技能固定伤害”按目标覆盖。
 */
namespace SkillEffectTypeEnum
{
	constexpr int8 None = 0;
	constexpr int8 Physical = 1;      // 物理，子类型跟随生效武器（钝器 / 锐器）
	constexpr int8 Fire = 2;          // 火焰
	constexpr int8 Ice = 3;           // 冰霜
	constexpr int8 Lightning = 4;     // 闪电
	constexpr int8 PhysicalBlunt = 5; // 物理，固定为钝器（盾击等）
	constexpr int8 PhysicalSharp = 6; // 物理，固定为锐器
	constexpr int8 Buff = -1;
	constexpr int8 DeBuff = -2;

	inline bool IsPhysical(int32 EffectType) { return EffectType == Physical || EffectType == PhysicalBlunt || EffectType == PhysicalSharp; }
	/** 元素技能返回 DamageElementEnum 下标，否则返回 -1 */
	inline int32 ToElementIndex(int32 EffectType)
	{
		switch (EffectType)
		{
		case Fire: return DamageElementEnum::Fire;
		case Ice: return DamageElementEnum::Ice;
		case Lightning: return DamageElementEnum::Lightning;
		default: return -1;
		}
	}
}
//
//  namespace BuffAttributeEnum {
// 	constexpr int8 INDEX_OFFSET = 100;
// 	constexpr int8 OnPoison = 1;
// 	constexpr int8 AddHP = 2;
// 	constexpr int8 AddPet = 3;
// 	constexpr int8 ExtraHarm = 4;
// 	constexpr int8 Dizzy = 5;
// 	constexpr int8 Hidden = 6;
// 	constexpr int8 ForceDizzy = 7;
// 	constexpr int8 HarmReducePercent = 8;
// 	constexpr int8 IgnoreArmor = 9;
// 	constexpr int8 ExtraHarmPercent = 10;
// 	constexpr int8 FinalAttackHarmPercent = 11;
// 	constexpr int8 DeathBlow = 12;
// 	constexpr int8 AddHpFromAttack = 13;
// 	constexpr int8 AddMpFromAttack = 14;
// 	constexpr int8 RemoveSkillCD = 15;
// 	constexpr int8 LessMPCost = 16;
// 	constexpr int8 EscapeToInitPos = 17;
//
// }

namespace SkillGroupTargetsEnum {
	constexpr int8 Selected = 0;
	constexpr int8 Teams = 1;

}

 

 


UENUM(BlueprintType)
enum class ECombatFaction : uint8
{
	Neutral = 0,
	Hero = 1,
	Monster = 2,
	Pet = 3,
	/** 技能与伤害按 Monster 结算；只是不参与骷髅等 Monster 的同伴呼叫 */
	Wild = 4
};

inline bool IsHeroSideFaction(ECombatFaction Faction)
{
	return Faction == ECombatFaction::Hero || Faction == ECombatFaction::Pet;
}

inline bool IsMonsterSideFaction(ECombatFaction Faction)
{
	return Faction == ECombatFaction::Monster || Faction == ECombatFaction::Wild;
}

inline bool AreCombatFactionsHostile(ECombatFaction A, ECombatFaction B)
{
	return (IsHeroSideFaction(A) && IsMonsterSideFaction(B))
		|| (IsMonsterSideFaction(A) && IsHeroSideFaction(B));
}

UENUM(BlueprintType)
enum class ESkillTargetType : uint8
{
	Self = 0,
	Friendly = 1,
	Enemy = 2
};

/**
 * 元素状态（C++ 只判定，蓝图按结果加 Buff）。值的含义：
 * 灼烧 = 每次扣血；冰缓 = 限速比例（1.0 = 冻结）；闪电 = 这一下打出的闪电伤害（要连锁就传给 TriggerLightningChain）；中毒 = 输出降低 %
 */
UENUM(BlueprintType)
enum class EElementProc : uint8
{
	Burn	UMETA(DisplayName = "灼烧"),
	Chill	UMETA(DisplayName = "冰缓"),
	Lightning	UMETA(DisplayName = "闪电"),
	Poison	UMETA(DisplayName = "中毒"),
	Count	UMETA(Hidden)
};

/** 伤害流水线的中间值：只在 C++ 里用，不进蓝图 */
struct FCombatCalcDetail
{
	static constexpr int32 ProcCount = static_cast<int32>(EElementProc::Count);

	float SkillMultiplier = 1.0f;					// 技能倍率（SKLG 技能倍率% / 100）
	int32 EncounterLevel = 1;						// 算护甲 K 用的区域等级
	int32 PhysType = 0;								// EWeaponPhysType
	bool bUseGearElements = true;					// 是否带装备附加元素伤害（取技能逻辑的勾选）
	float ElementRaw[DamageElementEnum::Count] = {};		// 减免前元素伤害
	float ElementResist[DamageElementEnum::Count] = {};	// 受击方有效抗性
	float PhysicalDamage = 0.0f;					// 减免后物理伤害
	float ElementDamage[DamageElementEnum::Count] = {};	// 减免后元素伤害
	float DamageValue = 0.0f;						// 浮点伤害，写回 FinalDamage 时取整
	int32 DamageBeforeCommit = 0;					// 扣血前的最终伤害
	bool bIsExtraDamage = false;					// 附加伤害（连锁、灼烧）不产怒气、不回血、不再触发状态
	int32 ExtraDamageElement = -1;					// 附加伤害的元素下标（DamageElementEnum，-1 表示无/物理）
	bool bBackstab = false;							// 英雄从怪物背后命中（伤害已乘背击倍率）
	float ArmorPenetration = 0.0f;					// 这一下总破甲（0～1）= 1 − (1 − 角色破甲)(1 − 技能破甲)；只削减护甲，不影响格挡/盾防
	float BlockReduction = 0.0f;					// 格挡减伤比例（英雄被动格挡 1.0，举盾怪 0.75），与破甲独立
	bool bBreakGuard = false;						// 破盾：命中举盾怪直接破防并忽略格挡；同时忽略英雄被动格挡
	bool bHeavyStagger = false;						// 高削韧打断：忽略普通韧性累计上限（PoiseHits），强行打断非霸体/非不可打断目标

	bool bProc[ProcCount] = {};
	float ProcDuration[ProcCount] = {};
	float ProcValue[ProcCount] = {};
};

USTRUCT(BlueprintType)
struct FCombatResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite)
	int32 Damage = 0;
	
	UPROPERTY(BlueprintReadWrite)
	int32 AttackPoint=0;
	
	UPROPERTY(BlueprintReadWrite)
	int32 DefencePoint=0;

	UPROPERTY(BlueprintReadWrite)
	bool bIsMiss = false;

	UPROPERTY(BlueprintReadWrite)
	bool bIsCritical = false;

	UPROPERTY(BlueprintReadWrite)
	bool bIsBlock = false;

	UPROPERTY(BlueprintReadWrite)
	bool bIsDeathBlow = false; // 是否触发了斩杀


	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ACombatCharacter* Attacker = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ACombatCharacter* Victim = nullptr;

 
	const FSkillBaseVo* SkillVo = nullptr;

	/** 本次命中的技能 ID（源自 SkillVo->ID，供蓝图 Buff/天赋按槽位通用判定） */
	UPROPERTY(BlueprintReadOnly)
	int32 SkillID = 0;
	 
	 
	 
	int SkillBaseHarm = 0; // 技能自带固定伤害（SKLG 技能固定伤害）

	 
	//这次伤害计算结束 给目标挂上去的  buff 持续时间>0，
	 
	 
 
	TArray<TObjectPtr<UBuffLogicBase>> OnDamageFinishBuffLogicArray;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 FinalDamage = 0; // 经过buff修改后的伤害；扣血后被截到目标剩余血量，等于真实伤害

	/** 流水线中间值（C++ 用） */
	FCombatCalcDetail Calc;

	bool GetElementProc(EElementProc Type, float& OutDuration, float& OutValue) const
	{
		const int32 i = static_cast<int32>(Type);
		if (i < 0 || i >= FCombatCalcDetail::ProcCount || !Calc.bProc[i]) { OutDuration = OutValue = 0.0f; return false; }
		OutDuration = Calc.ProcDuration[i];
		OutValue = Calc.ProcValue[i];
		return true;
	}
};
 

