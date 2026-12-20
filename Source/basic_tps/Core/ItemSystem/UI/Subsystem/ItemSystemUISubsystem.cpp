#include "Subsystem/ItemSystemUISubsystem.h"

#include "Data/ItemDatabaseSubsystem.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Equipment/EquipmentComponent.h"
#include "Equipment/HeroEquipmentAvatarController.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Inventory/InventoryGridComponent.h"
#include "Subsystem/ItemSystemUISettings.h"
#include "UnrealClient.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/InventoryScreenWidget.h"
#include "Widgets/ShopScreenWidget.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"

/** Slate 输入预处理：不依赖项目的 Enhanced Input 配置，也不用改角色蓝图 */
class FItemSystemInputProcessor : public IInputProcessor
{
public:
	explicit FItemSystemInputProcessor(UItemSystemUISubsystem* InOwner) : Owner(InOwner) {}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		UItemSystemUISubsystem* S = Owner.Get();
		return S && S->HandleKeyDown(InKeyEvent.GetKey(), InKeyEvent.IsRepeat());
	}

private:
	TWeakObjectPtr<UItemSystemUISubsystem> Owner;
};

void UItemSystemUISubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (FSlateApplication::IsInitialized())
	{
		InputProcessor = MakeShared<FItemSystemInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor);
	}
	PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UItemSystemUISubsystem::HandlePreLoadMap);
	PostLoginHandle = FGameModeEvents::GameModePostLoginEvent.AddUObject(this, &UItemSystemUISubsystem::HandlePostLogin);
}

void UItemSystemUISubsystem::Deinitialize()
{
	if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();
	FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
	FGameModeEvents::GameModePostLoginEvent.Remove(PostLoginHandle);
	if (Screen)
	{
		Screen->RemoveFromParent();
		Screen = nullptr;
	}
	if (ShopScreen)
	{
		ShopScreen->RemoveFromParent();
		ShopScreen = nullptr;
	}
	Super::Deinitialize();
}

APlayerController* UItemSystemUISubsystem::GetPlayerController() const
{
	const ULocalPlayer* LP = GetLocalPlayer();
	return (LP && LP->GetWorld()) ? LP->GetPlayerController(LP->GetWorld()) : nullptr;
}

bool UItemSystemUISubsystem::IsGameViewportFocused() const
{
	const ULocalPlayer* LP = GetLocalPlayer();
	return LP && LP->ViewportClient && LP->ViewportClient->Viewport && LP->ViewportClient->Viewport->HasFocus();
}

bool UItemSystemUISubsystem::IsInventoryOpen() const
{
	return Screen && Screen->IsInViewport();
}

bool UItemSystemUISubsystem::HandleKeyDown(const FKey& Key, bool bIsRepeat)
{
	if (bIsRepeat) return false;
	const UItemSystemUISettings* Settings = GetDefault<UItemSystemUISettings>();

	if (IsShopOpen())
	{
		// Tab 由 GameMenuSubsystem 切到背包，F 由 LootWorldSubsystem 处理。
		if (Key == Settings->ToggleKey || Key == EKeys::Escape)
		{
			CloseShop();
			return true;
		}
		return false;
	}
	if (IsInventoryOpen())
	{
		if (Key == Settings->ToggleKey || Key == EKeys::Escape)
		{
			CloseInventory();
			return true;
		}
		return false;
	}
	if (Key == Settings->ToggleKey && IsGameViewportFocused() && GetPlayerController())
	{
		OpenInventory();
		return true;
	}
	return false;
}

void UItemSystemUISubsystem::ToggleInventory()
{
	IsInventoryOpen() ? CloseInventory() : OpenInventory();
}

void UItemSystemUISubsystem::OpenInventory()
{
	APlayerController* PC = GetPlayerController();
	if (!PC || IsInventoryOpen()) return;
	if (const ACombatCharacter* CombatPawn = Cast<ACombatCharacter>(PC->GetPawn()))
	{
		if (!CombatPawn->IsAlive()) return;
	}
	CloseShop();

	if (ULocalPlayer* LP = GetLocalPlayer())
	{
		if (USkillProgressionSubsystem* SkillSub = LP->GetSubsystem<USkillProgressionSubsystem>())
		{
			if (SkillSub->IsSkillScreenOpen())
			{
				SkillSub->CloseSkillScreen();
			}
		}
	}

	UInventoryGridComponent* Bag = nullptr;
	UEquipmentComponent* Equipment = nullptr;
	EnsureComponents(PC, Bag, Equipment);

	const UItemSystemUISettings* Settings = GetDefault<UItemSystemUISettings>();
	TSubclassOf<UInventoryScreenWidget> ScreenClass = Settings->ScreenWidgetClass.LoadSynchronous();
	if (!ScreenClass)
	{
		UE_LOG(LogTemp, Error, TEXT("ItemSystemUISettings.ScreenWidgetClass 未配置或加载失败：%s"), *Settings->ScreenWidgetClass.ToString());
		return;
	}

	Screen = CreateWidget<UInventoryScreenWidget>(PC, ScreenClass);
	if (!Screen) return;
	Screen->Setup(Bag, Equipment);
	Screen->AddToViewport(Settings->ZOrder);
	EnterUIInputMode(PC, Screen);
}

void UItemSystemUISubsystem::CloseInventory()
{
	if (!Screen) return;
	Screen->RemoveFromParent(); // NativeDestruct 里会把手上的物品放回
	Screen = nullptr;
	LeaveUIInputMode();
}

void UItemSystemUISubsystem::EnterUIInputMode(APlayerController* PC, UUserWidget* Focus)
{
	bPrevShowCursor = PC->bShowMouseCursor;
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(Focus->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	PC->SetIgnoreLookInput(true);
}

void UItemSystemUISubsystem::LeaveUIInputMode()
{
	if (APlayerController* PC = GetPlayerController())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(bPrevShowCursor);
		PC->SetIgnoreLookInput(false);
	}
}

bool UItemSystemUISubsystem::IsShopOpen() const
{
	return ShopScreen && ShopScreen->IsInViewport();
}

void UItemSystemUISubsystem::OpenShop(EShopType Type, AActor* Npc)
{
	APlayerController* PC = GetPlayerController();
	if (!PC) return;
	if (const ACombatCharacter* CombatPawn = Cast<ACombatCharacter>(PC->GetPawn()))
	{
		if (!CombatPawn->IsAlive()) return;
	}
	CloseShop();
	CloseInventory();
	if (ULocalPlayer* LP = GetLocalPlayer())
	{
		if (USkillProgressionSubsystem* SkillSub = LP->GetSubsystem<USkillProgressionSubsystem>())
		{
			if (SkillSub->IsSkillScreenOpen())
			{
				SkillSub->CloseSkillScreen();
			}
		}
	}

	UInventoryGridComponent* Bag = nullptr;
	UEquipmentComponent* Equipment = nullptr;
	EnsureComponents(PC, Bag, Equipment);

	const UItemSystemUISettings* Settings = GetDefault<UItemSystemUISettings>();
	TSubclassOf<UShopScreenWidget> ShopClass = Settings->ShopScreenWidgetClass.LoadSynchronous();
	if (!ShopClass)
	{
		UE_LOG(LogTemp, Error, TEXT("ItemSystemUISettings.ShopScreenWidgetClass 未配置或加载失败：%s（先跑 Scripts/Shop/build_shop_ui.py 生成）"),
			*Settings->ShopScreenWidgetClass.ToString());
		return;
	}
	ShopScreen = CreateWidget<UShopScreenWidget>(PC, ShopClass);
	if (!ShopScreen) return;
	ShopScreen->Setup(Bag, Equipment);
	ShopScreen->SetupShop(Type, Npc);
	ShopScreen->AddToViewport(Settings->ZOrder);
	EnterUIInputMode(PC, ShopScreen);
}

void UItemSystemUISubsystem::CloseShop()
{
	if (!ShopScreen) return;
	ShopScreen->RemoveFromParent(); // 手上的物品放回背包（放不下掉地上），同背包界面
	ShopScreen = nullptr;
	LeaveUIInputMode();
}

void UItemSystemUISubsystem::EnsureComponents(APlayerController* PC, UInventoryGridComponent*& OutBag, UEquipmentComponent*& OutEquipment)
{
	OutBag = PC->FindComponentByClass<UInventoryGridComponent>();
	OutEquipment = PC->FindComponentByClass<UEquipmentComponent>();
	bool bCreatedBag = false;
	bool bCreatedEquipment = false;
	if (!OutBag)
	{
		OutBag = NewObject<UInventoryGridComponent>(PC, TEXT("ItemSystem_Bag"));
		OutBag->RegisterComponent();
		PC->AddInstanceComponent(OutBag);
		bCreatedBag = true;
	}
	if (!OutEquipment)
	{
		OutEquipment = NewObject<UEquipmentComponent>(PC, TEXT("ItemSystem_Equipment"));
		OutEquipment->RegisterComponent();
		PC->AddInstanceComponent(OutEquipment);
		bCreatedEquipment = true;
	}

	// 先绑定装备外观控制器，这样无论是跨关还原、同关重生还是新角色起手装备都能自动同步武器与盾牌外观
	if (bCreatedEquipment)
	{
		UHeroEquipmentAvatarController* AvatarCtrl = NewObject<UHeroEquipmentAvatarController>(this);
		AvatarCtrl->Bind(OutEquipment, PC);
		EquipmentAvatarController = AvatarCtrl;
	}

	const bool bHasCarryOverEquipment = CarryOver.bValid && CarryOver.bHadEquipment;
	if (bCreatedEquipment && !bHasCarryOverEquipment)
	{
		if (GetDefault<UItemSystemUISettings>()->bSeedTestItems)
		{
			SeedTestItems(OutBag, OutEquipment);
		}
		else
		{
			GrantStarterItems(OutBag, OutEquipment);
		}
	}

	// 从上一个关卡带过来的东西（放在武器外观绑定之后，穿装备时外观会跟着换）
	if ((bCreatedBag || bCreatedEquipment) && CarryOver.bValid)
	{
		RestoreCarryOver(OutBag, OutEquipment);
	}
}

bool UItemSystemUISubsystem::CaptureCurrentItems(FItemSystemCarryOver& Out) const
{
	const APlayerController* PC = GetPlayerController();
	if (!PC) return false;
	const UInventoryGridComponent* Bag = PC->FindComponentByClass<UInventoryGridComponent>();
	const UEquipmentComponent* Equipment = PC->FindComponentByClass<UEquipmentComponent>();
	if (!Bag && !Equipment) return false; // 这一关还没生成过背包（没捡过东西也没开过背包）

	Out = FItemSystemCarryOver();
	Out.bValid = true;
	if (Bag)
	{
		Out.Gold = Bag->Gold;
		for (const FInventoryEntry& E : Bag->GetEntries())
		{
			Out.BagItems.Emplace(E.Anchor, E.Item);
		}
	}
	if (Equipment)
	{
		Out.bHadEquipment = true;
		Out.Equipment = Equipment->GetAllSlots();
	}
	return true;
}

void UItemSystemUISubsystem::HandlePreLoadMap(const FString& MapName)
{
	CloseInventory();
	FItemSystemCarryOver Captured;
	if (CaptureCurrentItems(Captured))
	{
		CarryOver = MoveTemp(Captured);
	}
	// 拿不到（这一关还没生成过背包）就保持原快照
}

void UItemSystemUISubsystem::HandlePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	// 本地玩家进入关卡时立刻挂好背包/装备组件：跨关则还原快照，新角色则发放最小起手装备，开局即生效
	if (!NewPlayer || NewPlayer->GetLocalPlayer() != GetLocalPlayer()) return;
	UInventoryGridComponent* Bag = nullptr;
	UEquipmentComponent* Equipment = nullptr;
	EnsureComponents(NewPlayer, Bag, Equipment);
}

void UItemSystemUISubsystem::RestoreCarryOver(UInventoryGridComponent* Bag, UEquipmentComponent* Equipment)
{
	if (Bag)
	{
		FItemInstance Swapped;
		for (const TPair<int32, FItemInstance>& It : CarryOver.BagItems)
		{
			if (!Bag->PlaceAt(It.Value, It.Key, Swapped))
			{
				Bag->AddItem(It.Value);
			}
		}
		Bag->AddGold(CarryOver.Gold - Bag->Gold);
	}
	if (Equipment)
	{
		FItemInstance Replaced;
		for (int32 i = 0; i < CarryOver.Equipment.Num(); ++i)
		{
			if (CarryOver.Equipment[i].IsValid())
			{
				Equipment->Equip(CarryOver.Equipment[i], static_cast<EEquipSlot>(i), Replaced);
			}
		}
	}
}

void UItemSystemUISubsystem::GrantStarterItems(UInventoryGridComponent* Bag, UEquipmentComponent* Equipment)
{
	const UObject* WorldContext = Equipment ? static_cast<const UObject*>(Equipment) : static_cast<const UObject*>(Bag);
	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(WorldContext);
	const UItemSystemUISettings* Settings = GetDefault<UItemSystemUISettings>();
	if (!DB || !Settings) return;

	for (int32 ID : Settings->StarterItemIDs)
	{
		const FItemBaseRow* Row = DB->Find(ID);
		if (!Row) continue;

		// 起手装备强制白色普通品质（Quality = 0，无随机词缀），对标暗黑2圣骑士起手白装
		const FItemInstance Item = DB->CreateInstanceWithQuality(ID, 0);
		if (!Item.IsValid()) continue;

		bool bEquipped = false;
		if (Equipment && Row->IsEquipment())
		{
			const EEquipSlot Slot = Equipment->ResolveSlot(Item);
			if (Slot != EEquipSlot::None && !Equipment->GetItem(Slot).IsValid())
			{
				FItemInstance Replaced;
				bEquipped = Equipment->Equip(Item, Slot, Replaced);
			}
		}

		if (!bEquipped && Bag)
		{
			Bag->AddItem(Item);
		}
	}
}

void UItemSystemUISubsystem::SeedTestItems(UInventoryGridComponent* Bag, UEquipmentComponent* Equipment)
{
	const UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(Bag);
	if (!DB) return;

	TSet<int32> EquippedTypes;
	for (int32 ID : DB->GetOrderedIDs())
	{
		const FItemBaseRow* Row = DB->Find(ID);
		if (!Row || Row->EquipType <= 0 || EquippedTypes.Contains(Row->EquipType)) continue;

		const FItemInstance Item = DB->CreateInstance(ID);
		if (!Item.IsValid()) continue;

		FItemInstance Replaced;
		if (Equipment->Equip(Item, Equipment->ResolveSlot(Item), Replaced))
		{
			EquippedTypes.Add(Row->EquipType);
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemSystemStarterEquipmentTest, "ItemSystem.StarterEquipment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FItemSystemStarterEquipmentTest::RunTest(const FString& Parameters)
{
	const UItemSystemUISettings* Settings = GetDefault<UItemSystemUISettings>();
	if (!TestNotNull(TEXT("ItemSystemUISettings exists"), Settings)) return false;

	// 验证 DefaultGame.ini 中配置的起手装备（11071 短剑 + 11110 小圆盾）
	TestEqual(TEXT("StarterItemIDs has 2 items"), Settings->StarterItemIDs.Num(), 2);
	TestFalse(TEXT("bSeedTestItems is false by default"), Settings->bSeedTestItems);

	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->Init();
	const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	World->SetGameInstance(GI);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APlayerController* PC = World->SpawnActor<APlayerController>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	UInventoryGridComponent* Bag = NewObject<UInventoryGridComponent>(PC, TEXT("ItemSystem_Bag"));
	UEquipmentComponent* Equipment = NewObject<UEquipmentComponent>(PC, TEXT("ItemSystem_Equipment"));
	Bag->RegisterComponent();
	Equipment->RegisterComponent();

	UItemSystemUISubsystem::GrantStarterItems(Bag, Equipment);

	const FItemInstance MainHand = Equipment->GetItem(EEquipSlot::MainHand);
	TestTrue(TEXT("MainHand equipped starter weapon"), MainHand.IsValid());
	TestEqual(TEXT("MainHand starter weapon is Normal(white) quality"), MainHand.Quality, 0);

	const FItemInstance SubHand = Equipment->GetItem(EEquipSlot::SubHand);
	TestTrue(TEXT("SubHand equipped starter shield"), SubHand.IsValid());

	// 其余 8 个槽位应全部留空，背包为空
	for (EEquipSlot EmptySlot : { EEquipSlot::Head, EEquipSlot::Body, EEquipSlot::Wrist, EEquipSlot::Feet,
		EEquipSlot::Finger1, EEquipSlot::Finger2, EEquipSlot::Neck, EEquipSlot::Belt })
	{
		TestFalse(FString::Printf(TEXT("Slot %d is empty"), static_cast<int32>(EmptySlot)), Equipment->GetItem(EmptySlot).IsValid());
	}
	TestEqual(TEXT("Bag has 0 items when starter gear fits slots"), Bag->GetEntries().Num(), 0);

	World->DestroyWorld(false);
	GI->Shutdown();
	return true;
}
#endif
