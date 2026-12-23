#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "GameMenuSubsystem.generated.h"

class APlayerController;
class FGameMenuInputProcessor;
class UDemoMenuWidget;
class UWidget;
class UGameMenuTabBarWidget;
class UItemSystemUISubsystem;
class USkillProgressionSubsystem;

/** 菜单页（顺序就是顶部页签的顺序，Q / E 按这个顺序切换） */
UENUM(BlueprintType)
enum class EGameMenuPage : uint8
{
	Equipment UMETA(DisplayName = "装备"),
	Skills UMETA(DisplayName = "技能"),
	Count UMETA(Hidden)
};

/**
 * 主菜单入口（第三人称：左手不离开 WASD）。
 * Tab 打开 / 关闭菜单（每次默认打开背包），菜单打开时 Q / E 切换上一页 / 下一页，
 * 顶部页签也可以鼠标点。各页还是原来的界面（装备 = 背包装备界面，技能 = 技能面板），I / K / Esc 照常可用。
 */
UCLASS()
class BASIC_TPS_API UGameMenuSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void PlayerControllerChanged(APlayerController* NewPlayerController) override;

	/** 菜单关闭时默认打开背包，已打开时（无论当前在哪一页）关闭菜单。 */
	UFUNCTION(BlueprintCallable, Category = "GameMenu")
	void ToggleMenu();

	UFUNCTION(BlueprintCallable, Category = "GameMenu")
	void OpenPage(EGameMenuPage Page);

	UFUNCTION(BlueprintCallable, Category = "GameMenu")
	void CloseMenu();

	UFUNCTION(BlueprintPure, Category = "GameMenu")
	bool IsMenuOpen() const;

	/** 当前打开的页（菜单没开时返回 Count） */
	UFUNCTION(BlueprintPure, Category = "GameMenu")
	EGameMenuPage GetOpenPage() const;

	/** 菜单键 / 上一页 / 下一页（HUD 提示也读这里） */
	static const FKey& MenuKey();
	static const FKey& PrevPageKey();
	static const FKey& NextPageKey();
	static FText GetPageTitle(EGameMenuPage Page);

	bool HandleKeyDown(const FKey& Key, bool bIsRepeat);
	/** 每个 Slate 帧调一次：菜单开着就显示顶部页签，关了就收掉（I / K 直接打开的页也一样） */
	void SyncTabBar();

private:
	void ShowIntro();
	void ShowDemoMenu(bool bIntro);
	void ContinueGame();
	void ReturnToCamp();

	UPROPERTY(Transient)
	TObjectPtr<UDemoMenuWidget> DemoMenu;

	TWeakObjectPtr<UWidget> OpenLevelMap;
	bool bShowingIntro = false;
	bool bPreviousCursor = false;

	APlayerController* GetPlayerController() const;
	UItemSystemUISubsystem* GetInventory() const;
	USkillProgressionSubsystem* GetSkills() const;
	bool IsGameViewportFocused() const;
	void SwitchPage(int32 Step);

	TSharedPtr<FGameMenuInputProcessor> InputProcessor;

	UPROPERTY(Transient)
	TObjectPtr<UGameMenuTabBarWidget> TabBar;
};
