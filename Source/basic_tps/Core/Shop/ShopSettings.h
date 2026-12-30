#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ShopSettings.generated.h"

/**
 * 营地商人（Project Settings > Game > Shop）。
 * 三个商人：药水商人（只卖治疗药水）、铁匠（武器 + 防具，定时进货）、赌博商人（暗黑2 基德式，买下才知道品质）。
 * 所有商人都收购玩家的装备。价格都按底材等级、部位、品质算，不在道具表里配价格列。
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Shop"))
class BASIC_TPS_API UShopSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// ---- 价格：价值 =（基础价 + 等级 × 每级价）× 部位系数 × 品质倍率

	UPROPERTY(Config, EditAnywhere, Category = "Price", meta = (DisplayName = "基础价"))
	int32 BasePrice = 30;

	UPROPERTY(Config, EditAnywhere, Category = "Price", meta = (DisplayName = "每级价"))
	int32 PricePerLevel = 12;

	/** 部位系数（武器、衣服贵一些）；没列出的部位 = 1 */
	UPROPERTY(Config, EditAnywhere, Category = "Price", meta = (DisplayName = "部位系数（EquipType → 系数）"))
	TMap<int32, float> SlotPriceScale = { {7, 1.2f}, {2, 1.2f}, {11, 1.0f}, {1, 0.8f}, {3, 0.8f}, {4, 0.8f}, {12, 0.8f}, {5, 1.0f}, {8, 1.2f} };

	/** 品质倍率，下标 = 品质（普通 / 魔法 / 稀有 / 暗金 / 套装） */
	UPROPERTY(Config, EditAnywhere, Category = "Price", meta = (DisplayName = "品质倍率"))
	TArray<float> QualityPriceScale = { 1.0f, 2.5f, 6.0f, 10.0f, 10.0f };

	/** 卖给商人 = 价值 × 这个比例 */
	UPROPERTY(Config, EditAnywhere, Category = "Price", meta = (DisplayName = "出售比例", ClampMin = "0.0", ClampMax = "1.0"))
	float SellRatio = 0.2f;

	/** 卖掉的东西可以原价（出售价）买回来；离开营地清空。每个商人最多记几件 */
	UPROPERTY(Config, EditAnywhere, Category = "Price", meta = (DisplayName = "回购最多几件", ClampMin = "0"))
	int32 MaxBuyback = 8;

	// ---- 药水商人

	/** 药水商人卖的道具（ItemBase.csv 里的药水行，EquipType 0） */
	UPROPERTY(Config, EditAnywhere, Category = "Potion", meta = (DisplayName = "药水道具 ID"))
	int32 PotionItemID = 90001;

	UPROPERTY(Config, EditAnywhere, Category = "Potion", meta = (DisplayName = "药水单价", ClampMin = "0"))
	int32 PotionPrice = 40;

	/** 药水商人卖的回城石道具（ItemBase.csv 里的回城石行，EquipType 0） */
	UPROPERTY(Config, EditAnywhere, Category = "Potion", meta = (DisplayName = "回城石道具 ID"))
	int32 HearthstoneItemID = 90002;

	UPROPERTY(Config, EditAnywhere, Category = "Potion", meta = (DisplayName = "回城石单价", ClampMin = "0"))
	int32 HearthstonePrice = 80;

	UPROPERTY(Config, EditAnywhere, Category = "Potion", meta = (DisplayName = "回城石可用次数", ClampMin = "1"))
	int32 HearthstoneMaxUses = 10;

	// ---- 铁匠

	/** 多少秒自动进一次新货（游戏开着就计时，和 Unity 版一样 10 分钟） */
	UPROPERTY(Config, EditAnywhere, Category = "Blacksmith", meta = (DisplayName = "进货间隔（秒）", ClampMin = "10"))
	float RestockSeconds = 600.f;

	UPROPERTY(Config, EditAnywhere, Category = "Blacksmith", meta = (DisplayName = "武器件数", ClampMin = "0"))
	int32 WeaponOfferCount = 4;

	/** 防具：衣服 / 头盔 / 手套 / 鞋子 / 腰带 / 盾牌 轮流 */
	UPROPERTY(Config, EditAnywhere, Category = "Blacksmith", meta = (DisplayName = "防具件数", ClampMin = "0"))
	int32 ArmorOfferCount = 8;

	/** 每件货的候选品质权重（普通 / 魔法 / 稀有 / 暗金）。铁匠不出暗金 */
	UPROPERTY(Config, EditAnywhere, Category = "Blacksmith", meta = (DisplayName = "候选品质权重"))
	TArray<int32> OfferQualityWeights = { 45, 38, 17, 0 };

	/** 每件货相对身上同部位装备：比身上差 / 差不多 / 比身上好 的权重（Unity 版 68 / 25 / 7） */
	UPROPERTY(Config, EditAnywhere, Category = "Blacksmith", meta = (DisplayName = "差 / 相当 / 好 权重"))
	TArray<int32> BandWeights = { 68, 25, 7 };

	/** 评分相差在这个比例内算“差不多” */
	UPROPERTY(Config, EditAnywhere, Category = "Blacksmith", meta = (DisplayName = "相当的范围", ClampMin = "0.0"))
	float SimilarMargin = 0.06f;

	/** 铁匠只进货“底材等级 <= 角色等级 + 此偏移”的装备（Lv.1~5 只出 T1，Lv.6+ 解锁 T2） */
	UPROPERTY(Config, EditAnywhere, Category = "Blacksmith", meta = (DisplayName = "可进货底材等级偏移"))
	int32 BlacksmithLevelOffset = 5;

	// ---- 赌博商人

	/** 赌博价 = 白色价值 × 这个倍数 */
	UPROPERTY(Config, EditAnywhere, Category = "Gamble", meta = (DisplayName = "赌博价倍数", ClampMin = "0.0"))
	float GamblePriceScale = 9.0f;

	/** 赌博只上架“底材等级 <= 角色等级 + 此偏移”的底材（Lv.1~5 只出 T1，Lv.6+ 解锁 T2 与首饰） */
	UPROPERTY(Config, EditAnywhere, Category = "Gamble", meta = (DisplayName = "可赌底材等级偏移"))
	int32 GambleLevelOffset = 5;

	/** 买下后的品质权重（普通 / 魔法 / 稀有 / 暗金）。不出白色 */
	UPROPERTY(Config, EditAnywhere, Category = "Gamble", meta = (DisplayName = "赌出品质权重"))
	TArray<int32> GambleQualityWeights = { 0, 88, 11, 1 };

	// ---- 交互

	/** 离 NPC 多近能按 F 交易（厘米） */
	UPROPERTY(Config, EditAnywhere, Category = "Npc", meta = (DisplayName = "交互距离", ClampMin = "50"))
	float InteractRadius = 260.f;

	/** 交易界面开着走远到这个距离自动关掉 */
	UPROPERTY(Config, EditAnywhere, Category = "Npc", meta = (DisplayName = "走开自动关闭距离", ClampMin = "100"))
	float CloseDistance = 450.f;
};
