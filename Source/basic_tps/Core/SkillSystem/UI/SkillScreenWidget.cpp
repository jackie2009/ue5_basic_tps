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

	if (DetailActionButton)
	{
		DetailActionButton->OnClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleDetailActionClicked);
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
		DetailActionButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandleDetailActionClicked);
	}
	if (CloseButton)
	{
		CloseButton->OnClicked.RemoveDynamic(this, &USkillScreenWidget::HandleCloseClicked);
	}
	Super::NativeDestruct();
}

void USkillScreenWidget::SelectSlot(int32 NewSlotIndex)
{
	SelectedSlotIndex = NewSlotIndex;
	SelectedSkillID = 0;
	RefreshAll();
}

void USkillScreenWidget::RefreshAll()
{
	if (!Subsystem)
	{
		return;
	}
	const int32 NumSlots = Subsystem->GetSlotCount();
	if (SelectedSlotIndex != FixedNormalAttackTabIndex && NumSlots > 0)
	{
		SelectedSlotIndex = FMath::Clamp(SelectedSlotIndex, 0, NumSlots - 1);
	}
	RefreshHeader();
	RefreshSlotTabs();
	RefreshSkillList();
	RefreshDetailPanel();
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
			? FString::Printf(TEXT("角色等级   Lv.%d  MAX"), CurrentLevel)
			: FString::Printf(TEXT("角色等级   Lv.%d"), CurrentLevel);
		AvailablePointsText->SetText(FText::FromString(LvText));
	}
	if (TotalExpText)
	{
		const FString ExpLine = bMaxLv
			? FString::Printf(TEXT("已达满级          累计经验   %lld"), TotalExp)
			: FString::Printf(TEXT("升级经验   %d  /  %d          累计经验   %lld"), CurExp, ReqExp, TotalExp);
		TotalExpText->SetText(FText::FromString(ExpLine));
	}
	if (ExpProgressBar)
	{
		ExpProgressBar->SetPercent(Pct);
	}
	if (FooterHintText)
	{
		FooterHintText->SetText(FText::FromString(
			TEXT("人物升级自动解锁技能与技能符文，同槽技能和符文可随时自由切换（战斗中切换技能会触发自身冷却）。\n佩戴戒指和项链可获得首饰战纹：强化指定技能符文，或提供跨技能通用效果。")));
	}
}

void USkillScreenWidget::RefreshSlotTabs()
{
	if (!SlotTabsBox || !SkillSlotTabClass)
	{
		return;
	}

	// 上方一排 5 格：固定左键普攻 + 配置表中的 4 个主动技能槽（右键 / Q / E / R）
	const int32 NumConfigSlots = Subsystem->GetSlotCount();
	const int32 TotalTabs = 1 + NumConfigSlots;
	if (SpawnedSlotTabs.Num() != TotalTabs)
	{
		SlotTabsBox->ClearChildren();
		SpawnedSlotTabs.Reset();
		for (int32 TabIdx = 0; TabIdx < TotalTabs; ++TabIdx)
		{
			USkillSlotTabWidget* Tab = CreateWidget<USkillSlotTabWidget>(this, SkillSlotTabClass);
			if (!Tab) continue;
			Tab->SlotIndex = (TabIdx == 0) ? FixedNormalAttackTabIndex : (TabIdx - 1);
			Tab->OnTabClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleSlotTabClicked);
			if (UHorizontalBoxSlot* HS = SlotTabsBox->AddChildToHorizontalBox(Tab))
			{
				HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
				HS->SetPadding(FMargin(0.0f, 0.0f, (TabIdx + 1 < TotalTabs) ? 8.0f : 0.0f, 0.0f));
			}
			SpawnedSlotTabs.Add(Tab);
		}
	}

	if (SpawnedSlotTabs.IsValidIndex(0) && SpawnedSlotTabs[0])
	{
		SpawnedSlotTabs[0]->RefreshDisplay(
			FixedNormalAttackTabIndex,
			FText::FromString(TEXT("左键")),
			FText::FromString(TEXT("普攻")),
			TEXT("普通攻击"),
			1, 1,
			SelectedSlotIndex == FixedNormalAttackTabIndex,
			FString(),
			true);
	}

	for (int32 SlotIdx = 0; SlotIdx < NumConfigSlots; ++SlotIdx)
	{
		const int32 TabIdx = SlotIdx + 1;
		if (!SpawnedSlotTabs.IsValidIndex(TabIdx) || !SpawnedSlotTabs[TabIdx]) continue;

		const FText KeyCap = Subsystem->GetSlotKeyCapLabel(SlotIdx);
		const FText Title = Subsystem->GetSlotTitle(SlotIdx);
		const FString EquippedName = Subsystem->GetEquippedSkillDisplayName(SlotIdx);
		const FString RuneName = Subsystem->GetEquippedSlotRuneDisplayName(SlotIdx);
		int32 UnlockedCount = 0;
		int32 TotalCount = 0;
		Subsystem->GetSlotUnlockCount(SlotIdx, UnlockedCount, TotalCount);
		SpawnedSlotTabs[TabIdx]->RefreshDisplay(
			SlotIdx, KeyCap, Title, EquippedName, UnlockedCount, TotalCount,
			SelectedSlotIndex == SlotIdx, RuneName, false);
	}
}

void USkillScreenWidget::RefreshSkillList()
{
	if (!SkillListBox)
	{
		return;
	}

	SkillListBox->ClearChildren();
	SpawnedCards.Reset();

	if (SelectedSlotIndex == FixedNormalAttackTabIndex)
	{
		if (SelectedSlotHeaderText)
		{
			SelectedSlotHeaderText->SetText(FText::FromString(TEXT("普攻    /    左键（固定）")));
		}
		SelectedSkillID = 0;
		return;
	}

	if (SelectedSlotHeaderText)
	{
		const FString SlotTitle = Subsystem->GetSlotTitle(SelectedSlotIndex).ToString();
		SelectedSlotHeaderText->SetText(FText::FromString(FString::Printf(TEXT("%s    /    %s"), *SlotTitle, *SlotDisplayLabel(SelectedSlotIndex))));
	}

	const TArray<FSkillNodeViewState> States = Subsystem->BuildSlotSkillStates(SelectedSlotIndex);
	if (States.Num() == 0)
	{
		SelectedSkillID = 0;
		return;
	}

	bool bSelectedValid = false;
	for (const FSkillNodeViewState& S : States)
	{
		if (S.SkillID == SelectedSkillID)
		{
			bSelectedValid = true;
			break;
		}
	}
	if (!bSelectedValid)
	{
		const int32 EquippedID = Subsystem->GetEquippedSkill(SelectedSlotIndex);
		SelectedSkillID = (EquippedID > 0) ? EquippedID : States[0].SkillID;
	}

	if (!SkillNodeCardClass)
	{
		return;
	}

	for (const FSkillNodeViewState& S : States)
	{
		USkillNodeCardWidget* Card = CreateWidget<USkillNodeCardWidget>(this, SkillNodeCardClass);
		if (!Card) continue;
		Card->SetSkillState(S, S.SkillID == SelectedSkillID);
		Card->OnCardSelected.AddUniqueDynamic(this, &USkillScreenWidget::HandleSkillCardSelected);
		Card->OnCardActionClicked.AddUniqueDynamic(this, &USkillScreenWidget::HandleSkillCardAction);
		if (UVerticalBoxSlot* VS = SkillListBox->AddChildToVerticalBox(Card))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
		}
		SpawnedCards.Add(Card);
	}
}

void USkillScreenWidget::RefreshDetailPanel()
{
	if (SelectedSlotIndex == FixedNormalAttackTabIndex)
	{
		if (DetailIcon) DetailIcon->SetVisibility(ESlateVisibility::Collapsed);
		if (DetailSkillNameText) DetailSkillNameText->SetText(FText::FromString(TEXT("普通攻击")));
		if (DetailTierText)      DetailTierText->SetText(FText::FromString(TEXT("固定技能  ·  左键")));
		if (DetailMetaText)      DetailMetaText->SetText(FText::FromString(TEXT("冷却   无            怒气   命中产怒            体力   10")));
		if (DetailDescText)      DetailDescText->SetText(FText::FromString(TEXT("挥动主手武器攻击前方敌人，享受体力区伤害倍率，有效命中敌人积累怒气。固定绑定在左键，不可替换。")));
		if (DetailCostText)      DetailCostText->SetText(FText::GetEmpty());
		if (DetailHintText)      DetailHintText->SetText(FText::FromString(TEXT("左键普攻无符文槽位；可提升体质扩大正常区体力容量。")));
		if (DetailActionButton)  DetailActionButton->SetIsEnabled(false);
		if (DetailActionButtonText) DetailActionButtonText->SetText(FText::FromString(TEXT("固定已装备")));
		RefreshRuneList(0);
		return;
	}

	FSkillNodeViewState State;
	if (SelectedSkillID <= 0 || !Subsystem->BuildSkillViewState(SelectedSkillID, State))
	{
		if (DetailIcon) DetailIcon->SetVisibility(ESlateVisibility::Collapsed);
		if (DetailSkillNameText) DetailSkillNameText->SetText(FText::FromString(TEXT("未选择技能")));
		if (DetailTierText)      DetailTierText->SetText(FText::GetEmpty());
		if (DetailMetaText)      DetailMetaText->SetText(FText::GetEmpty());
		if (DetailDescText)      DetailDescText->SetText(FText::FromString(TEXT("请在左侧选择一个技能查看详情与符文。")));
		if (DetailCostText)      DetailCostText->SetText(FText::GetEmpty());
		if (DetailHintText)      DetailHintText->SetText(FText::GetEmpty());
		if (DetailActionButton)  DetailActionButton->SetIsEnabled(false);
		if (DetailActionButtonText) DetailActionButtonText->SetText(FText::FromString(TEXT("—")));
		RefreshRuneList(0);
		return;
	}

	const FString SlotLabel = SlotDisplayLabel(State.SlotIndex);
	if (DetailIcon)
	{
		UTexture2D* IconTexture = State.Icon.LoadSynchronous();
		DetailIcon->SetBrushFromTexture(IconTexture, false);
		DetailIcon->SetVisibility(IconTexture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (DetailSkillNameText) DetailSkillNameText->SetText(State.DisplayName);
	if (DetailTierText)
	{
		FString Status = State.bIsUnlocked
			? FString::Printf(TEXT("已解锁（Lv.%d）"), State.UnlockLevel)
			: FString::Printf(TEXT("未解锁（需人物 Lv.%d）"), State.UnlockLevel);
		if (State.bIsUnlocked && !State.SelectedRuneName.IsEmpty())
		{
			Status += FString::Printf(TEXT("   ·   当前符文：%s%s"),
				*State.SelectedRuneName,
				State.bSelectedRuneEmpowered ? TEXT(" [首饰强化]") : TEXT(""));
		}
		DetailTierText->SetText(FText::FromString(Status));
	}
	if (DetailMetaText)
	{
		const FString Cooldown = State.CooldownSeconds > 0.f
			? FString::Printf(TEXT("%g 秒"), State.CooldownSeconds)
			: FString(TEXT("无"));
		DetailMetaText->SetText(FText::FromString(FString::Printf(
			TEXT("冷却   %s            怒气   %d            体力   %d"), *Cooldown, State.RageCost, State.StaminaCost)));
	}
	if (DetailDescText)
	{
		FString Desc = State.Description.ToString();
		const FString GeneralRunes = Subsystem->DescribeActiveGeneralWarRunes(State.SkillID);
		if (!GeneralRunes.IsEmpty())
		{
			Desc += FString::Printf(TEXT("\n\n生效首饰通用战纹：%s"), *GeneralRunes);
		}
		DetailDescText->SetText(FText::FromString(Desc));
	}
	if (DetailCostText)
	{
		const FString Req = !State.bIsUnlocked
			? FString::Printf(TEXT("人物升至 Lv.%d 自动解锁（当前 Lv.%d）"), State.UnlockLevel, Subsystem->GetCharacterLevel())
			: FString();
		DetailCostText->SetText(FText::FromString(Req));
	}
	if (DetailHintText)
	{
		FString Hint;
		if (State.bIsUnlocked)
		{
			if (State.bMissingRequiredShield) Hint = TEXT("需装备盾牌才能施放。");
			else if (State.bIsEquipped) Hint = FString::Printf(TEXT("按 %s 施放  ·  可在上方选择技能符文"), *SlotLabel);
			else Hint = FString::Printf(TEXT("点击下方按钮装备至 %s（战斗中切换会触发冷却）。"), *SlotLabel);
		}
		DetailHintText->SetText(FText::FromString(Hint));
	}

	if (DetailActionButton && DetailActionButtonText)
	{
		if (State.bIsEquipped)
		{
			DetailActionButtonText->SetText(FText::FromString(TEXT("已装备")));
			DetailActionButton->SetIsEnabled(false);
		}
		else if (State.bIsUnlocked)
		{
			DetailActionButtonText->SetText(FText::FromString(FString::Printf(TEXT("装备至   %s"), *SlotLabel)));
			DetailActionButton->SetIsEnabled(true);
		}
		else
		{
			DetailActionButtonText->SetText(FText::FromString(FString::Printf(TEXT("Lv.%d 解锁"), State.UnlockLevel)));
			DetailActionButton->SetIsEnabled(false);
		}
	}

	RefreshRuneList(State.SkillID);
}

void USkillScreenWidget::RefreshRuneList(int32 SkillID)
{
	if (!RuneListBox)
	{
		return;
	}
	RuneListBox->ClearChildren();
	SpawnedRuneCards.Reset();

	if (SkillID <= 0 || !Subsystem)
	{
		if (RuneSectionHeaderText)
		{
			RuneSectionHeaderText->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	const TArray<FSkillRuneViewState> RuneStates = Subsystem->BuildSkillRuneStates(SkillID);
	const bool bHasRunes = RuneStates.Num() > 1; // 除首项“无符文”外还有专属符文
	if (RuneSectionHeaderText)
	{
		RuneSectionHeaderText->SetVisibility(ESlateVisibility::HitTestInvisible);
		RuneSectionHeaderText->SetText(FText::FromString(
			bHasRunes ? TEXT("技能符文（选 1 个，首饰战纹可强化）") : TEXT("技能符文（当前技能暂无可用符文）")));
	}

	if (!SkillRuneCardClass || !bHasRunes)
	{
		return;
	}

	for (const FSkillRuneViewState& RuneState : RuneStates)
	{
		USkillRuneCardWidget* Card = CreateWidget<USkillRuneCardWidget>(this, SkillRuneCardClass);
		if (!Card) continue;
		Card->SetRuneState(RuneState);
		Card->OnRuneSelected.AddUniqueDynamic(this, &USkillScreenWidget::HandleRuneSelected);
		if (UVerticalBoxSlot* VS = RuneListBox->AddChildToVerticalBox(Card))
		{
			VS->SetHorizontalAlignment(HAlign_Fill);
			VS->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
		}
		SpawnedRuneCards.Add(Card);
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

void USkillScreenWidget::HandleSlotTabClicked(int32 SlotIndex)
{
	SelectSlot(SlotIndex);
}

void USkillScreenWidget::HandleSkillCardSelected(int32 SkillID)
{
	SelectedSkillID = SkillID;
	RefreshSkillList();
	RefreshDetailPanel();
}

void USkillScreenWidget::HandleSkillCardAction(int32 SkillID)
{
	if (!Subsystem || SkillID <= 0 || SelectedSlotIndex == FixedNormalAttackTabIndex)
	{
		return;
	}
	SelectedSkillID = SkillID;
	if (Subsystem->IsSkillUnlocked(SkillID))
	{
		Subsystem->EquipSkillToSlot(SelectedSlotIndex, SkillID);
	}
}

void USkillScreenWidget::HandleRuneSelected(FName RuneID)
{
	if (!Subsystem || SelectedSkillID <= 0)
	{
		return;
	}
	Subsystem->SelectSkillRune(SelectedSkillID, RuneID);
}

void USkillScreenWidget::HandleDetailActionClicked()
{
	HandleSkillCardAction(SelectedSkillID);
}

void USkillScreenWidget::HandleCloseClicked()
{
	if (Subsystem)
	{
		Subsystem->CloseSkillScreen();
	}
}
