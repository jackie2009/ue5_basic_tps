#pragma once

#include "Components/TextBlock.h"
#include "CoreGlobals.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"

// 与 UE 的 stat fps 读取同一份平滑帧率。
extern ENGINE_API float GAverageFPS;

namespace SessionStats
{
	inline void Refresh(UTextBlock* TimeText, UTextBlock* FpsText, double& NextRefresh)
	{
		if (!TimeText || !FpsText) return;
		const double Now = FPlatformTime::Seconds();
		if (Now < NextRefresh) return;
		NextRefresh = Now + 0.25;

		// 世界时间会在换图时清零。独立运行按进程启动算，PIE 按本次 Play 算。
		double StartedAt = GStartTime;
#if WITH_EDITOR
		const UWorld* World = TimeText->GetWorld();
		if (const UGameInstance* Instance = World ? World->GetGameInstance() : nullptr)
		{
			if (Instance->PIEStartTime > 0.0) StartedAt = Instance->PIEStartTime;
		}
#endif
		const int32 Seconds = static_cast<int32>(FMath::Max(0.0, Now - StartedAt));
		TimeText->SetText(FText::FromString(FString::Printf(TEXT("%02d:%02d:%02d"),
			Seconds / 3600, Seconds / 60 % 60, Seconds % 60)));
		FpsText->SetText(FText::FromString(FString::Printf(TEXT("%d FPS"), FMath::RoundToInt(GAverageFPS))));
	}
}
