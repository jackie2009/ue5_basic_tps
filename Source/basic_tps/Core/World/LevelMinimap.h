#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LevelMinimap.generated.h"

class UBoxComponent;
class UTexture2D;

/** 每关放置一个。调整覆盖盒后 Bake，地图上方为本地 +X，右侧为 +Y。 */
UCLASS()
class BASIC_TPS_API ALevelMinimap : public AActor
{
	GENERATED_BODY()

public:
	ALevelMinimap();

	/** 盒子覆盖要绘制的可走区域，Z 方向限定楼层。 */
	UPROPERTY(VisibleAnywhere, Category = "Minimap")
	TObjectPtr<UBoxComponent> Coverage;

	/** HUD 单边显示的世界长度。调整缩放无需重新烘焙。 */
	UPROPERTY(EditAnywhere, Category = "Minimap", meta = (ClampMin = "100", Units = "cm"))
	float ViewWidth = 6500.f;

	/** Bake 自动填写。也可指定同范围的自绘底图，纹理 X/Y 寻址均设为 Clamp。 */
	UPROPERTY(EditInstanceOnly, Category = "Minimap")
	TObjectPtr<UTexture2D> MapTexture;

#if WITH_EDITORONLY_DATA
	UPROPERTY(EditAnywhere, Category = "Minimap", meta = (ClampMin = "128", ClampMax = "2048"))
	int32 Resolution = 512;
#endif

#if WITH_EDITOR
	/** 加载覆盖区域后烘焙导航网格，完成后保存关卡及纹理。 */
	UFUNCTION(CallInEditor, Category = "Minimap", meta = (PythonCallable))
	void BakeMinimap();
#endif
};
