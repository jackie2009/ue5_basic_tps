#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CampfireRestActor.generated.h"

class USceneComponent;
class UWidgetComponent;
class ULootLabelWidget;

/**
 * 营地篝火交互点（魂系 / 雾锁王国风格）：
 * 靠近后显示头顶 "[F] 休整（回血并刷新怪物）" 提示，按 F 触发休整：
 * 回复英雄满血满体力，保存进度，并刷新本关野外所有怪物与首领。
 */
UCLASS(Blueprintable)
class BASIC_TPS_API ACampfireRestActor : public AActor
{
	GENERATED_BODY()

public:
	ACampfireRestActor();

	/** 头顶名称 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire")
	FText DisplayName;

	/** 靠近后显示的交互动作提示 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire")
	FText InteractPrompt;

	/** 交互有效半径（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire", meta = (ClampMin = "80.0"))
	float InteractRadius = 260.0f;

	/** 头顶提示颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Campfire")
	FLinearColor LabelColor = FLinearColor(1.0f, 0.78f, 0.42f, 1.0f);

	/** 查找离玩家最近且在交互半径内的营地篝火 */
	static ACampfireRestActor* FindNearestInRange(const UWorld* World);

	/** F 键交互：若玩家在篝火附近且未打开鼠标界面，则执行休整并返回 true */
	static bool TryInteract(UWorld* World);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void RefreshLabel(bool bInRange);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Campfire")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Campfire")
	TObjectPtr<UWidgetComponent> LabelWidget;

	UPROPERTY(Transient)
	TObjectPtr<ULootLabelWidget> Label;

	int8 LastInRange = -1;
};
