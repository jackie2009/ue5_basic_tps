#include "DemoMenuWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Scalability.h"
#include "SessionStats.h"
#include "basic_tps/Core/SkillSystem/SkillSystemSettings.h"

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
	UpdateQuality(0);
}



void UDemoMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (ReturnToCampButton)
	{
		const USkillSystemSettings* Settings = GetDefault<USkillSystemSettings>();
		const bool bInCamp = Settings && !Settings->CampLevel.IsNull()
			&& UGameplayStatics::GetCurrentLevelName(this, true) == Settings->CampLevel.GetAssetName();
		ReturnToCampButton->SetIsEnabled(!bInCamp);
	}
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
