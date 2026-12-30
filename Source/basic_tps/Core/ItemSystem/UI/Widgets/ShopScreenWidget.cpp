#include "Widgets/ShopScreenWidget.h"

#include "Components/TextBlock.h"
#include "Data/ItemDatabaseSubsystem.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Inventory/InventoryGridComponent.h"
#include "Logic/InventoryInteraction.h"
#include "Subsystem/ItemSystemUISubsystem.h"
#include "Widgets/BagPanelWidget.h"
#include "Widgets/InventoryGridWidget.h"
#include "Widgets/ShopPanelWidget.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Shop/ShopNpcActor.h"
#include "basic_tps/Core/Shop/ShopSettings.h"

namespace ShopScreenStyle
{
	const FLinearColor Price(0.89f, 0.76f, 0.44f, 1.f);
	const FLinearColor TooPoor(0.95f, 0.30f, 0.25f, 1.f);
	const FLinearColor Note(0.62f, 0.60f, 0.55f, 1.f);
	const TCHAR* HintText = TEXT("左键   购买或拿取          右键   出售背包物品          移至装备栏   穿戴          F  /  Tab  /  Esc   返回");
}

void UShopScreenWidget::SetupShop(EShopType InType, AActor* InNpc)
{
	ShopType = InType;
	Npc = InNpc;

	UShopSubsystem* Shop = UShopSubsystem::Get(this);
	if (Shop && !ShopChangedHandle.IsValid())
	{
		ShopChangedHandle = Shop->OnShopChanged.AddUObject(this, &UShopScreenWidget::HandleShopChanged);
	}
	if (ShopPanel)
	{
		const AShopNpcActor* ShopNpc = Cast<AShopNpcActor>(InNpc);
		ShopPanel->SetTitle(ShopNpc ? ShopNpc->GetShownName().ToString()
			: StaticEnum<EShopType>()->GetDisplayNameTextByValue(static_cast<int64>(ShopType)).ToString());
		if (ShopPanel->Grid)
		{
			ShopPanel->Grid->bShowPlacementPreview = false;
			ShopPanel->Grid->CellClickOverride.BindUObject(this, &UShopScreenWidget::HandleStockCellClick);
		}
	}
	if (BagPanel && BagPanel->Grid)
	{
		BagPanel->Grid->CellClickOverride.BindUObject(this, &UShopScreenWidget::HandleBagCellClick);
	}
	RebuildStock();
	RefreshInfo();
}

void UShopScreenWidget::NativeDestruct()
{
	if (UShopSubsystem* Shop = UShopSubsystem::Get(this); Shop && ShopChangedHandle.IsValid())
	{
		Shop->OnShopChanged.Remove(ShopChangedHandle);
	}
	ShopChangedHandle.Reset();
	if (BagPanel && BagPanel->Grid)
	{
		BagPanel->Grid->CellClickOverride.Unbind();
	}
	if (ShopPanel && ShopPanel->Grid)
	{
		ShopPanel->Grid->CellClickOverride.Unbind();
	}
	Super::NativeDestruct();
}

FString UShopScreenWidget::GetHintText() const
{
	return ShopScreenStyle::HintText;
}

void UShopScreenWidget::HandleShopChanged(EShopType Changed)
{
	if (Changed == ShopType)
	{
		bStockDirty = true; // 下一帧重建，避免在买卖调用栈里改网格
	}
}

void UShopScreenWidget::RebuildStock()
{
	bStockDirty = false;
	UShopSubsystem* Shop = UShopSubsystem::Get(this);
	APlayerController* PC = GetOwningPlayer();
	if (!Shop || !PC || !ShopPanel || !ShopPanel->Grid) return;

	Offers = Shop->GetOffers(ShopType);

	// 每次新建一张临时网格按顺序摆货（摆不下的不显示）；外层挂在玩家控制器上，只为能找到道具表
	StockGrid = NewObject<UInventoryGridComponent>(PC);
	StockGrid->Width = FMath::Max(1, StockColumns);
	StockGrid->Height = FMath::Max(1, StockRows);
	for (const FShopOffer& Offer : Offers)
	{
		StockGrid->AddItem(Offer.Item);
	}
	ShopPanel->Grid->Setup(StockGrid, Interaction);
}

void UShopScreenWidget::RefreshInfo()
{
	if (!ShopPanel) return;
	const UShopSettings* S = GetDefault<UShopSettings>();
	switch (ShopType)
	{
	case EShopType::Potion:
	{
		const AHeroCharacter* Hero = Cast<AHeroCharacter>(GetOwningPlayerPawn());
		ShopPanel->SetInfo(Hero
			? FString::Printf(TEXT("身上药水 %d / %d（%d 金币）    ·    回城石 %d 次（%d 金币）"),
				Hero->PotionCharges, Hero->PotionMaxCharges, S->PotionPrice, S->HearthstoneMaxUses, S->HearthstonePrice)
			: FString());
		break;
	}
	case EShopType::Blacksmith:
	{
		const UShopSubsystem* Shop = UShopSubsystem::Get(this);
		const int32 Left = Shop ? FMath::CeilToInt(Shop->GetRestockRemaining()) : 0;
		const int32 MaxLv = Shop ? Shop->GetMaxShopItemLevel(EShopType::Blacksmith) : 1;
		ShopPanel->SetInfo(FString::Printf(TEXT("下次进货  %02d:%02d    ·    当前进货 ≤ Lv.%d 底材"), Left / 60, Left % 60, MaxLv));
		break;
	}
	case EShopType::Gamble:
	{
		const UShopSubsystem* Shop = UShopSubsystem::Get(this);
		const int32 MaxLv = Shop ? Shop->GetMaxShopItemLevel(EShopType::Gamble) : 1;
		const TArray<int32>& W = S->GambleQualityWeights;
		int32 Total = 0;
		for (const int32 V : W) Total += FMath::Max(0, V);
		TArray<FString> Parts;
		for (int32 Q = 0; Q < W.Num() && Total > 0; ++Q)
		{
			if (W[Q] > 0)
			{
				Parts.Add(FString::Printf(TEXT("%s %d%%"), *UItemDatabaseSubsystem::GetQualityDisplayName(Q),
					FMath::RoundToInt(100.f * W[Q] / Total)));
			}
		}
		ShopPanel->SetInfo(FString::Printf(TEXT("买下才知道品质：%s    ·    可赌 ≤ Lv.%d 底材"),
			*FString::Join(Parts, TEXT(" · ")), MaxLv));
		break;
	}
	default:
		break;
	}
}

void UShopScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 走远了 / 死了就关掉
	const APawn* Pawn = GetOwningPlayerPawn();
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(Pawn);
	if (!Pawn || !Npc.IsValid() || (Hero && !Hero->IsAlive())
		|| FVector::Dist2D(Pawn->GetActorLocation(), Npc->GetActorLocation()) > GetDefault<UShopSettings>()->CloseDistance)
	{
		CloseSelf();
		return;
	}

	InfoRefreshLeft -= InDeltaTime;
	if (InfoRefreshLeft <= 0.f)
	{
		InfoRefreshLeft = 0.25f;
		if (ShopType == EShopType::Blacksmith)
		{
			if (UShopSubsystem* Shop = UShopSubsystem::Get(this))
			{
				Shop->GetOffers(ShopType); // 到点自动进货（会触发 bStockDirty）
			}
		}
		RefreshInfo();
	}
	if (bStockDirty)
	{
		RebuildStock();
	}
}

void UShopScreenWidget::CloseSelf()
{
	const ULocalPlayer* LP = GetOwningLocalPlayer();
	if (UItemSystemUISubsystem* UI = LP ? LP->GetSubsystem<UItemSystemUISubsystem>() : nullptr)
	{
		UI->CloseShop();
	}
}

bool UShopScreenWidget::IsOverShop(const FVector2D& ScreenPos) const
{
	return ShopPanel && ShopPanel->IsVisible() && ShopPanel->GetCachedGeometry().IsUnderLocation(ScreenPos);
}

bool UShopScreenWidget::IsOverPanel(const FVector2D& ScreenPos) const
{
	return Super::IsOverPanel(ScreenPos) || IsOverShop(ScreenPos);
}

const FShopOffer* UShopScreenWidget::FindOffer(const FGuid& InstanceId) const
{
	return Offers.FindByPredicate([&InstanceId](const FShopOffer& O) { return O.Item.InstanceId == InstanceId; });
}

void UShopScreenWidget::Notify(const FString& Text, bool bGood)
{
	if (ShopPanel)
	{
		ShopPanel->ShowMessage(Text, bGood ? ShopScreenStyle::Price : ShopScreenStyle::TooPoor);
	}
}

// ---------------------------------------------------------------- 买

bool UShopScreenWidget::HandleStockCellClick(int32 Cell, const FPointerEvent& Event)
{
	const FKey Button = Event.GetEffectingButton();
	if (Button != EKeys::LeftMouseButton && Button != EKeys::RightMouseButton) return false;
	if (Interaction && Interaction->IsCarrying())
	{
		if (Button == EKeys::LeftMouseButton) SellCarried();
		return true;
	}
	BuyAt(Cell);
	return true;
}

void UShopScreenWidget::BuyAt(int32 Cell)
{
	UShopSubsystem* Shop = UShopSubsystem::Get(this);
	FItemInstance Shown;
	int32 Anchor;
	if (!Shop || !StockGrid || !StockGrid->FindItemAtCell(Cell, Shown, Anchor)) return;

	FItemInstance Bought;
	const EShopBuyResult Result = Shop->Buy(ShopType, Shown.InstanceId, GetOwningPlayer(), &Bought);
	if (Result != EShopBuyResult::Ok)
	{
		Notify(UShopSubsystem::GetBuyResultText(Result), false);
		return;
	}
	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(this);
	const FString Name = DB ? DB->GetItemDisplayName(Bought) : FString();
	if (ShopType == EShopType::Gamble && Bought.InstanceId != Shown.InstanceId)
	{
		Notify(FString::Printf(TEXT("赌到了【%s】%s"), *UItemDatabaseSubsystem::GetQualityDisplayName(Bought.Quality), *Name), true);
	}
	else
	{
		Notify(FString::Printf(TEXT("买下 %s"), *Name), true);
	}
	RefreshInfo();
	// 价格颜色跟着金币变：重新算一次提示框
	HandleHoveredChanged(Interaction ? Interaction->GetHovered() : FItemInstance());
}

// ---------------------------------------------------------------- 卖

bool UShopScreenWidget::SellItem(const FItemInstance& Item)
{
	UShopSubsystem* Shop = UShopSubsystem::Get(this);
	const int32 Gold = Shop ? Shop->Sell(ShopType, Item, Bag) : -1;
	if (Gold < 0) return false;
	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(this);
	Notify(FString::Printf(TEXT("卖出 %s  +%d 金币"), DB ? *DB->GetItemDisplayName(Item) : TEXT(""), Gold), true);
	return true;
}

void UShopScreenWidget::SellCarried()
{
	const UShopSubsystem* Shop = UShopSubsystem::Get(this);
	if (!Interaction || !Interaction->IsCarrying() || !Shop) return;
	if (!Shop->CanSell(Interaction->GetCarried()))
	{
		Notify(TEXT("商人不收这个"), false);
		return;
	}
	SellItem(Interaction->TakeCarried());
}

bool UShopScreenWidget::HandleBagCellClick(int32 Cell, const FPointerEvent& Event)
{
	// 交易时右键背包里的东西 = 直接卖（暗黑3/4 习惯；Shift 是加速跑键，不拿来当修饰键）。穿戴改用拖到装备栏
	if (Event.GetEffectingButton() != EKeys::RightMouseButton) return false;
	if (!Bag || (Interaction && Interaction->IsCarrying())) return false;
	const UShopSubsystem* Shop = UShopSubsystem::Get(this);
	FItemInstance Item;
	int32 Anchor;
	if (!Shop || !Bag->FindItemAtCell(Cell, Item, Anchor)) return true;
	if (!Shop->CanSell(Item))
	{
		Notify(TEXT("商人不收这个"), false);
		return true;
	}
	if (Bag->PickUpAtCell(Cell, Item, Anchor))
	{
		SellItem(Item);
		if (Interaction) Interaction->SetHovered(FItemInstance());
	}
	return true;
}

FReply UShopScreenWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// 拿着物品点在商人栏（网格以外的地方，比如标题）也算卖
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && Interaction && Interaction->IsCarrying()
		&& IsOverShop(InMouseEvent.GetScreenSpacePosition()))
	{
		SellCarried();
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

// ---------------------------------------------------------------- 提示框里的价格

void UShopScreenWidget::HandleHoveredChanged(const FItemInstance& Item)
{
	Super::HandleHoveredChanged(Item);
	if (!bTooltipHasItem || !FSlateApplication::IsInitialized()) return;
	const UShopSubsystem* Shop = UShopSubsystem::Get(this);
	if (!Shop) return;

	auto ShowTradeLine = [](UTextBlock* Field, const FString& Value, const FLinearColor& Tint)
	{
		if (!Field) return;
		Field->SetText(FText::FromString(Value));
		Field->SetColorAndOpacity(FSlateColor(Tint));
		Field->SetVisibility(ESlateVisibility::HitTestInvisible);
	};
	const int32 Gold = Bag ? Bag->Gold : 0;
	if (IsOverShop(FSlateApplication::Get().GetCursorPos()))
	{
		const FShopOffer* Offer = FindOffer(Item.InstanceId);
		if (!Offer) return;
		const TCHAR* Label = Offer->bBuyback ? TEXT("回购价") : (ShopType == EShopType::Gamble ? TEXT("赌博价") : TEXT("价格"));
		ShowTradeLine(TipPrice, FString::Printf(TEXT("%s  %d 金币"), Label, Offer->Price),
			Gold >= Offer->Price ? ShopScreenStyle::Price : ShopScreenStyle::TooPoor);
		if (ShopType == EShopType::Gamble && !Offer->bBuyback)
		{
			ShowTradeLine(TipTradeNote, TEXT("买下后随机出魔法 / 稀有 / 暗金"), ShopScreenStyle::Note);
		}
		else if (Shop->IsPotionItem(Item.BaseID))
		{
			if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(GetOwningPlayerPawn()))
			{
				ShowTradeLine(TipTradeNote, FString::Printf(TEXT("身上 %d / %d 瓶"), Hero->PotionCharges, Hero->PotionMaxCharges), ShopScreenStyle::Note);
			}
		}
		else if (Shop->IsHearthstoneItem(Item.BaseID))
		{
			const UShopSettings* ShopCfg = GetDefault<UShopSettings>();
			ShowTradeLine(TipTradeNote, FString::Printf(TEXT("购入背包 · 右键回营（可用 %d 次）"), FMath::Max(1, ShopCfg->HearthstoneMaxUses)), ShopScreenStyle::Note);
		}
		return;
	}
	if (Shop->CanSell(Item))
	{
		ShowTradeLine(TipPrice, FString::Printf(TEXT("出售价  %d 金币"), Shop->GetSellPrice(Item)), ShopScreenStyle::Price);
	}
}
