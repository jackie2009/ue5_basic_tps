#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "InputCoreTypes.h"
#include "Data/ItemSystemTypes.h"
#include "basic_tps/Core/Shop/ShopSubsystem.h"
#include "ItemSystemUISubsystem.generated.h"

class APlayerController;
class AGameModeBase;
class UInventoryScreenWidget;
class UShopScreenWidget;
class UUserWidget;
class UInventoryGridComponent;
class UEquipmentComponent;
class UHeroEquipmentAvatarController;
class FItemSystemInputProcessor;

/** 跨关卡携带的背包/装备快照（不进蓝图） */
struct FItemSystemCarryOver
{
	bool bValid = false;
	bool bHadEquipment = false; // 上一关有没有装备栏组件（没有的话新关卡照常发测试装备）
	int32 Gold = 0;
	TArray<TPair<int32, FItemInstance>> BagItems; // 锚点 + 物品
	TArray<FItemInstance> Equipment;              // 下标 = EEquipSlot
};

/**
 * 道具系统 UI 入口：按键开关背包界面；首次打开时给 PlayerController 挂上背包/装备组件。
 * 自成一体，不需要修改角色或战斗代码。
 * 切关卡（传送门 / open 命令）时自动把背包、金币、装备带到新关卡：切关前快照，新关卡玩家登录后还原。
 * 快照存在 LocalPlayer 子系统里，结束 PIE / 退出游戏就没了（不是存档）。
 */
UCLASS()
class BASIC_TPS_API UItemSystemUISubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "ItemSystem")
	void ToggleInventory();

	UFUNCTION(BlueprintCallable, Category = "ItemSystem")
	void OpenInventory();

	UFUNCTION(BlueprintCallable, Category = "ItemSystem")
	void CloseInventory();

	UFUNCTION(BlueprintPure, Category = "ItemSystem")
	bool IsInventoryOpen() const;

	/** 打开营地商人的交易界面（背包界面左边换成商人栏）；背包 / 技能界面开着会先关掉 */
	void OpenShop(EShopType Type, AActor* Npc);

	UFUNCTION(BlueprintCallable, Category = "ItemSystem")
	void CloseShop();

	UFUNCTION(BlueprintPure, Category = "ItemSystem")
	bool IsShopOpen() const;

	/** 输入预处理器回调；返回 true 表示消费该按键 */
	bool HandleKeyDown(const FKey& Key, bool bIsRepeat);

	/** 按 ItemSystemUISettings::StarterItemIDs 给角色发放最小起手装备（白色 0 词缀；装备优先自动穿戴，非装备进背包） */
	UFUNCTION(BlueprintCallable, Category = "ItemSystem")
	static void GrantStarterItems(UInventoryGridComponent* Bag, UEquipmentComponent* Equipment);

	/** 读当前背包 / 装备 / 金币（玩家控制器上还没有背包组件时返回 false） */
	bool CaptureCurrentItems(FItemSystemCarryOver& Out) const;

	/** 读档用：设成跨关快照，玩家进关卡时按快照还原（不再发起手装备） */
	void SetCarryOver(const FItemSystemCarryOver& InCarryOver) { CarryOver = InCarryOver; }

private:
	APlayerController* GetPlayerController() const;
	bool IsGameViewportFocused() const;
	void EnsureComponents(APlayerController* PC, UInventoryGridComponent*& OutBag, UEquipmentComponent*& OutEquipment);
	void SeedTestItems(UInventoryGridComponent* Bag, UEquipmentComponent* Equipment);

	// ---- 跨关卡携带
	void HandlePreLoadMap(const FString& MapName);
	void HandlePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer);
	void RestoreCarryOver(UInventoryGridComponent* Bag, UEquipmentComponent* Equipment);

	FItemSystemCarryOver CarryOver;
	FDelegateHandle PreLoadMapHandle;
	FDelegateHandle PostLoginHandle;

	UPROPERTY(Transient)
	TObjectPtr<UInventoryScreenWidget> Screen;

	/** 装备外观控制器：同步主手武器与副手盾牌 Avatar */
	UPROPERTY(Transient)
	TObjectPtr<UHeroEquipmentAvatarController> EquipmentAvatarController;

	UPROPERTY(Transient)
	TObjectPtr<UShopScreenWidget> ShopScreen;

	/** 打开界面时切到 UI 输入（显示鼠标、不转视角） */
	void EnterUIInputMode(APlayerController* PC, UUserWidget* Focus);
	void LeaveUIInputMode();

	TSharedPtr<FItemSystemInputProcessor> InputProcessor;
	bool bPrevShowCursor = false;
};
