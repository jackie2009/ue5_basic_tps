#include "CombatHUDSkillSlotWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"

void UCombatHUDSkillSlotWidget::SetKeyLabel(const FString& InKeyCap)
{
	if (KeyText)
	{
		KeyText->SetText(FText::FromString(InKeyCap));
	}
}

void UCombatHUDSkillSlotWidget::RefreshSlotDisplay(const TSoftObjectPtr<UTexture2D>& InIcon, bool bEquipped, bool bUsable)
{
	UMaterialInstanceDynamic* Material = SkillIcon ? SkillIcon->GetDynamicMaterial() : nullptr;
	if (!Material)
	{
		return;
	}

	if (DisplayedIcon != InIcon)
	{
		DisplayedIcon = InIcon;
		if (UTexture2D* Texture = DisplayedIcon.LoadSynchronous())
		{
			Material->SetTextureParameterValue(TEXT("Glyph"), Texture);
		}
	}
	Material->SetScalarParameterValue(TEXT("HasGlyph"), DisplayedIcon.IsValid() ? 1.0f : 0.0f);
	Material->SetScalarParameterValue(TEXT("Equipped"), bEquipped ? 1.0f : 0.0f);
	Material->SetScalarParameterValue(TEXT("Usable"), bUsable ? 1.0f : 0.0f);
}

void UCombatHUDSkillSlotWidget::UpdateResourceVisual(int32 RageCost, float CurrentRage, float CooldownFraction, float SecondsRemaining)
{
	if (UMaterialInstanceDynamic* Material = SkillIcon ? SkillIcon->GetDynamicMaterial() : nullptr)
	{
		const float RageFraction = RageCost > 0 ? FMath::Clamp(CurrentRage / RageCost, 0.0f, 1.0f) : 1.0f;
		Material->SetScalarParameterValue(TEXT("RageFraction"), RageFraction);
		Material->SetScalarParameterValue(TEXT("Cooldown"), CooldownFraction);
	}

	const int32 Seconds = FMath::CeilToInt(SecondsRemaining);
	if (CooldownText && Seconds != DisplayedSeconds)
	{
		DisplayedSeconds = Seconds;
		CooldownText->SetText(Seconds > 0 ? FText::AsNumber(Seconds) : FText::GetEmpty());
	}
}
