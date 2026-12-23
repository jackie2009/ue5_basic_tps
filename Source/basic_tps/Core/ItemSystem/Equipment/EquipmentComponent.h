#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/ItemSystemTypes.h"
#include "EquipmentComponent.generated.h"

class AHeroCharacter;
class ACombatCharacter;
enum class EEquipmentTrigger : uint8;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnEquipmentChanged);

/** 装备栏（对应 Unity ABLT_Equipment.items + PropLogic 的穿戴规则）。装备被动只分发事件，具体效果由独立技能蓝图执行。 */
UCLASS(ClassGroup = (ItemSystem), meta = (BlueprintSpawnableComponent))
class BASIC_TPS_API UEquipmentComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEquipmentComponent();

	UPROPERTY(BlueprintAssignable, Category = "Equipment")
	FOnEquipmentChanged OnEquipmentChanged;

	/** 道具佩戴类型能否放入该槽（戒指可放两个戒指位） */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	static bool CanEquipToSlot(int32 EquipType, EEquipSlot Slot);

	/** 道具的佩戴类型（0 = 不能装备） */
	int32 GetEquipType(const FItemInstance& Item) const;

	/** 该物品是否为双手武器 */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	bool IsTwoHandedItem(const FItemInstance& Item) const;

	/** 当前主手是否装备了双手武器 */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	bool IsMainHandTwoHanded() const;

	/** 穿戴 Item 到 TargetSlot 时会互斥卸下的另一槽位（如双手武器 ↔ 副手盾牌），无冲突返回 None */
	UFUNCTION(BlueprintPure, Category = "Equipment")
	EEquipSlot GetConflictingSlot(const FItemInstance& Item, EEquipSlot TargetSlot) const;

	/** 自动选槽：戒指优先空的那个戒指位（同 Unity EquipOnAndPickupReplaced） */
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	EEquipSlot ResolveSlot(const FItemInstance& Item) const;

	/** 穿到指定槽，原有装备放进 OutReplaced */
	UFUNCTION(BlueprintCallable, Category = "Equipment")
	bool Equip(const FItemInstance& Item, EEquipSlot Slot, FItemInstance& OutReplaced);

	UFUNCTION(BlueprintCallable, Category = "Equipment")
	bool Unequip(EEquipSlot Slot, FItemInstance& OutItem);

	UFUNCTION(BlueprintPure, Category = "Equipment")
	FItemInstance GetItem(EEquipSlot Slot) const;

	const TArray<FItemInstance>& GetAllSlots() const { return Slots; }

	/**
	 * 向当前已穿戴的装备发送事件。同名被动共享冷却，换装不会清空。
	 * HitSource：这一下伤害来自哪次出招（技能逻辑实例）。“命中目标”事件同一次出招只判定一次
	 * （多段、弹射、范围技能都只算第一下）；装备被动自己打出的伤害不会再触发“命中目标”。
	 */
	static void TriggerPassives(AHeroCharacter* Hero, EEquipmentTrigger Event, ACombatCharacter* Other = nullptr, const UObject* HitSource = nullptr, bool bGuaranteed = false);

	/** 英雄开始一次新的出招。普攻等会复用同一个技能逻辑实例，开始新的一下时清掉它的“已判定命中”记录。 */
	static void NotifyCastStarted(AHeroCharacter* Hero, const UObject* Source);

private:
	/** 记录已经判定过“命中目标”的出招；装备被动生成的出招一开始就记进来 */
	void MarkHitSourceUsed(const UObject* Source);
	bool IsHitSourceUsed(const UObject* Source) const;

	TMap<FName, double> PassiveReadyTimes;

	TArray<TWeakObjectPtr<const UObject>> UsedHitSources;

	UPROPERTY()
	TArray<FItemInstance> Slots;
};
