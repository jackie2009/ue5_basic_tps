#include "basic_tps/Core/Shop/ShopSubsystem.h"

#include "Data/ItemDatabaseSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Equipment/EquipmentComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Inventory/InventoryGridComponent.h"
#include "UObject/UObjectGlobals.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/CharacterLevel/CharacterLevelSubsystem.h"
#include "basic_tps/Core/Shop/ShopSettings.h"

namespace ShopInternal
{
	/** 铁匠卖的部位：武器一组，防具一组（轮流抽） */
	const int32 WeaponTypes[] = { static_cast<int32>(EEquipSlot::MainHand) };
	const int32 ArmorTypes[] = {
		static_cast<int32>(EEquipSlot::Body), static_cast<int32>(EEquipSlot::Head), static_cast<int32>(EEquipSlot::Wrist),
		static_cast<int32>(EEquipSlot::Feet), static_cast<int32>(EEquipSlot::Belt), static_cast<int32>(EEquipSlot::SubHand) };

	/** 每件货抽多少个候选再按档位挑（Unity CandidatesPerOffer） */
	constexpr int32 CandidatesPerOffer = 40;
	/** 每条随机词缀给评分加的比例 */
	constexpr float AffixScoreBonus = 0.12f;

	/** 显示顺序：武器、盾、衣服、头、手、脚、腰、戒指、项链 */
	int32 SlotOrder(int32 EquipType)
	{
		static const int32 Order[] = { 7, 11, 2, 1, 3, 4, 12, 5, 6, 8 };
		for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(Order)); ++i)
		{
			if (Order[i] == EquipType) return i;
		}
		return 99;
	}

	int32 Idx(EShopType Type) { return static_cast<int32>(Type); }
}

void UShopSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Rng.GenerateNewSeed();
	PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UShopSubsystem::HandlePreLoadMap);
}

void UShopSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
	PreLoadMapHandle.Reset();
	Super::Deinitialize();
}

UShopSubsystem* UShopSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UShopSubsystem>() : nullptr;
}

UItemDatabaseSubsystem* UShopSubsystem::GetDB() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UItemDatabaseSubsystem>() : nullptr;
}

void UShopSubsystem::HandlePreLoadMap(const FString& MapName)
{
	// 回购只在这次逛营地时有效（Unity 回城清空回购）
	for (int32 i = 0; i < static_cast<int32>(EShopType::Count); ++i)
	{
		if (Buyback[i].Num() > 0)
		{
			Buyback[i].Reset();
			ComposeOffers(static_cast<EShopType>(i));
		}
	}
}

bool UShopSubsystem::IsPotionItem(int32 BaseID) const
{
	return BaseID > 0 && BaseID == GetDefault<UShopSettings>()->PotionItemID;
}

bool UShopSubsystem::IsHearthstoneItem(int32 BaseID) const
{
	return BaseID > 0 && BaseID == GetDefault<UShopSettings>()->HearthstoneItemID;
}

FString UShopSubsystem::GetBuyResultText(EShopBuyResult Result)
{
	switch (Result)
	{
	case EShopBuyResult::NoGold: return TEXT("金币不够");
	case EShopBuyResult::BagFull: return TEXT("背包放不下");
	case EShopBuyResult::PotionFull: return TEXT("药水已经带满了");
	case EShopBuyResult::Invalid: return TEXT("买不了");
	default: return FString();
	}
}

// ---------------------------------------------------------------- 价格

int32 UShopSubsystem::GetItemValue(const FItemInstance& Item) const
{
	const UShopSettings* S = GetDefault<UShopSettings>();
	if (IsPotionItem(Item.BaseID)) return S->PotionPrice;
	if (IsHearthstoneItem(Item.BaseID)) return S->HearthstonePrice;
	const UItemDatabaseSubsystem* DB = GetDB();
	const FItemBaseRow* Row = DB ? DB->Find(Item.BaseID) : nullptr;
	if (!Row || !Row->IsEquipment()) return 0;

	const float* SlotScale = S->SlotPriceScale.Find(Row->EquipType);
	const float QualityScale = S->QualityPriceScale.IsValidIndex(Item.Quality) ? S->QualityPriceScale[Item.Quality]
		: (S->QualityPriceScale.Num() > 0 ? S->QualityPriceScale.Last() : 1.f);
	const float Value = (S->BasePrice + Row->Level * S->PricePerLevel) * (SlotScale ? *SlotScale : 1.f) * QualityScale;
	return FMath::Max(1, FMath::RoundToInt(Value));
}

int32 UShopSubsystem::GetSellPrice(const FItemInstance& Item) const
{
	return CanSell(Item) ? FMath::Max(1, FMath::RoundToInt(GetItemValue(Item) * GetDefault<UShopSettings>()->SellRatio)) : 0;
}

int32 UShopSubsystem::GetGamblePrice(int32 BaseID) const
{
	FItemInstance White;
	White.BaseID = BaseID;
	White.Quality = 0;
	return FMath::Max(1, FMath::RoundToInt(GetItemValue(White) * GetDefault<UShopSettings>()->GamblePriceScale));
}

bool UShopSubsystem::CanSell(const FItemInstance& Item) const
{
	const UItemDatabaseSubsystem* DB = GetDB();
	const FItemBaseRow* Row = DB ? DB->Find(Item.BaseID) : nullptr;
	return Item.IsValid() && Row && Row->IsEquipment();
}

// ---------------------------------------------------------------- 货

const TArray<FShopOffer>& UShopSubsystem::GetOffers(EShopType Type)
{
	if (Type == EShopType::Blacksmith)
	{
		RefreshBlacksmithIfDue();
	}
	else
	{
		EnsureStaticStock(Type);
	}
	return Composed[ShopInternal::Idx(Type)];
}

float UShopSubsystem::GetRestockRemaining() const
{
	if (LastRestockTime < 0.0) return 0.f;
	const double Elapsed = FPlatformTime::Seconds() - LastRestockTime;
	return FMath::Max(0.f, static_cast<float>(GetDefault<UShopSettings>()->RestockSeconds - Elapsed));
}

int32 UShopSubsystem::GetHeroLevel() const
{
	const UGameInstance* GI = GetGameInstance();
	const APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;
	const ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	const UCharacterLevelSubsystem* LevelSub = LP ? LP->GetSubsystem<UCharacterLevelSubsystem>() : nullptr;
	return LevelSub ? FMath::Max(1, LevelSub->GetCurrentLevel()) : 1;
}

int32 UShopSubsystem::GetMaxShopItemLevel(EShopType Type) const
{
	const UShopSettings* S = GetDefault<UShopSettings>();
	const int32 HeroLv = GetHeroLevel();
	if (Type == EShopType::Blacksmith)
	{
		return FMath::Max(1, HeroLv + S->BlacksmithLevelOffset);
	}
	if (Type == EShopType::Gamble)
	{
		return FMath::Max(1, HeroLv + S->GambleLevelOffset);
	}
	return MAX_int32;
}

void UShopSubsystem::RefreshBlacksmithIfDue()
{
	const int32 MaxLv = GetMaxShopItemLevel(EShopType::Blacksmith);
	if (LastRestockTime < 0.0 || GetRestockRemaining() <= 0.f || CachedBlacksmithMaxLevel != MaxLv)
	{
		RebuildBlacksmith();
	}
}

void UShopSubsystem::ComposeOffers(EShopType Type)
{
	const int32 I = ShopInternal::Idx(Type);
	Composed[I] = Stock[I];
	Composed[I].Append(Buyback[I]);
	OnShopChanged.Broadcast(Type);
}

void UShopSubsystem::EnsureStaticStock(EShopType Type)
{
	const int32 I = ShopInternal::Idx(Type);
	UItemDatabaseSubsystem* DB = GetDB();
	if (!DB) return;
	const UShopSettings* S = GetDefault<UShopSettings>();

	if (Type == EShopType::Potion)
	{
		if (Stock[I].Num() > 0) return;
		FShopOffer PotionOffer;
		PotionOffer.Item = DB->CreateInstance(S->PotionItemID);
		PotionOffer.Price = S->PotionPrice;
		if (PotionOffer.Item.IsValid())
		{
			Stock[I].Add(PotionOffer);
		}
		FShopOffer HearthOffer;
		HearthOffer.Item = DB->CreateInstance(S->HearthstoneItemID);
		if (HearthOffer.Item.IsValid())
		{
			HearthOffer.Item.Count = FMath::Max(1, S->HearthstoneMaxUses);
			HearthOffer.Price = S->HearthstonePrice;
			Stock[I].Add(HearthOffer);
		}
	}
	else if (Type == EShopType::Gamble)
	{
		const int32 MaxBaseLevel = GetMaxShopItemLevel(EShopType::Gamble);
		if (Stock[I].Num() > 0 && CachedGambleMaxLevel == MaxBaseLevel) return;
		Stock[I].Reset();
		CachedGambleMaxLevel = MaxBaseLevel;

		// 只上架“底材等级 <= 当前允许等级”的可世界掉落装备底材，避免早期越级赌出高档底材
		TArray<const FItemBaseRow*> Bases;
		int32 LowestDropLevel = MAX_int32;
		for (const TPair<int32, FItemBaseRow>& Pair : DB->GetAllRows())
		{
			if (!Pair.Value.IsEquipment() || !Pair.Value.bCanWorldDrop) continue;
			LowestDropLevel = FMath::Min(LowestDropLevel, Pair.Value.Level);
			if (Pair.Value.Level <= MaxBaseLevel)
			{
				Bases.Add(&Pair.Value);
			}
		}
		// 兜底：若配置偏移过小导致货架为空，则退回上架最低档底材
		if (Bases.IsEmpty() && LowestDropLevel < MAX_int32)
		{
			for (const TPair<int32, FItemBaseRow>& Pair : DB->GetAllRows())
			{
				if (Pair.Value.IsEquipment() && Pair.Value.bCanWorldDrop && Pair.Value.Level <= LowestDropLevel)
				{
					Bases.Add(&Pair.Value);
				}
			}
		}
		Bases.Sort([](const FItemBaseRow& A, const FItemBaseRow& B)
		{
			const int32 OA = ShopInternal::SlotOrder(A.EquipType), OB = ShopInternal::SlotOrder(B.EquipType);
			return OA != OB ? OA < OB : (A.Level != B.Level ? A.Level < B.Level : A.ID < B.ID);
		});
		for (const FItemBaseRow* Row : Bases)
		{
			FShopOffer Offer;
			Offer.Item = DB->CreateInstance(Row->ID);
			Offer.Item.Quality = 0; // 看起来都是白色；买下才定品质
			Offer.Item.DynamicAttributes.Reset();
			Offer.Item.PassiveIDs.Reset();
			Offer.Price = GetGamblePrice(Row->ID);
			if (Offer.Item.IsValid())
			{
				Stock[I].Add(Offer);
			}
		}
	}
	ComposeOffers(Type);
}

int32 UShopSubsystem::PickWeighted(const TArray<int32>& Weights)
{
	int32 Total = 0;
	for (const int32 W : Weights) Total += FMath::Max(0, W);
	if (Total <= 0) return 0;
	int32 Roll = Rng.RandRange(0, Total - 1);
	for (int32 i = 0; i < Weights.Num(); ++i)
	{
		Roll -= FMath::Max(0, Weights[i]);
		if (Roll < 0) return i;
	}
	return Weights.Num() - 1;
}

float UShopSubsystem::ScoreItem(const FItemInstance& Item) const
{
	const UItemDatabaseSubsystem* DB = GetDB();
	const FItemBaseRow* Row = DB ? DB->Find(Item.BaseID) : nullptr;
	if (!Row) return 0.f;
	float Base;
	if (Row->IsWeapon())
	{
		const int32 Pct = Item.GetDynamicAttr(Row->EquipType, static_cast<int32>(EItemAffixAttr::WeaponDamagePercent));
		Base = (Row->Dc + Row->Dc2) * 0.5f * (1.f + Pct / 100.f);
	}
	else
	{
		const int32 Pct = Item.GetDynamicAttr(Row->EquipType, static_cast<int32>(EItemAffixAttr::DefencePercent));
		Base = Row->Ac * (1.f + Pct / 100.f) + Row->Block * 0.5f;
	}
	return FMath::Max(1.f, Base) * (1.f + ShopInternal::AffixScoreBonus * Item.DynamicAttributes.Num());
}

bool UShopSubsystem::RollBlacksmithOffer(int32 EquipType, int32 MaxBaseLevel, const UEquipmentComponent* Equipment, TSet<int64>& Used, FItemInstance& Out)
{
	UItemDatabaseSubsystem* DB = GetDB();
	if (!DB) return false;
	const UShopSettings* S = GetDefault<UShopSettings>();

	TArray<const FItemBaseRow*> Bases;
	for (const TPair<int32, FItemBaseRow>& Pair : DB->GetAllRows())
	{
		if (Pair.Value.EquipType == EquipType && Pair.Value.bCanWorldDrop && Pair.Value.Level <= MaxBaseLevel)
		{
			Bases.Add(&Pair.Value);
		}
	}
	if (Bases.Num() == 0) return false;

	// 参照物：身上同部位的装备；空着就拿这个部位最低档的白色底材比
	FItemInstance Reference = Equipment ? Equipment->GetItem(static_cast<EEquipSlot>(EquipType)) : FItemInstance();
	if (!Reference.IsValid())
	{
		const FItemBaseRow* Lowest = Bases[0];
		for (const FItemBaseRow* Row : Bases)
		{
			if (Row->Level < Lowest->Level) Lowest = Row;
		}
		Reference.BaseID = Lowest->ID;
		Reference.Quality = 0;
	}
	const float RefScore = ScoreItem(Reference);

	TArray<FItemInstance> Buckets[3]; // 差 / 相当 / 好
	for (int32 Attempt = 0; Attempt < ShopInternal::CandidatesPerOffer; ++Attempt)
	{
		const FItemBaseRow* Row = Bases[Rng.RandRange(0, Bases.Num() - 1)];
		const int32 Quality = PickWeighted(S->OfferQualityWeights);
		const int64 Key = static_cast<int64>(Row->ID) * 10 + FMath::Max(Quality, Row->QualityMin);
		if (Used.Contains(Key)) continue;
		FItemInstance Candidate = DB->CreateInstanceWithQuality(Row->ID, Quality);
		if (!Candidate.IsValid()) continue;
		const float Ratio = RefScore > KINDA_SMALL_NUMBER ? ScoreItem(Candidate) / RefScore : 1.f;
		const int32 Band = Ratio > 1.f + S->SimilarMargin ? 2 : (Ratio >= 1.f - S->SimilarMargin ? 1 : 0);
		Buckets[Band].Add(MoveTemp(Candidate));
	}

	// 抽到的档位没有货就往“差”的方向退，不白送好东西（Unity 同款）
	const int32 Wanted = PickWeighted(S->BandWeights);
	const int32 Orders[3][3] = { { 0, 1, 2 }, { 1, 0, 2 }, { 2, 1, 0 } };
	for (const int32 B : Orders[FMath::Clamp(Wanted, 0, 2)])
	{
		if (Buckets[B].Num() == 0) continue;
		Out = Buckets[B][Rng.RandRange(0, Buckets[B].Num() - 1)];
		Used.Add(static_cast<int64>(Out.BaseID) * 10 + Out.Quality);
		return true;
	}
	return false;
}

void UShopSubsystem::RebuildBlacksmith()
{
	LastRestockTime = FPlatformTime::Seconds();
	const int32 MaxBaseLevel = GetMaxShopItemLevel(EShopType::Blacksmith);
	CachedBlacksmithMaxLevel = MaxBaseLevel;
	const int32 I = ShopInternal::Idx(EShopType::Blacksmith);
	Stock[I].Reset();

	const UGameInstance* GI = GetGameInstance();
	const APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;
	const UEquipmentComponent* Equipment = PC ? PC->FindComponentByClass<UEquipmentComponent>() : nullptr;
	const UShopSettings* S = GetDefault<UShopSettings>();

	TSet<int64> Used;
	TArray<FItemInstance> Items;
	auto RollGroup = [&](const int32* Types, int32 TypeCount, int32 Count)
	{
		const int32 Start = Rng.RandRange(0, TypeCount - 1);
		for (int32 n = 0; n < Count; ++n)
		{
			FItemInstance Item;
			if (RollBlacksmithOffer(Types[(Start + n) % TypeCount], MaxBaseLevel, Equipment, Used, Item))
			{
				Items.Add(MoveTemp(Item));
			}
		}
	};
	RollGroup(ShopInternal::WeaponTypes, static_cast<int32>(UE_ARRAY_COUNT(ShopInternal::WeaponTypes)), S->WeaponOfferCount);
	RollGroup(ShopInternal::ArmorTypes, static_cast<int32>(UE_ARRAY_COUNT(ShopInternal::ArmorTypes)), S->ArmorOfferCount);

	const UItemDatabaseSubsystem* DB = GetDB();
	Items.Sort([DB](const FItemInstance& A, const FItemInstance& B)
	{
		const FItemBaseRow* RA = DB ? DB->Find(A.BaseID) : nullptr;
		const FItemBaseRow* RB = DB ? DB->Find(B.BaseID) : nullptr;
		const int32 OA = RA ? ShopInternal::SlotOrder(RA->EquipType) : 99, OB = RB ? ShopInternal::SlotOrder(RB->EquipType) : 99;
		if (OA != OB) return OA < OB;
		const int32 LA = RA ? RA->Level : 0, LB = RB ? RB->Level : 0;
		return LA != LB ? LA > LB : A.Quality > B.Quality;
	});
	for (const FItemInstance& Item : Items)
	{
		FShopOffer Offer;
		Offer.Item = Item;
		Offer.Price = GetItemValue(Item);
		Stock[I].Add(Offer);
	}
	ComposeOffers(EShopType::Blacksmith);
}

// ---------------------------------------------------------------- 买卖

FShopOffer* UShopSubsystem::FindOffer(EShopType Type, const FGuid& InstanceId, int32& OutIndex)
{
	TArray<FShopOffer>& List = Composed[ShopInternal::Idx(Type)];
	OutIndex = List.IndexOfByPredicate([&InstanceId](const FShopOffer& O) { return O.Item.InstanceId == InstanceId; });
	return OutIndex != INDEX_NONE ? &List[OutIndex] : nullptr;
}

EShopBuyResult UShopSubsystem::Buy(EShopType Type, const FGuid& InstanceId, APlayerController* PC, FItemInstance* OutBought)
{
	int32 Index;
	const FShopOffer* Found = FindOffer(Type, InstanceId, Index);
	UInventoryGridComponent* Bag = PC ? PC->FindComponentByClass<UInventoryGridComponent>() : nullptr;
	UItemDatabaseSubsystem* DB = GetDB();
	if (!Found || !Bag || !DB) return EShopBuyResult::Invalid;
	const FShopOffer Offer = *Found; // 下面会改数组，先拷一份
	if (Bag->Gold < Offer.Price) return EShopBuyResult::NoGold;

	// 药水：直接加血瓶，不进背包
	if (!Offer.bBuyback && IsPotionItem(Offer.Item.BaseID))
	{
		AHeroCharacter* Hero = Cast<AHeroCharacter>(PC->GetPawn());
		if (!Hero) return EShopBuyResult::Invalid;
		if (Hero->PotionCharges >= Hero->PotionMaxCharges) return EShopBuyResult::PotionFull;
		Hero->SetPotionCharges(Hero->PotionCharges + 1);
		Bag->AddGold(-Offer.Price);
		if (OutBought) *OutBought = Offer.Item;
		return EShopBuyResult::Ok;
	}

	// 回城石：发一块新的（默认 10 次）放进背包，货架保持无限供应
	if (!Offer.bBuyback && IsHearthstoneItem(Offer.Item.BaseID))
	{
		const UShopSettings* S = GetDefault<UShopSettings>();
		FItemInstance Stone = DB->CreateInstance(Offer.Item.BaseID);
		if (!Stone.IsValid()) return EShopBuyResult::Invalid;
		Stone.Count = FMath::Max(1, S->HearthstoneMaxUses);
		if (Bag->AddItem(Stone) < 0) return EShopBuyResult::BagFull;
		Bag->AddGold(-Offer.Price);
		if (OutBought) *OutBought = Stone;
		return EShopBuyResult::Ok;
	}

	// 赌博：买下才定品质
	if (Type == EShopType::Gamble && !Offer.bBuyback)
	{
		const int32 Quality = PickWeighted(GetDefault<UShopSettings>()->GambleQualityWeights);
		const FItemInstance Rolled = DB->CreateInstanceWithQuality(Offer.Item.BaseID, Quality);
		if (Bag->AddItem(Rolled) < 0) return EShopBuyResult::BagFull;
		Bag->AddGold(-Offer.Price);
		if (OutBought) *OutBought = Rolled;
		return EShopBuyResult::Ok;
	}

	// 铁匠的货 / 回购：原物进背包，货架上拿掉
	if (Bag->AddItem(Offer.Item) < 0) return EShopBuyResult::BagFull;
	Bag->AddGold(-Offer.Price);
	if (OutBought) *OutBought = Offer.Item;
	const int32 I = ShopInternal::Idx(Type);
	TArray<FShopOffer>& Source = Offer.bBuyback ? Buyback[I] : Stock[I];
	Source.RemoveAll([&InstanceId](const FShopOffer& O) { return O.Item.InstanceId == InstanceId; });
	ComposeOffers(Type);
	return EShopBuyResult::Ok;
}

int32 UShopSubsystem::Sell(EShopType Type, const FItemInstance& Item, UInventoryGridComponent* Bag)
{
	if (!Bag || !CanSell(Item)) return -1;
	const int32 Price = GetSellPrice(Item);
	Bag->AddGold(Price);

	const int32 I = ShopInternal::Idx(Type);
	FShopOffer Back;
	Back.Item = Item;
	Back.Price = Price;
	Back.bBuyback = true;
	Buyback[I].Insert(Back, 0);
	const int32 MaxBuyback = FMath::Max(0, GetDefault<UShopSettings>()->MaxBuyback);
	if (Buyback[I].Num() > MaxBuyback)
	{
		Buyback[I].SetNum(MaxBuyback);
	}
	ComposeOffers(Type);
	return Price;
}
