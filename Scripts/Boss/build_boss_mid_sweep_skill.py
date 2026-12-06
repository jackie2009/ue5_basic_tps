# -*- coding: utf-8 -*-
"""
第一关 Boss（腐朽骷髅王 1119）专属中位横扫技能：亡骨中位横扫（ID 200012）
—— 资产与技能逻辑生成脚本（纯资产/蓝图，零 C++ 侵入，可重复执行）

设计定位（与震地冲击波 200011 形成“跳 vs 闪”互补双机制）：
  - 震地冲击波 (200011)：低空贴地 360° 高速大范围扩散（11.5m）→ 只能跳跃 (Space)，无法后闪
  - 亡骨中位横扫 (200012)：中等高度（胸腹 115cm，判定 50~175cm）前方 180° 横扫，距离 3 米（300cm）→ 必须按 Shift 闪避脱离范围或绕背，无法靠跳跃躲过！

生成内容：
  1. 材质实例（/Game/CombatActors/MagicEffect/BossMidSweep/）：
     - MI_BossMidSweep_Telegraph  中位 180° 预警扇面（幽冥紫红半透明脉冲）
     - MI_BossMidSweep_Blade      横扫光刃本体（炽亮紫绯剑气）
     - MI_BossMidSweep_Rim        横扫外缘拖尾（冷紫蓝辉光）
  2. 蒙太奇（/Game/TableDataExtra/Skills/Enemy/AM_SkeletonKing_MidSweep）：
     - 复用 SkeletonLight_attack_01，中等偏快横扫节奏（RateScale = 1.30，前摇 ~0.70s，总长 ~1.28s）
     - 0.04s 触发 SpawnChargeEffect（尖锐战吼 + 半空中位 180° 预警弧）
     - 0.911s（实时 ~0.70s）触发 SpawnExecuteEffect（3 米 180° 高速横扫剑气）
     - 附带 State.Busy.LockSkill / State.Busy.LockMove
  3. 技能逻辑蓝图（/Game/TableDataExtra/Skills/Enemy/BP_SKLG_MidSweep）：
     - DamagePercent = 125，BaseHarm = 0，bUseGearElements = true
     - 暴露全部可调参数：SweepRadius=300, SweepHalfAngleDeg=90, VisualHeightOffset=115, MinHitHeight=50, MaxHitHeight=175, SweepDuration=0.22
  4. 预警特效（MGEF_MidSweepTelegraph）：
     - 浮空固定在 Boss 地面上方 115cm 处，展示精确 3 米、前方 180° 紫色扇形外弧 + 两侧边线 + 扩张蓄力内弧；Boss 被打断或死亡自动销毁
  5. 横扫本体（MGEF_MidSweepSlash）：
     - 在 Boss 地面上方 115cm 处以 0.22s 将 3 米光刃从右（+90°）高速横斩至左（-90°）
     - 逐帧扇形 + 高度胶囊区间重叠判定：
       * DistXY <= SweepRadius (300cm)
       * Abs(LocalAngleDeg) <= SweepHalfAngleDeg (90°) 且刃锋已扫过
       * HeroFootZ <= GroundZ + MaxHitHeight (175cm) 且 HeroHeadZ >= GroundZ + MinHitHeight (50cm)
         （主角跳跃最高脚底 122.6cm 仍 <= 175cm，无论何时起跳都会被拦腰/削足命中；按 Shift 闪避撤出 300cm 外或侧闪绕至背面则 0 伤害）
     - 单次施法每名目标至多命中一次，走标准 CombatComp->TryHurtTarget 伤害流水线
  6. 技能表（/Game/TableData/SkillBaseVo）：写入行 BossMidSweep（ID 200012，CD 7500ms，距离 300）
"""
import csv
import io
import math
import os
import traceback
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "BossMidSweepSkillBuild.txt")
log = []

def w(*a):
    s = " ".join(str(x) for x in a)
    log.append(s)
    unreal.log("[BossMidSweep] " + s)

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
BEL = unreal.BlueprintEditorLibrary
BGE = unreal.BlueprintGraphEditor
PIN = unreal.BlueprintGraphPinLibrary
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDFL = unreal.SubobjectDataBlueprintFunctionLibrary

VFX_DIR = "/Game/CombatActors/MagicEffect/BossMidSweep"
SKILL_DIR = "/Game/TableDataExtra/Skills/Enemy"

PARENT_BLEND_MAT = "/Game/VFX/Niagara_FX_01/Materials/M_2Corlor_Blend_01"
MESH_PLANE = "/Game/ARPGVFXPack02/Mesh/SM_Plane_01_Noise"  # extent ~ (51.2, 51.2, 4.7) => 102.4 x 102.4 flat quad
SRC_ATTACK_MONTAGE = "/Game/Enemies/SkeletonLight/AM_SkeletonLight_Attack"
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


def add_scs_scene_comp(bp, comp_name, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1), parent_handle=None):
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
    comp.set_editor_property("relative_rotation", unreal.Rotator(rot[0], rot[1], rot[2]))
    comp.set_editor_property("relative_scale3d", unreal.Vector(*scale))
    return comp, found_handle


def add_scs_static_mesh(bp, comp_name, mesh_path, mat_obj, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1), parent_handle=None):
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
        raise RuntimeError(f"Blueprint {path} has {len(errs)} graph errors: {errs}")
    w("  BP compiled cleanly (0 graph errors):", path)
    EAL.save_loaded_asset(bp, False)


# ------------------------------------------------------------------ 1. Materials (Distinct Spectral Violet-Crimson!)
def build_materials():
    # Distinct from Ground Shockwave's orange-red lava color so player immediately reads:
    # Orange-red on ground = JUMP | Spectral Violet-Magenta at chest height = SHIFT DODGE
    mi_tel = make_blend_mi(
        "MI_BossMidSweep_Telegraph",
        dark_rgba=(0.55, 0.04, 0.95, 1.0),
        light_rgba=(8.5, 1.4, 14.0, 1.0),
        emissive=5.5,
    )
    mi_blade = make_blend_mi(
        "MI_BossMidSweep_Blade",
        dark_rgba=(0.75, 0.05, 1.0, 1.0),
        light_rgba=(16.0, 4.0, 24.0, 1.0),
        emissive=12.0,
    )
    mi_rim = make_blend_mi(
        "MI_BossMidSweep_Rim",
        dark_rgba=(0.25, 0.12, 1.0, 1.0),
        light_rgba=(4.0, 10.0, 20.0, 1.0),
        emissive=8.5,
    )
    return mi_tel, mi_blade, mi_rim


# ------------------------------------------------------------------ 2. Montage AM_SkeletonKing_MidSweep
def build_montage():
    ensure_dir(SKILL_DIR)
    am_path = f"{SKILL_DIR}/AM_SkeletonKing_MidSweep"
    if EAL.does_asset_exist(am_path):
        am = unreal.load_asset(am_path)
    else:
        am = EAL.duplicate_asset(SRC_ATTACK_MONTAGE, am_path)
    if not am:
        raise RuntimeError("Failed to load or duplicate attack montage for MidSweep")

    am.modify()
    # RateScale = 1.30: impact at 0.911 / 1.30 = 0.70s real time (snappy telegraph requiring Shift, not casual walking)
    am.set_editor_property("rate_scale", 1.30)

    al = unreal.AnimationLibrary
    al.remove_all_animation_notify_tracks(am)
    al.add_animation_notify_track(am, unreal.Name("SkillEvents"), unreal.LinearColor(0.85, 0.25, 1.0, 1.0))
    al.add_animation_notify_track(am, unreal.Name("CombatLocks"), unreal.LinearColor(0.2, 0.7, 1.0, 1.0))

    an_cls = unreal.load_class(None, AN_SKILL_ANIM_PATH)
    ans_lock_cls = unreal.ANS_CombatActionLock

    tag_charge = unreal.GameplayTag()
    tag_charge.import_text('(TagName="SkillAnimEvent.SpawnChargeEffect")')
    tag_exec = unreal.GameplayTag()
    tag_exec.import_text('(TagName="SkillAnimEvent.SpawnExecuteEffect")')

    n_charge = al.add_animation_notify_event(am, unreal.Name("SkillEvents"), 0.04, an_cls)
    n_charge.set_editor_property("EventTag", tag_charge)

    n_exec = al.add_animation_notify_event(am, unreal.Name("SkillEvents"), 0.911, an_cls)
    n_exec.set_editor_property("EventTag", tag_exec)

    lock_skill = al.add_animation_notify_state_event(am, unreal.Name("CombatLocks"), 0.0, 1.55, ans_lock_cls)
    t_ls = unreal.GameplayTag()
    t_ls.import_text('(TagName="State.Busy.LockSkill")')
    lock_skill.set_editor_property("lock_tag", t_ls)

    lock_move = al.add_animation_notify_state_event(am, unreal.Name("CombatLocks"), 0.0, 1.40, ans_lock_cls)
    t_lm = unreal.GameplayTag()
    t_lm.import_text('(TagName="State.Busy.LockMove")')
    lock_move.set_editor_property("lock_tag", t_lm)

    EAL.save_loaded_asset(am, False)
    w("Montage ready:", am_path, "rate_scale=1.30, length=", am.get_play_length())
    return am


# ------------------------------------------------------------------ 3. BP_SKLG_MidSweep
def create_sklg_shell(am):
    path = f"{SKILL_DIR}/BP_SKLG_MidSweep"
    bp = recreate_blueprint(path, unreal.SkillLogicBase)
    float_t = make_double_type()

    add_var(bp, "SweepRadius", float_t, category="Boss|MidSweep", editable=True)
    add_var(bp, "SweepHalfAngleDeg", float_t, category="Boss|MidSweep", editable=True)
    add_var(bp, "VisualHeightOffset", float_t, category="Boss|MidSweep", editable=True)
    add_var(bp, "MinHitHeight", float_t, category="Boss|MidSweep", editable=True)
    add_var(bp, "MaxHitHeight", float_t, category="Boss|MidSweep", editable=True)
    add_var(bp, "SweepDuration", float_t, category="Boss|MidSweep", editable=True)

    emitter_cls = unreal.load_class(None, EMITTER_CLASS_PATH)
    set_cdo_defaults(bp, {
        "damage_percent": 125.0,
        "base_harm": 0.0,
        "use_gear_elements": True,
        "skill_montage": am,
        "magic_effect_emitter_class": emitter_cls,
        "SweepRadius": 300.0,
        "SweepHalfAngleDeg": 90.0,
        "VisualHeightOffset": 115.0,
        "MinHitHeight": 50.0,
        "MaxHitHeight": 175.0,
        "SweepDuration": 0.22,
    })
    verify_and_save_bp(bp, path)
    return bp, path


# ------------------------------------------------------------------ 4. MGEF_MidSweepTelegraph (Mid-Air 180° Warning Fan)
def build_telegraph_mgef(mi_tel, mi_rim):
    path = f"{VFX_DIR}/MGEF_MidSweepTelegraph"
    bp = recreate_blueprint(path, unreal.MagicEffect)

    # Outer 180° semicircle border at R=300cm, floating at Z=0 (Actor itself snaps to BossGroundZ + 115cm)
    R = 300.0
    # 7 arc chord segments from -90° to +90°
    arc_angles = [-77.1, -51.4, -25.7, 0.0, 25.7, 51.4, 77.1]
    for idx, deg in enumerate(arc_angles):
        rad = math.radians(deg)
        cx = R * math.cos(rad)
        cy = R * math.sin(rad)
        # Tangent to circle => Yaw = deg + 90
        add_scs_static_mesh(
            bp, f"OuterArc_{idx}", MESH_PLANE, mi_rim,
            loc=(cx, cy, 0.0), rot=(0.0, 0.0, deg + 90.0), scale=(1.36, 0.18, 0.45)
        )

    # Two boundary rays at -90° and +90° framing the exact 180° semicircle
    add_scs_static_mesh(
        bp, "EdgeLeft", MESH_PLANE, mi_tel,
        loc=(0.0, -R * 0.5, 0.0), rot=(0.0, 0.0, -90.0), scale=(R / 102.4, 0.12, 0.35)
    )
    add_scs_static_mesh(
        bp, "EdgeRight", MESH_PLANE, mi_tel,
        loc=(0.0, R * 0.5, 0.0), rot=(0.0, 0.0, 90.0), scale=(R / 102.4, 0.12, 0.35)
    )

    # Inner expanding charge fan pivot (scales XY from 0.18 -> 1.0 over 0.68s windup)
    _, charge_pivot_h = add_scs_scene_comp(bp, "ChargeFanPivot", loc=(0.0, 0.0, 0.0), scale=(0.18, 0.18, 1.0))
    inner_angles = [-72.0, -36.0, 0.0, 36.0, 72.0]
    for idx, deg in enumerate(inner_angles):
        rad = math.radians(deg)
        cx = R * math.cos(rad)
        cy = R * math.sin(rad)
        add_scs_static_mesh(
            bp, f"ChargeArc_{idx}", MESH_PLANE, mi_tel,
            loc=(cx, cy, 2.0), rot=(0.0, 0.0, deg + 90.0), scale=(1.88, 0.30, 0.45),
            parent_handle=charge_pivot_h
        )
    # Central forward indicator ray inside ChargeFanPivot
    add_scs_static_mesh(
        bp, "ChargeCenterRay", MESH_PLANE, mi_tel,
        loc=(R * 0.5, 0.0, 2.0), rot=(0.0, 0.0, 0.0), scale=(R / 102.4, 0.16, 0.35),
        parent_handle=charge_pivot_h
    )

    float_t = make_double_type()
    add_var(bp, "Elapsed", float_t, category="Telegraph", editable=False)
    add_var(bp, "TelegraphDuration", float_t, category="Telegraph", editable=True)
    add_var(bp, "HeightOffset", float_t, category="Telegraph", editable=True)

    BEL.compile_blueprint(bp)

    eg = BEL.find_event_graph(bp)
    ge = BGE.get_graph_editor(eg)

    # --- Event BeginPlay: snap Actor to (Instigator.X, Instigator.Y, BossGroundZ + HeightOffset) & play battle roar ---
    ev_bp = BEL.add_event_override(bp, unreal.Name("ReceiveBeginPlay"), unreal.IntPoint(0, 0))
    get_ctx = pos(ge.add_get_member_variable_node(unreal.Name("MyContext")), 0, 180)
    brk_ctx = create_node_matching(ge, "BreakEffectContext", 180, 180)
    link(get_ctx, "MyContext", brk_ctx, "EffectContext")

    isv = pos(ge.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), 400, 180)
    link(brk_ctx, "Instigator", isv, "Object")
    br_v = pos(ge.add_branch_node(), 260, 0)
    link(ev_bp, "then", br_v, "execute")
    link(isv, "ReturnValue", br_v, "Condition")

    get_iloc = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), 440, 280)
    link(brk_ctx, "Instigator", get_iloc, "self")
    brk_iloc = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), 660, 280)
    link(get_iloc, "ReturnValue", brk_iloc, "InVec")

    get_cap = pos(ge.add_get_member_variable_node(unreal.Name("CapsuleComponent"), "/Script/Engine.Character"), 440, 420)
    link(brk_ctx, "Instigator", get_cap, "self")
    get_hh = pos(ge.add_call_function_node("/Script/Engine.CapsuleComponent:GetScaledCapsuleHalfHeight"), 700, 420)
    link(get_cap, "CapsuleComponent", get_hh, "self")

    sub_gz = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 920, 340)
    link(brk_iloc, "Z", sub_gz, "A")
    link(get_hh, "ReturnValue", sub_gz, "B")

    get_hoff = pos(ge.add_get_member_variable_node(unreal.Name("HeightOffset")), 920, 460)
    add_midz = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 1120, 380)
    link(sub_gz, "ReturnValue", add_midz, "A")
    link(get_hoff, "HeightOffset", add_midz, "B")

    mk_v = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), 1320, 300)
    link(brk_iloc, "X", mk_v, "X")
    link(brk_iloc, "Y", mk_v, "Y")
    link(add_midz, "ReturnValue", mk_v, "Z")

    set_loc = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_SetActorLocation"), 560, 0)
    link(br_v, "then", set_loc, "execute")
    link(mk_v, "ReturnValue", set_loc, "NewLocation")

    play_snd = pos(ge.add_call_function_node("/Script/Engine.GameplayStatics:PlaySoundAtLocation"), 920, 0)
    link(set_loc, "then", play_snd, "execute")
    set_val(play_snd, "Sound", SFX_ROAR)
    link(mk_v, "ReturnValue", play_snd, "Location")

    # --- Event Tick: abort if Boss dead/not playing montage, else scale ChargeFanPivot from 0.18 -> 1.0 ---
    ev_tk = BEL.add_event_override(bp, unreal.Name("ReceiveTick"), unreal.IntPoint(0, 620))
    get_ctx2 = pos(ge.add_get_member_variable_node(unreal.Name("MyContext")), 0, 820)
    brk_ctx2 = create_node_matching(ge, "BreakEffectContext", 180, 820)
    link(get_ctx2, "MyContext", brk_ctx2, "EffectContext")

    isv2 = pos(ge.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), 400, 800)
    link(brk_ctx2, "Instigator", isv2, "Object")
    is_alive = pos(ge.add_call_function_node("/Script/basic_tps.CombatCharacter:IsAlive"), 400, 900)
    link(brk_ctx2, "Instigator", is_alive, "self")
    get_mesh = pos(ge.add_get_member_variable_node(unreal.Name("Mesh"), "/Script/Engine.Character"), 400, 1000)
    link(brk_ctx2, "Instigator", get_mesh, "self")
    get_anim = pos(ge.add_call_function_node("/Script/Engine.SkeletalMeshComponent:GetAnimInstance"), 620, 1000)
    link(get_mesh, "Mesh", get_anim, "self")
    is_m = pos(ge.add_call_function_node("/Script/Engine.AnimInstance:IsAnyMontagePlaying"), 860, 1000)
    link(get_anim, "ReturnValue", is_m, "self")

    and1 = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 640, 840)
    link(isv2, "ReturnValue", and1, "A")
    link(is_alive, "ReturnValue", and1, "B")
    and2 = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 1080, 880)
    link(and1, "ReturnValue", and2, "A")
    link(is_m, "ReturnValue", and2, "B")

    br_ok = pos(ge.add_branch_node(), 280, 620)
    link(ev_tk, "then", br_ok, "execute")
    link(and2, "ReturnValue", br_ok, "Condition")

    dest_abort = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_DestroyActor"), 540, 740)
    link(br_ok, "else", dest_abort, "execute")

    # Elapsed += DeltaSeconds
    g_el = pos(ge.add_get_member_variable_node(unreal.Name("Elapsed")), 500, 520)
    add_el = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 680, 520)
    link(g_el, "Elapsed", add_el, "A")
    link(ev_tk, "DeltaSeconds", add_el, "B")
    s_el = pos(ge.add_set_member_variable_node(unreal.Name("Elapsed")), 540, 620)
    link(br_ok, "then", s_el, "execute")
    link(add_el, "ReturnValue", s_el, "Elapsed")

    # frac = Clamp(Elapsed / TelegraphDuration, 0, 1) -> scale = Lerp(0.18, 1.0, frac)
    g_dur = pos(ge.add_get_member_variable_node(unreal.Name("TelegraphDuration")), 760, 720)
    div_f = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Divide_DoubleDouble"), 960, 680)
    link(s_el, "Output_Get", div_f, "A")
    link(g_dur, "TelegraphDuration", div_f, "B")
    cl_f = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:FClamp"), 1140, 680)
    link(div_f, "ReturnValue", cl_f, "Value")
    set_val(cl_f, "Min", "0.0")
    set_val(cl_f, "Max", "1.0")

    lerp_s = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Lerp"), 1340, 680)
    set_val(lerp_s, "A", "0.18")
    set_val(lerp_s, "B", "1.0")
    link(cl_f, "ReturnValue", lerp_s, "Alpha")

    mk_sc = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), 1540, 680)
    link(lerp_s, "ReturnValue", mk_sc, "X")
    link(lerp_s, "ReturnValue", mk_sc, "Y")
    set_val(mk_sc, "Z", "1.0")

    g_piv = pos(ge.add_get_member_variable_node(unreal.Name("ChargeFanPivot")), 1540, 560)
    set_sc = pos(ge.add_call_function_node("/Script/Engine.SceneComponent:SetRelativeScale3D"), 1760, 620)
    link(s_el, "then", set_sc, "execute")
    link(g_piv, "ChargeFanPivot", set_sc, "self")
    link(mk_sc, "ReturnValue", set_sc, "NewScale3D")

    # Check if Elapsed >= TelegraphDuration -> DestroyActor
    ge_done = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 1840, 800)
    link(s_el, "Output_Get", ge_done, "A")
    link(g_dur, "TelegraphDuration", ge_done, "B")
    br_done = pos(ge.add_branch_node(), 2040, 620)
    link(set_sc, "then", br_done, "execute")
    link(ge_done, "ReturnValue", br_done, "Condition")
    dest_end = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_DestroyActor"), 2280, 620)
    link(br_done, "then", dest_end, "execute")

    BEL.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cfg = cdo.get_editor_property("effect_config")
    cfg.set_editor_property("spawn_space", unreal.VfxSpawnSpace.WORLD_SPACE_INSTIGATOR)
    cfg.set_editor_property("init_rotation_with_space_actor", True)
    cfg.set_editor_property("always_rotation_with_space_actor", False)
    cfg.set_editor_property("hurt_target_when_hit", False)
    cfg.set_editor_property("life_span", 0.85)
    cdo.set_editor_property("effect_config", cfg)
    cdo.set_editor_property("TelegraphDuration", 0.68)
    cdo.set_editor_property("HeightOffset", 115.0)

    verify_and_save_bp(bp, path)
    return bp, path


# ------------------------------------------------------------------ 5. MGEF_MidSweepSlash (180° Mid-Height Blade Sweep + Hitbox)
def build_slash_mgef(mi_blade, mi_rim, sklg_path):
    path = f"{VFX_DIR}/MGEF_MidSweepSlash"
    bp = recreate_blueprint(path, unreal.MagicEffect)

    # Actor itself snaps to Boss Ground Z on BeginPlay; BladePivot sits at Z = +VisualHeightOffset (115cm)
    R = 300.0
    _, blade_pivot_h = add_scs_scene_comp(bp, "BladePivot", loc=(0.0, 0.0, 115.0), rot=(0.0, 0.0, 90.0))

    # Main 3-meter horizontal blade energy beam along BladePivot +X (0 -> 300cm)
    add_scs_static_mesh(
        bp, "BladeCore", MESH_PLANE, mi_blade,
        loc=(R * 0.5, 0.0, 0.0), rot=(0.0, 0.0, 0.0), scale=(R / 102.4, 0.34, 0.85),
        parent_handle=blade_pivot_h
    )
    # Trailing luminous crescent smear behind the sweeping blade (sweeps +90° -> -90°, so trail lags at +15° and +30°)
    for idx, (lag_deg, rad_dist, sc_x, sc_y) in enumerate([
        (14.0, 275.0, 1.30, 0.42),
        (28.0, 240.0, 1.15, 0.32),
        (14.0, 165.0, 0.90, 0.28),
    ]):
        rad = math.radians(lag_deg)
        add_scs_static_mesh(
            bp, f"BladeTrail_{idx}", MESH_PLANE, mi_rim,
            loc=(rad_dist * math.cos(rad), rad_dist * math.sin(rad), 0.0),
            rot=(0.0, 0.0, lag_deg + 90.0),
            scale=(sc_x, sc_y, 0.65),
            parent_handle=blade_pivot_h
        )

    # Outer 180° faint slash arc flash at Z = +115cm to reinforce exact 3m boundary
    _, arc_pivot_h = add_scs_scene_comp(bp, "ArcFlashPivot", loc=(0.0, 0.0, 115.0))
    for idx, deg in enumerate([-72.0, -36.0, 0.0, 36.0, 72.0]):
        rad = math.radians(deg)
        add_scs_static_mesh(
            bp, f"SlashRim_{idx}", MESH_PLANE, mi_rim,
            loc=(R * math.cos(rad), R * math.sin(rad), 0.0),
            rot=(0.0, 0.0, deg + 90.0),
            scale=(1.90, 0.22, 0.45),
            parent_handle=arc_pivot_h
        )

    float_t = make_double_type()
    actor_t = BEL.get_object_reference_type(unreal.Actor)
    actor_arr_t = BEL.get_array_type(actor_t)
    obj_enum = unreal.find_object(None, "/Script/Engine.EObjectTypeQuery")
    obj_type_t = BEL.get_enum_type(obj_enum)
    obj_type_arr_t = BEL.get_array_type(obj_type_t)

    add_var(bp, "SweepRadius", float_t, category="MidSweep", editable=True)
    add_var(bp, "SweepHalfAngleDeg", float_t, category="MidSweep", editable=True)
    add_var(bp, "VisualHeightOffset", float_t, category="MidSweep", editable=True)
    add_var(bp, "MinHitHeight", float_t, category="MidSweep", editable=True)
    add_var(bp, "MaxHitHeight", float_t, category="MidSweep", editable=True)
    add_var(bp, "SweepDuration", float_t, category="MidSweep", editable=True)

    add_var(bp, "Elapsed", float_t, category="MidSweep|Runtime", editable=False)
    add_var(bp, "CurrentBladeYaw", float_t, category="MidSweep|Runtime", editable=False)
    add_var(bp, "WaveGroundZ", float_t, category="MidSweep|Runtime", editable=False)
    add_var(bp, "HitActors", actor_arr_t, category="MidSweep|Runtime", editable=False)
    add_var(bp, "OverlapObjectTypes", obj_type_arr_t, category="MidSweep|Runtime", editable=False)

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

    # Query center at (Actor.X, Actor.Y, WaveGroundZ + VisualHeightOffset), radius = SweepRadius + 140
    get_my_loc = pos(ge_h.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), 380, 300)
    get_my_rot = pos(ge_h.add_call_function_node("/Script/Engine.Actor:K2_GetActorRotation"), 380, 400)
    get_sr = pos(ge_h.add_get_member_variable_node(unreal.Name("SweepRadius")), 380, 500)
    add_qr = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 580, 500)
    link(get_sr, "SweepRadius", add_qr, "A")
    set_val(add_qr, "B", "140.0")

    get_obj_types = pos(ge_h.add_get_member_variable_node(unreal.Name("OverlapObjectTypes")), 580, 600)
    get_ign = pos(ge_h.add_get_member_variable_node(unreal.Name("HitActors")), 580, 700)

    ov_node = pos(ge_h.add_call_function_node("/Script/Engine.KismetSystemLibrary:SphereOverlapActors"), 860, 0)
    link(br_inst, "then", ov_node, "execute")
    link(get_my_loc, "ReturnValue", ov_node, "SpherePos")
    link(add_qr, "ReturnValue", ov_node, "SphereRadius")
    link(get_obj_types, "OverlapObjectTypes", ov_node, "ObjectTypes")
    set_val(ov_node, "ActorClassFilter", "/Script/basic_tps.HeroCharacter")
    link(get_ign, "HitActors", ov_node, "ActorsToIgnore")

    foreach = pos(ge_h.add_macro_node("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros:ForEachLoop"), 1220, 0)
    link(ov_node, "then", foreach, "Exec")
    link(ov_node, "OutActors", foreach, "Array")

    cast_cc = create_node_matching(ge_h, "CastToHeroCharacter", 1520, 0)
    cc_pin = find_cast_out_pin_name(cast_cc)
    link(foreach, "LoopBody", cast_cc, "execute")
    link(foreach, "Array Element", cast_cc, "Object")

    # Check 1: !HitActors.Contains(Hero) && Hero.IsAlive()
    get_hits = pos(ge_h.add_get_member_variable_node(unreal.Name("HitActors")), 1520, 220)
    contains_hit = pos(ge_h.add_call_function_node("/Script/Engine.KismetArrayLibrary:Array_Contains"), 1740, 220)
    link(get_hits, "HitActors", contains_hit, "TargetArray")
    link(cast_cc, cc_pin, contains_hit, "ItemToFind")
    not_hit = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Not_PreBool"), 1960, 220)
    link(contains_hit, "ReturnValue", not_hit, "A")

    t_alive = pos(ge_h.add_call_function_node("/Script/basic_tps.CombatCharacter:IsAlive"), 1740, 340)
    link(cast_cc, cc_pin, t_alive, "self")
    and_valid = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 2180, 260)
    link(not_hit, "ReturnValue", and_valid, "A")
    link(t_alive, "ReturnValue", and_valid, "B")

    br_valid = pos(ge_h.add_branch_node(), 1960, 0)
    link(cast_cc, "then", br_valid, "execute")
    link(and_valid, "ReturnValue", br_valid, "Condition")

    # Check 2 (Horizontal 3m radius + 180° forward semicircle + progressive sweep angle):
    # LocalDelta = UnrotateVector(HeroLoc - SweepOrigin, SweepRotation)
    t_loc = pos(ge_h.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), 2200, 480)
    link(cast_cc, cc_pin, t_loc, "self")
    delta_v = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_VectorVector"), 2440, 480)
    link(t_loc, "ReturnValue", delta_v, "A")
    link(get_my_loc, "ReturnValue", delta_v, "B")

    unrot = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:LessLess_VectorRotator"), 2640, 480)
    link(delta_v, "ReturnValue", unrot, "A")
    link(get_my_rot, "ReturnValue", unrot, "B")

    # DistXY <= SweepRadius (exact 300cm)
    dist_xy = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:VSizeXY"), 2860, 420)
    link(unrot, "ReturnValue", dist_xy, "A")
    in_rad = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 3060, 420)
    link(dist_xy, "ReturnValue", in_rad, "A")
    link(get_sr, "SweepRadius", in_rad, "B")

    # TargetAngleDeg = DegAtan2(LocalDelta.Y, LocalDelta.X) in [-180, +180]
    brk_ld = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), 2860, 560)
    link(unrot, "ReturnValue", brk_ld, "InVec")
    ang_deg = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:DegAtan2"), 3080, 560)
    link(brk_ld, "Y", ang_deg, "Y")
    link(brk_ld, "X", ang_deg, "X")

    # Abs(TargetAngleDeg) <= SweepHalfAngleDeg (90° => exact 180° front semicircle)
    abs_ang = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Abs"), 3280, 520)
    link(ang_deg, "ReturnValue", abs_ang, "A")
    g_half = pos(ge_h.add_get_member_variable_node(unreal.Name("SweepHalfAngleDeg")), 3280, 620)
    in_arc = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 3480, 540)
    link(abs_ang, "ReturnValue", in_arc, "A")
    link(g_half, "SweepHalfAngleDeg", in_arc, "B")

    # Progressive sweep: blade sweeps from +90° down to -90°, hit when TargetAngleDeg >= CurrentBladeYaw - 18.0
    g_cyaw = pos(ge_h.add_get_member_variable_node(unreal.Name("CurrentBladeYaw")), 3080, 720)
    sub_yaw = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 3280, 720)
    link(g_cyaw, "CurrentBladeYaw", sub_yaw, "A")
    set_val(sub_yaw, "B", "18.0")
    swept_ok = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 3480, 680)
    link(ang_deg, "ReturnValue", swept_ok, "A")
    link(sub_yaw, "ReturnValue", swept_ok, "B")

    and_ang = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 3680, 600)
    link(in_arc, "ReturnValue", and_ang, "A")
    link(swept_ok, "ReturnValue", and_ang, "B")

    and_xy = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 3860, 500)
    link(in_rad, "ReturnValue", and_xy, "A")
    link(and_ang, "ReturnValue", and_xy, "B")

    # Check 3 (Medium-Height Vertical Capsule Band — CANNOT jump over!):
    # HeroFootRelZ = (HeroLoc.Z - HeroHalfHeight) - WaveGroundZ
    # HeroHeadRelZ = (HeroLoc.Z + HeroHalfHeight) - WaveGroundZ
    # Hit when HeroFootRelZ <= MaxHitHeight (175cm) AND HeroHeadRelZ >= MinHitHeight (50cm)
    # Standing Hero [0, 180] -> HIT; Jumping Peak Hero [122.6, 302.6] -> 122.6 <= 175 && 302.6 >= 50 -> HIT!
    t_cap = pos(ge_h.add_get_member_variable_node(unreal.Name("CapsuleComponent"), "/Script/Engine.Character"), 2200, 860)
    link(cast_cc, cc_pin, t_cap, "self")
    t_hh = pos(ge_h.add_call_function_node("/Script/Engine.CapsuleComponent:GetScaledCapsuleHalfHeight"), 2460, 860)
    link(t_cap, "CapsuleComponent", t_hh, "self")

    brk_tloc = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), 2460, 980)
    link(t_loc, "ReturnValue", brk_tloc, "InVec")

    foot_z = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 2700, 920)
    link(brk_tloc, "Z", foot_z, "A")
    link(t_hh, "ReturnValue", foot_z, "B")

    head_z = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 2700, 1040)
    link(brk_tloc, "Z", head_z, "A")
    link(t_hh, "ReturnValue", head_z, "B")

    get_gz = pos(ge_h.add_get_member_variable_node(unreal.Name("WaveGroundZ")), 2700, 1160)

    foot_rel = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 2920, 920)
    link(foot_z, "ReturnValue", foot_rel, "A")
    link(get_gz, "WaveGroundZ", foot_rel, "B")

    head_rel = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), 2920, 1060)
    link(head_z, "ReturnValue", head_rel, "A")
    link(get_gz, "WaveGroundZ", head_rel, "B")

    g_maxh = pos(ge_h.add_get_member_variable_node(unreal.Name("MaxHitHeight")), 2920, 1200)
    g_minh = pos(ge_h.add_get_member_variable_node(unreal.Name("MinHitHeight")), 2920, 1280)

    le_maxh = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 3160, 940)
    link(foot_rel, "ReturnValue", le_maxh, "A")
    link(g_maxh, "MaxHitHeight", le_maxh, "B")

    ge_minh = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 3160, 1080)
    link(head_rel, "ReturnValue", ge_minh, "A")
    link(g_minh, "MinHitHeight", ge_minh, "B")

    and_z = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 3400, 1000)
    link(le_maxh, "ReturnValue", and_z, "A")
    link(ge_minh, "ReturnValue", and_z, "B")

    and_geo = pos(ge_h.add_call_function_node("/Script/Engine.KismetMathLibrary:BooleanAND"), 4060, 740)
    link(and_xy, "ReturnValue", and_geo, "A")
    link(and_z, "ReturnValue", and_geo, "B")

    br_hit = pos(ge_h.add_branch_node(), 2300, 0)
    link(br_valid, "then", br_hit, "execute")
    link(and_geo, "ReturnValue", br_hit, "Condition")

    # Apply hit once: HitActors.Add(Hero) -> Instigator.CombatComp.TryHurtTarget(Hero, MyContext) -> Hit VFX + SFX
    add_hit = pos(ge_h.add_call_function_node("/Script/Engine.KismetArrayLibrary:Array_Add"), 2580, 0)
    link(br_hit, "then", add_hit, "execute")
    link(get_hits, "HitActors", add_hit, "TargetArray")
    link(cast_cc, cc_pin, add_hit, "NewItem")

    get_ccomp = pos(ge_h.add_get_member_variable_node(unreal.Name("CombatComp"), "/Script/basic_tps.CombatCharacter"), 2580, 200)
    link(brk_ctx, "Instigator", get_ccomp, "self")
    try_hurt = pos(ge_h.add_call_function_node("/Script/basic_tps.CombatComponent:TryHurtTarget"), 2860, 0)
    link(add_hit, "then", try_hurt, "execute")
    link(get_ccomp, "CombatComp", try_hurt, "self")
    link(cast_cc, cc_pin, try_hurt, "Target")
    link(get_ctx, "MyContext", try_hurt, "EffectContext")

    hit_vfx = pos(ge_h.add_call_function_node("/Script/Niagara.NiagaraFunctionLibrary:SpawnSystemAtLocation"), 3180, 0)
    link(try_hurt, "then", hit_vfx, "execute")
    set_val(hit_vfx, "SystemTemplate", NS_IMPACT)
    link(t_loc, "ReturnValue", hit_vfx, "Location")
    set_val(hit_vfx, "Scale", "1.1,1.1,1.1")

    hit_sfx = pos(ge_h.add_call_function_node("/Script/Engine.GameplayStatics:PlaySoundAtLocation"), 3540, 0)
    link(hit_vfx, "then", hit_sfx, "execute")
    set_val(hit_sfx, "Sound", SFX_HIT)
    link(t_loc, "ReturnValue", hit_sfx, "Location")

    # Compile CheckAndHitTargets first so EventGraph can call it
    BEL.compile_blueprint(bp)

    # ---- EventGraph: BeginPlay & Tick ----
    eg = BEL.find_event_graph(bp)
    ge = BGE.get_graph_editor(eg)

    ev_bp = BEL.add_event_override(bp, unreal.Name("ReceiveBeginPlay"), unreal.IntPoint(0, 0))
    get_ctx_bp = pos(ge.add_get_member_variable_node(unreal.Name("MyContext")), 0, 200)
    brk_ctx_bp = create_node_matching(ge, "BreakEffectContext", 180, 200)
    link(get_ctx_bp, "MyContext", brk_ctx_bp, "EffectContext")

    # Cast SkillLogic -> BP_SKLG_MidSweep to pull tunable parameters
    cast_sklg = create_node_matching(ge, "CastToBP_SKLG_MidSweep", 300, 0)
    sklg_pin = find_cast_out_pin_name(cast_sklg)
    link(ev_bp, "then", cast_sklg, "execute")
    link(brk_ctx_bp, "SkillLogic", cast_sklg, "Object")

    sklg_cls_path = f"{sklg_path}.BP_SKLG_MidSweep_C"
    px = 620
    prev_set = None
    for vname in ("SweepRadius", "SweepHalfAngleDeg", "VisualHeightOffset", "MinHitHeight", "MaxHitHeight", "SweepDuration"):
        g_src = pos(ge.add_get_member_variable_node(unreal.Name(vname), sklg_cls_path), px, 220)
        link(cast_sklg, sklg_pin, g_src, "self")
        s_dst = pos(ge.add_set_member_variable_node(unreal.Name(vname)), px, 0)
        link(g_src, vname, s_dst, vname)
        if prev_set is None:
            link(cast_sklg, "then", s_dst, "execute")
        else:
            link(prev_set, "then", s_dst, "execute")
        prev_set = s_dst
        px += 220

    # Snap Actor to Boss ground Z; set BladePivot & ArcFlashPivot relative Z to VisualHeightOffset
    isv_bp = pos(ge.add_call_function_node("/Script/Engine.KismetSystemLibrary:IsValid"), px, 260)
    link(brk_ctx_bp, "Instigator", isv_bp, "Object")
    br_bp = pos(ge.add_branch_node(), px + 80, 0)
    link(prev_set, "then", br_bp, "execute")
    link(cast_sklg, "CastFailed", br_bp, "execute")
    link(isv_bp, "ReturnValue", br_bp, "Condition")

    iloc = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_GetActorLocation"), px + 80, 380)
    link(brk_ctx_bp, "Instigator", iloc, "self")
    brk_il = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:BreakVector"), px + 300, 380)
    link(iloc, "ReturnValue", brk_il, "InVec")

    icap = pos(ge.add_get_member_variable_node(unreal.Name("CapsuleComponent"), "/Script/Engine.Character"), px + 80, 520)
    link(brk_ctx_bp, "Instigator", icap, "self")
    ihh = pos(ge.add_call_function_node("/Script/Engine.CapsuleComponent:GetScaledCapsuleHalfHeight"), px + 320, 520)
    link(icap, "CapsuleComponent", ihh, "self")

    sub_gz = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Subtract_DoubleDouble"), px + 540, 440)
    link(brk_il, "Z", sub_gz, "A")
    link(ihh, "ReturnValue", sub_gz, "B")

    s_gz = pos(ge.add_set_member_variable_node(unreal.Name("WaveGroundZ")), px + 320, 0)
    link(br_bp, "then", s_gz, "execute")
    link(sub_gz, "ReturnValue", s_gz, "WaveGroundZ")

    mk_gloc = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), px + 760, 380)
    link(brk_il, "X", mk_gloc, "X")
    link(brk_il, "Y", mk_gloc, "Y")
    link(s_gz, "Output_Get", mk_gloc, "Z")

    set_aloc = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_SetActorLocation"), px + 560, 0)
    link(s_gz, "then", set_aloc, "execute")
    link(mk_gloc, "ReturnValue", set_aloc, "NewLocation")

    # Initialize CurrentBladeYaw = +SweepHalfAngleDeg and BladePivot relative loc Z = VisualHeightOffset
    g_half0 = pos(ge.add_get_member_variable_node(unreal.Name("SweepHalfAngleDeg")), px + 860, 180)
    s_cyaw0 = pos(ge.add_set_member_variable_node(unreal.Name("CurrentBladeYaw")), px + 860, 0)
    link(set_aloc, "then", s_cyaw0, "execute")
    link(g_half0, "SweepHalfAngleDeg", s_cyaw0, "CurrentBladeYaw")

    g_vho = pos(ge.add_get_member_variable_node(unreal.Name("VisualHeightOffset")), px + 1100, 260)
    mk_pz = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeVector"), px + 1300, 260)
    set_val(mk_pz, "X", "0.0")
    set_val(mk_pz, "Y", "0.0")
    link(g_vho, "VisualHeightOffset", mk_pz, "Z")

    g_bpiv0 = pos(ge.add_get_member_variable_node(unreal.Name("BladePivot")), px + 1120, 140)
    set_bpl = pos(ge.add_call_function_node("/Script/Engine.SceneComponent:K2_SetRelativeLocation"), px + 1120, 0)
    link(s_cyaw0, "then", set_bpl, "execute")
    link(g_bpiv0, "BladePivot", set_bpl, "self")
    link(mk_pz, "ReturnValue", set_bpl, "NewLocation")

    g_apiv0 = pos(ge.add_get_member_variable_node(unreal.Name("ArcFlashPivot")), px + 1440, 140)
    set_apl = pos(ge.add_call_function_node("/Script/Engine.SceneComponent:K2_SetRelativeLocation"), px + 1440, 0)
    link(set_bpl, "then", set_apl, "execute")
    link(g_apiv0, "ArcFlashPivot", set_apl, "self")
    link(mk_pz, "ReturnValue", set_apl, "NewLocation")

    # Play Slash SFX
    sfx_sl = pos(ge.add_call_function_node("/Script/Engine.GameplayStatics:PlaySoundAtLocation"), px + 1760, 0)
    link(set_apl, "then", sfx_sl, "execute")
    set_val(sfx_sl, "Sound", SFX_SLASH)
    link(mk_gloc, "ReturnValue", sfx_sl, "Location")

    # Initial Hit Check right at frame 0 (+90° start)
    call_hit0 = pos(ge.add_call_function_node(f"{path}.MGEF_MidSweepSlash_C:CheckAndHitTargets"), px + 2100, 0)
    link(sfx_sl, "then", call_hit0, "execute")

    # ---- Event Tick: Elapsed += DeltaSeconds -> sweep blade +90° -> -90° over SweepDuration -> CheckAndHitTargets -> fade & destroy ----
    ev_tk = BEL.add_event_override(bp, unreal.Name("ReceiveTick"), unreal.IntPoint(0, 780))

    g_el = pos(ge.add_get_member_variable_node(unreal.Name("Elapsed")), 0, 960)
    add_el = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 180, 960)
    link(g_el, "Elapsed", add_el, "A")
    link(ev_tk, "DeltaSeconds", add_el, "B")
    s_el = pos(ge.add_set_member_variable_node(unreal.Name("Elapsed")), 260, 780)
    link(ev_tk, "then", s_el, "execute")
    link(add_el, "ReturnValue", s_el, "Elapsed")

    # Progress = Clamp(Elapsed / SweepDuration, 0, 1)
    g_sdur = pos(ge.add_get_member_variable_node(unreal.Name("SweepDuration")), 360, 1020)
    div_p = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Divide_DoubleDouble"), 560, 980)
    link(s_el, "Output_Get", div_p, "A")
    link(g_sdur, "SweepDuration", div_p, "B")
    cl_p = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:FClamp"), 740, 980)
    link(div_p, "ReturnValue", cl_p, "Value")
    set_val(cl_p, "Min", "0.0")
    set_val(cl_p, "Max", "1.0")

    # CurrentBladeYaw = Lerp(+SweepHalfAngleDeg, -SweepHalfAngleDeg, Progress)
    g_ha = pos(ge.add_get_member_variable_node(unreal.Name("SweepHalfAngleDeg")), 740, 1140)
    neg_ha = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Multiply_DoubleDouble"), 940, 1180)
    link(g_ha, "SweepHalfAngleDeg", neg_ha, "A")
    set_val(neg_ha, "B", "-1.0")

    lerp_y = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Lerp"), 1140, 1060)
    link(g_ha, "SweepHalfAngleDeg", lerp_y, "A")
    link(neg_ha, "ReturnValue", lerp_y, "B")
    link(cl_p, "ReturnValue", lerp_y, "Alpha")

    s_cyaw = pos(ge.add_set_member_variable_node(unreal.Name("CurrentBladeYaw")), 580, 780)
    link(s_el, "then", s_cyaw, "execute")
    link(lerp_y, "ReturnValue", s_cyaw, "CurrentBladeYaw")

    # Rotate BladePivot to (0, 0, CurrentBladeYaw)
    mk_rot = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:MakeRotator"), 1360, 1060)
    set_val(mk_rot, "Roll", "0.0")
    set_val(mk_rot, "Pitch", "0.0")
    link(s_cyaw, "Output_Get", mk_rot, "Yaw")

    g_bpiv = pos(ge.add_get_member_variable_node(unreal.Name("BladePivot")), 840, 920)
    set_rot = pos(ge.add_call_function_node("/Script/Engine.SceneComponent:K2_SetRelativeRotation"), 880, 780)
    link(s_cyaw, "then", set_rot, "execute")
    link(g_bpiv, "BladePivot", set_rot, "self")
    link(mk_rot, "ReturnValue", set_rot, "NewRotation")

    # Active hit window: Elapsed <= SweepDuration + 0.04 -> CheckAndHitTargets
    add_win = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 1140, 920)
    link(g_sdur, "SweepDuration", add_win, "A")
    set_val(add_win, "B", "0.04")
    in_win = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:LessEqual_DoubleDouble"), 1340, 920)
    link(s_el, "Output_Get", in_win, "A")
    link(add_win, "ReturnValue", in_win, "B")

    br_win = pos(ge.add_branch_node(), 1260, 780)
    link(set_rot, "then", br_win, "execute")
    link(in_win, "ReturnValue", br_win, "Condition")

    call_hit_t = pos(ge.add_call_function_node(f"{path}.MGEF_MidSweepSlash_C:CheckAndHitTargets"), 1540, 780)
    link(br_win, "then", call_hit_t, "execute")

    # After active sweep (+0.16s linger), DestroyActor
    add_life = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:Add_DoubleDouble"), 1540, 980)
    link(g_sdur, "SweepDuration", add_life, "A")
    set_val(add_life, "B", "0.18")
    ge_life = pos(ge.add_call_function_node("/Script/Engine.KismetMathLibrary:GreaterEqual_DoubleDouble"), 1740, 980)
    link(s_el, "Output_Get", ge_life, "A")
    link(add_life, "ReturnValue", ge_life, "B")

    br_end = pos(ge.add_branch_node(), 1540, 880)
    link(br_win, "else", br_end, "execute")
    link(ge_life, "ReturnValue", br_end, "Condition")

    dest_end = pos(ge.add_call_function_node("/Script/Engine.Actor:K2_DestroyActor"), 1820, 880)
    link(br_end, "then", dest_end, "execute")

    # Configure defaults on CDO
    BEL.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cfg = cdo.get_editor_property("effect_config")
    cfg.set_editor_property("spawn_space", unreal.VfxSpawnSpace.WORLD_SPACE_INSTIGATOR)
    cfg.set_editor_property("init_rotation_with_space_actor", True)
    cfg.set_editor_property("always_rotation_with_space_actor", False)
    cfg.set_editor_property("hurt_target_when_hit", False)
    cfg.set_editor_property("life_span", 0.55)
    cdo.set_editor_property("effect_config", cfg)
    cdo.set_editor_property("SweepRadius", 300.0)
    cdo.set_editor_property("SweepHalfAngleDeg", 90.0)
    cdo.set_editor_property("VisualHeightOffset", 115.0)
    cdo.set_editor_property("MinHitHeight", 50.0)
    cdo.set_editor_property("MaxHitHeight", 175.0)
    cdo.set_editor_property("SweepDuration", 0.22)
    cdo.set_editor_property("OverlapObjectTypes", [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY3])  # Pawn

    verify_and_save_bp(bp, path)
    return bp, path


# ------------------------------------------------------------------ 6. Finalize BP_SKLG_MidSweep & SkillBaseVo
def finalize_sklg(sklg_bp, sklg_path, tele_path, slash_path):
    tele_cls = unreal.load_class(None, f"{tele_path}.MGEF_MidSweepTelegraph_C")
    slash_cls = unreal.load_class(None, f"{slash_path}.MGEF_MidSweepSlash_C")
    set_cdo_defaults(sklg_bp, {
        "magic_effect_class_list": [tele_cls, slash_cls],
    })
    verify_and_save_bp(sklg_bp, sklg_path)


def update_skill_table():
    dt = unreal.load_asset("/Game/TableData/SkillBaseVo")
    dfl = unreal.DataTableFunctionLibrary
    rows = list(csv.reader(io.StringIO(dfl.export_data_table_to_csv_string(dt))))
    header, body = rows[0], [r for r in rows[1:] if r]
    col = {h: i for i, h in enumerate(header)}

    body = [r for r in body if r[0] != "BossMidSweep" and r[col["ID"]] != "200012"]
    new_row = [""] * len(header)
    vals = {
        "---": "BossMidSweep",
        "ID": "200012",
        "MagName": "亡骨中位横扫",
        "skillVisualDataID": "Enemy/BP_SKLG_MidSweep",
        "level": "1",
        "effectLevel": "0",
        "TargetType": "0",
        "GroupTargets": "1",
        "allowMiss": "0",
        "EffectType": "1",
        "Spell": "0",
        "needLevel": "0",
        "needExp": "0",
        "distanceTarget": "300",
        "CD": "7500",
        "MaxCharges": "1",
        "icon": "",
        "desc": "在胸腹中等高度向前方180度横扫3米，无法跳跃越过，必须按Shift闪避脱离范围或绕背。",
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
    w(f"SkillBaseVo updated (200012 BossMidSweep): ok={ok}")


try:
    mi_tel, mi_blade, mi_rim = build_materials()
    am = build_montage()
    sklg_bp, sklg_path = create_sklg_shell(am)
    tele_bp, tele_path = build_telegraph_mgef(mi_tel, mi_rim)
    slash_bp, slash_path = build_slash_mgef(mi_blade, mi_rim, sklg_path)
    finalize_sklg(sklg_bp, sklg_path, tele_path, slash_path)
    update_skill_table()
    w("ALL MID SWEEP SKILL ASSETS BUILT OK")
except Exception:
    w("FATAL:", traceback.format_exc())

open(OUT, "w", encoding="utf-8").write("\n".join(log))
print("DONE, wrote", OUT)
