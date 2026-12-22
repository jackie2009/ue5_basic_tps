#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "basic_tps/Core/Data/HeroStaminaTypes.h"
#include "CombatHUDWidget.generated.h"

class ACombatCharacter;
class AHeroCharacter;
class ALevelMinimap;
class UBorder;
class UCanvasPanel;
class UCombatHUDRagePipWidget;
class UCombatHUDSkillSlotWidget;
class UHorizontalBox;
class UHorizontalBoxSlot;
class UImage;
class UOverlay;
class UPanelWidget;
class UProgressBar;
class USizeBox;
class UTextBlock;

/**
 * 战斗主 HUD 控件基类（对应 /Game/UI/WBP_CombatCharater）：
 * - 全部静态界面布局与样式在 WBP_CombatCharater（及子控件 WBP_HUD_RagePip / WBP_HUD_SkillSlot）内制作；
 * - C++ 仅通过 BindWidgetOptional 绑定控件并驱动运行期数据刷新与动效。
 */
UCLASS(Abstract, Blueprintable)
class BASIC_TPS_API UCombatHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 动态怒气火焰格子蓝图类（在 WBP_CombatCharater 指定 WBP_HUD_RagePip） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD")
	TSubclassOf<UCombatHUDRagePipWidget> RagePipWidgetClass;

	/** 动态技能槽位条蓝图类（在 WBP_CombatCharater 指定 WBP_HUD_SkillSlot） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD")
	TSubclassOf<UCombatHUDSkillSlotWidget> SkillSlotWidgetClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Hints")
	FText DodgeHintText = NSLOCTEXT("CombatHUD", "SprintHint", "按住加速跑");

	/** 原“闪避”那一行（控件名仍是 HintDodge*），12-11 起显示“Shift 按住加速跑” */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Hints")
	FText DodgeKeyText = NSLOCTEXT("CombatHUD", "DodgeKey", "Shift");

	/** 跳跃那一行（空格） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Hints")
	FText JumpHintText = NSLOCTEXT("CombatHUD", "JumpHint", "跳跃");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Hints")
	FText JumpKeyText = NSLOCTEXT("CombatHUD", "JumpKey", "Space");

	/** 手动触发一次四段体力条比例刷新（通常每帧自动监测，无需手动调用） */
	UFUNCTION(BlueprintCallable, Category = "HUD|Stamina")
	void RefreshStaminaZoneLayout(const TArray<int32>& ZoneCapacities);

	/** 手动刷新整个 HUD 状态（便于测试或即时同步） */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	void RefreshHUDFromHero(AHeroCharacter* InHero);

	/** 测试辅助：读取某个区域在 HorizontalBox 中的当前 Fill 权重 */
	UFUNCTION(BlueprintPure, Category = "HUD|Stamina")
	float GetAppliedStaminaZoneSlotWeight(EStaminaZone Zone) const;

	/** 测试辅助：读取某个区域当前进度条百分比 */
	UFUNCTION(BlueprintPure, Category = "HUD|Stamina")
	float GetAppliedStaminaZonePercent(EStaminaZone Zone) const;

	/** 读取底部技能槽显示文本（按技能槽位数组下标 0, 1, 2, ... 查询） */
	UFUNCTION(BlueprintPure, Category = "HUD|Hints")
	FString GetHintSkillSlotText(int32 SlotIndex) const;

	UFUNCTION(BlueprintPure, Category = "HUD|Hints")
	FString GetHintDodgeText() const;

	UFUNCTION(BlueprintPure, Category = "HUD|Hints")
	FString GetHintJumpText() const;

	UFUNCTION(BlueprintPure, Category = "HUD|Hints")
	FString GetHintSkillMenuText() const;

	/** 测试与外部查询：当前 HUD 显示的已激活怒气点数 / 下一格积累进度 / 单格状态 */
	UFUNCTION(BlueprintPure, Category = "HUD|Rage")
	int32 GetDisplayedActivatedRageCount() const { return LastAppliedFullRage; }

	UFUNCTION(BlueprintPure, Category = "HUD|Rage")
	float GetDisplayedChargingRageProgress() const { return LastAppliedChargingProgress; }

	UFUNCTION(BlueprintPure, Category = "HUD|Rage")
	bool IsRagePipActivated(int32 Index) const;

	UFUNCTION(BlueprintPure, Category = "HUD|Rage")
	bool IsRagePipCharging(int32 Index) const;

	/** 测试与外部查询：经验条当前显示的进度（0～1，带追赶动画） */
	UFUNCTION(BlueprintPure, Category = "HUD|Exp")
	float GetDisplayedExpPercent() const { return ExpShownPercent; }

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// ==================== 绑定自 WBP_CombatCharater 的控件 ====================

	// 顶部敌人血条
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> EnemyBarContainer = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> EnemyHealthFillBar = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EnemyNameText = nullptr;

	// 右上操作提示
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> HintDodgeRow = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HintDodgeLabelText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> HintJumpRow = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HintJumpKeyText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HintJumpLabelText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> HintSkillMenuRow = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HintSkillMenuKeyText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HintSkillMenuLabelText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> HintInventoryRow = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<USizeBox> HintInventoryKeySize = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HintInventoryKeyText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HintInventoryLabelText = nullptr;

	// 底部玩家状态：血条 / 怒气 / 体力
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> PlayerHealthFillBar = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> RageFlamesBox = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StaminaStatusText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> StaminaZonesBox = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UOverlay> StaminaZoneOverlay_0 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UOverlay> StaminaZoneOverlay_1 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UOverlay> StaminaZoneOverlay_2 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UOverlay> StaminaZoneOverlay_3 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> StaminaZoneBar_0 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> StaminaZoneBar_1 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> StaminaZoneBar_2 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> StaminaZoneBar_3 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> StaminaZoneDivider_0 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> StaminaZoneDivider_1 = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> StaminaZoneDivider_2 = nullptr;

	// 底部技能栏容器与技能经验条
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> SkillStripBox = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> ExpBarContainer = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ExpLeadBar = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ExpFillBar = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ExpGlowBar = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> ExpFullFlash = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ExpLevelText = nullptr;

	// 顶部轻量升级提示横幅（不暂停战斗，只显示本级 > 0 的增益与新解锁）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> LevelUpBannerBorder = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LevelUpTitleText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LevelUpDetailsText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LevelUpSkillPromptText = nullptr;

	// 药水格（在 WBP_CombatCharater 中自由摆放与编辑样式）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<USizeBox> PotionSlot = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> PotionCooldownFill = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> PotionIcon = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PotionCountText = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PotionHotkeyText = nullptr;

private:
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> MinimapPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> MinimapImage;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> MinimapEntrance;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> MinimapExit;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> MinimapFog;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> MinimapArrow;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> LevelMapOverlay;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> LevelMapImage;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> LevelMapEntrance;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> LevelMapExit;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> LevelMapFog;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LevelMapTitle;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> LevelMapArrow;

	TWeakObjectPtr<ALevelMinimap> LevelMinimap;
	TArray<TWeakObjectPtr<AActor>> MapPoints;
	FDelegateHandle MapSpawnHandle;
	FDelegateHandle MapLevelHandle;
	void TrackMapPoint(AActor* Actor);
	void UpdateMapPoints(UImage* Entrance, UImage* Exit, const FBox2d& Region, const FVector2D& Size);
	void UpdateMinimap(const AHeroCharacter* Hero);

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SessionTimeText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SessionFpsText;

	double NextStatsRefresh = 0.0;

	void InitializeBoundWidgets();
	void SyncHintKeyLabels();
	void RebuildSkillStripWidgets();
	void RebuildRageFlameWidgets(int32 MaxCount);
	void UpdateRageFlameDisplay(float CurrentRageValue, int32 MaxCount);
	void UpdateRageActivationFlash(float DeltaTime);
	void UpdateExpBar(float DeltaTime);
	void UpdateLevelUpBanner(float DeltaTime);
	void UpdatePotionSlot(AHeroCharacter* InHero);
	void UpdateSkillSlotCooldowns(AHeroCharacter* InHero, float DeltaTime);
	void ApplyDesignTimePreview();

	UFUNCTION()
	void HandleCharacterLevelUp(int32 OldLevel, int32 NewLevel, int32 GainedHP, int32 GainedConstitution);

	AHeroCharacter* ResolveHeroCharacter() const;
	ACombatCharacter* ResolveEnemyTarget(AHeroCharacter* Hero) const;
	ACombatCharacter* GetBlueprintFallbackEnemyCharacter() const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UOverlay>> StaminaZoneOverlays;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UHorizontalBoxSlot>> StaminaZoneSlots;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProgressBar>> StaminaZoneBars;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> StaminaZoneDividers;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UCombatHUDRagePipWidget>> RagePipWidgets;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UCombatHUDSkillSlotWidget>> SkillSlotWidgets;

	TArray<float> RageActivationFlashTimers;

	int32 PotionShownCharges = -1;
	float ExpShownPercent = 0.0f;
	float ExpLeadPercent = 0.0f;
	float ExpCatchupDelay = 0.0f;
	float ExpGainFlash = 0.0f;
	float ExpFullFlashAlpha = 0.0f;
	float ExpAnimTime = 0.0f;
	int32 ExpPendingWraps = 0;
	int32 ExpLastLevel = -1;
	int64 ExpLastTotal = -1;
	float LevelUpBannerElapsed = -1.0f;
	bool bShowingSkillPointHint = false;

	int32 LastAppliedZoneCapacities[HeroStaminaDefaults::ZoneCount] = { -1, -1, -1, -1 };
	int32 LastAppliedMaxRage = -1;
	int32 LastAppliedFullRage = -1;
	float LastAppliedChargingProgress = -1.0f;
	int32 PreviousActivatedRageForFlash = -1;
	bool bInitializedDynamicContainers = false;
};
