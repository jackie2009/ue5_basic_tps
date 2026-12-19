#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SkillSystemTypes.h"
#include "Equipment/EquipmentPassive.h"
#include "SkillSystemConfigDataAsset.generated.h"

/**
 * 技能槽位池、技能符文、首饰战纹与装备被动配置表（规则见 游戏设计/11_技能与战纹.md v6.0）。
 * 角色经验与升级表独立在 DT_CharacterLevel（UCharacterLevelSubsystem），本资产不再包含技能点与槽位精通配置。
 * 资产路径默认：/Game/Data/Skill/DA_SkillSystemConfig
 */
UCLASS(BlueprintType)
class BASIC_TPS_API USkillSystemConfigDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	USkillSystemConfigDataAsset();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Equipment", meta = (TitleProperty = "DisplayName"))
	TArray<FEquipmentPassive> EquipmentPassives;

	const FEquipmentPassive* FindEquipmentPassive(FName ID) const;
	const FEquipmentPassive* GetPassiveForSlot(EEquipSlot ItemSlot, const FItemInstance& Item) const;
	void RollEquipmentPassives(EEquipSlot ItemSlot, FItemInstance& Item, FRandomStream& Rng) const;

	/** 技能槽位数组（下标 0, 1, 2, 3... 即槽位编号，按键标签纯为 UI 展示文案） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillSlots", meta = (DisplayName = "技能槽位"))
	TArray<FSkillSlotCatalog> SlotCatalogs;

	/** 技能符文池（每个技能若干条，随人物等级解锁、技能面板选 1 个） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SkillRune", meta = (DisplayName = "技能符文", TitleProperty = "DisplayName"))
	TArray<FWarRuneEntry> SkillRunes;

	/** 首饰通用战纹池（不指名技能，按标签、槽位与来源生效，佩戴即生效、同名不叠加） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WarRune", meta = (DisplayName = "首饰通用战纹", TitleProperty = "DisplayName"))
	TArray<FWarRuneEntry> GeneralWarRunes;

	/** 在技能符文与通用战纹中按 ID 查找 */
	const FWarRuneEntry* FindRune(FName RuneID) const;

	/** 仅在技能符文中查找 */
	const FWarRuneEntry* FindSkillRune(FName RuneID) const;

	/** 仅在首饰通用战纹中查找 */
	const FWarRuneEntry* FindGeneralWarRune(FName RuneID) const;

	/** 获取某个技能的全部技能符文（按 UnlockLevel 升序排列） */
	void GetSkillRunesForSkill(int32 SkillID, TArray<const FWarRuneEntry*>& OutRunes) const;

	/** 填充默认的 4 槽位 10 个战士技能与解锁等级（对应 11 号文档 §2.2） */
	void PopulateDefaults();

	/** 配置的技能槽位总数 */
	UFUNCTION(BlueprintPure, Category = "SkillSlots")
	int32 GetSlotCount() const { return SlotCatalogs.Num(); }

	/** 按数组下标查找槽位配置 */
	const FSkillSlotCatalog* FindSlotCatalog(int32 SlotIndex) const;

	/** 按技能 ID 查找其归属槽位下标与配置条目 */
	const FSkillUnlockEntry* FindSkillEntry(int32 SkillID, int32* OutSlotIndex = nullptr) const;
};
