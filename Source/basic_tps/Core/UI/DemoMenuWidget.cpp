#include "DemoMenuWidget.h"

#include "Components/Button.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Scalability.h"
#include "SessionStats.h"
#include "basic_tps/Core/TableData/TableDataManagerSubsystem.h"

namespace DemoUserSettingsConfig
{
	static constexpr const TCHAR* Section = TEXT("DemoUserSettings");
	static constexpr const TCHAR* SensitivityKey = TEXT("MouseSensitivity");
	static constexpr float MinSensitivity = 0.3f;
	static constexpr float MaxSensitivity = 4.0f;
	static constexpr float DefaultSensitivity = 1.0f;

	float SnapSensitivity(float Value)
	{
		return FMath::Clamp(FMath::RoundToFloat(Value * 10.0f) * 0.1f, MinSensitivity, MaxSensitivity);
	}

	FIntPoint ChooseWindowedResolution(const FIntPoint& CurrentRes, const FIntPoint& DesktopRes)
	{
		if (DesktopRes.X <= 0 || DesktopRes.Y <= 0)
		{
			return CurrentRes.X > 0 && CurrentRes.Y > 0 ? CurrentRes : FIntPoint(1280, 720);
		}
		if (CurrentRes.X > 0 && CurrentRes.Y > 0 && CurrentRes.X < DesktopRes.X && CurrentRes.Y < DesktopRes.Y)
		{
			return CurrentRes;
		}
		static const FIntPoint Candidates[] = {
			FIntPoint(2560, 1440),
			FIntPoint(1920, 1080),
			FIntPoint(1600, 900),
			FIntPoint(1280, 720),
		};
		for (const FIntPoint& Candidate : Candidates)
		{
			if (Candidate.X < DesktopRes.X && Candidate.Y < DesktopRes.Y)
			{
				return Candidate;
			}
		}
		const int32 ScaledX = FMath::Max(640, (static_cast<int32>(DesktopRes.X * 0.8f) / 2) * 2);
		const int32 ScaledY = FMath::Max(360, (static_cast<int32>(DesktopRes.Y * 0.8f) / 2) * 2);
		return FIntPoint(ScaledX, ScaledY);
	}
}

float UDemoMenuWidget::GetMouseSensitivity()
{
	float SavedValue = DemoUserSettingsConfig::DefaultSensitivity;
	if (GConfig)
	{
		GConfig->GetFloat(DemoUserSettingsConfig::Section, DemoUserSettingsConfig::SensitivityKey, SavedValue, GGameUserSettingsIni);
	}
	return DemoUserSettingsConfig::SnapSensitivity(SavedValue);
}

float UDemoMenuWidget::SliderToSensitivity(float SliderValue)
{
	const float Clamped = FMath::Clamp(SliderValue, 0.0f, 1.0f);
	const double Multiplier = FMath::Pow(4.0, static_cast<double>(Clamped) * 2.0 - 1.0);
	return DemoUserSettingsConfig::SnapSensitivity(static_cast<float>(Multiplier));
}

float UDemoMenuWidget::SensitivityToSlider(float Multiplier)
{
	const float Clamped = FMath::Clamp(Multiplier, 0.25f, DemoUserSettingsConfig::MaxSensitivity);
	const double SliderPos = 0.5 + 0.25 * FMath::Log2(static_cast<double>(Clamped));
	return FMath::Clamp(static_cast<float>(SliderPos), 0.0f, 1.0f);
}

void UDemoMenuWidget::ApplyMouseSensitivity(APlayerController* PC)
{
	if (!PC)
	{
		return;
	}

	const float Multiplier = GetMouseSensitivity();

	// UE5 Enhanced Input 直接读取 KeyState->RawValue，不经过 UPlayerInput::AxisProperties；
	// 项目 DefaultInput.ini 已启用 bEnableLegacyInputScales=True，
	// 直接缩放 PlayerController 的 Yaw/Pitch 输入倍率才能稳定作用于 AddControllerYaw/PitchInput。
	if (GetDefault<UInputSettings>()->bEnableLegacyInputScales)
	{
		const APlayerController* DefaultPC = PC->GetClass()->GetDefaultObject<APlayerController>();
		PRAGMA_DISABLE_DEPRECATION_WARNINGS
		const float BaseYaw = DefaultPC ? DefaultPC->InputYawScale_DEPRECATED : 1.0f;
		const float BasePitch = DefaultPC ? DefaultPC->InputPitchScale_DEPRECATED : 1.0f;
		PC->InputYawScale_DEPRECATED = BaseYaw * Multiplier;
		PC->InputPitchScale_DEPRECATED = BasePitch * Multiplier;
		PRAGMA_ENABLE_DEPRECATION_WARNINGS
	}
}

void UDemoMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	SessionStats::Refresh(SessionTimeText, SessionFpsText, NextStatsRefresh);
}

void UDemoMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	ContinueButton->OnClicked.AddDynamic(this, &UDemoMenuWidget::HandleContinue);
	if (ReturnToCampButton)
	{
		ReturnToCampButton->OnClicked.AddDynamic(this, &UDemoMenuWidget::HandleReturnToCamp);
	}
	QuitButton->OnClicked.AddDynamic(this, &UDemoMenuWidget::HandleQuit);
	PreviousQualityButton->OnClicked.AddDynamic(this, &UDemoMenuWidget::PreviousQuality);
	NextQualityButton->OnClicked.AddDynamic(this, &UDemoMenuWidget::NextQuality);
	if (PreviousDisplayModeButton)
	{
		PreviousDisplayModeButton->OnClicked.AddDynamic(this, &UDemoMenuWidget::PreviousDisplayMode);
	}
	if (NextDisplayModeButton)
	{
		NextDisplayModeButton->OnClicked.AddDynamic(this, &UDemoMenuWidget::NextDisplayMode);
	}
	if (MouseSensitivitySlider)
	{
		MouseSensitivitySlider->SetMinValue(0.0f);
		MouseSensitivitySlider->SetMaxValue(1.0f);
		MouseSensitivitySlider->SetStepSize(0.01f);
		MouseSensitivitySlider->OnValueChanged.AddDynamic(this, &UDemoMenuWidget::HandleMouseSensitivityChanged);
		MouseSensitivitySlider->OnMouseCaptureEnd.AddDynamic(this, &UDemoMenuWidget::HandleMouseSensitivityCaptureEnd);
	}
	UpdateQuality(0);
	UpdateDisplayMode(0);
	RefreshMouseSensitivityUI();
}

void UDemoMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (ReturnToCampButton)
	{
		const UTableDataManagerSubsystem* Tables = UTableDataManagerSubsystem::GetFromWorld(this);
		const bool bInCamp = Tables && Tables->IsCampWorld(this);
		ReturnToCampButton->SetIsEnabled(!bInCamp);
	}
	UpdateQuality(0);
	UpdateDisplayMode(0);
	RefreshMouseSensitivityUI();
}

void UDemoMenuWidget::NativeDestruct()
{
	FlushMouseSensitivityConfig();
	Super::NativeDestruct();
}

void UDemoMenuWidget::HandleContinue()
{
	OnContinue.ExecuteIfBound();
}

void UDemoMenuWidget::HandleReturnToCamp()
{
	OnReturnToCamp.ExecuteIfBound();
}

void UDemoMenuWidget::HandleQuit()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UDemoMenuWidget::PreviousQuality()
{
	UpdateQuality(-1);
}

void UDemoMenuWidget::NextQuality()
{
	UpdateQuality(1);
}

void UDemoMenuWidget::PreviousDisplayMode()
{
	UpdateDisplayMode(-1);
}

void UDemoMenuWidget::NextDisplayMode()
{
	UpdateDisplayMode(1);
}

void UDemoMenuWidget::HandleMouseSensitivityChanged(float NewValue)
{
	const float Multiplier = SliderToSensitivity(NewValue);
	if (GConfig)
	{
		GConfig->SetFloat(DemoUserSettingsConfig::Section, DemoUserSettingsConfig::SensitivityKey, Multiplier, GGameUserSettingsIni);
		bMouseSensitivityDirty = true;
	}
	if (MouseSensitivityLabel)
	{
		MouseSensitivityLabel->SetText(FText::FromString(FString::Printf(TEXT("%.1fx"), Multiplier)));
	}
	ApplyMouseSensitivity(GetOwningPlayer());
}

void UDemoMenuWidget::HandleMouseSensitivityCaptureEnd()
{
	FlushMouseSensitivityConfig();
}

void UDemoMenuWidget::RefreshMouseSensitivityUI()
{
	const float Multiplier = GetMouseSensitivity();
	if (MouseSensitivitySlider)
	{
		MouseSensitivitySlider->SetValue(SensitivityToSlider(Multiplier));
	}
	if (MouseSensitivityLabel)
	{
		MouseSensitivityLabel->SetText(FText::FromString(FString::Printf(TEXT("%.1fx"), Multiplier)));
	}
}

void UDemoMenuWidget::FlushMouseSensitivityConfig()
{
	if (bMouseSensitivityDirty && GConfig)
	{
		GConfig->Flush(false, GGameUserSettingsIni);
		bMouseSensitivityDirty = false;
	}
}

void UDemoMenuWidget::UpdateQuality(int32 Step)
{
	UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
	if (!Settings) return;

	static const TCHAR* const Labels[] = { TEXT("低"), TEXT("中"), TEXT("高"), TEXT("史诗"), TEXT("电影") };
	constexpr int32 Count = static_cast<int32>(UE_ARRAY_COUNT(Labels));
	int32 Level = Settings->GetOverallScalabilityLevel();
	// UE 首次运行时用 0 表示沿用项目默认渲染比例，导致统一预设也可能返回 -1。
	const Scalability::FQualityLevels& Current = Settings->ScalabilityQuality;
	if (Level == INDEX_NONE && Current.ResolutionQuality == 0.0f)
	{
		Scalability::FQualityLevels Preset(false);
		Preset.SetFromSingleQualityLevel(Current.ViewDistanceQuality);
		Preset.ResolutionQuality = Current.ResolutionQuality;
		if (Current == Preset) Level = Current.ViewDistanceQuality;
	}
	// 非统一档位返回 -1。打开菜单只展示，玩家主动切换才覆盖自定义设置。
	if (Step != 0)
	{
		if (Level == INDEX_NONE) Level = Current.ViewDistanceQuality;
		Level = (Level + Step + Count) % Count;
		Settings->SetOverallScalabilityLevel(Level);
		Settings->ApplyNonResolutionSettings();
		Settings->SaveSettings();
	}
	QualityLabel->SetText(FText::FromString(Level >= 0 && Level < Count ? Labels[Level] : TEXT("自定义")));
}

void UDemoMenuWidget::UpdateDisplayMode(int32 Step)
{
	if (!DisplayModeLabel)
	{
		return;
	}
	UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
	if (!Settings)
	{
		return;
	}

	static const EWindowMode::Type Modes[] = {
		EWindowMode::Fullscreen,
		EWindowMode::WindowedFullscreen,
		EWindowMode::Windowed
	};
	static const TCHAR* const Labels[] = { TEXT("全屏"), TEXT("无边框"), TEXT("窗口") };
	constexpr int32 Count = static_cast<int32>(UE_ARRAY_COUNT(Modes));

	const EWindowMode::Type CurrentMode = Settings->GetFullscreenMode();
	int32 ModeIndex = 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (Modes[Index] == CurrentMode)
		{
			ModeIndex = Index;
			break;
		}
	}

	if (Step != 0)
	{
		ModeIndex = (ModeIndex + Step + Count) % Count;
		const EWindowMode::Type NewMode = Modes[ModeIndex];
		const FIntPoint DesktopRes = Settings->GetDesktopResolution();
		const FIntPoint CurrentRes = Settings->GetScreenResolution();
		FIntPoint TargetRes = CurrentRes;

		if (NewMode == EWindowMode::Windowed)
		{
			TargetRes = DemoUserSettingsConfig::ChooseWindowedResolution(CurrentRes, DesktopRes);
		}
		else if (DesktopRes.X > 0 && DesktopRes.Y > 0)
		{
			TargetRes = DesktopRes;
		}

		Settings->SetFullscreenMode(NewMode);
		if (TargetRes.X > 0 && TargetRes.Y > 0)
		{
			Settings->SetScreenResolution(TargetRes);
		}
		// 编辑器内非独立窗口 PIE 调用 ApplyResolutionSettings 会篡改编辑器主窗口并导致大面积黑屏；
		// 仅在独立游戏（Standalone Game）或打包版本中立即应用窗口模式，PIE 下只保存配置。
		const UWorld* CurrentWorld = GetWorld();
		const bool bCanApplyWindowMode = !GIsEditor || (CurrentWorld && CurrentWorld->WorldType == EWorldType::Game);
		if (bCanApplyWindowMode)
		{
			Settings->ApplyResolutionSettings(false);
		}
		Settings->SaveSettings();
	}

	DisplayModeLabel->SetText(FText::FromString(Labels[ModeIndex]));
}
