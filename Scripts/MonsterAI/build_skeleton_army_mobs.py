# -*- coding: utf-8 -*-
"""
第一章小怪重做：用 SkeletonArmy 的动作做三种小怪，配 C++ 小怪战斗 AI（AMonsterAIController）。
可重复执行。用法（编辑器控制台）：
    py ".../Scripts/MonsterAI/build_skeleton_army_mobs.py"            全部（不含关卡）
    py ".../Scripts/MonsterAI/build_skeleton_army_mobs.py" level      只把 1-1 关卡里的旧骷髅换成新小怪
    py ".../Scripts/MonsterAI/build_skeleton_army_mobs.py" probe      只列动画图表可建的节点（调试）
结果写 Saved/SkelArmyBuild.txt

  A 骷髅刀兵 BP_SkelBlade   （Footman 只拿剑）：灵活、爱连招、会闪避、突刺突进
  B 骷髅盾卫 BP_SkelGuard   （Footman 剑盾）：转身慢、正面举盾格挡，连挡后盾击反击，挡多了破防
  C 骷髅寒术士 BP_SkelFrostMage（Sorcerer 法杖）：保持距离放冰矢，读条重咒，被贴身杖击或侧闪
"""
import csv, io, os, sys, traceback
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "SkelArmyBuild.txt")
log = []
def w(*a):
    s = " ".join(str(x) for x in a)
    log.append(s)
    unreal.log("[SkelArmy] " + s)

STAGE = sys.argv[1] if len(sys.argv) > 1 else "all"

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
AL = unreal.AnimationLibrary
BEL = unreal.BlueprintEditorLibrary
BGE = unreal.BlueprintGraphEditor
PIN = unreal.BlueprintGraphPinLibrary
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SDFL = unreal.SubobjectDataBlueprintFunctionLibrary

ROOT = "/Game/Enemies/SkeletonArmy"
MONT = ROOT + "/Montages"
SKL_DIR = "/Game/TableDataExtra/Skills/Enemy/SkelArmy"
FA = "/Game/SkeletonArmy/Animations/Footman/"
SA = "/Game/SkeletonArmy/Animations/Sorcerer/"
EMITTER = "/Game/CombatActors/MagicEffectEmitter/MGEFET_SkillAnimEvent.MGEFET_SkillAnimEvent_C"
AN_SKILL = "/Game/AnimNotifies/AN_SkillAnim.AN_SkillAnim_C"
MELEE_HIT = "/Game/Enemies/SkeletonLight/MGEF_SkeletonLightAttack.MGEF_SkeletonLightAttack_C"
ICE_BOLT = "/Game/CombatActors/MagicEffect/FrozenOrb/MGEF_IceBall_Fly.MGEF_IceBall_Fly_C"
SFX = "/Game/Sword_Fighting_SFX/Cues/"
SWING_SFX = "/Game/Mediveal_Fight_Sounds_HD_Remake/Cues/Light_Sword_Swing_{}_Cue"


def ensure_dir(p):
    if not EAL.does_directory_exist(p):
        EAL.make_directory(p)


def gtag(name):
    t = unreal.GameplayTag()
    t.import_text(f'(TagName="{name}")')
    return t


# ============================================================ 1. 蒙太奇
# (资产名, 动画, 播放速度, 命中时间(动画秒), 挥砍音效编号)
MONTAGES = {
    # Footman（动作播速保持自然干脆，不慢放；靠行为频率与移速控制笨重感）
    "AM_Foot_SwingR":     (FA + "Skeleton_1H_swing_right", 1.0, 0.42, 1),
    "AM_Foot_SwingL":     (FA + "Skeleton_1H_swing_left", 1.05, 0.45, 2),
    "AM_Foot_Chop":       (FA + "Skeleton_1H_swing_high_straight_down", 0.95, 0.43, 3),
    "AM_Foot_ChopHeavy":  (FA + "Skeleton_1H_swing_high_straight_down", 0.85, 0.43, 3),
    "AM_Foot_Thrust":     (FA + "Skeleton_1H_thrust", 1.0, 0.49, 4),
    "AM_Foot_ShieldBash": (FA + "Skeleton_1H_shield_blow", 1.0, 0.46, None),
    "AM_Foot_Block":      (FA + "Skeleton_1H_shield_block", 1.45, None, None),
    "AM_Foot_BangShield": (FA + "Skeleton_1H_banging_shield", 0.9, None, None),
    "AM_Foot_Anger":      (FA + "Skeleton_anger", 1.15, None, None),
    "AM_Foot_DodgeBack":  (FA + "Skeleton_1H_dodge_backwards", 1.18, None, None),
    "AM_Foot_DodgeLeft":  (FA + "Skeleton_1H_dodge_to_left", 1.18, None, None),
    "AM_Foot_DodgeRight": (FA + "Skeleton_1H_dodge_to_right", 1.18, None, None),
    "AM_Foot_HitFront":   (FA + "Skeleton_Hit_from_front", 1.0, None, None),
    "AM_Foot_HitBack":    (FA + "Skeleton_Hit_from_back", 1.0, None, None),
    "AM_Foot_Death":      (FA + "Skeleton_Dying_A", 1.0, None, None),
    # Sorcerer
    "AM_Sorc_IceShot":    (SA + "Anim_M_skeleton_magic_shot_stright", 0.88, 0.37, None),
    "AM_Sorc_BigSpell":   (SA + "Anim_M_skeleton_fire_ball_spell", 1.1, 1.55, None),
    "AM_Sorc_StaffSwing": (SA + "Anim_M_skeleton_swing_right", 1.0, 0.49, 1),
    "AM_Sorc_StaffSlam":  (SA + "Anim_M_skeleton_straight_down_hit", 0.95, 0.48, 3),
    "AM_Sorc_Anger":      (SA + "Anim_Skeleton_anger", 1.15, None, None),
    "AM_Sorc_DodgeLeft":  (SA + "Anim_M_skeleton_dodge_to_left", 1.18, None, None),
    "AM_Sorc_DodgeRight": (SA + "Anim_M_skeleton_dodge_to_right", 1.18, None, None),
    "AM_Sorc_HitFront":   (SA + "Anim_Skeleton_Hit_from_front", 1.0, None, None),
    "AM_Sorc_HitBack":    (SA + "Anim_Skeleton_Hit_from_back", 1.0, None, None),
    "AM_Sorc_Death":      (SA + "Anim_Skeleton_Dying_A", 1.0, None, None),
}
M = {}  # 名字 -> 蒙太奇资产


def build_montages():
    ensure_dir(MONT)
    an_cls = unreal.load_class(None, AN_SKILL)
    for name, (seq_path, rate, hit_t, swing) in MONTAGES.items():
        path = f"{MONT}/{name}"
        seq = unreal.load_asset(seq_path)
        if not seq:
            w("  缺动画", seq_path)
            continue
        if EAL.does_asset_exist(path):
            am = unreal.load_asset(path)
        else:
            f = unreal.AnimMontageFactory()
            f.set_editor_property("source_animation", seq)
            f.set_editor_property("target_skeleton", seq.get_editor_property("skeleton"))
            am = AT.create_asset(name, MONT, unreal.AnimMontage, f)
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
    w(f"蒙太奇 {len(M)} 个")


def mont(name):
    if name not in M:
        M[name] = unreal.load_asset(f"{MONT}/{name}")
    return M[name]


# ============================================================ 2. 技能（SKLG + 技能表）
# ID, 行名, 中文名, 蒙太奇, 伤害%, 命中特效, CD(ms)
SKILLS = [
    (200101, "SkelBlade_SwingR", "刀兵横斩", "AM_Foot_SwingR", 100, MELEE_HIT),
    (200102, "SkelBlade_SwingL", "刀兵回斩", "AM_Foot_SwingL", 90, MELEE_HIT),
    (200103, "SkelBlade_Chop", "刀兵劈砍", "AM_Foot_Chop", 140, MELEE_HIT),
    (200104, "SkelBlade_Thrust", "刀兵突刺", "AM_Foot_Thrust", 120, MELEE_HIT),
    (200111, "SkelGuard_Bash", "盾卫盾击", "AM_Foot_ShieldBash", 90, MELEE_HIT),
    (200112, "SkelGuard_Chop", "盾卫重劈", "AM_Foot_ChopHeavy", 150, MELEE_HIT),
    (200113, "SkelGuard_Thrust", "盾卫突刺", "AM_Foot_Thrust", 110, MELEE_HIT),
    (200121, "SkelFrost_IceShot", "寒术士冰矢", "AM_Sorc_IceShot", 100, ICE_BOLT),
    (200122, "SkelFrost_BigSpell", "寒术士寒冰重咒", "AM_Sorc_BigSpell", 200, ICE_BOLT),
    (200123, "SkelFrost_StaffSwing", "寒术士杖击", "AM_Sorc_StaffSwing", 90, MELEE_HIT),
    (200124, "SkelFrost_StaffSlam", "寒术士杖砸", "AM_Sorc_StaffSlam", 120, MELEE_HIT),
]


def build_skills():
    ensure_dir(SKL_DIR)
    emitter = unreal.load_class(None, EMITTER)
    for sid, row, cn, mname, pct, fx in SKILLS:
        path = f"{SKL_DIR}/BP_SKLG_{row}"
        if EAL.does_asset_exist(path):
            bp = unreal.load_asset(path)
        else:
            bp = BEL.create_blueprint_asset_with_parent(path, unreal.SkillLogicBase)
        fx_cls = unreal.load_class(None, fx)
        BEL.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("skill_montage", mont(mname))
        cdo.set_editor_property("magic_effect_emitter_class", emitter)
        # 只有“释放”通知：无论发射器用第 0 还是第 1 个，都生成命中判定
        cdo.set_editor_property("magic_effect_class_list", [fx_cls, fx_cls])
        cdo.set_editor_property("damage_percent", pct)
        cdo.set_editor_property("use_gear_elements", True)
        BEL.compile_blueprint(bp)
        EAL.save_loaded_asset(bp, False)
    # 技能表：以骷髅旧普攻 200009 为模板
    dt = unreal.load_asset("/Game/TableData/SkillBaseVo")
    dfl = unreal.DataTableFunctionLibrary
    rows = list(csv.reader(io.StringIO(dfl.export_data_table_to_csv_string(dt))))
    header, body = rows[0], [r for r in rows[1:] if r]
    col = {h: i for i, h in enumerate(header)}
    tmpl = next((r for r in body if r[col["ID"]] == "200009"), None)
    if tmpl is None:
        raise RuntimeError("技能表里没找到 200009")
    ids = {str(s[0]) for s in SKILLS}
    body = [r for r in body if r[col["ID"]] not in ids]
    for sid, row, cn, mname, pct, fx in SKILLS:
        r = list(tmpl)
        vals = {"---": row, "ID": str(sid), "MagName": cn, "skillVisualDataID": f"Enemy/SkelArmy/BP_SKLG_{row}",
                "CD": "0", "MaxCharges": "1", "EffectType": "1", "desc": cn}
        for k, v in vals.items():
            if k in col:
                r[col[k]] = v
        body.append(r)
    buf = io.StringIO()
    csv.writer(buf, lineterminator="\n").writerows([header] + body)
    ok = dfl.fill_data_table_from_csv_string(dt, buf.getvalue())
    EAL.save_loaded_asset(dt, False)
    w(f"技能 {len(SKILLS)} 个，技能表写入 ok={ok}")


# ============================================================ 3. 移动混合空间 + 动画蓝图
# (动画, 方向, 速度, 播放速度)。原地动作自然速度（脚着地测得）：走 75、横移 70、后退 60、跑 320 cm/s
def loco_samples(prefix_idle, walk, left, right, back, run):
    s = []
    for x in (-180, -90, 0, 90, 180):
        s.append((prefix_idle, x, 0, 1.0))
    s += [(walk, 0, 80, 1.05), (left, -90, 80, 1.15), (right, 90, 80, 1.1), (back, -180, 80, 1.3), (back, 180, 80, 1.3)]
    s += [(walk, 0, 170, 2.2), (left, -90, 170, 2.4), (right, 90, 170, 2.3), (back, -180, 170, 2.7), (back, 180, 170, 2.7)]
    s += [(run, 0, 420, 1.3), (run, -90, 420, 1.3), (run, 90, 420, 1.3), (back, -180, 420, 3.2), (back, 180, 420, 3.2)]
    return s

LOCO = {
    "Foot": dict(skeleton="/Game/SkeletonArmy/Characters/Footman/SkeletonFootman_Skeleton",
                 samples=loco_samples(FA + "Skeleton_1H_combat_mode", FA + "Skeleton_1H_walk", FA + "Skeleton_Moving_left",
                                      FA + "Skeleton_Moving_right", FA + "Skeleton_walking_back", FA + "Skeleton_Run")),
    "Sorc": dict(skeleton="/Game/SkeletonArmy/Characters/Sorcerer/SkeletonSorcerer_Skeleton",
                 samples=loco_samples(SA + "Anim_M_skeleton_combat_mode_A", SA + "Anim_Skeleton_walk", SA + "Anim_Skeleton_Moving_left",
                                      SA + "Anim_Skeleton_Moving_right", SA + "Anim_Skeleton_walking_back", SA + "Anim_Skeleton_Run")),
}
ABP = {}


def build_blendspace(key):
    cfg = LOCO[key]
    name = f"BS_{key}_Loco"
    path = f"{ROOT}/{name}"
    skel = unreal.load_asset(cfg["skeleton"])
    if EAL.does_asset_exist(path):
        bs = unreal.load_asset(path)
    else:
        f = unreal.BlendSpaceFactoryNew()
        f.set_editor_property("target_skeleton", skel)
        bs = AT.create_asset(name, ROOT, unreal.BlendSpace, f)
    anims, pts, rates = [], [], []
    for a, x, y, r in cfg["samples"]:
        anims.append(unreal.load_asset(a))
        pts.append(unreal.Vector2D(float(x), float(y)))
        rates.append(float(r))
    n = unreal.MonsterAnimInstance.setup_locomotion_blend_space(bs, 450.0, anims, pts, rates)
    # 脚本加完采样后插值数据没重建（运行时只会采到原地待机 = 滑行）；在混合空间编辑器里打开一次会重建，再保存
    aes = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
    aes.open_editor_for_assets([bs])
    bs.modify()
    EAL.save_loaded_asset(bs, False)
    aes.close_all_editors_for_asset(bs)
    w(f"  {name}: 采样 {n}/{len(anims)}")
    return bs


def find_type(ge, *needles, exclude=()):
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
    names = [str(PIN.get_pin_name(p)) for p in BEL.list_all_pins(node)]
    raise RuntimeError(f"{BEL.get_node_title(node)} 没有引脚 {name}，有 {names}")


def link(a, ap, b, bp_):
    if not PIN.try_create_connection(pin(a, ap, unreal.EdGraphPinDirection.EGPD_OUTPUT), pin(b, bp_, unreal.EdGraphPinDirection.EGPD_INPUT)):
        raise RuntimeError(f"连线失败 {BEL.get_node_title(a)}.{ap} -> {BEL.get_node_title(b)}.{bp_}")


def get_var_node(ge, var, x, y):
    w("  add_get_member_variable_node:", (ge.add_get_member_variable_node.__doc__ or "").split("\n")[0:6])
    tries = [
        lambda: ge.add_get_member_variable_node(unreal.Name(var), unreal.Vector2D(x, y)),
        lambda: ge.add_get_member_variable_node(var, unreal.Vector2D(x, y)),
        lambda: ge.add_get_member_variable_node(unreal.Name(var), unreal.Vector2D(x, y), unreal.MonsterAnimInstance.static_class()),
        lambda: ge.add_get_member_variable_node(unreal.Name(var)),
    ]
    err = []
    for t in tries:
        try:
            n = t()
            if n:
                return n
        except Exception as e:
            err.append(str(e))
    raise RuntimeError(f"建不了变量节点 {var}: {err}")


def build_abp(key, bs):
    name = f"ABP_{key}"
    path = f"{ROOT}/{name}"
    skel = unreal.load_asset(LOCO[key]["skeleton"])
    if EAL.does_asset_exist(path):
        abp = unreal.load_asset(path)
    else:
        f = unreal.AnimBlueprintFactory()
        f.set_editor_property("target_skeleton", skel)
        f.set_editor_property("parent_class", unreal.MonsterAnimInstance)
        abp = AT.create_asset(name, ROOT, unreal.AnimBlueprint, f)
    graph = next(g for g in BEL.list_graphs(abp) if g.get_name() == "AnimGraph")
    ge = BGE.get_graph_editor(graph)
    nodes = list(ge.list_all_nodes())
    root = next(n for n in nodes if "Root" in n.get_class().get_name())
    others = [n for n in nodes if n != root]
    if others:
        ge.remove_nodes(others)

    bs_type = find_type(ge, "混合空间播放器", bs.get_name()) or find_type(ge, "blendspace player", bs.get_name())
    slot_type = find_type(ge, "slot", "defaultslot") or find_type(ge, "slot", exclude=("group",))
    w(f"  {name} 节点类型: bs={bs_type} slot={slot_type}")
    n_bs = ge.create_node_from_name(bs_type, unreal.Vector2D(-500, 0), [])
    if bs.get_name().lower() not in str(bs_type).lower():
        # 通用节点：尝试把混合空间写到引脚上
        done = False
        for p in BEL.list_all_pins(n_bs):
            if "blendspace" in str(PIN.get_pin_name(p)).lower().replace(" ", ""):
                done = PIN.set_pin_value(p, bs.get_path_name())
        w(f"  通用混合空间节点，写引脚 {done}")
    n_slot = ge.create_node_from_name(slot_type, unreal.Vector2D(-200, 0), [])
    n_spd = get_var_node(ge, "Speed", -800, 80)
    n_dir = get_var_node(ge, "Direction", -800, -20)
    link(n_dir, "Direction", n_bs, "X")
    link(n_spd, "Speed", n_bs, "Y")
    link(n_bs, "Pose", n_slot, "Source")
    link(n_slot, "Pose", root, "Result")
    BEL.compile_blueprint(abp)
    EAL.save_loaded_asset(abp, False)
    w(f"  {name} 建好")
    ABP[key] = abp
    return abp


def build_anims():
    for key in LOCO:
        bs = build_blendspace(key)
        build_abp(key, bs)


def probe_nodes():
    abp = unreal.load_asset(f"{ROOT}/ABP_Foot")
    if not abp:
        w("还没有 ABP_Foot")
        return
    graph = next(g for g in BEL.list_graphs(abp) if g.get_name() == "AnimGraph")
    ge = BGE.get_graph_editor(graph)
    for t in ge.list_available_nodes([]):
        s = str(t)
        sl = s.lower()
        if any(k in sl for k in ("blendspace", "blend space", "slot", "speed", "direction", "bs_")):
            w("   ", s)
    for n in ge.list_all_nodes():
        w("  node", BEL.get_node_title(n), n.get_class().get_name(), [str(PIN.get_pin_name(p)) for p in BEL.list_all_pins(n)])


# ============================================================ 4. 怪物蓝图
SWORD = "/Game/SkeletonArmy/Meshes/Footman/SM_SkeletonSword"
SHIELD = "/Game/SkeletonArmy/Meshes/Footman/SM_SkeletonShield"
STAFF = "/Game/SkeletonArmy/Meshes/Sorcerer/SM_SorcererStaff"
SWORD_TF = ((-8.2065, 6.0002, -3.7992), (78.6052, 179.99995, -89.9987))   # (位置), (pitch, yaw, roll)
SHIELD_TF = ((23.6933, -1.9805, 2.7439), (60.4031, 25.2531, 112.8389))
STAFF_TF = ((-8.5856, 6.0008, -4.2520), (64.8765, -156.8243, -159.2912))


def move(skill, mn, mx, w_=1.0, cd=0.0, lunge=0.0, ls=0.15, le=0.45, track=0.25, trate=300.0,
         nxt=-1, chance=0.0, ctime=0.0, combo_only=False, counter=False, ranged=False, armor=False):
    m = unreal.MonsterAttackMove()
    for k, v in dict(skill_id=skill, min_range=mn, max_range=mx, weight=w_, cooldown=cd, lunge_distance=lunge,
                     lunge_start=ls, lunge_end=le, track_time=track, track_rate=trate, combo_next=nxt, combo_chance=chance,
                     combo_time=ctime, combo_only=combo_only, counter=counter, ranged=ranged, super_armor=armor).items():
        m.set_editor_property(k, v)
    return m


# 骷髅不做跳跃式闪避 / 后跳（2026-12-08 用户：不要拳击手式蹦跳后撤）：dodge_chance 全部 0，
# 打完一轮改为绕着目标换位（back_off_chance = 出招后换位几率），倒着走限速 backward_walk_speed
def foot_common(extra):
    d = dict(
        hit_montage=mont("AM_Foot_HitFront"), hit_montage_back=mont("AM_Foot_HitBack"), hit_montage_play_rate=1.30,
        death_montage=mont("AM_Foot_Death"), alert_montage=mont("AM_Foot_Anger"),
        dodge_back_montage=mont("AM_Foot_DodgeBack"), dodge_left_montage=mont("AM_Foot_DodgeLeft"),
        dodge_right_montage=mont("AM_Foot_DodgeRight"),
        dodge_move_start=0.10, dodge_move_end=0.52, dodge_invulnerable_time=0.22, dodge_distance=190.0,
    )
    d.update(extra)
    return d


def mob_configs():
    blade_moves = [
        move(200101, 0, 230, 3.0, lunge=80, ls=0.18, le=0.42, track=0.28, trate=250, nxt=1, chance=0.55, ctime=0.70, counter=True),
        move(200102, 0, 240, 1.0, lunge=65, ls=0.18, le=0.44, track=0.24, trate=240, nxt=2, chance=0.35, ctime=0.72, combo_only=True),
        move(200103, 0, 220, 1.5, cd=2.0, lunge=65, ls=0.20, le=0.42, track=0.28, trate=240),
        move(200104, 240, 490, 2.0, cd=4.5, lunge=260, ls=0.20, le=0.50, track=0.32, trate=270),
    ]
    guard_moves = [
        move(200111, 0, 210, 2.0, cd=1.6, lunge=80, ls=0.24, le=0.46, track=0.28, trate=240, counter=True),
        move(200112, 0, 220, 2.0, cd=2.5, lunge=55, ls=0.24, le=0.50, track=0.32, trate=190, armor=True),
        move(200113, 0, 255, 1.5, cd=3.0, lunge=105, ls=0.24, le=0.50, track=0.28, trate=240, nxt=0, chance=0.35, ctime=0.75),
    ]
    frost_moves = [
        move(200121, 350, 1300, 3.0, cd=2.3, track=0.4, trate=210, ranged=True),
        move(200122, 400, 1300, 1.0, cd=8.0, track=1.3, trate=140, ranged=True, armor=True),
        move(200123, 0, 210, 2.0, cd=1.6, lunge=55, track=0.28, trate=240, counter=True),
        move(200124, 0, 220, 1.0, cd=3.0, lunge=45, track=0.28, trate=220),
    ]
    common_ai = dict(ai_controller_class=unreal.MonsterAIController.static_class(),
                     auto_possess_ai=unreal.AutoPossessAI.PLACED_IN_WORLD_OR_SPAWNED,
                     death_hide_material_slots=[], drop_weapons_on_death=True, attack_skill_id=0)
    return {
        "BP_SkelBlade": dict(
            id=1111, mesh="/Game/SkeletonArmy/Characters/Footman/SK_SkeletonFootman", abp="Foot",
            weapons=[("WeaponR", SWORD, "WeaponRight_Socket", SWORD_TF)],
            props=foot_common(dict(common_ai,
                attack_moves=blade_moves, turn_rate_deg_per_sec=520.0, turn_acceleration=3200.0, attack_facing_tolerance=25.0,
                attack_delay_min=0.10, attack_delay_max=0.28,
                patrol_speed=100.0, combat_walk_speed=175.0, strafe_speed=110.0, backward_walk_speed=80.0, run_speed=365.0, engage_range=580.0,
                hold_range_min=280.0, hold_range_max=420.0, attack_rounds_min=1, attack_rounds_max=2, back_off_chance=0.55,
                dodge_chance=0.0, dodge_cooldown=6.5, counter_after_dodge_chance=0.40, poise_hits=3,
                taunt_montages=[], taunt_chance=0.0)),  # 吼叫动作不当挑衅用，免得看着像又在叫人
        ),
        "BP_SkelGuard": dict(
            id=1112, mesh="/Game/SkeletonArmy/Characters/Footman/SK_SkeletonFootman", abp="Foot",
            weapons=[("WeaponR", SWORD, "WeaponRight_Socket", SWORD_TF), ("Shield", SHIELD, "Shield_Socket", SHIELD_TF)],
            props=foot_common(dict(common_ai,
                attack_moves=guard_moves, turn_rate_deg_per_sec=350.0, turn_acceleration=2100.0, attack_facing_tolerance=20.0,
                attack_delay_min=0.18, attack_delay_max=0.42,
                patrol_speed=90.0, combat_walk_speed=145.0, strafe_speed=95.0, backward_walk_speed=70.0, run_speed=320.0, engage_range=540.0,
                hold_range_min=250.0, hold_range_max=360.0, attack_rounds_min=1, attack_rounds_max=1, back_off_chance=0.35,
                dodge_chance=0.0, dodge_back_montage=None, dodge_left_montage=None, dodge_right_montage=None,
                poise_hits=4, hit_montage_play_rate=1.40,
                guard_chance=0.85, guard_angle=140.0, guard_counter_hits=2, guard_break_hits=4, guard_break_cooldown=4.0,
                guard_montage=mont("AM_Foot_Block"), guard_sound=unreal.load_asset(SFX + "Sword_Hit_Shield_1_Cue"),
                taunt_montages=[mont("AM_Foot_BangShield")], taunt_chance=0.25)),
        ),
        "BP_SkelFrostMage": dict(
            id=1113, mesh="/Game/SkeletonArmy/Characters/Sorcerer/SM_SkeletonSorcerer", abp="Sorc",
            weapons=[("Staff", STAFF, "WeaponRight_Socket", STAFF_TF)],
            props=dict(common_ai,
                hit_montage=mont("AM_Sorc_HitFront"), hit_montage_back=mont("AM_Sorc_HitBack"), hit_montage_play_rate=1.30,
                death_montage=mont("AM_Sorc_Death"), alert_montage=mont("AM_Sorc_Anger"),
                dodge_left_montage=mont("AM_Sorc_DodgeLeft"), dodge_right_montage=mont("AM_Sorc_DodgeRight"),
                dodge_move_start=0.10, dodge_move_end=0.52, dodge_invulnerable_time=0.22, dodge_distance=180.0,
                attack_moves=frost_moves, ranged_fighter=True, turn_rate_deg_per_sec=420.0, turn_acceleration=2600.0,
                attack_facing_tolerance=15.0, attack_delay_min=0.12, attack_delay_max=0.36,
                patrol_speed=95.0, combat_walk_speed=155.0, strafe_speed=100.0, backward_walk_speed=75.0, run_speed=340.0, engage_range=880.0,
                hold_range_min=620.0, hold_range_max=860.0, back_off_chance=0.50,
                dodge_chance=0.0, dodge_cooldown=7.5, counter_after_dodge_chance=0.30, poise_hits=2,
                taunt_montages=[], taunt_chance=0.0),
        ),
    }


def handle_by_name(bp, comp_name):
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        d = SDS.k2_find_subobject_data_from_handle(h)
        obj = SDFL.get_associated_object(d)
        if obj and obj.get_name() in (comp_name, comp_name + "_GEN_VARIABLE"):
            return h, obj
    return None, None


def build_monster_bp(name, cfg):
    path = f"{ROOT}/{name}"
    parent = EAL.load_blueprint_class("/Game/Enemies/BP_MonsterBase")
    if EAL.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        bp = BEL.create_blueprint_asset_with_parent(path, parent)
    BEL.compile_blueprint(bp)

    # 武器：挂在网格插槽上，死亡时脱落
    mesh_h, _ = handle_by_name(bp, "CharacterMesh0")
    for comp_name, mesh_path, socket, (loc, rot) in cfg["weapons"]:
        h, comp = handle_by_name(bp, comp_name)
        if comp is None:
            params = unreal.AddNewSubobjectParams()
            params.set_editor_property("parent_handle", mesh_h)
            params.set_editor_property("new_class", unreal.StaticMeshComponent)
            params.set_editor_property("blueprint_context", bp)
            h, fail = SDS.add_new_subobject(params)
            SDS.rename_subobject(h, unreal.Text(comp_name))
            comp = SDFL.get_associated_object(SDS.k2_find_subobject_data_from_handle(h))
        comp.set_editor_property("static_mesh", unreal.load_asset(mesh_path))
        comp.set_editor_property("relative_location", unreal.Vector(*loc))
        comp.set_editor_property("relative_rotation", unreal.Rotator(pitch=rot[0], yaw=rot[1], roll=rot[2]))
        comp.set_editor_property("component_tags", [unreal.Name("DropOnDeath")])
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("generate_overlap_events", False)
        ok = unreal.MonsterCharacter.set_blueprint_component_socket(bp, unreal.Name(comp_name), unreal.Name(socket))
        w(f"  {name}.{comp_name} -> {socket} {ok}")
    BEL.compile_blueprint(bp)

    cdo = unreal.get_default_object(bp.generated_class())
    mesh = cdo.get_editor_property("mesh")
    mesh.set_editor_property("skeletal_mesh_asset", unreal.load_asset(cfg["mesh"]))
    mesh.set_editor_property("animation_mode", unreal.AnimationMode.ANIMATION_BLUEPRINT)
    abp = ABP.get(cfg["abp"]) or unreal.load_asset(f"{ROOT}/ABP_{cfg['abp']}")
    mesh.set_editor_property("anim_class", abp.generated_class())
    mesh.set_editor_property("relative_location", unreal.Vector(0, 0, -96))
    mesh.set_editor_property("relative_rotation", unreal.Rotator(pitch=0, yaw=-90, roll=0))
    cap = cdo.get_editor_property("capsule_component")
    cap.set_editor_property("capsule_radius", 36.0)
    cap.set_editor_property("capsule_half_height", 96.0)
    cdo.set_editor_property("monster_base_id", cfg["id"])
    # 继承的 Default_Normal 会遮住怪物表 dropID，留空以使用本关的小怪掉落方案。
    cdo.get_component_by_class(unreal.LootDropComponent).set_editor_property("loot_profile_id", unreal.Name("None"))
    light = unreal.get_default_object(EAL.load_blueprint_class("/Game/Enemies/SkeletonLight/BP_SkeletonLight"))
    cdo.set_editor_property("hit_sound", light.get_editor_property("hit_sound"))
    cdo.set_editor_property("death_sound", light.get_editor_property("death_sound"))
    for k, v in cfg["props"].items():
        try:
            cdo.set_editor_property(k, v)
        except Exception as e:
            w(f"  !! {name}.{k}: {e}")
    BEL.compile_blueprint(bp)
    EAL.save_loaded_asset(bp, False)
    w(f"  {name} 建好（{len(cfg['props']['attack_moves'])} 招）")


def build_bps():
    for name, cfg in mob_configs().items():
        build_monster_bp(name, cfg)


# ============================================================ 5. 关卡：1-1 的旧骷髅换成新小怪
LEVEL = "/Game/Maps/Map01/Lvl_Map01_01"
SLOT_BP = {1: "BP_SkelBlade", 2: "BP_SkelGuard", 3: "BP_SkelFrostMage"}


def replace_level_monsters():
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    ass = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    les.load_level(LEVEL)
    classes = {k: EAL.load_blueprint_class(f"{ROOT}/{v}") for k, v in SLOT_BP.items()}
    n = 0
    for a in list(ass.get_all_level_actors()):
        if a.get_class().get_name() != "BP_SkeletonLight_C":
            continue
        mid = a.get_editor_property("monster_base_id")
        slot = mid % 10
        if mid // 100 != 11 or slot not in classes:
            continue
        loc, rot = a.get_actor_location(), a.get_actor_rotation()
        label, folder = a.get_actor_label(), a.get_folder_path()
        new = ass.spawn_actor_from_class(classes[slot], unreal.Vector(loc.x, loc.y, loc.z + 10), rot)
        new.set_editor_property("monster_base_id", mid)
        new.set_actor_label(label)
        new.set_folder_path(folder)
        ass.destroy_actor(a)
        n += 1
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    w(f"1-1 换了 {n} 只小怪")


try:
    if STAGE == "probe":
        probe_nodes()
    elif STAGE == "level":
        replace_level_monsters()
    else:
        if STAGE in ("all", "montage"):
            build_montages()
        if STAGE in ("all", "skill"):
            build_skills()
        if STAGE in ("all", "anim"):
            build_anims()
        if STAGE in ("all", "bp"):
            build_bps()
    w("完成", STAGE)
except Exception:
    w("FATAL", traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
print("DONE", OUT)
