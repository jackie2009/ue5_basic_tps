#include "SkillSlotTabWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"

namespace SkillSlotCardStyle
{
	const FLinearColor Gold(0.94f, 0.76f, 0.45f, 1.0f);
	const FLinearColor Parchment(0.91f, 0.924f, 0.88f, 1.0f);
	const FLinearColor Jade(0.336f, 0.822f, 0.79f, 1.0f);
	const FLinearColor Muted(0.45f, 0.54f, 0.56f, 1.0f);
	const FLinearColor CardUnlockedBg(0.065f, 0.115f, 0.130f, 0.92f);
	const FLinearColor CardLockedBg(0.045f, 0.068f, 0.078f, 0.72f);
	const FLinearColor CardFixedBg(0.055f, 0.095f, 0.108f, 0.82f);
	const FLinearColor IconRimUnlocked(0.76f, 0.65f, 0.38f, 0.42f);
	const FLinearColor IconRimLocked(0.36f, 0.44f, 0.46f, 0.20f);
}

void USkillSlotTabWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (SelectButton)
	{
		SelectButton->OnClicked.AddUniqueDynamic(this, &USkillSlotTabWidget::HandleClicked);
	}
}

void USkillSlotTabWidget::NativeDestruct()
{
	if (SelectButton)
	{
		SelectButton->OnClicked.RemoveDynamic(this, &USkillSlotTabWidget::HandleClicked);
	}
	Super::NativeDestruct();
}

void USkillSlotTabWidget::HandleClicked()
{
	OnTabClicked.Broadcast(SlotIndex);
}

void USkillSlotTabWidget::RefreshOverviewCard(int32 InSlotIndex, const FText& InKeyCap, const FText& InSlotTitle,
	const FString& InEquippedName, const TSoftObjectPtr<UTexture2D>& InIcon,
	const FString& InEquippedRuneName, bool bInRuneEmpowered,
	int32 InUnlockedCount, int32 InTotalCount, int32 InNextUnlockLevel, bool bInFixedSlot)
{
	SlotIndex = InSlotIndex;
	const bool bHasSkill = !InEquippedName.IsEmpty();

	if (RootBorder)
	{
		RootBorder->SetBrushColor(bInFixedSlot
			? SkillSlotCardStyle::CardFixedBg
			: (bHasSkill ? SkillSlotCardStyle::CardUnlockedBg : SkillSlotCardStyle::CardLockedBg));
	}
	if (SelectButton)
	{
		// 固定普攻不跳进选技页；4 个主动槽随时可点击（即使当前未解锁，也能进去预览技能与解锁等级）
		SelectButton->SetVisibility(bInFixedSlot ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Visible);
	}
	if (KeyCapText)
	{
		KeyCapText->SetText(InKeyCap);
		KeyCapText->SetColorAndOpacity(FSlateColor(bHasSkill || bInFixedSlot ? SkillSlotCardStyle::Gold : SkillSlotCardStyle::Muted));
	}
	if (SlotTitleText)
	{
		SlotTitleText->SetText(InSlotTitle);
		SlotTitleText->SetColorAndOpacity(FSlateColor(SkillSlotCardStyle::Muted));
	}

	UTexture2D* LoadedIcon = InIcon.IsNull() ? nullptr : InIcon.LoadSynchronous();
	if (IconBorder)
	{
		IconBorder->SetBrushColor(bHasSkill ? SkillSlotCardStyle::IconRimUnlocked : SkillSlotCardStyle::IconRimLocked);
	}
	if (IconImage)
	{
		if (LoadedIcon)
		{
			IconImage->SetBrushFromTexture(LoadedIcon, false);
			IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
			IconImage->SetColorAndOpacity(bHasSkill ? FLinearColor::White : FLinearColor(0.49f, 0.59f, 0.64f, 0.67f));
		}
		else
		{
			IconImage->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	if (IconFallbackText)
	{
		if (LoadedIcon)
		{
			IconFallbackText->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			const FString Glyph = bHasSkill ? InEquippedName.Left(1) : InSlotTitle.ToString().Left(1);
			IconFallbackText->SetText(FText::FromString(Glyph.IsEmpty() ? TEXT("技") : Glyph));
			IconFallbackText->SetColorAndOpacity(FSlateColor(bHasSkill ? SkillSlotCardStyle::Gold : SkillSlotCardStyle::Muted));
			IconFallbackText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}

	if (EquippedSkillText)
	{
		if (bHasSkill)
		{
			EquippedSkillText->SetText(FText::FromString(InEquippedName));
			EquippedSkillText->SetColorAndOpacity(FSlateColor(SkillSlotCardStyle::Parchment));
		}
		else
		{
			EquippedSkillText->SetText(FText::FromString(FString::Printf(TEXT("Lv.%d 解锁"), InNextUnlockLevel)));
			EquippedSkillText->SetColorAndOpacity(FSlateColor(SkillSlotCardStyle::Muted));
		}
	}

	if (UnlockCountText)
	{
		if (bInFixedSlot)
		{
			UnlockCountText->SetText(FText::FromString(TEXT("命中产生怒气")));
			UnlockCountText->SetColorAndOpacity(FSlateColor(SkillSlotCardStyle::Muted));
		}
		else if (!bHasSkill)
		{
			UnlockCountText->SetText(FText::FromString(TEXT("可预览技能与符文")));
			UnlockCountText->SetColorAndOpacity(FSlateColor(SkillSlotCardStyle::Muted));
		}
		else if (!InEquippedRuneName.IsEmpty())
		{
			const FString RuneLine = bInRuneEmpowered
				? FString::Printf(TEXT("%s   ·   强化"), *InEquippedRuneName)
				: FString::Printf(TEXT("符文   %s"), *InEquippedRuneName);
			UnlockCountText->SetText(FText::FromString(RuneLine));
			UnlockCountText->SetColorAndOpacity(FSlateColor(bInRuneEmpowered ? SkillSlotCardStyle::Jade : SkillSlotCardStyle::Gold));
		}
		else
		{
			UnlockCountText->SetText(FText::FromString(TEXT("无符文")));
			UnlockCountText->SetColorAndOpacity(FSlateColor(SkillSlotCardStyle::Muted));
		}
	}

	if (ChangeHintText)
	{
		if (bInFixedSlot)
		{
			ChangeHintText->SetText(FText::FromString(TEXT("固定")));
			ChangeHintText->SetColorAndOpacity(FSlateColor(SkillSlotCardStyle::Muted));
		}
		else
		{
			ChangeHintText->SetText(FText::FromString(FString::Printf(TEXT("%d / %d   ›"), InUnlockedCount, InTotalCount)));
			ChangeHintText->SetColorAndOpacity(FSlateColor(bHasSkill ? SkillSlotCardStyle::Gold : SkillSlotCardStyle::Muted));
		}
	}
}
