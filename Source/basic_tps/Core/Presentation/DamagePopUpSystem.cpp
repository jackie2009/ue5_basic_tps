#include "DamagePopUpSystem.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CapsuleComponent.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "TextureResource.h"
#include "basic_tps/Core/Character/CombatCharacter.h"
#include "basic_tps/Core/Character/HeroCharacter.h"
#include "basic_tps/Core/Data/CombatTypes.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

namespace DamagePopUpPalette
{
	// 低饱和、高明度对比的中世纪严肃写实色盘（羊皮纸 / 古熔金 / 余烬 / 寒霜 / 暗铁锈血）
	static FLinearColor FromHex(const TCHAR* Hex)
	{
		return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
	}

	static FLinearColor IvoryNormal()      { return FromHex(TEXT("EAE4D7")); } // 暖象牙白
	static FLinearColor CritFlash()        { return FromHex(TEXT("FFF2C2")); } // 暴击初帧炽白金
	static FLinearColor CritMoltenGold()   { return FromHex(TEXT("F2B84B")); } // 暴击主色古熔金
	static FLinearColor BurnEmber()        { return FromHex(TEXT("D96832")); } // 灼烧余烬橘红
	static FLinearColor IceFrost()         { return FromHex(TEXT("A9D6E5")); } // 寒霜青白
	static FLinearColor LightningPale()    { return FromHex(TEXT("C8D8FF")); } // 闪电苍银蓝
	static FLinearColor LightningChain()   { return FromHex(TEXT("A9BBE6")); } // 连锁次跳淡银蓝
	static FLinearColor PlayerCrimson()    { return FromHex(TEXT("B8322E")); } // 玩家受击暗铁锈血红
	static FLinearColor BlockedSteel()     { return FromHex(TEXT("9FA6AD")); } // 盾牌格挡暗钢灰
	static FLinearColor GoldFlash()        { return FromHex(TEXT("FFF7CC")); } // 金币初帧香槟亮金
	static FLinearColor GoldRoyal()        { return FromHex(TEXT("FFD24C")); } // 金币主色皇家纯金

	static FLinearColor OutlineCharcoal()  { return FromHex(TEXT("0B0A09")); }
	static FLinearColor OutlineCritBrown() { return FromHex(TEXT("1F0F04")); }
	static FLinearColor OutlineGold()      { return FromHex(TEXT("261502")); }
	static FLinearColor OutlineBurn()      { return FromHex(TEXT("140905")); }
	static FLinearColor OutlineIce()       { return FromHex(TEXT("0C1B24")); }
	static FLinearColor OutlineLightning() { return FromHex(TEXT("0D1226")); }
	static FLinearColor OutlineBlood()     { return FromHex(TEXT("090404")); }
	static FLinearColor OutlineSteel()     { return FromHex(TEXT("101317")); }
}

// ============================================================================
// UDamagePopUpWidget
// ============================================================================

TSharedRef<SWidget> UDamagePopUpWidget::RebuildWidget()
{
	if (!WidgetTree)
	{
		return Super::RebuildWidget();
	}

	if (!RootOverlay)
	{
		RootOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("PopUpRootOverlay"));
		WidgetTree->RootWidget = RootOverlay;

		CritGlowImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("CritBackGlow"));
		CritGlowImage->SetVisibility(ESlateVisibility::Collapsed);
		if (UOverlaySlot* GlowSlot = RootOverlay->AddChildToOverlay(CritGlowImage))
		{
			GlowSlot->SetHorizontalAlignment(HAlign_Center);
			GlowSlot->SetVerticalAlignment(VAlign_Center);
		}

		DamageText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DamageNumberText"));
		DamageText->SetJustification(ETextJustify::Center);
		if (UOverlaySlot* TextSlot = RootOverlay->AddChildToOverlay(DamageText))
		{
			TextSlot->SetHorizontalAlignment(HAlign_Center);
			TextSlot->SetVerticalAlignment(VAlign_Center);
		}
	}

	if (bInitialized)
	{
		ApplyStyleVisuals();
	}

	return Super::RebuildWidget();
}

void UDamagePopUpWidget::InitPopUp(const FVector& InWorldAnchor, int32 InAmount, EDamagePopUpStyle InStyle, UFont* InFont, UTexture2D* InCritGlowTex)
{
	WorldAnchor = InWorldAnchor;
	Amount = FMath::Max(0, InAmount);
	Style = InStyle;
	CachedFont = InFont;
	CachedCritGlowTex = InCritGlowTex;
	Elapsed = 0.0f;
	bInitialized = true;

	// 随机左右微倾方向，避免连击数字全部堆在一条竖线上
	DriftDirX = FMath::RandBool() ? 1.0f : -1.0f;

	switch (Style)
	{
	case EDamagePopUpStyle::Critical:
		Duration = 0.95f;
		BaseFontSize = 36.0f;
		DriftSpeedX = FMath::FRandRange(8.0f, 18.0f);
		PeakRiseY = 58.0f;
		PrimaryColor = DamagePopUpPalette::CritMoltenGold();
		ImpactFlashColor = DamagePopUpPalette::CritFlash();
		break;

	case EDamagePopUpStyle::BurnDoT:
		Duration = 0.55f;
		BaseFontSize = 19.0f;
		DriftSpeedX = FMath::FRandRange(2.0f, 8.0f);
		PeakRiseY = 38.0f;
		PrimaryColor = DamagePopUpPalette::BurnEmber();
		ImpactFlashColor = PrimaryColor;
		break;

	case EDamagePopUpStyle::Ice:
		Duration = 0.68f;
		BaseFontSize = 24.0f;
		DriftSpeedX = FMath::FRandRange(18.0f, 34.0f);
		PeakRiseY = 50.0f;
		PrimaryColor = DamagePopUpPalette::IceFrost();
		ImpactFlashColor = PrimaryColor;
		break;

	case EDamagePopUpStyle::Lightning:
		Duration = 0.65f;
		BaseFontSize = 24.0f;
		DriftSpeedX = FMath::FRandRange(22.0f, 40.0f);
		PeakRiseY = 52.0f;
		PrimaryColor = DamagePopUpPalette::LightningPale();
		ImpactFlashColor = FLinearColor(0.95f, 0.97f, 1.0f, 1.0f);
		break;

	case EDamagePopUpStyle::LightningChain:
		Duration = 0.58f;
		BaseFontSize = 20.0f;
		DriftSpeedX = FMath::FRandRange(14.0f, 26.0f);
		PeakRiseY = 42.0f;
		PrimaryColor = DamagePopUpPalette::LightningChain();
		ImpactFlashColor = PrimaryColor;
		break;

	case EDamagePopUpStyle::PlayerHurt:
		Duration = 0.75f;
		BaseFontSize = 26.0f;
		DriftSpeedX = FMath::FRandRange(28.0f, 46.0f);
		PeakRiseY = 30.0f;
		PrimaryColor = DamagePopUpPalette::PlayerCrimson();
		ImpactFlashColor = DamagePopUpPalette::FromHex(TEXT("E25A54"));
		break;

	case EDamagePopUpStyle::Blocked:
		Duration = 0.55f;
		BaseFontSize = 20.0f;
		DriftSpeedX = FMath::FRandRange(12.0f, 22.0f);
		PeakRiseY = 30.0f;
		PrimaryColor = DamagePopUpPalette::BlockedSteel();
		ImpactFlashColor = PrimaryColor;
		break;

	case EDamagePopUpStyle::GoldPickup:
		Duration = 1.05f;
		BaseFontSize = 21.0f;
		DriftSpeedX = FMath::FRandRange(4.0f, 12.0f);
		PeakRiseY = 68.0f;
		PrimaryColor = DamagePopUpPalette::GoldRoyal();
		ImpactFlashColor = DamagePopUpPalette::GoldFlash();
		break;

	case EDamagePopUpStyle::PhysicalNormal:
	default:
		Duration = 0.65f;
		BaseFontSize = 24.0f;
		DriftSpeedX = FMath::FRandRange(22.0f, 42.0f);
		PeakRiseY = 50.0f;
		PrimaryColor = DamagePopUpPalette::IvoryNormal();
		ImpactFlashColor = PrimaryColor;
		break;
	}

	SetVisibility(ESlateVisibility::HitTestInvisible);
	ApplyStyleVisuals();
	UpdateMotionAndProjection();
}

void UDamagePopUpWidget::ApplyStyleVisuals()
{
	if (!DamageText)
	{
		return;
	}

	const float GlobalScale = FMath::Clamp(UDamagePopUpSettings::Get()->GlobalScale, 0.5f, 2.5f);
	const bool bIsCrit = (Style == EDamagePopUpStyle::Critical);
	const bool bIsGold = (Style == EDamagePopUpStyle::GoldPickup);

	// 玩家受击加减号，金币显示“+xxx 金币”，敌人伤害保持干净纯粹的罗马碑铭数字
	if (bIsGold)
	{
		DamageText->SetText(FText::FromString(FString::Printf(TEXT("+%d 金币"), Amount)));
	}
	else if (Amount == 0)
	{
		DamageText->SetText(Style == EDamagePopUpStyle::Blocked
			? NSLOCTEXT("CombatDamagePopUp", "Blocked", "格挡")
			: NSLOCTEXT("CombatDamagePopUp", "Absorbed", "吸收"));
	}
	else
	{
		const FString DisplayStr = (Style == EDamagePopUpStyle::PlayerHurt)
			? FString::Printf(TEXT("-%d"), Amount)
			: FString::FromInt(Amount);
		DamageText->SetText(FText::FromString(DisplayStr));
	}

	// 中文文案（吸收 / 金币）使用引擎默认含中文字形的 Bold 字体，避免纯拉丁衬线体缺字
	FSlateFontInfo FontInfo = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), FMath::RoundToInt(BaseFontSize * GlobalScale));
	if (CachedFont && Amount > 0 && !bIsGold)
	{
		FontInfo.FontObject = CachedFont;
		FontInfo.TypefaceFontName = bIsCrit ? FName(TEXT("Black")) : FName(TEXT("Bold"));
	}
	FontInfo.LetterSpacing = (Amount == 0 || bIsGold) ? 15 : (bIsCrit ? 55 : 30);

	FFontOutlineSettings Outline;
	Outline.bSeparateFillAlpha = false;
	Outline.bApplyOutlineToDropShadows = false;
	switch (Style)
	{
	case EDamagePopUpStyle::Critical:
		Outline.OutlineSize = 3;
		Outline.OutlineColor = DamagePopUpPalette::OutlineCritBrown();
		break;
	case EDamagePopUpStyle::GoldPickup:
		Outline.OutlineSize = 2;
		Outline.OutlineColor = DamagePopUpPalette::OutlineGold();
		break;
	case EDamagePopUpStyle::BurnDoT:
		Outline.OutlineSize = 2;
		Outline.OutlineColor = DamagePopUpPalette::OutlineBurn();
		break;
	case EDamagePopUpStyle::Ice:
		Outline.OutlineSize = 2;
		Outline.OutlineColor = DamagePopUpPalette::OutlineIce();
		break;
	case EDamagePopUpStyle::Lightning:
	case EDamagePopUpStyle::LightningChain:
		Outline.OutlineSize = 2;
		Outline.OutlineColor = DamagePopUpPalette::OutlineLightning();
		break;
	case EDamagePopUpStyle::PlayerHurt:
		Outline.OutlineSize = 2;
		Outline.OutlineColor = DamagePopUpPalette::OutlineBlood();
		break;
	case EDamagePopUpStyle::Blocked:
		Outline.OutlineSize = 2;
		Outline.OutlineColor = DamagePopUpPalette::OutlineSteel();
		break;
	default:
		Outline.OutlineSize = 2;
		Outline.OutlineColor = DamagePopUpPalette::OutlineCharcoal();
		break;
	}
	FontInfo.OutlineSettings = Outline;
	DamageText->SetFont(FontInfo);

	// 柔和深黑投影增强 3D 复杂明暗背景下的可读性
	DamageText->SetShadowOffset(bIsCrit ? FVector2D(2.0f, 2.5f) : FVector2D(1.5f, 2.0f));
	DamageText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, bIsCrit ? 0.85f : 0.75f));
	DamageText->SetColorAndOpacity(FSlateColor(ImpactFlashColor));

	// 暴击与金币背后的暖金微光底纹
	if (CritGlowImage)
	{
		const bool bShowGlow = CachedCritGlowTex && ((bIsCrit && UDamagePopUpSettings::Get()->bEnableCritBackGlow) || bIsGold);
		if (bShowGlow)
		{
			FSlateBrush GlowBrush;
			GlowBrush.SetResourceObject(CachedCritGlowTex);
			GlowBrush.ImageSize = bIsGold
				? FVector2D(155.0f * GlobalScale, 34.0f * GlobalScale)
				: FVector2D(170.0f * GlobalScale, 42.0f * GlobalScale);
			GlowBrush.DrawAs = ESlateBrushDrawType::Image;
			GlowBrush.TintColor = FSlateColor(bIsGold
				? FLinearColor(1.0f, 0.82f, 0.24f, 1.0f)
				: FLinearColor(1.0f, 0.78f, 0.32f, 1.0f));
			CritGlowImage->SetBrush(GlowBrush);
			CritGlowImage->SetVisibility(ESlateVisibility::HitTestInvisible);
			CritGlowImage->SetRenderOpacity(0.0f);
		}
		else
		{
			CritGlowImage->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void UDamagePopUpWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bInitialized)
	{
		return;
	}

	Elapsed += InDeltaTime;
	if (Elapsed >= Duration)
	{
		RemoveFromParent();
		return;
	}

	UpdateMotionAndProjection();
}

void UDamagePopUpWidget::UpdateMotionAndProjection()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC)
	{
		PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	}
	if (!PC)
	{
		return;
	}

	FVector2D ScreenPos = FVector2D::ZeroVector;
	const bool bOnScreen = UGameplayStatics::ProjectWorldToScreen(PC, WorldAnchor, ScreenPos, true);
	if (!bOnScreen)
	{
		SetRenderOpacity(0.0f);
		return;
	}

	const float T = FMath::Clamp(Elapsed / FMath::Max(0.01f, Duration), 0.0f, 1.0f);
	float Scale = 1.0f;
	float Alpha = 1.0f;
	float OffsetX = 0.0f;
	float OffsetY = 0.0f;
	FLinearColor CurrentColor = PrimaryColor;

	if (Style == EDamagePopUpStyle::Critical)
	{
		// 暴击曲线：0~0.07s 猛砸超调(0.35->1.45) + 2帧微抖；0.07~0.16s 回弹(1.45->1.08)；
		// 0.16~0.42s 高点停顿(Hang Time)让玩家看清大金字；0.42~0.95s 慢速上浮淡出
		if (Elapsed < 0.07f)
		{
			const float P = Elapsed / 0.07f;
			const float EaseOut = 1.0f - FMath::Pow(1.0f - P, 3.0f);
			Scale = FMath::Lerp(0.35f, 1.45f, EaseOut);
			Alpha = FMath::Clamp(P * 2.5f, 0.0f, 1.0f);
			OffsetX = FMath::Sin(Elapsed * 190.0f) * 3.5f;
			OffsetY = -FMath::Lerp(4.0f, 22.0f, EaseOut);
			CurrentColor = ImpactFlashColor;
		}
		else if (Elapsed < 0.16f)
		{
			const float P = (Elapsed - 0.07f) / 0.09f;
			const float Ease = 1.0f - FMath::Pow(1.0f - P, 2.0f);
			Scale = FMath::Lerp(1.45f, 1.08f, Ease);
			OffsetX = DriftDirX * DriftSpeedX * 0.16f * P;
			OffsetY = -FMath::Lerp(22.0f, 32.0f, Ease);
			CurrentColor = FMath::Lerp(ImpactFlashColor, PrimaryColor, Ease);
		}
		else if (Elapsed < 0.42f)
		{
			// 高点停顿：几乎静止，轻微上飘 4px，稳稳停在视野中
			const float P = (Elapsed - 0.16f) / 0.26f;
			Scale = FMath::Lerp(1.08f, 1.04f, P);
			OffsetX = DriftDirX * DriftSpeedX * (0.16f + 0.12f * P);
			OffsetY = -FMath::Lerp(32.0f, 36.0f, P);
			CurrentColor = PrimaryColor;
		}
		else
		{
			const float P = (Elapsed - 0.42f) / FMath::Max(0.01f, Duration - 0.42f);
			const float Fade = 1.0f - FMath::Pow(P, 1.6f);
			Scale = FMath::Lerp(1.04f, 0.96f, P);
			Alpha = FMath::Clamp(Fade, 0.0f, 1.0f);
			OffsetX = DriftDirX * DriftSpeedX * (0.28f + 0.45f * P);
			OffsetY = -FMath::Lerp(36.0f, PeakRiseY, P);
			CurrentColor = PrimaryColor;
		}

		// 背后暗金斩击星芒微光：0~0.06s 亮起拉伸，0.06~0.28s 柔和散尽
		if (CritGlowImage && CritGlowImage->GetVisibility() != ESlateVisibility::Collapsed)
		{
			if (Elapsed < 0.06f)
			{
				const float GP = Elapsed / 0.06f;
				CritGlowImage->SetRenderOpacity(0.85f * GP);
				CritGlowImage->SetRenderScale(FVector2D(FMath::Lerp(0.45f, 1.25f, GP), FMath::Lerp(0.6f, 1.05f, GP)));
			}
			else if (Elapsed < 0.28f)
			{
				const float GP = (Elapsed - 0.06f) / 0.22f;
				CritGlowImage->SetRenderOpacity(0.85f * FMath::Pow(1.0f - GP, 2.0f));
				CritGlowImage->SetRenderScale(FVector2D(FMath::Lerp(1.25f, 1.45f, GP), FMath::Lerp(1.05f, 0.75f, GP)));
			}
			else
			{
				CritGlowImage->SetRenderOpacity(0.0f);
			}
		}
	}
	else if (Style == EDamagePopUpStyle::GoldPickup)
	{
		// 金币拾取：轻盈弹起 + 稳步上浮 + 柔滑淡出，配短暂亮金底光
		if (Elapsed < 0.10f)
		{
			const float P = Elapsed / 0.10f;
			const float EaseOut = 1.0f - FMath::Pow(1.0f - P, 2.5f);
			Scale = FMath::Lerp(0.68f, 1.16f, EaseOut);
			Alpha = FMath::Clamp(P * 2.2f, 0.0f, 1.0f);
			CurrentColor = FMath::Lerp(ImpactFlashColor, PrimaryColor, P);
		}
		else if (Elapsed < 0.22f)
		{
			const float P = (Elapsed - 0.10f) / 0.12f;
			Scale = FMath::Lerp(1.16f, 1.0f, P);
			CurrentColor = PrimaryColor;
		}
		else
		{
			Scale = 1.0f;
			CurrentColor = PrimaryColor;
		}

		OffsetX = DriftDirX * DriftSpeedX * T;
		OffsetY = -PeakRiseY * (1.0f - FMath::Pow(1.0f - T, 1.65f));
		if (T > 0.58f)
		{
			const float FadeP = (T - 0.58f) / 0.42f;
			Alpha = FMath::Clamp(1.0f - FMath::Pow(FadeP, 1.45f), 0.0f, 1.0f);
		}

		if (CritGlowImage && CritGlowImage->GetVisibility() != ESlateVisibility::Collapsed)
		{
			if (Elapsed < 0.08f)
			{
				const float GP = Elapsed / 0.08f;
				CritGlowImage->SetRenderOpacity(0.55f * GP);
				CritGlowImage->SetRenderScale(FVector2D(FMath::Lerp(0.55f, 1.15f, GP), FMath::Lerp(0.65f, 1.0f, GP)));
			}
			else if (Elapsed < 0.34f)
			{
				const float GP = (Elapsed - 0.08f) / 0.26f;
				CritGlowImage->SetRenderOpacity(0.55f * FMath::Pow(1.0f - GP, 2.0f));
				CritGlowImage->SetRenderScale(FVector2D(FMath::Lerp(1.15f, 1.32f, GP), FMath::Lerp(1.0f, 0.80f, GP)));
			}
			else
			{
				CritGlowImage->SetRenderOpacity(0.0f);
			}
		}
	}
	else if (Style == EDamagePopUpStyle::BurnDoT)
	{
		// 灼烧 DoT：无弹跳、无抖动，垂直匀速慢飘并淡出
		Scale = 1.0f;
		OffsetX = DriftDirX * DriftSpeedX * T;
		OffsetY = -PeakRiseY * T;
		if (Elapsed < 0.08f)
		{
			Alpha = Elapsed / 0.08f;
		}
		else if (T > 0.6f)
		{
			Alpha = 1.0f - (T - 0.6f) / 0.4f;
		}
	}
	else if (Style == EDamagePopUpStyle::PlayerHurt)
	{
		// 玩家受击：短促横向震动 + 微弧线下落感，和敌人飘字方向错开
		if (Elapsed < 0.08f)
		{
			const float P = Elapsed / 0.08f;
			Scale = FMath::Lerp(0.75f, 1.15f, P);
			CurrentColor = FMath::Lerp(ImpactFlashColor, PrimaryColor, P);
		}
		else
		{
			const float P = (Elapsed - 0.08f) / FMath::Max(0.01f, Duration - 0.08f);
			Scale = FMath::Lerp(1.15f, 0.96f, FMath::Min(1.0f, P * 2.0f));
		}
		const float Shake = (Elapsed < 0.12f) ? FMath::Sin(Elapsed * 150.0f) * 3.0f : 0.0f;
		OffsetX = DriftDirX * DriftSpeedX * T + Shake;
		// 先轻微上抬 20px 再微落，带沉重受击感
		OffsetY = -(PeakRiseY * FMath::Sin(T * PI * 0.75f));
		Alpha = (T > 0.62f) ? (1.0f - (T - 0.62f) / 0.38f) : 1.0f;
	}
	else
	{
		// 普通命中 / 冰 / 电 / 格挡：轻快弹出 + 微斜抛物线飘出 + 末尾淡出
		if (Elapsed < 0.08f)
		{
			const float P = Elapsed / 0.08f;
			Scale = FMath::Lerp(0.82f, 1.04f, P);
			CurrentColor = FMath::Lerp(ImpactFlashColor, PrimaryColor, P);
		}
		else if (Elapsed < 0.16f)
		{
			const float P = (Elapsed - 0.08f) / 0.08f;
			Scale = FMath::Lerp(1.04f, 1.0f, P);
		}
		else
		{
			Scale = 1.0f;
		}

		OffsetX = DriftDirX * DriftSpeedX * FMath::Sqrt(T);
		OffsetY = -PeakRiseY * (1.0f - FMath::Pow(1.0f - T, 1.8f));
		Alpha = (T > 0.60f) ? (1.0f - (T - 0.60f) / 0.40f) : 1.0f;
	}

	if (DamageText)
	{
		DamageText->SetColorAndOpacity(FSlateColor(CurrentColor));
		DamageText->SetRenderScale(FVector2D(Scale, Scale));
	}

	SetRenderOpacity(FMath::Clamp(Alpha, 0.0f, 1.0f));
	SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
	SetPositionInViewport(ScreenPos + FVector2D(OffsetX, OffsetY), true);
}

// ============================================================================
// UDamagePopUpSubsystem
// ============================================================================

void UDamagePopUpSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	RegisterConsoleCommands();
}

void UDamagePopUpSubsystem::Deinitialize()
{
	UnregisterConsoleCommands();
	CachedFont = nullptr;
	CritGlowTexture = nullptr;
	Super::Deinitialize();
}

void UDamagePopUpSubsystem::RegisterConsoleCommands()
{
	if (TestPopUpCmd || !GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}

	TWeakObjectPtr<UDamagePopUpSubsystem> WeakThis(this);
	TestPopUpCmd = IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Combat.TestDamagePopUp"),
		TEXT("预览中世纪伤害飘字样式：Combat.TestDamagePopUp [all|normal|crit|burn|ice|lightning|player|block]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			UDamagePopUpSubsystem* Self = WeakThis.Get();
			if (!Self || !Self->GetWorld()) return;
			APlayerController* PC = UGameplayStatics::GetPlayerController(Self->GetWorld(), 0);
			APawn* Pawn = PC ? PC->GetPawn() : nullptr;
			if (!Pawn) return;

			const FVector BaseLoc = Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * 180.0f + FVector(0.0f, 0.0f, 70.0f);
			const FString Mode = Args.Num() > 0 ? Args[0].ToLower() : TEXT("all");

			if (Mode == TEXT("crit"))
			{
				Self->SpawnInternal(BaseLoc + FVector(0, 0, 20), 248, EDamagePopUpStyle::Critical);
			}
			else if (Mode == TEXT("normal"))
			{
				Self->SpawnInternal(BaseLoc, 86, EDamagePopUpStyle::PhysicalNormal);
			}
			else if (Mode == TEXT("burn"))
			{
				Self->SpawnInternal(BaseLoc, 32, EDamagePopUpStyle::BurnDoT);
			}
			else if (Mode == TEXT("ice"))
			{
				Self->SpawnInternal(BaseLoc, 74, EDamagePopUpStyle::Ice);
			}
			else if (Mode == TEXT("lightning"))
			{
				Self->SpawnInternal(BaseLoc, 91, EDamagePopUpStyle::Lightning);
			}
			else if (Mode == TEXT("player"))
			{
				Self->SpawnInternal(Pawn->GetActorLocation() + FVector(0, 0, 70), 45, EDamagePopUpStyle::PlayerHurt);
			}
			else if (Mode == TEXT("block"))
			{
				Self->SpawnInternal(Pawn->GetActorLocation() + FVector(0, 0, 70), 14, EDamagePopUpStyle::Blocked);
			}
			else if (Mode == TEXT("gold"))
			{
				Self->SpawnInternal(BaseLoc, 128, EDamagePopUpStyle::GoldPickup);
			}
			else
			{
				// all: 依次在前方左右展开预览，方便对比普通与暴击
				const FVector Right = Pawn->GetActorRightVector();
				Self->SpawnInternal(BaseLoc - Right * 70.0f, 84, EDamagePopUpStyle::PhysicalNormal);
				Self->SpawnInternal(BaseLoc + FVector(0, 0, 22), 268, EDamagePopUpStyle::Critical);
				Self->SpawnInternal(BaseLoc + Right * 70.0f, 34, EDamagePopUpStyle::BurnDoT);
				Self->SpawnInternal(BaseLoc - Right * 35.0f - FVector(0, 0, 28), 62, EDamagePopUpStyle::Ice);
				Self->SpawnInternal(BaseLoc + Right * 35.0f - FVector(0, 0, 28), 79, EDamagePopUpStyle::Lightning);
				Self->SpawnInternal(Pawn->GetActorLocation() + FVector(0, 0, 75), 42, EDamagePopUpStyle::PlayerHurt);
			}
		}),
		ECVF_Default);
}

void UDamagePopUpSubsystem::UnregisterConsoleCommands()
{
	if (TestPopUpCmd)
	{
		IConsoleManager::Get().UnregisterConsoleObject(TestPopUpCmd);
		TestPopUpCmd = nullptr;
	}
}

EDamagePopUpStyle UDamagePopUpSubsystem::ResolveStyle(const ACombatCharacter* Victim, const FCombatResult& Result)
{
	if (Victim && Victim->IsA<AHeroCharacter>())
	{
		return Result.bIsBlock ? EDamagePopUpStyle::Blocked : EDamagePopUpStyle::PlayerHurt;
	}

	if (Result.bIsCritical)
	{
		return EDamagePopUpStyle::Critical;
	}

	if (Result.Calc.bIsExtraDamage)
	{
		switch (Result.Calc.ExtraDamageElement)
		{
		case DamageElementEnum::Fire:      return EDamagePopUpStyle::BurnDoT;
		case DamageElementEnum::Ice:       return EDamagePopUpStyle::Ice;
		case DamageElementEnum::Lightning: return EDamagePopUpStyle::LightningChain;
		default:                           return EDamagePopUpStyle::PhysicalNormal;
		}
	}

	// 直伤里若元素伤害占主导（如纯冰/纯电技能），用对应元素色
	const float Phys = Result.Calc.PhysicalDamage;
	const float Ice = Result.Calc.ElementDamage[DamageElementEnum::Ice];
	const float Lightning = Result.Calc.ElementDamage[DamageElementEnum::Lightning];
	if (Ice > Phys && Ice >= Lightning)
	{
		return EDamagePopUpStyle::Ice;
	}
	if (Lightning > Phys && Lightning > Ice)
	{
		return EDamagePopUpStyle::Lightning;
	}

	return EDamagePopUpStyle::PhysicalNormal;
}

int32 UDamagePopUpSubsystem::GetZOrderForStyle(EDamagePopUpStyle Style)
{
	switch (Style)
	{
	case EDamagePopUpStyle::Critical:       return 10; // 永远压在最前
	case EDamagePopUpStyle::GoldPickup:     return 8;  // 金币飘字高亮清晰
	case EDamagePopUpStyle::PlayerHurt:     return 5;
	case EDamagePopUpStyle::Blocked:        return 2;
	case EDamagePopUpStyle::Ice:
	case EDamagePopUpStyle::Lightning:      return 1;
	case EDamagePopUpStyle::PhysicalNormal: return 0;
	case EDamagePopUpStyle::LightningChain: return -2;
	case EDamagePopUpStyle::BurnDoT:        return -5; // 垫底不抢主刀视线
	default:                                return 0;
	}
}

void UDamagePopUpSubsystem::SpawnFromCombatResult(ACombatCharacter* Victim, const FCombatResult& Result, const FVector& HitLocation)
{
	const bool bFullyAbsorbed = Result.FinalDamage == 0 && Result.Calc.DamageBeforeCommit > 0;
	if (!IsValid(Victim) || (Result.FinalDamage <= 0 && !bFullyAbsorbed))
	{
		return;
	}

	const EDamagePopUpStyle Style = ResolveStyle(Victim, Result);

	// 计算 3D 出生点：优先命中点，否则取角色胸口上方，并按类型叠加轻微随机散开与暴击抬高
	FVector Anchor = HitLocation;
	if (Anchor.IsNearlyZero())
	{
		float HalfHeight = 88.0f;
		if (const UCapsuleComponent* Cap = Victim->GetCapsuleComponent())
		{
			HalfHeight = Cap->GetScaledCapsuleHalfHeight();
		}
		Anchor = Victim->GetActorLocation() + FVector(0.0f, 0.0f, HalfHeight * 0.55f);
	}

	const float ScatterRadius = (Style == EDamagePopUpStyle::Critical) ? 14.0f : 26.0f;
	const float ExtraLiftZ = (Style == EDamagePopUpStyle::Critical)
		? 24.0f
		: (Style == EDamagePopUpStyle::BurnDoT ? -8.0f : 0.0f);

	Anchor.X += FMath::FRandRange(-ScatterRadius, ScatterRadius);
	Anchor.Y += FMath::FRandRange(-ScatterRadius, ScatterRadius);
	Anchor.Z += ExtraLiftZ + FMath::FRandRange(-6.0f, 10.0f);

	if (bFullyAbsorbed)
	{
		UWorld* World = Victim->GetWorld();
		if (World && World->IsGameWorld() && UDamagePopUpSettings::Get()->bEnableDamageNumbers)
		{
			if (UDamagePopUpSubsystem* Subsystem = World->GetSubsystem<UDamagePopUpSubsystem>())
			{
				Subsystem->SpawnInternal(Anchor, 0, Style);
			}
		}
		return;
	}
	SpawnDamagePopUp(Victim, Anchor, Result.FinalDamage, Style);
}

UDamagePopUpWidget* UDamagePopUpSubsystem::SpawnDamagePopUp(const UObject* WorldContext, const FVector& WorldLocation, int32 Amount, EDamagePopUpStyle Style)
{
	if (!WorldContext || Amount <= 0 || !UDamagePopUpSettings::Get()->bEnableDamageNumbers)
	{
		return nullptr;
	}

	UWorld* World = WorldContext->GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return nullptr;
	}

	UDamagePopUpSubsystem* Subsystem = World->GetSubsystem<UDamagePopUpSubsystem>();
	return Subsystem ? Subsystem->SpawnInternal(WorldLocation, Amount, Style) : nullptr;
}

UDamagePopUpWidget* UDamagePopUpSubsystem::SpawnGoldPopUp(const UObject* WorldContext, const FVector& WorldLocation, int32 GoldAmount)
{
	if (!WorldContext || GoldAmount <= 0)
	{
		return nullptr;
	}

	UWorld* World = WorldContext->GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return nullptr;
	}

	UDamagePopUpSubsystem* Subsystem = World->GetSubsystem<UDamagePopUpSubsystem>();
	return Subsystem ? Subsystem->SpawnInternal(WorldLocation, GoldAmount, EDamagePopUpStyle::GoldPickup) : nullptr;
}

UDamagePopUpWidget* UDamagePopUpSubsystem::SpawnInternal(const FVector& WorldLocation, int32 Amount, EDamagePopUpStyle Style)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	if (!PC || !PC->IsLocalController())
	{
		return nullptr;
	}

	UDamagePopUpWidget* Widget = CreateWidget<UDamagePopUpWidget>(PC, UDamagePopUpWidget::StaticClass());
	if (!Widget)
	{
		return nullptr;
	}

	Widget->InitPopUp(WorldLocation, Amount, Style, GetOrLoadFont(), GetOrCreateCritGlowTexture());
	Widget->AddToViewport(GetZOrderForStyle(Style));
	return Widget;
}

UFont* UDamagePopUpSubsystem::GetOrLoadFont()
{
	if (!bAttemptedFontLoad)
	{
		bAttemptedFontLoad = true;
		const UDamagePopUpSettings* Settings = UDamagePopUpSettings::Get();
		if (Settings && !Settings->DamageFont.IsNull())
		{
			CachedFont = Settings->DamageFont.LoadSynchronous();
		}
	}
	return CachedFont;
}

UTexture2D* UDamagePopUpSubsystem::GetOrCreateCritGlowTexture()
{
	if (CritGlowTexture)
	{
		return CritGlowTexture;
	}

	// 生成一张 128x32 柔和菱形横向斩击微光贴图（无需外部贴图文件，边缘细腻过渡）
	constexpr int32 Width = 128;
	constexpr int32 Height = 32;
	UTexture2D* Tex = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
	if (!Tex)
	{
		return nullptr;
	}

	Tex->SRGB = true;
	Tex->AddressX = TA_Clamp;
	Tex->AddressY = TA_Clamp;

	FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
	uint8* Data = static_cast<uint8*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	if (Data)
	{
		for (int32 y = 0; y < Height; ++y)
		{
			const float NY = (static_cast<float>(y) + 0.5f) / static_cast<float>(Height) * 2.0f - 1.0f; // [-1, 1]
			for (int32 x = 0; x < Width; ++x)
			{
				const float NX = (static_cast<float>(x) + 0.5f) / static_cast<float>(Width) * 2.0f - 1.0f; // [-1, 1]

				// 横向斩击光带 + 中心柔和菱形星芒
				const float SlashBand = FMath::Exp(-NY * NY * 18.0f) * FMath::Pow(FMath::Max(0.0f, 1.0f - FMath::Abs(NX)), 1.7f);
				const float CoreDist = FMath::Sqrt(NX * NX * 2.2f + NY * NY * 2.4f);
				const float CoreGlow = FMath::Pow(FMath::Max(0.0f, 1.0f - CoreDist), 2.4f);

				const float AlphaF = FMath::Clamp(SlashBand * 0.65f + CoreGlow * 0.60f, 0.0f, 1.0f);
				// 中心偏暖白金，外沿偏深琥珀金
				const float Heat = FMath::Clamp(CoreGlow * 1.2f, 0.0f, 1.0f);
				const uint8 R = static_cast<uint8>(FMath::Clamp(FMath::Lerp(215.0f, 255.0f, Heat), 0.0f, 255.0f));
				const uint8 G = static_cast<uint8>(FMath::Clamp(FMath::Lerp(135.0f, 236.0f, Heat), 0.0f, 255.0f));
				const uint8 B = static_cast<uint8>(FMath::Clamp(FMath::Lerp(35.0f, 165.0f, Heat), 0.0f, 255.0f));
				const uint8 A = static_cast<uint8>(AlphaF * 255.0f);

				const int32 Idx = (y * Width + x) * 4;
				Data[Idx + 0] = B;
				Data[Idx + 1] = G;
				Data[Idx + 2] = R;
				Data[Idx + 3] = A;
			}
		}
		Mip.BulkData.Unlock();
		Tex->UpdateResource();
	}

	CritGlowTexture = Tex;
	return CritGlowTexture;
}

bool UDamagePopUpSubsystem::ImportMedievalDamageFontAssets()
{
#if WITH_EDITOR
	auto SaveAssetPackage = [](UPackage* Pkg, UObject* Asset) -> bool
	{
		if (!Pkg || !Asset) return false;
		Pkg->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(Asset);
		const FString PackageFilename = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(Pkg, Asset, *PackageFilename, SaveArgs);
	};

	auto CreateOrUpdateFontFace = [&](const FString& PackageName, const FString& AssetName, const FString& TtfFullPath) -> UFontFace*
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *TtfFullPath) || Bytes.Num() == 0)
		{
			UE_LOG(LogTemp, Error, TEXT("Failed to read TTF file: %s"), *TtfFullPath);
			return nullptr;
		}

		UPackage* Pkg = CreatePackage(*PackageName);
		UFontFace* Face = FindObject<UFontFace>(Pkg, *AssetName);
		if (!Face)
		{
			Face = NewObject<UFontFace>(Pkg, *AssetName, RF_Public | RF_Standalone);
		}
		Face->Modify();
		Face->SourceFilename = TtfFullPath;
		Face->Hinting = EFontHinting::Default;
		Face->LoadingPolicy = EFontLoadingPolicy::Inline;
		Face->FontFaceData = FFontFaceData::MakeFontFaceData(MoveTemp(Bytes));

		return SaveAssetPackage(Pkg, Face) ? Face : nullptr;
	};

	const FString FontsDir = FPaths::Combine(FPaths::ProjectDir(), TEXT("SourceArt/Fonts"));
	UFontFace* BoldFace = CreateOrUpdateFontFace(
		TEXT("/Game/UI/Fonts/FF_Cinzel_Bold"),
		TEXT("FF_Cinzel_Bold"),
		FPaths::Combine(FontsDir, TEXT("Cinzel-Bold.ttf")));
	UFontFace* BlackFace = CreateOrUpdateFontFace(
		TEXT("/Game/UI/Fonts/FF_Cinzel_Black"),
		TEXT("FF_Cinzel_Black"),
		FPaths::Combine(FontsDir, TEXT("Cinzel-Black.ttf")));
	if (!BoldFace || !BlackFace)
	{
		return false;
	}

	UPackage* FontPkg = CreatePackage(TEXT("/Game/UI/Fonts/F_MedievalDamage"));
	UFont* FontAsset = FindObject<UFont>(FontPkg, TEXT("F_MedievalDamage"));
	if (!FontAsset)
	{
		FontAsset = NewObject<UFont>(FontPkg, TEXT("F_MedievalDamage"), RF_Public | RF_Standalone);
	}
	FontAsset->Modify();
	FontAsset->FontCacheType = EFontCacheType::Runtime;
	FCompositeFont& CompFont = FontAsset->GetMutableInternalCompositeFont();
	CompFont.DefaultTypeface.Fonts.Reset();
	auto AddFaceEntry = [&](FName EntryName, UFontFace* FaceObj)
	{
		FTypefaceEntry& Entry = CompFont.DefaultTypeface.Fonts.AddDefaulted_GetRef();
		Entry.Name = EntryName;
		Entry.Font = FFontData(FaceObj);
	};
	AddFaceEntry(FName(TEXT("Bold")), BoldFace);
	AddFaceEntry(FName(TEXT("Black")), BlackFace);
	AddFaceEntry(FName(TEXT("Regular")), BoldFace);

	return SaveAssetPackage(FontPkg, FontAsset);
#else
	return false;
#endif
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDamagePopUpStyleAndOrderTest, "BasicTPS.Presentation.DamagePopUp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDamagePopUpStyleAndOrderTest::RunTest(const FString& Parameters)
{
	// 构造轻量受击对象区分阵营
	ACombatCharacter* Monster = NewObject<ACombatCharacter>(GetTransientPackage());
	AHeroCharacter* Hero = NewObject<AHeroCharacter>(GetTransientPackage());

	// 1. 普通物理命中 -> 暖象牙白 PhysicalNormal
	{
		FCombatResult R;
		R.FinalDamage = 42;
		R.Calc.PhysicalDamage = 42.0f;
		TestEqual(TEXT("Normal physical hit"), UDamagePopUpSubsystem::ResolveStyle(Monster, R), EDamagePopUpStyle::PhysicalNormal);
	}

	// 2. 暴击优先级最高 -> 古熔金 Critical
	{
		FCombatResult R;
		R.FinalDamage = 128;
		R.bIsCritical = true;
		R.Calc.PhysicalDamage = 128.0f;
		TestEqual(TEXT("Critical hit"), UDamagePopUpSubsystem::ResolveStyle(Monster, R), EDamagePopUpStyle::Critical);
	}

	// 3. 火焰灼烧 DoT -> BurnDoT
	{
		FCombatResult R;
		R.FinalDamage = 25;
		R.Calc.bIsExtraDamage = true;
		R.Calc.ExtraDamageElement = DamageElementEnum::Fire;
		TestEqual(TEXT("Burn DoT"), UDamagePopUpSubsystem::ResolveStyle(Monster, R), EDamagePopUpStyle::BurnDoT);
	}

	// 4. 闪电连锁 -> LightningChain
	{
		FCombatResult R;
		R.FinalDamage = 31;
		R.Calc.bIsExtraDamage = true;
		R.Calc.ExtraDamageElement = DamageElementEnum::Lightning;
		TestEqual(TEXT("Lightning chain"), UDamagePopUpSubsystem::ResolveStyle(Monster, R), EDamagePopUpStyle::LightningChain);
	}

	// 5. 冰霜主导直伤 -> Ice
	{
		FCombatResult R;
		R.FinalDamage = 60;
		R.Calc.PhysicalDamage = 10.0f;
		R.Calc.ElementDamage[DamageElementEnum::Ice] = 50.0f;
		TestEqual(TEXT("Ice dominant hit"), UDamagePopUpSubsystem::ResolveStyle(Monster, R), EDamagePopUpStyle::Ice);
	}

	// 6. 玩家受击与格挡 -> PlayerHurt / Blocked
	{
		FCombatResult R;
		R.FinalDamage = 35;
		TestEqual(TEXT("Hero hurt"), UDamagePopUpSubsystem::ResolveStyle(Hero, R), EDamagePopUpStyle::PlayerHurt);
		R.bIsBlock = true;
		TestEqual(TEXT("Hero blocked"), UDamagePopUpSubsystem::ResolveStyle(Hero, R), EDamagePopUpStyle::Blocked);
	}

	// 7. 渲染层级：暴击 > 玩家受击 > 普通物理 > 灼烧 DoT
	TestTrue(TEXT("Crit ZOrder > PlayerHurt ZOrder"),
		UDamagePopUpSubsystem::GetZOrderForStyle(EDamagePopUpStyle::Critical) >
		UDamagePopUpSubsystem::GetZOrderForStyle(EDamagePopUpStyle::PlayerHurt));
	TestTrue(TEXT("PlayerHurt ZOrder > Normal ZOrder"),
		UDamagePopUpSubsystem::GetZOrderForStyle(EDamagePopUpStyle::PlayerHurt) >
		UDamagePopUpSubsystem::GetZOrderForStyle(EDamagePopUpStyle::PhysicalNormal));
	TestTrue(TEXT("Normal ZOrder > BurnDoT ZOrder"),
		UDamagePopUpSubsystem::GetZOrderForStyle(EDamagePopUpStyle::PhysicalNormal) >
		UDamagePopUpSubsystem::GetZOrderForStyle(EDamagePopUpStyle::BurnDoT));

	// 8. 字体资产存在并能成功加载
	UFont* LoadedFont = UDamagePopUpSettings::Get()->DamageFont.LoadSynchronous();
	TestNotNull(TEXT("Medieval serif font F_MedievalDamage loaded"), LoadedFont);

	return true;
}
#endif
