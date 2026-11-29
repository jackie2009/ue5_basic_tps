#include "Widgets/EquipPanelWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/GridPanel.h"
#include "Components/GridSlot.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"
#include "Equipment/EquipmentComponent.h"
#include "Stats/EquipmentStatsLibrary.h"
#include "Widgets/EquipSlotWidget.h"

UEquipPanelWidget::UEquipPanelWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	StatFont = FCoreStyle::GetDefaultFontStyle("Regular", 11);
}

TArray<UEquipSlotWidget*> UEquipPanelWidget::GetSlotWidgets() const
{
	return { Slot_Head, Slot_Body, Slot_Wrist, Slot_Feet, Slot_Finger1, Slot_Finger2,
		Slot_MainHand, Slot_Neck, Slot_SubHand, Slot_Belt };
}

void UEquipPanelWidget::Setup(UEquipmentComponent* InEquipment, UInventoryInteraction* InInteraction)
{
	if (Equipment)
	{
		Equipment->OnEquipmentChanged.RemoveDynamic(this, &UEquipPanelWidget::RefreshStats);
	}
	Equipment = InEquipment;
	Interaction = InInteraction;
	if (Equipment)
	{
		Equipment->OnEquipmentChanged.AddUniqueDynamic(this, &UEquipPanelWidget::RefreshStats);
	}
	Apply();
}

void UEquipPanelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	Apply();
}

void UEquipPanelWidget::NativeDestruct()
{
	if (Equipment)
	{
		Equipment->OnEquipmentChanged.RemoveDynamic(this, &UEquipPanelWidget::RefreshStats);
	}
	Super::NativeDestruct();
}

void UEquipPanelWidget::Apply()
{
	for (UEquipSlotWidget* W : GetSlotWidgets())
	{
		if (W) W->Setup(Equipment, Interaction);
	}
	RefreshStats();
}

void UEquipPanelWidget::RefreshStats()
{
	if (!StatsText) return;
	const FEquipmentStatSummary S = UEquipmentStatsLibrary::Summarize(Equipment);
	using A = EItemAffixAttr;

	// 武器行（只有一个武器位）
	FString WeaponLine = TEXT("武器  无");
	if (S.ActiveWeaponSlot != EEquipSlot::None)
	{
		const TCHAR* PhysName = S.WeaponPhysType == static_cast<int32>(EWeaponPhysType::Blunt) ? TEXT("钝器")
			: (S.WeaponPhysType == static_cast<int32>(EWeaponPhysType::Sharp) ? TEXT("锐器") : TEXT("物理"));
		WeaponLine = FString::Printf(TEXT("%s  %d-%d（%s）"),
			*StaticEnum<EEquipSlot>()->GetDisplayNameTextByValue(static_cast<int64>(S.ActiveWeaponSlot)).ToString(),
			S.WeaponDamageMin, S.WeaponDamageMax, PhysName);
	}

	// 只列出非 0 的属性，按统一属性 ID 顺序
	TArray<TPair<FString, FString>> Pairs;
	const UEnum* AttrEnum = StaticEnum<EItemAffixAttr>();
	for (int32 AttrID = 1; AttrID < static_cast<int32>(A::MAX); ++AttrID)
	{
		const int32 Value = S.Attributes.IsValidIndex(AttrID) ? S.Attributes[AttrID] : 0;
		if (Value == 0 || !AttrEnum->IsValidEnumValue(AttrID)) continue;
		FString Name = AttrEnum->GetDisplayNameTextByValue(AttrID).ToString();
		const bool bPercent = Name.EndsWith(TEXT("%"));
		Name.RemoveFromEnd(TEXT("%"));
		FString ValueStr = FString::Printf(TEXT("%s%d"), Value > 0 ? TEXT("+") : TEXT(""), Value);
		if (bPercent) ValueStr += TEXT("%");
		Pairs.Emplace(Name, ValueStr);
	}

	if (StatsGrid && WidgetTree)
	{
		StatsText->SetText(FText::FromString(WeaponLine));
		StatsGrid->ClearChildren();
		StatsGrid->SetColumnFill(0, 1.f);
		StatsGrid->SetColumnFill(1, 0.f);
		StatsGrid->SetColumnFill(2, 1.f);
		StatsGrid->SetColumnFill(3, 0.f);
		for (int32 i = 0; i < Pairs.Num(); ++i)
		{
			const int32 Row = i / 2, Col = (i % 2) * 2;
			auto AddCell = [&](const FString& Str, int32 Column, const FLinearColor& Color, bool bRight)
			{
				UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
				T->SetText(FText::FromString(Str));
				T->SetFont(StatFont);
				T->SetColorAndOpacity(FSlateColor(Color));
				if (UGridSlot* GS = StatsGrid->AddChildToGrid(T, Row, Column))
				{
					GS->SetHorizontalAlignment(bRight ? HAlign_Right : HAlign_Left);
					GS->SetPadding(FMargin(Column == 2 ? 14.f : 0.f, 2.f, Column == 1 ? 14.f : 0.f, 2.f));
				}
			};
			AddCell(Pairs[i].Key, Col, StatNameColor, false);
			AddCell(Pairs[i].Value, Col + 1, StatValueColor, true);
		}
		return;
	}

	FString Text = WeaponLine;
	for (int32 i = 0; i < Pairs.Num(); ++i)
	{
		Text += (i % 3 == 0) ? TEXT("\n") : TEXT("    ");
		Text += Pairs[i].Key + TEXT(" ") + Pairs[i].Value;
	}
	StatsText->SetText(FText::FromString(Text));
}
