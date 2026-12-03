#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "SplineLayoutTypes.h"
#include "SplineLayoutActor.generated.h"

class USplineLayoutSplineComponent;
class USplineLayoutTemplate;
class AStaticMeshActor;

/**
 * 把一条直线模板映射到样条线上。
 * 生成结果是挂在本 Actor 上的实例组件（ISM，镜像缩放则退回 SMC），随关卡保存。
 * 游戏运行时只使用已经保存的组件，不重新采样、不贴地。
 */
UCLASS(Blueprintable, BlueprintType, meta = (DisplayName = "Spline Layout Actor"))
class BASIC_TPS_API ASplineLayoutActor : public AActor
{
	GENERATED_BODY()

public:
	ASplineLayoutActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spline Layout")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spline Layout")
	TObjectPtr<USplineLayoutSplineComponent> Spline;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spline Layout|Template")
	TObjectPtr<USplineLayoutTemplate> LayoutTemplate;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spline Layout|Mapping")
	ESplineLayoutLengthMode LengthMode = ESplineLayoutLengthMode::Repeat;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spline Layout|Mapping")
	bool bFollowRotation = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spline Layout|Mapping")
	ESplineLayoutOrientationMode OrientationMode = ESplineLayoutOrientationMode::YawOnly;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spline Layout|Preview")
	bool bAutoRebuild = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spline Layout|Preview", meta = (ClampMin = "1", ClampMax = "100000"))
	int32 MaxGeneratedInstances = 20000;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spline Layout|Ground")
	bool bSnapToGround = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spline Layout|Ground", meta = (ClampMin = "0.0", Units = "cm", EditCondition = "bSnapToGround"))
	float TraceUpCm = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spline Layout|Ground", meta = (ClampMin = "0.0", Units = "cm", EditCondition = "bSnapToGround"))
	float TraceDownCm = 2000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spline Layout|Ground", meta = (EditCondition = "bSnapToGround"))
	TEnumAsByte<ECollisionChannel> GroundTraceChannel = ECC_WorldStatic;

	/** 贴地时额外忽略的 Actor，通常填模板来源。本 Actor 自己的组件始终忽略。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spline Layout|Ground", meta = (EditCondition = "bSnapToGround"))
	TObjectPtr<AActor> GroundIgnoreActor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spline Layout|Stats", meta = (Units = "cm"))
	float StatsTemplateLengthCm = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spline Layout|Stats", meta = (Units = "cm"))
	float StatsSplineLengthCm = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spline Layout|Stats")
	int32 StatsFullCycleCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spline Layout|Stats", meta = (Units = "cm"))
	float StatsRemainderCm = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spline Layout|Stats")
	int32 StatsGeneratedCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spline Layout|Stats")
	int32 StatsGroupCount = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spline Layout|Stats", meta = (MultiLine = "true"))
	FString StatusReport;

	/** 显式重建。失败时保留上一份已生成的组件。 */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Spline Layout|Actions")
	bool RebuildLayout();

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Spline Layout|Actions")
	void ClearGenerated();

	UFUNCTION(BlueprintCallable, Category = "Spline Layout")
	int32 GetGeneratedInstanceCount() const;

	UFUNCTION(BlueprintCallable, Category = "Spline Layout")
	int32 GetGeneratedComponentCount() const;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

#if WITH_EDITORONLY_DATA
	/** 手工摆好的直线关卡。模板长度由关卡里的起点和结束点决定。 */
	UPROPERTY(EditAnywhere, Category = "Spline Layout|Capture")
	TSoftObjectPtr<UWorld> CaptureSourceLevel;

	UPROPERTY(EditAnywhere, Category = "Spline Layout|Capture")
	FString CaptureAssetFolder = TEXT("/Game/SplineLayout");

	UPROPERTY(EditAnywhere, Category = "Spline Layout|Capture")
	FString CaptureAssetName = TEXT("DA_SplineLayout");
#endif

#if WITH_EDITOR
	UFUNCTION(CallInEditor, Category = "Spline Layout|Capture")
	void CaptureFromLevel();

	UFUNCTION(CallInEditor, Category = "Spline Layout|Actions")
	void BakeToStaticMeshActors();

	UFUNCTION(CallInEditor, Category = "Spline Layout|Actions")
	void CreateExampleContent();

	void NotifySplineEdited(bool bInteractive);
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual void PostEditMove(bool bFinished) override;
	virtual void PostEditUndo() override;
#endif

	/** Clear 或 Bake 之后为 true。自动更新不会把它重新打开。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spline Layout|Preview")
	bool bPreviewSuppressed = false;

protected:
	/** 上次成功构建的局部变换。组件丢失时 OnConstruction 用它补回，运行时不会重算。 */
	UPROPERTY()
	TArray<FSplineLayoutGeneratedGroup> GeneratedGroups;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TArray<TObjectPtr<AStaticMeshActor>> BakedActors;
#endif

private:
	bool bIsRebuilding = false;

	void DestroyGeneratedComponents();
	void SpawnGeneratedComponents();
	int32 CountGeneratedComponents() const;
	bool ComputeGroups(TArray<FSplineLayoutGeneratedGroup>& OutGroups, FString& OutReport, bool& bOutHardFailure);
	void ApplySuccessfulBuild(TArray<FSplineLayoutGeneratedGroup>&& Groups, const FString& Report);
	bool CanAutoRebuild() const;

#if WITH_EDITOR
	void RequestAutoRebuild(bool bInteractive);
	void CancelScheduledRebuild();
	bool TickScheduledRebuild(float DeltaSeconds);
	bool ConfirmDialog(const FString& Message, bool bDefaultYes) const;
	void ShowMessage(const FString& Message) const;
	bool HasLiveBakedActors() const;

	FTSTicker::FDelegateHandle ScheduledRebuildHandle;
	bool bInteractiveRebuildPending = false;
	bool bApplyingUndo = false;
	double NextRebuildSeconds = 0.0;
#endif
};
