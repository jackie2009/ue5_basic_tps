#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Stats/CharacterStatsProvider.h"
#include "CharacterStatsPanelWidget.generated.h"

class UVerticalBox;
class UTextBlock;
class UEquipmentComponent;

/**
 * 角色属性面板（背包界面左侧）。数据来自玩家角色实现的 ICharacterStatsProvider；
 * 角色没实现接口时，退回显示装备属性合计。每个分类一个框，框内“名称 | 数值”两列。
 * WBP 需要控件：SectionsBox(VerticalBox)，可选 SectionsBox2(VerticalBox，第二列；有它时按行数把分类均分到两列)。
 * 分类框由代码按数据生成。
 */
UCLASS(Abstract)
class ITEMSYSTEMUI_API UCharacterStatsPanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UCharacterStatsPanelWidget(const FObjectInitializer& ObjectInitializer);

	void Setup(UEquipmentComponent* InEquipment);

	/** 立即刷新一次（平时按 RefreshInterval 自动刷新） */
	void RefreshNow();

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> SectionsBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> SectionsBox2;

	/** 自动刷新间隔（秒）。生命、体力、怒气会实时变化 */
	UPROPERTY(EditAnywhere, Category = "Stats", meta = (ClampMin = "0.05"))
	float RefreshInterval = 0.25f;

	UPROPERTY(EditAnywhere, Category = "Stats|Style")
	FSlateFontInfo TitleFont;

	UPROPERTY(EditAnywhere, Category = "Stats|Style")
	FSlateFontInfo LineFont;

	UPROPERTY(EditAnywhere, Category = "Stats|Style")
	FLinearColor TitleColor = FLinearColor(0.89f, 0.76f, 0.44f, 1.f);

	UPROPERTY(EditAnywhere, Category = "Stats|Style")
	FLinearColor NameColor = FLinearColor(0.66f, 0.60f, 0.48f, 1.f);

	UPROPERTY(EditAnywhere, Category = "Stats|Style")
	FLinearColor ValueColor = FLinearColor(0.93f, 0.90f, 0.84f, 1.f);

	/** 数值为 0 的行 */
	UPROPERTY(EditAnywhere, Category = "Stats|Style")
	FLinearColor ZeroColor = FLinearColor(0.36f, 0.33f, 0.28f, 1.f);

	/** 需要注意的行（中毒、抗性封顶等） */
	UPROPERTY(EditAnywhere, Category = "Stats|Style")
	FLinearColor AlertColor = FLinearColor(0.95f, 0.45f, 0.30f, 1.f);

	/** 分类框底图；没设置贴图时用 SectionColor 纯色 */
	UPROPERTY(EditAnywhere, Category = "Stats|Style")
	FSlateBrush SectionBrush;

	UPROPERTY(EditAnywhere, Category = "Stats|Style")
	FLinearColor SectionColor = FLinearColor(0.05f, 0.04f, 0.03f, 0.85f);

	UPROPERTY(EditAnywhere, Category = "Stats|Style")
	FMargin SectionPadding = FMargin(16.f, 10.f, 16.f, 12.f);

	UPROPERTY(EditAnywhere, Category = "Stats|Style")
	float SectionSpacing = 10.f;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	void CollectSections(TArray<FCharacterStatSection>& OutSections) const;
	void RebuildLayout(const TArray<FCharacterStatSection>& Sections);
	void ApplyValues(const TArray<FCharacterStatSection>& Sections);

	UPROPERTY(Transient)
	TObjectPtr<UEquipmentComponent> Equipment;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> TitleTexts;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> NameTexts;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> ValueTexts;

	/** 每个分类的行数；结构变化时才重建控件，否则只改文字 */
	TArray<int32> LayoutSignature;

	float TimeSinceRefresh = 0.f;
};
