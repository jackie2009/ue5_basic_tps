#include "Widgets/EquipSlotWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/TextBlock.h"
#include "Data/ItemDatabaseSubsystem.h"
#include "Engine/Texture2D.h"
#include "Equipment/EquipmentComponent.h"
#include "Logic/InventoryInteraction.h"

void UEquipSlotWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	if (Placeholder)
	{
		if (SilhouetteTexture)
		{
			Placeholder->SetBrushFromTexture(SilhouetteTexture, false);
			Placeholder->SetColorAndOpacity(SilhouetteTint);
			Placeholder->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			Placeholder->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	if (Label)
	{
		Label->SetText(StaticEnum<EEquipSlot>()->GetDisplayNameTextByValue(static_cast<int64>(EquipSlot)));
		Label->SetVisibility(SilhouetteTexture ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void UEquipSlotWidget::Setup(UEquipmentComponent* InEquipment, UInventoryInteraction* InInteraction)
{
	if (Equipment)
	{
		Equipment->OnEquipmentChanged.RemoveDynamic(this, &UEquipSlotWidget::HandleEquipmentChanged);
	}
	Equipment = InEquipment;
	Interaction = InInteraction;
	if (Equipment)
	{
		Equipment->OnEquipmentChanged.AddUniqueDynamic(this, &UEquipSlotWidget::HandleEquipmentChanged);
	}
	Refresh();
}

void UEquipSlotWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Visible);
	Refresh();
}

void UEquipSlotWidget::NativeDestruct()
{
	if (Equipment)
	{
		Equipment->OnEquipmentChanged.RemoveDynamic(this, &UEquipSlotWidget::HandleEquipmentChanged);
	}
	Super::NativeDestruct();
}

void UEquipSlotWidget::HandleEquipmentChanged()
{
	Refresh();
}

void UEquipSlotWidget::EnsureIconKeepsAspect()
{
	if (!Icon || bIconAspectLocked || !WidgetTree) return;

	if (UScaleBox* Existing = Cast<UScaleBox>(Icon->GetParent()))
	{
		Existing->SetStretch(EStretch::ScaleToFit);
		Existing->SetStretchDirection(EStretchDirection::Both);
		bIconAspectLocked = true;
		return;
	}

	UPanelWidget* Parent = Icon->GetParent();
	if (!Parent) return;

	FMargin Pad(0.f);
	if (const UOverlaySlot* OldSlot = Cast<UOverlaySlot>(Icon->Slot))
	{
		Pad = OldSlot->GetPadding();
	}

	UScaleBox* Scale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("IconScale"));
	Scale->SetStretch(EStretch::ScaleToFit);
	Scale->SetStretchDirection(EStretchDirection::Both);
	Scale->SetVisibility(ESlateVisibility::HitTestInvisible);

	Parent->RemoveChild(Icon);
	Scale->SetContent(Icon);
	if (UScaleBoxSlot* ContentSlot = Cast<UScaleBoxSlot>(Icon->Slot))
	{
		ContentSlot->SetHorizontalAlignment(HAlign_Center);
		ContentSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (UOverlaySlot* NewSlot = Cast<UOverlaySlot>(Parent->AddChild(Scale)))
	{
		NewSlot->SetHorizontalAlignment(HAlign_Fill);
		NewSlot->SetVerticalAlignment(VAlign_Fill);
		NewSlot->SetPadding(Pad);
	}
	bIconAspectLocked = true;
}

void UEquipSlotWidget::Refresh()
{
	const FItemInstance Item = Equipment ? Equipment->GetItem(EquipSlot) : FItemInstance();
	const bool bLockedByTwoHanded = (EquipSlot == EEquipSlot::SubHand) && Equipment && Equipment->IsMainHandTwoHanded();
	EnsureIconKeepsAspect();
	if (Icon)
	{
		UItemDatabaseSubsystem* DB = UItemDatabaseSubsystem::Get(this);
		UTexture2D* Tex = (DB && Item.IsValid()) ? DB->GetIcon(Item.BaseID) : nullptr;
		// bMatchSize：按贴图原始宽高作为期望尺寸，交给 ScaleBox 等比塞进槽位
		Icon->SetBrushFromTexture(Tex, true);
		Icon->SetRenderOpacity(Tex ? 1.f : 0.f);
	}
	if (Placeholder)
	{
		const bool bShowSil = !Item.IsValid() && SilhouetteTexture != nullptr;
		Placeholder->SetVisibility(bShowSil ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bShowSil)
		{
			const FLinearColor Tint = bLockedByTwoHanded
				? FLinearColor(SilhouetteTint.R * 0.35f, SilhouetteTint.G * 0.35f, SilhouetteTint.B * 0.35f, SilhouetteTint.A * 0.55f)
				: SilhouetteTint;
			Placeholder->SetColorAndOpacity(Tint);
		}
	}
	if (Label)
	{
		const FText SlotLabelText = bLockedByTwoHanded
			? FText::FromString(TEXT("双手占用"))
			: StaticEnum<EEquipSlot>()->GetDisplayNameTextByValue(static_cast<int64>(EquipSlot));
		Label->SetText(SlotLabelText);
		const bool bShowLabel = !Item.IsValid() && (SilhouetteTexture == nullptr || bLockedByTwoHanded);
		Label->SetVisibility(bShowLabel ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		Label->SetRenderOpacity(bLockedByTwoHanded ? 0.55f : 1.0f);
	}
}

void UEquipSlotWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!Frame) return;
	if (Interaction && Interaction->CanCarriedEquipTo(EquipSlot))
	{
		Frame->SetBrushColor(CanDropColor);
		return;
	}

	const bool bLockedByTwoHanded = (EquipSlot == EEquipSlot::SubHand) && Equipment && Equipment->IsMainHandTwoHanded();
	FLinearColor FrameTint = bLockedByTwoHanded ? FLinearColor(0.03f, 0.03f, 0.04f, 0.95f) : NormalColor;
	if (Equipment)
	{
		const FItemInstance Equipped = Equipment->GetItem(EquipSlot);
		if (Equipped.IsValid() && Equipped.Quality > 0)
		{
			FrameTint = FMath::Lerp(NormalColor, UItemDatabaseSubsystem::GetQualityColor(Equipped.Quality), QualityTintStrength);
		}
	}
	if (bMouseOver && !bLockedByTwoHanded)
	{
		// 在品质底色上等比例提亮 RGB，保留原来的色调和透明度。
		FrameTint *= FLinearColor(1.5f, 1.5f, 1.5f, 1.f);
	}
	Frame->SetBrushColor(FrameTint);
}

FReply UEquipSlotWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!Interaction) return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		Interaction->HandleEquipRightClick(EquipSlot);
	}
	else if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		Interaction->HandleEquipLeftClick(EquipSlot);
	}
	return FReply::Handled();
}

void UEquipSlotWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	bMouseOver = true;
	if (Interaction && Equipment && !Interaction->IsCarrying())
	{
		Interaction->SetHovered(Equipment->GetItem(EquipSlot));
	}
}

void UEquipSlotWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	bMouseOver = false;
	if (Interaction)
	{
		Interaction->SetHovered(FItemInstance());
	}
}
