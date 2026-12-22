#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "basic_tps/Core/SkillSystem/SkillSystemTypes.h"
#include "SkillRuneCardWidget.generated.h"

class UBorder;
class UButton;
class UImage;
class UTextBlock;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSkillRuneSelected, FName, RuneID);

/** WBP_SkillRuneCard 是符文横排中的一格，包含两侧连线、图标和可点击的名称。 */
UCLASS(Abstract)
class BASIC_TPS_API USkillRuneCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category = "SkillRuneCard")
	FOnSkillRuneSelected OnRuneSelected;

	void SetRuneState(const FSkillRuneViewState& InState, bool bInPreviewSelected, int32 Index, int32 Count, int32 ActiveIndex);

	FName GetRuneID() const { return CachedRuneID; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	UFUNCTION()
	void HandleSelectClicked();

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> LeftArm;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> RightArm;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> Stem;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> SelectButton;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> CardBorder;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> RuneImage;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> RuneHalo;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> RuneMark;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> RuneGlyphText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> RuneNameText;

	FName CachedRuneID;
};
