#include "GameMenuTabBarWidget.h"

#include "Components/CanvasPanel.h"
#include "Components/TextBlock.h"

void UGameMenuTabBarWidget::Setup(UGameMenuSubsystem* InOwner)
{
	Owner = InOwner;
}

void UGameMenuTabBarWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	PrevKey->SetText(UGameMenuSubsystem::PrevPageKey().GetDisplayName(false));
	NextKey->SetText(UGameMenuSubsystem::NextPageKey().GetDisplayName(false));
	CloseKey->SetText(UGameMenuSubsystem::MenuKey().GetDisplayName(false));
	GearLabel->SetText(UGameMenuSubsystem::GetPageTitle(EGameMenuPage::Equipment));
	SkillsLabel->SetText(UGameMenuSubsystem::GetPageTitle(EGameMenuPage::Skills));
	Current = EGameMenuPage::Count;
}

void UGameMenuTabBarWidget::SetCurrentPage(EGameMenuPage Page)
{
	if (Current == Page) return;
	Current = Page;
	const bool bEquipment = Page == EGameMenuPage::Equipment;
	GearActive->SetVisibility(bEquipment ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	SkillsActive->SetVisibility(bEquipment ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	GearLabel->SetRenderOpacity(bEquipment ? 1.f : .55f);
	SkillsLabel->SetRenderOpacity(bEquipment ? .55f : 1.f);
}

FReply UGameMenuTabBarWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	UGameMenuSubsystem* Menu = Owner.Get();
	if (!Menu || InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	const FVector2D Point = InMouseEvent.GetScreenSpacePosition();
	if (ExitHit->GetCachedGeometry().IsUnderLocation(Point))
	{
		Menu->CloseMenu();
	}
	else if (GearHit->GetCachedGeometry().IsUnderLocation(Point))
	{
		Menu->OpenPage(EGameMenuPage::Equipment);
	}
	else if (SkillsHit->GetCachedGeometry().IsUnderLocation(Point))
	{
		Menu->OpenPage(EGameMenuPage::Skills);
	}
	else
	{
		return FReply::Unhandled();
	}
	return FReply::Handled();
}
