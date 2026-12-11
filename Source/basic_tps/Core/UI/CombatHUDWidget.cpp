#include "CombatHUDWidget.h"

#include "CombatHUDRagePipWidget.h"
#include "CombatHUDSkillSlotWidget.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UnrealType.h"

#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/ItemSystem/UI/Subsystem/ItemSystemUISettings.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillSystemConfigDataAsset.h"
#include "basic_tps/Core/SkillSystem/SkillSystemSettings.h"
#include "basic_tps/Core/TableData/SkillBaseVo.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"
#include "basic_tps/Core/UI/GameMenuSubsystem.h"
#include "basic_tps/Core/Targeting/CombatTargetingComponent.h"

namespace CombatHUDRuntimeStyle
{
	constexpr float HintsSmallKeyW = 42.0f;
	constexpr float HintsWideKeyW = 74.0f;
	constexpr float SkillSlotGap = 6.0f;
	constexpr float RageFlamePadX = 3.0f;

	const FLinearColor PotionKeyUsable(0.95f, 0.68f, 0.25f, 1.0f);
	const FLinearColor PotionKeyDisabled(0.45f, 0.45f, 0.45f, 1.0f);

	constexpr float ExpCatchupDelay = 0.12f;
	constexpr float ExpCatchupSpeed = 7.0f;
	constexpr float ExpWrapFillSpeed = 2.6f;
	constexpr float ExpNearFullStart = 0.85f;
}

void UCombatHUDWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	bInitializedDynamicContainers = false;
	InitializeBoundWidgets();

	if (IsDesignTime())
	{
		ApplyDesignTimePreview();
	}
	else if (AHeroCharacter* Hero = ResolveHeroCharacter())
	{
		RefreshHUDFromHero(Hero);
	}
}

void UCombatHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();

	InitializeBoundWidgets();

	if (IsValid(EnemyBarContainer))
	{
		EnemyBarContainer->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (AHeroCharacter* Hero = ResolveHeroCharacter())
	{
		RefreshHUDFromHero(Hero);
	}
}

void UCombatHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	AHeroCharacter* Hero = ResolveHeroCharacter();
	if (Hero)
	{
		RefreshHUDFromHero(Hero);
	}
	UpdateRageActivationFlash(InDeltaTime);
	UpdateExpBar(InDeltaTime);
	UpdatePotionSlot(Hero);
	UpdateSkillSlotCooldowns(Hero, InDeltaTime);
}

void UCombatHUDWidget::InitializeBoundWidgets()
{
	// 收集 WBP_CombatCharater 中固定的 4 段体力区域与 3 条分割线
	StaminaZoneOverlays = { StaminaZoneOverlay_0, StaminaZoneOverlay_1, StaminaZoneOverlay_2, StaminaZoneOverlay_3 };
	StaminaZoneBars = { StaminaZoneBar_0, StaminaZoneBar_1, StaminaZoneBar_2, StaminaZoneBar_3 };
	StaminaZoneDividers = { StaminaZoneDivider_0, StaminaZoneDivider_1, StaminaZoneDivider_2 };
	StaminaZoneSlots.Reset(HeroStaminaDefaults::ZoneCount);
	for (UOverlay* Overlay : StaminaZoneOverlays)
	{
		StaminaZoneSlots.Add(IsValid(Overlay) ? Cast<UHorizontalBoxSlot>(Overlay->Slot) : nullptr);
	}

	if (bInitializedDynamicContainers)
	{
		return;
	}
	bInitializedDynamicContainers = true;

	PotionShownCharges = -1;
	ExpLastEarnedPoints = -1;
	ExpLastTotal = -1;
	ExpPendingWraps = 0;
	for (int32 i = 0; i < HeroStaminaDefaults::ZoneCount; ++i)
	{
		LastAppliedZoneCapacities[i] = -1;
	}
	LastAppliedMaxRage = -1;
	LastAppliedFullRage = -1;
	LastAppliedChargingProgress = -1.0f;
	PreviousActivatedRageForFlash = -1;

	SyncHintKeyLabels();
	RebuildSkillStripWidgets();
	RebuildRageFlameWidgets(5);
}

void UCombatHUDWidget::SyncHintKeyLabels()
{
	if (IsValid(HintJumpKeyText))
	{
		HintJumpKeyText->SetText(JumpKeyText);
	}
	// 闪避那一行的键帽是没命名的文字控件：找行里标签以外的那个文字改成空格
	if (IsValid(HintDodgeRow))
	{
		for (UWidget* Child : HintDodgeRow->GetAllChildren())
		{
			TArray<UWidget*> Stack = { Child };
			while (Stack.Num() > 0)
			{
				UWidget* W = Stack.Pop();
				if (UTextBlock* KeyCap = Cast<UTextBlock>(W))
				{
					if (KeyCap != HintDodgeLabelText)
					{
						KeyCap->SetText(DodgeKeyText);
					}
				}
				else if (UPanelWidget* Panel = Cast<UPanelWidget>(W))
				{
					Stack.Append(Panel->GetAllChildren());
				}
			}
		}
	}

	// 菜单统一走 Tab（装备、技能都在里面，Q / E 切页）：技能那一行收起，装备那一行改成“Tab 菜单”
	if (IsValid(HintSkillMenuRow))
	{
		HintSkillMenuRow->SetVisibility(ESlateVisibility::Collapsed);
	}
	{
		const FText ToggleInvKey = UGameMenuSubsystem::MenuKey().GetDisplayName(false);
		if (IsValid(HintInventoryKeyText))
		{
			HintInventoryKeyText->SetText(ToggleInvKey);
		}
		if (IsValid(HintInventoryKeySize))
		{
			const float KeyW = (ToggleInvKey.ToString().Len() > 1)
				? CombatHUDRuntimeStyle::HintsWideKeyW
				: CombatHUDRuntimeStyle::HintsSmallKeyW;
			HintInventoryKeySize->SetWidthOverride(KeyW);
		}
	}
}

void UCombatHUDWidget::RebuildSkillStripWidgets()
{
	SkillSlotWidgets.Reset();
	if (!IsValid(SkillStripBox))
	{
		return;
	}
	SkillStripBox->ClearChildren();

	if (!SkillSlotWidgetClass)
	{
		return;
	}

	const USkillSystemSettings* SkillSettings = GetDefault<USkillSystemSettings>();
	const USkillSystemConfigDataAsset* SkillConfig = (SkillSettings && !SkillSettings->SkillConfigAsset.IsNull())
		? SkillSettings->SkillConfigAsset.LoadSynchronous() : nullptr;
	const int32 SlotCount = (SkillConfig && SkillConfig->GetSlotCount() > 0) ? SkillConfig->GetSlotCount() : 4;

	for (int32 SlotIdx = 0; SlotIdx < SlotCount; ++SlotIdx)
	{
		UCombatHUDSkillSlotWidget* SlotWidget = CreateWidget<UCombatHUDSkillSlotWidget>(this, SkillSlotWidgetClass);
		if (!SlotWidget)
		{
			continue;
		}

		FString KeyCap;
		if (SkillConfig && SkillConfig->SlotCatalogs.IsValidIndex(SlotIdx))
		{
			KeyCap = SkillConfig->SlotCatalogs[SlotIdx].KeyCapLabel.ToString();
		}
		SlotWidget->SetKeyLabel(KeyCap);
		SlotWidget->SetVisibility(ESlateVisibility::Collapsed);

		if (UHorizontalBoxSlot* FrameSlot = SkillStripBox->AddChildToHorizontalBox(SlotWidget))
		{
			FrameSlot->SetPadding(FMargin(CombatHUDRuntimeStyle::SkillSlotGap * 0.5f, 0.0f));
			FrameSlot->SetVerticalAlignment(VAlign_Center);
		}
		SkillSlotWidgets.Add(SlotWidget);
	}
}

void UCombatHUDWidget::RebuildRageFlameWidgets(int32 MaxCount)
{
	if (!IsValid(RageFlamesBox))
	{
		return;
	}

	const int32 ClampedMax = FMath::Clamp(MaxCount, 1, 10);
	if (ClampedMax == LastAppliedMaxRage && RagePipWidgets.Num() == ClampedMax)
	{
		return;
	}

	RageFlamesBox->ClearChildren();
	RagePipWidgets.Reset();
	RageActivationFlashTimers.Init(0.0f, ClampedMax);
	LastAppliedMaxRage = ClampedMax;
	LastAppliedFullRage = -1;
	LastAppliedChargingProgress = -1.0f;

	if (!RagePipWidgetClass)
	{
		return;
	}

	for (int32 i = 0; i < ClampedMax; ++i)
	{
		UCombatHUDRagePipWidget* Pip = CreateWidget<UCombatHUDRagePipWidget>(this, RagePipWidgetClass);
		if (!Pip)
		{
			continue;
		}

		if (UHorizontalBoxSlot* FlameSlot = RageFlamesBox->AddChildToHorizontalBox(Pip))
		{
			FlameSlot->SetPadding(FMargin(CombatHUDRuntimeStyle::RageFlamePadX, 0.0f));
			FlameSlot->SetHorizontalAlignment(HAlign_Center);
			FlameSlot->SetVerticalAlignment(VAlign_Center);
		}
		RagePipWidgets.Add(Pip);
	}
}

void UCombatHUDWidget::UpdateRageFlameDisplay(float CurrentRageValue, int32 MaxCount)
{
	RebuildRageFlameWidgets(MaxCount);

	const int32 PipCount = RagePipWidgets.Num();
	if (PipCount <= 0)
	{
		return;
	}

	const float ClampedRage = FMath::Clamp(CurrentRageValue, 0.0f, static_cast<float>(PipCount));
	const int32 FullCharges = FMath::Clamp(FMath::FloorToInt(ClampedRage + 1e-4f), 0, PipCount);
	const float ChargingFrac = (FullCharges < PipCount) ? FMath::Clamp(ClampedRage - static_cast<float>(FullCharges), 0.0f, 1.0f) : 0.0f;

	if (PreviousActivatedRageForFlash >= 0 && FullCharges > PreviousActivatedRageForFlash)
	{
		for (int32 idx = PreviousActivatedRageForFlash; idx < FullCharges && idx < RageActivationFlashTimers.Num(); ++idx)
		{
			RageActivationFlashTimers[idx] = 0.35f;
		}
	}
	PreviousActivatedRageForFlash = FullCharges;

	if (FullCharges == LastAppliedFullRage && FMath::IsNearlyEqual(ChargingFrac, LastAppliedChargingProgress, 1e-3f))
	{
		return;
	}
	LastAppliedFullRage = FullCharges;
	LastAppliedChargingProgress = ChargingFrac;

	for (int32 i = 0; i < PipCount; ++i)
	{
		UCombatHUDRagePipWidget* Pip = RagePipWidgets[i];
		if (!IsValid(Pip))
		{
			continue;
		}
		const bool bActivated = (i < FullCharges);
		const bool bCharging = (!bActivated && i == FullCharges && ChargingFrac > 1e-3f);
		const bool bPlayingFlash = RageActivationFlashTimers.IsValidIndex(i) && RageActivationFlashTimers[i] > 0.0f;
		Pip->SetPipState(bActivated, bCharging, ChargingFrac, bPlayingFlash);
	}
}

void UCombatHUDWidget::UpdateRageActivationFlash(float DeltaTime)
{
	if (DeltaTime <= 0.0f)
	{
		return;
	}

	constexpr float FlashDuration = 0.35f;
	for (int32 i = 0; i < RageActivationFlashTimers.Num() && i < RagePipWidgets.Num(); ++i)
	{
		if (RageActivationFlashTimers[i] <= 0.0f)
		{
			continue;
		}
		RageActivationFlashTimers[i] = FMath::Max(0.0f, RageActivationFlashTimers[i] - DeltaTime);
		if (IsValid(RagePipWidgets[i]))
		{
			RagePipWidgets[i]->ApplyActivationFlash(RageActivationFlashTimers[i] / FlashDuration);
		}
	}
}

void UCombatHUDWidget::UpdateExpBar(float DeltaTime)
{
	if (!IsValid(ExpBarContainer) || !IsValid(ExpFillBar))
	{
		return;
	}

	// 营地里经验会被清空，不显示经验条
	const USkillSystemSettings* SkillSettings = GetDefault<USkillSystemSettings>();
	const bool bInCamp = SkillSettings && !SkillSettings->CampLevel.IsNull()
		&& UGameplayStatics::GetCurrentLevelName(this, true) == SkillSettings->CampLevel.GetAssetName();
	ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	USkillProgressionSubsystem* Progression = LocalPlayer ? LocalPlayer->GetSubsystem<USkillProgressionSubsystem>() : nullptr;
	if (bInCamp || !Progression)
	{
		ExpBarContainer->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	ExpBarContainer->SetVisibility(ESlateVisibility::HitTestInvisible);

	int32 InStep = 0;
	int32 Required = 0;
	float Target = 0.0f;
	Progression->GetNextPointExpProgress(InStep, Required, Target);
	const int32 Earned = Progression->GetEarnedSkillPoints();
	const int64 Total = Progression->GetTotalSkillExp();

	if (ExpLastEarnedPoints < 0 || Total < ExpLastTotal || Earned < ExpLastEarnedPoints)
	{
		ExpShownPercent = Target;
		ExpLeadPercent = Target;
		ExpPendingWraps = 0;
		ExpGainFlash = 0.0f;
		ExpFullFlashAlpha = 0.0f;
	}
	else
	{
		if (Earned > ExpLastEarnedPoints)
		{
			ExpPendingWraps += Earned - ExpLastEarnedPoints;
		}
		if (Total > ExpLastTotal)
		{
			ExpGainFlash = 1.0f;
			ExpCatchupDelay = CombatHUDRuntimeStyle::ExpCatchupDelay;
		}
	}
	ExpLastEarnedPoints = Earned;
	ExpLastTotal = Total;

	ExpAnimTime += DeltaTime;
	ExpCatchupDelay = FMath::Max(0.0f, ExpCatchupDelay - DeltaTime);

	if (ExpPendingWraps > 0)
	{
		ExpLeadPercent = 1.0f;
		if (ExpCatchupDelay <= 0.0f)
		{
			ExpShownPercent = FMath::Min(1.0f, ExpShownPercent + CombatHUDRuntimeStyle::ExpWrapFillSpeed * DeltaTime);
			if (ExpShownPercent >= 1.0f)
			{
				--ExpPendingWraps;
				ExpFullFlashAlpha = 1.0f;
				ExpShownPercent = 0.0f;
				ExpLeadPercent = ExpPendingWraps > 0 ? 1.0f : Target;
				ExpCatchupDelay = CombatHUDRuntimeStyle::ExpCatchupDelay;
			}
		}
	}
	else
	{
		ExpLeadPercent = Target;
		if (ExpCatchupDelay <= 0.0f)
		{
			ExpShownPercent = FMath::FInterpTo(ExpShownPercent, Target, DeltaTime, CombatHUDRuntimeStyle::ExpCatchupSpeed);
			if (FMath::Abs(ExpShownPercent - Target) < 0.002f)
			{
				ExpShownPercent = Target;
			}
		}
	}

	ExpGainFlash = FMath::Max(0.0f, ExpGainFlash - DeltaTime * 3.0f);
	ExpFullFlashAlpha = FMath::Max(0.0f, ExpFullFlashAlpha - DeltaTime * 2.2f);

	if (IsValid(ExpLeadBar))
	{
		ExpLeadBar->SetPercent(ExpLeadPercent);
	}
	ExpFillBar->SetPercent(ExpShownPercent);

	const float NearFull = FMath::Clamp(
		(ExpShownPercent - CombatHUDRuntimeStyle::ExpNearFullStart) / (1.0f - CombatHUDRuntimeStyle::ExpNearFullStart),
		0.0f, 1.0f);
	const float Breath = 0.5f + 0.5f * FMath::Sin(ExpAnimTime * FMath::Lerp(3.0f, 6.0f, NearFull));
	const float GlowAlpha = FMath::Max(NearFull * (0.18f + 0.32f * Breath), ExpGainFlash * 0.55f);
	if (IsValid(ExpGlowBar))
	{
		ExpGlowBar->SetPercent(ExpShownPercent);
		ExpGlowBar->SetRenderOpacity(GlowAlpha);
	}
	if (IsValid(ExpFullFlash))
	{
		ExpFullFlash->SetRenderOpacity(FMath::Square(ExpFullFlashAlpha) * 0.9f);
	}
}

void UCombatHUDWidget::RefreshStaminaZoneLayout(const TArray<int32>& ZoneCapacities)
{
	if (StaminaZoneOverlays.Num() != HeroStaminaDefaults::ZoneCount
		|| StaminaZoneSlots.Num() != HeroStaminaDefaults::ZoneCount)
	{
		InitializeBoundWidgets();
	}
	if (StaminaZoneOverlays.Num() != HeroStaminaDefaults::ZoneCount
		|| StaminaZoneSlots.Num() != HeroStaminaDefaults::ZoneCount)
	{
		return;
	}

	static const int32 Defaults[HeroStaminaDefaults::ZoneCount] = {
		HeroStaminaDefaults::DefaultExhaustedCapacity,
		HeroStaminaDefaults::DefaultFatiguedCapacity,
		HeroStaminaDefaults::DefaultNormalCapacity,
		HeroStaminaDefaults::DefaultVigorousCapacity
	};

	int32 Normalized[HeroStaminaDefaults::ZoneCount];
	bool bChanged = false;
	for (int32 i = 0; i < HeroStaminaDefaults::ZoneCount; ++i)
	{
		Normalized[i] = ZoneCapacities.IsValidIndex(i) ? FMath::Max(0, ZoneCapacities[i]) : Defaults[i];
		if (Normalized[i] != LastAppliedZoneCapacities[i])
		{
			bChanged = true;
		}
	}

	if (!bChanged)
	{
		return;
	}

	for (int32 i = 0; i < HeroStaminaDefaults::ZoneCount; ++i)
	{
		LastAppliedZoneCapacities[i] = Normalized[i];
		const bool bVisible = Normalized[i] > 0;
		if (UOverlay* Overlay = StaminaZoneOverlays[i])
		{
			Overlay->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		}
		if (UHorizontalBoxSlot* HSlot = StaminaZoneSlots[i])
		{
			FSlateChildSize FillSize(ESlateSizeRule::Fill);
			FillSize.Value = bVisible ? static_cast<float>(Normalized[i]) : 0.0f;
			HSlot->SetSize(FillSize);
		}
	}

	// 仅在左右均存在有效可见区域时显示分割线
	for (int32 d = 0; d < StaminaZoneDividers.Num(); ++d)
	{
		bool bHasLeft = false;
		for (int32 l = 0; l <= d; ++l)
		{
			if (Normalized[l] > 0)
			{
				bHasLeft = true;
				break;
			}
		}
		bool bHasRight = false;
		for (int32 r = d + 1; r < HeroStaminaDefaults::ZoneCount; ++r)
		{
			if (Normalized[r] > 0)
			{
				bHasRight = true;
				break;
			}
		}
		if (UBorder* Div = StaminaZoneDividers[d])
		{
			Div->SetVisibility((bHasLeft && bHasRight) ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		}
	}
}

void UCombatHUDWidget::ApplyDesignTimePreview()
{
	if (IsValid(EnemyBarContainer))
	{
		EnemyBarContainer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (IsValid(EnemyHealthFillBar))
	{
		EnemyHealthFillBar->SetPercent(0.65f);
	}
	if (IsValid(EnemyNameText))
	{
		EnemyNameText->SetText(FText::FromString(TEXT("骷髏戰士")));
	}
	if (IsValid(PlayerHealthFillBar))
	{
		PlayerHealthFillBar->SetPercent(0.82f);
	}

	const USkillSystemSettings* SkillSettings = GetDefault<USkillSystemSettings>();
	const USkillSystemConfigDataAsset* SkillConfig = (SkillSettings && !SkillSettings->SkillConfigAsset.IsNull())
		? SkillSettings->SkillConfigAsset.LoadSynchronous() : nullptr;

	for (int32 SlotIdx = 0; SlotIdx < SkillSlotWidgets.Num(); ++SlotIdx)
	{
		if (UCombatHUDSkillSlotWidget* SlotWidget = SkillSlotWidgets[SlotIdx])
		{
			FString KeyCap;
			if (SkillConfig && SkillConfig->SlotCatalogs.IsValidIndex(SlotIdx))
			{
				KeyCap = SkillConfig->SlotCatalogs[SlotIdx].KeyCapLabel.ToString();
			}
			const float PreviewCd = (SlotIdx == 1) ? 0.4f : -1.0f;
			SlotWidget->SetDesignTimePreview(KeyCap, FString::Printf(TEXT("技能槽 %d"), SlotIdx + 1), PreviewCd);
		}
	}

	if (IsValid(HintDodgeLabelText))
	{
		HintDodgeLabelText->SetText(DodgeHintText);
	}
	if (IsValid(HintJumpLabelText))
	{
		HintJumpLabelText->SetText(JumpHintText);
	}

	UpdateRageFlameDisplay(2.6f, 5);

	const TArray<int32> DefaultCaps = {
		HeroStaminaDefaults::DefaultExhaustedCapacity,
		HeroStaminaDefaults::DefaultFatiguedCapacity,
		HeroStaminaDefaults::DefaultNormalCapacity,
		HeroStaminaDefaults::DefaultVigorousCapacity
	};
	RefreshStaminaZoneLayout(DefaultCaps);
	for (UProgressBar* Bar : StaminaZoneBars)
	{
		if (IsValid(Bar))
		{
			Bar->SetPercent(1.0f);
		}
	}

	if (IsValid(StaminaStatusText))
	{
		const AHeroCharacter* DefaultHero = GetDefault<AHeroCharacter>();
		const int32 VigorousBonusPct = DefaultHero
			? FMath::RoundToInt(FMath::Max(0.0f, DefaultHero->VigorousAttackDamageMultiplier - 1.0f) * 100.0f)
			: 15;
		StaminaStatusText->SetText(FText::FromString(FString::Printf(TEXT("活力:攻击收益有额外加成%d%%"), VigorousBonusPct)));
		StaminaStatusText->SetColorAndOpacity(FSlateColor(FLinearColor(0.32f, 0.96f, 0.48f, 1.0f)));
	}

	if (IsValid(ExpBarContainer))
	{
		ExpBarContainer->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	if (IsValid(ExpFillBar))
	{
		ExpFillBar->SetPercent(0.35f);
	}
	if (IsValid(ExpLeadBar))
	{
		ExpLeadBar->SetPercent(0.35f);
	}
}

void UCombatHUDWidget::RefreshHUDFromHero(AHeroCharacter* InHero)
{
	if (!bInitializedDynamicContainers)
	{
		InitializeBoundWidgets();
	}
	if (!IsValid(InHero))
	{
		return;
	}

	// 1. 玩家血条
	if (IsValid(PlayerHealthFillBar) && IsValid(InHero->CharacterDataComp))
	{
		const int32 MaxHP = InHero->CharacterDataComp->GetMaxHP();
		const int32 CurHP = InHero->CharacterDataComp->GetCurrentHP();
		const float HPPercent = (MaxHP > 0) ? FMath::Clamp(static_cast<float>(CurHP) / static_cast<float>(MaxHP), 0.0f, 1.0f) : 0.0f;
		PlayerHealthFillBar->SetPercent(HPPercent);
	}

	// 2. 怒气火焰
	UpdateRageFlameDisplay(InHero->GetCurrentRage(), InHero->GetMaxRageCharges());

	// 3. 四段动态比例体力条
	const TArray<int32> ZoneCaps = InHero->GetNormalizedStaminaZoneCapacities();
	RefreshStaminaZoneLayout(ZoneCaps);
	for (int32 i = 0; i < HeroStaminaDefaults::ZoneCount && i < StaminaZoneBars.Num(); ++i)
	{
		if (UProgressBar* Bar = StaminaZoneBars[i])
		{
			Bar->SetPercent(InHero->GetStaminaZoneFillPercent(static_cast<EStaminaZone>(i)));
		}
	}

	// 3.5 体力条上方状态说明
	const EStaminaZone CurrentStaminaZone = InHero->GetCurrentStaminaZone();
	if (IsValid(StaminaStatusText))
	{
		switch (CurrentStaminaZone)
		{
		case EStaminaZone::Exhausted:
			StaminaStatusText->SetText(FText::FromString(TEXT("无力:大量行为不可执行")));
			StaminaStatusText->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.36f, 0.32f, 1.0f)));
			break;
		case EStaminaZone::Fatigued:
		{
			const float FatiguedMult = InHero->GetAttackDamageMultiplierForZone(EStaminaZone::Fatigued);
			const int32 ReducePct = FMath::RoundToInt(FMath::Max(0.0f, 1.0f - FatiguedMult) * 100.0f);
			StaminaStatusText->SetText(FText::FromString(FString::Printf(TEXT("疲劳:攻击输出会减弱%d%%"), ReducePct)));
			StaminaStatusText->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.72f, 0.25f, 1.0f)));
			break;
		}
		case EStaminaZone::Vigorous:
		{
			const float VigorousMult = InHero->GetAttackDamageMultiplierForZone(EStaminaZone::Vigorous);
			const int32 BonusPct = FMath::RoundToInt(FMath::Max(0.0f, VigorousMult - 1.0f) * 100.0f);
			StaminaStatusText->SetText(FText::FromString(FString::Printf(TEXT("活力:攻击收益有额外加成%d%%"), BonusPct)));
			StaminaStatusText->SetColorAndOpacity(FSlateColor(FLinearColor(0.32f, 0.96f, 0.48f, 1.0f)));
			break;
		}
		case EStaminaZone::Normal:
		default:
			StaminaStatusText->SetText(FText::FromString(TEXT("正常")));
			StaminaStatusText->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.90f, 0.82f, 1.0f)));
			break;
		}
	}

	// 4. 底部技能名条与右上角动态提示
	const bool bExhausted = (CurrentStaminaZone == EStaminaZone::Exhausted);
	for (int32 SlotIdx = 0; SlotIdx < SkillSlotWidgets.Num(); ++SlotIdx)
	{
		UCombatHUDSkillSlotWidget* SlotWidget = SkillSlotWidgets[SlotIdx];
		if (!IsValid(SlotWidget))
		{
			continue;
		}

		const int32 EquippedID = InHero->GetEquippedSkillID(SlotIdx);
		const FString Name = InHero->GetEquippedSkillDisplayName(SlotIdx);
		const bool bVisible = (EquippedID > 0 && !Name.IsEmpty());

		bool bRequiresStamina = true;
		if (EquippedID > 0)
		{
			if (UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::Get())
			{
				if (const TArray<FSkillBaseVo*>* Levels = Tables->SkillBaseMap.Find(EquippedID))
				{
					if (Levels->Num() > 0 && (*Levels)[0] && (*Levels)[0]->Spell <= 0)
					{
						bRequiresStamina = false;
					}
				}
			}
		}
		const bool bSlotUsable = (EquippedID > 0) && (!bRequiresStamina || !bExhausted)
			&& InHero->HasEnoughRage(InHero->GetSkillRageCostByID(EquippedID))
			&& (!IsValid(InHero->SkillComp) || (InHero->SkillComp->IsSkillReady(EquippedID) && InHero->SkillComp->CanCastSkillNow(EquippedID)));
		SlotWidget->RefreshSlotDisplay(Name, bVisible, bSlotUsable);
	}

	if (IsValid(HintDodgeLabelText))
	{
		HintDodgeLabelText->SetText(DodgeHintText);
	}
	if (IsValid(HintJumpLabelText))
	{
		HintJumpLabelText->SetText(JumpHintText);
	}
	if (IsValid(HintDodgeRow))
	{
		HintDodgeRow->SetRenderOpacity(!bExhausted ? 1.0f : 0.42f);
	}
	if (IsValid(HintJumpRow))
	{
		// 这一行现在是“Shift 加速跑”：疲劳区 / 无力区不能跑
		HintJumpRow->SetRenderOpacity(InHero->HasSprintStamina() ? 1.0f : 0.42f);
	}

	const USkillProgressionSubsystem* SkillSub = USkillProgressionSubsystem::GetForActor(InHero);
	const int32 AvailableSkillPts = SkillSub ? SkillSub->GetAvailableSkillPoints() : 0;
	if (IsValid(HintInventoryLabelText))
	{
		if (AvailableSkillPts > 0)
		{
			HintInventoryLabelText->SetText(FText::FromString(FString::Printf(TEXT("菜单 (+%d技能点)"), AvailableSkillPts)));
			HintInventoryLabelText->SetColorAndOpacity(FSlateColor(FLinearColor(0.98f, 0.82f, 0.36f, 1.0f)));
		}
		else
		{
			HintInventoryLabelText->SetText(FText::FromString(TEXT("菜单")));
			HintInventoryLabelText->SetColorAndOpacity(FSlateColor(FLinearColor(0.94f, 0.89f, 0.76f, 1.0f)));
		}
	}

	// 5. 顶部敌人血条与名称
	ACombatCharacter* Enemy = ResolveEnemyTarget(InHero);
	if (IsValid(EnemyBarContainer))
	{
		if (IsValid(Enemy) && Enemy->IsAlive() && IsValid(Enemy->CharacterDataComp))
		{
			EnemyBarContainer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			if (IsValid(EnemyHealthFillBar))
			{
				const int32 MaxHP = Enemy->CharacterDataComp->GetMaxHP();
				const int32 CurHP = Enemy->CharacterDataComp->GetCurrentHP();
				const float EnemyPct = (MaxHP > 0) ? FMath::Clamp(static_cast<float>(CurHP) / static_cast<float>(MaxHP), 0.0f, 1.0f) : 0.0f;
				EnemyHealthFillBar->SetPercent(EnemyPct);
			}
			if (IsValid(EnemyNameText))
			{
				EnemyNameText->SetText(FText::FromString(Enemy->CharacterDataComp->displayName));
			}
		}
		else
		{
			EnemyBarContainer->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UCombatHUDWidget::UpdatePotionSlot(AHeroCharacter* InHero)
{
	if (!IsValid(InHero) || !IsValid(PotionSlot))
	{
		return;
	}

	if (PotionShownCharges != InHero->PotionCharges)
	{
		PotionShownCharges = InHero->PotionCharges;
		if (IsValid(PotionCountText))
		{
			PotionCountText->SetText(FText::AsNumber(PotionShownCharges));
			PotionCountText->SetRenderOpacity(PotionShownCharges > 0 ? 1.0f : 0.55f);
		}
		if (IsValid(PotionIcon))
		{
			PotionIcon->SetRenderOpacity(PotionShownCharges > 0 ? 1.0f : 0.45f);
		}
	}

	const float Remain = InHero->GetPotionCooldownRemaining();
	if (IsValid(PotionCooldownFill))
	{
		const bool bCoolingDown = Remain > 0.0f && InHero->PotionCooldown > 0.0f;
		if (bCoolingDown)
		{
			PotionCooldownFill->SetPercent(1.0f - Remain / InHero->PotionCooldown);
		}
		PotionCooldownFill->SetVisibility(bCoolingDown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (IsValid(PotionHotkeyText))
	{
		const bool bUsable = InHero->PotionCharges > 0 && Remain <= 0.0f;
		PotionHotkeyText->SetColorAndOpacity(FSlateColor(bUsable
			? CombatHUDRuntimeStyle::PotionKeyUsable
			: CombatHUDRuntimeStyle::PotionKeyDisabled));
	}
}

void UCombatHUDWidget::UpdateSkillSlotCooldowns(AHeroCharacter* InHero, float DeltaTime)
{
	for (int32 SlotIdx = 0; SlotIdx < SkillSlotWidgets.Num(); ++SlotIdx)
	{
		UCombatHUDSkillSlotWidget* SlotWidget = SkillSlotWidgets[SlotIdx];
		if (!IsValid(SlotWidget))
		{
			continue;
		}
		const int32 SkillID = IsValid(InHero) ? InHero->GetEquippedSkillID(SlotIdx) : 0;
		const float Cd = (SkillID > 0 && IsValid(InHero->SkillComp))
			? InHero->SkillComp->GetSkillCooldownFraction(SkillID)
			: 0.0f;
		SlotWidget->UpdateCooldownVisual(Cd, SkillID > 0, DeltaTime);
	}
}

float UCombatHUDWidget::GetAppliedStaminaZoneSlotWeight(EStaminaZone Zone) const
{
	const int32 Index = static_cast<int32>(Zone);
	if (StaminaZoneSlots.IsValidIndex(Index) && IsValid(StaminaZoneSlots[Index]))
	{
		return StaminaZoneSlots[Index]->GetSize().Value;
	}
	return 0.0f;
}

float UCombatHUDWidget::GetAppliedStaminaZonePercent(EStaminaZone Zone) const
{
	const int32 Index = static_cast<int32>(Zone);
	if (StaminaZoneBars.IsValidIndex(Index) && IsValid(StaminaZoneBars[Index]))
	{
		return StaminaZoneBars[Index]->GetPercent();
	}
	return 0.0f;
}

FString UCombatHUDWidget::GetHintSkillSlotText(int32 SlotIndex) const
{
	return (SkillSlotWidgets.IsValidIndex(SlotIndex) && IsValid(SkillSlotWidgets[SlotIndex]))
		? SkillSlotWidgets[SlotIndex]->GetDisplayedLabelText()
		: FString();
}

FString UCombatHUDWidget::GetHintDodgeText() const
{
	return IsValid(HintDodgeLabelText) ? HintDodgeLabelText->GetText().ToString() : FString();
}

FString UCombatHUDWidget::GetHintJumpText() const
{
	return IsValid(HintJumpLabelText) ? HintJumpLabelText->GetText().ToString() : FString();
}

FString UCombatHUDWidget::GetHintSkillMenuText() const
{
	return IsValid(HintSkillMenuLabelText) ? HintSkillMenuLabelText->GetText().ToString() : FString();
}

bool UCombatHUDWidget::IsRagePipActivated(int32 Index) const
{
	return Index >= 0 && Index < LastAppliedFullRage;
}

bool UCombatHUDWidget::IsRagePipCharging(int32 Index) const
{
	return Index >= 0 && Index == LastAppliedFullRage && LastAppliedChargingProgress > 1e-3f;
}

AHeroCharacter* UCombatHUDWidget::ResolveHeroCharacter() const
{
	if (APawn* OwningPawn = GetOwningPlayerPawn())
	{
		if (AHeroCharacter* Hero = Cast<AHeroCharacter>(OwningPawn))
		{
			return Hero;
		}
	}
	if (APlayerController* PC = GetOwningPlayer())
	{
		return Cast<AHeroCharacter>(PC->GetPawn());
	}
	return nullptr;
}

ACombatCharacter* UCombatHUDWidget::ResolveEnemyTarget(AHeroCharacter* Hero) const
{
	if (IsValid(Hero) && IsValid(Hero->TargetingComp))
	{
		if (ACombatCharacter* Targeted = Cast<ACombatCharacter>(Hero->TargetingComp->GetSelectedTarget()))
		{
			if (Targeted != Hero && Targeted->IsAlive())
			{
				return Targeted;
			}
		}
	}

	if (ACombatCharacter* Fallback = GetBlueprintFallbackEnemyCharacter())
	{
		if (Fallback != Hero && Fallback->IsAlive())
		{
			return Fallback;
		}
	}

	return nullptr;
}

ACombatCharacter* UCombatHUDWidget::GetBlueprintFallbackEnemyCharacter() const
{
	if (FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(GetClass(), TEXT("character")))
	{
		return Cast<ACombatCharacter>(Prop->GetObjectPropertyValue_InContainer(this));
	}
	return nullptr;
}
