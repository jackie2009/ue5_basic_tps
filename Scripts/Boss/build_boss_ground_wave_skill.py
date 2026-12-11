# -*- coding: utf-8 -*-
"""
第一关 Boss（腐朽骷髅王 1119）专属地面技能：震地冲击波（ID 200011）
—— 资产与技能逻辑生成脚本（纯资产/蓝图，零 C++ 侵入，可重复执行）

生成内容：
  1. 材质实例（/Game/CombatActors/MagicEffect/BossGroundWave/）：
     - MI_BossGroundWave_Telegraph  蓄力预警光环（暗红橙脉冲）
     - MI_BossGroundWave_Ring       扩散低空冲击环主体（熔岩红）
     - MI_BossGroundWave_Glow       地面扩散波纹光带（炽橙金）
  2. 蒙太奇（/Game/TableDataExtra/Skills/Enemy/AM_SkeletonKing_GroundWave）：
     - 复用 SkeletonLight_attack_01，慢速蓄力前摇（RateScale = 0.78，总长 ~2.14s）
     - 0.05s 触发 SpawnChargeEffect（战吼 + 预警圈），0.911s（实时 ~1.17s）触发 SpawnExecuteEffect（砸地爆炸 + 扩散地面冲击环）
     - 附带 State.Busy.LockSkill / State.Busy.LockMove
  3. 技能逻辑蓝图（/Game/TableDataExtra/Skills/Enemy/BP_SKLG_GroundShockwave）：
     - DamagePercent = 135，BaseHarm = 0，bUseGearElements = true，bUnblockable = true
     - 暴露全部可调参数：StartRadius=90, MaxRadius=1150, ExpandSpeed=760, RingHalfThickness=15, MaxHitFootHeight=32
  4. 预警特效（MGEF_GroundWaveTelegraph）：
     - 贴地红圈蓄力扩张 + 战吼音效；若 Boss 被打断或死亡自动销毁
  5. 冲击波本体（MGEF_GroundShockwave）：
     - 360° 全周贴地低空 3D 扩散环（T_Gra_V_03 全周均匀光带 + 双面材质；视觉高度 34.2cm，匹配 32cm 跳跃净空线）
     - 环形水平扫掠判定 [PrevRadius*0.84 - 15, CurrentRadius + 15] 与视觉环 [0.83R, 1.00R] 1:1 对齐 + 脚底高度判定（FootZ - WaveGroundZ <= 32cm）：（2026-12-11 跳跃已删除：靠闪避开头的无敌时间穿过）
     - 同一波次每名目标至多命中一次，走标准 CombatComp->TryHurtTarget 伤害流水线
  6. 技能表（/Game/TableData/SkillBaseVo）：写入行 BossGroundShockwave（ID 200011，CD 9000ms，距离 850）
"""
import csv
import io
import os
import traceback
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "BossGroundWaveSkillBuild.txt")
log = []

def w(*a):
    s = " ".join(str(x) for x in a)
    log.append(s)
    unreal.log("[BossGroundWave] " + s)

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
BEL = unreal.BlueprintEditorLibrary
BGE = unreal.BlueprintGraphEditor
PIN = unreal.BlueprintGraphPinLibrary
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDFL = unreal.SubobjectDataBlueprintFunctionLibrary

VFX_DIR = "/Game/CombatActors/MagicEffect/BossGroundWave"
SKILL_DIR = "/Game/TableDataExtra/Skills/Enemy"

PARENT_RING_MAT = "/Game/VFX/Niagara_FX_01/Materials/M_2Corlor_Blend_01"
TEX_RING_BAND = "/Game/VFX/Niagara_FX_01/Textures/T_Gra_V_03"       # 全周 U 均匀 255、V 两端柔边（避免 T_Glow_01 导致只有局部圆弧发光）
MESH_RING_3D = "/Game/VFX/Niagara_FX_01/Meshes/SM_Ring_02"          # local X thickness 36.2, YZ radius 32.6 -> Pitch 90 => horizontal ring
MESH_RING_FLAT = "/Game/VFX/Niagara_FX_01/Meshes/SM_Ring_Thin_01"   # local XY radius 36.6, local normal -Z -> Roll 180 => faces +Z up
SRC_WARLORD_SLAM_ANIM = "/Game/SkeletonArmy/Animations/Warlord/2H_skeleton_sword_swing_high_straight_down"
EMITTER_CLASS_PATH = "/Game/CombatActors/MagicEffectEmitter/MGEFET_SkillAnimEvent.MGEFET_SkillAnimEvent_C"
AN_SKILL_ANIM_PATH = "/Game/AnimNotifies/AN_SkillAnim.AN_SkillAnim_C"

NS_STONE_IMPACT = "/Game/VFX/ParticleEffects/NS_Impact_Stone_Large_01_Converted.NS_Impact_Stone_Large_01_Converted"
NS_EXPLOSION = "/Game/VFX/Barbar/Particles/Impacts/PS_Impact_Small_Explosion.PS_Impact_Small_Explosion"
SFX_ROAR = "/Game/Sword_Fighting_SFX/Cues/Battle_Roar_5_Cue.Battle_Roar_5_Cue"
SFX_SLAM = "/Game/Audio/Impact/火球特效/fireball_blow.fireball_blow"
SFX_HIT = "/Game/Sword_Fighting_SFX/Cues/Blunt_Weapon_Hits_Flesh_3_Cue.Blunt_Weapon_Hits_Flesh_3_Cue"


# ------------------------------------------------------------------ Helpers
def ensure_dir(path):
    if not EAL.does_directory_exist(path):
        EAL.make_directory(path)


def make_ring_mi(name, dark_rgba, light_rgba, emissive):
    ensure_dir(VFX_DIR)
    full = f"{VFX_DIR}/{name}"
    if EAL.does_asset_exist(full):
        mi = unreal.load_asset(full)
    else:
        mi = AT.create_asset(name, VFX_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    parent = unreal.load_asset(PARENT_RING_MAT)
    ring_tex = unreal.load_asset(TEX_RING_BAND)
    MEL.set_material_instance_parent(mi, parent)
    MEL.set_material_instance_vector_parameter_value(mi, "Color_Dark", unreal.LinearColor(*dark_rgba))
    MEL.set_material_instance_vector_parameter_value(mi, "Color_Light", unreal.LinearColor(*light_rgba))
    MEL.set_material_instance_scalar_parameter_value(mi, "EmissivePower", float(emissive))
    if ring_tex:
        MEL.set_material_instance_texture_parameter_value(mi, "Texture", ring_tex)
    # 强制双面渲染：避免 SM_Ring_02 内壁与 SM_Ring_Thin_01 平面因背面剔除而消失
    bpo = mi.get_editor_property("base_property_overrides")
    bpo.set_editor_property("override_two_sided", True)
    bpo.set_editor_property("two_sided", True)
    mi.set_editor_property("base_property_overrides", bpo)
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi, False)
    w("MI ready (two_sided=True, tex=T_Gra_V_03):", full)
    return mi


def make_double_type():
    for name in ("real", "double", "float"):
        t = BEL.get_basic_type_by_name(unreal.Name(name))
        txt = BEL.pin_type_to_text(t)
        if "real" in txt or "float" in txt or "double" in txt:
            w(f"  double pin_type from '{name}' -> {txt}")
            return t
    t = BEL.pin_type_from_text("real")
    w(f"  double pin_type fallback -> {BEL.pin_type_to_text(t)}")
    return t


def recreate_blueprint(asset_path, parent_class):
    """Create new BP or cleanly wipe graphs of an existing BP in-place (never delete+recreate same path in one session)."""
    folder, name = asset_path.rsplit("/", 1)
    ensure_dir(folder)
    if EAL.does_asset_exist(asset_path):
        bp = unreal.load_asset(asset_path)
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
        return bp
    bp = BEL.create_blueprint_asset_with_parent(asset_path, parent_class)
    if not bp:
        raise RuntimeError(f"Failed to create BP {asset_path} with parent {parent_class}")
    return bp


def add_var(bp, name, pin_type, default_val=None, category="Config", editable=True):
    existing = [str(n) for n in BEL.list_member_variable_names(bp)]
    if name not in existing:
        ok = BEL.add_member_variable(bp, unreal.Name(name), pin_type)
        if not ok:
            w(f"  WARN add_member_variable {name} returned False")
    if category:
        BEL.set_blueprint_variable_category(bp, unreal.Name(name), unreal.Text(category))
    BEL.set_blueprint_variable_instance_editable(bp, unreal.Name(name), editable)
    return True


def set_cdo_defaults(bp, props: dict):
    BEL.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    for k, v in props.items():
        cdo.set_editor_property(k, v)
    BEL.compile_blueprint(bp)


def find_pin(node, name, direction=None):
    for p in BEL.list_all_pins(node):
        if str(PIN.get_pin_name(p)) == name:
            if direction is None or PIN.get_pin_direction(p) == direction:
                return p
    # fallback case-insensitive
    lname = name.lower()
    for p in BEL.list_all_pins(node):
        if str(PIN.get_pin_name(p)).lower() == lname:
            if direction is None or PIN.get_pin_direction(p) == direction:
                return p
    avail = [(str(PIN.get_pin_name(p)), str(PIN.get_pin_direction(p))) for p in BEL.list_all_pins(node)]
    raise RuntimeError(f"Pin '{name}' not found on {BEL.get_node_title(node)}. Available: {avail}")


def link(n_out, p_out, n_in, p_in):
    po = find_pin(n_out, p_out, unreal.EdGraphPinDirection.EGPD_OUTPUT)
    pi = find_pin(n_in, p_in, unreal.EdGraphPinDirection.EGPD_INPUT)
    ok = PIN.try_create_connection(po, pi)
    if not ok:
        raise RuntimeError(f"Failed to connect {BEL.get_node_title(n_out)}.{p_out} -> {BEL.get_node_title(n_in)}.{p_in}")


def set_val(node, pin_name, val):
    p = find_pin(node, pin_name, unreal.EdGraphPinDirection.EGPD_INPUT)
    ok = PIN.set_pin_value(p, str(val))
    if not ok:
        raise RuntimeError(f"Failed set_pin_value {BEL.get_node_title(node)}.{pin_name} = {val!r}")


def pos(node, x, y):
    BEL.set_node_pos(node, unreal.IntPoint(int(x), int(y)))
    return node


def create_node_matching(ge, suffix, x, y, context_pins=None):
    """Find node creation name by suffix or tuple of candidate substrings (locale-independent) and create it."""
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
        sample = [str(x) for x in avail[:40]]
        raise RuntimeError(f"Could not find node matching {cands} in {len(avail)} available nodes. Sample: {sample}")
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


def add_scs_static_mesh(bp, comp_name, mesh_path, mat_obj, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
    handles = SDS.k2_gather_subobject_data_for_blueprint(bp)
    # Reuse existing component with matching name if present
    comp = None
    parent_handle = handles[1] if len(handles) > 1 else handles[0]
    for h in handles:
        d = SDS.k2_find_subobject_data_from_handle(h)
        if SDFL.is_root_component(d):
            parent_handle = h
        obj = SDFL.get_associated_object(d)
        if obj and (obj.get_name() == comp_name or obj.get_name() == f"{comp_name}_GEN_VARIABLE"):
            comp = obj
    if comp is None:
        params = unreal.AddNewSubobjectParams()
        params.set_editor_property("parent_handle", parent_handle)
        params.set_editor_property("new_class", unreal.StaticMeshComponent)
        params.set_editor_property("blueprint_context", bp)
        new_handle, fail_reason = SDS.add_new_subobject(params)
        if not str(fail_reason) == "":
            w("  SCS warn:", comp_name, fail_reason)
        SDS.rename_subobject(new_handle, unreal.Text(comp_name))
        data = SDS.k2_find_subobject_data_from_handle(new_handle)
        comp = SDFL.get_associated_object(data)
        if not comp:
            comp = SDFL.get_object(data)
    comp.set_editor_property("static_mesh", unreal.load_asset(mesh_path))
    if mat_obj:
        comp.set_material(0, mat_obj)
    comp.set_editor_property("relative_location", unreal.Vector(*loc))
    comp.set_editor_property("relative_rotation", unreal.Rotator(rot[0], rot[1], rot[2]))  # Roll, Pitch, Yaw
    comp.set_editor_property("relative_scale3d", unreal.Vector(*scale))
    comp.set_collision_profile_name(unreal.Name("NoCollision"))
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property("generate_overlap_events", False)
    comp.set_cast_shadow(False)
    return comp


def verify_and_save_bp(bp, path):
    BEL.compile_blueprint(bp)
    errs = []
    for g in BEL.list_graphs(bp):
        ge = BGE.get_graph_editor(g)
        bad = ge.list_nodes_with_errors()
        for b in bad:
            errs.append(f"{g.get_name()}: {BEL.get_node_title(b)}")
    if errs:
        w("  BP COMPILE ERRORS on", path, errs)
    else:
        w("  BP compiled cleanly (0 graph errors):", path)
    EAL.save_loaded_asset(bp, False)
    return len(errs) == 0


# ------------------------------------------------------------------ 1. Materials
def build_materials():
    mi_telegraph = make_ring_mi(
        "MI_BossGroundWave_Telegraph",
        dark_rgba=(0.9, 0.08, 0.02, 1.0),
        light_rgba=(14.0, 2.0, 0.25, 1.0),
        emissive=3.2,
    )
    mi_ring = make_ring_mi(
        "MI_BossGroundWave_Ring",
        dark_rgba=(1.0, 0.12, 0.02, 1.0),
        light_rgba=(24.0, 4.5, 0.5, 1.0),
        emissive=4.5,
    )
    mi_glow = make_ring_mi(
        "MI_BossGroundWave_Glow",
        dark_rgba=(0.8, 0.22, 0.02, 1.0),
        light_rgba=(16.0, 6.5, 0.9, 1.0),
        emissive=3.0,
    )
    return mi_telegraph, mi_ring, mi_glow


# ------------------------------------------------------------------ 2. Montage (Warlord 2H Overhead Ground Slam)
def build_montage():
    dst = f"{SKILL_DIR}/AM_SkeletonKing_GroundWave"
    seq = unreal.load_asset(SRC_WARLORD_SLAM_ANIM)
    if not seq:
        raise RuntimeError(f"Cannot load Warlord slam anim: {SRC_WARLORD_SLAM_ANIM}")

    # 若旧蒙太奇骨架仍是 SkeletonLight，重建为 Warlord 骨架版本
    am = unreal.load_asset(dst) if EAL.does_asset_exist(dst) else None
    need_create = am is None
    if am is not None:
        cur_skel = am.get_editor_property("skeleton")
        want_skel = seq.get_editor_property("skeleton")
        if cur_skel != want_skel:
            w("Replacing old-skeleton GroundWave montage with Warlord skeleton...")
            sklg_p = f"{SKILL_DIR}/BP_SKLG_GroundShockwave"
            if EAL.does_asset_exist(sklg_p):
                sbp = unreal.load_asset(sklg_p)
                if sbp and sbp.generated_class():
                    unreal.get_default_object(sbp.generated_class()).set_editor_property("skill_montage", None)
                    BEL.compile_blueprint(sbp)
            EAL.delete_asset(dst)
            need_create = True
    if need_create:
        f = unreal.AnimMontageFactory()
        f.set_editor_property("source_animation", seq)
        f.set_editor_property("target_skeleton", seq.get_editor_property("skeleton"))
        am = AT.create_asset("AM_SkeletonKing_GroundWave", SKILL_DIR, unreal.AnimMontage, f)
    if not am:
        raise RuntimeError(f"Failed to create montage {dst}")

    am.modify()
    # 2H_skeleton_sword_swing_high_straight_down: len 1.167s, strike peak ~0.50s
    # RateScale = 0.50 => ~1.00s heavy telegraph wind-up -> ground slam -> ~1.33s recovery (total ~2.33s)
    am.set_editor_property("rate_scale", 0.50)

    # Rebuild notify tracks cleanly
    AL = unreal.AnimationLibrary
    AL.remove_all_animation_notify_tracks(am)
    AL.add_animation_notify_track(am, unreal.Name("SkillEvents"), unreal.LinearColor(1.0, 0.5, 0.1, 1.0))
    AL.add_animation_notify_track(am, unreal.Name("ActionLocks"), unreal.LinearColor(0.9, 0.2, 0.2, 1.0))

    an_cls = unreal.load_class(None, AN_SKILL_ANIM_PATH)
    # Charge notify right at wind-up start (0.03s anim time ~= 0.06s real time)
    n_charge = AL.add_animation_notify_event(am, unreal.Name("SkillEvents"), 0.03, an_cls)
    t_charge = unreal.GameplayTag()
    t_charge.import_text('(TagName="SkillAnimEvent.SpawnChargeEffect")')
    n_charge.set_editor_property("EventTag", t_charge)

    # Execute notify at exact overhead slam impact frame (0.50s anim time ~= 1.00s real time)
    n_exec = AL.add_animation_notify_event(am, unreal.Name("SkillEvents"), 0.50, an_cls)
    t_exec = unreal.GameplayTag()
    t_exec.import_text('(TagName="SkillAnimEvent.SpawnExecuteEffect")')
    n_exec.set_editor_property("EventTag", t_exec)

    # LockSkill + LockMove during entire cast so Boss never slides or double-casts
    lock_cls = unreal.load_class(None, "/Script/basic_tps.ANS_CombatActionLock")
    ls = AL.add_animation_notify_state_event(am, unreal.Name("ActionLocks"), 0.02, 1.10, lock_cls)
    t_ls = unreal.GameplayTag()
    t_ls.import_text('(TagName="State.Busy.LockSkill")')
    ls.set_editor_property("lock_tag", t_ls)

    lm = AL.add_animation_notify_state_event(am, unreal.Name("ActionLocks"), 0.02, 1.10, lock_cls)
    t_lm = unreal.GameplayTag()
    t_lm.import_text('(TagName="State.Busy.LockMove")')
    lm.set_editor_property("lock_tag", t_lm)

    EAL.save_loaded_asset(am, False)
    w(f"Montage ready: {dst} len={am.get_play_length():.3f} rate={am.get_editor_property('rate_scale')}")
    return am


# ------------------------------------------------------------------ 3. BP_SKLG_GroundShockwave (shell first so MGEF can cast to it)
def ensure_var(bp, name, pin_type, category="Config", editable=True):
    existing = [str(n) for n in BEL.list_member_variable_names(bp)]
    if name not in existing:
        ok = BEL.add_member_variable(bp, unreal.Name(name), pin_type)
        if not ok:
            w(f"  WARN add_member_variable {name} returned False")
    if category:
        BEL.set_blueprint_variable_category(bp, unreal.Name(name), unreal.Text(category))
    BEL.set_blueprint_variable_instance_editable(bp, unreal.Name(name), editable)


def create_sklg_shell(montage):
    path = f"{SKILL_DIR}/BP_SKLG_GroundShockwave"
    parent = unreal.load_class(None, "/Script/basic_tps.SkillLogicBase")
    if EAL.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        bp = recreate_blueprint(path, parent)

    float_t = make_double_type()
    ensure_var(bp, "StartRadius", float_t, category="BossGroundWave")
    ensure_var(bp, "MaxRadius", float_t, category="BossGroundWave")
    ensure_var(bp, "ExpandSpeed", float_t, category="BossGroundWave")
    ensure_var(bp, "RingHalfThickness", float_t, category="BossGroundWave")
    ensure_var(bp, "MaxHitFootHeight", float_t, category="BossGroundWave")

    set_cdo_defaults(bp, {
        "damage_percent": 135,
        "base_harm": 0,
        "use_gear_elements": True,
        "unblockable": True,
        "skill_montage": montage,
        "magic_effect_emitter_class": unreal.load_class(None, EMITTER_CLASS_PATH),
        "StartRadius": 90.0,
        "MaxRadius": 1150.0,
        "ExpandSpeed": 760.0,
        "RingHalfThickness": 15.0,
        "MaxHitFootHeight": 32.0,
    })
    EAL.save_loaded_asset(bp, False)
    w("SKLG shell created:", path)
    return bp, path


# ------------------------------------------------------------------ 4. MGEF_GroundWaveTelegraph
def build_telegraph_mgef(mi_telegraph, mi_glow):
    path = f"{VFX_DIR}/MGEF_GroundWaveTelegraph"
    parent = unreal.load_class(None, "/Script/basic_tps.MagicEffect")
    bp = recreate_blueprint(path, parent)

    # Visual meshes (NoCollision, flat ground warning ring with Roll=180 so normal faces +Z up + shrinking inner charge ring)
    add_scs_static_mesh(bp, "TelegraphRing", MESH_RING_FLAT, mi_telegraph, loc=(0, 0, 6), rot=(180, 0, 0), scale=(4.5, 4.5, 1.0))
    add_scs_static_mesh(bp, "TelegraphInner", MESH_RING_3D, mi_glow, loc=(0, 0, 14), rot=(0, 90, 0), scale=(0.45, 7.5, 7.5))

    # Variables
    float_t = make_double_type()
    add_var(bp, "ElapsedTime", float_t, category="Telegraph", editable=False)
    add_var(bp, "ChargeDuration", float_t, category="Telegraph", editable=True)

    BEL.compile_blueprint(bp)

    # EventGraph:
    #   BeginPlay: snap to Instigator ground Z + play Battle Roar sound
    #   Tick: if !Instigator.IsValid || !IsAlive || !IsAnyMontagePlaying -> DestroyActor; else update ground pos & pulse ring scales
    eg = BEL.find_event_graph(bp)
    ge = BGE.get_graph_editor(eg)

    # Clear default empty event nodes if needed, or find them
    ev_begin = ge.find_event_node(unreal.Name("ReceiveBeginPlay")) or BEL.add_event_override(bp, unreal.Name("ReceiveBeginPlay"), unreal.IntPoint(0, 0))
    ev_tick = ge.find_event_node(unreal.Name("ReceiveTick")) or BEL.add_event_override(bp, unreal.Name("ReceiveTick"), unreal.IntPoint(0, 500))
    pos(ev_begin, 0, 0)
    pos(ev_tick, 0, 520)

    # --- BeginPlay chain ---
    get_ctx1 = pos(ge.add_get_member_variable_node(unreal.Name("MyContext")), 0, 140)
    brk_ctx1 = create_node_matching(ge, "BreakEffectContext", 180, 140)
    link(get_ctx1, "MyContext", brk_ctx1, "EffectContext")

    isv_inst1 = pos(ge.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), 380, 140)
    link(brk_ctx1, "Instigator", isv_inst1, "Object")
    br_inst1 = pos(ge.add_branch_node(), 540, 0)
    link(ev_begin, "then", br_inst1, "execute")
    link(isv_inst1, "ReturnValue", br_inst1, "Condition")

    # Compute Instigator Ground Location: (Loc.X, Loc.Y, Loc.Z - CapsuleHalfHeight)
    get_loc1 = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), 420, 260)
    link(brk_ctx1, "Instigator", get_loc1, "self")
    brk_loc1 = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), 640, 260)
    link(get_loc1, "ReturnValue", brk_loc1, "InVec")

    get_cap1 = pos(ge.add_get_member_variable_node(unreal.Name("CapsuleComponent"), "/Script/Engine.Character"), 420, 360)
    link(brk_ctx1, "Instigator", get_cap1, "self")
    get_hh1 = pos(ge.add_call_function_node("/Script/Engine.CapsuleComponent:GetScaledCapsuleHalfHeight"), 640, 360)
    link(get_cap1, "CapsuleComponent", get_hh1, "self")

    sub_z1 = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 860, 300)
    link(brk_loc1, "Z", sub_z1, "A")
    link(get_hh1, "ReturnValue", sub_z1, "B")

    mk_gnd1 = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), 1020, 260)
    link(brk_loc1, "X", mk_gnd1, "X")
    link(brk_loc1, "Y", mk_gnd1, "Y")
    link(sub_z1, "ReturnValue", mk_gnd1, "Z")

    set_loc1 = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_SetActorLocation"), 1220, 0)
    link(br_inst1, "then", set_loc1, "execute")
    link(mk_gnd1, "ReturnValue", set_loc1, "NewLocation")

    play_roar = pos(ge.add_call_function_node("/Script/Engine.GameplayStatics:PlaySoundAtLocation"), 1500, 0)
    link(set_loc1, "then", play_roar, "execute")
    set_val(play_roar, "Sound", SFX_ROAR)
    link(mk_gnd1, "ReturnValue", play_roar, "Location")
    set_val(play_roar, "VolumeMultiplier", "1.35")
    set_val(play_roar, "PitchMultiplier", "0.82")

    # --- Tick chain ---
    # 1. ElapsedTime += DeltaSeconds
    get_el = pos(ge.add_get_member_variable_node(unreal.Name("ElapsedTime")), 0, 640)
    add_el = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 180, 640)
    link(get_el, "ElapsedTime", add_el, "A")
    link(ev_tick, "DeltaSeconds", add_el, "B")
    set_el = pos(ge.add_set_member_variable_node(unreal.Name("ElapsedTime")), 360, 520)
    link(ev_tick, "then", set_el, "execute")
    link(add_el, "ReturnValue", set_el, "ElapsedTime")

    # 2. Validate Instigator alive & playing montage
    get_ctx2 = pos(ge.add_get_member_variable_node(unreal.Name("MyContext")), 200, 760)
    brk_ctx2 = create_node_matching(ge, "BreakEffectContext", 380, 760)
    link(get_ctx2, "MyContext", brk_ctx2, "EffectContext")

    isv_inst2 = pos(ge.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), 580, 720)
    link(brk_ctx2, "Instigator", isv_inst2, "Object")
    br_valid2 = pos(ge.add_branch_node(), 740, 520)
    link(set_el, "then", br_valid2, "execute")
    link(isv_inst2, "ReturnValue", br_valid2, "Condition")

    is_alive = pos(ge.add_call_function_node("/Script/basic_tps.CombatCharacter:IsAlive"), 740, 720)
    link(brk_ctx2, "Instigator", is_alive, "self")
    get_mesh = pos(ge.add_get_member_variable_node(unreal.Name("Mesh"), "/Script/Engine.Character"), 740, 820)
    link(brk_ctx2, "Instigator", get_mesh, "self")
    get_anim = pos(ge.add_call_function_node("/Script/Engine.SkeletalMeshComponent:GetAnimInstance"), 940, 820)
    link(get_mesh, "Mesh", get_anim, "self")
    is_playing = pos(ge.add_call_function_node("/Script/Engine.AnimInstance:IsAnyMontagePlaying"), 1160, 820)
    link(get_anim, "ReturnValue", is_playing, "self")
    and_ok = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 1380, 760)
    link(is_alive, "ReturnValue", and_ok, "A")
    link(is_playing, "ReturnValue", and_ok, "B")

    br_active = pos(ge.add_branch_node(), 1560, 520)
    link(br_valid2, "then", br_active, "execute")
    link(and_ok, "ReturnValue", br_active, "Condition")

    destroy1 = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_DestroyActor"), 960, 620)
    link(br_valid2, "else", destroy1, "execute")
    destroy2 = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_DestroyActor"), 1780, 640)
    link(br_active, "else", destroy2, "execute")

    # 3. Snap to Boss ground position & animate TelegraphRing (outer expands 160->300cm) and TelegraphInner (inner contracts 260->90cm)
    get_loc2 = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), 1560, 800)
    link(brk_ctx2, "Instigator", get_loc2, "self")
    brk_loc2 = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), 1760, 800)
    link(get_loc2, "ReturnValue", brk_loc2, "InVec")
    get_cap2 = pos(ge.add_get_member_variable_node(unreal.Name("CapsuleComponent"), "/Script/Engine.Character"), 1560, 920)
    link(brk_ctx2, "Instigator", get_cap2, "self")
    get_hh2 = pos(ge.add_call_function_node("/Script/Engine.CapsuleComponent:GetScaledCapsuleHalfHeight"), 1760, 920)
    link(get_cap2, "CapsuleComponent", get_hh2, "self")
    sub_z2 = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 1980, 860)
    link(brk_loc2, "Z", sub_z2, "A")
    link(get_hh2, "ReturnValue", sub_z2, "B")
    mk_gnd2 = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), 2140, 800)
    link(brk_loc2, "X", mk_gnd2, "X")
    link(brk_loc2, "Y", mk_gnd2, "Y")
    link(sub_z2, "ReturnValue", mk_gnd2, "Z")

    set_loc2 = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_SetActorLocation"), 1820, 520)
    link(br_active, "then", set_loc2, "execute")
    link(mk_gnd2, "ReturnValue", set_loc2, "NewLocation")

    # Alpha = Clamp(ElapsedTime / ChargeDuration, 0, 1)
    get_dur = pos(ge.add_get_member_variable_node(unreal.Name("ChargeDuration")), 1820, 1020)
    div_a = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Divide_DoubleDouble"), 2000, 1020)
    link(set_el, "Output_Get", div_a, "A")
    link(get_dur, "ChargeDuration", div_a, "B")
    clamp_a = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:FClamp"), 2160, 1020)
    link(div_a, "ReturnValue", clamp_a, "Value")
    set_val(clamp_a, "Min", "0.0")
    set_val(clamp_a, "Max", "1.0")

    # Outer flat ring: Lerp(4.4, 8.2, Alpha)  (160cm -> 300cm)
    lerp_out = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Lerp"), 2360, 960)
    set_val(lerp_out, "A", "4.4")
    set_val(lerp_out, "B", "8.2")
    link(clamp_a, "ReturnValue", lerp_out, "Alpha")
    mk_sc_out = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), 2540, 960)
    link(lerp_out, "ReturnValue", mk_sc_out, "X")
    link(lerp_out, "ReturnValue", mk_sc_out, "Y")
    set_val(mk_sc_out, "Z", "1.0")

    get_ring_out = pos(ge.add_get_member_variable_node(unreal.Name("TelegraphRing")), 2360, 840)
    set_sc_out = pos(ge.add_call_function_node("/Script/Engine.SceneComponent:SetRelativeScale3D"), 2140, 520)
    link(set_loc2, "then", set_sc_out, "execute")
    link(get_ring_out, "TelegraphRing", set_sc_out, "self")
    link(mk_sc_out, "ReturnValue", set_sc_out, "NewScale3D")

    # Inner 3D ring contracts inward: Lerp(8.0, 2.8, Alpha) (260cm -> 90cm)
    lerp_in = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Lerp"), 2360, 1120)
    set_val(lerp_in, "A", "8.0")
    set_val(lerp_in, "B", "2.8")
    link(clamp_a, "ReturnValue", lerp_in, "Alpha")
    mk_sc_in = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), 2540, 1120)
    set_val(mk_sc_in, "X", "0.55")
    link(lerp_in, "ReturnValue", mk_sc_in, "Y")
    link(lerp_in, "ReturnValue", mk_sc_in, "Z")

    get_ring_in = pos(ge.add_get_member_variable_node(unreal.Name("TelegraphInner")), 2360, 1240)
    set_sc_in = pos(ge.add_call_function_node("/Script/Engine.SceneComponent:SetRelativeScale3D"), 2540, 520)
    link(set_sc_out, "then", set_sc_in, "execute")
    link(get_ring_in, "TelegraphInner", set_sc_in, "self")
    link(mk_sc_in, "ReturnValue", set_sc_in, "NewScale3D")

    # Configure EffectConfig CDO
    BEL.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cfg = cdo.get_editor_property("effect_config")
    cfg.set_editor_property("spawn_space", unreal.VfxSpawnSpace.WORLD_SPACE_INSTIGATOR)
    cfg.set_editor_property("init_rotation_with_space_actor", True)
    cfg.set_editor_property("always_rotation_with_space_actor", False)
    cfg.set_editor_property("hurt_target_when_hit", False)
    cfg.set_editor_property("life_span", 0.98)
    cdo.set_editor_property("effect_config", cfg)
    cdo.set_editor_property("ChargeDuration", 0.94)

    verify_and_save_bp(bp, path)
    return bp, path


# ------------------------------------------------------------------ 5. MGEF_GroundShockwave
def build_shockwave_mgef(mi_ring, mi_glow, sklg_path):
    path = f"{VFX_DIR}/MGEF_GroundShockwave"
    parent = unreal.load_class(None, "/Script/basic_tps.MagicEffect")
    bp = recreate_blueprint(path, parent)

    # Visual components: low-altitude 3D energy wall (~34cm high, top at Z=34.2cm matching MaxHitFootHeight=32cm) + flat ground trail ring (Roll=180 => normal +Z)
    add_scs_static_mesh(bp, "WaveRingMesh", MESH_RING_3D, mi_ring, loc=(0, 0, 17), rot=(0, 90, 0), scale=(0.95, 2.76, 2.76))
    add_scs_static_mesh(bp, "WaveGroundMesh", MESH_RING_FLAT, mi_glow, loc=(0, 0, 5), rot=(180, 0, 0), scale=(2.46, 2.46, 1.0))

    float_t = make_double_type()
    actor_arr_t = BEL.get_array_type(BEL.get_object_reference_type(unreal.Actor))
    obj_type_enum = unreal.find_object(None, "/Script/Engine.EObjectTypeQuery")
    obj_type_arr_t = BEL.get_array_type(BEL.get_enum_type(obj_type_enum))

    add_var(bp, "StartRadius", float_t, category="Shockwave", editable=True)
    add_var(bp, "MaxRadius", float_t, category="Shockwave", editable=True)
    add_var(bp, "ExpandSpeed", float_t, category="Shockwave", editable=True)
    add_var(bp, "RingHalfThickness", float_t, category="Shockwave", editable=True)
    add_var(bp, "MaxHitFootHeight", float_t, category="Shockwave", editable=True)
    add_var(bp, "CurrentRadius", float_t, category="Shockwave|Runtime", editable=False)
    add_var(bp, "PrevRadius", float_t, category="Shockwave|Runtime", editable=False)
    add_var(bp, "WaveGroundZ", float_t, category="Shockwave|Runtime", editable=False)
    add_var(bp, "HitActors", actor_arr_t, category="Shockwave|Runtime", editable=False)
    add_var(bp, "OverlapObjectTypes", obj_type_arr_t, category="Shockwave|Runtime", editable=False)

    BEL.compile_blueprint(bp)

    # ---- Helper Function: CheckAndHitTargets() ----
    fn_hit = BEL.add_function_graph(bp, "CheckAndHitTargets")
    ge_h = BGE.get_graph_editor(fn_hit)
    entry_h = ge_h.list_all_nodes()[0]
    pos(entry_h, 0, 0)

    get_ctx = pos(ge_h.add_get_member_variable_node(unreal.Name("MyContext")), 0, 180)
    brk_ctx = create_node_matching(ge_h, "BreakEffectContext", 180, 180)
    link(get_ctx, "MyContext", brk_ctx, "EffectContext")

    isv_inst = pos(ge_h.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), 380, 160)
    link(brk_ctx, "Instigator", isv_inst, "Object")
    br_inst = pos(ge_h.add_branch_node(), 540, 0)
    link(entry_h, "then", br_inst, "execute")
    link(isv_inst, "ReturnValue", br_inst, "Condition")

    # QueryRadius = CurrentRadius + RingHalfThickness + 80.0
    get_cr = pos(ge_h.add_get_member_variable_node(unreal.Name("CurrentRadius")), 380, 320)
    get_ht = pos(ge_h.add_get_member_variable_node(unreal.Name("RingHalfThickness")), 380, 400)
    add_qr1 = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 580, 340)
    link(get_cr, "CurrentRadius", add_qr1, "A")
    link(get_ht, "RingHalfThickness", add_qr1, "B")
    add_qr2 = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 740, 340)
    link(add_qr1, "ReturnValue", add_qr2, "A")
    set_val(add_qr2, "B", "80.0")

    get_my_loc = pos(ge_h.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), 580, 220)
    get_obj_types = pos(ge_h.add_get_member_variable_node(unreal.Name("OverlapObjectTypes")), 580, 460)
    get_ign = pos(ge_h.add_get_member_variable_node(unreal.Name("HitActors")), 580, 560)

    ov_node = pos(ge_h.add_call_function_node("/Script/Engine.KismetSystemLibrary:SphereOverlapActors"), 940, 0)
    link(br_inst, "then", ov_node, "execute")
    link(get_my_loc, "ReturnValue", ov_node, "SpherePos")
    link(add_qr2, "ReturnValue", ov_node, "SphereRadius")
    link(get_obj_types, "OverlapObjectTypes", ov_node, "ObjectTypes")
    set_val(ov_node, "ActorClassFilter", "/Script/basic_tps.HeroCharacter")
    link(get_ign, "HitActors", ov_node, "ActorsToIgnore")

    foreach = pos(ge_h.add_macro_node("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros:ForEachLoop"), 1300, 0)
    link(ov_node, "then", foreach, "Exec")
    link(ov_node, "OutActors", foreach, "Array")

    # Cast Array Element to HeroCharacter (only hits player heroes, never Boss or other monsters)
    cast_cc = create_node_matching(ge_h, "CastToHeroCharacter", 1600, 0)
    cc_pin = find_cast_out_pin_name(cast_cc)
    link(foreach, "LoopBody", cast_cc, "execute")
    link(foreach, "Array Element", cast_cc, "Object")

    # Check 1: !HitActors.Contains(Target) && Target.IsAlive()
    get_hits = pos(ge_h.add_get_member_variable_node(unreal.Name("HitActors")), 1600, 220)
    contains_hit = pos(ge_h.add_call_function_node("/Script/Engine.KismetArrayLibrary:Array_Contains"), 1820, 220)
    link(get_hits, "HitActors", contains_hit, "TargetArray")
    link(cast_cc, cc_pin, contains_hit, "ItemToFind")
    not_hit = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Not_PreBool"), 2040, 220)
    link(contains_hit, "ReturnValue", not_hit, "A")

    t_alive = pos(ge_h.add_call_function_node("/Script/basic_tps.CombatCharacter:IsAlive"), 1820, 340)
    link(cast_cc, cc_pin, t_alive, "self")

    and_c2 = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 2280, 260)
    link(not_hit, "ReturnValue", and_c2, "A")
    link(t_alive, "ReturnValue", and_c2, "B")

    br_valid_t = pos(ge_h.add_branch_node(), 2020, 0)
    link(cast_cc, "then", br_valid_t, "execute")
    link(and_c2, "ReturnValue", br_valid_t, "Condition")

    # Check 2 (1:1 Visual-Matched Swept Ring Band — SM_Ring_02 actual vertices span [0.8315 * R, 1.00 * R]):
    #   PrevRadius * 0.84 - RingHalfThickness <= DistXY <= CurrentRadius + RingHalfThickness
    #   (RingHalfThickness=15cm accounts for player foot width without hitting 1m ahead of the visible ring!)
    t_loc = pos(ge_h.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), 2260, 620)
    link(cast_cc, cc_pin, t_loc, "self")
    delta_v = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_VectorVector"), 2480, 620)
    link(t_loc, "ReturnValue", delta_v, "A")
    link(get_my_loc, "ReturnValue", delta_v, "B")
    dist_xy = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:VSizeXY"), 2660, 620)
    link(delta_v, "ReturnValue", dist_xy, "A")

    t_cap = pos(ge_h.add_get_member_variable_node(unreal.Name("CapsuleComponent"), "/Script/Engine.Character"), 2260, 780)
    link(cast_cc, cc_pin, t_cap, "self")
    t_hh = pos(ge_h.add_call_function_node("/Script/Engine.CapsuleComponent:GetScaledCapsuleHalfHeight"), 2520, 860)
    link(t_cap, "CapsuleComponent", t_hh, "self")

    get_pr = pos(ge_h.add_get_member_variable_node(unreal.Name("PrevRadius")), 2660, 500)
    inner_r = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Multiply_DoubleDouble"), 2860, 500)
    link(get_pr, "PrevRadius", inner_r, "A")
    set_val(inner_r, "B", "0.84")
    min_r = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 3040, 540)
    link(inner_r, "ReturnValue", min_r, "A")
    link(get_ht, "RingHalfThickness", min_r, "B")
    ge_minr = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 3220, 560)
    link(dist_xy, "ReturnValue", ge_minr, "A")
    link(min_r, "ReturnValue", ge_minr, "B")

    max_r = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 3040, 680)
    link(get_cr, "CurrentRadius", max_r, "A")
    link(get_ht, "RingHalfThickness", max_r, "B")
    le_maxr = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 3220, 680)
    link(dist_xy, "ReturnValue", le_maxr, "A")
    link(max_r, "ReturnValue", le_maxr, "B")

    in_ring = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 3400, 620)
    link(ge_minr, "ReturnValue", in_ring, "A")
    link(le_maxr, "ReturnValue", in_ring, "B")

    # Check 3 (Vertical Jump Clearance): TargetFootZ = TargetLoc.Z - TargetCapsuleHalfHeight
    # HeightAboveWave = TargetFootZ - WaveGroundZ
    # Hit ONLY when -100.0 <= HeightAboveWave <= MaxHitFootHeight (45cm)
    brk_tloc = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), 2520, 980)
    link(t_loc, "ReturnValue", brk_tloc, "InVec")
    foot_z = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 2740, 960)
    link(brk_tloc, "Z", foot_z, "A")
    link(t_hh, "ReturnValue", foot_z, "B")
    get_gz = pos(ge_h.add_get_member_variable_node(unreal.Name("WaveGroundZ")), 2740, 1080)
    h_above = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 2940, 980)
    link(foot_z, "ReturnValue", h_above, "A")
    link(get_gz, "WaveGroundZ", h_above, "B")

    get_maxh = pos(ge_h.add_get_member_variable_node(unreal.Name("MaxHitFootHeight")), 2940, 1100)
    le_maxh = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 3160, 980)
    link(h_above, "ReturnValue", le_maxh, "A")
    link(get_maxh, "MaxHitFootHeight", le_maxh, "B")

    ge_minh = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 3160, 1100)
    link(h_above, "ReturnValue", ge_minh, "A")
    set_val(ge_minh, "B", "-100.0")

    and_z = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 3360, 1020)
    link(le_maxh, "ReturnValue", and_z, "A")
    link(ge_minh, "ReturnValue", and_z, "B")

    and_geo = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 3540, 820)
    link(in_ring, "ReturnValue", and_geo, "A")
    link(and_z, "ReturnValue", and_geo, "B")

    br_hit = pos(ge_h.add_branch_node(), 2360, 0)
    link(br_valid_t, "then", br_hit, "execute")
    link(and_geo, "ReturnValue", br_hit, "Condition")

    # Apply hit once: HitActors.Add(Target) -> Instigator.CombatComp.TryHurtTarget(Target, MyContext) -> Hit VFX + Sound
    add_hit = pos(ge_h.add_call_function_node("/Script/Engine.KismetArrayLibrary:Array_Add"), 2640, 0)
    link(br_hit, "then", add_hit, "execute")
    link(get_hits, "HitActors", add_hit, "TargetArray")
    link(cast_cc, cc_pin, add_hit, "NewItem")

    get_ccomp = pos(ge_h.add_get_member_variable_node(unreal.Name("CombatComp"), "/Script/basic_tps.CombatCharacter"), 2640, 200)
    link(brk_ctx, "Instigator", get_ccomp, "self")
    try_hurt = pos(ge_h.add_call_function_node("/Script/basic_tps.CombatComponent:TryHurtTarget"), 2920, 0)
    link(add_hit, "then", try_hurt, "execute")
    link(get_ccomp, "CombatComp", try_hurt, "self")
    link(cast_cc, cc_pin, try_hurt, "Target")
    link(get_ctx, "MyContext", try_hurt, "EffectContext")

    hit_vfx = pos(ge_h.add_call_function_node("/Script/Niagara.NiagaraFunctionLibrary:SpawnSystemAtLocation"), 3240, 0)
    link(try_hurt, "then", hit_vfx, "execute")
    set_val(hit_vfx, "SystemTemplate", NS_STONE_IMPACT)
    link(t_loc, "ReturnValue", hit_vfx, "Location")
    set_val(hit_vfx, "Scale", "0.9,0.9,0.9")

    hit_sfx = pos(ge_h.add_call_function_node("/Script/Engine.GameplayStatics:PlaySoundAtLocation"), 3600, 0)
    link(hit_vfx, "then", hit_sfx, "execute")
    set_val(hit_sfx, "Sound", SFX_HIT)
    link(t_loc, "ReturnValue", hit_sfx, "Location")
    set_val(hit_sfx, "VolumeMultiplier", "1.15")

    # ---- Helper Function: UpdateVisualScales() ----
    fn_vis = BEL.add_function_graph(bp, "UpdateVisualScales")
    ge_v = BGE.get_graph_editor(fn_vis)
    entry_v = ge_v.list_all_nodes()[0]
    pos(entry_v, 0, 0)

    get_cr_v = pos(ge_v.add_get_member_variable_node(unreal.Name("CurrentRadius")), 0, 180)
    # 3D ring: SM_Ring_02 outer radius = 32.58, rotated Pitch 90 -> X is height (0.95 => 34.4cm), Y/Z are horizontal radius
    div_3d = pos(ge_v.add_call_function_node("/Script/Engine.KismetMathLibrary:Divide_DoubleDouble"), 220, 140)
    link(get_cr_v, "CurrentRadius", div_3d, "A")
    set_val(div_3d, "B", "32.58")
    mk_sc3d = pos(ge_v.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), 400, 140)
    set_val(mk_sc3d, "X", "0.95")
    link(div_3d, "ReturnValue", mk_sc3d, "Y")
    link(div_3d, "ReturnValue", mk_sc3d, "Z")
    get_m3d = pos(ge_v.add_get_member_variable_node(unreal.Name("WaveRingMesh")), 400, 260)
    set_m3d = pos(ge_v.add_call_function_node("/Script/Engine.SceneComponent:SetRelativeScale3D"), 620, 0)
    link(entry_v, "then", set_m3d, "execute")
    link(get_m3d, "WaveRingMesh", set_m3d, "self")
    link(mk_sc3d, "ReturnValue", set_m3d, "NewScale3D")

    # Flat ground ring: SM_Ring_Thin_01 radius = 36.6
    div_2d = pos(ge_v.add_call_function_node("/Script/Engine.KismetMathLibrary:Divide_DoubleDouble"), 220, 380)
    link(get_cr_v, "CurrentRadius", div_2d, "A")
    set_val(div_2d, "B", "36.6")
    mk_sc2d = pos(ge_v.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), 400, 380)
    link(div_2d, "ReturnValue", mk_sc2d, "X")
    link(div_2d, "ReturnValue", mk_sc2d, "Y")
    set_val(mk_sc2d, "Z", "1.0")
    get_m2d = pos(ge_v.add_get_member_variable_node(unreal.Name("WaveGroundMesh")), 620, 380)
    set_m2d = pos(ge_v.add_call_function_node("/Script/Engine.SceneComponent:SetRelativeScale3D"), 940, 0)
    link(set_m3d, "then", set_m2d, "execute")
    link(get_m2d, "WaveGroundMesh", set_m2d, "self")
    link(mk_sc2d, "ReturnValue", set_m2d, "NewScale3D")

    # Compile helper functions so EventGraph can call UpdateVisualScales & CheckAndHitTargets
    BEL.compile_blueprint(bp)

    # ---- EventGraph: BeginPlay & Tick ----
    eg = BEL.find_event_graph(bp)
    ge = BGE.get_graph_editor(eg)
    ev_begin = ge.find_event_node(unreal.Name("ReceiveBeginPlay")) or BEL.add_event_override(bp, unreal.Name("ReceiveBeginPlay"), unreal.IntPoint(0, 0))
    ev_tick = ge.find_event_node(unreal.Name("ReceiveTick")) or BEL.add_event_override(bp, unreal.Name("ReceiveTick"), unreal.IntPoint(0, 680))
    pos(ev_begin, 0, 0)
    pos(ev_tick, 0, 680)

    # BeginPlay:
    #   1. Read params from Cast<BP_SKLG_GroundShockwave>(MyContext.SkillLogic) if valid
    #   2. Snap to Boss Ground Z & record WaveGroundZ
    #   3. Set CurrentRadius = StartRadius
    #   4. Spawn slam impact Niagara + explosion + sound
    #   5. UpdateVisualScales() -> CheckAndHitTargets()
    get_ctx_b = pos(ge.add_get_member_variable_node(unreal.Name("MyContext")), 0, 200)
    brk_ctx_b = create_node_matching(ge, "BreakEffectContext", 180, 200)
    link(get_ctx_b, "MyContext", brk_ctx_b, "EffectContext")

    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    ar.search_all_assets(True)
    ar.scan_paths_synchronous([SKILL_DIR], True)
    sklg_out_pin = find_pin(brk_ctx_b, "SkillLogic", unreal.EdGraphPinDirection.EGPD_OUTPUT)
    try:
        cast_sklg = create_node_matching(ge, "CastToBP_SKLG_GroundShockwave", 360, 0, context_pins=[sklg_out_pin])
    except Exception:
        cast_sklg = create_node_matching(ge, "CastToBP_SKLG_GroundShockwave", 360, 0)
    sklg_pin = find_cast_out_pin_name(cast_sklg)
    link(ev_begin, "then", cast_sklg, "execute")
    link(brk_ctx_b, "SkillLogic", cast_sklg, "Object")

    sklg_cls_path = f"{sklg_path}.BP_SKLG_GroundShockwave_C"
    # Copy 5 tunable params from SKLG
    prev_n = cast_sklg
    prev_pin = "then"
    px = 680
    for pname in ["StartRadius", "MaxRadius", "ExpandSpeed", "RingHalfThickness", "MaxHitFootHeight"]:
        g_p = pos(ge.add_get_member_variable_node(unreal.Name(pname), sklg_cls_path), px, 220)
        link(cast_sklg, sklg_pin, g_p, "self")
        s_p = pos(ge.add_set_member_variable_node(unreal.Name(pname)), px, 0)
        link(prev_n, prev_pin, s_p, "execute")
        link(g_p, pname, s_p, pname)
        prev_n, prev_pin = s_p, "then"
        px += 220

    # Merge both Cast succeeded & Cast failed into InitAfterParams via Set PrevRadius -> Set CurrentRadius
    get_sr = pos(ge.add_get_member_variable_node(unreal.Name("StartRadius")), px, 200)
    set_pr0 = pos(ge.add_set_member_variable_node(unreal.Name("PrevRadius")), px, 0)
    link(prev_n, prev_pin, set_pr0, "execute")
    link(cast_sklg, "CastFailed", set_pr0, "execute")
    link(get_sr, "StartRadius", set_pr0, "PrevRadius")

    set_cr0 = pos(ge.add_set_member_variable_node(unreal.Name("CurrentRadius")), px + 200, 0)
    link(set_pr0, "then", set_cr0, "execute")
    link(get_sr, "StartRadius", set_cr0, "CurrentRadius")
    px += 200

    # Compute Boss ground Z if Instigator valid; fallback to ActorLocation.Z
    isv_ib = pos(ge.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), px + 200, 260)
    link(brk_ctx_b, "Instigator", isv_ib, "Object")
    br_ib = pos(ge.add_branch_node(), px + 260, 0)
    link(set_cr0, "then", br_ib, "execute")
    link(isv_ib, "ReturnValue", br_ib, "Condition")

    i_loc = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), px + 440, 260)
    link(brk_ctx_b, "Instigator", i_loc, "self")
    brk_iloc = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), px + 660, 260)
    link(i_loc, "ReturnValue", brk_iloc, "InVec")
    i_cap = pos(ge.add_get_member_variable_node(unreal.Name("CapsuleComponent"), "/Script/Engine.Character"), px + 440, 380)
    link(brk_ctx_b, "Instigator", i_cap, "self")
    i_hh = pos(ge.add_call_function_node("/Script/Engine.CapsuleComponent:GetScaledCapsuleHalfHeight"), px + 660, 380)
    link(i_cap, "CapsuleComponent", i_hh, "self")
    gnd_z = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), px + 880, 320)
    link(brk_iloc, "Z", gnd_z, "A")
    link(i_hh, "ReturnValue", gnd_z, "B")
    mk_gnd_b = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), px + 1060, 260)
    link(brk_iloc, "X", mk_gnd_b, "X")
    link(brk_iloc, "Y", mk_gnd_b, "Y")
    link(gnd_z, "ReturnValue", mk_gnd_b, "Z")

    set_gz = pos(ge.add_set_member_variable_node(unreal.Name("WaveGroundZ")), px + 540, 0)
    link(br_ib, "then", set_gz, "execute")
    link(gnd_z, "ReturnValue", set_gz, "WaveGroundZ")

    set_aloc = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_SetActorLocation"), px + 800, 0)
    link(set_gz, "then", set_aloc, "execute")
    link(mk_gnd_b, "ReturnValue", set_aloc, "NewLocation")

    # Fallback if Instigator invalid: WaveGroundZ = ActorLocation.Z
    self_loc = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), px + 540, 480)
    brk_sloc = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), px + 760, 480)
    link(self_loc, "ReturnValue", brk_sloc, "InVec")
    set_gz_fb = pos(ge.add_set_member_variable_node(unreal.Name("WaveGroundZ")), px + 540, 140)
    link(br_ib, "else", set_gz_fb, "execute")
    link(brk_sloc, "Z", set_gz_fb, "WaveGroundZ")

    # Slam impact VFX + Explosion + Boom SFX
    slam_loc = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), px + 1140, 180)
    vfx1 = pos(ge.add_call_function_node("/Script/Niagara.NiagaraFunctionLibrary:SpawnSystemAtLocation"), px + 1140, 0)
    link(set_aloc, "then", vfx1, "execute")
    link(set_gz_fb, "then", vfx1, "execute")
    set_val(vfx1, "SystemTemplate", NS_STONE_IMPACT)
    link(slam_loc, "ReturnValue", vfx1, "Location")
    set_val(vfx1, "Scale", "1.8,1.8,1.5")

    vfx2 = pos(ge.add_call_function_node("/Script/Niagara.NiagaraFunctionLibrary:SpawnSystemAtLocation"), px + 1480, 0)
    link(vfx1, "then", vfx2, "execute")
    set_val(vfx2, "SystemTemplate", NS_EXPLOSION)
    link(slam_loc, "ReturnValue", vfx2, "Location")
    set_val(vfx2, "Scale", "1.8,1.8,1.2")

    sfx_slam = pos(ge.add_call_function_node("/Script/Engine.GameplayStatics:PlaySoundAtLocation"), px + 1820, 0)
    link(vfx2, "then", sfx_slam, "execute")
    set_val(sfx_slam, "Sound", SFX_SLAM)
    link(slam_loc, "ReturnValue", sfx_slam, "Location")
    set_val(sfx_slam, "VolumeMultiplier", "1.35")
    set_val(sfx_slam, "PitchMultiplier", "0.70")

    call_vis0 = pos(ge.add_call_function_node(f"{path}.MGEF_GroundShockwave_C:UpdateVisualScales"), px + 2160, 0)
    link(sfx_slam, "then", call_vis0, "execute")
    call_hit0 = pos(ge.add_call_function_node(f"{path}.MGEF_GroundShockwave_C:CheckAndHitTargets"), px + 2420, 0)
    link(call_vis0, "then", call_hit0, "execute")

    # Tick:
    #   PrevRadius = CurrentRadius
    #   CurrentRadius += ExpandSpeed * DeltaSeconds
    #   if PrevRadius >= MaxRadius -> DestroyActor
    #   else -> UpdateVisualScales -> CheckAndHitTargets
    get_cr_t = pos(ge.add_get_member_variable_node(unreal.Name("CurrentRadius")), 0, 820)
    set_pr_t = pos(ge.add_set_member_variable_node(unreal.Name("PrevRadius")), 200, 680)
    link(ev_tick, "then", set_pr_t, "execute")
    link(get_cr_t, "CurrentRadius", set_pr_t, "PrevRadius")

    get_spd = pos(ge.add_get_member_variable_node(unreal.Name("ExpandSpeed")), 200, 840)
    mul_dr = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Multiply_DoubleDouble"), 400, 820)
    link(get_spd, "ExpandSpeed", mul_dr, "A")
    link(ev_tick, "DeltaSeconds", mul_dr, "B")
    add_cr = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 580, 820)
    link(set_pr_t, "Output_Get", add_cr, "A")
    link(mul_dr, "ReturnValue", add_cr, "B")
    set_cr_t = pos(ge.add_set_member_variable_node(unreal.Name("CurrentRadius")), 760, 680)
    link(set_pr_t, "then", set_cr_t, "execute")
    link(add_cr, "ReturnValue", set_cr_t, "CurrentRadius")

    get_maxr = pos(ge.add_get_member_variable_node(unreal.Name("MaxRadius")), 780, 840)
    ge_maxr = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 980, 820)
    link(set_pr_t, "Output_Get", ge_maxr, "A")
    link(get_maxr, "MaxRadius", ge_maxr, "B")

    br_done = pos(ge.add_branch_node(), 1180, 680)
    link(set_cr_t, "then", br_done, "execute")
    link(ge_maxr, "ReturnValue", br_done, "Condition")

    destroy_end = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_DestroyActor"), 1420, 680)
    link(br_done, "then", destroy_end, "execute")

    call_vis_t = pos(ge.add_call_function_node(f"{path}.MGEF_GroundShockwave_C:UpdateVisualScales"), 1420, 820)
    link(br_done, "else", call_vis_t, "execute")
    call_hit_t = pos(ge.add_call_function_node(f"{path}.MGEF_GroundShockwave_C:CheckAndHitTargets"), 1700, 820)
    link(call_vis_t, "then", call_hit_t, "execute")

    # Configure defaults on CDO
    BEL.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cfg = cdo.get_editor_property("effect_config")
    cfg.set_editor_property("spawn_space", unreal.VfxSpawnSpace.WORLD_SPACE_INSTIGATOR)
    cfg.set_editor_property("init_rotation_with_space_actor", True)
    cfg.set_editor_property("always_rotation_with_space_actor", False)
    cfg.set_editor_property("hurt_target_when_hit", False)
    cfg.set_editor_property("life_span", 2.2)
    cdo.set_editor_property("effect_config", cfg)
    cdo.set_editor_property("StartRadius", 90.0)
    cdo.set_editor_property("MaxRadius", 1150.0)
    cdo.set_editor_property("ExpandSpeed", 760.0)
    cdo.set_editor_property("RingHalfThickness", 15.0)
    cdo.set_editor_property("MaxHitFootHeight", 32.0)
    cdo.set_editor_property("OverlapObjectTypes", [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY3])  # Pawn

    verify_and_save_bp(bp, path)
    return bp, path


# ------------------------------------------------------------------ 6. Finalize BP_SKLG_GroundShockwave & SkillBaseVo
def finalize_sklg(sklg_bp, sklg_path, tele_path, wave_path):
    tele_cls = unreal.load_class(None, f"{tele_path}.MGEF_GroundWaveTelegraph_C")
    wave_cls = unreal.load_class(None, f"{wave_path}.MGEF_GroundShockwave_C")
    set_cdo_defaults(sklg_bp, {
        "magic_effect_class_list": [tele_cls, wave_cls],
    })
    verify_and_save_bp(sklg_bp, sklg_path)


def update_skill_table():
    dt = unreal.load_asset("/Game/TableData/SkillBaseVo")
    dfl = unreal.DataTableFunctionLibrary
    rows = list(csv.reader(io.StringIO(dfl.export_data_table_to_csv_string(dt))))
    header, body = rows[0], [r for r in rows[1:] if r]
    col = {h: i for i, h in enumerate(header)}

    # Remove old row if exists
    body = [r for r in body if r[0] != "BossGroundShockwave" and r[col["ID"]] != "200011"]
    new_row = [""] * len(header)
    vals = {
        "---": "BossGroundShockwave",
        "ID": "200011",
        "MagName": "震地冲击波",
        "skillVisualDataID": "Enemy/BP_SKLG_GroundShockwave",
        "level": "1",
        "effectLevel": "0",
        "TargetType": "0",
        "GroupTargets": "1",
        "allowMiss": "0",
        "EffectType": "1",
        "Spell": "0",
        "needLevel": "0",
        "needExp": "0",
        "distanceTarget": "950",
        "CD": "9500",
        "MaxCharges": "1",
        "icon": "",
        "desc": "重击地面并向外释放高速低空环形冲击波，不可格挡；冲击波到达时闪避穿过（闪避开头有短暂无敌）。",
        "extraValues": "",
    }
    for k, v in vals.items():
        if k in col:
            new_row[col[k]] = v
    body.append(new_row)

    buf = io.StringIO()
    csv.writer(buf, lineterminator="\n").writerows([header] + body)
    ok = dfl.fill_data_table_from_csv_string(dt, buf.getvalue())
    EAL.save_loaded_asset(dt, False)
    w(f"SkillBaseVo updated (200011 BossGroundShockwave): ok={ok}")


try:
    mi_tel, mi_ring, mi_glow = build_materials()
    am = build_montage()
    sklg_bp, sklg_path = create_sklg_shell(am)
    tele_bp, tele_path = build_telegraph_mgef(mi_tel, mi_glow)
    wave_bp, wave_path = build_shockwave_mgef(mi_ring, mi_glow, sklg_path)
    finalize_sklg(sklg_bp, sklg_path, tele_path, wave_path)
    update_skill_table()
    w("ALL SKILL ASSETS BUILT OK")
except Exception:
    w("FATAL:", traceback.format_exc())

open(OUT, "w", encoding="utf-8").write("\n".join(log))
print("DONE, wrote", OUT)
