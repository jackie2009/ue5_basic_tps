#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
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
class USplineComponent;
class UTextBlock;
class UWidgetSwitcher;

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
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Hints")
	FText DodgeHintText = NSLOCTEXT("CombatHUD", "DodgeHint", "闪避");

	/** 闪避按键提示 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Hints")
	FText DodgeKeyText = NSLOCTEXT("CombatHUD", "DodgeKey", "Space");

	/** 跳跃提示 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Hints")
	FText JumpHintText = NSLOCTEXT("CombatHUD", "JumpHint", "跳跃");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD|Hints")
	FText JumpKeyText = NSLOCTEXT("CombatHUD", "JumpKey", "LCtrl");

	/** 手动刷新整个 HUD 状态（便于测试或即时同步） */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	void RefreshHUDFromHero(AHeroCharacter* InHero);

	/** 读取技能槽对应的技能名（按技能槽位数组下标 0, 1, 2, ... 查询） */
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

	// 底部玩家状态：血条 / 怒气
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> PlayerHealthFillBar = nullptr;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> RageDiamonds = nullptr;

	// 左下角技能组和经验条
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> SkillDiamonds = nullptr;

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

	// 人物身旁绿色体力圈（满体力自动隐藏，由 WBP_CombatCharater 指定材质 M_HUD_StaminaRing）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> StaminaRingImage = nullptr;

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
	TObjectPtr<UImage> MinimapCamp;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> MinimapBoss;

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
	TObjectPtr<UImage> LevelMapCamp;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> LevelMapBoss;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> LevelMapFog;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LevelMapTitle;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> LevelMapArrow;

	// 每段路线对应一个 UMG 文案页，末页为完成态。所有图标样式和位置均在 WBP 中编辑。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> HuntPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidgetSwitcher> HuntStep;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HuntProgress;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HuntDistance;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> HuntBearing;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> HuntMiniDot;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> HuntMapDot;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> HuntMiniGoal;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> HuntMapGoal;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HuntMapCaption;

	// 顶部水平方向罗盘条（替代右下角小地图，样式排版在 WBP_CombatCharater 中编辑）
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UCanvasPanel> CompassPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> CompassStripImage;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassDir_N;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassDir_NE;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassDir_E;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassDir_SE;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassDir_S;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassDir_SW;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassDir_W;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassDir_NW;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> CompassCampIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> CompassBossIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> CompassExitIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CompassFocusDistanceText;

	TMap<int32, TWeakObjectPtr<USplineComponent>> HuntTrails;
	TMap<int32, TWeakObjectPtr<AActor>> HuntTargets;
	TWeakObjectPtr<AActor> CampLandmark;
	int32 LastHuntStep = INDEX_NONE;
	int32 LastHuntMeters = INDEX_NONE;
	TWeakObjectPtr<ALevelMinimap> LevelMinimap;
	TArray<TWeakObjectPtr<AActor>> MapPoints;
	FDelegateHandle MapSpawnHandle;
	FDelegateHandle MapLevelHandle;
	void TrackMapPoint(AActor* Actor);
	void UpdateMapPoints(UImage* Entrance, UImage* Exit, const FBox2d& Region, const FVector2D& Size);
	void UpdatePermanentMapLandmarks(UImage* CampIcon, UImage* BossTemplate, const FBox2d& Region, const FVector2D& Size, bool bFullMap, int32 ActiveHuntingOrder);
	void UpdateCompassBar(const AHeroCharacter* Hero, int32 ActiveHuntingOrder);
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
	void UpdateStaminaRing(AHeroCharacter* InHero, float DeltaTime);
	void ApplyDesignTimePreview();

	UFUNCTION()
	void HandleCharacterLevelUp(int32 OldLevel, int32 NewLevel, int32 GainedHP);

	AHeroCharacter* ResolveHeroCharacter() const;
	ACombatCharacter* ResolveEnemyTarget(AHeroCharacter* Hero) const;
	ACombatCharacter* GetBlueprintFallbackEnemyCharacter() const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UCombatHUDRagePipWidget>> RagePipWidgets;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UCombatHUDSkillSlotWidget>> SkillSlotWidgets;

	TArray<float> RageActivationFlashTimers;

	int32 PotionShownCharges = -1;
	float StaminaRingOpacity = 0.0f;
	float StaminaFullHoldTimer = 0.0f;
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

	int32 LastAppliedMaxRage = -1;
	int32 LastAppliedFullRage = -1;
	float LastAppliedChargingProgress = -1.0f;
	int32 PreviousActivatedRageForFlash = -1;
	bool bInitializedDynamicContainers = false;
};
