#include "SkillScreenWidget.h"

#include "SkillNodeCardWidget.h"
#include "SkillRuneCardWidget.h"
#include "SkillSlotTabWidget.h"
#include "basic_tps/Core/CharacterLevel/CharacterLevelSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillSystemConfigDataAsset.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"

void USkillScreenWidget::Setup(USkillProgressionSubsystem* InSubsystem)
{
	if (Subsystem)
	{
		Subsystem->OnSkillProgressionChanged.RemoveDynamic(this, &USkillScreenWidget::HandleProgressionChanged);
	}
	Subsystem = InSubsystem;
	if (Subsystem)
	{
		Subsystem->OnSkillProgressionChanged.AddUniqueDynamic(this, &USkillScreenWidget::HandleProgressionChanged);
	}
	if (IsConstructed())
	{
		RefreshAll();
	}
}

void USkillScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();

	bInPickerView = false;
	SelectedSlotIndex = 0;
	PreviewSkillID = 0;
	PreviewRuneID = NAME_None;
	bHasExplicitPreviewRune = false;

	if (DetailActionButton)
	{
		DetailActionButton->OnClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleAcceptClicked);
	}
	if (CancelPickerButton)
	{
		CancelPickerButton->OnClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleBackClicked);
	}
	if (BackButton)
	{
		BackButton->OnClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleBackClicked);
	}
	if (PrevSlotButton)
	{
		PrevSlotButton->OnClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandlePrevSlotClicked);
	}
	if (NextSlotButton)
	{
		NextSlotButton->OnClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleNextSlotClicked);
	}
	if (CloseButton)
	{
		CloseButton->OnClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleCloseClicked);
	}

	if (Subsystem)
	{
		Subsystem->OnSkillProgressionChanged.AddUniqueDynamic(this, &USkillScreenWidget::HandleProgressionChanged);
		RefreshAll();
	}
}

void USkillScreenWidget::NativeDestruct()
{
	if (Subsystem)
	{
		Subsystem->OnSkillProgressionChanged.RemoveDynamic(this, &USkillScreenWidget::HandleProgressionChanged);
	}
	if (DetailActionButton)
	{
		DetailActionButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandleAcceptClicked);
	}
	if (CancelPickerButton)
	{
		CancelPickerButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandleBackClicked);
	}
	if (BackButton)
	{
		BackButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandleBackClicked);
	}
	if (PrevSlotButton)
	{
		PrevSlotButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandlePrevSlotClicked);
	}
	if (NextSlotButton)
	{
		NextSlotButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandleNextSlotClicked);
	}
	if (CloseButton)
	{
		CloseButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandleCloseClicked);
	}
	Super::NativeDestruct();
}

void USkillScreenWidget::OpenSlotPicker(int32 NewSlotIndex)
{
	if (!Subsystem)
	{
		return;
	}
	const int32 NumSlots = Subsystem->GetSlotCount();
	if (NumSlots <= 0)
	{
		return;
	}
	SelectedSlotIndex = FMath::Clamp(NewSlotIndex, 0, NumSlots - 1);
	bInPickerView = true;

	const int32 EquippedID = Subsystem->GetEquippedSkill(SelectedSlotIndex);
	PreviewSkillID = EquippedID;
	bHasExplicitPreviewRune = false;
	PreviewRuneID = NAME_None;

	if (PreviewSkillID <= 0)
	{
		const TArray<FSkillNodeViewState> States = Subsystem->BuildSlotSkillStates(SelectedSlotIndex);
		if (States.Num() > 0)
		{
			PreviewSkillID = States[0].SkillID;
		}
	}
	if (PreviewSkillID > 0)
	{
		PreviewRuneID = Subsystem->GetSelectedSkillRune(PreviewSkillID);
		bHasExplicitPreviewRune = true;
	}

	RefreshAll();
}

void USkillScreenWidget::ReturnToOverview()
{
	bInPickerView = false;
	RefreshAll();
}

void USkillScreenWidget::RefreshAll()
{
	if (!Subsystem)
	{
		return;
	}
	RefreshHeader();

	if (ViewSwitcher)
	{
		ViewSwitcher->SetActiveWidgetIndex(bInPickerView ? 1 : 0);
	}

	if (bInPickerView)
	{
		RefreshPickerPage();
	}
	else
	{
		RefreshOverviewPage();
	}
}

void USkillScreenWidget::RefreshHeader()
{
	int32 CurrentLevel = 1;
	int32 CurExp = 0;
	int32 ReqExp = 1;
	float Pct = 0.0f;
	bool bMaxLv = false;
	int64 TotalExp = 0;

	if (const ULocalPlayer* LP = GetOwningLocalPlayer())
	{
		if (const UCharacterLevelSubsystem* LevelSub = LP->GetSubsystem<UCharacterLevelSubsystem>())
		{
			CurrentLevel = LevelSub->GetCurrentLevel();
			TotalExp = LevelSub->GetTotalExp();
			LevelSub->GetLevelExpProgress(CurExp, ReqExp, Pct, bMaxLv);
		}
	}

	if (AvailablePointsText)
	{
		const FString LvText = bMaxLv
			? FString::Printf(TEXT("Lv.%d  MAX"), CurrentLevel)
			: FString::Printf(TEXT("Lv.%d"), CurrentLevel);
		AvailablePointsText->SetText(FText::FromString(LvText));
	}
	if (TotalExpText)
	{
		const FString ExpLine = bMaxLv
			? FString::Printf(TEXT("已达满级   ·   累计经验 %lld"), TotalExp)
			: FString::Printf(TEXT("经验   %d / %d"), CurExp, ReqExp);
		TotalExpText->SetText(FText::FromString(ExpLine));
	}
	if (ExpProgressBar)
	{
		ExpProgressBar->SetPercent(Pct);
	}
	if (FooterHintText)
	{
		FooterHintText->SetText(FText::FromString(
			bInPickerView
				? TEXT("点击技能或符文可自由预览（含未解锁）   ·   点「确认」生效   ·   Esc 返回总览")
				: TEXT("点击任意技能槽位更换技能与符文   ·   升级自动解锁技能与符文，随时免费搭配")));
	}
}

TSoftObjectPtr<UTexture2D> USkillScreenWidget::GetNormalAttackIcon() const
{
	return TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/UI/Menu/Art/T_Sword.T_Sword")));
}

void USkillScreenWidget::RefreshOverviewPage()
{
	if (!SkillSlotTabClass)
	{
		return;
	}

	const bool bUseSplitRows = (MouseSlotsBox != nullptr && ActionSlotsBox != nullptr);
	if (bUseSplitRows)
	{
		MouseSlotsBox->ClearChildren();
		ActionSlotsBox->ClearChildren();
	}
	else if (SlotTabsBox)
	{
		SlotTabsBox->ClearChildren();
	}
	else
	{
		return;
	}
	SpawnedOverviewCards.Reset();

	auto AddCardToRow = [this](UHorizontalBox* Row, USkillSlotTabWidget* Card, bool bAddRightGap, float GapPx)
	{
		if (UHorizontalBoxSlot* HS = Row->AddChildToHorizontalBox(Card))
		{
			HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			HS->SetVerticalAlignment(VAlign_Fill);
			HS->SetPadding(FMargin(0.0f, 0.0f, bAddRightGap ? GapPx : 0.0f, 0.0f));
		}
		SpawnedOverviewCards.Add(Card);
	};

	// 1. 左键固定普攻卡（鼠标技能第 1 张）
	if (USkillSlotTabWidget* LmbCard = CreateWidget<USkillSlotTabWidget>(this, SkillSlotTabClass))
	{
		LmbCard->RefreshOverviewCard(
			FixedNormalAttackTabIndex,
			FText::FromString(TEXT("左键")),
			FText::FromString(TEXT("普攻")),
			TEXT("普通攻击"),
			GetNormalAttackIcon(),
			FString(),
			false,
			1, 1, 1, true);
		AddCardToRow(bUseSplitRows ? MouseSlotsBox.Get() : SlotTabsBox.Get(), LmbCard, true, 22.0f);
	}

	// 2. 配置表里的 4 个主动槽位：Slot 0（右键）放鼠标技能行，Slot 1/2/3（Q/E/R）放动作技能行
	const int32 NumConfigSlots = Subsystem->GetSlotCount();
	for (int32 SlotIdx = 0; SlotIdx < NumConfigSlots; ++SlotIdx)
	{
		USkillSlotTabWidget* Card = CreateWidget<USkillSlotTabWidget>(this, SkillSlotTabClass);
		if (!Card) continue;

		const int32 EquippedID = Subsystem->GetEquippedSkill(SlotIdx);
		const FString EquippedName = Subsystem->GetEquippedSkillDisplayName(SlotIdx);
		const FString RuneName = Subsystem->GetEquippedSlotRuneDisplayName(SlotIdx);
		const FName SelectedRuneID = EquippedID > 0 ? Subsystem->GetSelectedSkillRune(EquippedID) : NAME_None;
		const bool bEmpowered = !SelectedRuneID.IsNone() && Subsystem->HasJewelryWarRune(SelectedRuneID);

		int32 UnlockedCount = 0;
		int32 TotalCount = 0;
		Subsystem->GetSlotUnlockCount(SlotIdx, UnlockedCount, TotalCount);

		Card->RefreshOverviewCard(
			SlotIdx,
			Subsystem->GetSlotKeyCapLabel(SlotIdx),
			Subsystem->GetSlotTitle(SlotIdx),
			EquippedName,
			Subsystem->GetEquippedSkillIcon(SlotIdx),
			RuneName,
			bEmpowered,
			UnlockedCount,
			TotalCount,
			Subsystem->GetSlotEarliestUnlockLevel(SlotIdx),
			false);
		Card->OnTabClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleOverviewSlotClicked);

		if (bUseSplitRows)
		{
			if (SlotIdx == 0)
			{
				AddCardToRow(MouseSlotsBox.Get(), Card, false, 0.0f);
			}
			else
			{
				const bool bMoreAction = (SlotIdx + 1 < NumConfigSlots);
				AddCardToRow(ActionSlotsBox.Get(), Card, bMoreAction, 18.0f);
			}
		}
		else
		{
			AddCardToRow(SlotTabsBox.Get(), Card, SlotIdx + 1 < NumConfigSlots, 12.0f);
		}
	}

	// 3. 底部首饰战纹总览栏
	if (JewelryRunesSummaryText)
	{
		const FString Summary = Subsystem->DescribeAllEquippedJewelryWarRunes();
		if (Summary.IsEmpty())
		{
			JewelryRunesSummaryText->SetText(FText::FromString(TEXT("尚未佩戴附带战纹的戒指或项链（首饰战纹可强化技能符文或提供通用增益）")));
			JewelryRunesSummaryText->SetColorAndOpacity(FSlateColor(FLinearColor(0.46f, 0.54f, 0.56f, 1.0f)));
		}
		else
		{
			JewelryRunesSummaryText->SetText(FText::FromString(Summary));
			JewelryRunesSummaryText->SetColorAndOpacity(FSlateColor(FLinearColor(0.35f, 0.86f, 0.82f, 1.0f)));
		}
	}
}

void USkillScreenWidget::RefreshPickerPage()
{
	const int32 NumSlots = Subsystem->GetSlotCount();
	if (NumSlots > 0)
	{
		SelectedSlotIndex = FMath::Clamp(SelectedSlotIndex, 0, NumSlots - 1);
	}

	if (SelectedSlotHeaderText)
	{
		const FString KeyCap = SlotDisplayLabel(SelectedSlotIndex);
		const FString Title = Subsystem->GetSlotTitle(SelectedSlotIndex).ToString();
		SelectedSlotHeaderText->SetText(FText::FromString(FString::Printf(TEXT("[ %s ]   %s"), *KeyCap, *Title)));
	}

	RefreshSkillStrip();
	RefreshDetailPanel();
}

void USkillScreenWidget::RefreshSkillStrip()
{
	if (SkillStripBox)
	{
		SkillStripBox->ClearChildren();
	}
	if (SkillListBox)
	{
		SkillListBox->ClearChildren();
	}
	SpawnedSkillCards.Reset();

	const TArray<FSkillNodeViewState> States = Subsystem->BuildSlotSkillStates(SelectedSlotIndex);
	if (States.IsEmpty())
	{
		PreviewSkillID = 0;
		return;
	}

	bool bPreviewValid = false;
	for (const FSkillNodeViewState& S : States)
	{
		if (S.SkillID == PreviewSkillID)
		{
			bPreviewValid = true;
			break;
		}
	}
	if (!bPreviewValid)
	{
		const int32 EquippedID = Subsystem->GetEquippedSkill(SelectedSlotIndex);
		PreviewSkillID = (EquippedID > 0) ? EquippedID : States[0].SkillID;
		PreviewRuneID = Subsystem->GetSelectedSkillRune(PreviewSkillID);
		bHasExplicitPreviewRune = true;
	}

	if (!SkillNodeCardClass)
	{
		return;
	}

	for (int32 i = 0; i < States.Num(); ++i)
	{
		const FSkillNodeViewState& S = States[i];
		USkillNodeCardWidget* Card = CreateWidget<USkillNodeCardWidget>(this, SkillNodeCardClass);
		if (!Card) continue;
		Card->SetSkillState(S, S.SkillID == PreviewSkillID);
		Card->OnCardSelected.AddUniqueDynamic(this, &USkillScreenWidget::HandleSkillCardSelected);

		if (SkillStripBox)
		{
			if (UHorizontalBoxSlot* HS = SkillStripBox->AddChildToHorizontalBox(Card))
			{
				HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				HS->SetVerticalAlignment(VAlign_Fill);
				HS->SetPadding(FMargin(0.0f, 0.0f, (i + 1 < States.Num()) ? 16.0f : 0.0f, 0.0f));
			}
		}
		else if (SkillListBox)
		{
			if (UVerticalBoxSlot* VS = SkillListBox->AddChildToVerticalBox(Card))
			{
				VS->SetHorizontalAlignment(HAlign_Fill);
				VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
			}
		}
		SpawnedSkillCards.Add(Card);
	}
}

void USkillScreenWidget::RefreshDetailPanel()
{
	FSkillNodeViewState State;
	if (PreviewSkillID <= 0 || !Subsystem->BuildSkillViewState(PreviewSkillID, State))
	{
		if (DetailSkillNameText) DetailSkillNameText->SetText(FText::FromString(TEXT("未选择技能")));
		if (DetailTierText)      DetailTierText->SetText(FText::GetEmpty());
		if (DetailMetaText)      DetailMetaText->SetText(FText::GetEmpty());
		if (DetailDescText)      DetailDescText->SetText(FText::GetEmpty());
		if (DetailActionButton)  DetailActionButton->SetIsEnabled(false);
		RefreshRuneStrip(0);
		return;
	}

	if (DetailIcon)
	{
		UTexture2D* IconTexture = State.Icon.LoadSynchronous();
		DetailIcon->SetBrushFromTexture(IconTexture, false);
		DetailIcon->SetVisibility(IconTexture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (DetailSkillNameText)
	{
		DetailSkillNameText->SetText(State.DisplayName);
	}
	if (DetailTierText)
	{
		const FString UnlockStr = State.bIsUnlocked
			? (State.bIsEquipped ? TEXT("当前已装备") : FString::Printf(TEXT("已解锁（Lv.%d）"), State.UnlockLevel))
			: FString::Printf(TEXT("未解锁（需人物 Lv.%d）"), State.UnlockLevel);
		DetailTierText->SetText(FText::FromString(UnlockStr));
	}
	if (DetailMetaText)
	{
		TArray<FString> Meta;
		Meta.Add(State.CooldownSeconds > 0.0f ? FString::Printf(TEXT("冷却 %g 秒"), State.CooldownSeconds) : TEXT("无冷却"));
		if (State.RageCost > 0) Meta.Add(FString::Printf(TEXT("消耗怒气 %d"), State.RageCost));
		if (State.StaminaCost > 0) Meta.Add(FString::Printf(TEXT("体力 %d"), State.StaminaCost));
		if (State.bMissingRequiredShield) Meta.Add(TEXT("需装备盾牌"));
		DetailMetaText->SetText(FText::FromString(FString::Join(Meta, TEXT("   ·   "))));
	}
	if (DetailDescText)
	{
		FString Desc = State.Description.ToString();
		const FString GeneralRunes = Subsystem->DescribeActiveGeneralWarRunes(State.SkillID);
		if (!GeneralRunes.IsEmpty())
		{
			Desc += FString::Printf(TEXT("   （生效首饰通用战纹：%s）"), *GeneralRunes);
		}
		DetailDescText->SetText(FText::FromString(Desc));
	}

	RefreshRuneStrip(State.SkillID);

	// 确认按钮状态判断：预览技能与预览符文都已解锁才可确认
	const bool bRuneUnlocked = PreviewRuneID.IsNone() || Subsystem->IsSkillRuneUnlocked(PreviewRuneID);
	const bool bCanAccept = State.bIsUnlocked && bRuneUnlocked;

	if (DetailCostText)
	{
		FString Req;
		if (!State.bIsUnlocked)
		{
			Req = FString::Printf(TEXT("人物升至 Lv.%d 自动解锁该技能（当前 Lv.%d）"), State.UnlockLevel, Subsystem->GetCharacterLevel());
		}
		else if (!bRuneUnlocked)
		{
			const USkillSystemConfigDataAsset* Config = Subsystem->GetConfig();
			const FWarRuneEntry* LockedRune = Config ? Config->FindSkillRune(PreviewRuneID) : nullptr;
			const int32 ReqLv = LockedRune ? FMath::Max(1, LockedRune->UnlockLevel) : 1;
			Req = FString::Printf(TEXT("人物升至 Lv.%d 自动解锁该符文（当前 Lv.%d）"), ReqLv, Subsystem->GetCharacterLevel());
		}
		DetailCostText->SetText(FText::FromString(Req));
		DetailCostText->SetVisibility(Req.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (DetailHintText)
	{
		FString Hint;
		if (bCanAccept)
		{
			const bool bWillSwitchSkill = (Subsystem->GetEquippedSkill(SelectedSlotIndex) != State.SkillID && Subsystem->GetEquippedSkill(SelectedSlotIndex) > 0);
			if (State.bMissingRequiredShield)
			{
				Hint = TEXT("提示：当前未装备盾牌，施放时需佩戴盾牌。");
			}
			else if (bWillSwitchSkill)
			{
				Hint = FString::Printf(TEXT("确认后装备至 [ %s ]（战斗中切换技能会触发一次冷却）。"), *SlotDisplayLabel(SelectedSlotIndex));
			}
		}
		DetailHintText->SetText(FText::FromString(Hint));
		DetailHintText->SetVisibility(Hint.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (DetailActionButton && DetailActionButtonText)
	{
		DetailActionButton->SetIsEnabled(bCanAccept);
		if (!State.bIsUnlocked)
		{
			DetailActionButtonText->SetText(FText::FromString(FString::Printf(TEXT("Lv.%d 解锁"), State.UnlockLevel)));
		}
		else if (!bRuneUnlocked)
		{
			DetailActionButtonText->SetText(FText::FromString(TEXT("符文未解锁")));
		}
		else
		{
			DetailActionButtonText->SetText(FText::FromString(TEXT("确认")));
		}
	}
}

void USkillScreenWidget::RefreshRuneStrip(int32 SkillID)
{
	if (RuneStripBox)
	{
		RuneStripBox->ClearChildren();
	}
	if (RuneListBox)
	{
		RuneListBox->ClearChildren();
	}
	SpawnedRuneCards.Reset();

	if (SkillID <= 0 || !Subsystem)
	{
		if (RuneDetailNameText) RuneDetailNameText->SetText(FText::GetEmpty());
		if (RuneDetailDescText) RuneDetailDescText->SetText(FText::GetEmpty());
		return;
	}

	const TArray<FSkillRuneViewState> RuneStates = Subsystem->BuildSkillRuneStates(SkillID);
	const bool bHasCustomRunes = RuneStates.Num() > 1;
	if (RuneSectionHeaderText)
	{
		RuneSectionHeaderText->SetText(FText::FromString(
			bHasCustomRunes ? TEXT("技能符文（选 1 个，首饰战纹可强化）") : TEXT("技能符文（当前技能暂未配置专属符文）")));
	}

	// 确保 PreviewRuneID 属于当前技能的选项列表
	bool bPreviewRuneInList = false;
	for (const FSkillRuneViewState& R : RuneStates)
	{
		if (R.RuneID == PreviewRuneID)
		{
			bPreviewRuneInList = true;
			break;
		}
	}
	if (!bHasExplicitPreviewRune || !bPreviewRuneInList)
	{
		PreviewRuneID = Subsystem->GetSelectedSkillRune(SkillID);
		bHasExplicitPreviewRune = true;
	}

	if (SkillRuneCardClass)
	{
		for (int32 i = 0; i < RuneStates.Num(); ++i)
		{
			const FSkillRuneViewState& R = RuneStates[i];
			USkillRuneCardWidget* Card = CreateWidget<USkillRuneCardWidget>(this, SkillRuneCardClass);
			if (!Card) continue;
			Card->SetRuneState(R, R.RuneID == PreviewRuneID);
			Card->OnRuneSelected.AddUniqueDynamic(this, &USkillScreenWidget::HandleRuneSelected);

			if (RuneStripBox)
			{
				if (UHorizontalBoxSlot* HS = RuneStripBox->AddChildToHorizontalBox(Card))
				{
					HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
					HS->SetVerticalAlignment(VAlign_Fill);
					HS->SetPadding(FMargin(0.0f, 0.0f, (i + 1 < RuneStates.Num()) ? 10.0f : 0.0f, 0.0f));
				}
			}
			else if (RuneListBox)
			{
				if (UVerticalBoxSlot* VS = RuneListBox->AddChildToVerticalBox(Card))
				{
					VS->SetHorizontalAlignment(HAlign_Fill);
					VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
				}
			}
			SpawnedRuneCards.Add(Card);
		}
	}

	RefreshRuneDetail(RuneStates);
}

void USkillScreenWidget::RefreshRuneDetail(const TArray<FSkillRuneViewState>& RuneStates)
{
	const FSkillRuneViewState* ActiveOpt = RuneStates.FindByPredicate([this](const FSkillRuneViewState& R)
	{
		return R.RuneID == PreviewRuneID;
	});
	if (!ActiveOpt && RuneStates.Num() > 0)
	{
		ActiveOpt = &RuneStates[0];
	}
	if (!ActiveOpt)
	{
		if (RuneDetailNameText) RuneDetailNameText->SetText(FText::GetEmpty());
		if (RuneDetailDescText) RuneDetailDescText->SetText(FText::GetEmpty());
		return;
	}

	if (RuneDetailNameText)
	{
		FString Title = ActiveOpt->DisplayName.ToString();
		if (ActiveOpt->bIsNoneOption)
		{
			Title += TEXT("   ·   原版效果");
		}
		else if (!ActiveOpt->bIsUnlocked)
		{
			Title += FString::Printf(TEXT("   ·   Lv.%d 解锁"), ActiveOpt->UnlockLevel);
		}
		else if (ActiveOpt->bIsEmpoweredByJewelry)
		{
			Title += TEXT("   ·   ★ 首饰战纹强化中");
		}
		else
		{
			Title += FString::Printf(TEXT("   ·   已解锁（Lv.%d）"), ActiveOpt->UnlockLevel);
		}
		RuneDetailNameText->SetText(FText::FromString(Title));
		RuneDetailNameText->SetColorAndOpacity(FSlateColor(
			ActiveOpt->bIsEmpoweredByJewelry ? FLinearColor(0.35f, 0.86f, 0.82f, 1.0f)
			: (ActiveOpt->bIsUnlocked ? FLinearColor(0.94f, 0.76f, 0.45f, 1.0f) : FLinearColor(0.55f, 0.62f, 0.64f, 1.0f))));
	}

	if (RuneDetailDescText)
	{
		FString FullDesc;
		const USkillSystemConfigDataAsset* Config = Subsystem ? Subsystem->GetConfig() : nullptr;
		const FWarRuneEntry* RawRune = (!ActiveOpt->bIsNoneOption && Config) ? Config->FindSkillRune(ActiveOpt->RuneID) : nullptr;
		if (RawRune)
		{
			FullDesc = RawRune->DescLv1.ToString();
			if (!RawRune->DescLv2.IsEmpty())
			{
				FullDesc += ActiveOpt->bIsEmpoweredByJewelry
					? FString::Printf(TEXT("\n★ 首饰强化已生效：%s"), *RawRune->DescLv2.ToString())
					: FString::Printf(TEXT("\n首饰战纹强化效果：%s"), *RawRune->DescLv2.ToString());
			}
		}
		else
		{
			FullDesc = ActiveOpt->Description.ToString();
		}
		RuneDetailDescText->SetText(FText::FromString(FullDesc));
	}
}

FString USkillScreenWidget::SlotDisplayLabel(int32 SlotIndex) const
{
	return Subsystem ? Subsystem->GetSlotKeyCapLabel(SlotIndex).ToString() : FString::Printf(TEXT("槽%d"), SlotIndex + 1);
}

void USkillScreenWidget::HandleProgressionChanged()
{
	RefreshAll();
}

void USkillScreenWidget::HandleOverviewSlotClicked(int32 SlotIndex)
{
	if (SlotIndex >= 0)
	{
		OpenSlotPicker(SlotIndex);
	}
}

void USkillScreenWidget::HandleBackClicked()
{
	ReturnToOverview();
}

void USkillScreenWidget::HandlePrevSlotClicked()
{
	const int32 NumSlots = Subsystem ? Subsystem->GetSlotCount() : 0;
	if (NumSlots > 0)
	{
		OpenSlotPicker((SelectedSlotIndex - 1 + NumSlots) % NumSlots);
	}
}

void USkillScreenWidget::HandleNextSlotClicked()
{
	const int32 NumSlots = Subsystem ? Subsystem->GetSlotCount() : 0;
	if (NumSlots > 0)
	{
		OpenSlotPicker((SelectedSlotIndex + 1) % NumSlots);
	}
}

void USkillScreenWidget::HandleSkillCardSelected(int32 SkillID)
{
	PreviewSkillID = SkillID;
	PreviewRuneID = Subsystem ? Subsystem->GetSelectedSkillRune(SkillID) : NAME_None;
	bHasExplicitPreviewRune = true;
	RefreshSkillStrip();
	RefreshDetailPanel();
}

void USkillScreenWidget::HandleRuneSelected(FName RuneID)
{
	PreviewRuneID = RuneID;
	bHasExplicitPreviewRune = true;
	RefreshDetailPanel();
}

void USkillScreenWidget::HandleAcceptClicked()
{
	if (!Subsystem || PreviewSkillID <= 0)
	{
		return;
	}
	if (!Subsystem->IsSkillUnlocked(PreviewSkillID))
	{
		return;
	}
	if (!PreviewRuneID.IsNone() && !Subsystem->IsSkillRuneUnlocked(PreviewRuneID))
	{
		return;
	}

	Subsystem->EquipSkillToSlot(SelectedSlotIndex, PreviewSkillID);
	Subsystem->SelectSkillRune(PreviewSkillID, PreviewRuneID);
	ReturnToOverview();
}

void USkillScreenWidget::HandleCloseClicked()
{
	if (Subsystem)
	{
		Subsystem->CloseSkillScreen();
	}
}
