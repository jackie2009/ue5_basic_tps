#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HeroStaminaComponent.generated.h"

class AHeroCharacter;
class UCameraComponent;

/**
 * 英雄轻量体力与 Shift 短按闪避 / 长按冲刺组件（参考《雾锁王国》手感）：
 * - 独立封装体力值、回复延迟、耗尽保护、Shift 长短按判定与冲刺动态 FOV；
 * - 闪避与冲刺共用体力，满体力时自动隐藏人物身旁的绿色体力圈。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class BASIC_TPS_API UHeroStaminaComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHeroStaminaComponent();

	/** 最大体力 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stamina", meta = (ClampMin = "10.0"))
	float MaxStamina = 100.0f;

	/** 单次闪避消耗体力（100 满体力可连续闪避 3 次） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stamina", meta = (ClampMin = "1.0"))
	float DodgeStaminaCost = 33.0f;

	/** 冲刺每秒消耗体力（满体力可连续冲刺约 7 秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stamina", meta = (ClampMin = "1.0"))
	float SprintDrainPerSec = 14.0f;

	/** 停止消耗后的体力回复延迟（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stamina", meta = (ClampMin = "0.0"))
	float RegenDelay = 0.85f;

	/** 每秒体力回复速度（不含回复延迟，空体力约 5.3 秒回满） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stamina", meta = (ClampMin = "1.0"))
	float RegenPerSec = 19.0f;

	/** 体力耗尽后需回复至此数值才解除力竭状态，避免 0 体力反复鬼畜启停 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stamina", meta = (ClampMin = "0.0"))
	float ExhaustedRecoverThreshold = 20.0f;

	/** 长按 Shift 判定为冲刺的时间阈值（秒）；小于该时长松开则触发闪避 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint", meta = (ClampMin = "0.05", ClampMax = "0.5"))
	float HoldSprintThreshold = 0.18f;

	/** 冲刺移速倍率（450 × 1.55 ≈ 698 cm/s） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint", meta = (ClampMin = "1.0", ClampMax = "2.5"))
	float SprintSpeedScale = 1.55f;

	/** 冲刺时的额外镜头 FOV 增量（度） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Camera", meta = (ClampMin = "0.0", ClampMax = "25.0"))
	float SprintFovBonus = 8.0f;

	/** 冲刺 FOV 平滑过渡速度 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Camera", meta = (ClampMin = "1.0"))
	float SprintFovInterpSpeed = 6.5f;

	/** 按下 Shift（由 BP_Hero IA_Sidestep Started 调用） */
	UFUNCTION(BlueprintCallable, Category = "Stamina")
	void HandleShiftPressed();

	/** 松开 Shift（由 BP_Hero IA_Sidestep Completed 调用）。返回 true 表示短按，应触发闪避。 */
	UFUNCTION(BlueprintCallable, Category = "Stamina")
	bool HandleShiftReleased();

	/** 输入被取消（由 BP_Hero IA_Sidestep Canceled 调用），停止冲刺且不触发闪避。 */
	UFUNCTION(BlueprintCallable, Category = "Stamina")
	void HandleShiftCanceled();

	/** 当前体力是否足够闪避 */
	UFUNCTION(BlueprintPure, Category = "Stamina")
	bool CanDodge() const;

	/** 扣除单次闪避体力；若扣除后耗尽则进入力竭保护 */
	UFUNCTION(BlueprintCallable, Category = "Stamina")
	bool ConsumeDodgeStamina();

	/** 是否正处于冲刺状态 */
	UFUNCTION(BlueprintPure, Category = "Stamina")
	bool IsSprinting() const { return bSprinting; }

	/** 供 BP_Hero Move 乘到 MaxWalkSpeed 的移速倍率 */
	UFUNCTION(BlueprintPure, Category = "Stamina")
	float GetMoveSpeedScale() const { return bSprinting ? SprintSpeedScale : 1.0f; }

	/** 当前体力值与百分比（0～1） */
	UFUNCTION(BlueprintPure, Category = "Stamina")
	float GetCurrentStamina() const { return CurrentStamina; }

	UFUNCTION(BlueprintPure, Category = "Stamina")
	float GetStaminaPercent() const;

	/** 是否满体力（用于自动隐藏体力圈） */
	UFUNCTION(BlueprintPure, Category = "Stamina")
	bool IsFull() const { return CurrentStamina >= MaxStamina - 0.1f; }

	/** 是否处于力竭回复期 */
	UFUNCTION(BlueprintPure, Category = "Stamina")
	bool IsExhausted() const { return bExhausted; }

	/** 立即回满体力（重生/回营） */
	UFUNCTION(BlueprintCallable, Category = "Stamina")
	void RefillFull();

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool CanHeroSprintNow(const AHeroCharacter* Hero) const;
	UCameraComponent* ResolveFollowCamera(const AHeroCharacter* Hero);
	void UpdateSprintCameraFov(const AHeroCharacter* Hero, float DeltaTime);

	float CurrentStamina = 100.0f;
	double LastConsumeTime = -100.0;
	double ShiftPressTime = -100.0;
	bool bShiftHeld = false;
	bool bShiftUsedForSprint = false;
	bool bSprinting = false;
	bool bExhausted = false;

	TWeakObjectPtr<UCameraComponent> CachedCamera;
	float BaseCameraFov = -1.0f;
};
