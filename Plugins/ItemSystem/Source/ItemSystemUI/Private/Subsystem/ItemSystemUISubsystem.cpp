#include "Subsystem/ItemSystemUISubsystem.h"

#include "CodeLayout/CodeLayoutWidgets.h"
#include "Data/ItemDatabaseSubsystem.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Equipment/EquipmentComponent.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Inventory/InventoryGridComponent.h"
#include "Subsystem/ItemSystemUISettings.h"
#include "UnrealClient.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/InventoryScreenWidget.h"
#include "TempRecording/TempRecordingWeaponSwap.h" // [TempRecording]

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

	UInventoryGridComponent* Bag = nullptr;
	UEquipmentComponent* Equipment = nullptr;
	EnsureComponents(PC, Bag, Equipment);

	const UItemSystemUISettings* Settings = GetDefault<UItemSystemUISettings>();
	TSubclassOf<UInventoryScreenWidget> ScreenClass = Settings->ScreenWidgetClass.LoadSynchronous();
	if (!ScreenClass)
	{
		ScreenClass = UInventoryScreenWidget_Code::StaticClass(); // 【临时】代码搭建的布局
	}

	Screen = CreateWidget<UInventoryScreenWidget>(PC, ScreenClass);
	if (!Screen) return;
	Screen->Setup(Bag, Equipment);
	Screen->AddToViewport(Settings->ZOrder);

	bPrevShowCursor = PC->bShowMouseCursor;
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(Screen->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	PC->SetIgnoreLookInput(true);
}

void UItemSystemUISubsystem::CloseInventory()
{
	if (!Screen) return;
	Screen->RemoveFromParent(); // NativeDestruct 里会把手上的物品放回
	Screen = nullptr;

	if (APlayerController* PC = GetPlayerController())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(bPrevShowCursor);
		PC->SetIgnoreLookInput(false);
	}
}

void UItemSystemUISubsystem::EnsureComponents(APlayerController* PC, UInventoryGridComponent*& OutBag, UEquipmentComponent*& OutEquipment)
{
	OutBag = PC->FindComponentByClass<UInventoryGridComponent>();
	OutEquipment = PC->FindComponentByClass<UEquipmentComponent>();
	bool bCreated = false;
	if (!OutBag)
	{
		OutBag = NewObject<UInventoryGridComponent>(PC, TEXT("ItemSystem_Bag"));
		OutBag->RegisterComponent();
		PC->AddInstanceComponent(OutBag);
		bCreated = true;
	}
	if (!OutEquipment)
	{
		OutEquipment = NewObject<UEquipmentComponent>(PC, TEXT("ItemSystem_Equipment"));
		OutEquipment->RegisterComponent();
		PC->AddInstanceComponent(OutEquipment);
		bCreated = true;
	}
	if (bCreated && !(CarryOver.bValid && CarryOver.bHadEquipment) && GetDefault<UItemSystemUISettings>()->bSeedTestItems)
	{
		SeedTestItems(OutBag, OutEquipment);
	}

	// [TempRecording] 录像用：单手武器 201/2010 → 英雄换 BP_Sword/BP_Axe。删除时去掉这两行
	if (bCreated) { UTempRecordingWeaponSwap* Swap = NewObject<UTempRecordingWeaponSwap>(this); Swap->Bind(OutEquipment, PC); TempWeaponSwap = Swap; }

	// 从上一个关卡带过来的东西（放在武器外观绑定之后，穿装备时外观会跟着换）
	if (bCreated && CarryOver.bValid)
	{
		RestoreCarryOver(OutBag, OutEquipment);
	}
}

void UItemSystemUISubsystem::HandlePreLoadMap(const FString& MapName)
{
	CloseInventory();
	APlayerController* PC = GetPlayerController();
	if (!PC) return;
	const UInventoryGridComponent* Bag = PC->FindComponentByClass<UInventoryGridComponent>();
	const UEquipmentComponent* Equipment = PC->FindComponentByClass<UEquipmentComponent>();
	if (!Bag && !Equipment) return; // 这一关还没生成过背包（没捡过东西也没开过背包），保持原快照

	CarryOver = FItemSystemCarryOver();
	CarryOver.bValid = true;
	if (Bag)
	{
		CarryOver.Gold = Bag->Gold;
		for (const FInventoryEntry& E : Bag->GetEntries())
		{
			CarryOver.BagItems.Emplace(E.Anchor, E.Item);
		}
	}
	if (Equipment)
	{
		CarryOver.bHadEquipment = true;
		CarryOver.Equipment = Equipment->GetAllSlots();
	}
}

void UItemSystemUISubsystem::HandlePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	// 新关卡里本地玩家登录：有快照就马上挂组件并还原，英雄开局就带着装备属性
	if (!CarryOver.bValid || !NewPlayer || NewPlayer->GetLocalPlayer() != GetLocalPlayer()) return;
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
