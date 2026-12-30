#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Data/ItemSystemTypes.h"
#include "ShopSubsystem.generated.h"

class APlayerController;
class UInventoryGridComponent;
class UEquipmentComponent;
class UItemDatabaseSubsystem;

/** 营地商人种类 */
UENUM(BlueprintType)
enum class EShopType : uint8
{
	Potion UMETA(DisplayName = "药水商人"),
	Blacksmith UMETA(DisplayName = "铁匠"),
	Gamble UMETA(DisplayName = "赌博商人"),
	Count UMETA(Hidden)
};

/** 一件货 */
struct FShopOffer
{
	FItemInstance Item;
	int32 Price = 0;
	bool bBuyback = false; // 玩家卖掉的，可按出售价买回
};

enum class EShopBuyResult : uint8
{
	Ok,
	NoGold,
	BagFull,
	PotionFull,
	Invalid
};

/**
 * 营地商人的货和买卖规则（对应 Unity TalkLogic 商店部分 + EquipmentShopStock）。
 * - 药水商人：只卖治疗药水，买了直接加到英雄的血瓶数（上限 3），不进背包。
 * - 铁匠：武器 + 防具，按“进货间隔”定时换一批；每件货按身上同部位装备分“差 / 相当 / 好”三档抽（Unity 68/25/7）。
 *   只卖道具表里能世界掉落的底材（现在就是第一章三关的那些）。
 * - 赌博商人：列出全部可掉落底材（白色样子），买下才随机出魔法 / 稀有 / 暗金。
 * 所有商人都收购装备；卖掉的东西在离开营地前可以按出售价买回。
 * 货存在 GameInstance 里，切关卡不丢，不存档。
 */
UCLASS()
class BASIC_TPS_API UShopSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UShopSubsystem* Get(const UObject* WorldContext);

	/** 当前货（铁匠到时间会先自动进货）。回购的东西排在后面 */
	const TArray<FShopOffer>& GetOffers(EShopType Type);

	/** 按道具实例 ID 买一件；OutBought = 实际到手的东西（赌博买到的品质在这里看） */
	EShopBuyResult Buy(EShopType Type, const FGuid& InstanceId, APlayerController* PC, FItemInstance* OutBought = nullptr);

	/** 卖一件（调用方已经把它从背包 / 手上拿走）。返回得到的金币；不收的东西返回 -1 */
	int32 Sell(EShopType Type, const FItemInstance& Item, UInventoryGridComponent* Bag);

	bool CanSell(const FItemInstance& Item) const;
	int32 GetItemValue(const FItemInstance& Item) const;
	int32 GetSellPrice(const FItemInstance& Item) const;
	int32 GetGamblePrice(int32 BaseID) const;

	/** 铁匠离下次进货还有几秒 */
	float GetRestockRemaining() const;

	/** 该商人当前允许上架的最高底材等级（随角色等级解锁，避免早期越级买/赌高档底材） */
	int32 GetMaxShopItemLevel(EShopType Type) const;

	bool IsPotionItem(int32 BaseID) const;
	bool IsHearthstoneItem(int32 BaseID) const;

	/** 某个商人的货变了（买走、卖进、进货） */
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnShopChanged, EShopType);
	FOnShopChanged OnShopChanged;

	static FString GetBuyResultText(EShopBuyResult Result);

private:
	void HandlePreLoadMap(const FString& MapName);
	void RefreshBlacksmithIfDue();
	void RebuildBlacksmith();
	void EnsureStaticStock(EShopType Type);
	FShopOffer* FindOffer(EShopType Type, const FGuid& InstanceId, int32& OutIndex);
	void ComposeOffers(EShopType Type);

	/** 铁匠：给一个部位抽一件，按和身上装备比的档位挑 */
	bool RollBlacksmithOffer(int32 EquipType, int32 MaxBaseLevel, const UEquipmentComponent* Equipment, TSet<int64>& Used, FItemInstance& Out);
	int32 GetHeroLevel() const;
	float ScoreItem(const FItemInstance& Item) const;
	int32 PickWeighted(const TArray<int32>& Weights);

	UItemDatabaseSubsystem* GetDB() const;

	/** 下标 = EShopType（3 个商人）。各商人自己的货（不含回购） */
	TArray<FShopOffer> Stock[3];
	/** 各商人的回购 */
	TArray<FShopOffer> Buyback[3];
	/** 给界面用：货 + 回购 */
	TArray<FShopOffer> Composed[3];

	double LastRestockTime = -1.0;
	int32 CachedBlacksmithMaxLevel = -1;
	int32 CachedGambleMaxLevel = -1;
	FRandomStream Rng;
	FDelegateHandle PreLoadMapHandle;
};
