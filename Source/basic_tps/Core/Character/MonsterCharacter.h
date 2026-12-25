// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "CombatCharacter.h"
#include "basic_tps/Core/Data/CombatTypes.h"
#include "MonsterCharacter.generated.h"

class UAnimMontage;
class UBlueprint;
class ULootDropComponent;
class UMonsterDataComponent;
class UMonsterTelegraphComponent;
class USoundBase;

/** 小怪的一招（招式表一行）。伤害、蒙太奇、命中判定都在技能表 + 技能逻辑蓝图里，这里只管 AI 怎么用它 */
USTRUCT(BlueprintType)
struct FMonsterAttackMove
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "技能ID"))
	int32 SkillID = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "最近出手距离", ClampMin = "0.0"))
	float MinRange = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "最远出手距离", ClampMin = "0.0"))
	float MaxRange = 220.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "权重", ClampMin = "0.0"))
	float Weight = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "冷却（秒）", ClampMin = "0.0"))
	float Cooldown = 0.0f;

	/** 动作是原地动作，出招时由代码向前推进；贴到目标身前就停 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "前冲距离", ClampMin = "0.0"))
	float LungeDistance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "前冲开始（秒）", ClampMin = "0.0"))
	float LungeStart = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "前冲结束（秒）", ClampMin = "0.0"))
	float LungeEnd = 0.45f;

	/** 出招开头这段时间还能转身追踪目标，之后锁定朝向（玩家要在锁定后再绕） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "出招追踪时间（秒）", ClampMin = "0.0"))
	float TrackTime = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "出招追踪转速（度/秒）", ClampMin = "0.0"))
	float TrackRate = 300.0f;

	/** 连招：接哪一招（招式表下标，-1 = 不接） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move|Combo", meta = (DisplayName = "连招下一招"))
	int32 ComboNext = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move|Combo", meta = (DisplayName = "连招几率", ClampMin = "0.0", ClampMax = "1.0"))
	float ComboChance = 0.0f;

	/** 动作播到这个时间就接下一招；0 = 动作快结束时 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move|Combo", meta = (DisplayName = "连招接续时间（秒）", ClampMin = "0.0"))
	float ComboTime = 0.0f;

	/** 只在连招里出现，不会单独起手 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move|Combo", meta = (DisplayName = "只作连招"))
	bool bComboOnly = false;

	/** 反击招：格挡、闪避、被连打破招之后优先用 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "反击招"))
	bool bCounter = false;

	/** 远程招：远程怪保持距离时用 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "远程招"))
	bool bRanged = false;

	/** 出招全程霸体（被打不播受击动作，且不可被打断） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move", meta = (DisplayName = "霸体"))
	bool bSuperArmor = false;

	/** 霸体出招时是否触发武器尖端短特效与提示音预警（默认开启；Boss 常规连砍可关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move|Telegraph", meta = (DisplayName = "霸体预警提示"))
	bool bTelegraphOnSuperArmor = true;

	/** 起手蓄力前摇区段（蒙太奇原始秒数，0 = 不放慢）；该区段内按 WindupPlayRate 放慢以留出反应窗口，结束后恢复正常播速劈落 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move|Telegraph", meta = (DisplayName = "蓄力前摇时长（秒）", ClampMin = "0.0"))
	float WindupDuration = 0.0f;

	/** 起手蓄力区段的播放倍率（如 0.45 表示前摇蓄力顿挫，随后恢复全速挥落） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Move|Telegraph", meta = (DisplayName = "蓄力前摇播速", ClampMin = "0.1", ClampMax = "1.0"))
	float WindupPlayRate = 0.45f;
};

UENUM(BlueprintType)
enum class EMonsterDodgeDir : uint8
{
	Back,
	Left,
	Right
};

UCLASS()
class BASIC_TPS_API AMonsterCharacter : public ACombatCharacter
{
	GENERATED_BODY()

public:
	AMonsterCharacter();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	int32 MonsterBaseID = 0;

	/** 关底怪：死亡后在原地打开去下一关的传送门。Boss 默认就会开门，精英守关时勾选 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (DisplayName = "关底怪（死亡开传送门）"))
	bool bStageGuardian = false;

	/** 默认 Monster。刺犬魔等独立游荡单位用 Wild：技能仍按怪物结算，只是不响应骷髅的同伴呼叫 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	ECombatFaction Faction = ECombatFaction::Monster;

	/** 怪物掉落组件：打开怪物蓝图在右侧 Loot 分类下直接选 LootProfileId 或加必掉项即可 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Loot")
	TObjectPtr<ULootDropComponent> LootDropComp = nullptr;

	/** 怪物不可打断攻击预警与过血线反击独立组件（表现蓝图与阈值均在组件上配置） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monster|Telegraph")
	TObjectPtr<UMonsterTelegraphComponent> TelegraphComp = nullptr;

	// ---- 通用怪物配置（供 BP_MonsterBase 及其所有子类直接填表，无需重复写蓝图逻辑） ----

	/** 行为树调用 Attack 时释放的技能 ID（如狼 200003、轻装骷髅 200009；木桩填 0） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Combat")
	int32 AttackSkillID = 0;

	/** 受击蒙太奇（为空则不播放，适合木桩） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback")
	TObjectPtr<UAnimMontage> HitMontage = nullptr;

	/** 死亡蒙太奇（为空则不播放） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback")
	TObjectPtr<UAnimMontage> DeathMontage = nullptr;

	/** 受击音效（为空则不播放） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback")
	TObjectPtr<USoundBase> HitSound = nullptr;

	/** 死亡音效（为空则不播放） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback")
	TObjectPtr<USoundBase> DeathSound = nullptr;

	/** 死亡后是否延迟开启布娃娃并施加击退冲量（木桩关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback")
	bool bEnableRagdollOnDeath = true;

	/** 死亡后延迟开启布娃娃的秒数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback", meta = (ClampMin = "0.0"))
	float RagdollDelaySeconds = 0.2f;

	/** 死亡布娃娃向远离玩家方向的击退冲量 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback", meta = (ClampMin = "0.0"))
	float RagdollImpulseStrength = 350.0f;

	/** 死亡时是否脱落带 DropOnDeath 标签的手持武器（骷髅开启，狼/木桩关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback")
	bool bDropWeaponsOnDeath = false;

	/** 受击时是否自动把玩家设为 Blackboard 的 attackTarget（木桩关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|AI")
	bool bEnableAggroOnHurt = true;

	/** 出生时是否直接锁定玩家发起攻击 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|AI")
	bool bAttackingOnInit = false;

	/** 待机巡逻围绕出生点的随机寻路半径（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|AI", meta = (ClampMin = "0.0"))
	float IdlePatrolRadius = 500.0f;

	/** 出生初始位置（BeginPlay 自动记录） */
	UPROPERTY(BlueprintReadWrite, Category = "Monster|AI")
	FVector InitPos = FVector::ZeroVector;

	// ---- 朝向与出手（转身有速度和惯性，出手后锁定方向，玩家可以趁机绕背） ----
	// 怪物朝向完全由这里驱动，不跟随 AI 控制器朝向；播放任意蒙太奇（攻击、受击）期间朝向锁定。

	/** 最大转身速度（度/秒）。越慢越容易被绕背：重型怪 90～120，普通 180，灵活怪 300+ */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Facing", meta = (DisplayName = "转身速度（度/秒）", ClampMin = "0.0"))
	float TurnRateDegPerSec = 180.0f;

	/** 转身加速度（度/秒²）：起转要加速、快对准时提前减速，越小惯性越大；0 = 没有惯性 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Facing", meta = (DisplayName = "转身加速度（度/秒²）", ClampMin = "0.0"))
	float TurnAcceleration = 540.0f;

	/** 目标在正前方这个角度以内才出手；玩家在侧面时怪物要先转过来 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Facing", meta = (DisplayName = "出手朝向容差（度）", ClampMin = "0.0", ClampMax = "180.0"))
	float AttackFacingTolerance = 20.0f;

	/** 对准目标后，再随机等待这段时间才出手，避免玩家只靠背节奏 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Facing", meta = (DisplayName = "出手随机延迟最小（秒）", ClampMin = "0.0"))
	float AttackDelayMin = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Facing", meta = (DisplayName = "出手随机延迟最大（秒）", ClampMin = "0.0"))
	float AttackDelayMax = 0.3f;

	/** 行为树要求出手后，最多等这么久还没对准目标就放弃这次出手 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Facing", meta = (DisplayName = "等待出手最长时间（秒）", ClampMin = "0.0"))
	float PendingAttackTimeout = 1.5f;

	/** 等待出手期间目标跑出这个距离就放弃；在这个距离以内仍会出手（玩家后撤可诱发挥空） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Facing", meta = (DisplayName = "等待出手最远距离（cm）", ClampMin = "0.0"))
	float PendingAttackMaxDistance = 350.0f;


	// ---- 小怪战斗 AI（AMonsterAIController 用；Boss、狼等仍走原来的行为树 + Attack()） ----

	/** 招式表：AI 按距离、权重、冷却挑一招；可以配连招、前冲、反击招 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "招式表"))
	TArray<FMonsterAttackMove> AttackMoves;

	/** 远程怪：不抢近身名额，保持距离放远程招，被贴身时用近身招或后撤 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "远程怪"))
	bool bRangedFighter = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "巡逻速度", ClampMin = "0.0"))
	float PatrolSpeed = 110.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "战斗走动速度", ClampMin = "0.0"))
	float CombatWalkSpeed = 190.0f;

	/** 绕位走速：出招后换位、外圈绕圈时的速度。距离较长时转身朝移动方向走（用向前走的动作），不横着挪 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "绕位走速", ClampMin = "0.0"))
	float StrafeSpeed = 150.0f;

	/** 面朝目标横着挪的最快速度：横移动作步子碎（周期 0.67 秒、自然约 70），超过就像螃蟹小碎步 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "横挪速度上限", ClampMin = "0.0"))
	float SideStepSpeed = 80.0f;

	/** 绕位走时身体最多从“正对目标”往移动方向转多少度（60：横着绕时是斜前方走，停下出手只需转回 60°） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "绕位转身最大角度", ClampMin = "0.0", ClampMax = "180.0"))
	float FaceMoveMaxAngle = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "奔跑速度", ClampMin = "0.0"))
	float RunSpeed = 430.0f;

	/** 离目标比这远就跑，近了改走 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "跑动切换距离", ClampMin = "0.0"))
	float EngageRange = 550.0f;

	/** 没拿到进攻名额时，在这个距离环上绕着目标横移（远程怪：想保持的距离） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "外圈距离最小", ClampMin = "0.0"))
	float HoldRangeMin = 320.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "外圈距离最大", ClampMin = "0.0"))
	float HoldRangeMax = 480.0f;

	/** 拿到名额后连续进攻几轮（每轮 = 一次起手 + 它的连招）再让出名额 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "每次进攻轮数最少", ClampMin = "1"))
	int32 AttackRoundsMin = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "每次进攻轮数最多", ClampMin = "1"))
	int32 AttackRoundsMax = 2;

	/** 打完一轮后绕着目标换到侧面另一个角度（不倒退）的几率：不站桩，不断换位置出招 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "出招后换位几率", ClampMin = "0.0", ClampMax = "1.0"))
	float BackOffChance = 0.5f;

	/** 倒着走的最快速度：原地后退动作的自然速度约 60～80，再快就是两腿乱倒腾（看着像蹦跳） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "后退速度上限", ClampMin = "0.0"))
	float BackwardWalkSpeed = 80.0f;

	/** 玩家进入这个距离且看得见就发现玩家（感知组件之外的保底） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "发现距离", ClampMin = "0.0"))
	float AggroRadius = 1000.0f;

	/** 发现玩家时，这个范围内的同伴同时进入战斗（不播动作） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "呼叫同伴范围", ClampMin = "0.0"))
	float AlertRadius = 1500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "丢失目标距离", ClampMin = "0.0"))
	float LoseTargetDistance = 3000.0f;

	/** 吼叫动作：首次发现玩家不再播（12-08 用户：不要互相呼喊）；留给以后“血量低去叫人”用 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "求援吼叫动作"))
	TObjectPtr<UAnimMontage> AlertMontage = nullptr;

	/** 在外圈等待时偶尔播的挑衅动作（敲盾等），也是给玩家的进攻窗口 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "挑衅动作"))
	TArray<TObjectPtr<UAnimMontage>> TauntMontages;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Tactics", meta = (DisplayName = "挑衅几率", ClampMin = "0.0", ClampMax = "1.0"))
	float TauntChance = 0.15f;

	// ---- 闪避（读玩家出招） ----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Dodge", meta = (DisplayName = "闪避几率", ClampMin = "0.0", ClampMax = "1.0"))
	float DodgeChance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Dodge", meta = (DisplayName = "闪避冷却（秒）", ClampMin = "0.0"))
	float DodgeCooldown = 3.0f;

	/** 玩家出招时离自己在这个距离以内才考虑闪避 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Dodge", meta = (DisplayName = "闪避触发距离", ClampMin = "0.0"))
	float DodgeTriggerRange = 320.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Dodge", meta = (DisplayName = "闪避距离", ClampMin = "0.0"))
	float DodgeDistance = 260.0f;

	/** 闪避位移在动作里的时段（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Dodge", meta = (DisplayName = "闪避位移开始（秒）", ClampMin = "0.0"))
	float DodgeMoveStart = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Dodge", meta = (DisplayName = "闪避位移结束（秒）", ClampMin = "0.0"))
	float DodgeMoveEnd = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Dodge", meta = (DisplayName = "闪避无敌时间（秒）", ClampMin = "0.0"))
	float DodgeInvulnerableTime = 0.4f;

	/** 闪避后立刻反击的几率 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Dodge", meta = (DisplayName = "闪避后反击几率", ClampMin = "0.0", ClampMax = "1.0"))
	float CounterAfterDodgeChance = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Dodge", meta = (DisplayName = "后跳动作"))
	TObjectPtr<UAnimMontage> DodgeBackMontage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Dodge", meta = (DisplayName = "左闪动作"))
	TObjectPtr<UAnimMontage> DodgeLeftMontage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Dodge", meta = (DisplayName = "右闪动作"))
	TObjectPtr<UAnimMontage> DodgeRightMontage = nullptr;

	// ---- 格挡（盾卫：正面挡住英雄攻击，连挡几下后盾击反击；挡太多下会破防） ----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Guard", meta = (DisplayName = "格挡几率", ClampMin = "0.0", ClampMax = "1.0"))
	float GuardChance = 0.0f;

	/** 正面扇形总角度，英雄在这个范围内的攻击才能挡 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Guard", meta = (DisplayName = "格挡角度（度）", ClampMin = "0.0", ClampMax = "360.0"))
	float GuardAngle = 140.0f;

	/** 挡这么多下后反击（下一次出手优先反击招） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Guard", meta = (DisplayName = "格挡后反击次数", ClampMin = "1"))
	int32 GuardCounterHits = 2;

	/** 3 秒内被挡这么多下就破防：失衡，一段时间不能格挡 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Guard", meta = (DisplayName = "破防次数", ClampMin = "1"))
	int32 GuardBreakHits = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Guard", meta = (DisplayName = "破防后不能格挡（秒）", ClampMin = "0.0"))
	float GuardBreakCooldown = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Guard", meta = (DisplayName = "格挡动作"))
	TObjectPtr<UAnimMontage> GuardMontage = nullptr;

	/** 破防动作（空则用受击动作慢放） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Guard", meta = (DisplayName = "破防动作"))
	TObjectPtr<UAnimMontage> GuardBreakMontage = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Guard", meta = (DisplayName = "格挡音效"))
	TObjectPtr<USoundBase> GuardSound = nullptr;

	/** 被英雄格挡时的硬直动作（空则用破防动作 / 受击动作，慢放到硬直时长） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Guard", meta = (DisplayName = "被格挡动作"))
	TObjectPtr<UAnimMontage> ParriedMontage = nullptr;

	/** 出招被英雄格挡：打断，硬直 Seconds 秒（这段时间就是英雄的进攻窗口） */
	void ApplyParried(float Seconds);

	/** 英雄这一下是否被挡住（CombatCalculator 判定格挡时调用；挡住会记下来，受击反馈改播格挡动作） */
	bool TryGuardAgainst(const AActor* Attacker);

	/** 标记本帧受击为破盾命中（技能 bBreakGuard） */
	void RequestBreakGuard() { GuardBreakRequestedFrame = GFrameCounter; }

	/** 标记本帧受击为高削韧打断（技能 bHeavyStagger） */
	void RequestHeavyStagger() { HeavyStaggerRequestedFrame = GFrameCounter; }

	// ---- 受击韧性（防止被无限连） ----

	/** 背后受击动作（空则用正面的） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback", meta = (DisplayName = "背后受击动作"))
	TObjectPtr<UAnimMontage> HitMontageBack = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback", meta = (DisplayName = "受击动作播放速度", ClampMin = "0.1"))
	float HitMontagePlayRate = 1.0f;

	/** 2.5 秒内被打出这么多次受击后，下一下不再硬直，而是后跳脱身或霸体反击；0 = 不限 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback", meta = (DisplayName = "韧性（连续受击次数）", ClampMin = "0"))
	int32 PoiseHits = 0;

	/** 攻击不可被打断（出招期间免疫受击硬直、背击打断、眩晕打断与格挡打断；适合 Boss） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Feedback", meta = (DisplayName = "攻击不可被打断"))
	bool bUninterruptibleAttack = false;

	// ---- AI 调用的动作接口 ----

	/** 正在播任何动作（出招、受击、闪避、格挡、吼叫） */
	UFUNCTION(BlueprintPure, Category = "Monster|Tactics")
	bool IsBusy() const;

	/** 按距离挑一招（返回招式表下标，-1 = 没有能用的）；bCounter 时优先反击招 */
	int32 PickAttackMove(float Distance, bool bCounter, bool bRangedOnly, bool bMeleeOnly) const;

	/** 当前状态下想打的距离（用来决定走多近） */
	float GetDesiredAttackRange(bool bRangedOnly) const;

	bool StartAttackMove(int32 MoveIndex, AActor* Target);

	/** 一轮进攻（起手 + 连招）刚结束：返回 true 一次 */
	bool ConsumeAttackRoundFinished();

	bool CanDodge() const;
	bool StartDodge(EMonsterDodgeDir Dir, AActor* From, bool bForce = false);

	bool PlayTacticMontage(UAnimMontage* Montage, float PlayRate = 1.0f);

	/** 刚被打、刚格挡或刚闪避：想马上还手（AI 会无视进攻名额上限） */
	bool WantsCounter() const;
	void ClearCounter() { CounterUntil = -1.0; bCounterSuperArmor = false; }
	void RequestCounter(float Seconds, bool bSuperArmor = false) { if (GetWorld()) { CounterUntil = GetWorld()->GetTimeSeconds() + Seconds; bCounterSuperArmor = bSuperArmor; } }
	bool IsInSuperArmorMove() const { return AttackMoves.IsValidIndex(ActiveMoveIndex) && bActiveMoveSuperArmor; }
	void ResetHitReactForCounter();

	void ClearAttackTarget();

	bool IsTacticsDriven() const { return AttackMoves.Num() > 0; }

	// ---- 背击（只算英雄对怪物的直接命中） ----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Backstab", meta = (DisplayName = "背击伤害倍率", ClampMin = "1.0"))
	float BackstabDamageMultiplier = 1.6f;

	/** 背后扇形的总角度：120 = 正后方左右各 60° */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Backstab", meta = (DisplayName = "背击判定角度（度）", ClampMin = "0.0", ClampMax = "360.0"))
	float BackstabAngle = 120.0f;

	/** 攻击者是否在本怪物背后扇形内 */
	UFUNCTION(BlueprintPure, Category = "Monster|Backstab")
	bool IsAttackFromBehind(const AActor* Attacker) const;

	/** 打断当前出招：停掉除受击动作外的蒙太奇，取消正在等待的出手。 */
	UFUNCTION(BlueprintCallable, Category = "Monster|Combat")
	void InterruptAttack();

	/** 出手后多少秒内算「正在出招或刚出完招」（战纹「乘隙」用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monster|Combat", meta = (DisplayName = "出招破绽时长（秒）", ClampMin = "0.0"))
	float AttackOpeningSeconds = 1.8f;

	/** 正在出招或刚出完招（出手后 AttackOpeningSeconds 秒内） */
	UFUNCTION(BlueprintPure, Category = "Monster|Combat")
	bool IsInAttackOpening() const;

	/** 当前 Blackboard 里的攻击目标（死了的目标视为没有） */
	UFUNCTION(BlueprintPure, Category = "Monster|AI")
	AActor* GetAttackTargetActor() const;

	// ---- 统一 AI / 战斗回调接口（供 BT Task 与 BP_MonsterBase 调用，子类可按需覆写） ----

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Monster|AI")
	void Attack();

	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Monster|AI")
	void ResetIdleTarget();

	UFUNCTION(BlueprintCallable, Category = "Monster|AI")
	void SetAttackTarget(AActor* NewTarget);

	/** 受击反馈：拉仇恨；bHitReact 时再播受击音效和受击动作（附加伤害不播，避免持续伤害把怪一直打断） */
	UFUNCTION(BlueprintCallable, Category = "Monster|Feedback")
	void PlayMonsterHurtFeedback(bool bHitReact = true);

	UFUNCTION(BlueprintCallable, Category = "Monster|Feedback")
	void PlayMonsterDeathFeedback();

	virtual void SelfOnHurt(float Damage, FVector HitLocation, bool bHitReact = true) override;
	virtual void SelfOnDead() override;

	/** 首次被英雄击杀时领取该怪物在 MonsterBaseVo.Exp 中配置的技能经验（防止同一怪物重复结算） */
	UFUNCTION(BlueprintCallable, Category = "Monster|Rewards")
	int32 ConsumeKillSkillExp();

	// ---- 编辑器迁移辅助（仅在构建/重整 BP_MonsterBase 继承体系时使用） ----

	UFUNCTION(BlueprintCallable, Category = "Monster|Editor")
	static bool PruneMonsterBaseBlueprint(UBlueprint* MonsterBaseBP);

	/** 断开 BP_MonsterBase 中旧版红色 SpawnActor(BP_DamagePopUp) 节点，保留血条更新与 AI 感知 */
	UFUNCTION(BlueprintCallable, Category = "Monster|Editor")
	static bool DisableLegacyDamagePopUpInMonsterBase(UBlueprint* MonsterBaseBP);

	UFUNCTION(BlueprintCallable, Category = "Monster|Editor")
	static bool CleanupMonsterChildBlueprint(UBlueprint* ChildBP);

	UFUNCTION(BlueprintCallable, Category = "Monster|Editor")
	static int32 RebindBTTaskToMonsterBase(UBlueprint* BTTaskBP);

	/** 编辑器脚本用：把蓝图里某个组件（SCS 节点）挂到父组件的插槽上（Python 设不了 AttachToName） */
	UFUNCTION(BlueprintCallable, Category = "Monster|Editor")
	static bool SetBlueprintComponentSocket(UBlueprint* BP, FName ComponentName, FName SocketName);

protected:
	virtual void BeginPlay() override;
	virtual void PreInitializeComponents() override;
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TObjectPtr<UMonsterDataComponent> MonsterDataComp = nullptr;

private:
	void TriggerDeathRagdoll();
	FTimerHandle RagdollTimerHandle;
	bool bKillSkillExpGranted = false;

public:
	/** AI 设置：有目标时也朝移动方向转身（换位 / 绕圈走较远时），不再一直面朝目标横着挪 */
	void SetFaceMovement(bool bEnable) { bFaceMovement = bEnable; }
	bool IsFacingMovement() const { return bFaceMovement; }

private:
	bool bFaceMovement = false;
	bool IsFacingLocked() const;
	void UpdateFacingAndPendingAttack(float DeltaTime);
	void CancelPendingAttack();

	bool bPendingAttack = false;
	/** 上次真正出手的时间（世界秒） */
	double LastAttackStartTime = -1000.0;
	float PendingAttackElapsed = 0.0f;
	double AttackReadyTime = -1.0;
	/** 当前转身角速度（度/秒，带正负） */
	float TurnSpeed = 0.0f;

	// 招式执行
	void TickTactics(float DeltaTime);
	float GetMontagePosition(const UAnimMontage* Montage) const;
	int32 ActiveMoveIndex = -1;
	TWeakObjectPtr<UAnimMontage> ActiveMoveMontage;
	TWeakObjectPtr<AActor> ActiveMoveTarget;
	bool bComboRolled = false;
	bool bInAttackRound = false;
	bool bAttackRoundFinished = false;
	float LungeDone = 0.0f;
	TArray<double> MoveReadyTime;

	// 闪避位移
	TWeakObjectPtr<UAnimMontage> DodgeMontagePlaying;
	FVector DodgeDir = FVector::ZeroVector;
	float DodgeDone = 0.0f;
	double DodgeReadyTime = 0.0;
	double InvulnerableUntil = -1.0;
	bool bInvulnerableTagged = false;

	// 格挡 / 韧性 / 反击
	uint64 GuardedFrame = 0;
	uint64 GuardBreakRequestedFrame = 0;
	uint64 HeavyStaggerRequestedFrame = 0;
	TArray<double> GuardHitTimes;
	int32 GuardsSinceCounter = 0;
	double GuardDisabledUntil = -1.0;
	TArray<double> HitReactTimes;
	double CounterUntil = -1.0;
	bool bCounterSuperArmor = false;
	bool bActiveMoveSuperArmor = false;
	bool bActiveMoveInWindup = false;
	float ActiveMoveBasePlayRate = 1.0f;
	float ActiveMoveWindupDuration = 0.0f;

public:
	virtual void Tick(float DeltaTime) override;
};
