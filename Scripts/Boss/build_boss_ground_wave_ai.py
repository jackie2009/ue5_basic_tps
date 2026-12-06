# -*- coding: utf-8 -*-
"""
第一关 Boss（腐朽骷髅王 1119）专属 AI 控制器：AIC_SkeletonKing
—— 蓝图构建脚本（纯蓝图，零 C++ 侵入，可重复执行）

设计原则：
  - 复用既有黑板 AIBD_SkeletonLight（与 BP_MonsterBase 的感知、索敌、脱战、朝向插值逻辑 100% 兼容）
  - 仅在 Boss 自身 BP_SkeletonKing 上开放可调参数（含 OnlyForMonsterBaseID = 1119，确保只对第一关 Boss 生效；改为 0 可对所有骷髅王生效）
  - 统筹双特殊技与近战普攻，形成“跳 vs 闪”高可读性战斗节奏：
      1) 震地冲击波（200011，橙红贴地波环，11.5m）→ 只能跳 (Space) 躲避
      2) 亡骨中位横扫（200012，紫绯中位 180° 扇面，3m）→ 必须按 Shift 闪避，不能靠跳
  - AI 决策节奏（每 0.15s 刷新一次）：
      * 脱战（无 attackTarget）：重置战斗状态变量，并复用 IdleTargetPos 巡逻待机
      * 死亡：StopMovement
      * 正在播动作（蒙太奇）：停步；普通近战动作播完后累加 MeleeCountSinceWave 并留 0.30s 间隔；特殊技播完后留 0.55s 恢复间隔
      * 开场 2.0s 保护期内不秒放大招
      * 中远距离（285cm < Dist <= 850cm）且震地波 CD 就绪 → 释放震地冲击波 (200011) 压制拉扯
      * 近中距离（<= 285cm）：
          - 贴脸（<= 220cm）先打 2 次近战普攻，随后穿插特殊技；或在 220~285cm 蹭刀间距直接出招
          - 若双特殊技均就绪，自动交替释放（中位横扫 200012 ↔ 震地冲击波 200011），让玩家根据颜色与高度即时判断按 Shift 还是 Space
      * 施放特殊技前先停步并面向玩家（HorizontalDot >= 0.75 或最多等 0.45s），再调 SkillComp.UseSkill
      * 其余情况：距离 <= 220cm 调 Boss.Attack() 普攻，否则 MoveToActor 追击
"""
import os
import traceback
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "BossGroundWaveAIBuild.txt")
log = []

def w(*a):
    s = " ".join(str(x) for x in a)
    log.append(s)
    unreal.log("[BossAI] " + s)

EAL = unreal.EditorAssetLibrary
BEL = unreal.BlueprintEditorLibrary
BGE = unreal.BlueprintGraphEditor
PIN = unreal.BlueprintGraphPinLibrary

BOSS_BP_PATH = "/Game/Enemies/SkeletonLight/BP_SkeletonKing"
AIC_BP_PATH = "/Game/Enemies/SkeletonLight/AIC_SkeletonKing"
BLACKBOARD_PATH = "/Game/Enemies/SkeletonLight/AIBD_SkeletonLight.AIBD_SkeletonLight"


def make_double_type():
    for name in ("real", "double", "float"):
        t = BEL.get_basic_type_by_name(unreal.Name(name))
        txt = BEL.pin_type_to_text(t)
        if "real" in txt or "float" in txt or "double" in txt:
            return t
    return BEL.pin_type_from_text("real")


def ensure_var(bp, name, pin_type, category="Boss|Skills", editable=True):
    existing = [str(n) for n in BEL.list_member_variable_names(bp)]
    if name not in existing:
        BEL.add_member_variable(bp, unreal.Name(name), pin_type)
    if category:
        BEL.set_blueprint_variable_category(bp, unreal.Name(name), unreal.Text(category))
    BEL.set_blueprint_variable_instance_editable(bp, unreal.Name(name), editable)


def find_pin(node, name, direction=None):
    for p in BEL.list_all_pins(node):
        if str(PIN.get_pin_name(p)) == name:
            if direction is None or PIN.get_pin_direction(p) == direction:
                return p
    lname = name.lower()
    for p in BEL.list_all_pins(node):
        if str(PIN.get_pin_name(p)).lower() == lname:
            if direction is None or PIN.get_pin_direction(p) == direction:
                return p
    avail = [(str(PIN.get_pin_name(p)), str(PIN.get_pin_direction(p))) for p in BEL.list_all_pins(node)]
    raise RuntimeError(f"Pin '{name}' not found on {BEL.get_node_title(node)}. Avail: {avail}")


def link(n_out, p_out, n_in, p_in):
    po = find_pin(n_out, p_out, unreal.EdGraphPinDirection.EGPD_OUTPUT)
    pi = find_pin(n_in, p_in, unreal.EdGraphPinDirection.EGPD_INPUT)
    if not PIN.try_create_connection(po, pi):
        raise RuntimeError(f"Connect failed: {BEL.get_node_title(n_out)}.{p_out} -> {BEL.get_node_title(n_in)}.{p_in}")


def set_val(node, pin_name, val):
    p = find_pin(node, pin_name, unreal.EdGraphPinDirection.EGPD_INPUT)
    if not PIN.set_pin_value(p, str(val)):
        raise RuntimeError(f"set_pin_value failed: {BEL.get_node_title(node)}.{pin_name} = {val!r}")


def pos(node, x, y):
    BEL.set_node_pos(node, unreal.IntPoint(int(x), int(y)))
    return node


def create_node_matching(ge, suffix, x, y, context_pins=None):
    cp = context_pins or []
    avail = ge.list_available_nodes(cp)
    cands = [suffix] if isinstance(suffix, str) else list(suffix)
    exact = None
    partial = None
    for cand in cands:
        lsuf = cand.lower()
        for item in avail:
            s = str(item)
            sl = s.lower()
            if sl.endswith("|" + lsuf) or sl == lsuf:
                exact = s
                break
            if lsuf in sl and partial is None:
                partial = s
        if exact:
            break
    chosen = exact or partial
    if not chosen:
        raise RuntimeError(f"Could not find node matching {cands}. Sample: {[str(x) for x in avail[:40]]}")
    node = ge.create_node_from_name(chosen, unreal.Vector2D(float(x), float(y)), cp)
    if not node:
        raise RuntimeError(f"create_node_from_name('{chosen}') returned None")
    return pos(node, x, y)


def find_cast_out_pin_name(cast_node):
    for p in BEL.list_all_pins(cast_node):
        if PIN.get_pin_direction(p) == unreal.EdGraphPinDirection.EGPD_OUTPUT:
            nm = str(PIN.get_pin_name(p))
            if nm.startswith("As"):
                return nm
    raise RuntimeError(f"No As* output pin on {BEL.get_node_title(cast_node)}")


def add_event(bp, ge, func_name, x, y):
    n = BEL.add_event_override(bp, unreal.Name(func_name), unreal.IntPoint(int(x), int(y)))
    if n:
        return n
    return create_node_matching(ge, func_name, x, y)


def verify_and_save_bp(bp, path):
    BEL.compile_blueprint(bp)
    errs = []
    for g in BEL.list_graphs(bp):
        ge = BGE.get_graph_editor(g)
        for b in ge.list_nodes_with_errors():
            errs.append(f"{g.get_name()}: {BEL.get_node_title(b)}")
    if errs:
        w("  BP COMPILE ERRORS on", path, errs)
        raise RuntimeError(f"Blueprint {path} has compile errors: {errs}")
    else:
        w("  BP compiled cleanly (0 graph errors):", path)
    EAL.save_loaded_asset(bp, False)
    return True


# ------------------------------------------------------------------ 1. Add tunable properties to BP_SkeletonKing
def prepare_boss_bp():
    bp = unreal.load_asset(BOSS_BP_PATH)
    if not bp:
        raise RuntimeError(f"Cannot load {BOSS_BP_PATH}")
    bool_t = BEL.get_basic_type_by_name(unreal.Name("bool"))
    int_t = BEL.get_basic_type_by_name(unreal.Name("int"))
    float_t = make_double_type()

    ensure_var(bp, "OnlyForMonsterBaseID", int_t, category="Boss|Skills")
    ensure_var(bp, "GroundWaveInitialDelay", float_t, category="Boss|Skills")
    ensure_var(bp, "MeleeAttacksBeforeWave", int_t, category="Boss|Skills")
    ensure_var(bp, "MeleeAttackRange", float_t, category="Boss|Skills")

    ensure_var(bp, "bEnableGroundWave", bool_t, category="Boss|GroundWave")
    ensure_var(bp, "GroundWaveSkillID", int_t, category="Boss|GroundWave")
    ensure_var(bp, "GroundWaveMaxRange", float_t, category="Boss|GroundWave")
    ensure_var(bp, "GroundWaveMidRangeThreshold", float_t, category="Boss|GroundWave")

    ensure_var(bp, "bEnableMidSweep", bool_t, category="Boss|MidSweep")
    ensure_var(bp, "MidSweepSkillID", int_t, category="Boss|MidSweep")
    ensure_var(bp, "MidSweepTriggerRange", float_t, category="Boss|MidSweep")

    BEL.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("OnlyForMonsterBaseID", 1119)
    cdo.set_editor_property("GroundWaveInitialDelay", 2.0)
    cdo.set_editor_property("MeleeAttacksBeforeWave", 2)
    cdo.set_editor_property("MeleeAttackRange", 220.0)

    cdo.set_editor_property("bEnableGroundWave", True)
    cdo.set_editor_property("GroundWaveSkillID", 200011)
    cdo.set_editor_property("GroundWaveMaxRange", 850.0)
    cdo.set_editor_property("GroundWaveMidRangeThreshold", 285.0)

    cdo.set_editor_property("bEnableMidSweep", True)
    cdo.set_editor_property("MidSweepSkillID", 200012)
    cdo.set_editor_property("MidSweepTriggerRange", 285.0)

    verify_and_save_bp(bp, BOSS_BP_PATH)
    return bp


# ------------------------------------------------------------------ 2. Build AIC_SkeletonKing
def build_aic_skeleton_king():
    if EAL.does_asset_exist(AIC_BP_PATH):
        bp = unreal.load_asset(AIC_BP_PATH)
        for g in list(BEL.list_graphs(bp)):
            gname = g.get_name()
            if gname == "UserConstructionScript":
                continue
            if gname == "EventGraph":
                ge = BGE.get_graph_editor(g)
                nodes = list(ge.list_all_nodes())
                if nodes:
                    ge.remove_nodes(nodes)
            else:
                BEL.remove_function_graph(bp, unreal.Name(gname))
    else:
        parent = unreal.load_class(None, "/Script/AIModule.AIController")
        bp = BEL.create_blueprint_asset_with_parent(AIC_BP_PATH, parent)

    bool_t = BEL.get_basic_type_by_name(unreal.Name("bool"))
    int_t = BEL.get_basic_type_by_name(unreal.Name("int"))
    float_t = make_double_type()
    bb_t = BEL.get_object_reference_type(unreal.BlackboardComponent)
    boss_cls = unreal.load_class(None, f"{BOSS_BP_PATH}.BP_SkeletonKing_C")
    boss_t = BEL.get_object_reference_type(boss_cls)
    boss_cls_path = f"{BOSS_BP_PATH}.BP_SkeletonKing_C"

    for vname, vt in [
        ("CombatElapsed", float_t),
        ("PostActionWait", float_t),
        ("PrepareElapsed", float_t),
        ("IdleWaitTimer", float_t),
        ("MeleeCountSinceWave", int_t),
        ("PendingSpecialSkillID", int_t),
        ("bCastingSpecial", bool_t),
        ("bLastSpecialWasSweep", bool_t),
        ("bInMeleeMontage", bool_t),
        ("BossBB", bb_t),
    ]:
        ensure_var(bp, vname, vt, category="BossAI|State", editable=False)

    BEL.compile_blueprint(bp)

    # ---- Helper Function 1: ChooseNextSpecialSkill(Boss, DistXY) -> int32 SkillID ----
    # Non-pure because SkillComp::IsSkillReady has an exec pin.
    fn_ch = BEL.add_function_graph(bp, "ChooseNextSpecialSkill")
    ge_c = BGE.get_graph_editor(fn_ch)
    ge_c.add_graph_input_parameter(unreal.Name("Boss"), boss_t)
    ge_c.add_graph_input_parameter(unreal.Name("DistXY"), float_t)
    ge_c.add_graph_output_parameter(unreal.Name("SkillID"), int_t)
    nodes_c = ge_c.list_all_nodes()
    entry_c = nodes_c[0]
    ret_c = [n for n in nodes_c if "FunctionResult" in n.get_class().get_name()][0]
    pos(entry_c, 0, 0)
    pos(ret_c, 2200, 0)

    # Read Boss fields
    g_sc = pos(ge_c.add_get_member_variable_node(unreal.Name("SkillComp"), "/Script/basic_tps.CombatCharacter"), 200, 140)
    link(entry_c, "Boss", g_sc, "self")
    g_wsid = pos(ge_c.add_get_member_variable_node(unreal.Name("GroundWaveSkillID"), boss_cls_path), 200, 240)
    link(entry_c, "Boss", g_wsid, "self")
    g_ssid = pos(ge_c.add_get_member_variable_node(unreal.Name("MidSweepSkillID"), boss_cls_path), 200, 340)
    link(entry_c, "Boss", g_ssid, "self")

    # IsSkillReady (const BlueprintCallable -> pure in UE5.9, wire exec only if present)
    rdy_w = pos(ge_c.add_call_function_node("/Script/basic_tps.SkillComponent:IsSkillReady"), 480, 120)
    link(g_sc, "SkillComp", rdy_w, "self")
    link(g_wsid, "GroundWaveSkillID", rdy_w, "SkillID")

    rdy_s = pos(ge_c.add_call_function_node("/Script/basic_tps.SkillComponent:IsSkillReady"), 820, 120)
    link(g_sc, "SkillComp", rdy_s, "self")
    link(g_ssid, "MidSweepSkillID", rdy_s, "SkillID")

    if any(str(PIN.get_pin_name(p)) == "execute" for p in BEL.list_all_pins(rdy_w)):
        link(entry_c, "then", rdy_w, "execute")
        link(rdy_w, "then", rdy_s, "execute")
        link(rdy_s, "then", ret_c, "execute")
    else:
        link(entry_c, "then", ret_c, "execute")

    # Eligible = (OnlyForMonsterBaseID <= 0 || MonsterBaseID == OnlyForMonsterBaseID) && (CombatElapsed >= GroundWaveInitialDelay)
    g_only = pos(ge_c.add_get_member_variable_node(unreal.Name("OnlyForMonsterBaseID"), boss_cls_path), 200, 460)
    link(entry_c, "Boss", g_only, "self")
    g_bid = pos(ge_c.add_get_member_variable_node(unreal.Name("MonsterBaseID"), "/Script/basic_tps.MonsterCharacter"), 200, 560)
    link(entry_c, "Boss", g_bid, "self")
    le0 = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_IntInt"), 480, 440)
    link(g_only, "OnlyForMonsterBaseID", le0, "A")
    set_val(le0, "B", "0")
    eq_id = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:EqualEqual_IntInt"), 480, 540)
    link(g_bid, "MonsterBaseID", eq_id, "A")
    link(g_only, "OnlyForMonsterBaseID", eq_id, "B")
    or_id = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanOR"), 680, 480)
    link(le0, "ReturnValue", or_id, "A")
    link(eq_id, "ReturnValue", or_id, "B")

    g_ce = pos(ge_c.add_get_member_variable_node(unreal.Name("CombatElapsed")), 200, 660)
    g_idel = pos(ge_c.add_get_member_variable_node(unreal.Name("GroundWaveInitialDelay"), boss_cls_path), 200, 740)
    link(entry_c, "Boss", g_idel, "self")
    ge_t0 = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 480, 680)
    link(g_ce, "CombatElapsed", ge_t0, "A")
    link(g_idel, "GroundWaveInitialDelay", ge_t0, "B")

    elig = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 860, 560)
    link(or_id, "ReturnValue", elig, "A")
    link(ge_t0, "ReturnValue", elig, "B")

    # WaveReady = Eligible && bEnableGroundWave && (GroundWaveSkillID > 0) && rdy_w
    g_enw = pos(ge_c.add_get_member_variable_node(unreal.Name("bEnableGroundWave"), boss_cls_path), 480, 220)
    link(entry_c, "Boss", g_enw, "self")
    gt_w0 = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:Greater_IntInt"), 720, 240)
    link(g_wsid, "GroundWaveSkillID", gt_w0, "A")
    set_val(gt_w0, "B", "0")
    aw1 = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 920, 200)
    link(g_enw, "bEnableGroundWave", aw1, "A")
    link(gt_w0, "ReturnValue", aw1, "B")
    aw2 = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 1080, 200)
    link(aw1, "ReturnValue", aw2, "A")
    link(rdy_w, "ReturnValue", aw2, "B")
    wave_rdy = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 1240, 200)
    link(elig, "ReturnValue", wave_rdy, "A")
    link(aw2, "ReturnValue", wave_rdy, "B")

    # SweepReady = Eligible && bEnableMidSweep && (MidSweepSkillID > 0) && rdy_s
    g_ens = pos(ge_c.add_get_member_variable_node(unreal.Name("bEnableMidSweep"), boss_cls_path), 480, 340)
    link(entry_c, "Boss", g_ens, "self")
    gt_s0 = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:Greater_IntInt"), 720, 360)
    link(g_ssid, "MidSweepSkillID", gt_s0, "A")
    set_val(gt_s0, "B", "0")
    as1 = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 920, 340)
    link(g_ens, "bEnableMidSweep", as1, "A")
    link(gt_s0, "ReturnValue", as1, "B")
    as2 = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 1080, 340)
    link(as1, "ReturnValue", as2, "A")
    link(rdy_s, "ReturnValue", as2, "B")
    sweep_rdy = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 1240, 340)
    link(elig, "ReturnValue", sweep_rdy, "A")
    link(as2, "ReturnValue", sweep_rdy, "B")

    # Zone checks:
    # InSweepRange = DistXY <= MidSweepTriggerRange (285cm)
    # InWaveRange  = DistXY <= GroundWaveMaxRange (850cm)
    # FarZone      = !InSweepRange && InWaveRange
    g_srange = pos(ge_c.add_get_member_variable_node(unreal.Name("MidSweepTriggerRange"), boss_cls_path), 200, 860)
    link(entry_c, "Boss", g_srange, "self")
    in_sr = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 480, 860)
    link(entry_c, "DistXY", in_sr, "A")
    link(g_srange, "MidSweepTriggerRange", in_sr, "B")

    g_wrange = pos(ge_c.add_get_member_variable_node(unreal.Name("GroundWaveMaxRange"), boss_cls_path), 200, 960)
    link(entry_c, "Boss", g_wrange, "self")
    in_wr = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 480, 960)
    link(entry_c, "DistXY", in_wr, "A")
    link(g_wrange, "GroundWaveMaxRange", in_wr, "B")

    not_sr = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:Not_PreBool"), 700, 900)
    link(in_sr, "ReturnValue", not_sr, "A")
    far_zone = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 880, 940)
    link(not_sr, "ReturnValue", far_zone, "A")
    link(in_wr, "ReturnValue", far_zone, "B")

    # CloseSpecialDue = InSweepRange && ((MeleeCountSinceWave >= MeleeAttacksBeforeWave) || (DistXY > MeleeAttackRange))
    g_mc = pos(ge_c.add_get_member_variable_node(unreal.Name("MeleeCountSinceWave")), 200, 1080)
    g_mbw = pos(ge_c.add_get_member_variable_node(unreal.Name("MeleeAttacksBeforeWave"), boss_cls_path), 200, 1160)
    link(entry_c, "Boss", g_mbw, "self")
    ge_mc = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_IntInt"), 480, 1100)
    link(g_mc, "MeleeCountSinceWave", ge_mc, "A")
    link(g_mbw, "MeleeAttacksBeforeWave", ge_mc, "B")

    g_mr = pos(ge_c.add_get_member_variable_node(unreal.Name("MeleeAttackRange"), boss_cls_path), 200, 1260)
    link(entry_c, "Boss", g_mr, "self")
    gt_mr = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:Greater_DoubleDouble"), 480, 1240)
    link(entry_c, "DistXY", gt_mr, "A")
    link(g_mr, "MeleeAttackRange", gt_mr, "B")

    or_cdue = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanOR"), 700, 1160)
    link(ge_mc, "ReturnValue", or_cdue, "A")
    link(gt_mr, "ReturnValue", or_cdue, "B")

    close_due = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 900, 1120)
    link(in_sr, "ReturnValue", close_due, "A")
    link(or_cdue, "ReturnValue", close_due, "B")

    # Close-zone pick:
    #   BothReady = SweepReady && WaveReady
    #   AltID     = SelectInt(A=GroundWaveSkillID, B=MidSweepSkillID, bPickA=bLastSpecialWasSweep)
    #   WaveOr0   = SelectInt(A=GroundWaveSkillID, B=0, bPickA=WaveReady)
    #   OneID     = SelectInt(A=MidSweepSkillID, B=WaveOr0, bPickA=SweepReady)
    #   CloseRaw  = SelectInt(A=AltID, B=OneID, bPickA=BothReady)
    #   CloseID   = SelectInt(A=CloseRaw, B=0, bPickA=CloseSpecialDue)
    both_rdy = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 1420, 260)
    link(sweep_rdy, "ReturnValue", both_rdy, "A")
    link(wave_rdy, "ReturnValue", both_rdy, "B")

    g_lastsw = pos(ge_c.add_get_member_variable_node(unreal.Name("bLastSpecialWasSweep")), 1240, 480)
    alt_id = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:SelectInt"), 1460, 420)
    link(g_wsid, "GroundWaveSkillID", alt_id, "A")
    link(g_ssid, "MidSweepSkillID", alt_id, "B")
    link(g_lastsw, "bLastSpecialWasSweep", alt_id, "bPickA")

    wave_or0 = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:SelectInt"), 1460, 580)
    link(g_wsid, "GroundWaveSkillID", wave_or0, "A")
    set_val(wave_or0, "B", "0")
    link(wave_rdy, "ReturnValue", wave_or0, "bPickA")

    one_id = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:SelectInt"), 1660, 540)
    link(g_ssid, "MidSweepSkillID", one_id, "A")
    link(wave_or0, "ReturnValue", one_id, "B")
    link(sweep_rdy, "ReturnValue", one_id, "bPickA")

    close_raw = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:SelectInt"), 1840, 400)
    link(alt_id, "ReturnValue", close_raw, "A")
    link(one_id, "ReturnValue", close_raw, "B")
    link(both_rdy, "ReturnValue", close_raw, "bPickA")

    close_id = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:SelectInt"), 1840, 600)
    link(close_raw, "ReturnValue", close_id, "A")
    set_val(close_id, "B", "0")
    link(close_due, "ReturnValue", close_id, "bPickA")

    # Far-zone pick: FarID = SelectInt(A=GroundWaveSkillID, B=0, bPickA=(FarZone && WaveReady))
    far_ok = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 1460, 920)
    link(far_zone, "ReturnValue", far_ok, "A")
    link(wave_rdy, "ReturnValue", far_ok, "B")

    far_id = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:SelectInt"), 1680, 900)
    link(g_wsid, "GroundWaveSkillID", far_id, "A")
    set_val(far_id, "B", "0")
    link(far_ok, "ReturnValue", far_id, "bPickA")

    # Final = SelectInt(A=CloseID, B=FarID, bPickA=InSweepRange)
    final_id = pos(ge_c.add_call_function_node("/Script/Engine.KismetMathLibrary:SelectInt"), 2020, 720)
    link(close_id, "ReturnValue", final_id, "A")
    link(far_id, "ReturnValue", final_id, "B")
    link(in_sr, "ReturnValue", final_id, "bPickA")
    link(final_id, "ReturnValue", ret_c, "SkillID")

    # ---- Helper Function 2: UpdateIdlePatrol(Boss) ----
    fn_idle = BEL.add_function_graph(bp, "UpdateIdlePatrol")
    ge_i = BGE.get_graph_editor(fn_idle)
    ge_i.add_graph_input_parameter(unreal.Name("Boss"), boss_t)
    entry_i = ge_i.list_all_nodes()[0]
    pos(entry_i, 0, 0)

    s_ce0 = pos(ge_i.add_set_member_variable_node(unreal.Name("CombatElapsed")), 220, 0)
    set_val(s_ce0, "CombatElapsed", "0.0")
    s_mc0 = pos(ge_i.add_set_member_variable_node(unreal.Name("MeleeCountSinceWave")), 420, 0)
    set_val(s_mc0, "MeleeCountSinceWave", "0")
    s_ps0 = pos(ge_i.add_set_member_variable_node(unreal.Name("PendingSpecialSkillID")), 640, 0)
    set_val(s_ps0, "PendingSpecialSkillID", "0")
    s_cs0 = pos(ge_i.add_set_member_variable_node(unreal.Name("bCastingSpecial")), 880, 0)
    set_val(s_cs0, "bCastingSpecial", "false")
    s_ls0 = pos(ge_i.add_set_member_variable_node(unreal.Name("bLastSpecialWasSweep")), 1100, 0)
    set_val(s_ls0, "bLastSpecialWasSweep", "false")
    s_im0 = pos(ge_i.add_set_member_variable_node(unreal.Name("bInMeleeMontage")), 1340, 0)
    set_val(s_im0, "bInMeleeMontage", "false")

    link(entry_i, "then", s_ce0, "execute")
    link(s_ce0, "then", s_mc0, "execute")
    link(s_mc0, "then", s_ps0, "execute")
    link(s_ps0, "then", s_cs0, "execute")
    link(s_cs0, "then", s_ls0, "execute")
    link(s_ls0, "then", s_im0, "execute")

    g_bb = pos(ge_i.add_get_member_variable_node(unreal.Name("BossBB")), 1340, 180)
    isv_bb = pos(ge_i.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), 1520, 180)
    link(g_bb, "BossBB", isv_bb, "Object")
    br_bb = pos(ge_i.add_branch_node(), 1600, 0)
    link(s_im0, "then", br_bb, "execute")
    link(isv_bb, "ReturnValue", br_bb, "Condition")

    lit_ipos = pos(ge_i.add_call_function_node("/Script/Engine.KismetSystemLibrary:MakeLiteralName"), 1340, 280)
    set_val(lit_ipos, "Value", "IdleTargetPos")
    get_ipos = pos(ge_i.add_call_function_node("/Script/AIModule.BlackboardComponent:GetValueAsVector"), 1600, 260)
    link(g_bb, "BossBB", get_ipos, "self")
    link(lit_ipos, "ReturnValue", get_ipos, "KeyName")

    b_loc = pos(ge_i.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), 1600, 380)
    link(entry_i, "Boss", b_loc, "self")
    sub_iv = pos(ge_i.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_VectorVector"), 1840, 300)
    link(get_ipos, "ReturnValue", sub_iv, "A")
    link(b_loc, "ReturnValue", sub_iv, "B")
    dist_i = pos(ge_i.add_call_function_node("/Script/Engine.KismetMathLibrary:VSizeXY"), 2020, 300)
    link(sub_iv, "ReturnValue", dist_i, "A")
    le_i = pos(ge_i.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 2200, 300)
    link(dist_i, "ReturnValue", le_i, "A")
    set_val(le_i, "B", "220.0")

    br_arr = pos(ge_i.add_branch_node(), 1900, 0)
    link(br_bb, "then", br_arr, "execute")
    link(le_i, "ReturnValue", br_arr, "Condition")

    g_iwt = pos(ge_i.add_get_member_variable_node(unreal.Name("IdleWaitTimer")), 2120, 140)
    add_iwt = pos(ge_i.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 2300, 140)
    link(g_iwt, "IdleWaitTimer", add_iwt, "A")
    set_val(add_iwt, "B", "0.15")
    s_iwt = pos(ge_i.add_set_member_variable_node(unreal.Name("IdleWaitTimer")), 2160, -40)
    link(br_arr, "then", s_iwt, "execute")
    link(add_iwt, "ReturnValue", s_iwt, "IdleWaitTimer")

    ge_iwt = pos(ge_i.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 2440, 140)
    link(s_iwt, "Output_Get", ge_iwt, "A")
    set_val(ge_iwt, "B", "2.0")
    br_rst = pos(ge_i.add_branch_node(), 2420, -40)
    link(s_iwt, "then", br_rst, "execute")
    link(ge_iwt, "ReturnValue", br_rst, "Condition")

    s_iwt0 = pos(ge_i.add_set_member_variable_node(unreal.Name("IdleWaitTimer")), 2640, -40)
    set_val(s_iwt0, "IdleWaitTimer", "0.0")
    rst_idle = pos(ge_i.add_call_function_node("/Script/basic_tps.MonsterCharacter:ResetIdleTarget"), 2860, -40)
    link(br_rst, "then", s_iwt0, "execute")
    link(s_iwt0, "then", rst_idle, "execute")
    link(entry_i, "Boss", rst_idle, "self")

    mv_idle = pos(ge_i.add_call_function_node("/Script/AIModule.AIController:MoveToLocation"), 2160, 220)
    link(br_arr, "else", mv_idle, "execute")
    link(get_ipos, "ReturnValue", mv_idle, "Dest")
    set_val(mv_idle, "AcceptanceRadius", "180.0")

    BEL.compile_blueprint(bp)

    # ---- Helper Function 3: TickBossAI() (Main Decision Loop, every 0.15s) ----
    fn_tick = BEL.add_function_graph(bp, "TickBossAI")
    ge_t = BGE.get_graph_editor(fn_tick)
    entry_t = ge_t.list_all_nodes()[0]
    pos(entry_t, 0, 0)

    # 1. Boss = Cast<BP_SkeletonKing>(K2_GetPawn()) -> IsAlive?
    get_pawn = pos(ge_t.add_call_function_node("/Script/Engine.Controller:K2_GetPawn"), 0, 160)
    cast_boss = create_node_matching(ge_t, "CastToBP_SkeletonKing", 220, 0)
    boss_pin = find_cast_out_pin_name(cast_boss)
    link(entry_t, "then", cast_boss, "execute")
    link(get_pawn, "ReturnValue", cast_boss, "Object")

    boss_alive = pos(ge_t.add_call_function_node("/Script/basic_tps.CombatCharacter:IsAlive"), 500, 160)
    link(cast_boss, boss_pin, boss_alive, "self")
    br_alive = pos(ge_t.add_branch_node(), 540, 0)
    link(cast_boss, "then", br_alive, "execute")
    link(boss_alive, "ReturnValue", br_alive, "Condition")

    stop_dead = pos(ge_t.add_call_function_node("/Script/Engine.Controller:StopMovement"), 760, 140)
    link(br_alive, "else", stop_dead, "execute")

    # 2. Target = Boss.GetAttackTargetActor() -> Valid? Else UpdateIdlePatrol(Boss)
    get_tgt = pos(ge_t.add_call_function_node("/Script/basic_tps.MonsterCharacter:GetAttackTargetActor"), 760, 260)
    link(cast_boss, boss_pin, get_tgt, "self")
    isv_tgt = pos(ge_t.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), 1020, 260)
    link(get_tgt, "ReturnValue", isv_tgt, "Object")
    br_tgt = pos(ge_t.add_branch_node(), 820, 0)
    link(br_alive, "then", br_tgt, "execute")
    link(isv_tgt, "ReturnValue", br_tgt, "Condition")

    call_idle = pos(ge_t.add_call_function_node(f"{AIC_BP_PATH}.AIC_SkeletonKing_C:UpdateIdlePatrol"), 1060, 120)
    link(br_tgt, "else", call_idle, "execute")
    link(cast_boss, boss_pin, call_idle, "Boss")

    # 3. CombatElapsed += 0.15
    g_ce = pos(ge_t.add_get_member_variable_node(unreal.Name("CombatElapsed")), 1060, -140)
    add_ce = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 1240, -140)
    link(g_ce, "CombatElapsed", add_ce, "A")
    set_val(add_ce, "B", "0.15")
    s_ce = pos(ge_t.add_set_member_variable_node(unreal.Name("CombatElapsed")), 1100, 0)
    link(br_tgt, "then", s_ce, "execute")
    link(add_ce, "ReturnValue", s_ce, "CombatElapsed")

    # 4. Check IsAnyMontagePlaying on Boss Mesh AnimInstance
    b_mesh = pos(ge_t.add_get_member_variable_node(unreal.Name("Mesh"), "/Script/Engine.Character"), 1100, 360)
    link(cast_boss, boss_pin, b_mesh, "self")
    b_anim = pos(ge_t.add_call_function_node("/Script/Engine.SkeletalMeshComponent:GetAnimInstance"), 1320, 360)
    link(b_mesh, "Mesh", b_anim, "self")
    is_play = pos(ge_t.add_call_function_node("/Script/Engine.AnimInstance:IsAnyMontagePlaying"), 1540, 360)
    link(b_anim, "ReturnValue", is_play, "self")

    br_play = pos(ge_t.add_branch_node(), 1380, 0)
    link(s_ce, "then", br_play, "execute")
    link(is_play, "ReturnValue", br_play, "Condition")

    # 4a. Montage IS playing -> StopMovement(); if !bCastingSpecial -> bInMeleeMontage = true; return
    stop_play = pos(ge_t.add_call_function_node("/Script/Engine.Controller:StopMovement"), 1620, -140)
    link(br_play, "then", stop_play, "execute")
    g_cs1 = pos(ge_t.add_get_member_variable_node(unreal.Name("bCastingSpecial")), 1620, -240)
    br_notcs = pos(ge_t.add_branch_node(), 1840, -140)
    link(stop_play, "then", br_notcs, "execute")
    link(g_cs1, "bCastingSpecial", br_notcs, "Condition")
    s_im_t = pos(ge_t.add_set_member_variable_node(unreal.Name("bInMeleeMontage")), 2060, -100)
    link(br_notcs, "else", s_im_t, "execute")
    set_val(s_im_t, "bInMeleeMontage", "true")

    # 4b. Montage NOT playing:
    #   If bCastingSpecial -> bCastingSpecial=false, PostActionWait=0.55, return
    br_was_cs = pos(ge_t.add_branch_node(), 1620, 40)
    link(br_play, "else", br_was_cs, "execute")
    link(g_cs1, "bCastingSpecial", br_was_cs, "Condition")

    s_cs_f = pos(ge_t.add_set_member_variable_node(unreal.Name("bCastingSpecial")), 1860, 20)
    set_val(s_cs_f, "bCastingSpecial", "false")
    s_paw_w = pos(ge_t.add_set_member_variable_node(unreal.Name("PostActionWait")), 2100, 20)
    set_val(s_paw_w, "PostActionWait", "0.55")
    link(br_was_cs, "then", s_cs_f, "execute")
    link(s_cs_f, "then", s_paw_w, "execute")

    #   Else if bInMeleeMontage -> bInMeleeMontage=false, MeleeCountSinceWave+=1, PostActionWait=0.30, return
    g_im1 = pos(ge_t.add_get_member_variable_node(unreal.Name("bInMeleeMontage")), 1620, 200)
    br_was_im = pos(ge_t.add_branch_node(), 1860, 140)
    link(br_was_cs, "else", br_was_im, "execute")
    link(g_im1, "bInMeleeMontage", br_was_im, "Condition")

    s_im_f = pos(ge_t.add_set_member_variable_node(unreal.Name("bInMeleeMontage")), 2100, 140)
    set_val(s_im_f, "bInMeleeMontage", "false")
    g_mc1 = pos(ge_t.add_get_member_variable_node(unreal.Name("MeleeCountSinceWave")), 2100, 260)
    add_mc = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_IntInt"), 2300, 260)
    link(g_mc1, "MeleeCountSinceWave", add_mc, "A")
    set_val(add_mc, "B", "1")
    s_mc1 = pos(ge_t.add_set_member_variable_node(unreal.Name("MeleeCountSinceWave")), 2340, 140)
    link(s_im_f, "then", s_mc1, "execute")
    link(add_mc, "ReturnValue", s_mc1, "MeleeCountSinceWave")
    s_paw_m = pos(ge_t.add_set_member_variable_node(unreal.Name("PostActionWait")), 2580, 140)
    set_val(s_paw_m, "PostActionWait", "0.30")
    link(br_was_im, "then", s_im_f, "execute")
    link(s_mc1, "then", s_paw_m, "execute")

    # 5. PostActionWait > 0 -> PostActionWait -= 0.15, StopMovement, return
    g_paw = pos(ge_t.add_get_member_variable_node(unreal.Name("PostActionWait")), 1860, 420)
    gt_paw = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:Greater_DoubleDouble"), 2060, 420)
    link(g_paw, "PostActionWait", gt_paw, "A")
    set_val(gt_paw, "B", "0.0")
    br_paw = pos(ge_t.add_branch_node(), 2100, 320)
    link(br_was_im, "else", br_paw, "execute")
    link(gt_paw, "ReturnValue", br_paw, "Condition")

    sub_paw = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 2340, 420)
    link(g_paw, "PostActionWait", sub_paw, "A")
    set_val(sub_paw, "B", "0.15")
    s_paw_dec = pos(ge_t.add_set_member_variable_node(unreal.Name("PostActionWait")), 2360, 300)
    link(br_paw, "then", s_paw_dec, "execute")
    link(sub_paw, "ReturnValue", s_paw_dec, "PostActionWait")
    stop_paw = pos(ge_t.add_call_function_node("/Script/Engine.Controller:StopMovement"), 2620, 300)
    link(s_paw_dec, "then", stop_paw, "execute")

    # 6. Compute DistXY
    t_loc = pos(ge_t.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), 2100, 620)
    link(get_tgt, "ReturnValue", t_loc, "self")
    b_loc_t = pos(ge_t.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), 2100, 720)
    link(cast_boss, boss_pin, b_loc_t, "self")
    dv = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_VectorVector"), 2340, 660)
    link(t_loc, "ReturnValue", dv, "A")
    link(b_loc_t, "ReturnValue", dv, "B")
    dist_xy = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:VSizeXY"), 2520, 660)
    link(dv, "ReturnValue", dist_xy, "A")

    # 7. Branch: PendingSpecialSkillID > 0?
    g_pend = pos(ge_t.add_get_member_variable_node(unreal.Name("PendingSpecialSkillID")), 2140, 520)
    gt_pend = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:Greater_IntInt"), 2360, 520)
    link(g_pend, "PendingSpecialSkillID", gt_pend, "A")
    set_val(gt_pend, "B", "0")
    br_prep = pos(ge_t.add_branch_node(), 2560, 480)
    link(br_paw, "else", br_prep, "execute")
    link(gt_pend, "ReturnValue", br_prep, "Condition")

    # 7a. Preparing pending special: StopMovement -> PrepareElapsed += 0.15 -> IsSkillReady(Pending)
    stop_pr = pos(ge_t.add_call_function_node("/Script/Engine.Controller:StopMovement"), 2780, 440)
    link(br_prep, "then", stop_pr, "execute")
    g_pe = pos(ge_t.add_get_member_variable_node(unreal.Name("PrepareElapsed")), 2780, 560)
    add_pe = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 2960, 560)
    link(g_pe, "PrepareElapsed", add_pe, "A")
    set_val(add_pe, "B", "0.15")
    s_pe = pos(ge_t.add_set_member_variable_node(unreal.Name("PrepareElapsed")), 3020, 440)
    link(stop_pr, "then", s_pe, "execute")
    link(add_pe, "ReturnValue", s_pe, "PrepareElapsed")

    g_sc_p = pos(ge_t.add_get_member_variable_node(unreal.Name("SkillComp"), "/Script/basic_tps.CombatCharacter"), 3020, 660)
    link(cast_boss, boss_pin, g_sc_p, "self")
    rdy_p = pos(ge_t.add_call_function_node("/Script/basic_tps.SkillComponent:IsSkillReady"), 3280, 660)
    link(g_sc_p, "SkillComp", rdy_p, "self")
    link(g_pend, "PendingSpecialSkillID", rdy_p, "SkillID")

    # Prep range check: if Pending == MidSweepSkillID -> max = MidSweepTriggerRange + 75, else GroundWaveMaxRange + 150
    g_ssid_p = pos(ge_t.add_get_member_variable_node(unreal.Name("MidSweepSkillID"), boss_cls_path), 2960, 780)
    link(cast_boss, boss_pin, g_ssid_p, "self")
    is_sw_p = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:EqualEqual_IntInt"), 3220, 780)
    link(g_pend, "PendingSpecialSkillID", is_sw_p, "A")
    link(g_ssid_p, "MidSweepSkillID", is_sw_p, "B")

    g_sr_p = pos(ge_t.add_get_member_variable_node(unreal.Name("MidSweepTriggerRange"), boss_cls_path), 2960, 880)
    link(cast_boss, boss_pin, g_sr_p, "self")
    add_sr75 = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 3220, 880)
    link(g_sr_p, "MidSweepTriggerRange", add_sr75, "A")
    set_val(add_sr75, "B", "75.0")

    g_wr_p = pos(ge_t.add_get_member_variable_node(unreal.Name("GroundWaveMaxRange"), boss_cls_path), 2960, 980)
    link(cast_boss, boss_pin, g_wr_p, "self")
    add_wr150 = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 3220, 980)
    link(g_wr_p, "GroundWaveMaxRange", add_wr150, "A")
    set_val(add_wr150, "B", "150.0")

    sel_pmax = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:SelectFloat"), 3440, 880)
    link(add_sr75, "ReturnValue", sel_pmax, "A")
    link(add_wr150, "ReturnValue", sel_pmax, "B")
    link(is_sw_p, "ReturnValue", sel_pmax, "bPickA")

    le_pmax = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 3640, 800)
    link(dist_xy, "ReturnValue", le_pmax, "A")
    link(sel_pmax, "ReturnValue", le_pmax, "B")

    and_pok = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 3820, 740)
    link(rdy_p, "ReturnValue", and_pok, "A")
    link(le_pmax, "ReturnValue", and_pok, "B")

    br_pok = pos(ge_t.add_branch_node(), 3600, 440)
    if any(str(PIN.get_pin_name(p)) == "execute" for p in BEL.list_all_pins(rdy_p)):
        link(s_pe, "then", rdy_p, "execute")
        link(rdy_p, "then", br_pok, "execute")
    else:
        link(s_pe, "then", br_pok, "execute")
    link(and_pok, "ReturnValue", br_pok, "Condition")

    # Cancel prep if out of range or CD lost
    s_ps_01 = pos(ge_t.add_set_member_variable_node(unreal.Name("PendingSpecialSkillID")), 3860, 580)
    set_val(s_ps_01, "PendingSpecialSkillID", "0")
    s_pe_01 = pos(ge_t.add_set_member_variable_node(unreal.Name("PrepareElapsed")), 4120, 580)
    set_val(s_pe_01, "PrepareElapsed", "0.0")
    link(br_pok, "else", s_ps_01, "execute")
    link(s_ps_01, "then", s_pe_01, "execute")

    # Fire when FacingDot >= 0.75 OR PrepareElapsed >= 0.45
    hdot = pos(ge_t.add_call_function_node("/Script/Engine.Actor:GetHorizontalDotProductTo"), 3840, 220)
    link(cast_boss, boss_pin, hdot, "self")
    link(get_tgt, "ReturnValue", hdot, "OtherActor")
    ge_dot = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 4080, 220)
    link(hdot, "ReturnValue", ge_dot, "A")
    set_val(ge_dot, "B", "0.75")
    ge_pe = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 4080, 320)
    link(s_pe, "Output_Get", ge_pe, "A")
    set_val(ge_pe, "B", "0.45")
    or_fire = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanOR"), 4280, 260)
    link(ge_dot, "ReturnValue", or_fire, "A")
    link(ge_pe, "ReturnValue", or_fire, "B")

    br_fire = pos(ge_t.add_branch_node(), 3860, 440)
    link(br_pok, "then", br_fire, "execute")
    link(or_fire, "ReturnValue", br_fire, "Condition")

    # Execute PendingSpecialSkillID!
    int_atk = pos(ge_t.add_call_function_node("/Script/basic_tps.MonsterCharacter:InterruptAttack"), 4140, 440)
    link(cast_boss, boss_pin, int_atk, "self")

    cast_ct = create_node_matching(ge_t, "CastToCombatCharacter", 4380, 440)
    ct_pin = find_cast_out_pin_name(cast_ct)
    link(get_tgt, "ReturnValue", cast_ct, "Object")

    use_sk = pos(ge_t.add_call_function_node("/Script/basic_tps.SkillComponent:UseSkill"), 4680, 440)
    link(g_sc_p, "SkillComp", use_sk, "self")
    link(g_pend, "PendingSpecialSkillID", use_sk, "SkillID")
    set_val(use_sk, "CurrentWeaponType", "1")
    set_val(use_sk, "SkillLevel", "1")
    link(cast_ct, ct_pin, use_sk, "TryToTarget")

    s_ls_upd = pos(ge_t.add_set_member_variable_node(unreal.Name("bLastSpecialWasSweep")), 5020, 440)
    link(is_sw_p, "ReturnValue", s_ls_upd, "bLastSpecialWasSweep")
    s_cs_t = pos(ge_t.add_set_member_variable_node(unreal.Name("bCastingSpecial")), 5280, 440)
    set_val(s_cs_t, "bCastingSpecial", "true")
    s_ps_02 = pos(ge_t.add_set_member_variable_node(unreal.Name("PendingSpecialSkillID")), 5520, 440)
    set_val(s_ps_02, "PendingSpecialSkillID", "0")
    s_pe_02 = pos(ge_t.add_set_member_variable_node(unreal.Name("PrepareElapsed")), 5780, 440)
    set_val(s_pe_02, "PrepareElapsed", "0.0")
    s_mc_02 = pos(ge_t.add_set_member_variable_node(unreal.Name("MeleeCountSinceWave")), 6020, 440)
    set_val(s_mc_02, "MeleeCountSinceWave", "0")

    link(br_fire, "then", int_atk, "execute")
    link(int_atk, "then", cast_ct, "execute")
    link(cast_ct, "then", use_sk, "execute")
    link(use_sk, "True", s_ls_upd, "execute")
    link(s_ls_upd, "then", s_cs_t, "execute")
    link(s_cs_t, "then", s_ps_02, "execute")
    link(s_ps_02, "then", s_pe_02, "execute")
    link(s_pe_02, "then", s_mc_02, "execute")

    # If UseSkill returned False -> clear PendingSpecialSkillID so AI doesn't loop forever
    s_ps_fail = pos(ge_t.add_set_member_variable_node(unreal.Name("PendingSpecialSkillID")), 5020, 620)
    set_val(s_ps_fail, "PendingSpecialSkillID", "0")
    link(use_sk, "False", s_ps_fail, "execute")

    # 8. Not preparing: Call ChooseNextSpecialSkill(Boss, DistXY)
    call_ch = pos(ge_t.add_call_function_node(f"{AIC_BP_PATH}.AIC_SkeletonKing_C:ChooseNextSpecialSkill"), 2640, 1140)
    link(br_prep, "else", call_ch, "execute")
    link(cast_boss, boss_pin, call_ch, "Boss")
    link(dist_xy, "ReturnValue", call_ch, "DistXY")

    gt_ch = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:Greater_IntInt"), 2980, 1240)
    link(call_ch, "SkillID", gt_ch, "A")
    set_val(gt_ch, "B", "0")

    br_want = pos(ge_t.add_branch_node(), 3020, 1140)
    link(call_ch, "then", br_want, "execute")
    link(gt_ch, "ReturnValue", br_want, "Condition")

    # Start preparing chosen special skill!
    stop_sw = pos(ge_t.add_call_function_node("/Script/Engine.Controller:StopMovement"), 3300, 1080)
    int_sw = pos(ge_t.add_call_function_node("/Script/basic_tps.MonsterCharacter:InterruptAttack"), 3540, 1080)
    link(cast_boss, boss_pin, int_sw, "self")
    s_ps_set = pos(ge_t.add_set_member_variable_node(unreal.Name("PendingSpecialSkillID")), 3800, 1080)
    link(call_ch, "SkillID", s_ps_set, "PendingSpecialSkillID")
    s_pe_03 = pos(ge_t.add_set_member_variable_node(unreal.Name("PrepareElapsed")), 4060, 1080)
    set_val(s_pe_03, "PrepareElapsed", "0.0")
    link(br_want, "then", stop_sw, "execute")
    link(stop_sw, "then", int_sw, "execute")
    link(int_sw, "then", s_ps_set, "execute")
    link(s_ps_set, "then", s_pe_03, "execute")

    # 9. Otherwise: Normal Melee (DistXY <= MeleeAttackRange) or Chase (MoveToActor)
    g_mr = pos(ge_t.add_get_member_variable_node(unreal.Name("MeleeAttackRange"), boss_cls_path), 3120, 1440)
    link(cast_boss, boss_pin, g_mr, "self")
    le_mr = pos(ge_t.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 3380, 1400)
    link(dist_xy, "ReturnValue", le_mr, "A")
    link(g_mr, "MeleeAttackRange", le_mr, "B")

    br_mr = pos(ge_t.add_branch_node(), 3300, 1260)
    link(br_want, "else", br_mr, "execute")
    link(le_mr, "ReturnValue", br_mr, "Condition")

    stop_ml = pos(ge_t.add_call_function_node("/Script/Engine.Controller:StopMovement"), 3580, 1240)
    call_atk = pos(ge_t.add_call_function_node("/Script/basic_tps.MonsterCharacter:Attack"), 3820, 1240)
    link(br_mr, "then", stop_ml, "execute")
    link(stop_ml, "then", call_atk, "execute")
    link(cast_boss, boss_pin, call_atk, "self")

    mv_tgt = pos(ge_t.add_call_function_node("/Script/AIModule.AIController:MoveToActor"), 3580, 1400)
    link(br_mr, "else", mv_tgt, "execute")
    link(get_tgt, "ReturnValue", mv_tgt, "Goal")
    set_val(mv_tgt, "AcceptanceRadius", "140.0")

    # ---- EventGraph: ReceivePossess & ReceiveUnPossess ----
    eg = BEL.find_event_graph(bp)
    ge = BGE.get_graph_editor(eg)

    ev_poss = add_event(bp, ge, "ReceivePossess", 0, 0)
    use_bb = pos(ge.add_call_function_node("/Script/AIModule.AIController:UseBlackboard"), 260, 0)
    link(ev_poss, "then", use_bb, "execute")
    set_val(use_bb, "BlackboardAsset", BLACKBOARD_PATH)

    set_bb = pos(ge.add_set_member_variable_node(unreal.Name("BossBB")), 580, 0)
    link(use_bb, "then", set_bb, "execute")
    link(use_bb, "BlackboardComponent", set_bb, "BossBB")

    set_tmr = pos(ge.add_call_function_node("/Script/Engine.KismetSystemLibrary:K2_SetTimer"), 860, 0)
    link(set_bb, "then", set_tmr, "execute")
    set_val(set_tmr, "FunctionName", "TickBossAI")
    set_val(set_tmr, "Time", "0.15")
    set_val(set_tmr, "bLooping", "true")

    ev_unp = add_event(bp, ge, "ReceiveUnPossess", 0, 320)
    clr_tmr = pos(ge.add_call_function_node("/Script/Engine.KismetSystemLibrary:K2_ClearTimer"), 280, 320)
    link(ev_unp, "then", clr_tmr, "execute")
    set_val(clr_tmr, "FunctionName", "TickBossAI")

    verify_and_save_bp(bp, AIC_BP_PATH)
    return bp


def bind_aic_to_boss(boss_bp):
    aic_cls = unreal.load_class(None, f"{AIC_BP_PATH}.AIC_SkeletonKing_C")
    BEL.compile_blueprint(boss_bp)
    cdo = unreal.get_default_object(boss_bp.generated_class())
    cdo.set_editor_property("ai_controller_class", aic_cls)
    verify_and_save_bp(boss_bp, BOSS_BP_PATH)
    w("BP_SkeletonKing AIControllerClass =", unreal.get_default_object(boss_bp.generated_class()).get_editor_property("ai_controller_class"))


try:
    boss_bp = prepare_boss_bp()
    build_aic_skeleton_king()
    bind_aic_to_boss(boss_bp)
    w("ALL BOSS AI ASSETS BUILT OK")
except Exception:
    w("FATAL:", traceback.format_exc())

open(OUT, "w", encoding="utf-8").write("\n".join(log))
print("DONE, wrote", OUT)
