# -*- coding: utf-8 -*-
"""
第一关 Boss（腐朽骷髅王 BP_SkeletonKing / 1119）全面重做脚本（可重复执行）：
参考第一关小怪重做（build_skeleton_army_mobs.py + AMonsterAIController）：
  1. 彻底清理废弃的半圈攻击（BossMidSweep / 200012）特效、蒙太奇、SKLG、技能表行与旧 AIC_SkeletonKing
  2. 基于 SkeletonArmy/Warlord（双手巨剑骷髅领主）构建：
     - 八向移动混合空间 BS_Warlord_Loco + 动画蓝图 ABP_Warlord
     - Warlord 近战与交互蒙太奇（横斩、回斩、重劈、突刺、战吼、指敌挑衅、死亡）
     - Boss 巨剑近战命中盒 MGEF_BossMeleeHit 与 4 招近战普攻/连招/突进（200131~200134）
  3. 改造 BP_SkeletonKing：
     - 换装 SK_SkeletonWarlord + 双手巨剑 SM_SkeletonSword（死亡脱落）
     - 改用 AMonsterAIController，高战斗欲望 + 多招式连招 + 全招霸体 + bUninterruptibleAttack=True（攻击绝不被打断）
     - 仅配 2 个 Boss 专属技能：
         * 200011 震地冲击波（外扩圆弧，bUnblockable=True，必须跳跃应对）
         * 200013 幽冥裂斩波（线性攻击，bUnblockable=False，必须举盾应对）
  4. 同步调整 Map01_01~03 中已摆放 Boss 的胶囊体贴地高度（Z = hh * scale + 2）

注意：执行前请先执行 build_boss_ground_wave_skill.py 与 build_boss_linear_wave_skill.py（或用 --all 串行全建）。
"""
import csv
import io
import os
import traceback
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "BossSkeletonKingBuild.txt")
log = []

def w(*a):
    s = " ".join(str(x) for x in a)
    log.append(s)
    unreal.log("[BossKing] " + s)

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
AL = unreal.AnimationLibrary
BEL = unreal.BlueprintEditorLibrary
BGE = unreal.BlueprintGraphEditor
PIN = unreal.BlueprintGraphPinLibrary
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDFL = unreal.SubobjectDataBlueprintFunctionLibrary

ROOT = "/Game/Enemies/SkeletonArmy"
MONT_DIR = ROOT + "/Montages"
SKL_DIR = "/Game/TableDataExtra/Skills/Enemy/SkelArmy"
WA = "/Game/SkeletonArmy/Animations/Warlord/"
WARLORD_SKEL = "/Game/SkeletonArmy/Characters/Warlord/SkeletonWarlord_Skeleton"
WARLORD_MESH = "/Game/SkeletonArmy/Characters/Warlord/SK_SkeletonWarlord"
WARLORD_SWORD = "/Game/SkeletonArmy/Meshes/Warlord/SM_SkeletonSword"
WARLORD_SWORD_TF = ((-7.065076, 6.145232, -3.539040), (70.192856, -168.780106, -79.432892))  # (loc), (pitch, yaw, roll)

BOSS_BP_PATH = "/Game/Enemies/SkeletonLight/BP_SkeletonKing"
OLD_AIC_PATH = "/Game/Enemies/SkeletonLight/AIC_SkeletonKing"
EMITTER = "/Game/CombatActors/MagicEffectEmitter/MGEFET_SkillAnimEvent.MGEFET_SkillAnimEvent_C"
AN_SKILL = "/Game/AnimNotifies/AN_SkillAnim.AN_SkillAnim_C"
SRC_MELEE_HIT = "/Game/Enemies/SkeletonLight/MGEF_SkeletonLightAttack"
BOSS_MELEE_HIT_PATH = ROOT + "/MGEF_BossMeleeHit"
SWING_SFX = "/Game/Mediveal_Fight_Sounds_HD_Remake/Cues/Light_Sword_Swing_{}_Cue"


def ensure_dir(p):
    if not EAL.does_directory_exist(p):
        EAL.make_directory(p)


def gtag(name):
    t = unreal.GameplayTag()
    t.import_text(f'(TagName="{name}")')
    return t


# ============================================================ 1. 清理废弃半圈攻击 (200012) 与旧 AIC
ABANDONED_ASSETS = [
    "/Game/CombatActors/MagicEffect/BossMidSweep/MGEF_MidSweepSlash",
    "/Game/CombatActors/MagicEffect/BossMidSweep/MGEF_MidSweepTelegraph",
    "/Game/CombatActors/MagicEffect/BossMidSweep/MI_BossMidSweep_Blade",
    "/Game/CombatActors/MagicEffect/BossMidSweep/MI_BossMidSweep_Rim",
    "/Game/CombatActors/MagicEffect/BossMidSweep/MI_BossMidSweep_Telegraph",
    "/Game/TableDataExtra/Skills/Enemy/BP_SKLG_MidSweep",
    "/Game/TableDataExtra/Skills/Enemy/AM_SkeletonKing_MidSweep",
]
ABANDONED_DIR = "/Game/CombatActors/MagicEffect/BossMidSweep"

OLD_BOSS_BP_VARS = [
    "OnlyForMonsterBaseID",
    "GroundWaveInitialDelay",
    "MeleeAttacksBeforeWave",
    "MeleeAttackRange",
    "bEnableGroundWave",
    "GroundWaveSkillID",
    "GroundWaveMaxRange",
    "GroundWaveMidRangeThreshold",
    "bEnableMidSweep",
    "MidSweepSkillID",
    "MidSweepTriggerRange",
]


def cleanup_abandoned():
    # 先把 BP_SkeletonKing 与旧 AIC_SkeletonKing 解绑并清理旧变量，确保能干净删除旧 AIC
    bp = unreal.load_asset(BOSS_BP_PATH)
    if bp:
        existing_vars = [str(n) for n in BEL.list_member_variable_names(bp)]
        eg = BEL.find_event_graph(bp)
        ge_bp = BGE.get_graph_editor(eg) if eg else None
        for v in OLD_BOSS_BP_VARS:
            if v in existing_vars and ge_bp:
                ge_bp.remove_member_variable(unreal.Name(v))
                w("  removed old BP var:", v)
        BEL.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("ai_controller_class", unreal.MonsterAIController.static_class())
        BEL.compile_blueprint(bp)
        EAL.save_loaded_asset(bp, False)

    for p in ABANDONED_ASSETS + [OLD_AIC_PATH]:
        if EAL.does_asset_exist(p):
            ok = EAL.delete_asset(p)
            w(f"  delete asset {p} -> {ok}")
    if EAL.does_directory_exist(ABANDONED_DIR):
        ok = EAL.delete_directory(ABANDONED_DIR)
        w(f"  delete dir {ABANDONED_DIR} -> {ok}")

    # 从技能表删除 200012 (BossMidSweep)
    dt = unreal.load_asset("/Game/TableData/SkillBaseVo")
    dfl = unreal.DataTableFunctionLibrary
    rows = list(csv.reader(io.StringIO(dfl.export_data_table_to_csv_string(dt))))
    header, body = rows[0], [r for r in rows[1:] if r]
    col = {h: i for i, h in enumerate(header)}
    before = len(body)
    body = [r for r in body if r[0] != "BossMidSweep" and r[col["ID"]] != "200012"]
    if len(body) != before:
        buf = io.StringIO()
        csv.writer(buf, lineterminator="\n").writerows([header] + body)
        ok = dfl.fill_data_table_from_csv_string(dt, buf.getvalue())
        EAL.save_loaded_asset(dt, False)
        w(f"  removed 200012 BossMidSweep from SkillBaseVo (ok={ok})")


# ============================================================ 2. Warlord 移动混合空间 + 动画蓝图
def build_warlord_loco():
    ensure_dir(ROOT)
    bs_name = "BS_Warlord_Loco"
    bs_path = f"{ROOT}/{bs_name}"
    skel = unreal.load_asset(WARLORD_SKEL)
    if EAL.does_asset_exist(bs_path):
        bs = unreal.load_asset(bs_path)
    else:
        f = unreal.BlendSpaceFactoryNew()
        f.set_editor_property("target_skeleton", skel)
        bs = AT.create_asset(bs_name, ROOT, unreal.BlendSpace, f)

    idle = WA + "2H_skeleton_combat_mode"
    walk = WA + "2H_skeleton_with_weapon_walk"
    left = WA + "Skeleton_Moving_left"
    right = WA + "Skeleton_Moving_right"
    back = WA + "Skeleton_walking_back"
    run = WA + "2H_skeleton_charging"

    samples = []
    for x in (-180, -90, 0, 90, 180):
        samples.append((idle, x, 0, 1.0))
    samples += [(walk, 0, 90, 1.15), (left, -90, 90, 1.2), (right, 90, 90, 1.15), (back, -180, 90, 1.35), (back, 180, 90, 1.35)]
    samples += [(walk, 0, 200, 2.3), (left, -90, 200, 2.5), (right, 90, 200, 2.4), (back, -180, 200, 2.8), (back, 180, 200, 2.8)]
    samples += [(run, 0, 420, 1.25), (run, -90, 420, 1.25), (run, 90, 420, 1.25), (back, -180, 420, 3.2), (back, 180, 420, 3.2)]

    anims, pts, rates = [], [], []
    for a, x, y, r in samples:
        anims.append(unreal.load_asset(a))
        pts.append(unreal.Vector2D(float(x), float(y)))
        rates.append(float(r))
    n = unreal.MonsterAnimInstance.setup_locomotion_blend_space(bs, 450.0, anims, pts, rates)

    # 尝试重建混合空间采样网格（在有 Slate 编辑器时打开再关会触发 ResampleData）
    try:
        aes = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
        if aes:
            aes.open_editor_for_assets([bs])
            bs.modify()
            EAL.save_loaded_asset(bs, False)
            aes.close_all_editors_for_asset(bs)
        else:
            EAL.save_loaded_asset(bs, False)
    except Exception as e:
        w("  BlendSpace editor open skipped (headless):", e)
        EAL.save_loaded_asset(bs, False)
    w(f"  {bs_name}: 采样 {n}/{len(anims)}")

    # ABP_Warlord
    abp_name = "ABP_Warlord"
    abp_path = f"{ROOT}/{abp_name}"
    if EAL.does_asset_exist(abp_path):
        abp = unreal.load_asset(abp_path)
    else:
        f = unreal.AnimBlueprintFactory()
        f.set_editor_property("target_skeleton", skel)
        f.set_editor_property("parent_class", unreal.MonsterAnimInstance)
        abp = AT.create_asset(abp_name, ROOT, unreal.AnimBlueprint, f)

    graph = next(g for g in BEL.list_graphs(abp) if g.get_name() == "AnimGraph")
    ge = BGE.get_graph_editor(graph)
    nodes = list(ge.list_all_nodes())
    root = next(n for n in nodes if "Root" in n.get_class().get_name())
    others = [n for n in nodes if n != root]
    if others:
        ge.remove_nodes(others)

    def find_type(*needles, exclude=()):
        avail = [str(t) for t in ge.list_available_nodes([])]
        for t in avail:
            tl = t.lower()
            if all(n.lower() in tl for n in needles) and not any(e.lower() in tl for e in exclude):
                return t
        return None

    def pin(node, name, direction):
        for p in BEL.list_all_pins(node):
            if str(PIN.get_pin_name(p)).lower() == name.lower() and PIN.get_pin_direction(p) == direction:
                return p
        raise RuntimeError(f"{BEL.get_node_title(node)} 缺少引脚 {name}")

    def link(a, ap, b, bp_):
        if not PIN.try_create_connection(pin(a, ap, unreal.EdGraphPinDirection.EGPD_OUTPUT), pin(b, bp_, unreal.EdGraphPinDirection.EGPD_INPUT)):
            raise RuntimeError(f"连线失败 {BEL.get_node_title(a)}.{ap} -> {BEL.get_node_title(b)}.{bp_}")

    def get_var_node(var, x, y):
        for fn in (
            lambda: ge.add_get_member_variable_node(unreal.Name(var), unreal.Vector2D(x, y)),
            lambda: ge.add_get_member_variable_node(var, unreal.Vector2D(x, y)),
            lambda: ge.add_get_member_variable_node(unreal.Name(var)),
        ):
            try:
                n = fn()
                if n:
                    BEL.set_node_pos(n, unreal.IntPoint(int(x), int(y)))
                    return n
            except Exception:
                pass
        raise RuntimeError(f"建不了变量节点 {var}")

    bs_type = find_type("混合空间播放器", bs_name) or find_type("blendspace player", bs_name)
    slot_type = find_type("slot", "defaultslot") or find_type("slot", exclude=("group",))
    w(f"  {abp_name} nodes: bs={bs_type} slot={slot_type}")
    n_bs = ge.create_node_from_name(bs_type, unreal.Vector2D(-500, 0), [])
    n_slot = ge.create_node_from_name(slot_type, unreal.Vector2D(-200, 0), [])
    n_spd = get_var_node("Speed", -800, 80)
    n_dir = get_var_node("Direction", -800, -20)
    link(n_dir, "Direction", n_bs, "X")
    link(n_spd, "Speed", n_bs, "Y")
    link(n_bs, "Pose", n_slot, "Source")
    link(n_slot, "Pose", root, "Result")
    BEL.compile_blueprint(abp)
    EAL.save_loaded_asset(abp, False)
    w(f"  {abp_name} ready")
    return abp


# ============================================================ 3. Warlord 蒙太奇 + 近战命中盒 + 4 招近战技能
MONTAGES = {
    "AM_Warlord_SwingR": (WA + "2H_skeleton_swing_mid_right", 0.95, 0.45, 1),
    "AM_Warlord_SwingL": (WA + "2H_skeleton_swing_mid_left", 1.00, 0.50, 2),
    "AM_Warlord_Chop":   (WA + "2H_skeleton_sword_swing_high_straight_down", 0.85, 0.49, 3),
    "AM_Warlord_Thrust": (WA + "2H_skeleton_sword_thrust_mid", 0.95, 0.51, 4),
    "AM_Warlord_Anger":  (WA + "Skeleton_anger", 1.10, None, None),
    "AM_Warlord_Point":  (WA + "Skeleton_pointing_A", 1.15, None, None),
    "AM_Warlord_Death":  (WA + "Skeleton_Dying_A", 1.00, None, None),
}
M = {}


def build_warlord_montages():
    ensure_dir(MONT_DIR)
    an_cls = unreal.load_class(None, AN_SKILL)
    for name, (seq_path, rate, hit_t, swing) in MONTAGES.items():
        path = f"{MONT_DIR}/{name}"
        seq = unreal.load_asset(seq_path)
        if not seq:
            raise RuntimeError(f"缺动画 {seq_path}")
        if EAL.does_asset_exist(path):
            am = unreal.load_asset(path)
        else:
            f = unreal.AnimMontageFactory()
            f.set_editor_property("source_animation", seq)
            f.set_editor_property("target_skeleton", seq.get_editor_property("skeleton"))
            am = AT.create_asset(name, MONT_DIR, unreal.AnimMontage, f)
        am.modify()
        am.set_editor_property("rate_scale", float(rate))
        AL.remove_all_animation_notify_tracks(am)
        if hit_t is not None:
            AL.add_animation_notify_track(am, "SkillEvents", unreal.LinearColor(1.0, 0.4, 0.2, 1.0))
            n = AL.add_animation_notify_event(am, "SkillEvents", float(hit_t), an_cls)
            n.set_editor_property("EventTag", gtag("SkillAnimEvent.SpawnExecuteEffect"))
            if swing:
                snd = unreal.load_asset(SWING_SFX.format(swing))
                if snd:
                    ps = AL.add_animation_notify_event(am, "SkillEvents", max(0.0, float(hit_t) - 0.12), unreal.AnimNotify_PlaySound)
                    ps.set_editor_property("sound", snd)
        EAL.save_loaded_asset(am, False)
        M[name] = am
    w(f"Warlord 蒙太奇 {len(M)} 个")


def mont(name):
    if name not in M:
        M[name] = unreal.load_asset(f"{MONT_DIR}/{name}")
    return M[name]


def build_boss_melee_hitbox():
    if not EAL.does_asset_exist(BOSS_MELEE_HIT_PATH):
        if not EAL.duplicate_asset(SRC_MELEE_HIT, BOSS_MELEE_HIT_PATH):
            raise RuntimeError(f"Failed duplicate {SRC_MELEE_HIT} -> {BOSS_MELEE_HIT_PATH}")
    bp = unreal.load_asset(BOSS_MELEE_HIT_PATH)
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        d = SDS.k2_find_subobject_data_from_handle(h)
        o = SDFL.get_associated_object(d)
        if o and "MainCollider" in o.get_name():
            # 适配 1.5x 巨剑骷髅王的前方挥砍范围（宽 115cm，前伸至 ~245cm）
            o.set_editor_property("relative_location", unreal.Vector(155.0, 0.0, 95.0))
            o.set_editor_property("relative_scale3d", unreal.Vector(1.75, 1.15, 1.25))
            w("  MGEF_BossMeleeHit MainCollider updated")
    BEL.compile_blueprint(bp)
    EAL.save_loaded_asset(bp, False)
    return f"{BOSS_MELEE_HIT_PATH}.MGEF_BossMeleeHit_C"


MELEE_SKILLS = [
    (200131, "BossWarlord_SwingR", "领主横斩", "AM_Warlord_SwingR", 100),
    (200132, "BossWarlord_SwingL", "领主回斩", "AM_Warlord_SwingL", 95),
    (200133, "BossWarlord_Chop",   "领主重劈", "AM_Warlord_Chop",   135),
    (200134, "BossWarlord_Thrust", "领主突刺", "AM_Warlord_Thrust", 115),
]


def build_boss_melee_skills(hitbox_cls_path):
    ensure_dir(SKL_DIR)
    emitter = unreal.load_class(None, EMITTER)
    fx_cls = unreal.load_class(None, hitbox_cls_path)
    for sid, row, cn, mname, pct in MELEE_SKILLS:
        path = f"{SKL_DIR}/BP_SKLG_{row}"
        if EAL.does_asset_exist(path):
            bp = unreal.load_asset(path)
        else:
            bp = BEL.create_blueprint_asset_with_parent(path, unreal.SkillLogicBase)
        BEL.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("skill_montage", mont(mname))
        cdo.set_editor_property("magic_effect_emitter_class", emitter)
        cdo.set_editor_property("magic_effect_class_list", [fx_cls, fx_cls])
        cdo.set_editor_property("damage_percent", pct)
        cdo.set_editor_property("use_gear_elements", True)
        cdo.set_editor_property("unblockable", False)
        BEL.compile_blueprint(bp)
        EAL.save_loaded_asset(bp, False)

    dt = unreal.load_asset("/Game/TableData/SkillBaseVo")
    dfl = unreal.DataTableFunctionLibrary
    rows = list(csv.reader(io.StringIO(dfl.export_data_table_to_csv_string(dt))))
    header, body = rows[0], [r for r in rows[1:] if r]
    col = {h: i for i, h in enumerate(header)}
    tmpl = next((r for r in body if r[col["ID"]] == "200009"), None)
    if tmpl is None:
        raise RuntimeError("技能表里没找到 200009 模板行")
    ids = {str(s[0]) for s in MELEE_SKILLS}
    body = [r for r in body if r[col["ID"]] not in ids]
    for sid, row, cn, mname, pct in MELEE_SKILLS:
        r = list(tmpl)
        vals = {
            "---": row,
            "ID": str(sid),
            "MagName": cn,
            "skillVisualDataID": f"Enemy/SkelArmy/BP_SKLG_{row}",
            "CD": "0",
            "MaxCharges": "1",
            "EffectType": "1",
            "desc": cn,
        }
        for k, v in vals.items():
            if k in col:
                r[col[k]] = v
        body.append(r)
    buf = io.StringIO()
    csv.writer(buf, lineterminator="\n").writerows([header] + body)
    ok = dfl.fill_data_table_from_csv_string(dt, buf.getvalue())
    EAL.save_loaded_asset(dt, False)
    w(f"Boss 近战技能 {len(MELEE_SKILLS)} 个写入技能表 ok={ok}")


# ============================================================ 4. 重做 BP_SkeletonKing
def make_move(skill, mn, mx, w_=1.0, cd=0.0, lunge=0.0, ls=0.15, le=0.45, track=0.25, trate=240.0,
              nxt=-1, chance=0.0, ctime=0.0, combo_only=False, counter=False, ranged=False, armor=True):
    m = unreal.MonsterAttackMove()
    for k, v in dict(
        skill_id=skill, min_range=mn, max_range=mx, weight=w_, cooldown=cd,
        lunge_distance=lunge, lunge_start=ls, lunge_end=le,
        track_time=track, track_rate=trate,
        combo_next=nxt, combo_chance=chance, combo_time=ctime,
        combo_only=combo_only, counter=counter, ranged=ranged, super_armor=armor,
    ).items():
        m.set_editor_property(k, v)
    return m


def handle_by_name(bp, comp_name):
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        d = SDS.k2_find_subobject_data_from_handle(h)
        obj = SDFL.get_associated_object(d)
        if obj and obj.get_name() in (comp_name, comp_name + "_GEN_VARIABLE"):
            return h, obj
    return None, None


def rebuild_boss_bp(abp):
    bp = unreal.load_asset(BOSS_BP_PATH)
    if not bp:
        raise RuntimeError(f"Cannot load {BOSS_BP_PATH}")

    # 挂载 Warlord 双手巨剑（挂 WeaponRight_Socket，死亡时物理脱落）
    mesh_h, _ = handle_by_name(bp, "CharacterMesh0")
    h_w, comp_w = handle_by_name(bp, "WeaponR")
    if comp_w is None:
        params = unreal.AddNewSubobjectParams()
        params.set_editor_property("parent_handle", mesh_h)
        params.set_editor_property("new_class", unreal.StaticMeshComponent)
        params.set_editor_property("blueprint_context", bp)
        h_w, _ = SDS.add_new_subobject(params)
        SDS.rename_subobject(h_w, unreal.Text("WeaponR"))
        comp_w = SDFL.get_associated_object(SDS.k2_find_subobject_data_from_handle(h_w))
    loc, rot = WARLORD_SWORD_TF
    comp_w.set_editor_property("static_mesh", unreal.load_asset(WARLORD_SWORD))
    comp_w.set_editor_property("relative_location", unreal.Vector(*loc))
    comp_w.set_editor_property("relative_rotation", unreal.Rotator(pitch=rot[0], yaw=rot[1], roll=rot[2]))
    comp_w.set_editor_property("component_tags", [unreal.Name("DropOnDeath")])
    comp_w.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp_w.set_editor_property("generate_overlap_events", False)
    ok_sock = unreal.MonsterCharacter.set_blueprint_component_socket(bp, unreal.Name("WeaponR"), unreal.Name("WeaponRight_Socket"))
    w(f"  BP_SkeletonKing.WeaponR -> WeaponRight_Socket ok={ok_sock}")
    BEL.compile_blueprint(bp)

    cdo = unreal.get_default_object(bp.generated_class())
    mesh = cdo.get_editor_property("mesh")
    mesh.set_editor_property("skeletal_mesh_asset", unreal.load_asset(WARLORD_MESH))
    mesh.set_editor_property("animation_mode", unreal.AnimationMode.ANIMATION_BLUEPRINT)
    mesh.set_editor_property("anim_class", abp.generated_class())
    mesh.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, -96.0))
    mesh.set_editor_property("relative_rotation", unreal.Rotator(pitch=0.0, yaw=-90.0, roll=0.0))

    cap = cdo.get_editor_property("capsule_component")
    cap.set_editor_property("capsule_radius", 40.0)
    cap.set_editor_property("capsule_half_height", 96.0)

    # 招式表：4 个双手巨剑近战动作/连招/突进 + 2 个 Boss 专属技能（全部霸体 super_armor=True）
    boss_moves = [
        # [0] 巨剑横斩 -> 65% 接 [1] 反手回斩
        make_move(200131, 0, 290, 3.2, cd=0.0, lunge=95, ls=0.18, le=0.44, track=0.28, trate=230, nxt=1, chance=0.65, ctime=0.72, counter=True, armor=True),
        # [1] 反手回斩（连招） -> 40% 接 [2] 巨剑重劈
        make_move(200132, 0, 300, 1.0, cd=0.0, lunge=80, ls=0.18, le=0.45, track=0.24, trate=220, nxt=2, chance=0.40, ctime=0.74, combo_only=True, armor=True),
        # [2] 巨剑重劈（高伤）
        make_move(200133, 0, 280, 1.8, cd=2.2, lunge=80, ls=0.20, le=0.46, track=0.30, trate=200, armor=True),
        # [3] 中距离突刺（带前冲位移追击）
        make_move(200134, 260, 560, 2.4, cd=4.0, lunge=280, ls=0.18, le=0.48, track=0.32, trate=240, armor=True),
        # [4] 专属技能 1：震地冲击波（外扩圆弧，不可举盾，必须跳跃应对）
        make_move(200011, 0, 950, 2.4, cd=9.5, lunge=0, track=0.25, trate=160, armor=True),
        # [5] 专属技能 2：幽冥裂斩波（高墙线性攻击，不可跳过，需举盾应对；前 0.34 动画秒≈0.65 实秒追踪，临发锁定）
        make_move(200013, 0, 1100, 2.8, cd=8.0, lunge=0, track=0.34, trate=180, armor=True),
    ]

    props = dict(
        monster_base_id=1119,
        ai_controller_class=unreal.MonsterAIController.static_class(),
        auto_possess_ai=unreal.AutoPossessAI.PLACED_IN_WORLD_OR_SPAWNED,
        death_hide_material_slots=[],
        drop_weapons_on_death=True,
        attack_skill_id=0,
        # 关键：Boss 攻击绝不被玩家打断（免疫受击硬直、背击打断、眩晕打断、格挡打断）
        uninterruptible_attack=True,
        hit_montage=None,
        hit_montage_back=None,
        poise_hits=0,
        death_montage=mont("AM_Warlord_Death"),
        alert_montage=mont("AM_Warlord_Anger"),
        taunt_montages=[mont("AM_Warlord_Point")],  # 吼叫不当挑衅用（像在叫人）
        taunt_chance=0.18,
        # 高战斗欲望 + 沉稳压迫感
        attack_moves=boss_moves,
        ranged_fighter=False,
        turn_rate_deg_per_sec=150.0,
        turn_acceleration=540.0,
        attack_facing_tolerance=22.0,
        attack_delay_min=0.08,
        attack_delay_max=0.22,
        pending_attack_timeout=2.2,
        patrol_speed=110.0,
        combat_walk_speed=210.0,
        strafe_speed=130.0,
        backward_walk_speed=80.0,
        run_speed=410.0,
        engage_range=520.0,
        hold_range_min=320.0,
        hold_range_max=460.0,
        attack_rounds_min=2,
        attack_rounds_max=4,
        back_off_chance=0.35,  # 出招后绕着玩家换位（不倒退）
        aggro_radius=1400.0,
        alert_radius=1500.0,
        lose_target_distance=3500.0,
        dodge_chance=0.0,
        guard_chance=0.0,
    )
    for k, v in props.items():
        cdo.set_editor_property(k, v)

    BEL.compile_blueprint(bp)
    errs = []
    for g in BEL.list_graphs(bp):
        ge = BGE.get_graph_editor(g)
        for b in ge.list_nodes_with_errors():
            errs.append(f"{g.get_name()}: {BEL.get_node_title(b)}")
    if errs:
        raise RuntimeError(f"BP_SkeletonKing compile errors: {errs}")
    EAL.save_loaded_asset(bp, False)
    w(f"BP_SkeletonKing rebuilt cleanly ({len(boss_moves)} moves, uninterruptible_attack=True)")


# ============================================================ 5. 更新 Map01 关卡中 Boss 贴地高度
def fix_map01_boss_heights():
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    ass = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for lvl in ("/Game/Maps/Map01/Lvl_Map01_01", "/Game/Maps/Map01/Lvl_Map01_02", "/Game/Maps/Map01/Lvl_Map01_03"):
        les.load_level(lvl)
        changed = False
        for a in list(ass.get_all_level_actors()):
            if a.get_class().get_name() == "BP_SkeletonKing_C":
                sc = a.get_actor_scale3d().z
                want_z = 96.0 * sc + 2.0
                loc = a.get_actor_location()
                if abs(loc.z - want_z) > 1.0:
                    a.set_actor_location(unreal.Vector(loc.x, loc.y, want_z), False, False)
                    w(f"  {lvl}: {a.get_actor_label()} Z {loc.z:.1f} -> {want_z:.1f} (scale={sc:.2f})")
                    changed = True
        if changed:
            les.save_current_level()


try:
    cleanup_abandoned()
    abp = build_warlord_loco()
    build_warlord_montages()
    hitbox_cls = build_boss_melee_hitbox()
    build_boss_melee_skills(hitbox_cls)
    rebuild_boss_bp(abp)
    fix_map01_boss_heights()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    w("ALL BOSS SKELETON KING REDESIGN ASSETS BUILT OK")
except Exception:
    w("FATAL:", traceback.format_exc())

open(OUT, "w", encoding="utf-8").write("\n".join(log))
print("DONE, wrote", OUT)
