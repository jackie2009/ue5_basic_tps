#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameMenuSubsystem.h"
#include "GameMenuTabBarWidget.generated.h"

class UCanvasPanel;
class UTextBlock;

/** 菜单导航。布局和激活标记由 WBP_GameMenuTabBar 提供，键位来自菜单子系统。 */
UCLASS()
class BASIC_TPS_API UGameMenuTabBarWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(UGameMenuSubsystem* InOwner);
	void SetCurrentPage(EGameMenuPage Page);

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	TWeakObjectPtr<UGameMenuSubsystem> Owner;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> PrevKey;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> NextKey;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> CloseKey;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> GearLabel;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> SkillsLabel;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCanvasPanel> GearHit;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCanvasPanel> GearActive;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCanvasPanel> SkillsHit;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCanvasPanel> SkillsActive;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCanvasPanel> ExitHit;

	EGameMenuPage Current = EGameMenuPage::Count;
};
