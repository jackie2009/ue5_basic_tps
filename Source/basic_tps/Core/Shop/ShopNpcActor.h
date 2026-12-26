#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "basic_tps/Core/Shop/ShopSubsystem.h"
#include "ShopNpcActor.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UWidgetComponent;
class ULootLabelWidget;

/**
 * 营地商人。默认直接交易，启用交谈菜单时由关卡蓝图处理交互并选择何时开店。
 */
UCLASS(Blueprintable)
class BASIC_TPS_API AShopNpcActor : public AActor
{
	GENERATED_BODY()

public:
	AShopNpcActor();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	EShopType ShopType = EShopType::Blacksmith;

	/** 让交互键继续传给玩家蓝图。拾取物品和关闭已打开的商店仍优先处理。 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Shop")
	bool bUseTalkMenu = false;

	/** 从交谈菜单打开本商人的商店。玩家走远或已换到另一位商人时不打开。 */
	UFUNCTION(BlueprintCallable, Category = "Shop")
	void OpenTrade();

	/** 头顶名字（空 = 按商人种类） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	FLinearColor LabelColor = FLinearColor(1.0f, 0.85f, 0.55f);

	FText GetShownName() const;

	/** 离玩家最近、在交互距离内的商人（没有返回 nullptr） */
	static AShopNpcActor* FindNearestInRange(const UWorld* World);

	/** F 键：附近有商人就打开交易（交易界面开着就关掉）。返回是否处理了 */
	static bool TryInteract(UWorld* World);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void RefreshLabel(bool bInRange);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	TObjectPtr<USceneComponent> Root;

	/** 占位形象（默认 Cube） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	TObjectPtr<UWidgetComponent> LabelWidget;

	UPROPERTY(Transient)
	TObjectPtr<ULootLabelWidget> Label;

	int8 LastInRange = -1;
};
