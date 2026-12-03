#pragma once

#include "CoreMinimal.h"
#include "SplineLayoutTypes.h"

class AActor;
class USplineLayoutTemplate;
class UWorld;

struct FSplineLayoutCaptureResult
{
	bool bSuccess = false;
	TArray<FSplineLayoutElement> Elements;
	int32 SkippedNoMesh = 0;
	int32 SkippedHidden = 0;
	int32 SkippedEditorOnly = 0;
	int32 SkippedEmpty = 0;
	int32 SkippedOutOfRange = 0;
	int32 UnsupportedCount = 0;
	/** 起点到结束点沿起点前方的距离，单位厘米。不是手填的间隔。 */
	float TemplateLengthCm = 0.f;
	TArray<FString> Errors;
	TArray<FString> Notes;

	FString Summary() const;
};

namespace SplineLayoutCapture
{
	/** 从已经构造好的 Actor 读取 SMC / ISM / HISM。不修改源 Actor。起点到结束点之外的物体直接跳过，不夹到端点。 */
	FSplineLayoutCaptureResult CaptureActor(const AActor* Source, const FTransform& Origin, float TemplateLengthCm);
	FSplineLayoutCaptureResult CaptureActors(const TArray<const AActor*>& Sources, const FTransform& Origin, float TemplateLengthCm);

	/**
	 * 读取这些 Actor 里实际摆着的静态网格。
	 * 起点标签 SplineLayoutOrigin，结束点标签 SplineLayoutEnd。
	 * 模板长度是两点沿起点前方的距离。
	 */
	FSplineLayoutCaptureResult CapturePlacedActors(const TArray<const AActor*>& Candidates);
	FSplineLayoutCaptureResult CaptureLevel(const UWorld* SourceWorld);

#if WITH_EDITOR
	/** Existing 不为空时更新它；否则在 Folder 下创建新资产并保存。失败返回空，不改已有资产。 */
	USplineLayoutTemplate* CreateOrUpdateTemplate(
		USplineLayoutTemplate* Existing,
		const FString& Folder,
		const FString& AssetName,
		float TemplateLengthCm,
		const FSplineLayoutCaptureResult& Captured,
		const FString& SourceDescription,
		FString& OutError);

	bool CreateExampleContent(FString& OutReport);
#endif
}
