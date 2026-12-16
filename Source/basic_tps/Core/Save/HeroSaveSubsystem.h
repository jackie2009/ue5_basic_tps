#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "basic_tps/Core/ItemSystem/UI/Subsystem/ItemSystemUISubsystem.h"
#include "HeroSaveSubsystem.generated.h"

class ULocalPlayer;
class UHeroSaveGame;

/**
 * 编辑器自动存盘（测试多关卡用）：只在编辑器里创建（WITH_EDITOR），打包的 exe 没有这个子系统，每次都是新角色。
 * - 开始游戏、本地玩家创建时读档，把数据交给各自的系统（等级、技能栏、背包装备、血瓶）；
 * - 切关卡前、结束 PIE 时（编辑器 PrePIEEnded，英雄和背包还没销毁）、以及每 15 秒自动存一次；
 * - 只存英雄本身，不存关卡、怪物、掉落。
 * 控制台：Save.Now 立刻存；Save.Reset 删档（本次游戏不再自动存，下次开始就是新角色）；Save.EditorHero 0 关闭。
 */
UCLASS()
class BASIC_TPS_API UHeroSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 立刻存一次；返回是否写盘成功 */
	bool SaveNow();

	/** 删除存档，本次游戏不再自动存 */
	void ResetSave();

	static const TCHAR* SlotName;

private:
	void HandleLocalPlayerAdded(ULocalPlayer* LocalPlayer);
	void HandlePreLoadMap(const FString& MapName);
	void HandleWorldBeginTearDown(UWorld* World);
	/** 编辑器结束 PIE 的最开始（英雄和背包都还在）存一次 */
	void HandlePrePIEEnded(const bool bIsSimulating);
	bool HandleAutoSaveTick(float DeltaTime);

	void ApplySave(ULocalPlayer* LocalPlayer, const UHeroSaveGame* Save);
	ULocalPlayer* GetPrimaryLocalPlayer() const;
	bool IsSavingEnabled() const;

	/** 读档已应用（或者没有存档）之后才允许存，防止新角色的初始状态盖掉存档 */
	bool bReadyToSave = false;
	bool bDisabledThisSession = false;

	/** 最后一次成功拿到的道具快照（背包还没生成时沿用它，不会把道具存丢） */
	FItemSystemCarryOver LastItems;
	int32 LastPotionCharges = -1;

	FDelegateHandle LocalPlayerAddedHandle;
	FDelegateHandle PreLoadMapHandle;
	FDelegateHandle TearDownHandle;
	FDelegateHandle PrePIEEndedHandle;
	FTSTicker::FDelegateHandle TickerHandle;
};
