#include "Widgets/CharacterStatsPanelWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/GridPanel.h"
#include "Components/GridSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Equipment/EquipmentComponent.h"
#include "GameFramework/Pawn.h"
#include "Stats/EquipmentStatsLibrary.h"
#include "Styling/CoreStyle.h"

UCharacterStatsPanelWidget::UCharacterStatsPanelWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 12);
	LineFont = FCoreStyle::GetDefaultFontStyle("Regular", 10);
}

void UCharacterStatsPanelWidget::Setup(UEquipmentComponent* InEquipment)
{
	Equipment = InEquipment;
	RefreshNow();
}

void UCharacterStatsPanelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshNow();
}

void UCharacterStatsPanelWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	TimeSinceRefresh += InDeltaTime;
	if (TimeSinceRefresh >= RefreshInterval)
	{
		RefreshNow();
	}
}

void UCharacterStatsPanelWidget::RefreshNow()
{
	TimeSinceRefresh = 0.f;
	if (!SectionsBox || !WidgetTree) return;

	TArray<FCharacterStatSection> Sections;
	CollectSections(Sections);

	TArray<int32> Signature;
	for (const FCharacterStatSection& S : Sections)
	{
		Signature.Add(S.Lines.Num());
	}
	if (Signature != LayoutSignature)
	{
		RebuildLayout(Sections);
		LayoutSignature = MoveTemp(Signature);
	}
	ApplyValues(Sections);
}

void UCharacterStatsPanelWidget::CollectSections(TArray<FCharacterStatSection>& OutSections) const
{
	// 优先用玩家角色提供的完整属性（含表格基础值、Buff、当前状态）
	if (ICharacterStatsProvider* Provider = Cast<ICharacterStatsProvider>(GetOwningPlayerPawn()))
	{
		Provider->GetCharacterStatSections(OutSections);
		if (OutSections.Num() > 0) return;
	}

	// 退回：只显示装备合计
	const FEquipmentStatSummary S = UEquipmentStatsLibrary::Summarize(Equipment);
	FCharacterStatSection& Section = OutSections.AddDefaulted_GetRef();
	Section.Title = TEXT("装备合计");
	if (S.ActiveWeaponSlot != EEquipSlot::None)
	{
		const TCHAR* PhysName = S.WeaponPhysType == static_cast<int32>(EWeaponPhysType::Blunt) ? TEXT("钝器")
			: (S.WeaponPhysType == static_cast<int32>(EWeaponPhysType::Sharp) ? TEXT("锐器") : TEXT("物理"));
		Section.Lines.Emplace(TEXT("武器伤害"), FString::Printf(TEXT("%d-%d（%s）"), S.WeaponDamageMin, S.WeaponDamageMax, PhysName));
	}
	const UEnum* AttrEnum = StaticEnum<EItemAffixAttr>();
	for (int32 AttrID = 1; AttrID < static_cast<int32>(EItemAffixAttr::MAX); ++AttrID)
	{
		const int32 Value = S.Get(static_cast<EItemAffixAttr>(AttrID));
		if (Value == 0 || !AttrEnum->IsValidEnumValue(AttrID)) continue;
		FString Name = AttrEnum->GetDisplayNameTextByValue(AttrID).ToString();
		const bool bPercent = Name.EndsWith(TEXT("%"));
		Name.RemoveFromEnd(TEXT("%"));
		FString ValueStr = FString::Printf(TEXT("%s%d"), Value > 0 ? TEXT("+") : TEXT(""), Value);
		if (bPercent) ValueStr += TEXT("%");
		Section.Lines.Emplace(Name, ValueStr);
	}
	if (Section.Lines.Num() == 0)
	{
		Section.Lines.Emplace(TEXT("（未装备）"), TEXT(""), 1);
	}
}

void UCharacterStatsPanelWidget::RebuildLayout(const TArray<FCharacterStatSection>& Sections)
{
	SectionsBox->ClearChildren();
	if (SectionsBox2) SectionsBox2->ClearChildren();
	TitleTexts.Reset();
	NameTexts.Reset();
	ValueTexts.Reset();

	auto MakeText = [this](const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		T->SetFont(Font);
		T->SetColorAndOpacity(FSlateColor(Color));
		T->SetShadowOffset(FVector2D(1.f, 1.f));
		T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.7f));
		return T;
	};

	// 有第二列时按行数均分：前面的分类放第一列，累计过半后放第二列（标题按 3 行算）
	int32 TotalWeight = 0;
	for (const FCharacterStatSection& S : Sections) TotalWeight += S.Lines.Num() + 3;
	int32 Accumulated = 0;
	int32 Column1Count = 0, Column2Count = 0;

	const bool bHasBrush = SectionBrush.GetResourceObject() != nullptr;
	for (int32 SectionIndex = 0; SectionIndex < Sections.Num(); ++SectionIndex)
	{
		const int32 Weight = Sections[SectionIndex].Lines.Num() + 3;
		const bool bSecondColumn = SectionsBox2 && Column1Count > 0 && Accumulated + Weight / 2 > TotalWeight / 2;
		Accumulated += Weight;
		UVerticalBox* Column = bSecondColumn ? SectionsBox2.Get() : SectionsBox.Get();
		const bool bFirstInColumn = bSecondColumn ? Column2Count == 0 : Column1Count == 0;
		(bSecondColumn ? Column2Count : Column1Count)++;

		UBorder* Box = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		if (bHasBrush)
		{
			Box->SetBrush(SectionBrush);
			Box->SetBrushColor(FLinearColor::White);
		}
		else
		{
			Box->SetBrushColor(SectionColor);
		}
		Box->SetPadding(SectionPadding);
		if (UVerticalBoxSlot* VS = Column->AddChildToVerticalBox(Box))
		{
			VS->SetPadding(FMargin(0.f, bFirstInColumn ? 0.f : SectionSpacing, 0.f, 0.f));
		}

		UVerticalBox* Inner = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Box->SetContent(Inner);

		UTextBlock* Title = MakeText(TitleFont, TitleColor);
		TitleTexts.Add(Title);
		if (UVerticalBoxSlot* VS = Inner->AddChildToVerticalBox(Title))
		{
			VS->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
		}

		UGridPanel* Grid = WidgetTree->ConstructWidget<UGridPanel>(UGridPanel::StaticClass());
		Grid->SetColumnFill(0, 1.f);
		Grid->SetColumnFill(1, 0.f);
		Inner->AddChildToVerticalBox(Grid);

		for (int32 Row = 0; Row < Sections[SectionIndex].Lines.Num(); ++Row)
		{
			UTextBlock* NameText = MakeText(LineFont, NameColor);
			UTextBlock* ValueText = MakeText(LineFont, ValueColor);
			if (UGridSlot* GS = Grid->AddChildToGrid(NameText, Row, 0))
			{
				GS->SetPadding(FMargin(0.f, 1.f, 12.f, 1.f));
			}
			if (UGridSlot* GS = Grid->AddChildToGrid(ValueText, Row, 1))
			{
				GS->SetHorizontalAlignment(HAlign_Right);
				GS->SetPadding(FMargin(0.f, 1.f));
			}
			NameTexts.Add(NameText);
			ValueTexts.Add(ValueText);
		}
	}
}

void UCharacterStatsPanelWidget::ApplyValues(const TArray<FCharacterStatSection>& Sections)
{
	int32 LineIndex = 0;
	for (int32 SectionIndex = 0; SectionIndex < Sections.Num(); ++SectionIndex)
	{
		if (TitleTexts.IsValidIndex(SectionIndex) && TitleTexts[SectionIndex])
		{
			TitleTexts[SectionIndex]->SetText(FText::FromString(Sections[SectionIndex].Title));
		}
		for (const FCharacterStatLine& Line : Sections[SectionIndex].Lines)
		{
			if (!NameTexts.IsValidIndex(LineIndex) || !ValueTexts.IsValidIndex(LineIndex)) return;
			const FLinearColor NameCol = Line.Emphasis == 1 ? ZeroColor : (Line.Emphasis == 2 ? AlertColor : NameColor);
			const FLinearColor ValueCol = Line.Emphasis == 1 ? ZeroColor : (Line.Emphasis == 2 ? AlertColor : ValueColor);
			NameTexts[LineIndex]->SetText(FText::FromString(Line.Name));
			NameTexts[LineIndex]->SetColorAndOpacity(FSlateColor(NameCol));
			ValueTexts[LineIndex]->SetText(FText::FromString(Line.Value));
			ValueTexts[LineIndex]->SetColorAndOpacity(FSlateColor(ValueCol));
			++LineIndex;
		}
	}
}
