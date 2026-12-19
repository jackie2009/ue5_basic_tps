#include "BuffComponent.h"

#include "AIController.h"
#include "HeroCharacter.h"
#include "basic_tps/Core/SkillSystem/SkillProgressionSubsystem.h"
#include "BrainComponent.h"
#include "CombatCharacter.h"
#include "CombatComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Data/ICalBaseAttributes.h"
#include "basic_tps/Core/Effect/BuffLogicBase.h"
 
#include "Perception/AIPerceptionComponent.h"


UBuffComponent::UBuffComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    // 每帧 Tick：既处理 Buff 到期/周期，也在 CharacterMovement 之前把 ActionSpeed 同步到 MaxWalkSpeed（避免被蓝图每帧移动输入覆盖）
    PrimaryComponentTick.TickInterval = 0.0f;
    FMemory::Memzero(LastAppliedBuffDeltas, sizeof(LastAppliedBuffDeltas));
}

bool UBuffComponent::HasCombatEffect(bool bHarmful) const
{
    for (const auto& Effect : BuffList)
    {
        if (!IsValid(Effect)) continue;
        const auto Kind = Effect->Disposition;
        if (bHarmful ? Kind == EBuffDisposition::Harmful :
            (Kind == EBuffDisposition::Beneficial || Kind == EBuffDisposition::Shield)) return true;
    }
    return false;
}

void UBuffComponent::AddBuff(UBuffLogicBase *NewBuff) {
    if (bIsOwnerDead)return;
    if (IsValid(NewBuff->EffectRole)==false)return;
    if (NewBuff->Duration <=0)return;
    const auto Kind = NewBuff->Disposition;
    if (Kind != EBuffDisposition::Neutral && Cast<AHeroCharacter>(NewBuff->FromRole))
    {
        if (const auto* Progress = USkillProgressionSubsystem::GetForActor(NewBuff->FromRole))
        {
            if (Kind == EBuffDisposition::Harmful)
            {
                NewBuff->Duration *= 1.f + Progress->EquippedBonus(TEXT("DebuffDurationPercent")) / 100.f;
            }
            else if (NewBuff->FromRole == NewBuff->EffectRole)
            {
                NewBuff->Duration *= 1.f + Progress->EquippedBonus(TEXT("BoonDurationPercent")) / 100.f;
                if (Kind == EBuffDisposition::Shield)
                {
                    NewBuff->Value = FMath::RoundToInt(NewBuff->Value * (1.f + Progress->EquippedBonus(TEXT("ShieldCapacityPercent")) / 100.f));
                }
            }
        }
    }
    NewBuff->Owner=NewBuff->EffectRole;
    NewBuff->OwnerBuff=this;
   

    // 1. 初始化时间
    auto StartTime = GetWorld()->GetTimeSeconds();
    NewBuff->NextEffectTime = StartTime + IntervalTickSeconds;
    NewBuff->DieTime = (NewBuff->Duration > 0) ? (StartTime + NewBuff->Duration) : MAX_FLT;

    // 2. 同组覆盖逻辑  
    for (int32 i = BuffList.Num() - 1; i >= 0; --i) {
        if (BuffList[i]->GetClass() == NewBuff->GetClass()) {
            if (NewBuff->BuffAddMode== EBuffAddMode::Replace )
            {
                RemoveBuff(i);
            }else
            {
                switch (NewBuff->BuffAddMode)
                {
                case EBuffAddMode::AddValue:
                    BuffList[i]->Value+=NewBuff->Value;
                    if (NewBuff->Duration > 0)BuffList[i]->DieTime= NewBuff->DieTime;
                    break;
                case EBuffAddMode::AddTime:
                    BuffList[i]->DieTime+=NewBuff->Duration;
                   
                        break;
                case EBuffAddMode::CustomAddFunc:
                    BuffList[i]->CustomMergeBuff(NewBuff);
                    break;
                default:
                    break;
                }
                CalBuffAttributes();
                return;
            }
        }
    }
   

    //创建特效
    auto Res = NewBuff->buffEffectRes;
    if (Res)
    {
 
        UClass* BuffEffectClass =Res.Get();
        if (IsValid(BuffEffectClass))
        {
            UWorld* World = GetWorld();
            FTransform SpawnTransform = FTransform::Identity;
            auto NewEffectActor = World->SpawnActorDeferred<AActor>(BuffEffectClass, SpawnTransform, GetOwner());
            if (NewEffectActor)
            {
                // 在这里可以设置 Actor 的属性 (因为是 Deferred 延迟生成)
                // NewEffectActor->SetSomeValue(100);
                NewEffectActor->FinishSpawning(SpawnTransform);
                NewBuff->View=NewEffectActor;
            }
            
        }
    
    }
    if (IsValid(NewBuff->FromRole))
    {
        NewBuff->FromRole->BuffComp->RegisterActor(NewBuff->GetClass(), Character);
    }

    //因为 是传值 所以需要最后 Add到数组
    BuffList.Add(NewBuff);
  
    // TODO: 这里触发特效 MagicRoot::CreateEffect
    CalBuffAttributes();
}
 
  

 

void UBuffComponent::BeginPlay()
{
    Super::BeginPlay();
    if (IsValid(Character))
    {
        Character->OnCharacterDeath.AddUObject(this,&UBuffComponent::HandleOwnerDeath);
        if (UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
        {
            MoveComp->AddTickPrerequisiteComponent(this);
            CachedBaseMaxWalkSpeed = MoveComp->MaxWalkSpeed;
            LastWrittenMaxWalkSpeed = MoveComp->MaxWalkSpeed;
            LastAppliedMoveSpeedScale = 1.0f;
            bMoveSpeedInitialized = true;
        }
    }
}

float UBuffComponent::MultiplyActionSpeed(float Multiplier)
{
    ActionSpeed *= FMath::Max(0.0f, Multiplier);
    return ActionSpeed;
}

float UBuffComponent::ApplyActionSlow(float SlowRatio)
{
    const float SpeedFactor = FMath::Clamp(1.0f - SlowRatio, 0.0f, 1.0f);
    ActionSpeed *= SpeedFactor;
    return ActionSpeed;
}

float UBuffComponent::GetEffectiveActionSpeed() const
{
    if (!(bIsMovementAllowed && bIsAttackAllowed))
    {
        return 0.0f;
    }
    return FMath::Clamp(ActionSpeed, MinActionSpeed, MaxActionSpeed);
}

float UBuffComponent::MultiplyMoveSpeed(float Multiplier)
{
    MoveSpeedMultiplier *= FMath::Max(0.0f, Multiplier);
    return MoveSpeedMultiplier;
}

float UBuffComponent::GetEffectiveMoveSpeedScale() const
{
    if (!bIsMovementAllowed)
    {
        return 0.0f;
    }
    return FMath::Clamp(ActionSpeed * MoveSpeedMultiplier, 0.0f, MaxActionSpeed);
}

// ---------------- 周期性 Tick (处理 DoT) ----------------

void UBuffComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) {
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    if (bIsOwnerDead)return;
    float CurrentTime = GetWorld()->GetTimeSeconds();

    for (int32 i = BuffList.Num() - 1; i >= 0; --i) {
        if (!BuffList.IsValidIndex(i)) continue;
        UBuffLogicBase* Buff = BuffList[i];

        // 周期作用：每 1.5 秒一次（IntervalTickSeconds），按固定节拍补齐，到期前该作用的次数一次不少（持续 6 秒 = 4 次）。
        // 作用期间自己受到的伤害（灼烧每跳等持续伤害）不播受击动作
        if (Buff->bIntervalTick) {
            const float LastTickTime = FMath::Min(CurrentTime, Buff->DieTime + 1e-3f);
            UCombatComponent* OwnerCombat = Character ? Character->CombatComp.Get() : nullptr;
            while (Buff->NextEffectTime <= LastTickTime) {
                Buff->NextEffectTime += IntervalTickSeconds;
                if (OwnerCombat) ++OwnerCombat->NoHitReactDepth;
                Buff->OnIntervalTick();
                if (OwnerCombat) --OwnerCombat->NoHitReactDepth;
                if (bIsOwnerDead) return;  // 死亡跳出
                if (!BuffList.IsValidIndex(i) || BuffList[i] != Buff) break;  // 蓝图里把自己移除了
            }
            if (!BuffList.IsValidIndex(i) || BuffList[i] != Buff) continue;
        }

        // 过期移除
        if (CurrentTime > Buff->DieTime) {
            RemoveBuff(i);
        }
    }

    // 若当前处于变速/定身状态，同步一次移速缩放，兼容外部蓝图（如疾跑/切换步速）动态修改 MaxWalkSpeed
    const float DesiredMoveScale = GetEffectiveMoveSpeedScale();
    if (!FMath::IsNearlyEqual(LastAppliedMoveSpeedScale, 1.0f) || !FMath::IsNearlyEqual(DesiredMoveScale, 1.0f))
    {
        SyncMovementSpeedScale(DesiredMoveScale);
    }
}



void UBuffComponent::RemoveBuff(UBuffLogicBase *BuffLogic, bool bReplaceMode)
{
    // UE5 的 TArray::Find 可以代替 IndexOf
    int32 Index = BuffList.Find(BuffLogic);
    if (Index == -1) 
    {
        return;
    }
    RemoveBuff(Index,bReplaceMode);

   
}

UBuffLogicBase* UBuffComponent::GetBuff(TSubclassOf<UBuffLogicBase> BuffClass)
{
    for (int32 i = BuffList.Num() - 1; i >= 0; --i) {
        if (BuffList[i]->GetClass()== BuffClass) {
            return BuffList[i];
        }
    }
    return nullptr;
}
int32 UBuffComponent::GetBuffValue(TSubclassOf<UBuffLogicBase> BuffClass)
{
    auto Buff = GetBuff(BuffClass);
    if (IsValid(Buff)) {return Buff->Value;}
    return 0;
}
void UBuffComponent::RemoveBuff(int32 Index, bool bReplaceMode)
{
    if (BuffList.IsValidIndex(Index)==false) return;

    auto Buff = BuffList[Index];
    TryDestroyBuffView(Buff);
    
   if ( IsValid(Buff->FromRole))
    Buff->FromRole->BuffComp->UnregisterActor(Buff->GetClass(),  Character);
   

    // 从数组中移除
    BuffList.RemoveAt(Index);

  
    // 事件分发 (假设你使用的是 UE 的 Delegate 或自定义事件系统)
    // 这里演示全局事件分发的写法
    //  if (UEventDispatcher* Dispatcher = UEventDispatcher::Get())
    //   {
    //     Dispatcher->DispatchEvent(EGameEvents::OnBuffRemove, GetOwner(), BuffVo, bReplaceMode);
    // }

    CalBuffAttributes();
}
void UBuffComponent::RemoveAllBuffs()
{
    // 遍历当前的 Buff 列表并发送移除事件
    for (UBuffLogicBase *BuffLogic : BuffList)
    {
        TryDestroyBuffView(BuffLogic);
       // if (UEventDispatcher* Dispatcher = UEventDispatcher::Get())
       // {
            // replaceMode 在全部移除时通常为 false
         //   Dispatcher->DispatchEvent(EGameEvents::OnBuffRemove, GetOwner(), BuffVo, false);
        //}
    }

    // 清空整个 TArray
    BuffList.Empty();
    CalBuffAttributes();
    
}

 

void UBuffComponent::TryDestroyBuffView(UBuffLogicBase *BuffLogic)
{
    if (BuffLogic->View)
    {
        if (BuffLogic->View && !BuffLogic->View->IsPendingKillPending()) 
        {
           BuffLogic->View->Destroy();
          BuffLogic->View=nullptr;
        }
    }
}


void UBuffComponent::CalBuffAttributes()
{
    auto* BaseDataComp = GetOwner() ? GetOwner()->FindComponentByClass<UCharacterDataComponent>() : nullptr;
    if (BaseDataComp==nullptr) return;
    bIsAttackAllowed = true;
    bIsMovementAllowed = true;
    ActionSpeed = 1.0f;
    MoveSpeedMultiplier = 1.0f;

    // 先撤销上一轮由 Buff::ApplyAttributesModify 叠加的属性增量，确保 Buff 移除后属性完整还原、不重复叠加
    for (int32 i = 0; i < AttributeEnum::MAX; ++i)
    {
        if (LastAppliedBuffDeltas[i] != 0)
        {
            BaseDataComp->Attributes[i] -= LastAppliedBuffDeltas[i];
            LastAppliedBuffDeltas[i] = 0;
        }
    }

    // 假设接口定义类名为 UICalBaseAttributes
    IICalBaseAttributes* CalcInterface = GetOwner()->FindComponentByInterface<IICalBaseAttributes>();

    if (CalcInterface)
    {
        CalcInterface->CalBaseAttributes();
    }

    int32 PreBuffAttributes[AttributeEnum::MAX];
    FMemory::Memcpy(PreBuffAttributes, BaseDataComp->Attributes, sizeof(PreBuffAttributes));

    for (auto Item : BuffList)
    {
        if (IsValid(Item))
        {
            Item->ApplyAttributesModify();
        }
    }

    for (int32 i = 0; i < AttributeEnum::MAX; ++i)
    {
        LastAppliedBuffDeltas[i] = BaseDataComp->Attributes[i] - PreBuffAttributes[i];
    }
    if (BaseDataComp->GetCurrentHP() > BaseDataComp->GetMaxHP())
    {
        BaseDataComp->SetCurrentHP(BaseDataComp->GetMaxHP());
    }

    ActionSpeed = FMath::Clamp(ActionSpeed, MinActionSpeed, MaxActionSpeed);

    const bool bHardStopped = !(bIsMovementAllowed && bIsAttackAllowed);
    AAIController* AI = IsValid(Character) ? Cast<AAIController>(Character->GetController()) : nullptr;
    if (bHardStopped)
    {
        if (AI && !bAIStoppedByBuff)
        {
            AI->StopMovement();
            if (AI->GetBrainComponent())
            {
                AI->GetBrainComponent()->StopLogic("buff");
            }
        }
        bAIStoppedByBuff = true;
    }
    else
    {
        if (AI && bAIStoppedByBuff)
        {
            if (AI->GetBrainComponent())
            {
                AI->GetBrainComponent()->RestartLogic();
            }
        }
        bAIStoppedByBuff = false;
    }

    SyncCharacterActionSpeed();
}

void UBuffComponent::SyncCharacterActionSpeed()
{
    if (!IsValid(Character))
    {
        return;
    }

    const float EffectiveAnimRate = GetEffectiveActionSpeed();
    if (USkeletalMeshComponent* SkelMesh = Character->GetMesh())
    {
        SkelMesh->GlobalAnimRateScale = EffectiveAnimRate;
    }

    const float TargetMoveScale = GetEffectiveMoveSpeedScale();
    SyncMovementSpeedScale(TargetMoveScale);
}

void UBuffComponent::SyncMovementSpeedScale(float TargetScale)
{
    if (!IsValid(Character))
    {
        return;
    }

    UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement();
    if (!MoveComp)
    {
        return;
    }

    if (!bMoveSpeedInitialized)
    {
        CachedBaseMaxWalkSpeed = MoveComp->MaxWalkSpeed;
        LastWrittenMaxWalkSpeed = MoveComp->MaxWalkSpeed;
        LastAppliedMoveSpeedScale = 1.0f;
        bMoveSpeedInitialized = true;
    }
    else if (!FMath::IsNearlyEqual(MoveComp->MaxWalkSpeed, LastWrittenMaxWalkSpeed, 0.5f))
    {
        // 外部（如疾跑/步态切换）更新了基础移动速度，刷新未缩放基线
        CachedBaseMaxWalkSpeed = MoveComp->MaxWalkSpeed;
    }

    const float NewMaxWalkSpeed = CachedBaseMaxWalkSpeed * TargetScale;
    MoveComp->MaxWalkSpeed = NewMaxWalkSpeed;
    LastWrittenMaxWalkSpeed = NewMaxWalkSpeed;
    LastAppliedMoveSpeedScale = TargetScale;
}
void UBuffComponent::HandleOwnerDeath(ACombatCharacter* Victim)
{
    // 逻辑：清除所有 Buff，停止 Tick
 
    bIsOwnerDead=true;
    RemoveAllBuffs();
    SetComponentTickEnabled(false);
}

void UBuffComponent::BroadcastOnTakeDamage( FCombatResult& Result)
{
     TempCombatResult=Result;
    TArray<TObjectPtr<UBuffLogicBase>> Snapshot = BuffList;
    // 内部统一管理遍历，可以方便地添加性能监控（Profiling）
    for (auto& Buff : Snapshot)
    {
        if (Buff)
        {
            
            Buff->OnTakeDamage();
        }
    }
   
    // 执行清空：直接赋值一个默认构造的结构体
    TempCombatResult = FCombatResult();
}

void UBuffComponent::ProcessDamageHooks(FCombatResult& InResult,
    FCombatResult (UBuffLogicBase::*Hook)(const FCombatResult&))
{
    // Buff 回调可以移除自身或其他 Buff；新加的 Buff 从下一阶段起生效。
    const double CurrentTime = GetWorld()->GetTimeSeconds();
    const TArray<TObjectPtr<UBuffLogicBase>> Snapshot = BuffList;
    for (int32 Index = Snapshot.Num() - 1; Index >= 0; --Index)
    {
        UBuffLogicBase* Buff = Snapshot[Index];
        if (IsValid(Buff) && BuffList.Contains(Buff) && Buff->bModifyDamageProcess && CurrentTime < Buff->DieTime)
        {
            InResult = (Buff->*Hook)(InResult);
        }
    }
}

void UBuffComponent::PreDamageProcess(FCombatResult& InResult)
{
    ProcessDamageHooks(InResult, &UBuffLogicBase::PreDamageProcess);
}

void UBuffComponent::AdjustFinalDamage(FCombatResult& InResult)
{
    ProcessDamageHooks(InResult, &UBuffLogicBase::AdjustFinalDamage);
}

void UBuffComponent::PostDamageProcess(FCombatResult& InResult)
{
    ProcessDamageHooks(InResult, &UBuffLogicBase::PostDamageProcess);
}

 void UBuffComponent::RegisterActor(TSubclassOf<UBuffLogicBase> BuffClass, ACombatCharacter* Target)
{
    RegisteredActors.FindOrAdd(BuffClass).Members.Add(Target);
}

 void UBuffComponent::UnregisterActor(TSubclassOf<UBuffLogicBase> BuffClass, ACombatCharacter* Target)
{
    if (FBuffCharacterGroup* Group = RegisteredActors.Find(BuffClass))
    {
        Group->Members.Remove(Target);
        // 如果该组空了，可以考虑清理掉 Key 节省内存
        if (Group->Members.Num() == 0) { RegisteredActors.Remove(BuffClass); }
    }
}

 TSet<ACombatCharacter*> UBuffComponent::GetActorsByBuff(TSubclassOf<UBuffLogicBase> BuffClass)
{
     auto rst= TSet< ACombatCharacter*>();
    if (auto* Group = RegisteredActors.Find(BuffClass))
    {
        for (auto Actor : Group->Members)
        {
            if (IsValid(Actor)&&Actor->IsAlive())
            {
                rst.Add(Actor);
            }
            
        }
        
    }
    return rst;
 
}
