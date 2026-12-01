#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ItemVisualDataAsset.generated.h"

/**
 * 装备视觉/蓝图映射表（DataAsset）。
 * 在编辑器里通过下拉框/拖拽把 ItemBase.csv 的道具 ID 绑定到武器蓝图软引用（TSoftClassPtr），
 * 以后移动或重命名武器蓝图目录时 UE 会自动维护引用，打包时也会自动 Cook，无需再改 C++。
 */
UCLASS(BlueprintType)
class ITEMSYSTEM_API UItemVisualDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 武器基类蓝图（如 BP_WeaponBase），用于兜底识别角色身上当前装备的近战武器 Actor */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (DisplayName = "武器基类蓝图"))
	TSoftClassPtr<AActor> WeaponBaseClass;

	/** 道具 ID（对应 ItemBase.csv 的 ID） -> 武器蓝图类软引用 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (DisplayName = "道具ID -> 武器蓝图"))
	TMap<int32, TSoftClassPtr<AActor>> WeaponClassByItemID;

	/** 根据道具 ID 同步加载对应的武器蓝图类；未配置或资源无效时返回 nullptr */
	UFUNCTION(BlueprintCallable, Category = "ItemSystem|Visual")
	UClass* ResolveWeaponClass(int32 ItemID) const;

	/** 检查目标对象是否属于本表中已登记的任意武器蓝图类（精确匹配，不触发额外加载） */
	UFUNCTION(BlueprintPure, Category = "ItemSystem|Visual")
	bool IsRegisteredWeaponActor(const UObject* Obj) const;

	/** 检查目标对象是否为 WeaponBaseClass 的子类实例（兜底匹配） */
	UFUNCTION(BlueprintPure, Category = "ItemSystem|Visual")
	bool IsWeaponBaseSubclassActor(const UObject* Obj) const;
};
