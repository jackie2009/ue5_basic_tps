#include "DeathDialogWidget.h"

#include "Components/Button.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

#include "basic_tps/Core/ItemSystem/UI/Subsystem/ItemSystemUISubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "basic_tps/Core/SkillSystem/SkillSystemSettings.h"

void UDeathDialogWidget::NativeConstruct()
{
	Super::NativeConstruct();

	bReturningToCamp = false;
	FadeElapsed = 0.0f;
	SetRenderOpacity(FadeInDuration > KINDA_SMALL_NUMBER ? 0.0f : 1.0f);

	APlayerController* PC = GetOwningPlayer();
	if (ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr)
	{
		if (UItemSystemUISubsystem* InvSub = LP->GetSubsystem<UItemSystemUISubsystem>())
		{
			if (InvSub->IsInventoryOpen())
			{
				InvSub->CloseInventory();
			}
		}
		if (USkillProgressionSubsystem* SkillSub = LP->GetSubsystem<USkillProgressionSubsystem>())
		{
			if (SkillSub->IsPickScreenOpen())
			{
				SkillSub->ClosePickScreen();
			}
			if (SkillSub->IsSkillScreenOpen())
			{
				SkillSub->CloseSkillScreen();
			}
		}
	}

	if (IsValid(ReturnToCampButton))
	{
		ReturnToCampButton->SetIsEnabled(true);
		ReturnToCampButton->OnClicked.RemoveDynamic(this, &UDeathDialogWidget::HandleReturnToCampClicked);
		ReturnToCampButton->OnClicked.AddDynamic(this, &UDeathDialogWidget::HandleReturnToCampClicked);
	}

	if (PC)
	{
		FInputModeUIOnly InputMode;
		if (IsValid(ReturnToCampButton))
		{
			InputMode.SetWidgetToFocus(ReturnToCampButton->TakeWidget());
		}
		else
		{
			InputMode.SetWidgetToFocus(TakeWidget());
		}
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(InputMode);
		PC->SetShowMouseCursor(true);
		PC->SetIgnoreLookInput(true);
		PC->SetIgnoreMoveInput(true);
	}
}

void UDeathDialogWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (FadeInDuration > KINDA_SMALL_NUMBER && FadeElapsed < FadeInDuration)
	{
		FadeElapsed = FMath::Min(FadeInDuration, FadeElapsed + FMath::Clamp(InDeltaTime, 0.0f, 0.05f));
		const float Alpha = FMath::Clamp(FadeElapsed / FadeInDuration, 0.0f, 1.0f);
		SetRenderOpacity(FMath::SmoothStep(0.0f, 1.0f, Alpha));
	}
}

void UDeathDialogWidget::HandleReturnToCampClicked()
{
	ReturnToCamp();
}

void UDeathDialogWidget::ReturnToCamp()
{
	if (bReturningToCamp)
	{
		return;
	}

	TSoftObjectPtr<UWorld> CampMap = TargetCampLevel;
	if (CampMap.IsNull())
	{
		if (const USkillSystemSettings* Settings = GetDefault<USkillSystemSettings>())
		{
			CampMap = Settings->CampLevel;
		}
	}
	if (CampMap.IsNull())
	{
		UE_LOG(LogTemp, Error, TEXT("[DeathDialog] TargetCampLevel 未配置且 SkillSystemSettings.CampLevel 为空"));
		return;
	}

	bReturningToCamp = true;
	if (IsValid(ReturnToCampButton))
	{
		ReturnToCampButton->SetIsEnabled(false);
	}

	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->SetIgnoreLookInput(false);
		PC->SetIgnoreMoveInput(false);
		PC->SetShowMouseCursor(false);
		PC->SetInputMode(FInputModeGameOnly());
	}

	UGameplayStatics::OpenLevelBySoftObjectPtr(this, CampMap);
}
