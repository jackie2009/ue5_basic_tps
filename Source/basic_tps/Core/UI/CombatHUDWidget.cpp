#include "CombatHUDWidget.h"

#include "CombatHUDRagePipWidget.h"
#include "CombatHUDSkillSlotWidget.h"
#include "SessionStats.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "basic_tps/Core/World/LevelMinimap.h"
#include "basic_tps/Core/World/PortalActor.h"
#include "basic_tps/Core/World/StageFlow.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/SplineComponent.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UnrealType.h"

#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Character/HeroStaminaComponent.h"
#include "basic_tps/Core/Character/MonsterCharacter.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/CharacterLevel/CharacterLevelSubsystem.h"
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
	constexpr int32 SkillHintPointCount = 3;
	constexpr int32 MaxRagePips = 5;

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
	LevelMinimap = Cast<ALevelMinimap>(UGameplayStatics::GetActorOfClass(this, ALevelMinimap::StaticClass()));
	if (LevelMinimap.IsValid())
	{
		for (TActorIterator<AActor> It(GetWorld()); It; ++It) TrackMapPoint(*It);
		// 覆盖关底动态传送门和世界分区后续加载的通道，不在 Tick 中扫描场景。
		MapSpawnHandle = GetWorld()->AddOnActorSpawnedHandler(
			FOnActorSpawned::FDelegate::CreateUObject(this, &UCombatHUDWidget::TrackMapPoint));
		MapLevelHandle = FWorldDelegates::LevelAddedToWorld.AddWeakLambda(this, [this](ULevel* Added, UWorld* World)
		{
			if (Added && World == GetWorld())
			{
				for (AActor* Actor : Added->Actors) TrackMapPoint(Actor);
			}
		});
	}
	if (LevelMapTitle && LevelMinimap.IsValid())
	{
		LevelMapTitle->SetText(LevelMinimap->GetMapTitle());
	}
	UpdateMinimap(ResolveHeroCharacter());

	InitializeBoundWidgets();

	if (IsValid(EnemyBarContainer))
	{
		EnemyBarContainer->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (IsValid(LevelUpBannerBorder))
	{
		LevelUpBannerBorder->SetVisibility(ESlateVisibility::Collapsed);
		LevelUpBannerBorder->SetRenderOpacity(0.0f);
	}
	if (IsValid(StaminaRingImage))
	{
		StaminaRingImage->SetVisibility(ESlateVisibility::Collapsed);
		StaminaRingImage->SetRenderOpacity(0.0f);
	}
	StaminaRingOpacity = 0.0f;
	StaminaFullHoldTimer = 0.0f;
	LevelUpBannerElapsed = -1.0f;

	if (ULocalPlayer* LP = GetOwningLocalPlayer())
	{
		if (UCharacterLevelSubsystem* LevelSub = LP->GetSubsystem<UCharacterLevelSubsystem>())
		{
			LevelSub->OnCharacterLevelUp.AddUniqueDynamic(this, &UCombatHUDWidget::HandleCharacterLevelUp);
		}
	}

	if (AHeroCharacter* Hero = ResolveHeroCharacter())
	{
		RefreshHUDFromHero(Hero);
	}
}

void UCombatHUDWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(MapSpawnHandle);
	}
	FWorldDelegates::LevelAddedToWorld.Remove(MapLevelHandle);
	MapPoints.Reset();
	HuntTrails.Reset();
	HuntTargets.Reset();
	CampLandmark.Reset();
	LastHuntStep = LastHuntMeters = INDEX_NONE;
	if (ULocalPlayer* LP = GetOwningLocalPlayer())
	{
		if (UCharacterLevelSubsystem* LevelSub = LP->GetSubsystem<UCharacterLevelSubsystem>())
		{
			LevelSub->OnCharacterLevelUp.RemoveDynamic(this, &UCombatHUDWidget::HandleCharacterLevelUp);
		}
	}
	Super::NativeDestruct();
}

void UCombatHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	SessionStats::Refresh(SessionTimeText, SessionFpsText, NextStatsRefresh);

	AHeroCharacter* Hero = ResolveHeroCharacter();
	if (Hero)
	{
		RefreshHUDFromHero(Hero);
	}
	UpdateRageActivationFlash(InDeltaTime);
	UpdateExpBar(InDeltaTime);
	UpdateLevelUpBanner(InDeltaTime);
	UpdatePotionSlot(Hero);
	UpdateStaminaRing(Hero, InDeltaTime);
	UpdateMinimap(Hero);
}

namespace
{
	const FName EntranceTag(TEXT("MinimapEntrance"));
	const FName ExitTag(TEXT("MinimapExit"));
	const FName CampTag(TEXT("MinimapCamp"));
	const FName HuntTag(TEXT("Hunt"));
	const FName ClearedTag(TEXT("HuntCleared"));

	FVector2D ClampToMinimapRim(const FVector2D& Pos, double MinEdge, double MaxEdge)
	{
		const FVector2D Center(0.5, 0.5);
		const FVector2D Delta = Pos - Center;
		const double HalfSpan = FMath::Min(0.5 - MinEdge, MaxEdge - 0.5);
		const double MaxAxis = FMath::Max(FMath::Abs(Delta.X), FMath::Abs(Delta.Y));
		if (MaxAxis <= HalfSpan || MaxAxis < KINDA_SMALL_NUMBER)
		{
			return Pos;
		}
		return Center + Delta * (HalfSpan / MaxAxis);
	}

	// 取离玩家最近的已开放路段。回营或从支路折返都可重新加入路线。
	struct FHuntView
	{
		TArray<const USplineComponent*, TInlineAllocator<4>> Legs;
		FVector Goal = FVector::ZeroVector;
		float Start = 0.f;
		float End = 0.f;
		float Gap = MAX_flt;

		void Append(const USplineComponent& Leg, const FVector& Player)
		{
			const float Along = Leg.GetDistanceAlongSplineAtLocation(Player, ESplineCoordinateSpace::World);
			const float ToRoad = static_cast<float>(FVector::Dist2D(Player, Leg.GetLocationAtDistanceAlongSpline(Along, ESplineCoordinateSpace::World)));
			if (ToRoad <= Gap)
			{
				Gap = ToRoad;
				Start = End + Along;
			}
			Legs.Add(&Leg);
			End += Leg.GetSplineLength();
		}

		FVector Point(float Along) const
		{
			for (const USplineComponent* Leg : Legs)
			{
				if (Along < Leg->GetSplineLength())
					return Leg->GetLocationAtDistanceAlongSpline(Along, ESplineCoordinateSpace::World);
				Along -= Leg->GetSplineLength();
			}
			return Goal;
		}
	};

	// 路线图层只包含 UMG 样点及其复本。复用池的方式与出入口标记相同。
	void ShowHuntTrail(const FHuntView& View, UImage* Dot, UCanvasPanel* GoalIcon, const FTransform& Frame,
		const FBox2d& Region, const FVector2D& Size, bool bFullMap)
	{
		UCanvasPanel* Layer = Dot ? Cast<UCanvasPanel>(Dot->GetParent()) : nullptr;
		if (!Layer || !GoalIcon) return;
		const bool bActive = !View.Legs.IsEmpty();
		Layer->SetVisibility(bActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		auto Project = [&](const FVector& WorldPoint)
		{
			const FVector P = Frame.InverseTransformPositionNoScale(WorldPoint);
			return (FVector2D(0.5) + FVector2D(P.Y, -P.X) / Size - Region.Min) / Region.GetSize();
		};
		const FBox2d Bounds(FVector2D(0.025), FVector2D(0.975));
		const FVector2D Mark = Project(View.Goal);
		const bool bVisible = bActive && Bounds.IsInsideOrOn(Mark);
		GoalIcon->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bVisible) CastChecked<UCanvasPanelSlot>(GoalIcon->Slot)->SetAnchors(FAnchors(static_cast<float>(Mark.X), static_cast<float>(Mark.Y)));
		if (!bActive) return;

		const float Interval = bFullMap ? 480.f : 275.f;
		const float Limit = bFullMap ? View.End : FMath::Min(View.End, View.Start + 6500.f);
		int32 Used = 0;
		for (float D = FMath::CeilToFloat(View.Start / Interval) * Interval; D < Limit; D += Interval)
		{
			const FVector2D Pos = Project(View.Point(D));
			if (!Bounds.IsInsideOrOn(Pos)) continue;
			UImage* Icon = Cast<UImage>(Layer->GetChildAt(Used++));
			if (!Icon)
			{
				Icon = DuplicateObject<UImage>(Dot, Layer);
				Icon->Slot = nullptr;
				Layer->AddChildToCanvas(Icon)->SetLayout(CastChecked<UCanvasPanelSlot>(Dot->Slot)->GetLayout());
			}
			CastChecked<UCanvasPanelSlot>(Icon->Slot)->SetAnchors(FAnchors(static_cast<float>(Pos.X), static_cast<float>(Pos.Y)));
			Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		for (int32 Index = Used; Index < Layer->GetChildrenCount(); ++Index)
			Layer->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UCombatHUDWidget::TrackMapPoint(AActor* Actor)
{
	if (!IsValid(Actor)) return;
	if (Actor->IsA<APortalActor>() || Actor->ActorHasTag(EntranceTag) || Actor->ActorHasTag(ExitTag))
	{
		MapPoints.AddUnique(Actor);
	}
	if (Actor->ActorHasTag(CampTag))
	{
		CampLandmark = Actor;
	}
	for (FName Key : Actor->Tags)
	{
		if (Key.GetComparisonIndex() != HuntTag.GetComparisonIndex()) continue;
		const int32 Order = NAME_INTERNAL_TO_EXTERNAL(Key.GetNumber());
		if (Order < 1) continue;
		if (Actor->IsA<AMonsterCharacter>()) HuntTargets.Add(Order, Actor);
		else if (USplineComponent* Line = Actor->FindComponentByClass<USplineComponent>()) HuntTrails.Add(Order, Line);
	}
}

void UCombatHUDWidget::UpdatePermanentMapLandmarks(
	UImage* CampIcon, UImage* BossTemplate, const FBox2d& Region, const FVector2D& Size, bool bFullMap, int32 ActiveHuntingOrder)
{
	if (!LevelMinimap.IsValid()) return;
	const FTransform Frame = LevelMinimap->GetActorTransform();
	auto ProjectToPanel = [&](const FVector& WorldPoint) -> FVector2D
	{
		const FVector LocalPt = Frame.InverseTransformPositionNoScale(WorldPoint);
		const FVector2D UV = FVector2D(0.5) + FVector2D(LocalPt.Y, -LocalPt.X) / Size;
		return (UV - Region.Min) / Region.GetSize();
	};
	const FBox2d InnerBounds(FVector2D(0.03), FVector2D(0.97));

	if (CampIcon)
	{
		if (const AActor* CampActor = CampLandmark.Get())
		{
			const FVector2D RawPos = ProjectToPanel(CampActor->GetActorLocation());
			const bool bInView = InnerBounds.IsInsideOrOn(RawPos);
			if (bFullMap && !bInView)
			{
				CampIcon->SetVisibility(ESlateVisibility::Collapsed);
			}
			else
			{
				const FVector2D DrawPos = bInView ? RawPos : ClampToMinimapRim(RawPos, 0.065, 0.935);
				CastChecked<UCanvasPanelSlot>(CampIcon->Slot)->SetAnchors(
					FAnchors(static_cast<float>(DrawPos.X), static_cast<float>(DrawPos.Y)));
				CampIcon->SetRenderOpacity(bInView ? 1.0f : 0.85f);
				CampIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
		}
		else
		{
			CampIcon->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (!BossTemplate) return;
	UCanvasPanel* BossLayer = Cast<UCanvasPanel>(BossTemplate->GetParent());
	if (!BossLayer) return;

	TArray<int32> Orders;
	HuntTrails.GetKeys(Orders);
	Orders.Sort();

	int32 UsedCount = 0;
	for (const int32 BossOrder : Orders)
	{
		const USplineComponent* TrailSpline = HuntTrails.FindRef(BossOrder).Get();
		if (!TrailSpline) continue;

		const bool bBossCleared = TrailSpline->GetOwner() && TrailSpline->GetOwner()->ActorHasTag(ClearedTag);
		FVector BossWorldLoc = TrailSpline->GetLocationAtDistanceAlongSpline(TrailSpline->GetSplineLength(), ESplineCoordinateSpace::World);
		if (!bBossCleared)
		{
			if (const AActor* LiveBoss = HuntTargets.FindRef(BossOrder).Get())
			{
				BossWorldLoc = LiveBoss->GetActorLocation();
			}
		}

		const FVector2D RawPos = ProjectToPanel(BossWorldLoc);
		const bool bInView = InnerBounds.IsInsideOrOn(RawPos);
		const bool bActivePinHere = (BossOrder == ActiveHuntingOrder && !bBossCleared && bInView);

		// 正在追踪的活首领在视野内已由 HuntMiniGoal/HuntMapGoal 高亮绘制，避免重叠；
		// 其余首领（以及视野外需要边缘指示的活首领）始终在此绘制，与任务状态无关。
		if (bActivePinHere) continue;
		if (bFullMap && !bInView) continue;
		if (!bFullMap && bBossCleared && !bInView) continue;

		UImage* BossIcon = Cast<UImage>(BossLayer->GetChildAt(UsedCount));
		if (!BossIcon)
		{
			BossIcon = DuplicateObject<UImage>(BossTemplate, BossLayer);
			BossIcon->Slot = nullptr;
			BossLayer->AddChildToCanvas(BossIcon)->SetLayout(CastChecked<UCanvasPanelSlot>(BossTemplate->Slot)->GetLayout());
		}
		++UsedCount;

		const FVector2D DrawPos = bInView ? RawPos : ClampToMinimapRim(RawPos, 0.065, 0.935);
		CastChecked<UCanvasPanelSlot>(BossIcon->Slot)->SetAnchors(
			FAnchors(static_cast<float>(DrawPos.X), static_cast<float>(DrawPos.Y)));
		const float IconOpacity = bBossCleared ? 0.38f : (bInView ? 1.0f : (BossOrder == ActiveHuntingOrder ? 0.95f : 0.80f));
		BossIcon->SetRenderOpacity(IconOpacity);
		BossIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	for (int32 ChildIdx = UsedCount; ChildIdx < BossLayer->GetChildrenCount(); ++ChildIdx)
	{
		BossLayer->GetChildAt(ChildIdx)->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UCombatHUDWidget::UpdateMapPoints(UImage* Entrance, UImage* Exit, const FBox2d& Region, const FVector2D& Size)
{
	if (!Entrance || !Exit) return;
	const FTransform Frame = LevelMinimap->GetActorTransform();
	bool bUsedEntrance = false;
	bool bUsedExit = false;
	UCanvasPanel* Layer = Cast<UCanvasPanel>(Entrance->GetParent());
	if (!Layer || Layer != Exit->GetParent()) return;
	int32 ExtraIndex = 2;
	MapPoints.RemoveAllSwap([](const TWeakObjectPtr<AActor>& Point) { return !Point.IsValid(); });
	for (const TWeakObjectPtr<AActor>& Point : MapPoints)
	{
		const AActor* Actor = Point.Get();
		if (Actor->IsHidden()) continue;
		const APortalActor* Portal = Cast<APortalActor>(Actor);
		if (Portal && Portal->TargetLevel.IsNull()) continue;
		const FVector Local = Frame.InverseTransformPositionNoScale(Actor->GetActorLocation());
		const FVector2D UV = FVector2D(0.5) + FVector2D(Local.Y, -Local.X) / Size;
		if (UV.X < 0 || UV.X > 1 || UV.Y < 0 || UV.Y > 1 || !Region.IsInsideOrOn(UV)) continue;

		// 只有本关来路用灰白色。营地的冒险入口和关底传送门都指向其他区域。
		const bool bEntrance = Actor->ActorHasTag(EntranceTag);
		UImage* Template = bEntrance ? Entrance : Exit;
		// 从 UMG 模板复用图标和尺寸，多个同类门只在首次显示时扩充。
		bool& bUsed = bEntrance ? bUsedEntrance : bUsedExit;
		UImage* Icon = Template;
		if (bUsed)
		{
			Icon = Cast<UImage>(Layer->GetChildAt(ExtraIndex++));
			if (!Icon)
			{
				Icon = DuplicateObject<UImage>(Template, this);
				Icon->Slot = nullptr;
				Layer->AddChildToCanvas(Icon);
			}
			Icon->SetBrush(Template->GetBrush());
		}
		bUsed = true;
		FAnchorData Layout = CastChecked<UCanvasPanelSlot>(Template->Slot)->GetLayout();
		const FVector2D Pos = (UV - Region.Min) / Region.GetSize();
		Layout.Anchors = FAnchors(static_cast<float>(Pos.X), static_cast<float>(Pos.Y));
		CastChecked<UCanvasPanelSlot>(Icon->Slot)->SetLayout(Layout);
		Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	if (!bUsedEntrance) Entrance->SetVisibility(ESlateVisibility::Collapsed);
	if (!bUsedExit) Exit->SetVisibility(ESlateVisibility::Collapsed);
	for (int32 Index = ExtraIndex; Index < Layer->GetChildrenCount(); ++Index)
	{
		Layer->GetChildAt(Index)->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UCombatHUDWidget::UpdateCompassBar(const AHeroCharacter* Hero, int32 ActiveHuntingOrder)
{
	if (!CompassPanel) return;

	const bool bFullMapOpen = LevelMapOverlay && LevelMapOverlay->IsVisible();
	if (!Hero || bFullMapOpen)
	{
		CompassPanel->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	APlayerController* PC = GetOwningPlayer();
	FVector CamLoc = FVector::ZeroVector;
	FRotator CamRot = Hero->GetControlRotation();
	if (PC)
	{
		PC->GetPlayerViewPoint(CamLoc, CamRot);
	}

	const ALevelMinimap* MapObj = LevelMinimap.Get();
	const float MapNorthYaw = MapObj ? static_cast<float>(MapObj->GetActorRotation().Yaw) : 0.0f;
	const float CamYaw = static_cast<float>(CamRot.Yaw);
	const float CompassYaw = static_cast<float>(FRotator::NormalizeAxis(CamYaw - MapNorthYaw));

	CompassPanel->SetVisibility(ESlateVisibility::HitTestInvisible);

	if (CompassStripImage)
	{
		if (UMaterialInstanceDynamic* StripMat = CompassStripImage->GetDynamicMaterial())
		{
			StripMat->SetScalarParameterValue(TEXT("YawNorm"), CompassYaw / 360.0f);
		}
	}

	constexpr float HalfFovDeg = 90.0f;
	constexpr float EdgeClampMin = 0.045f;
	constexpr float EdgeClampMax = 0.955f;
	auto ComputeEdgeFade = [](float NormX) -> float
	{
		const float LeftFade = FMath::SmoothStep(0.03f, 0.16f, NormX);
		const float RightFade = FMath::SmoothStep(0.03f, 0.16f, 1.0f - NormX);
		return LeftFade * RightFade;
	};

	const FVector HeroLoc = Hero->GetActorLocation();
	TArray<float, TInlineAllocator<8>> LandmarkNormXs;

	// 记录最靠近中心准星（±12° 内）的地标，用于在准星下方轻提示距离
	float BestFocusAbsDeg = 12.5f;
	FString BestFocusLabel;
	int32 BestFocusMeters = 0;

	// 1. 营地常驻图标（已在营地内部 < 15m 时自动隐藏，避免原地晃眼）
	if (CompassCampIcon)
	{
		if (const AActor* CampActor = CampLandmark.Get())
		{
			const FVector CampLoc = CampActor->GetActorLocation();
			const float DistMeters = static_cast<float>(FVector::Dist2D(HeroLoc, CampLoc)) * 0.01f;
			if (DistMeters < 15.0f)
			{
				CompassCampIcon->SetVisibility(ESlateVisibility::Collapsed);
			}
			else
			{
				const float TargetYaw = static_cast<float>((CampLoc - HeroLoc).Rotation().Yaw);
				const float DeltaDeg = static_cast<float>(FRotator::NormalizeAxis(TargetYaw - CamYaw));
				const float AbsDeg = FMath::Abs(DeltaDeg);
				const bool bInFront = AbsDeg <= (HalfFovDeg - 6.0f);
				const float RawNormX = 0.5f + (DeltaDeg / (HalfFovDeg * 2.0f));
				const float DrawNormX = bInFront ? RawNormX : (DeltaDeg < 0.0f ? EdgeClampMin : EdgeClampMax);

				if (UCanvasPanelSlot* CampSlot = Cast<UCanvasPanelSlot>(CompassCampIcon->Slot))
				{
					const FAnchors CurAnc = CampSlot->GetAnchors();
					CampSlot->SetAnchors(FAnchors(DrawNormX, CurAnc.Minimum.Y, DrawNormX, CurAnc.Maximum.Y));
				}
				const float CampAlpha = bInFront ? (0.45f + 0.55f * ComputeEdgeFade(RawNormX)) : 0.52f;
				CompassCampIcon->SetRenderOpacity(CampAlpha);
				CompassCampIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
				LandmarkNormXs.Add(DrawNormX);

				if (AbsDeg < BestFocusAbsDeg)
				{
					BestFocusAbsDeg = AbsDeg;
					BestFocusLabel = TEXT("营地");
					BestFocusMeters = FMath::RoundToInt(DistMeters);
				}
			}
		}
		else
		{
			CompassCampIcon->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// 2. 全部常驻 Boss 图标（与任务状态无关；正在追踪的目标略放大高亮）
	if (CompassBossIcon)
	{
		if (UCanvasPanel* BossLayer = Cast<UCanvasPanel>(CompassBossIcon->GetParent()))
		{
			TArray<int32> Orders;
			HuntTrails.GetKeys(Orders);
			Orders.Sort();

			int32 UsedBossCount = 0;
			for (const int32 BossOrder : Orders)
			{
				const USplineComponent* TrailSpline = HuntTrails.FindRef(BossOrder).Get();
				if (!TrailSpline) continue;

				const bool bBossCleared = TrailSpline->GetOwner() && TrailSpline->GetOwner()->ActorHasTag(ClearedTag);
				FVector BossWorldLoc = TrailSpline->GetLocationAtDistanceAlongSpline(TrailSpline->GetSplineLength(), ESplineCoordinateSpace::World);
				if (!bBossCleared)
				{
					if (const AActor* LiveBoss = HuntTargets.FindRef(BossOrder).Get())
					{
						BossWorldLoc = LiveBoss->GetActorLocation();
					}
				}

				const float TargetYaw = static_cast<float>((BossWorldLoc - HeroLoc).Rotation().Yaw);
				const float DeltaDeg = static_cast<float>(FRotator::NormalizeAxis(TargetYaw - CamYaw));
				const float AbsDeg = FMath::Abs(DeltaDeg);
				const bool bInFront = AbsDeg <= (HalfFovDeg - 6.0f);

				// 已击败首领在身后时隐藏，避免清理后仍占据左右边缘
				if (bBossCleared && !bInFront) continue;

				UImage* BossIcon = Cast<UImage>(BossLayer->GetChildAt(UsedBossCount));
				if (!BossIcon)
				{
					BossIcon = DuplicateObject<UImage>(CompassBossIcon, BossLayer);
					BossIcon->Slot = nullptr;
					BossLayer->AddChildToCanvas(BossIcon)->SetLayout(CastChecked<UCanvasPanelSlot>(CompassBossIcon->Slot)->GetLayout());
				}
				++UsedBossCount;

				const float RawNormX = 0.5f + (DeltaDeg / (HalfFovDeg * 2.0f));
				const float DrawNormX = bInFront ? RawNormX : (DeltaDeg < 0.0f ? EdgeClampMin : EdgeClampMax);
				if (UCanvasPanelSlot* BossSlot = Cast<UCanvasPanelSlot>(BossIcon->Slot))
				{
					const FAnchors CurAnc = BossSlot->GetAnchors();
					BossSlot->SetAnchors(FAnchors(DrawNormX, CurAnc.Minimum.Y, DrawNormX, CurAnc.Maximum.Y));
				}

				const bool bIsTracked = (BossOrder == ActiveHuntingOrder && !bBossCleared);
				const float IconScale = bIsTracked ? 1.18f : (bBossCleared ? 0.88f : 1.0f);
				BossIcon->SetRenderScale(FVector2D(IconScale, IconScale));

				float BossAlpha = 1.0f;
				if (bBossCleared)
				{
					BossAlpha = 0.30f * ComputeEdgeFade(RawNormX);
				}
				else if (bInFront)
				{
					BossAlpha = 0.45f + 0.55f * ComputeEdgeFade(RawNormX);
				}
				else
				{
					BossAlpha = bIsTracked ? 0.65f : 0.42f;
				}
				BossIcon->SetRenderOpacity(BossAlpha);
				BossIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
				if (!bBossCleared)
				{
					LandmarkNormXs.Add(DrawNormX);
					if (AbsDeg < BestFocusAbsDeg)
					{
						BestFocusAbsDeg = AbsDeg;
						BestFocusLabel = bIsTracked ? TEXT("目标首领") : TEXT("首领");
						BestFocusMeters = FMath::RoundToInt(static_cast<float>(FVector::Dist2D(HeroLoc, BossWorldLoc)) * 0.01f);
					}
				}
			}

			for (int32 ChildIdx = UsedBossCount; ChildIdx < BossLayer->GetChildrenCount(); ++ChildIdx)
			{
				BossLayer->GetChildAt(ChildIdx)->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}

	// 3. 关底传送门 / 出口（在正前方视野内显示）
	if (CompassExitIcon)
	{
		bool bShownExit = false;
		MapPoints.RemoveAllSwap([](const TWeakObjectPtr<AActor>& Point) { return !Point.IsValid(); });
		for (const TWeakObjectPtr<AActor>& Point : MapPoints)
		{
			const AActor* PtActor = Point.Get();
			if (!PtActor || PtActor->IsHidden() || PtActor->ActorHasTag(EntranceTag)) continue;
			if (const APortalActor* Portal = Cast<APortalActor>(PtActor); Portal && Portal->TargetLevel.IsNull()) continue;

			const FVector ExitLoc = PtActor->GetActorLocation();
			const float TargetYaw = static_cast<float>((ExitLoc - HeroLoc).Rotation().Yaw);
			const float DeltaDeg = static_cast<float>(FRotator::NormalizeAxis(TargetYaw - CamYaw));
			if (FMath::Abs(DeltaDeg) > (HalfFovDeg - 6.0f)) continue;

			const float DrawNormX = 0.5f + (DeltaDeg / (HalfFovDeg * 2.0f));
			if (UCanvasPanelSlot* ExitSlot = Cast<UCanvasPanelSlot>(CompassExitIcon->Slot))
			{
				const FAnchors CurAnc = ExitSlot->GetAnchors();
				ExitSlot->SetAnchors(FAnchors(DrawNormX, CurAnc.Minimum.Y, DrawNormX, CurAnc.Maximum.Y));
			}
			CompassExitIcon->SetRenderOpacity(0.45f + 0.55f * ComputeEdgeFade(DrawNormX));
			CompassExitIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
			LandmarkNormXs.Add(DrawNormX);
			bShownExit = true;
			break;
		}
		if (!bShownExit)
		{
			CompassExitIcon->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// 4. 8 个方位刻度文字（N / NE / E / SE / S / SW / W / NW），遇地标图标自动避让减淡
	struct FCompassDirEntry
	{
		UTextBlock* Label;
		float AngleDeg;
		bool bMajor;
	};
	const FCompassDirEntry DirEntries[] = {
		{ CompassDir_N,    0.0f,  true  },
		{ CompassDir_NE,  45.0f,  false },
		{ CompassDir_E,   90.0f,  true  },
		{ CompassDir_SE, 135.0f,  false },
		{ CompassDir_S,  180.0f,  true  },
		{ CompassDir_SW,-135.0f,  false },
		{ CompassDir_W,  -90.0f,  true  },
		{ CompassDir_NW, -45.0f,  false },
	};
	for (const FCompassDirEntry& Entry : DirEntries)
	{
		if (!Entry.Label) continue;
		const float DeltaDeg = static_cast<float>(FRotator::NormalizeAxis(Entry.AngleDeg - CompassYaw));
		const float NormX = 0.5f + (DeltaDeg / (HalfFovDeg * 2.0f));
		if (NormX < 0.03f || NormX > 0.97f)
		{
			Entry.Label->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}
		if (UCanvasPanelSlot* DirSlot = Cast<UCanvasPanelSlot>(Entry.Label->Slot))
		{
			const FAnchors CurAnc = DirSlot->GetAnchors();
			DirSlot->SetAnchors(FAnchors(NormX, CurAnc.Minimum.Y, NormX, CurAnc.Maximum.Y));
		}
		float OverlapDim = 1.0f;
		for (const float MarkX : LandmarkNormXs)
		{
			const float Gap = FMath::Abs(NormX - MarkX);
			if (Gap < 0.055f)
			{
				OverlapDim = FMath::Min(OverlapDim, FMath::Lerp(0.18f, 1.0f, Gap / 0.055f));
			}
		}
		const float BaseAlpha = Entry.bMajor ? 0.92f : 0.52f;
		Entry.Label->SetRenderOpacity(BaseAlpha * ComputeEdgeFade(NormX) * OverlapDim);
		Entry.Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	// 5. 准星正对地标时轻提示名称与距离（如“首领  142m”），未对准时隐藏保持简洁
	if (CompassFocusDistanceText)
	{
		if (!BestFocusLabel.IsEmpty() && BestFocusMeters > 0)
		{
			CompassFocusDistanceText->SetText(FText::FromString(FString::Printf(TEXT("%s  %dm"), *BestFocusLabel, BestFocusMeters)));
			const float FocusAlpha = 1.0f - FMath::SmoothStep(5.0f, 12.5f, BestFocusAbsDeg);
			CompassFocusDistanceText->SetRenderOpacity(0.95f * FocusAlpha);
			CompassFocusDistanceText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			CompassFocusDistanceText->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UCombatHUDWidget::UpdateMinimap(const AHeroCharacter* Hero)
{
	ALevelMinimap* Map = LevelMinimap.Get();
	if (!Map || !Map->MapTexture || !Hero)
	{
		if (MinimapPanel)
		{
			MinimapPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		UpdateCompassBar(Hero, 0);
		return;
	}

	const FVector Extent = Map->Coverage->GetScaledBoxExtent().GetAbs();
	const FVector Local = Map->GetActorTransform().InverseTransformPositionNoScale(Hero->GetActorLocation());
	if (Extent.X < 1 || Extent.Y < 1 || FMath::Abs(Local.X) > Extent.X || FMath::Abs(Local.Y) > Extent.Y)
	{
		if (MinimapPanel)
		{
			MinimapPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		UpdateCompassBar(Hero, 0);
		return;
	}

	// 烘焙图上方为本地 +X，右侧为 +Y。按世界长度截取正方形，边缘由纹理 Clamp 补足。
	const FVector2D Size(2 * Extent.Y, 2 * Extent.X);
	const float Heading = static_cast<float>(Hero->GetActorRotation().Yaw - Map->GetActorRotation().Yaw);
	const FVector2D Center = FVector2D(0.5) + FVector2D(Local.Y, -Local.X) / Size;
	FHuntView Hunt;
	const int32 Total = HuntTrails.Num();
	int32 ActiveHuntingOrder = 0;
	if (Total > 0 && HuntStep && HuntPanel && HuntProgress && HuntDistance && HuntBearing)
	{
		const FVector PlayerLoc = Hero->GetActorLocation();
		const int32 RequestedOrder = UStageFlowSubsystem::GetActiveHuntOrder(this);
		const USplineComponent* RequestedLeg = (RequestedOrder >= 1 && RequestedOrder <= Total)
			? HuntTrails.FindRef(RequestedOrder).Get() : nullptr;

		// VisualState: 0 = 无追踪任务（隐藏面板）；>0 = 正在讨伐该序号首领；-1 = 当前首领已倒下，提示回营对话。
		int32 VisualState = 0;
		if (RequestedLeg)
		{
			const bool bRequestedCleared = RequestedLeg->GetOwner() && RequestedLeg->GetOwner()->ActorHasTag(ClearedTag);
			VisualState = bRequestedCleared ? -1 : RequestedOrder;
		}
		if (VisualState > 0)
		{
			ActiveHuntingOrder = VisualState;
			for (int32 LegOrder = 1; LegOrder <= VisualState; ++LegOrder)
			{
				const USplineComponent* Leg = HuntTrails.FindRef(LegOrder).Get();
				if (!Leg) break;
				Hunt.Append(*Leg, PlayerLoc);
			}
			Hunt.Goal = RequestedLeg->GetLocationAtDistanceAlongSpline(RequestedLeg->GetSplineLength(), ESplineCoordinateSpace::World);
			if (const AActor* LiveTarget = HuntTargets.FindRef(VisualState).Get())
			{
				Hunt.Goal = LiveTarget->GetActorLocation();
			}
		}

		if (VisualState != LastHuntStep)
		{
			LastHuntStep = VisualState;
			LastHuntMeters = INDEX_NONE;
			if (VisualState == 0)
			{
				HuntPanel->SetVisibility(ESlateVisibility::Collapsed);
				if (HuntMapCaption)
				{
					HuntMapCaption->SetVisibility(ESlateVisibility::Collapsed);
				}
			}
			else if (VisualState > 0)
			{
				HuntPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
				HuntStep->SetActiveWidgetIndex(VisualState - 1);
				HuntProgress->SetText(FText::Format(NSLOCTEXT("Hunt", "Stage", "主线    {0} / {1}"), VisualState, Total));
				HuntBearing->SetVisibility(ESlateVisibility::HitTestInvisible);
				HuntDistance->SetVisibility(ESlateVisibility::HitTestInvisible);
				if (const UTextBlock* Caption = Cast<UTextBlock>(HuntStep->GetActiveWidget()); Caption && HuntMapCaption)
				{
					HuntMapCaption->SetText(Caption->GetText());
					HuntMapCaption->SetVisibility(ESlateVisibility::HitTestInvisible);
				}
			}
			else
			{
				HuntPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
				const int32 ReturnPageIndex = (HuntStep->GetNumWidgets() > Total + 1) ? (Total + 1) : Total;
				HuntStep->SetActiveWidgetIndex(ReturnPageIndex);
				HuntProgress->SetText(NSLOCTEXT("Hunt", "ReturnCamp", "任务达成"));
				const bool bHasCamp = CampLandmark.IsValid();
				HuntBearing->SetVisibility(bHasCamp ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
				HuntDistance->SetVisibility(bHasCamp ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
				if (const UTextBlock* Caption = Cast<UTextBlock>(HuntStep->GetActiveWidget()); Caption && HuntMapCaption)
				{
					HuntMapCaption->SetText(Caption->GetText());
					HuntMapCaption->SetVisibility(ESlateVisibility::HitTestInvisible);
				}
			}
		}

		if (VisualState > 0)
		{
			// 沿路指向下一个转弯，接近战场时改指向正在巡逻的目标。
			const float Direct = static_cast<float>(FVector::Dist2D(PlayerLoc, Hunt.Goal));
			const bool bNear = Direct < 1400.f;
			const FVector Aim = bNear ? Hunt.Goal : Hunt.Point(Hunt.Start + 800.f);
			const double Bearing = (Aim - PlayerLoc).Rotation().Yaw - Hero->GetControlRotation().Yaw;
			HuntBearing->SetRenderTransformAngle(static_cast<float>(FRotator::NormalizeAxis(Bearing)));
			const int32 Meters = FMath::RoundToInt((bNear ? Direct : Hunt.Gap + Hunt.End - Hunt.Start) * 0.01f);
			if (Meters != LastHuntMeters)
			{
				LastHuntMeters = Meters;
				HuntDistance->SetText(FText::Format(NSLOCTEXT("Hunt", "Meters", "{0} 米"), Meters));
			}
		}
		else if (VisualState == -1)
		{
			Hunt.Legs.Reset();
			if (const AActor* CampActor = CampLandmark.Get())
			{
				const FVector CampLoc = CampActor->GetActorLocation();
				const double Bearing = (CampLoc - PlayerLoc).Rotation().Yaw - Hero->GetControlRotation().Yaw;
				HuntBearing->SetRenderTransformAngle(static_cast<float>(FRotator::NormalizeAxis(Bearing)));
				const int32 Meters = FMath::RoundToInt(static_cast<float>(FVector::Dist2D(PlayerLoc, CampLoc)) * 0.01f);
				if (Meters != LastHuntMeters)
				{
					LastHuntMeters = Meters;
					HuntDistance->SetText(FText::Format(NSLOCTEXT("Hunt", "Meters", "{0} 米"), Meters));
				}
			}
		}
		else
		{
			Hunt.Legs.Reset();
		}
	}
	UTexture2D* Fog = Map->RevealAt(Center, Size);
	auto ShowMap = [Map, Fog](UImage* Ground, UImage* Mask, const FBox2d& Region)
	{
		FSlateBrush Brush = Ground->GetBrush();
		Brush.SetResourceObject(Map->MapTexture);
		Brush.SetUVRegion(Region);
		Ground->SetBrush(Brush);
		if (!Fog)
		{
			Mask->SetVisibility(ESlateVisibility::Collapsed);
			return;
		}
		FSlateBrush MaskBrush = Mask->GetBrush();
		MaskBrush.SetResourceObject(Fog);
		MaskBrush.SetUVRegion(Region);
		Mask->SetBrush(MaskBrush);
		Mask->SetVisibility(ESlateVisibility::HitTestInvisible);
	};
	if (LevelMapOverlay && LevelMapOverlay->IsVisible() && LevelMapImage && LevelMapFog && LevelMapArrow)
	{
		if (MinimapPanel)
		{
			MinimapPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		UpdateCompassBar(Hero, ActiveHuntingOrder);
		// 正方形画布按最长边等比容纳整关。短轴超出纹理部分沿用图边底色。
		const double Span = FMath::Max(Size.X, Size.Y) * 1.06;
		const FVector2D HalfMap = FVector2D(Span * 0.5) / Size;
		const FBox2d Region(FVector2D(0.5) - HalfMap, FVector2D(0.5) + HalfMap);
		ShowMap(LevelMapImage, LevelMapFog, Region);
		UpdateMapPoints(LevelMapEntrance, LevelMapExit, Region, Size);
		UpdatePermanentMapLandmarks(LevelMapCamp, LevelMapBoss, Region, Size, true, ActiveHuntingOrder);
		ShowHuntTrail(Hunt, HuntMapDot, HuntMapGoal, Map->GetActorTransform(), Region, Size, true);
		if (UCanvasPanelSlot* Marker = Cast<UCanvasPanelSlot>(LevelMapArrow->Slot))
		{
			const FVector2D Pos = FVector2D(0.5) + FVector2D(Local.Y, -Local.X) / Span;
			Marker->SetAnchors(FAnchors(static_cast<float>(Pos.X), static_cast<float>(Pos.Y)));
		}
		LevelMapArrow->SetRenderTransformAngle(Heading);
		return;
	}

	// 若已启用顶部水平罗盘条，则隐藏右下角小地图并刷新罗盘；否则回退渲染原小地图
	if (CompassPanel)
	{
		if (MinimapPanel)
		{
			MinimapPanel->SetVisibility(ESlateVisibility::Collapsed);
		}
		UpdateCompassBar(Hero, ActiveHuntingOrder);
		return;
	}

	if (!MinimapPanel || !MinimapImage || !MinimapFog || !MinimapArrow)
	{
		return;
	}
	const FVector2D HalfView = FVector2D(Map->ViewWidth * 0.5) / Size;
	const FBox2d Region(Center - HalfView, Center + HalfView);
	ShowMap(MinimapImage, MinimapFog, Region);
	UpdateMapPoints(MinimapEntrance, MinimapExit, Region, Size);
	UpdatePermanentMapLandmarks(MinimapCamp, MinimapBoss, Region, Size, false, ActiveHuntingOrder);
	ShowHuntTrail(Hunt, HuntMiniDot, HuntMiniGoal, Map->GetActorTransform(), Region, Size, false);
	MinimapArrow->SetRenderTransformAngle(Heading);
	MinimapPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UCombatHUDWidget::InitializeBoundWidgets()
{
	if (bInitializedDynamicContainers)
	{
		return;
	}
	bInitializedDynamicContainers = true;

	PotionShownCharges = -1;
	ExpLastLevel = -1;
	ExpLastTotal = -1;
	ExpPendingWraps = 0;
	LastAppliedMaxRage = -1;
	LastAppliedFullRage = -1;
	LastAppliedChargingProgress = -1.0f;
	PreviousActivatedRageForFlash = -1;

	SyncHintKeyLabels();
	RebuildSkillStripWidgets();
	RebuildRageFlameWidgets(CombatHUDRuntimeStyle::MaxRagePips);
}

void UCombatHUDWidget::SyncHintKeyLabels()
{
	if (IsValid(HintJumpKeyText))
	{
		HintJumpKeyText->SetText(JumpKeyText);
	}
	// 闪避键帽没有单独命名，在行内找到标签以外的文字控件。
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

	// 前三个技能点尚未查看时，额外显示直达技能页的按键。
	if (IsValid(HintSkillMenuRow))
	{
		HintSkillMenuRow->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (IsValid(HintSkillMenuKeyText))
	{
		HintSkillMenuKeyText->SetText(GetDefault<USkillSystemSettings>()->ToggleKey.GetDisplayName(false));
	}
	if (IsValid(HintInventoryKeyText))
	{
		HintInventoryKeyText->SetText(UGameMenuSubsystem::MenuKey().GetDisplayName(false));
	}
}

void UCombatHUDWidget::RebuildSkillStripWidgets()
{
	SkillSlotWidgets.Reset();
	if (!SkillDiamonds)
	{
		return;
	}

	const USkillSystemSettings* SkillSettings = GetDefault<USkillSystemSettings>();
	const USkillSystemConfigDataAsset* SkillConfig = (SkillSettings && !SkillSettings->SkillConfigAsset.IsNull())
		? SkillSettings->SkillConfigAsset.LoadSynchronous() : nullptr;
	// UMG 子控件顺序与 SlotCatalogs 一致，画布内的位置与按键无关。
	for (int32 SlotIdx = 0; SlotIdx < SkillDiamonds->GetChildrenCount(); ++SlotIdx)
	{
		auto* SlotWidget = Cast<UCombatHUDSkillSlotWidget>(SkillDiamonds->GetChildAt(SlotIdx));
		SkillSlotWidgets.Add(SlotWidget);
		if (SlotWidget && SkillConfig && SkillConfig->SlotCatalogs.IsValidIndex(SlotIdx))
		{
			SlotWidget->SetKeyLabel(SkillConfig->SlotCatalogs[SlotIdx].KeyCapLabel.ToString());
		}
	}
}

void UCombatHUDWidget::RebuildRageFlameWidgets(int32 MaxCount)
{
	if (!RageDiamonds)
	{
		return;
	}

	const int32 PipCount = FMath::Clamp(MaxCount, 0, RageDiamonds->GetChildrenCount());
	if (PipCount == LastAppliedMaxRage)
	{
		return;
	}
	LastAppliedMaxRage = PipCount;
	LastAppliedFullRage = -1;
	LastAppliedChargingProgress = -1.0f;
	PreviousActivatedRageForFlash = -1;
	RageActivationFlashTimers.Init(0.0f, PipCount);
	RagePipWidgets.Reset();
	for (int32 Idx = 0; Idx < RageDiamonds->GetChildrenCount(); ++Idx)
	{
		auto* Pip = Cast<UCombatHUDRagePipWidget>(RageDiamonds->GetChildAt(Idx));
		if (Pip)
		{
			Pip->SetVisibility(Idx < PipCount ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
			Pip->ApplyActivationFlash(0.0f);
		}
		if (Idx < PipCount)
		{
			RagePipWidgets.Add(Pip);
		}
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
		if (!bActivated && RageActivationFlashTimers[i] > 0.0f)
		{
			RageActivationFlashTimers[i] = 0.0f;
			Pip->ApplyActivationFlash(0.0f);
		}
		Pip->SetPipState(bActivated, bCharging, ChargingFrac);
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

	ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	UCharacterLevelSubsystem* LevelSub = LocalPlayer ? LocalPlayer->GetSubsystem<UCharacterLevelSubsystem>() : nullptr;
	if (!LevelSub)
	{
		ExpBarContainer->SetVisibility(ESlateVisibility::Collapsed);
		if (IsValid(ExpLevelText))
		{
			ExpLevelText->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}
	ExpBarContainer->SetVisibility(ESlateVisibility::HitTestInvisible);

	int32 CurExp = 0;
	int32 Required = 0;
	float Target = 0.0f;
	bool bIsMaxLv = false;
	LevelSub->GetLevelExpProgress(CurExp, Required, Target, bIsMaxLv);
	const int32 CurLevel = LevelSub->GetCurrentLevel();
	const int64 Total = LevelSub->GetTotalExp();

	if (IsValid(ExpLevelText))
	{
		ExpLevelText->SetVisibility(ESlateVisibility::HitTestInvisible);
		ExpLevelText->SetText(FText::FromString(
			bIsMaxLv ? FString::Printf(TEXT("Lv.%d MAX"), CurLevel) : FString::Printf(TEXT("Lv.%d"), CurLevel)));
	}

	if (ExpLastLevel < 0 || Total < ExpLastTotal || CurLevel < ExpLastLevel)
	{
		ExpShownPercent = Target;
		ExpLeadPercent = Target;
		ExpPendingWraps = 0;
		ExpGainFlash = 0.0f;
		ExpFullFlashAlpha = 0.0f;
	}
	else
	{
		if (CurLevel > ExpLastLevel)
		{
			ExpPendingWraps += CurLevel - ExpLastLevel;
		}
		if (Total > ExpLastTotal)
		{
			ExpGainFlash = 1.0f;
			ExpCatchupDelay = CombatHUDRuntimeStyle::ExpCatchupDelay;
		}
	}
	ExpLastLevel = CurLevel;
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

void UCombatHUDWidget::HandleCharacterLevelUp(int32 OldLevel, int32 NewLevel, int32 GainedHP)
{
	if (!IsValid(LevelUpBannerBorder))
	{
		return;
	}

	if (IsValid(LevelUpTitleText))
	{
		LevelUpTitleText->SetText(FText::FromString(FString::Printf(TEXT("等级提升   Lv.%d"), NewLevel)));
	}

	TArray<FString> StatParts;
	if (GainedHP > 0)
	{
		StatParts.Add(FString::Printf(TEXT("生命 +%d"), GainedHP));
	}

	TArray<FString> UnlockParts;
	if (NewLevel > OldLevel)
	{
		UnlockParts.Add(FString::Printf(TEXT("技能点 +%d"), NewLevel - OldLevel));
	}
	if (ULocalPlayer* LP = GetOwningLocalPlayer())
	{
		if (const USkillProgressionSubsystem* SkillSub = LP->GetSubsystem<USkillProgressionSubsystem>())
		{
			TArray<FString> NewSkills;
			TArray<FString> NewRunes;
			SkillSub->CollectUnlocksForLevelRange(OldLevel, NewLevel, NewSkills, NewRunes);
			if (!NewSkills.IsEmpty())
			{
				UnlockParts.Add(FString::Printf(TEXT("可学习技能：%s"), *FString::Join(NewSkills, TEXT("、"))));
			}
		}
	}

	TArray<FString> Lines;
	if (!StatParts.IsEmpty())
	{
		Lines.Add(FString::Join(StatParts, TEXT("    ")));
	}
	if (!UnlockParts.IsEmpty())
	{
		Lines.Add(FString::Join(UnlockParts, TEXT("    ")));
	}

	if (IsValid(LevelUpDetailsText))
	{
		LevelUpDetailsText->SetText(FText::FromString(FString::Join(Lines, TEXT("\n"))));
	}

	// 人物从 1 级开始，每升一级获得 1 点。跨级时也只显示一次提示。
	bShowingSkillPointHint = NewLevel > OldLevel && OldLevel <= CombatHUDRuntimeStyle::SkillHintPointCount;
	if (LevelUpSkillPromptText)
	{
		LevelUpSkillPromptText->SetVisibility(bShowingSkillPointHint ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bShowingSkillPointHint)
		{
			const FText KeyLabel = GetDefault<USkillSystemSettings>()->ToggleKey.GetDisplayName(false);
			LevelUpSkillPromptText->SetText(FText::Format(
				FText::FromString(TEXT("按  [ {0} ]  学习或升级技能")), KeyLabel));
		}
	}
	LevelUpBannerElapsed = 0.0f;
	LevelUpBannerBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
	LevelUpBannerBorder->SetRenderOpacity(0.0f);
}

void UCombatHUDWidget::UpdateLevelUpBanner(float DeltaTime)
{
	if (!IsValid(LevelUpBannerBorder) || LevelUpBannerElapsed < 0.0f)
	{
		return;
	}

	constexpr float FadeInSec = 0.25f;
	const float HoldSec = bShowingSkillPointHint ? 6.0f : 3.0f;
	constexpr float FadeOutSec = 0.65f;
	const float TotalSec = FadeInSec + HoldSec + FadeOutSec;

	LevelUpBannerElapsed += DeltaTime;
	if (LevelUpBannerElapsed >= TotalSec)
	{
		LevelUpBannerElapsed = -1.0f;
		LevelUpBannerBorder->SetRenderOpacity(0.0f);
		LevelUpBannerBorder->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	float Alpha = 1.0f;
	if (LevelUpBannerElapsed < FadeInSec)
	{
		Alpha = FMath::Clamp(LevelUpBannerElapsed / FadeInSec, 0.0f, 1.0f);
	}
	else if (LevelUpBannerElapsed > FadeInSec + HoldSec)
	{
		Alpha = FMath::Clamp(1.0f - (LevelUpBannerElapsed - FadeInSec - HoldSec) / FadeOutSec, 0.0f, 1.0f);
	}
	LevelUpBannerBorder->SetRenderOpacity(Alpha);
}

void UCombatHUDWidget::UpdateStaminaRing(AHeroCharacter* InHero, float DeltaTime)
{
	if (!IsValid(StaminaRingImage))
	{
		return;
	}
	const UHeroStaminaComponent* Stamina = IsValid(InHero) ? InHero->StaminaComp.Get() : nullptr;
	if (!Stamina || !InHero->IsAlive())
	{
		StaminaRingOpacity = 0.0f;
		StaminaFullHoldTimer = 0.0f;
		StaminaRingImage->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const bool bIsFull = Stamina->IsFull();
	constexpr float FullHoldSec = 0.35f;
	if (!bIsFull)
	{
		StaminaFullHoldTimer = 0.0f;
		StaminaRingOpacity = FMath::FInterpTo(StaminaRingOpacity, 1.0f, DeltaTime, 16.0f);
	}
	else if (StaminaRingOpacity > KINDA_SMALL_NUMBER)
	{
		StaminaFullHoldTimer += DeltaTime;
		if (StaminaFullHoldTimer >= FullHoldSec)
		{
			StaminaRingOpacity = FMath::Max(0.0f, StaminaRingOpacity - DeltaTime * 3.6f);
		}
	}

	if (StaminaRingOpacity <= 0.01f)
	{
		StaminaRingOpacity = 0.0f;
		StaminaRingImage->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		StaminaRingImage->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	FVector CamLoc = FVector::ZeroVector;
	FRotator CamRot = FRotator::ZeroRotator;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector CamRight = FRotationMatrix(CamRot).GetScaledAxis(EAxis::Y);
	const FVector WorldAnchor = InHero->GetActorLocation() + CamRight * 64.0f + FVector(0.0f, 0.0f, 54.0f);

	FVector2D ScreenPos = FVector2D::ZeroVector;
	if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, WorldAnchor, ScreenPos, false))
	{
		StaminaRingImage->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	if (UCanvasPanelSlot* RingSlot = Cast<UCanvasPanelSlot>(StaminaRingImage->Slot))
	{
		RingSlot->SetPosition(ScreenPos);
	}
	if (UMaterialInstanceDynamic* RingMat = StaminaRingImage->GetDynamicMaterial())
	{
		const float Pct = Stamina->GetStaminaPercent();
		RingMat->SetScalarParameterValue(TEXT("Percent"), Pct);
		const float WarnVal = Stamina->IsExhausted() ? 1.0f : (Pct < 0.22f ? 0.55f : 0.0f);
		RingMat->SetScalarParameterValue(TEXT("Exhausted"), WarnVal);
	}
	StaminaRingImage->SetRenderOpacity(StaminaRingOpacity);
	StaminaRingImage->SetVisibility(ESlateVisibility::HitTestInvisible);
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

	for (int32 SlotIdx = 0; SkillConfig && SlotIdx < SkillSlotWidgets.Num(); ++SlotIdx)
	{
		const FSkillSlotCatalog* Catalog = SkillConfig->FindSlotCatalog(SlotIdx);
		if (SkillSlotWidgets[SlotIdx] && Catalog && !Catalog->Skills.IsEmpty())
		{
			SkillSlotWidgets[SlotIdx]->RefreshSlotDisplay(Catalog->Skills[0].Icon, true, true);
			SkillSlotWidgets[SlotIdx]->UpdateResourceVisual(0, 0.0f, 0.0f, 0.0f);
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

	UpdateRageFlameDisplay(2.6f, CombatHUDRuntimeStyle::MaxRagePips);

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

	// 2. 血条下方的怒气晶格
	const float CurrentRageValue = InHero->GetCurrentRage();
	UpdateRageFlameDisplay(CurrentRageValue, InHero->GetMaxRageCharges());

	// 3. 左下角技能图标与右上角动态提示
	const USkillProgressionSubsystem* SkillSub = USkillProgressionSubsystem::GetForActor(InHero);
	for (int32 SlotIdx = 0; SlotIdx < SkillSlotWidgets.Num(); ++SlotIdx)
	{
		UCombatHUDSkillSlotWidget* SlotWidget = SkillSlotWidgets[SlotIdx];
		if (!IsValid(SlotWidget))
		{
			continue;
		}

		const int32 EquippedID = InHero->GetEquippedSkillID(SlotIdx);
		const bool bEquipped = EquippedID > 0;
		const int32 RageCost = bEquipped ? InHero->GetSkillRageCostByID(EquippedID) : 0;
		const USkillComponent* Skills = bEquipped ? InHero->SkillComp.Get() : nullptr;
		const float Cooldown = Skills ? Skills->GetSkillCooldownFraction(EquippedID) : 0.0f;
		int32 Charges = 0;
		const float Seconds = Cooldown > 0.0f ? Skills->GetSkillCDDetails(EquippedID, Charges) : 0.0f;
		const bool bUsable = bEquipped && InHero->HasEnoughRage(RageCost)
			&& (!Skills || (Skills->IsSkillReady(EquippedID) && Skills->CanCastSkillNow(EquippedID)));
		SlotWidget->RefreshSlotDisplay(SkillSub ? SkillSub->GetEquippedSkillIcon(SlotIdx) : TSoftObjectPtr<UTexture2D>(), bEquipped, bUsable);
		SlotWidget->UpdateResourceVisual(RageCost, CurrentRageValue, Cooldown, Seconds);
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
		// 攻击中的技能锁会阻止跳跃，但仍可闪避取消攻击（需足够体力）。
		const UAnimInstance* Anim = InHero->GetMesh()->GetAnimInstance();
		const bool bDrinking = Anim && InHero->DrinkMontage && Anim->Montage_IsPlaying(InHero->DrinkMontage);
		const bool bHasStamina = !InHero->StaminaComp || InHero->StaminaComp->CanDodge();
		const bool bCanSidestep = InHero->CanHeroAttack() && !bDrinking && bHasStamina
			&& InHero->GetCharacterMovement()->IsMovingOnGround();
		HintDodgeRow->SetRenderOpacity(bCanSidestep ? 1.0f : 0.56f);
	}
	if (IsValid(HintJumpRow))
	{
		HintJumpRow->SetRenderOpacity(InHero->CanHeroJump() ? 1.0f : 0.56f);
	}

	const bool bHasNewUnlocks = SkillSub && SkillSub->HasUnseenUnlocks();
	if (bShowingSkillPointHint && SkillSub && SkillSub->IsSkillScreenOpen())
	{
		bShowingSkillPointHint = false;
		LevelUpBannerElapsed = -1.0f;
		if (LevelUpBannerBorder) LevelUpBannerBorder->SetVisibility(ESlateVisibility::Collapsed);
	}
	const bool bPrompt = HintSkillMenuRow && bHasNewUnlocks && SkillSub->GetCharacterLevel() <= CombatHUDRuntimeStyle::SkillHintPointCount + 1
		&& SkillSub->GetAvailableSkillPoints() > 0;
	if (HintSkillMenuRow)
	{
		HintSkillMenuRow->SetVisibility(bPrompt ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (IsValid(HintInventoryLabelText))
	{
		if (bHasNewUnlocks && !bPrompt)
		{
			HintInventoryLabelText->SetText(FText::FromString(TEXT("菜单 ●")));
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
				// 怪物表有些行用自身编号占位，只显示血条，避免把内部编号当作名字。
				const FString& TargetName = Enemy->CharacterDataComp->displayName;
				const AMonsterCharacter* MonsterTarget = Cast<AMonsterCharacter>(Enemy);
				const bool bIsPlaceholder = MonsterTarget && TargetName == FString::FromInt(MonsterTarget->MonsterBaseID);
				EnemyNameText->SetText(bIsPlaceholder ? FText::GetEmpty() : FText::FromString(TargetName));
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
		const bool bNeedsHeal = !IsValid(InHero->CharacterDataComp)
			|| InHero->CharacterDataComp->GetCurrentHP() < InHero->CharacterDataComp->GetMaxHP();
		const bool bUsable = InHero->PotionCharges > 0 && Remain <= 0.0f && bNeedsHeal;
		PotionHotkeyText->SetRenderOpacity(bUsable ? 1.0f : 0.58f);
	}
}

FString UCombatHUDWidget::GetHintSkillSlotText(int32 SlotIndex) const
{
	const AHeroCharacter* Hero = ResolveHeroCharacter();
	return Hero && SkillSlotWidgets.IsValidIndex(SlotIndex) ? Hero->GetEquippedSkillDisplayName(SlotIndex) : FString();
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
