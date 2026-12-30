#include "GameMenuSubsystem.h"

#include "DemoMenuWidget.h"
#include "CombatHUDWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "GameMenuTabBarWidget.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"
#include "basic_tps/Core/ItemSystem/UI/Subsystem/ItemSystemUISettings.h"
#include "basic_tps/Core/ItemSystem/UI/Subsystem/ItemSystemUISubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillSystemSettings.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "basic_tps/Core/World/LevelMinimap.h"

namespace GameMenuStyle
{
	constexpr int32 TabBarZOrder = 58;   // 在背包（50）、技能面板（55）之上
}

/** Slate 输入预处理：Esc / Tab / Q / E 在游戏输入之前处理；Tick 里同步顶部页签 */
class FGameMenuInputProcessor : public IInputProcessor
{
public:
	explicit FGameMenuInputProcessor(UGameMenuSubsystem* InOwner) : Owner(InOwner) {}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override
	{
		if (UGameMenuSubsystem* S = Owner.Get())
		{
			S->SyncTabBar();
		}
	}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		UGameMenuSubsystem* S = Owner.Get();
		return S && S->HandleKeyDown(InKeyEvent.GetKey(), InKeyEvent.IsRepeat());
	}

private:
	TWeakObjectPtr<UGameMenuSubsystem> Owner;
};

const FKey& UGameMenuSubsystem::MenuKey() { return EKeys::Tab; }
const FKey& UGameMenuSubsystem::PrevPageKey() { return EKeys::Q; }
const FKey& UGameMenuSubsystem::NextPageKey() { return EKeys::E; }

FText UGameMenuSubsystem::GetPageTitle(EGameMenuPage Page)
{
	return StaticEnum<EGameMenuPage>()->GetDisplayNameTextByValue(static_cast<int64>(Page));
}

void UGameMenuSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UItemSystemUISubsystem>();
	Collection.InitializeDependency<USkillProgressionSubsystem>();
	if (FSlateApplication::IsInitialized())
	{
		InputProcessor = MakeShared<FGameMenuInputProcessor>(this);
		// 模态菜单先拦截背包和技能快捷键，其余情况仍交给原来的处理器。
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor, 0);
	}
}

void UGameMenuSubsystem::Deinitialize()
{
	if (InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();
	if (DemoMenu)
	{
		DemoMenu->RemoveFromParent();
		DemoMenu = nullptr;
	}
	if (TabBar)
	{
		TabBar->RemoveFromParent();
		TabBar = nullptr;
	}
	Super::Deinitialize();
}

void UGameMenuSubsystem::PlayerControllerChanged(APlayerController* NewPlayerController)
{
	Super::PlayerControllerChanged(NewPlayerController);
	OpenLevelMap.Reset();
	if (NewPlayerController)
	{
		UDemoMenuWidget::ApplyMouseSensitivity(NewPlayerController);
		if (UWorld* World = NewPlayerController->GetWorld())
		{
			TWeakObjectPtr<APlayerController> WeakPC = NewPlayerController;
			World->OnWorldBeginPlay.AddLambda([WeakPC]()
			{
				if (APlayerController* PC = WeakPC.Get())
				{
					UDemoMenuWidget::ApplyMouseSensitivity(PC);
				}
			});
		}
	}
	const UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::GetFromWorld(NewPlayerController);
	if (NewPlayerController && Tables && Tables->IsMenuWorld(NewPlayerController))
	{
		NewPlayerController->GetWorld()->OnWorldBeginPlay.AddUObject(this, &UGameMenuSubsystem::ShowIntro);
	}
}

void UGameMenuSubsystem::ShowIntro()
{
	ShowDemoMenu(true);
}

void UGameMenuSubsystem::ShowDemoMenu(bool bIntro)
{
	APlayerController* PC = GetPlayerController();
	if (!PC || DemoMenu || UGameplayStatics::IsGamePaused(PC)) return;

	UClass* MenuClass = LoadClass<UDemoMenuWidget>(nullptr, bIntro
		? TEXT("/Game/UI/Menu/WBP_DemoIntro.WBP_DemoIntro_C")
		: TEXT("/Game/UI/Menu/WBP_DemoPause.WBP_DemoPause_C"));
	if (!MenuClass) return;
	UDemoMenuWidget* Menu = CreateWidget<UDemoMenuWidget>(PC, MenuClass);
	if (!Menu || (!bIntro && !UGameplayStatics::SetGamePaused(PC, true))) return;

	DemoMenu = Menu;
	bShowingIntro = bIntro;
	bPreviousCursor = PC->bShowMouseCursor;
	Menu->OnContinue.BindUObject(this, &UGameMenuSubsystem::ContinueGame);
	if (!bIntro)
	{
		Menu->OnReturnToCamp.BindUObject(this, &UGameMenuSubsystem::ReturnToCamp);
	}
	Menu->SetIsFocusable(true);
	Menu->AddToViewport(100);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Menu->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->FlushPressedKeys();
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
}

void UGameMenuSubsystem::ContinueGame()
{
	APlayerController* PC = GetPlayerController();
	if (!PC || !DemoMenu) return;
	DemoMenu->RemoveFromParent();
	DemoMenu = nullptr;
	PC->SetShowMouseCursor(bPreviousCursor);
	PC->SetInputMode(FInputModeGameOnly());
	if (bShowingIntro)
	{
		const UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::GetFromWorld(PC);
		const TSoftObjectPtr<UWorld> CampMap = Tables ? Tables->GetDefaultCampLevel() : TSoftObjectPtr<UWorld>();
		if (!CampMap.IsNull())
		{
			UGameplayStatics::OpenLevelBySoftObjectPtr(PC, CampMap);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[GameMenu] MapBaseVo 未配置默认营地，无法进入营地"));
		}
	}
	else
	{
		UGameplayStatics::SetGamePaused(PC, false);
	}
}

void UGameMenuSubsystem::ReturnToCamp()
{
	APlayerController* PC = GetPlayerController();
	if (!PC || !DemoMenu || bShowingIntro) return;
	const UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::GetFromWorld(PC);
	const TSoftObjectPtr<UWorld> CampMap = Tables ? Tables->GetDefaultCampLevel() : TSoftObjectPtr<UWorld>();
	if (CampMap.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("[GameMenu] MapBaseVo 未配置默认营地，无法返回营地"));
		return;
	}
	DemoMenu->RemoveFromParent();
	DemoMenu = nullptr;
	PC->SetIgnoreLookInput(false);
	PC->SetIgnoreMoveInput(false);
	PC->SetShowMouseCursor(bPreviousCursor);
	PC->SetInputMode(FInputModeGameOnly());
	UGameplayStatics::SetGamePaused(PC, false);
	UGameplayStatics::OpenLevelBySoftObjectPtr(PC, CampMap);
}

APlayerController* UGameMenuSubsystem::GetPlayerController() const
{
	const ULocalPlayer* LP = GetLocalPlayer();
	return (LP && LP->GetWorld()) ? LP->GetPlayerController(LP->GetWorld()) : nullptr;
}

UItemSystemUISubsystem* UGameMenuSubsystem::GetInventory() const
{
	const ULocalPlayer* LP = GetLocalPlayer();
	return LP ? LP->GetSubsystem<UItemSystemUISubsystem>() : nullptr;
}

USkillProgressionSubsystem* UGameMenuSubsystem::GetSkills() const
{
	const ULocalPlayer* LP = GetLocalPlayer();
	return LP ? LP->GetSubsystem<USkillProgressionSubsystem>() : nullptr;
}

bool UGameMenuSubsystem::IsGameViewportFocused() const
{
	const ULocalPlayer* LP = GetLocalPlayer();
	return LP && LP->ViewportClient && LP->ViewportClient->Viewport && LP->ViewportClient->Viewport->HasFocus();
}

EGameMenuPage UGameMenuSubsystem::GetOpenPage() const
{
	if (const UItemSystemUISubsystem* Inv = GetInventory(); Inv && Inv->IsInventoryOpen())
	{
		return EGameMenuPage::Equipment;
	}
	if (const USkillProgressionSubsystem* Skills = GetSkills(); Skills && Skills->IsSkillScreenOpen())
	{
		return EGameMenuPage::Skills;
	}
	return EGameMenuPage::Count;
}

bool UGameMenuSubsystem::IsMenuOpen() const
{
	return GetOpenPage() != EGameMenuPage::Count;
}

void UGameMenuSubsystem::OpenPage(EGameMenuPage Page)
{
	if (!GetPlayerController())
	{
		return;
	}
	// 两个界面打开时都会先关掉对方，所以直接开目标页即可
	switch (Page)
	{
	case EGameMenuPage::Equipment:
		if (UItemSystemUISubsystem* Inv = GetInventory()) Inv->OpenInventory();
		break;
	case EGameMenuPage::Skills:
		if (USkillProgressionSubsystem* Skills = GetSkills()) Skills->OpenSkillScreen();
		break;
	default:
		return;
	}
}

void UGameMenuSubsystem::CloseMenu()
{
	if (UItemSystemUISubsystem* Inv = GetInventory(); Inv && Inv->IsInventoryOpen()) Inv->CloseInventory();
	if (USkillProgressionSubsystem* Skills = GetSkills(); Skills && Skills->IsSkillScreenOpen()) Skills->CloseSkillScreen();
}

void UGameMenuSubsystem::ToggleMenu()
{
	if (IsMenuOpen())
	{
		CloseMenu();
		return;
	}
	OpenPage(EGameMenuPage::Equipment);
}

void UGameMenuSubsystem::SwitchPage(int32 Step)
{
	const EGameMenuPage Current = GetOpenPage();
	if (Current == EGameMenuPage::Count)
	{
		return;
	}
	const int32 Count = static_cast<int32>(EGameMenuPage::Count);
	const int32 Next = (static_cast<int32>(Current) + Step + Count) % Count;
	OpenPage(static_cast<EGameMenuPage>(Next));
}

bool UGameMenuSubsystem::HandleKeyDown(const FKey& Key, bool bIsRepeat)
{
	if (DemoMenu)
	{
		if (!DemoMenu->HasAnyUserFocus() && !DemoMenu->HasFocusedDescendants() && !IsGameViewportFocused()) return false;
		if (Key == EKeys::Escape)
		{
			if (!bShowingIntro && !bIsRepeat) ContinueGame();
			return true;
		}
		return Key == GetDefault<UItemSystemUISettings>()->ToggleKey || Key == GetDefault<USkillSystemSettings>()->ToggleKey;
	}
	if (UWidget* Panel = OpenLevelMap.Get())
	{
		if (!IsGameViewportFocused()) return false;
		if (!bIsRepeat && (Key == EKeys::M || Key == EKeys::Escape))
		{
			Panel->SetVisibility(ESlateVisibility::Collapsed);
			OpenLevelMap.Reset();
			UGameplayStatics::SetGamePaused(GetPlayerController(), false);
		}
		// 暂停时拦截其他界面快捷键，防止关闭地图时背后又开了一层菜单。
		return Key == EKeys::M || Key == EKeys::Escape || Key == MenuKey() ||
			Key == GetDefault<UItemSystemUISettings>()->ToggleKey || Key == GetDefault<USkillSystemSettings>()->ToggleKey;
	}
	if (Key == EKeys::M && IsGameViewportFocused() && !IsMenuOpen())
	{
		APlayerController* PC = GetPlayerController();
		const UItemSystemUISubsystem* Inventory = GetInventory();
		if (!PC || PC->bShowMouseCursor || (Inventory && Inventory->IsShopOpen()) || UGameplayStatics::IsGamePaused(PC)) return false;
		if (bIsRepeat) return true;

		TArray<UUserWidget*> HUDs;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, HUDs, UCombatHUDWidget::StaticClass(), true);
		for (UUserWidget* HUD : HUDs)
		{
			if (!HUD->IsVisible() || HUD->GetOwningPlayer() != PC) continue;
			UWidget* Mini = HUD->GetWidgetFromName(TEXT("MinimapPanel"));
			UWidget* Compass = HUD->GetWidgetFromName(TEXT("CompassPanel"));
			UWidget* Full = HUD->GetWidgetFromName(TEXT("LevelMapOverlay"));
			const bool bNavVisible = (Mini && Mini->IsVisible()) || (Compass && Compass->IsVisible());
			const bool bHasLevelMap = UGameplayStatics::GetActorOfClass(PC, ALevelMinimap::StaticClass()) != nullptr;
			if (bNavVisible && bHasLevelMap && Full && UGameplayStatics::SetGamePaused(PC, true))
			{
				PC->FlushPressedKeys();
				Full->SetVisibility(ESlateVisibility::HitTestInvisible);
				OpenLevelMap = Full;
				return true;
			}
		}
		return false;
	}
	if (bIsRepeat)
	{
		// 按住 Tab 不重复开关，也不让 Slate 把焦点移到别的按钮。
		return Key == MenuKey();
	}
	// 营地商人交易界面开着：Tab 只负责关它
	if (UItemSystemUISubsystem* Inv = GetInventory(); Inv && Inv->IsShopOpen())
	{
		if (Key == MenuKey())
		{
			Inv->CloseShop();
			return true;
		}
		return false;
	}
	if (Key == MenuKey())
	{
		if (IsMenuOpen())
		{
			CloseMenu();
			return true;
		}
		if (IsGameViewportFocused() && GetPlayerController())
		{
			ToggleMenu();
			return true;
		}
		return false;
	}
	if (Key == EKeys::Escape)
	{
		if (IsMenuOpen())
		{
			CloseMenu();
			return true;
		}
		if (IsGameViewportFocused())
		{
			ShowDemoMenu(false);
			return DemoMenu != nullptr;
		}
		return false;
	}
	if ((Key == PrevPageKey() || Key == NextPageKey()) && IsMenuOpen())
	{
		SwitchPage(Key == PrevPageKey() ? -1 : 1);
		return true;
	}
	return false;
}

void UGameMenuSubsystem::SyncTabBar()
{
	const EGameMenuPage Page = GetOpenPage();
	const bool bShow = Page != EGameMenuPage::Count;
	if (!bShow)
	{
		if (TabBar && TabBar->IsInViewport())
		{
			TabBar->RemoveFromParent();
		}
		return;
	}

	APlayerController* PC = GetPlayerController();
	if (!PC)
	{
		return;
	}
	if (TabBar && TabBar->GetOwningPlayer() != PC)
	{
		TabBar->RemoveFromParent();  // 换关卡后玩家控制器换了，重建
		TabBar = nullptr;
	}
	if (!TabBar)
	{
		UClass* TabClass = LoadClass<UGameMenuTabBarWidget>(nullptr, TEXT("/Game/UI/Menu/WBP_GameMenuTabBar.WBP_GameMenuTabBar_C"));
		if (!TabClass) return;
		TabBar = CreateWidget<UGameMenuTabBarWidget>(PC, TabClass);
		if (!TabBar)
		{
			return;
		}
		TabBar->Setup(this);
	}
	if (!TabBar->IsInViewport())
	{
		TabBar->AddToViewport(GameMenuStyle::TabBarZOrder);
	}
	TabBar->SetCurrentPage(Page);
}
