// Fill out your copyright notice in the Description page of Project Settings.

#include "MonsterCharacter.h"

#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Blueprint/AIBlueprintHelperLibrary.h"
#include "BrainComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "basic_tps/Core/Character/SkillComponent.h"
#include "basic_tps/Core/Data/CharacterDataComponent.h"
#include "basic_tps/Core/Data/MonsterDataComponent.h"
#include "basic_tps/Core/Loot/LootDropComponent.h"
#include "basic_tps/Core/TableData/MonsterBaseVo.h"
#include "basic_tps/Core/World/StageFlow.h"

#if WITH_EDITOR
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ComponentBoundEvent.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "Kismet2/BlueprintEditorUtils.h"
#endif

AMonsterCharacter::AMonsterCharacter()
{
	LootDropComp = CreateDefaultSubobject<ULootDropComponent>(TEXT("LootDropComp"));

	// 朝向由 UpdateFacingAndPendingAttack 按转身速度驱动，不跟随 AI 控制器（控制器朝向是瞬间对准焦点的）
	bUseControllerRotationYaw = false;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->bOrientRotationToMovement = false;
		Move->bUseControllerDesiredRotation = false;
	}
}

void AMonsterCharacter::BeginPlay()
{
	Super::BeginPlay();

	InitPos = GetActorLocation();
	ResetIdleTarget();

	if (bAttackingOnInit)
	{
		if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			SetAttackTarget(PlayerPawn);
		}
	}
}

void AMonsterCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RagdollTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void AMonsterCharacter::PreInitializeComponents()
{
	Super::PreInitializeComponents();
	CharacterDataComp->Faction = ECombatFaction::Monster;
	if (MonsterBaseID > 0)
	{
		MonsterDataComp = NewObject<UMonsterDataComponent>(this);
		MonsterDataComp->RegisterComponent();
	}
}

void AMonsterCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (MonsterBaseID > 0 && MonsterDataComp != nullptr)
	{
		MonsterDataComp->InitWithBaseID(MonsterBaseID);
	}
}

void AMonsterCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateFacingAndPendingAttack(DeltaTime);
}

void AMonsterCharacter::Attack_Implementation()
{
	if (AttackSkillID <= 0 || !SkillComp || !IsAlive())
	{
		return;
	}
	// 没有目标（测试或蓝图直接调用）：保持原来的立刻出手
	if (!GetAttackTargetActor())
	{
		SkillComp->UseSkill(AttackSkillID, 1);
		return;
	}
	// 有目标：先记下“要出手”，等转身对准目标、再随机延迟后才真正出手（见 UpdateFacingAndPendingAttack）
	if (!bPendingAttack)
	{
		bPendingAttack = true;
		PendingAttackElapsed = 0.0f;
		AttackReadyTime = -1.0;
	}
}

AActor* AMonsterCharacter::GetAttackTargetActor() const
{
	const UBlackboardComponent* BB = UAIBlueprintHelperLibrary::GetBlackboard(const_cast<AMonsterCharacter*>(this));
	AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TEXT("attackTarget"))) : nullptr;
	if (const ACombatCharacter* CombatTarget = Cast<ACombatCharacter>(Target))
	{
		if (!CombatTarget->IsAlive())
		{
			return nullptr;
		}
	}
	return IsValid(Target) ? Target : nullptr;
}

bool AMonsterCharacter::IsFacingLocked() const
{
	const USkeletalMeshComponent* MeshComp = GetMesh();
	const UAnimInstance* AnimInst = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	return AnimInst && AnimInst->IsAnyMontagePlaying();
}

void AMonsterCharacter::InterruptAttack()
{
	CancelPendingAttack();
	USkeletalMeshComponent* MeshComp = GetMesh();
	UAnimInstance* AnimInst = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	if (!AnimInst)
	{
		return;
	}
	TArray<UAnimMontage*> ToStop;
	for (const FAnimMontageInstance* Inst : AnimInst->MontageInstances)
	{
		if (Inst && Inst->IsActive() && Inst->Montage && Inst->Montage != HitMontage && Inst->Montage != DeathMontage)
		{
			ToStop.AddUnique(Inst->Montage);
		}
	}
	for (UAnimMontage* Montage : ToStop)
	{
		AnimInst->Montage_Stop(0.15f, Montage);
	}
}

void AMonsterCharacter::CancelPendingAttack()
{
	bPendingAttack = false;
	PendingAttackElapsed = 0.0f;
	AttackReadyTime = -1.0;
}

void AMonsterCharacter::UpdateFacingAndPendingAttack(float DeltaTime)
{
	if (!IsAlive())
	{
		CancelPendingAttack();
		return;
	}

	AActor* Target = GetAttackTargetActor();
	const bool bLocked = IsFacingLocked();

	// 1. 转身：有目标朝目标转，没目标朝移动方向转；出招、受击期间锁定
	FVector Dir = FVector::ZeroVector;
	if (!bLocked && TurnRateDegPerSec > 0.0f)
	{
		if (Target)
		{
			Dir = Target->GetActorLocation() - GetActorLocation();
		}
		else if (GetVelocity().SizeSquared2D() > 100.0f)
		{
			Dir = GetVelocity();
		}
		Dir.Z = 0.0f;
	}
	if (Dir.IsNearlyZero())
	{
		TurnSpeed = 0.0f;
	}
	else
	{
		// 带惯性：角速度按加速度变化，快对准时按“刚好停住”的速度提前减速，不会瞬间转身也不会来回摆
		const FRotator Current = GetActorRotation();
		const float Delta = FMath::FindDeltaAngleDegrees(Current.Yaw, Dir.Rotation().Yaw);
		const float Accel = TurnAcceleration > 0.0f ? TurnAcceleration : UE_BIG_NUMBER;
		const float StopSpeed = FMath::Sqrt(2.0f * Accel * FMath::Abs(Delta));
		const float Desired = FMath::Sign(Delta) * FMath::Min(TurnRateDegPerSec, StopSpeed);
		TurnSpeed = FMath::FInterpConstantTo(TurnSpeed, Desired, DeltaTime, Accel);
		float Step = TurnSpeed * DeltaTime;
		if (FMath::Abs(Step) >= FMath::Abs(Delta) && Step * Delta >= 0.0f)
		{
			Step = Delta;
			TurnSpeed = 0.0f;
		}
		SetActorRotation(FRotator(Current.Pitch, Current.Yaw + Step, Current.Roll));
	}

	// 2. 等待出手：对准目标 → 随机延迟 → 出手（出手后蒙太奇播放期间朝向锁定，这就是破绽）
	if (!bPendingAttack)
	{
		return;
	}
	PendingAttackElapsed += DeltaTime;
	if (!Target || PendingAttackElapsed > PendingAttackTimeout
		|| FVector::Dist2D(Target->GetActorLocation(), GetActorLocation()) > PendingAttackMaxDistance)
	{
		CancelPendingAttack();
		return;
	}
	if (bLocked)
	{
		AttackReadyTime = -1.0;
		return;
	}

	const FVector ToTarget = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	const float AngleDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Forward, ToTarget), -1.0f, 1.0f)));
	if (AngleDeg > AttackFacingTolerance)
	{
		AttackReadyTime = -1.0;
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (AttackReadyTime < 0.0)
	{
		AttackReadyTime = Now + FMath::FRandRange(AttackDelayMin, FMath::Max(AttackDelayMin, AttackDelayMax));
		return;
	}
	if (Now >= AttackReadyTime)
	{
		CancelPendingAttack();
		SkillComp->UseSkill(AttackSkillID, 1);
	}
}

bool AMonsterCharacter::IsAttackFromBehind(const AActor* Attacker) const
{
	if (!IsValid(Attacker) || BackstabAngle <= 0.0f)
	{
		return false;
	}
	const FVector ToAttacker = (Attacker->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (ToAttacker.IsNearlyZero())
	{
		return false;
	}
	// 背后扇形总角度 BackstabAngle：攻击者方向与身后方向的夹角 ≤ BackstabAngle / 2
	const float CosLimit = FMath::Cos(FMath::DegreesToRadians(BackstabAngle * 0.5f));
	return FVector::DotProduct(-GetActorForwardVector().GetSafeNormal2D(), ToAttacker) >= CosLimit;
}

void AMonsterCharacter::ResetIdleTarget_Implementation()
{
	UBlackboardComponent* BB = UAIBlueprintHelperLibrary::GetBlackboard(this);
	if (!BB)
	{
		return;
	}

	FVector RandomLocation = InitPos;
	if (IdlePatrolRadius > 0.0f)
	{
		UNavigationSystemV1::K2_GetRandomReachablePointInRadius(this, InitPos, RandomLocation, IdlePatrolRadius);
	}
	BB->SetValueAsVector(TEXT("IdleTargetPos"), RandomLocation);
}

void AMonsterCharacter::SetAttackTarget(AActor* NewTarget)
{
	if (!IsValid(NewTarget))
	{
		return;
	}
	if (UBlackboardComponent* BB = UAIBlueprintHelperLibrary::GetBlackboard(this))
	{
		BB->SetValueAsObject(TEXT("attackTarget"), NewTarget);
	}
}

void AMonsterCharacter::PlayMonsterHurtFeedback(bool bHitReact)
{
	if (!IsAlive())
	{
		return;
	}

	if (bEnableAggroOnHurt)
	{
		if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			SetAttackTarget(PlayerPawn);
		}
	}

	if (!bHitReact)
	{
		return;
	}

	if (HitSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, HitSound, GetActorLocation());
	}

	if (HitMontage)
	{
		if (USkeletalMeshComponent* SkelMesh = GetMesh())
		{
			if (UAnimInstance* AnimInst = SkelMesh->GetAnimInstance())
			{
				AnimInst->Montage_Play(HitMontage);
			}
		}
	}
}

void AMonsterCharacter::PlayMonsterDeathFeedback()
{
	if (AAIController* AIC = Cast<AAIController>(GetController()))
	{
		if (UBrainComponent* Brain = AIC->GetBrainComponent())
		{
			Brain->StopLogic(TEXT("Dead"));
		}
	}

	if (DeathMontage)
	{
		if (USkeletalMeshComponent* SkelMesh = GetMesh())
		{
			if (UAnimInstance* AnimInst = SkelMesh->GetAnimInstance())
			{
				AnimInst->Montage_Play(DeathMontage);
			}
		}
	}

	if (DeathSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DeathSound, GetActorLocation());
	}

	if (bEnableRagdollOnDeath)
	{
		if (UWorld* World = GetWorld())
		{
			if (RagdollDelaySeconds > KINDA_SMALL_NUMBER)
			{
				World->GetTimerManager().SetTimer(RagdollTimerHandle, this, &AMonsterCharacter::TriggerDeathRagdoll, RagdollDelaySeconds, false);
			}
			else
			{
				TriggerDeathRagdoll();
			}
		}
	}
	else if (bDropWeaponsOnDeath)
	{
		DropWeaponsOnDeath(150.0f, TEXT("DropOnDeath"));
	}
}

void AMonsterCharacter::TriggerDeathRagdoll()
{
	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		SkelMesh->SetSimulatePhysics(true);

		if (RagdollImpulseStrength > 0.0f)
		{
			FVector PushDir = -GetActorForwardVector();
			if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0))
			{
				FVector Away = GetActorLocation() - PlayerPawn->GetActorLocation();
				Away.Z = 0.0f;
				if (!Away.IsNearlyZero())
				{
					PushDir = Away.GetSafeNormal();
				}
			}
			const FVector Impulse = (PushDir + FVector(0.0f, 0.0f, 0.35f)).GetSafeNormal() * RagdollImpulseStrength;
			SkelMesh->AddImpulse(Impulse, NAME_None, true);
		}
	}

	if (bDropWeaponsOnDeath)
	{
		DropWeaponsOnDeath(150.0f, TEXT("DropOnDeath"));
	}
}

void AMonsterCharacter::SelfOnHurt(float Damage, FVector HitLocation, bool bHitReact)
{
	PlayMonsterHurtFeedback(bHitReact);
	Super::SelfOnHurt(Damage, HitLocation, bHitReact);
}

void AMonsterCharacter::SelfOnDead()
{
	PlayMonsterDeathFeedback();
	Super::SelfOnDead();

	// Boss 死亡 → 原地出现去下一关（最后一关为回营地）的传送门
	if (CharacterDataComp && CharacterDataComp->bIsBoss)
	{
		UStageFlowSettings::HandleBossKilled(this);
	}
}

int32 AMonsterCharacter::ConsumeKillSkillExp()
{
	if (bKillSkillExpGranted)
	{
		return 0;
	}
	bKillSkillExpGranted = true;
	// 最后一关的 Boss 不给技能经验（之后回营地就清空了）
	if (CharacterDataComp && CharacterDataComp->bIsBoss && !UStageFlowSettings::BossGivesSkillExp(this))
	{
		return 0;
	}
	if (IsValid(MonsterDataComp) && MonsterDataComp->baseVo)
	{
		return FMath::Max(0, MonsterDataComp->baseVo->Exp);
	}
	return 0;
}

#if WITH_EDITOR
static void CollectReachableGraphNodes(UEdGraphNode* StartNode, TSet<UEdGraphNode*>& OutNodes)
{
	if (!StartNode || OutNodes.Contains(StartNode))
	{
		return;
	}
	OutNodes.Add(StartNode);
	for (UEdGraphPin* Pin : StartNode->Pins)
	{
		if (!Pin)
		{
			continue;
		}
		for (UEdGraphPin* LinkedPin : Pin->LinkedTo)
		{
			if (LinkedPin && LinkedPin->GetOwningNode())
			{
				CollectReachableGraphNodes(LinkedPin->GetOwningNode(), OutNodes);
			}
		}
	}
}
#endif

bool AMonsterCharacter::PruneMonsterBaseBlueprint(UBlueprint* MonsterBaseBP)
{
#if WITH_EDITOR
	if (!IsValid(MonsterBaseBP))
	{
		return false;
	}

	MonsterBaseBP->Modify();

	// 1. 从 EventGraph 中只保留：
	//    - Event OnHurt 链（IsAlive -> NewHUD.wbp_character -> Spawn BP_DamagePopUp；断开后面硬编码的 HitSound / HitMontage，由 C++ PlayMonsterHurtFeedback 统一驱动）
	//    - AIPerception OnTargetPerceptionUpdated 链（Cast HeroCharacter -> 设置 attackTarget）
	//    其余重复的 ReceiveBeginPlay / Attack / ResetIdleTarget / OnDead 节点全部移除（改由 AMonsterCharacter C++ 统一驱动）
	for (UEdGraph* Graph : MonsterBaseBP->UbergraphPages)
	{
		if (!Graph)
		{
			continue;
		}
		Graph->Modify();

		// 找到 SpawnActor(BP_DamagePopUp) 节点，断开其 then 引脚（后面是旧的硬编码 PlaySoundAtLocation -> PlayMontage_Hit）
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (!Node)
			{
				continue;
			}
			if (Node->GetClass()->GetName().Contains(TEXT("SpawnActorFromClass")))
			{
				for (UEdGraphPin* Pin : Node->Pins)
				{
					if (Pin && Pin->Direction == EGPD_Output && Pin->PinName == TEXT("then"))
					{
						Pin->BreakAllPinLinks();
					}
				}
			}
		}

		// 找到 OnHurt 事件节点与 AIPerception 绑定事件节点，只保留从它们可达的子图
		TSet<UEdGraphNode*> KeepNodes;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (!Node)
			{
				continue;
			}
			if (UK2Node_Event* Ev = Cast<UK2Node_Event>(Node))
			{
				const FName EvName = Ev->EventReference.GetMemberName();
				if (EvName == TEXT("OnHurt"))
				{
					CollectReachableGraphNodes(Node, KeepNodes);
				}
			}
			if (UK2Node_ComponentBoundEvent* BoundEv = Cast<UK2Node_ComponentBoundEvent>(Node))
			{
				if (BoundEv->DelegatePropertyName.ToString().Contains(TEXT("Perception")))
				{
					CollectReachableGraphNodes(Node, KeepNodes);
				}
			}
		}

		// 收集并移除不在 KeepNodes 里的所有旧节点（OnDead/Attack/ResetIdleTarget/BeginPlay/硬编码HitSound与HitMontage）
		TArray<UEdGraphNode*> ToRemove;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (Node && !KeepNodes.Contains(Node))
			{
				ToRemove.Add(Node);
			}
		}
		for (UEdGraphNode* OldNode : ToRemove)
		{
			OldNode->BreakAllNodeLinks();
			Graph->RemoveNode(OldNode);
		}
	}

	// 2. 移除 BP_MonsterBase 上旧的重复蓝图变量 initPos / AttackingOnInit（已升级为 C++ 属性 InitPos / bAttackingOnInit）
	MonsterBaseBP->NewVariables.RemoveAll([](const FBPVariableDescription& Var)
	{
		return Var.VarName == TEXT("initPos") || Var.VarName == TEXT("AttackingOnInit");
	});

	// 3. 移除 BP_MonsterBase 上可能从 SkeletonLight 复制过来的 StaticMeshComponent（保留 AIPerception）
	if (USimpleConstructionScript* SCS = MonsterBaseBP->SimpleConstructionScript)
	{
		TArray<USCS_Node*> NodesToDelete;
		for (USCS_Node* Node : SCS->GetAllNodes())
		{
			if (Node && Node->ComponentClass && Node->ComponentClass->IsChildOf(UStaticMeshComponent::StaticClass()))
			{
				NodesToDelete.Add(Node);
			}
		}
		for (USCS_Node* Node : NodesToDelete)
		{
			SCS->RemoveNodeAndPromoteChildren(Node);
		}
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(MonsterBaseBP);
	return true;
#else
	return false;
#endif
}

bool AMonsterCharacter::DisableLegacyDamagePopUpInMonsterBase(UBlueprint* MonsterBaseBP)
{
#if WITH_EDITOR
	if (!IsValid(MonsterBaseBP))
	{
		return false;
	}

	bool bModified = false;
	MonsterBaseBP->Modify();

	for (UEdGraph* Graph : MonsterBaseBP->UbergraphPages)
	{
		if (!Graph)
		{
			continue;
		}
		Graph->Modify();

		TArray<UEdGraphNode*> SpawnNodesToRemove;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (!Node || !Node->GetClass()->GetName().Contains(TEXT("SpawnActorFromClass")))
			{
				continue;
			}
			for (UEdGraphPin* Pin : Node->Pins)
			{
				if (Pin && (Pin->PinName == TEXT("Class") || Pin->PinName == TEXT("ActorClass")) &&
					Pin->DefaultObject && Pin->DefaultObject->GetName().Contains(TEXT("BP_DamagePopUp")))
				{
					SpawnNodesToRemove.Add(Node);
					break;
				}
			}
		}

		for (UEdGraphNode* Node : SpawnNodesToRemove)
		{
			Node->BreakAllNodeLinks();
			Graph->RemoveNode(Node);
			bModified = true;
		}
	}

	if (bModified)
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(MonsterBaseBP);
	}
	return bModified;
#else
	return false;
#endif
}

bool AMonsterCharacter::CleanupMonsterChildBlueprint(UBlueprint* ChildBP)
{
#if WITH_EDITOR
	if (!IsValid(ChildBP))
	{
		return false;
	}

	ChildBP->Modify();

	// 1. 清空子类重复拷贝的 EventGraph 节点（全部逻辑已上移至 BP_MonsterBase + AMonsterCharacter）
	for (UEdGraph* Graph : ChildBP->UbergraphPages)
	{
		if (!Graph)
		{
			continue;
		}
		Graph->Modify();
		TArray<UEdGraphNode*> AllNodes = Graph->Nodes;
		for (UEdGraphNode* Node : AllNodes)
		{
			if (Node)
			{
				Node->BreakAllNodeLinks();
				Graph->RemoveNode(Node);
			}
		}
	}

	// 2. 清理子类重复的蓝图变量 initPos / AttackingOnInit
	ChildBP->NewVariables.RemoveAll([](const FBPVariableDescription& Var)
	{
		return Var.VarName == TEXT("initPos") || Var.VarName == TEXT("AttackingOnInit");
	});

	// 3. 清理子类重复的 AIPerception 组件（现在由 BP_MonsterBase 统一提供）
	if (USimpleConstructionScript* SCS = ChildBP->SimpleConstructionScript)
	{
		TArray<USCS_Node*> NodesToDelete;
		for (USCS_Node* Node : SCS->GetAllNodes())
		{
			if (Node && Node->ComponentClass && Node->ComponentClass->GetName().Contains(TEXT("AIPerception")))
			{
				NodesToDelete.Add(Node);
			}
		}
		for (USCS_Node* Node : NodesToDelete)
		{
			SCS->RemoveNodeAndPromoteChildren(Node);
		}
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(ChildBP);
	return true;
#else
	return false;
#endif
}

int32 AMonsterCharacter::RebindBTTaskToMonsterBase(UBlueprint* BTTaskBP)
{
#if WITH_EDITOR
	if (!IsValid(BTTaskBP))
	{
		return 0;
	}

	int32 ReboundCount = 0;
	TArray<UEdGraph*> AllGraphs;
	BTTaskBP->GetAllGraphs(AllGraphs);

	for (UEdGraph* Graph : AllGraphs)
	{
		if (!Graph)
		{
			continue;
		}
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			UK2Node_CallFunction* CallNode = Cast<UK2Node_CallFunction>(Node);
			if (!CallNode)
			{
				continue;
			}
			const FName FuncName = CallNode->FunctionReference.GetMemberName();
			if (FuncName == TEXT("Attack") || FuncName == TEXT("ResetIdleTarget"))
			{
				BTTaskBP->Modify();
				Graph->Modify();
				CallNode->Modify();
				CallNode->FunctionReference.SetExternalMember(FuncName, AMonsterCharacter::StaticClass());
				CallNode->ReconstructNode();
				++ReboundCount;
			}
		}
	}

	if (ReboundCount > 0)
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BTTaskBP);
	}
	return ReboundCount;
#else
	return 0;
#endif
}
