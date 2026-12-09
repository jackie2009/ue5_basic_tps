#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameMenuSubsystem.h"
#include "GameMenuTabBarWidget.generated.h"

class UBorder;
class UHorizontalBox;
class UOverlay;
class UTextBlock;

/**
 * 菜单顶部页签：「Q ‹  装备  技能  › E    Tab 关闭」，当前页金色加下划线，点页签也能切换。
 * 纯代码搭建，只有页签本身接收鼠标，其余区域不挡下面的界面。
 */
UCLASS()
class BASIC_TPS_API UGameMenuTabBarWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(UGameMenuSubsystem* InOwner);
	void SetCurrentPage(EGameMenuPage Page);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	struct FTab
	{
		UBorder* Hit = nullptr;
		UTextBlock* Label = nullptr;
		UBorder* Underline = nullptr;
	};

	void BuildLayout();
	UTextBlock* MakeText(const FString& Str, int32 Size, const FLinearColor& Color) const;
	UBorder* MakeKeyCap(const FString& Key) const;

	TWeakObjectPtr<UGameMenuSubsystem> Owner;

	UPROPERTY(Transient)
	TObjectPtr<UOverlay> RootOverlay;

	TArray<FTab> Tabs;
	EGameMenuPage Current = EGameMenuPage::Count;
};
