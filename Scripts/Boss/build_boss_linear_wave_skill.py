# -*- coding: utf-8 -*-
"""
第一关 Boss（腐朽骷髅王 1119）专属线性攻击：幽冥裂斩波（ID 200013）
—— 资产与技能逻辑生成脚本（纯资产/蓝图，零 C++ 侵入，可重复执行）

设计定位（与震地冲击波 200011 形成“跳 vs 举盾”互补双机制）：
  - 震地冲击波 (200011)：橙红贴地 360° 扩散低环，不可举盾格挡（bUnblockable=true）→ 必须跳跃 (Space)
  - 幽冥裂斩波 (200013)：幽青/冰蓝高墙式直线剑气波（长 12.5m、宽 2.2m、高 2.4m），
    蓄力前半段追踪玩家朝向、临发前锁定方向，垂直覆盖 -80~260cm（跳跃无法越过）、速度 2800 cm/s，
    bUnblockable=false → 玩家正面按住 Ctrl 举盾即可完美格挡（免伤 + 少量体力 + 金属震盾反馈）！

生成内容：
  1. 材质实例（/Game/CombatActors/MagicEffect/BossLinearWave/）：
     - MI_BossLinearWave_Telegraph  直线预警通道（幽青半透明）
     - MI_BossLinearWave_Edge       通道两侧高亮边界轨与拖尾（冰青白光）
     - MI_BossLinearWave_Wave       高墙式直线剑气波主体（炽亮苍蓝剑气）
  2. 蒙太奇（/Game/TableDataExtra/Skills/Enemy/AM_SkeletonKing_LinearWave）：
     - 使用 Warlord 专属动作 2H_skeleton_specal_attack_A，RateScale = 0.52（前摇 ~0.92s，总长 ~2.24s）
     - 0.03s 触发 SpawnChargeEffect（尖锐战吼 + 12.5m 直线通道预警）
     - 0.48s（实时 ~0.92s）触发 SpawnExecuteEffect（高速高墙式直线剑气波）
     - 附带 State.Busy.LockSkill / State.Busy.LockMove
  3. 技能逻辑蓝图（/Game/TableDataExtra/Skills/Enemy/BP_SKLG_LinearWave）：
     - DamagePercent = 140，BaseHarm = 0，bUseGearElements = true，bUnblockable = false
     - 暴露全部可调参数：WaveLength=1250, WaveSpeed=2800, WaveHalfWidth=110, WaveThickness=90, MinHitHeight=-80, MaxHitHeight=260
  4. 预警特效（MGEF_LinearWaveTelegraph）：
     - 跟随 Boss 地面位置与水平朝向（蓄力追踪段随 Boss 转向，锁定后静止指示发射路径）
     - 展示 12.5m × 2.2m 地面通道 + 两侧光轨 + 纵向高墙虚影 + 由近及远充能光带；Boss 死亡或停止动作自动销毁
  5. 直线剑气波本体（MGEF_LinearWaveBeam）：
     - 从 Boss 身前沿锁定方向以 2800 cm/s 高速推进至 12.5m
     - 逐帧连续扫掠矩形段 + 垂直高度判定（防止高速穿模），单次施法每名目标至多命中一次
     - 走标准 CombatComp->TryHurtTarget 伤害流水线（玩家正面按 Ctrl 举盾由 HeroCharacter::TryGuardHit 完美免伤挡下）
  6. 技能表（/Game/TableData/SkillBaseVo）：写入行 BossLinearWave（ID 200013，CD 8000ms，距离 1100）
"""
import csv
import io
import os
import traceback
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "BossLinearWaveSkillBuild.txt")
log = []

def w(*a):
    s = " ".join(str(x) for x in a)
    log.append(s)
    unreal.log("[BossLinearWave] " + s)

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
BEL = unreal.BlueprintEditorLibrary
BGE = unreal.BlueprintGraphEditor
PIN = unreal.BlueprintGraphPinLibrary
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDFL = unreal.SubobjectDataBlueprintFunctionLibrary

VFX_DIR = "/Game/CombatActors/MagicEffect/BossLinearWave"
SKILL_DIR = "/Game/TableDataExtra/Skills/Enemy"

PARENT_BLEND_MAT = "/Game/VFX/Niagara_FX_01/Materials/M_2Corlor_Blend_01"
MESH_PLANE = "/Game/ARPGVFXPack02/Mesh/SM_Plane_01_Noise"  # 102.4 x 102.4 flat quad in local XY
SRC_WARLORD_ANIM = "/Game/SkeletonArmy/Animations/Warlord/2H_skeleton_specal_attack_A"
EMITTER_CLASS_PATH = "/Game/CombatActors/MagicEffectEmitter/MGEFET_SkillAnimEvent.MGEFET_SkillAnimEvent_C"
AN_SKILL_ANIM_PATH = "/Game/AnimNotifies/AN_SkillAnim.AN_SkillAnim_C"

NS_IMPACT = "/Game/ARPGVFXPack02/NS/Impack/NS_Impack.NS_Impack"
SFX_ROAR = "/Game/Sword_Fighting_SFX/Cues/Battle_Roar_11_Cue.Battle_Roar_11_Cue"
SFX_SLASH = "/Game/Sword_Fighting_SFX/Cues/Sword_Slash_Flesh_And_Bones_3_Cue.Sword_Slash_Flesh_And_Bones_3_Cue"
SFX_HIT = "/Game/Sword_Fighting_SFX/Cues/Sword_Hit_Flesh_3_Cue.Sword_Hit_Flesh_3_Cue"


# ------------------------------------------------------------------ Helpers
def ensure_dir(path):
    if not EAL.does_directory_exist(path):
        EAL.make_directory(path)


def make_blend_mi(name, dark_rgba, light_rgba, emissive):
    ensure_dir(VFX_DIR)
    full = f"{VFX_DIR}/{name}"
    if EAL.does_asset_exist(full):
        mi = unreal.load_asset(full)
    else:
        mi = AT.create_asset(name, VFX_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    parent = unreal.load_asset(PARENT_BLEND_MAT)
    MEL.set_material_instance_parent(mi, parent)
    MEL.set_material_instance_vector_parameter_value(mi, "Color_Dark", unreal.LinearColor(*dark_rgba))
    MEL.set_material_instance_vector_parameter_value(mi, "Color_Light", unreal.LinearColor(*light_rgba))
    MEL.set_material_instance_scalar_parameter_value(mi, "EmissivePower", float(emissive))
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi, False)
    w("MI ready:", full)
    return mi


def make_double_type():
    for name in ("real", "double", "float"):
        t = BEL.get_basic_type_by_name(unreal.Name(name))
        txt = BEL.pin_type_to_text(t)
        if "real" in txt or "float" in txt or "double" in txt:
            return t
    return BEL.pin_type_from_text("real")


def make_vector_type():
    vec_struct = unreal.find_object(None, "/Script/CoreUObject.Vector")
    return BEL.get_struct_type(vec_struct)


def recreate_blueprint(asset_path, parent_class):
    folder, _ = asset_path.rsplit("/", 1)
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


def add_var(bp, name, pin_type, category="Config", editable=True):
    existing = [str(n) for n in BEL.list_member_variable_names(bp)]
    if name not in existing:
        ok = BEL.add_member_variable(bp, unreal.Name(name), pin_type)
        if not ok:
            w(f"  WARN add_member_variable {name} returned False")
    if category:
        BEL.set_blueprint_variable_category(bp, unreal.Name(name), unreal.Text(category))
    BEL.set_blueprint_variable_instance_editable(bp, unreal.Name(name), editable)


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
    if not PIN.try_create_connection(po, pi):
        raise RuntimeError(f"Failed connect {BEL.get_node_title(n_out)}.{p_out} -> {BEL.get_node_title(n_in)}.{p_in}")


def set_val(node, pin_name, val):
    p = find_pin(node, pin_name, unreal.EdGraphPinDirection.EGPD_INPUT)
    if not PIN.set_pin_value(p, str(val)):
        raise RuntimeError(f"Failed set_pin_value {BEL.get_node_title(node)}.{pin_name} = {val!r}")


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
        sample = [str(x) for x in avail[:40]]
        raise RuntimeError(f"Could not find node matching {cands} in {len(avail)} nodes. Sample: {sample}")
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


def get_root_handle(bp):
    handles = SDS.k2_gather_subobject_data_for_blueprint(bp)
    parent_handle = handles[1] if len(handles) > 1 else handles[0]
    for h in handles:
        d = SDS.k2_find_subobject_data_from_handle(h)
        if SDFL.is_root_component(d):
            parent_handle = h
            break
    return parent_handle


def add_scs_scene_comp(bp, comp_name, loc=(0, 0, 0), pitch=0.0, yaw=0.0, roll=0.0, scale=(1, 1, 1), parent_handle=None):
    handles = SDS.k2_gather_subobject_data_for_blueprint(bp)
    comp = None
    found_handle = None
    for h in handles:
        d = SDS.k2_find_subobject_data_from_handle(h)
        obj = SDFL.get_associated_object(d)
        if obj and (obj.get_name() == comp_name or obj.get_name() == f"{comp_name}_GEN_VARIABLE"):
            comp = obj
            found_handle = h
            break
    if comp is None:
        ph = parent_handle if parent_handle is not None else get_root_handle(bp)
        params = unreal.AddNewSubobjectParams()
        params.set_editor_property("parent_handle", ph)
        params.set_editor_property("new_class", unreal.SceneComponent)
        params.set_editor_property("blueprint_context", bp)
        found_handle, fail_reason = SDS.add_new_subobject(params)
        if str(fail_reason) != "":
            w("  SCS scene warn:", comp_name, fail_reason)
        SDS.rename_subobject(found_handle, unreal.Text(comp_name))
        data = SDS.k2_find_subobject_data_from_handle(found_handle)
        comp = SDFL.get_associated_object(data) or SDFL.get_object(data)
    comp.set_editor_property("relative_location", unreal.Vector(*loc))
    comp.set_editor_property("relative_rotation", unreal.Rotator(pitch=pitch, yaw=yaw, roll=roll))
    comp.set_editor_property("relative_scale3d", unreal.Vector(*scale))
    return comp, found_handle


def add_scs_static_mesh(bp, comp_name, mesh_path, mat_obj, loc=(0, 0, 0), pitch=0.0, yaw=0.0, roll=0.0, scale=(1, 1, 1), parent_handle=None):
    handles = SDS.k2_gather_subobject_data_for_blueprint(bp)
    comp = None
    for h in handles:
        d = SDS.k2_find_subobject_data_from_handle(h)
        obj = SDFL.get_associated_object(d)
        if obj and (obj.get_name() == comp_name or obj.get_name() == f"{comp_name}_GEN_VARIABLE"):
            comp = obj
            break
    if comp is None:
        ph = parent_handle if parent_handle is not None else get_root_handle(bp)
        params = unreal.AddNewSubobjectParams()
        params.set_editor_property("parent_handle", ph)
        params.set_editor_property("new_class", unreal.StaticMeshComponent)
        params.set_editor_property("blueprint_context", bp)
        new_handle, fail_reason = SDS.add_new_subobject(params)
        if str(fail_reason) != "":
            w("  SCS mesh warn:", comp_name, fail_reason)
        SDS.rename_subobject(new_handle, unreal.Text(comp_name))
        data = SDS.k2_find_subobject_data_from_handle(new_handle)
        comp = SDFL.get_associated_object(data) or SDFL.get_object(data)
    comp.set_editor_property("static_mesh", unreal.load_asset(mesh_path))
    if mat_obj:
        comp.set_material(0, mat_obj)
    comp.set_editor_property("relative_location", unreal.Vector(*loc))
    comp.set_editor_property("relative_rotation", unreal.Rotator(pitch=pitch, yaw=yaw, roll=roll))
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
        for b in ge.list_nodes_with_errors():
            errs.append(f"{g.get_name()}: {BEL.get_node_title(b)}")
    if errs:
        w("  BP COMPILE ERRORS on", path, errs)
        raise RuntimeError(f"Blueprint {path} has {len(errs)} graph errors: {errs}")
    w("  BP compiled cleanly (0 graph errors):", path)
    EAL.save_loaded_asset(bp, False)


# ------------------------------------------------------------------ 1. Materials (Distinct Spectral Cyan-Azure!)
def build_materials():
    # High-contrast vs GroundShockwave's orange-red lava ring:
    # Orange-Red Low Ground Ring = JUMP (Space) | Spectral Cyan-Blue Tall Corridor = RAISE SHIELD (Ctrl)
    mi_tel = make_blend_mi(
        "MI_BossLinearWave_Telegraph",
        dark_rgba=(0.02, 0.22, 0.85, 1.0),
        light_rgba=(1.2, 8.5, 18.0, 1.0),
        emissive=4.8,
    )
    mi_edge = make_blend_mi(
        "MI_BossLinearWave_Edge",
        dark_rgba=(0.08, 0.65, 1.0, 1.0),
        light_rgba=(4.5, 22.0, 34.0, 1.0),
        emissive=9.0,
    )
    mi_wave = make_blend_mi(
        "MI_BossLinearWave_Wave",
        dark_rgba=(0.05, 0.45, 1.0, 1.0),
        light_rgba=(10.0, 26.0, 42.0, 1.0),
        emissive=14.0,
    )
    return mi_tel, mi_edge, mi_wave


# ------------------------------------------------------------------ 2. Montage AM_SkeletonKing_LinearWave
def build_montage():
    ensure_dir(SKILL_DIR)
    am_path = f"{SKILL_DIR}/AM_SkeletonKing_LinearWave"
    seq = unreal.load_asset(SRC_WARLORD_ANIM)
    if not seq:
        raise RuntimeError(f"Cannot load Warlord anim: {SRC_WARLORD_ANIM}")

    am = unreal.load_asset(am_path) if EAL.does_asset_exist(am_path) else None
    need_create = am is None
    if am is not None:
        if am.get_editor_property("skeleton") != seq.get_editor_property("skeleton"):
            EAL.delete_asset(am_path)
            need_create = True
    if need_create:
        f = unreal.AnimMontageFactory()
        f.set_editor_property("source_animation", seq)
        f.set_editor_property("target_skeleton", seq.get_editor_property("skeleton"))
        am = AT.create_asset("AM_SkeletonKing_LinearWave", SKILL_DIR, unreal.AnimMontage, f)
    if not am:
        raise RuntimeError(f"Failed to create montage {am_path}")

    am.modify()
    # 2H_skeleton_specal_attack_A: len 1.167s, hand speed peak 0.446s, reach peak 0.532s
    # RateScale = 0.52 => Execute at 0.48s anim time ~= 0.92s real wind-up; total ~2.24s
    am.set_editor_property("rate_scale", 0.52)

    al = unreal.AnimationLibrary
    al.remove_all_animation_notify_tracks(am)
    al.add_animation_notify_track(am, unreal.Name("SkillEvents"), unreal.LinearColor(0.15, 0.78, 1.0, 1.0))
    al.add_animation_notify_track(am, unreal.Name("ActionLocks"), unreal.LinearColor(0.9, 0.2, 0.2, 1.0))

    an_cls = unreal.load_class(None, AN_SKILL_ANIM_PATH)
    lock_cls = unreal.load_class(None, "/Script/basic_tps.ANS_CombatActionLock")

    t_charge = unreal.GameplayTag()
    t_charge.import_text('(TagName="SkillAnimEvent.SpawnChargeEffect")')
    n_charge = al.add_animation_notify_event(am, unreal.Name("SkillEvents"), 0.03, an_cls)
    n_charge.set_editor_property("EventTag", t_charge)

    t_exec = unreal.GameplayTag()
    t_exec.import_text('(TagName="SkillAnimEvent.SpawnExecuteEffect")')
    n_exec = al.add_animation_notify_event(am, unreal.Name("SkillEvents"), 0.48, an_cls)
    n_exec.set_editor_property("EventTag", t_exec)

    ls = al.add_animation_notify_state_event(am, unreal.Name("ActionLocks"), 0.02, 1.10, lock_cls)
    t_ls = unreal.GameplayTag()
    t_ls.import_text('(TagName="State.Busy.LockSkill")')
    ls.set_editor_property("lock_tag", t_ls)

    lm = al.add_animation_notify_state_event(am, unreal.Name("ActionLocks"), 0.02, 1.10, lock_cls)
    t_lm = unreal.GameplayTag()
    t_lm.import_text('(TagName="State.Busy.LockMove")')
    lm.set_editor_property("lock_tag", t_lm)

    EAL.save_loaded_asset(am, False)
    w(f"Montage ready: {am_path} len={am.get_play_length():.3f} rate={am.get_editor_property('rate_scale')}")
    return am


# ------------------------------------------------------------------ 3. BP_SKLG_LinearWave
def create_sklg_shell(am):
    path = f"{SKILL_DIR}/BP_SKLG_LinearWave"
    bp = recreate_blueprint(path, unreal.SkillLogicBase)
    float_t = make_double_type()

    for vname in ("WaveLength", "WaveSpeed", "WaveHalfWidth", "WaveThickness", "MinHitHeight", "MaxHitHeight"):
        add_var(bp, vname, float_t, category="Boss|LinearWave", editable=True)

    emitter_cls = unreal.load_class(None, EMITTER_CLASS_PATH)
    set_cdo_defaults(bp, {
        "damage_percent": 140,
        "base_harm": 0,
        "use_gear_elements": True,
        "unblockable": False,  # 关键：可被英雄正面举盾完美格挡！
        "skill_montage": am,
        "magic_effect_emitter_class": emitter_cls,
        "WaveLength": 1250.0,
        "WaveSpeed": 2800.0,
        "WaveHalfWidth": 110.0,
        "WaveThickness": 90.0,
        "MinHitHeight": -80.0,
        "MaxHitHeight": 260.0,
    })
    verify_and_save_bp(bp, path)
    return bp, path


# ------------------------------------------------------------------ 4. MGEF_LinearWaveTelegraph
def build_telegraph_mgef(mi_tel, mi_edge):
    path = f"{VFX_DIR}/MGEF_LinearWaveTelegraph"
    bp = recreate_blueprint(path, unreal.MagicEffect)

    L = 1250.0
    W = 220.0
    sx = L / 102.4
    sy = W / 102.4

    # Ground corridor + crisp left/right border rails + tall mid-air warning sheet (signals cannot jump over!)
    add_scs_static_mesh(bp, "LaneFloor", MESH_PLANE, mi_tel, loc=(L * 0.5, 0.0, 8.0), scale=(sx, sy, 1.0))
    add_scs_static_mesh(bp, "RailLeft", MESH_PLANE, mi_edge, loc=(L * 0.5, -W * 0.5, 14.0), scale=(sx, 0.22, 1.0))
    add_scs_static_mesh(bp, "RailRight", MESH_PLANE, mi_edge, loc=(L * 0.5, W * 0.5, 14.0), scale=(sx, 0.22, 1.0))
    add_scs_static_mesh(bp, "MidAirGuide", MESH_PLANE, mi_tel, loc=(L * 0.5, 0.0, 115.0), roll=90.0, scale=(sx, 1.85, 1.0))

    # Inner forward-filling charge bar: scales X from 0.05 -> 1.0 over ChargeDuration
    _, fill_pivot_h = add_scs_scene_comp(bp, "ChargeFillPivot", loc=(0.0, 0.0, 12.0), scale=(0.05, 1.0, 1.0))
    add_scs_static_mesh(bp, "ChargeFill", MESH_PLANE, mi_edge, loc=(L * 0.5, 0.0, 0.0), scale=(sx, sy * 0.86, 1.0), parent_handle=fill_pivot_h)

    float_t = make_double_type()
    add_var(bp, "ElapsedTime", float_t, category="Telegraph", editable=False)
    add_var(bp, "ChargeDuration", float_t, category="Telegraph", editable=True)
    BEL.compile_blueprint(bp)

    eg = BEL.find_event_graph(bp)
    ge = BGE.get_graph_editor(eg)
    ev_begin = ge.find_event_node(unreal.Name("ReceiveBeginPlay")) or BEL.add_event_override(bp, unreal.Name("ReceiveBeginPlay"), unreal.IntPoint(0, 0))
    ev_tick = ge.find_event_node(unreal.Name("ReceiveTick")) or BEL.add_event_override(bp, unreal.Name("ReceiveTick"), unreal.IntPoint(0, 560))
    pos(ev_begin, 0, 0)
    pos(ev_tick, 0, 560)

    def wire_snap_to_boss(exec_in_node, exec_in_pin, inst_node, inst_pin, bx, by):
        """Snap self to Instigator ground location and horizontal yaw rotation; returns (last_exec_node, gnd_vec_node)."""
        g_loc = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), bx, by + 220)
        link(inst_node, inst_pin, g_loc, "self")
        brk_l = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), bx + 200, by + 220)
        link(g_loc, "ReturnValue", brk_l, "InVec")

        g_cap = pos(ge.add_get_member_variable_node(unreal.Name("CapsuleComponent"), "/Script/Engine.Character"), bx, by + 330)
        link(inst_node, inst_pin, g_cap, "self")
        g_hh = pos(ge.add_call_function_node("/Script/Engine.CapsuleComponent:GetScaledCapsuleHalfHeight"), bx + 200, by + 330)
        link(g_cap, "CapsuleComponent", g_hh, "self")

        sub_z = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), bx + 420, by + 270)
        link(brk_l, "Z", sub_z, "A")
        link(g_hh, "ReturnValue", sub_z, "B")
        mk_gnd = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), bx + 580, by + 220)
        link(brk_l, "X", mk_gnd, "X")
        link(brk_l, "Y", mk_gnd, "Y")
        link(sub_z, "ReturnValue", mk_gnd, "Z")

        g_rot = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_GetActorRotation"), bx, by + 440)
        link(inst_node, inst_pin, g_rot, "self")
        brk_r = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakRotator"), bx + 200, by + 440)
        link(g_rot, "ReturnValue", brk_r, "InRot")
        mk_r = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeRotator"), bx + 420, by + 440)
        set_val(mk_r, "Roll", "0.0")
        set_val(mk_r, "Pitch", "0.0")
        link(brk_r, "Yaw", mk_r, "Yaw")

        set_lr = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_SetActorLocationAndRotation"), bx + 780, by)
        link(exec_in_node, exec_in_pin, set_lr, "execute")
        link(mk_gnd, "ReturnValue", set_lr, "NewLocation")
        link(mk_r, "ReturnValue", set_lr, "NewRotation")
        return set_lr, mk_gnd

    # --- BeginPlay ---
    g_ctx1 = pos(ge.add_get_member_variable_node(unreal.Name("MyContext")), 0, 150)
    brk_ctx1 = create_node_matching(ge, "BreakEffectContext", 180, 150)
    link(g_ctx1, "MyContext", brk_ctx1, "EffectContext")
    isv1 = pos(ge.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), 380, 150)
    link(brk_ctx1, "Instigator", isv1, "Object")
    br1 = pos(ge.add_branch_node(), 540, 0)
    link(ev_begin, "then", br1, "execute")
    link(isv1, "ReturnValue", br1, "Condition")

    set_lr1, mk_gnd1 = wire_snap_to_boss(br1, "then", brk_ctx1, "Instigator", 740, 0)

    play_roar = pos(ge.add_call_function_node("/Script/Engine.GameplayStatics:PlaySoundAtLocation"), 1840, 0)
    link(set_lr1, "then", play_roar, "execute")
    set_val(play_roar, "Sound", SFX_ROAR)
    link(mk_gnd1, "ReturnValue", play_roar, "Location")
    set_val(play_roar, "VolumeMultiplier", "1.30")
    set_val(play_roar, "PitchMultiplier", "1.15")

    # --- Tick ---
    g_el = pos(ge.add_get_member_variable_node(unreal.Name("ElapsedTime")), 0, 700)
    add_el = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 180, 700)
    link(g_el, "ElapsedTime", add_el, "A")
    link(ev_tick, "DeltaSeconds", add_el, "B")
    set_el = pos(ge.add_set_member_variable_node(unreal.Name("ElapsedTime")), 360, 560)
    link(ev_tick, "then", set_el, "execute")
    link(add_el, "ReturnValue", set_el, "ElapsedTime")

    g_ctx2 = pos(ge.add_get_member_variable_node(unreal.Name("MyContext")), 200, 820)
    brk_ctx2 = create_node_matching(ge, "BreakEffectContext", 380, 820)
    link(g_ctx2, "MyContext", brk_ctx2, "EffectContext")
    isv2 = pos(ge.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), 580, 780)
    link(brk_ctx2, "Instigator", isv2, "Object")
    br_v2 = pos(ge.add_branch_node(), 740, 560)
    link(set_el, "then", br_v2, "execute")
    link(isv2, "ReturnValue", br_v2, "Condition")

    is_alive = pos(ge.add_call_function_node("/Script/basic_tps.CombatCharacter:IsAlive"), 740, 780)
    link(brk_ctx2, "Instigator", is_alive, "self")
    g_mesh = pos(ge.add_get_member_variable_node(unreal.Name("Mesh"), "/Script/Engine.Character"), 740, 880)
    link(brk_ctx2, "Instigator", g_mesh, "self")
    g_anim = pos(ge.add_call_function_node("/Script/Engine.SkeletalMeshComponent:GetAnimInstance"), 940, 880)
    link(g_mesh, "Mesh", g_anim, "self")
    is_play = pos(ge.add_call_function_node("/Script/Engine.AnimInstance:IsAnyMontagePlaying"), 1160, 880)
    link(g_anim, "ReturnValue", is_play, "self")
    and_ok = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 1380, 820)
    link(is_alive, "ReturnValue", and_ok, "A")
    link(is_play, "ReturnValue", and_ok, "B")

    br_act = pos(ge.add_branch_node(), 1560, 560)
    link(br_v2, "then", br_act, "execute")
    link(and_ok, "ReturnValue", br_act, "Condition")

    d1 = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_DestroyActor"), 960, 680)
    link(br_v2, "else", d1, "execute")
    d2 = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_DestroyActor"), 1760, 680)
    link(br_act, "else", d2, "execute")

    set_lr2, _ = wire_snap_to_boss(br_act, "then", brk_ctx2, "Instigator", 1800, 560)

    # Animate ChargeFillPivot X scale 0.05 -> 1.0
    g_dur = pos(ge.add_get_member_variable_node(unreal.Name("ChargeDuration")), 2400, 960)
    div_a = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Divide_DoubleDouble"), 2580, 960)
    link(set_el, "Output_Get", div_a, "A")
    link(g_dur, "ChargeDuration", div_a, "B")
    clamp_a = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:FClamp"), 2760, 960)
    link(div_a, "ReturnValue", clamp_a, "Value")
    set_val(clamp_a, "Min", "0.0")
    set_val(clamp_a, "Max", "1.0")

    lerp_x = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Lerp"), 2960, 960)
    set_val(lerp_x, "A", "0.05")
    set_val(lerp_x, "B", "1.0")
    link(clamp_a, "ReturnValue", lerp_x, "Alpha")

    mk_sc = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), 3140, 960)
    link(lerp_x, "ReturnValue", mk_sc, "X")
    set_val(mk_sc, "Y", "1.0")
    set_val(mk_sc, "Z", "1.0")

    g_piv = pos(ge.add_get_member_variable_node(unreal.Name("ChargeFillPivot")), 2960, 820)
    set_sc = pos(ge.add_call_function_node("/Script/Engine.SceneComponent:SetRelativeScale3D"), 2900, 560)
    link(set_lr2, "then", set_sc, "execute")
    link(g_piv, "ChargeFillPivot", set_sc, "self")
    link(mk_sc, "ReturnValue", set_sc, "NewScale3D")

    BEL.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cfg = cdo.get_editor_property("effect_config")
    cfg.set_editor_property("spawn_space", unreal.VfxSpawnSpace.WORLD_SPACE_INSTIGATOR)
    cfg.set_editor_property("init_rotation_with_space_actor", True)
    cfg.set_editor_property("always_rotation_with_space_actor", False)
    cfg.set_editor_property("hurt_target_when_hit", False)
    cfg.set_editor_property("life_span", 0.92)
    cdo.set_editor_property("effect_config", cfg)
    cdo.set_editor_property("ChargeDuration", 0.88)

    verify_and_save_bp(bp, path)
    return bp, path


# ------------------------------------------------------------------ 5. MGEF_LinearWaveBeam (Advancing Tall Wall Wave)
def build_beam_mgef(mi_wave, mi_edge, sklg_path):
    path = f"{VFX_DIR}/MGEF_LinearWaveBeam"
    bp = recreate_blueprint(path, unreal.MagicEffect)

    # WaveFrontPivot slides forward along local +X from 80 -> WaveLength
    _, front_h = add_scs_scene_comp(bp, "WaveFrontPivot", loc=(80.0, 0.0, 0.0))
    # Tall vertical wall facing +X (235cm wide x 235cm tall, visually unmistakable as un-jumpable!)
    add_scs_static_mesh(bp, "WaveWallCore", MESH_PLANE, mi_wave, loc=(0.0, 0.0, 122.0), pitch=90.0, scale=(2.30, 2.30, 1.0), parent_handle=front_h)
    add_scs_static_mesh(bp, "WaveWallCrest", MESH_PLANE, mi_edge, loc=(-26.0, 0.0, 118.0), pitch=68.0, scale=(2.15, 2.45, 1.0), parent_handle=front_h)
    add_scs_static_mesh(bp, "WaveGroundWake", MESH_PLANE, mi_edge, loc=(-90.0, 0.0, 10.0), scale=(2.2, 2.2, 1.0), parent_handle=front_h)
    add_scs_static_mesh(bp, "WaveFinLeft", MESH_PLANE, mi_edge, loc=(-85.0, -108.0, 105.0), roll=90.0, scale=(2.0, 1.85, 1.0), parent_handle=front_h)
    add_scs_static_mesh(bp, "WaveFinRight", MESH_PLANE, mi_edge, loc=(-85.0, 108.0, 105.0), roll=90.0, scale=(2.0, 1.85, 1.0), parent_handle=front_h)

    float_t = make_double_type()
    vec_t = make_vector_type()
    actor_arr_t = BEL.get_array_type(BEL.get_object_reference_type(unreal.Actor))
    obj_type_enum = unreal.find_object(None, "/Script/Engine.EObjectTypeQuery")
    obj_type_arr_t = BEL.get_array_type(BEL.get_enum_type(obj_type_enum))

    for v in ("WaveLength", "WaveSpeed", "WaveHalfWidth", "WaveThickness", "MinHitHeight", "MaxHitHeight"):
        add_var(bp, v, float_t, category="LinearWave", editable=True)
    for v in ("CurrentDist", "PrevDist", "WaveGroundZ"):
        add_var(bp, v, float_t, category="LinearWave|Runtime", editable=False)
    for v in ("StartLocation", "ForwardDir", "RightDir"):
        add_var(bp, v, vec_t, category="LinearWave|Runtime", editable=False)
    add_var(bp, "HitActors", actor_arr_t, category="LinearWave|Runtime", editable=False)
    add_var(bp, "OverlapObjectTypes", obj_type_arr_t, category="LinearWave|Runtime", editable=False)

    BEL.compile_blueprint(bp)

    # ---- Helper Function 1: UpdateVisualTransform() ----
    fn_vis = BEL.add_function_graph(bp, "UpdateVisualTransform")
    ge_v = BGE.get_graph_editor(fn_vis)
    entry_v = ge_v.list_all_nodes()[0]
    pos(entry_v, 0, 0)

    g_cd_v = pos(ge_v.add_get_member_variable_node(unreal.Name("CurrentDist")), 0, 180)
    mk_pos = pos(ge_v.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), 220, 180)
    link(g_cd_v, "CurrentDist", mk_pos, "X")
    set_val(mk_pos, "Y", "0.0")
    set_val(mk_pos, "Z", "0.0")
    g_fp = pos(ge_v.add_get_member_variable_node(unreal.Name("WaveFrontPivot")), 220, 320)
    set_rl = pos(ge_v.add_call_function_node("/Script/Engine.SceneComponent:K2_SetRelativeLocation"), 500, 0)
    link(entry_v, "then", set_rl, "execute")
    link(g_fp, "WaveFrontPivot", set_rl, "self")
    link(mk_pos, "ReturnValue", set_rl, "NewLocation")

    # ---- Helper Function 2: CheckAndHitTargets() ----
    fn_hit = BEL.add_function_graph(bp, "CheckAndHitTargets")
    ge_h = BGE.get_graph_editor(fn_hit)
    entry_h = ge_h.list_all_nodes()[0]
    pos(entry_h, 0, 0)

    g_ctx = pos(ge_h.add_get_member_variable_node(unreal.Name("MyContext")), 0, 180)
    brk_ctx = create_node_matching(ge_h, "BreakEffectContext", 180, 180)
    link(g_ctx, "MyContext", brk_ctx, "EffectContext")

    isv_i = pos(ge_h.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), 380, 160)
    link(brk_ctx, "Instigator", isv_i, "Object")
    br_i = pos(ge_h.add_branch_node(), 540, 0)
    link(entry_h, "then", br_i, "execute")
    link(isv_i, "ReturnValue", br_i, "Condition")

    # Broadphase sphere centered at StartLocation with Radius = WaveLength + WaveHalfWidth + 180
    # Exact swept segment [PrevDist - 80, CurrentDist + WaveThickness + HeroRadius] is checked below -> 100% anti-tunneling at any FPS!
    g_sl = pos(ge_h.add_get_member_variable_node(unreal.Name("StartLocation")), 540, 320)
    g_wl = pos(ge_h.add_get_member_variable_node(unreal.Name("WaveLength")), 540, 460)
    g_hw = pos(ge_h.add_get_member_variable_node(unreal.Name("WaveHalfWidth")), 540, 560)
    add_r1 = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 740, 500)
    link(g_wl, "WaveLength", add_r1, "A")
    link(g_hw, "WaveHalfWidth", add_r1, "B")
    add_r2 = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 900, 500)
    link(add_r1, "ReturnValue", add_r2, "A")
    set_val(add_r2, "B", "180.0")

    g_obj = pos(ge_h.add_get_member_variable_node(unreal.Name("OverlapObjectTypes")), 740, 700)
    g_ign = pos(ge_h.add_get_member_variable_node(unreal.Name("HitActors")), 740, 780)

    ov = pos(ge_h.add_call_function_node("/Script/Engine.KismetSystemLibrary:SphereOverlapActors"), 1080, 0)
    link(br_i, "then", ov, "execute")
    link(g_sl, "StartLocation", ov, "SpherePos")
    link(add_r2, "ReturnValue", ov, "SphereRadius")
    link(g_obj, "OverlapObjectTypes", ov, "ObjectTypes")
    set_val(ov, "ActorClassFilter", "/Script/basic_tps.HeroCharacter")
    link(g_ign, "HitActors", ov, "ActorsToIgnore")

    foreach = pos(ge_h.add_macro_node("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros:ForEachLoop"), 1440, 0)
    link(ov, "then", foreach, "Exec")
    link(ov, "OutActors", foreach, "Array")

    cast_hero = create_node_matching(ge_h, "CastToHeroCharacter", 1740, 0)
    hero_pin = find_cast_out_pin_name(cast_hero)
    link(foreach, "LoopBody", cast_hero, "execute")
    link(foreach, "Array Element", cast_hero, "Object")

    # Check 1: !HitActors.Contains(Hero) && Hero.IsAlive()
    g_hits = pos(ge_h.add_get_member_variable_node(unreal.Name("HitActors")), 1740, 220)
    has_h = pos(ge_h.add_call_function_node("/Script/Engine.KismetArrayLibrary:Array_Contains"), 1960, 220)
    link(g_hits, "HitActors", has_h, "TargetArray")
    link(cast_hero, hero_pin, has_h, "ItemToFind")
    not_h = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Not_PreBool"), 2160, 220)
    link(has_h, "ReturnValue", not_h, "A")

    h_alive = pos(ge_h.add_call_function_node("/Script/basic_tps.CombatCharacter:IsAlive"), 1960, 340)
    link(cast_hero, hero_pin, h_alive, "self")

    and_v = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 2360, 260)
    link(not_h, "ReturnValue", and_v, "A")
    link(h_alive, "ReturnValue", and_v, "B")

    br_vt = pos(ge_h.add_branch_node(), 2140, 0)
    link(cast_hero, "then", br_vt, "execute")
    link(and_v, "ReturnValue", br_vt, "Condition")

    # Geometry checks:
    # Delta = HeroLoc - StartLocation
    t_loc = pos(ge_h.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), 2260, 560)
    link(cast_hero, hero_pin, t_loc, "self")
    g_sl2 = pos(ge_h.add_get_member_variable_node(unreal.Name("StartLocation")), 2260, 680)
    delta = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_VectorVector"), 2500, 600)
    link(t_loc, "ReturnValue", delta, "A")
    link(g_sl2, "StartLocation", delta, "B")

    t_cap = pos(ge_h.add_get_member_variable_node(unreal.Name("CapsuleComponent"), "/Script/Engine.Character"), 2260, 820)
    link(cast_hero, hero_pin, t_cap, "self")
    t_rad = pos(ge_h.add_call_function_node("/Script/Engine.CapsuleComponent:GetScaledCapsuleRadius"), 2520, 780)
    link(t_cap, "CapsuleComponent", t_rad, "self")
    t_hh = pos(ge_h.add_call_function_node("/Script/Engine.CapsuleComponent:GetScaledCapsuleHalfHeight"), 2520, 900)
    link(t_cap, "CapsuleComponent", t_hh, "self")

    # Along = Dot(Delta, ForwardDir): PrevDist - 80 <= Along <= CurrentDist + WaveThickness + HeroRadius
    g_fd2 = pos(ge_h.add_get_member_variable_node(unreal.Name("ForwardDir")), 2520, 500)
    along = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Dot_VectorVector"), 2760, 540)
    link(delta, "ReturnValue", along, "A")
    link(g_fd2, "ForwardDir", along, "B")

    g_pd = pos(ge_h.add_get_member_variable_node(unreal.Name("PrevDist")), 2760, 420)
    min_a = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 2960, 420)
    link(g_pd, "PrevDist", min_a, "A")
    set_val(min_a, "B", "80.0")
    ge_a = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 3160, 460)
    link(along, "ReturnValue", ge_a, "A")
    link(min_a, "ReturnValue", ge_a, "B")

    g_cd2 = pos(ge_h.add_get_member_variable_node(unreal.Name("CurrentDist")), 2760, 640)
    g_th2 = pos(ge_h.add_get_member_variable_node(unreal.Name("WaveThickness")), 2760, 720)
    add_ma1 = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 2960, 660)
    link(g_cd2, "CurrentDist", add_ma1, "A")
    link(g_th2, "WaveThickness", add_ma1, "B")
    add_ma2 = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 3140, 660)
    link(add_ma1, "ReturnValue", add_ma2, "A")
    link(t_rad, "ReturnValue", add_ma2, "B")
    le_a = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 3320, 600)
    link(along, "ReturnValue", le_a, "A")
    link(add_ma2, "ReturnValue", le_a, "B")

    and_along = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 3500, 520)
    link(ge_a, "ReturnValue", and_along, "A")
    link(le_a, "ReturnValue", and_along, "B")

    # Lateral = Abs(Dot(Delta, RightDir)) <= WaveHalfWidth + HeroRadius
    g_rd2 = pos(ge_h.add_get_member_variable_node(unreal.Name("RightDir")), 2760, 840)
    lat = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Dot_VectorVector"), 2960, 840)
    link(delta, "ReturnValue", lat, "A")
    link(g_rd2, "RightDir", lat, "B")
    abs_lat = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Abs"), 3140, 840)
    link(lat, "ReturnValue", abs_lat, "A")

    g_hw2 = pos(ge_h.add_get_member_variable_node(unreal.Name("WaveHalfWidth")), 2960, 960)
    max_lat = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 3140, 960)
    link(g_hw2, "WaveHalfWidth", max_lat, "A")
    link(t_rad, "ReturnValue", max_lat, "B")
    le_lat = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 3340, 880)
    link(abs_lat, "ReturnValue", le_lat, "A")
    link(max_lat, "ReturnValue", le_lat, "B")

    and_xy = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 3680, 680)
    link(and_along, "ReturnValue", and_xy, "A")
    link(le_lat, "ReturnValue", and_xy, "B")

    # Vertical Height: MinHitHeight <= (HeroFootZ - WaveGroundZ) <= MaxHitHeight (-80..260 => jumping still gets hit!)
    brk_tloc = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), 2760, 1080)
    link(t_loc, "ReturnValue", brk_tloc, "InVec")
    foot_z = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 2980, 1080)
    link(brk_tloc, "Z", foot_z, "A")
    link(t_hh, "ReturnValue", foot_z, "B")
    g_gz = pos(ge_h.add_get_member_variable_node(unreal.Name("WaveGroundZ")), 2980, 1180)
    h_above = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 3180, 1100)
    link(foot_z, "ReturnValue", h_above, "A")
    link(g_gz, "WaveGroundZ", h_above, "B")

    g_minh = pos(ge_h.add_get_member_variable_node(unreal.Name("MinHitHeight")), 3180, 1220)
    g_maxh = pos(ge_h.add_get_member_variable_node(unreal.Name("MaxHitHeight")), 3180, 1300)
    ge_z = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 3400, 1100)
    link(h_above, "ReturnValue", ge_z, "A")
    link(g_minh, "MinHitHeight", ge_z, "B")
    le_z = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 3400, 1220)
    link(h_above, "ReturnValue", le_z, "A")
    link(g_maxh, "MaxHitHeight", le_z, "B")
    and_z = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 3600, 1160)
    link(ge_z, "ReturnValue", and_z, "A")
    link(le_z, "ReturnValue", and_z, "B")

    and_geo = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 3860, 880)
    link(and_xy, "ReturnValue", and_geo, "A")
    link(and_z, "ReturnValue", and_geo, "B")

    br_hit = pos(ge_h.add_branch_node(), 2480, 0)
    link(br_vt, "then", br_hit, "execute")
    link(and_geo, "ReturnValue", br_hit, "Condition")

    # Hit once -> HitActors.Add -> TryHurtTarget (blocked cleanly if Hero is guarding!) -> Impact VFX -> flesh SFX only if not guarding
    add_hit = pos(ge_h.add_call_function_node("/Script/Engine.KismetArrayLibrary:Array_Add"), 2760, 0)
    link(br_hit, "then", add_hit, "execute")
    link(g_hits, "HitActors", add_hit, "TargetArray")
    link(cast_hero, hero_pin, add_hit, "NewItem")

    g_cc = pos(ge_h.add_get_member_variable_node(unreal.Name("CombatComp"), "/Script/basic_tps.CombatCharacter"), 2760, 200)
    link(brk_ctx, "Instigator", g_cc, "self")
    try_hurt = pos(ge_h.add_call_function_node("/Script/basic_tps.CombatComponent:TryHurtTarget"), 3040, 0)
    link(add_hit, "then", try_hurt, "execute")
    link(g_cc, "CombatComp", try_hurt, "self")
    link(cast_hero, hero_pin, try_hurt, "Target")
    link(g_ctx, "MyContext", try_hurt, "EffectContext")

    hit_vfx = pos(ge_h.add_call_function_node("/Script/Niagara.NiagaraFunctionLibrary:SpawnSystemAtLocation"), 3360, 0)
    link(try_hurt, "then", hit_vfx, "execute")
    set_val(hit_vfx, "SystemTemplate", NS_IMPACT)
    link(t_loc, "ReturnValue", hit_vfx, "Location")
    set_val(hit_vfx, "Scale", "1.1,1.1,1.1")

    is_guard = pos(ge_h.add_call_function_node("/Script/basic_tps.HeroCharacter:IsGuarding"), 3360, 220)
    link(cast_hero, hero_pin, is_guard, "self")
    br_noguard = pos(ge_h.add_branch_node(), 3720, 0)
    link(hit_vfx, "then", br_noguard, "execute")
    link(is_guard, "ReturnValue", br_noguard, "Condition")

    hit_sfx = pos(ge_h.add_call_function_node("/Script/Engine.GameplayStatics:PlaySoundAtLocation"), 4000, 80)
    link(br_noguard, "else", hit_sfx, "execute")
    set_val(hit_sfx, "Sound", SFX_HIT)
    link(t_loc, "ReturnValue", hit_sfx, "Location")
    set_val(hit_sfx, "VolumeMultiplier", "1.15")

    BEL.compile_blueprint(bp)

    # ---- EventGraph: BeginPlay & Tick ----
    eg = BEL.find_event_graph(bp)
    ge = BGE.get_graph_editor(eg)
    ev_begin = ge.find_event_node(unreal.Name("ReceiveBeginPlay")) or BEL.add_event_override(bp, unreal.Name("ReceiveBeginPlay"), unreal.IntPoint(0, 0))
    ev_tick = ge.find_event_node(unreal.Name("ReceiveTick")) or BEL.add_event_override(bp, unreal.Name("ReceiveTick"), unreal.IntPoint(0, 740))
    pos(ev_begin, 0, 0)
    pos(ev_tick, 0, 740)

    # BeginPlay: read params from BP_SKLG_LinearWave
    g_ctx_b = pos(ge.add_get_member_variable_node(unreal.Name("MyContext")), 0, 200)
    brk_ctx_b = create_node_matching(ge, "BreakEffectContext", 180, 200)
    link(g_ctx_b, "MyContext", brk_ctx_b, "EffectContext")

    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    ar.search_all_assets(True)
    ar.scan_paths_synchronous([SKILL_DIR], True)
    sklg_out_pin = find_pin(brk_ctx_b, "SkillLogic", unreal.EdGraphPinDirection.EGPD_OUTPUT)
    try:
        cast_sklg = create_node_matching(ge, "CastToBP_SKLG_LinearWave", 360, 0, context_pins=[sklg_out_pin])
    except Exception:
        cast_sklg = create_node_matching(ge, "CastToBP_SKLG_LinearWave", 360, 0)
    sklg_pin = find_cast_out_pin_name(cast_sklg)
    link(ev_begin, "then", cast_sklg, "execute")
    link(brk_ctx_b, "SkillLogic", cast_sklg, "Object")

    sklg_cls_path = f"{sklg_path}.BP_SKLG_LinearWave_C"
    prev_n, prev_p, px = cast_sklg, "then", 680
    for pname in ("WaveLength", "WaveSpeed", "WaveHalfWidth", "WaveThickness", "MinHitHeight", "MaxHitHeight"):
        g_p = pos(ge.add_get_member_variable_node(unreal.Name(pname), sklg_cls_path), px, 220)
        link(cast_sklg, sklg_pin, g_p, "self")
        s_p = pos(ge.add_set_member_variable_node(unreal.Name(pname)), px, 0)
        link(prev_n, prev_p, s_p, "execute")
        link(g_p, pname, s_p, pname)
        prev_n, prev_p = s_p, "then"
        px += 210

    # Snap to Boss ground location & horizontal Yaw if Instigator valid
    isv_ib = pos(ge.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), px, 240)
    link(brk_ctx_b, "Instigator", isv_ib, "Object")
    br_ib = pos(ge.add_branch_node(), px + 180, 0)
    link(prev_n, prev_p, br_ib, "execute")
    link(cast_sklg, "CastFailed", br_ib, "execute")
    link(isv_ib, "ReturnValue", br_ib, "Condition")

    i_loc = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), px + 360, 260)
    link(brk_ctx_b, "Instigator", i_loc, "self")
    brk_il = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), px + 560, 260)
    link(i_loc, "ReturnValue", brk_il, "InVec")
    i_cap = pos(ge.add_get_member_variable_node(unreal.Name("CapsuleComponent"), "/Script/Engine.Character"), px + 360, 380)
    link(brk_ctx_b, "Instigator", i_cap, "self")
    i_hh = pos(ge.add_call_function_node("/Script/Engine.CapsuleComponent:GetScaledCapsuleHalfHeight"), px + 560, 380)
    link(i_cap, "CapsuleComponent", i_hh, "self")
    gnd_z = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), px + 780, 320)
    link(brk_il, "Z", gnd_z, "A")
    link(i_hh, "ReturnValue", gnd_z, "B")
    mk_gnd = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), px + 960, 260)
    link(brk_il, "X", mk_gnd, "X")
    link(brk_il, "Y", mk_gnd, "Y")
    link(gnd_z, "ReturnValue", mk_gnd, "Z")

    i_rot = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_GetActorRotation"), px + 360, 500)
    link(brk_ctx_b, "Instigator", i_rot, "self")
    brk_ir = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakRotator"), px + 560, 500)
    link(i_rot, "ReturnValue", brk_ir, "InRot")
    mk_ir = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeRotator"), px + 780, 500)
    set_val(mk_ir, "Roll", "0.0")
    set_val(mk_ir, "Pitch", "0.0")
    link(brk_ir, "Yaw", mk_ir, "Yaw")

    set_alr = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_SetActorLocationAndRotation"), px + 520, 0)
    link(br_ib, "then", set_alr, "execute")
    link(mk_gnd, "ReturnValue", set_alr, "NewLocation")
    link(mk_ir, "ReturnValue", set_alr, "NewRotation")

    # Record StartLocation, WaveGroundZ, ForwardDir, RightDir, PrevDist=0, CurrentDist=80
    base_x = px + 980
    self_loc = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), base_x, 220)
    brk_sl = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), base_x + 220, 220)
    link(self_loc, "ReturnValue", brk_sl, "InVec")

    set_sl = pos(ge.add_set_member_variable_node(unreal.Name("StartLocation")), base_x, 0)
    link(set_alr, "then", set_sl, "execute")
    link(br_ib, "else", set_sl, "execute")
    link(self_loc, "ReturnValue", set_sl, "StartLocation")

    set_gz = pos(ge.add_set_member_variable_node(unreal.Name("WaveGroundZ")), base_x + 240, 0)
    link(set_sl, "then", set_gz, "execute")
    link(brk_sl, "Z", set_gz, "WaveGroundZ")

    get_fwd = pos(ge.add_call_function_node("/Script/Engine.Actor:GetActorForwardVector"), base_x + 480, 220)
    set_fwd = pos(ge.add_set_member_variable_node(unreal.Name("ForwardDir")), base_x + 480, 0)
    link(set_gz, "then", set_fwd, "execute")
    link(get_fwd, "ReturnValue", set_fwd, "ForwardDir")

    get_rgt = pos(ge.add_call_function_node("/Script/Engine.Actor:GetActorRightVector"), base_x + 720, 220)
    set_rgt = pos(ge.add_set_member_variable_node(unreal.Name("RightDir")), base_x + 720, 0)
    link(set_fwd, "then", set_rgt, "execute")
    link(get_rgt, "ReturnValue", set_rgt, "RightDir")

    set_pd0 = pos(ge.add_set_member_variable_node(unreal.Name("PrevDist")), base_x + 960, 0)
    link(set_rgt, "then", set_pd0, "execute")
    set_val(set_pd0, "PrevDist", "0.0")

    set_cd0 = pos(ge.add_set_member_variable_node(unreal.Name("CurrentDist")), base_x + 1180, 0)
    link(set_pd0, "then", set_cd0, "execute")
    set_val(set_cd0, "CurrentDist", "80.0")

    # Launch VFX + Slash SFX
    vfx_l = pos(ge.add_call_function_node("/Script/Niagara.NiagaraFunctionLibrary:SpawnSystemAtLocation"), base_x + 1420, 0)
    link(set_cd0, "then", vfx_l, "execute")
    set_val(vfx_l, "SystemTemplate", NS_IMPACT)
    link(self_loc, "ReturnValue", vfx_l, "Location")
    set_val(vfx_l, "Scale", "1.6,1.6,1.6")

    sfx_l = pos(ge.add_call_function_node("/Script/Engine.GameplayStatics:PlaySoundAtLocation"), base_x + 1740, 0)
    link(vfx_l, "then", sfx_l, "execute")
    set_val(sfx_l, "Sound", SFX_SLASH)
    link(self_loc, "ReturnValue", sfx_l, "Location")
    set_val(sfx_l, "VolumeMultiplier", "1.35")
    set_val(sfx_l, "PitchMultiplier", "0.75")

    call_v0 = pos(ge.add_call_function_node(f"{path}.MGEF_LinearWaveBeam_C:UpdateVisualTransform"), base_x + 2060, 0)
    link(sfx_l, "then", call_v0, "execute")
    call_h0 = pos(ge.add_call_function_node(f"{path}.MGEF_LinearWaveBeam_C:CheckAndHitTargets"), base_x + 2340, 0)
    link(call_v0, "then", call_h0, "execute")

    # Tick: PrevDist = CurrentDist; CurrentDist += WaveSpeed * dt; if >= WaveLength -> Destroy; else UpdateVisual + CheckHit
    g_cd_t = pos(ge.add_get_member_variable_node(unreal.Name("CurrentDist")), 0, 880)
    set_pd_t = pos(ge.add_set_member_variable_node(unreal.Name("PrevDist")), 220, 740)
    link(ev_tick, "then", set_pd_t, "execute")
    link(g_cd_t, "CurrentDist", set_pd_t, "PrevDist")

    g_sp_t = pos(ge.add_get_member_variable_node(unreal.Name("WaveSpeed")), 220, 900)
    mul_d = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Multiply_DoubleDouble"), 420, 880)
    link(g_sp_t, "WaveSpeed", mul_d, "A")
    link(ev_tick, "DeltaSeconds", mul_d, "B")
    add_d = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 600, 880)
    link(set_pd_t, "Output_Get", add_d, "A")
    link(mul_d, "ReturnValue", add_d, "B")
    set_cd_t = pos(ge.add_set_member_variable_node(unreal.Name("CurrentDist")), 780, 740)
    link(set_pd_t, "then", set_cd_t, "execute")
    link(add_d, "ReturnValue", set_cd_t, "CurrentDist")

    g_len_t = pos(ge.add_get_member_variable_node(unreal.Name("WaveLength")), 800, 900)
    ge_len = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 1000, 880)
    link(set_pd_t, "Output_Get", ge_len, "A")
    link(g_len_t, "WaveLength", ge_len, "B")

    br_done = pos(ge.add_branch_node(), 1200, 740)
    link(set_cd_t, "then", br_done, "execute")
    link(ge_len, "ReturnValue", br_done, "Condition")

    d_end = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_DestroyActor"), 1440, 740)
    link(br_done, "then", d_end, "execute")

    call_vt = pos(ge.add_call_function_node(f"{path}.MGEF_LinearWaveBeam_C:UpdateVisualTransform"), 1440, 880)
    link(br_done, "else", call_vt, "execute")
    call_ht = pos(ge.add_call_function_node(f"{path}.MGEF_LinearWaveBeam_C:CheckAndHitTargets"), 1740, 880)
    link(call_vt, "then", call_ht, "execute")

    BEL.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cfg = cdo.get_editor_property("effect_config")
    cfg.set_editor_property("spawn_space", unreal.VfxSpawnSpace.WORLD_SPACE_INSTIGATOR)
    cfg.set_editor_property("init_rotation_with_space_actor", True)
    cfg.set_editor_property("always_rotation_with_space_actor", False)
    cfg.set_editor_property("hurt_target_when_hit", False)
    cfg.set_editor_property("life_span", 1.2)
    cdo.set_editor_property("effect_config", cfg)
    cdo.set_editor_property("WaveLength", 1250.0)
    cdo.set_editor_property("WaveSpeed", 2800.0)
    cdo.set_editor_property("WaveHalfWidth", 110.0)
    cdo.set_editor_property("WaveThickness", 90.0)
    cdo.set_editor_property("MinHitHeight", -80.0)
    cdo.set_editor_property("MaxHitHeight", 260.0)
    cdo.set_editor_property("OverlapObjectTypes", [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY3])  # Pawn

    verify_and_save_bp(bp, path)
    return bp, path


# ------------------------------------------------------------------ 6. Finalize BP_SKLG_LinearWave & SkillBaseVo
def finalize_sklg(sklg_bp, sklg_path, tele_path, beam_path):
    tele_cls = unreal.load_class(None, f"{tele_path}.MGEF_LinearWaveTelegraph_C")
    beam_cls = unreal.load_class(None, f"{beam_path}.MGEF_LinearWaveBeam_C")
    set_cdo_defaults(sklg_bp, {
        "magic_effect_class_list": [tele_cls, beam_cls],
    })
    verify_and_save_bp(sklg_bp, sklg_path)


def update_skill_table():
    dt = unreal.load_asset("/Game/TableData/SkillBaseVo")
    dfl = unreal.DataTableFunctionLibrary
    rows = list(csv.reader(io.StringIO(dfl.export_data_table_to_csv_string(dt))))
    header, body = rows[0], [r for r in rows[1:] if r]
    col = {h: i for i, h in enumerate(header)}

    body = [r for r in body if r[0] != "BossLinearWave" and r[col["ID"]] != "200013"]
    new_row = [""] * len(header)
    vals = {
        "---": "BossLinearWave",
        "ID": "200013",
        "MagName": "幽冥裂斩波",
        "skillVisualDataID": "Enemy/BP_SKLG_LinearWave",
        "level": "1",
        "effectLevel": "0",
        "TargetType": "0",
        "GroupTargets": "1",
        "allowMiss": "0",
        "EffectType": "1",
        "Spell": "0",
        "needLevel": "0",
        "needExp": "0",
        "distanceTarget": "1100",
        "CD": "8000",
        "MaxCharges": "1",
        "icon": "",
        "desc": "蓄力后向前方释放高墙式高速直线剑气波，无法跳跃越过，需正面举盾格挡。",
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
    w(f"SkillBaseVo updated (200013 BossLinearWave): ok={ok}")


try:
    mi_tel, mi_edge, mi_wave = build_materials()
    am = build_montage()
    sklg_bp, sklg_path = create_sklg_shell(am)
    tele_bp, tele_path = build_telegraph_mgef(mi_tel, mi_edge)
    beam_bp, beam_path = build_beam_mgef(mi_wave, mi_edge, sklg_path)
    finalize_sklg(sklg_bp, sklg_path, tele_path, beam_path)
    update_skill_table()
    w("ALL LINEAR WAVE SKILL ASSETS BUILT OK")
except Exception:
    w("FATAL:", traceback.format_exc())

open(OUT, "w", encoding="utf-8").write("\n".join(log))
print("DONE, wrote", OUT)
