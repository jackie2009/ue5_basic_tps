# -*- coding: utf-8 -*-
"""第一章三关关底怪重新分配（可重复执行，不改地图）：
  1-1 BP_SkelGuardElite  精英盾卫（1119，蓝名，冰霜词缀，bStageGuardian 开传送门）
  1-2 BP_SkeletonMarshal 换 Skeleton_Guard 模型与长柄刀，招式和 AI 不变
  1-3 BP_BoneReaper      Reaper（1139），镰刀三招 + 崩地 / 霜弧，半血后两招连放
地图里的替换见 place_map01_bosses.py。结果写入 Saved/ReassignMap01Bosses.txt
"""
import csv
import io
import os
import traceback
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "ReassignMap01Bosses.txt")
log = []


def w(*a):
    log.append(" ".join(str(x) for x in a))


# 复用骷髅王脚本里的工具函数，只取函数定义，不执行它的主流程
_src = open(os.path.join(unreal.Paths.project_dir(), "Scripts/Boss/build_boss_skeleton_king.py"), encoding="utf-8").read()
_src = _src.split("\ntry:\n    cleanup_abandoned()")[0]
R_ANIM = "/Game/Reaper/Animations/REAPER_"
for a, b in (
    ('"BS_Warlord_Loco"', '"BS_Reaper_Loco"'),
    ('"ABP_Warlord"', '"ABP_Reaper"'),
    ("/Game/SkeletonArmy/Characters/Warlord/SkeletonWarlord_Skeleton", "/Game/Reaper/Mesh/REAPER_Skeleton"),
    ('ROOT = "/Game/Enemies/SkeletonArmy"', 'ROOT = "/Game/Enemies/Reaper"'),
    ('WA + "2H_skeleton_combat_mode"', '"%sidle"' % R_ANIM),
    ('WA + "2H_skeleton_with_weapon_walk"', '"%sfloatForward"' % R_ANIM),
    ('WA + "Skeleton_Moving_left"', '"%sfloatLeft"' % R_ANIM),
    ('WA + "Skeleton_Moving_right"', '"%sfloatRight"' % R_ANIM),
    ('WA + "Skeleton_walking_back"', '"%sfloatBackwards"' % R_ANIM),
    ('WA + "2H_skeleton_charging"', '"%sfloatForward"' % R_ANIM),
    # 英文界面下节点名不带空格
    ('find_type("blendspace player", bs_name)',
     'find_type("blendspaceplayer", bs_name) or find_type("player", bs_name) or find_type(bs_name, exclude=("evaluat",))'),
):
    if a not in _src:
        raise RuntimeError("骷髅王脚本已变化，找不到 " + a)
    _src = _src.replace(a, b)
K = {"__name__": "king_lib"}
exec(compile(_src, "king_lib", "exec"), K)
K["w"] = w
EAL, AT, AL, BEL, BGE, PIN, SDS, SDFL = (K[n] for n in ("EAL", "AT", "AL", "BEL", "BGE", "PIN", "SDS", "SDFL"))
gtag, make_move, handle_by_name = K["gtag"], K["make_move"], K["handle_by_name"]

RDIR = "/Game/Enemies/Reaper"
SKL = "/Game/TableDataExtra/Skills/Enemy/Reaper"
GK = "/Game/TableDataExtra/Skills/Enemy/GraveKing"
ARMY = "/Game/Enemies/SkeletonArmy"
MARSHAL = ARMY + "/BP_SkeletonMarshal"
REAPER_BP = RDIR + "/BP_BoneReaper"
ELITE_BP = ARMY + "/BP_SkelGuardElite"
GUARD_MESH = "/Game/Skeleton_Guard/Mesh_UE4/Full/SKM_Skeleton_Guard"


def save(o):
    if not EAL.save_loaded_asset(o, False):
        raise RuntimeError("保存失败 " + o.get_path_name())


def finish_bp(bp):
    BEL.compile_blueprint(bp)
    errs = [str(BEL.get_node_title(n)) for gr in BEL.list_graphs(bp) for n in BGE.get_graph_editor(gr).list_nodes_with_errors()]
    if errs:
        raise RuntimeError("%s 编译错误 %s" % (bp.get_name(), errs))
    save(bp)


def cdo_of(bp):
    return unreal.get_default_object(bp.generated_class())


def set_props(o, **kv):
    for k, v in kv.items():
        o.set_editor_property(k, v)


def add_component(bp, name, cls, sock, **props):
    """在角色网格的骨骼 / 插槽上挂一个组件，已有则只更新属性"""
    parent, _ = handle_by_name(bp, "CharacterMesh0")
    _, comp = handle_by_name(bp, name)
    if comp is None:
        p = unreal.AddNewSubobjectParams()
        set_props(p, parent_handle=parent, new_class=cls, blueprint_context=bp)
        h, _err = SDS.add_new_subobject(p)
        SDS.rename_subobject(h, unreal.Text(name))
        comp = SDFL.get_associated_object(SDS.k2_find_subobject_data_from_handle(h))
    set_props(comp, **props)
    w(name, "挂点", unreal.MonsterCharacter.set_blueprint_component_socket(bp, name, sock))


# ---------------------------------------------------------------- 蒙太奇
def montage(name, anim, segs, charge=None, execute=None, swing=None, vfx=None, lock=False):
    """segs: [(动作起点, 动作终点, 播放时长)]，时点均为实际秒数"""
    path = SKL + "/" + name
    seq = unreal.load_asset(R_ANIM + anim)
    if EAL.does_asset_exist(path):
        am = unreal.load_asset(path)
    else:
        f = unreal.AnimMontageFactory()
        f.set_editor_property("source_animation", seq)
        f.set_editor_property("target_skeleton", seq.get_editor_property("skeleton"))
        am = AT.create_asset(name, SKL, unreal.AnimMontage, f)
    am.modify()
    AL.remove_all_animation_notify_tracks(am)
    items, pos = [], 0.0
    for a, b, dur in segs:
        s = unreal.AnimSegment()
        s.import_text("(AnimReference=/Script/Engine.AnimSequence'%s',StartPos=%.6f,AnimStartTime=%.6f,AnimEndTime=%.6f,AnimPlayRate=%.6f,LoopingCount=1)"
                      % (seq.get_path_name(), pos, a, b, (b - a) / dur))
        items.append(s)
        pos += dur
    t0 = list(am.get_editor_property("slot_anim_tracks"))[0]
    tr = t0.get_editor_property("anim_track")
    tr.set_editor_property("anim_segments", items)
    t0.set_editor_property("anim_track", tr)
    am.set_editor_property("slot_anim_tracks", [t0])
    save(am)
    AL.add_animation_notify_track(am, "SkillEvents", unreal.LinearColor(1.0, 0.4, 0.2, 1.0))
    an = unreal.load_class(None, K["AN_SKILL"])
    if lock:
        for tag in ("State.Busy.LockSkill", "State.Busy.LockMove"):
            st = AL.add_animation_notify_state_event(am, "SkillEvents", 0.012, pos - 0.5, unreal.ANS_CombatActionLock)  # 须早于连放接续点，否则 LockSkill 会挡住下一招
            st.set_editor_property("lock_tag", gtag(tag))
    for t, tag in ((charge, "SkillAnimEvent.SpawnChargeEffect"), (execute, "SkillAnimEvent.SpawnExecuteEffect")):
        if t is not None:
            AL.add_animation_notify_event(am, "SkillEvents", t, an).set_editor_property("event_tag", gtag(tag))
    if swing:
        ps = AL.add_animation_notify_event(am, "SkillEvents", max(0.0, execute - 0.12), unreal.AnimNotify_PlaySound)
        ps.set_editor_property("sound", unreal.load_asset(K["SWING_SFX"].format(swing)))
    if vfx:
        nv = AL.add_animation_notify_state_event(am, "SkillEvents", 0.05, execute - 0.05, unreal.AnimNotifyState_TimedNiagaraEffect)
        nv.set_editor_property("template", unreal.load_asset(vfx))
        nv.set_editor_property("socket_name", unreal.Name("REAPER_SCYTHE"))
    save(am)
    w("蒙太奇", name, "长 %.2f" % am.get_play_length(), "预期 %.2f" % pos)
    return am


SCYTHE = [  # id, 行名, 中文名, 动作, 出伤, 倍率, 挥砍音
    (200181, "ReaperSweep", "君王·横镰", "scytheAttack1", 0.50, 105, 1),
    (200182, "ReaperBackhand", "君王·回镰", "scytheAttack2", 0.52, 100, 2),
    (200183, "ReaperCleave", "君王·断首", "scytheAttack3", 0.58, 140, 3),
]


def build_reaper_skills():
    for d in (RDIR, SKL):
        K["ensure_dir"](d)
    hit = SKL + "/MGEF_ReaperScytheHit"
    if not EAL.does_asset_exist(hit):
        EAL.duplicate_asset(ARMY + "/MGEF_BossMeleeHit", hit)
    hb = unreal.load_asset(hit)
    for h in SDS.k2_gather_subobject_data_for_blueprint(hb):
        o = SDFL.get_associated_object(SDS.k2_find_subobject_data_from_handle(h))
        if o and "MainCollider" in o.get_name():
            o.set_editor_property("relative_location", unreal.Vector(215.0, 0.0, -20.0))
            o.set_editor_property("relative_scale3d", unreal.Vector(2.5, 2.3, 2.2))
            w("镰刀命中盒", o.get_class().get_name(), o.get_editor_property("box_extent") if hasattr(o, "box_extent") else "")
    finish_bp(hb)
    emitter, fx = unreal.load_class(None, K["EMITTER"]), hb.generated_class()
    for sid, row, cn, anim, t, pct, snd in SCYTHE:
        n = unreal.load_asset(R_ANIM + anim).get_play_length()
        # 起手放慢到 t 秒落刃，收招保持原速，去掉末尾静止段
        src_hit = {"scytheAttack1": 0.45, "scytheAttack2": 0.50, "scytheAttack3": 0.53}[anim]
        end = min(n, 1.42)
        am = montage("AM_" + row, anim, [(0.0, src_hit, t), (src_hit, end, end - src_hit)], execute=t, swing=snd)
        p = SKL + "/BP_SKLG_" + row
        bp = unreal.load_asset(p) if EAL.does_asset_exist(p) else BEL.create_blueprint_asset_with_parent(p, unreal.SkillLogicBase)
        BEL.compile_blueprint(bp)
        set_props(cdo_of(bp), skill_montage=am, magic_effect_emitter_class=emitter, magic_effect_class_list=[fx, fx],
                  damage_percent=pct, use_gear_elements=True, unblockable=False)
        finish_bp(bp)
    # 崩地 / 霜弧：判定与预警不变，只换成镰刀动作，时点与原蒙太奇一致
    quake = montage("AM_Reaper_Quake", "castSpellA", [(0.0, 0.27, 0.40), (0.27, 0.53, 0.3333), (0.53, 2.0, 1.47)],
                    charge=0.025, execute=0.7333, vfx="/Game/VFX/WeaponFire/NS_WeaponFire", lock=True)
    reap = montage("AM_Reaper_Reap", "scytheAttack1", [(0.0, 0.30, 0.375), (0.30, 0.345, 1.105), (0.345, 1.40, 1.055)],
                   charge=0.018, execute=1.60, vfx="/Game/VFX/WeaponFire/NS_WeaponFrost", lock=True)
    for n, am in (("Quake", quake), ("Reap", reap)):
        bp = unreal.load_asset(GK + "/BP_SKLG_GraveKing_" + n)
        cdo_of(bp).set_editor_property("skill_montage", am)
        finish_bp(bp)


# ---------------------------------------------------------------- 数据表
def edit_table(path, fn):
    dt = unreal.load_asset(path)
    lib = unreal.DataTableFunctionLibrary
    rows = [r for r in csv.reader(io.StringIO(lib.export_data_table_to_csv_string(dt))) if r]
    head, body = rows[0], rows[1:]
    before = {r[0]: list(r) for r in body}
    body = fn({h: i for i, h in enumerate(head)}, body)
    buf = io.StringIO()
    csv.writer(buf, lineterminator="\n").writerows([head] + body)
    if not lib.fill_data_table_from_csv_string(dt, buf.getvalue()):
        raise RuntimeError("写表失败 " + path)
    after = {r[0]: r for r in csv.reader(io.StringIO(lib.export_data_table_to_csv_string(dt))) if r and r[0] != head[0]}
    w("数据表", path, "行数", len(before), "->", len(after), "变动行", [k for k in after if before.get(k) != after[k]],
      "丢失行", [k for k in before if k not in after])
    save(dt)


def tables():
    def skills(col, body):
        ids = {str(s[0]) for s in SCYTHE}
        clash = [r[0] for r in body if r[col["ID"]] in ids and r[0] not in {s[1] for s in SCYTHE}]
        if clash:
            raise RuntimeError("技能 ID 已被占用 %s" % clash)
        tmpl = next(r for r in body if r[col["ID"]] == "200131")
        body = [r for r in body if r[col["ID"]] not in ids]
        for sid, row, cn, *_ in SCYTHE:
            r = list(tmpl)
            for k, v in {"---": row, "ID": str(sid), "MagName": cn, "desc": cn, "skillVisualDataID": "Enemy/Reaper/BP_SKLG_" + row}.items():
                r[col[k]] = v
            body.append(r)
        # 只复用法师火墙的技能表字段，施法蒙太奇与冷却由守墓卫独立配置。
        for r in body:
            if (r[col["ID"]] == str(WALL_ID)) != (r[0] == WALL_NAME):
                raise RuntimeError("守墓卫火墙行名或技能 ID 冲突 " + r[0])
        wall = list(next(r for r in body if r[col["ID"]] == "200126"))
        wall[0] = WALL_NAME
        wall[col["ID"]] = str(WALL_ID)
        wall[col["MagName"]] = "守墓卫·敲盾火墙"
        wall[col["skillVisualDataID"]] = "Enemy/SkelArmy/BP_SKLG_" + WALL_NAME
        body = [r for r in body if r[0] != WALL_NAME]
        body.append(wall)
        return body

    def monsters(col, body):
        for r in body:
            if r[col["ID"]] == "1119":
                # 经验、金币、掉落组不动，保证升级与装备节奏不变。第 16 位是冰伤
                r[col["Name"]] = "霜寒守墓卫"
                r[col["nameColor"]] = "#0070DDFF"
                r[col["ignoreBuffs"]] = ""
                r[col["Attributes"]] = "(280,0,17,23,20,0,5,0,0,0,0,0,0,0,0,6)"
            elif r[col["ID"]] == "1139":
                r[col["Name"]] = "白骨君王"
        return body

    edit_table("/Game/TableData/SkillBaseVo", skills)
    edit_table("/Game/TableData/MonsterBaseVo", monsters)


# ---------------------------------------------------------------- 1-3 Reaper
def build_reaper_bp():
    if not EAL.does_asset_exist(REAPER_BP):
        EAL.duplicate_asset(MARSHAL, REAPER_BP)
    abp = K["build_warlord_loco"]()
    bp = unreal.load_asset(REAPER_BP)
    h, _ = handle_by_name(bp, "WeaponR")
    if h:  # 镰刀在模型里，不需要单独武器
        root = SDS.k2_gather_subobject_data_for_blueprint(bp)[0]
        SDS.delete_subobject(root, h, bp)

    # 场地很暗，黑袍靠提灯照亮
    add_component(bp, "LanternLight", unreal.PointLightComponent, "REAPER_LANTERN",
                  intensity=6000.0, attenuation_radius=700.0, light_color=unreal.Color(r=255, g=170, b=90, a=255), cast_shadows=False)

    # 半血后改用 FuryMoves
    ge = BGE.get_graph_editor(BEL.find_graph(bp, "SelectBreach"))
    if "FuryMoves" not in [str(n) for n in BEL.list_member_variable_names(bp)]:
        nodes = {n.get_name(): n for n in ge.list_all_nodes()}
        old_get = next(n for n in nodes.values() if "BreachMoves" in str(BEL.get_node_title(n)))
        BEL.add_member_variable(bp, "FuryMoves", PIN.get_pin_type(BEL.find_output_pin(old_get, "BreachMoves")))
        BEL.compile_blueprint(bp)
        ge = BGE.get_graph_editor(BEL.find_graph(bp, "SelectBreach"))
        nodes = {n.get_name(): n for n in ge.list_all_nodes()}
        gate, half = nodes["K2Node_IfThenElse_1"], nodes["K2Node_CallFunction_5"]
        set_old, special = nodes["K2Node_VariableSet_0"], nodes["K2Node_VariableSet_1"]
        br, set_new, get_new = ge.add_branch_node(), ge.add_set_member_variable_node("AttackMoves"), ge.add_get_member_variable_node("FuryMoves")
        for n, x, y in ((br, 900, 300), (set_new, 1150, 420), (get_new, 900, 520)):
            BEL.set_node_pos(n, unreal.IntPoint(x, y))
        out = lambda n, p: BEL.find_output_pin(n, p)
        inp = lambda n, p: BEL.find_input_pin(n, p)
        PIN.break_pin_links(out(gate, "then"))
        for a, b in ((out(gate, "then"), inp(br, "execute")), (out(half, "ReturnValue"), inp(br, "Condition")),
                     (out(br, "then"), inp(set_new, "execute")), (out(br, "else"), inp(set_old, "execute")),
                     (out(get_new, "FuryMoves"), inp(set_new, "AttackMoves")), (out(set_new, "then"), inp(special, "execute"))):
            if not PIN.try_create_connection(a, b):
                raise RuntimeError("SelectBreach 连线失败")
    BEL.compile_blueprint(bp)

    blade = [
        make_move(200181, 0, 370, 3.0, lunge=110, ls=0.15, le=0.50, track=0.30, trate=230, nxt=1, chance=0.60, ctime=0.95, counter=True),
        make_move(200182, 0, 380, 1.0, lunge=90, ls=0.15, le=0.50, track=0.28, trate=220, nxt=2, chance=0.35, ctime=0.98, combo_only=True),
        make_move(200183, 0, 400, 1.8, cd=2.5, lunge=120, ls=0.15, le=0.55, track=0.34, trate=200),
        make_move(200183, 380, 640, 2.0, cd=5.0, lunge=330, ls=0.15, le=0.56, track=0.36, trate=230),
    ]
    reap = dict(lunge=200, ls=0.025, le=0.245, track=0.04, trate=180)
    breach = [make_move(200015, 0, 420, 3.0, **reap), make_move(200014, 0, 900, 2.0, track=0.0, trate=160)]
    # 第二阶段：霜弧逼退后接崩地，或崩地后贴近接霜弧
    fury = [
        make_move(200015, 0, 420, 3.0, nxt=2, chance=1.0, ctime=2.15, **reap),
        make_move(200014, 0, 900, 2.0, track=0.0, trate=160, nxt=3, chance=1.0, ctime=1.82),
        make_move(200014, 0, 1200, 1.0, track=0.0, trate=160, combo_only=True),
        make_move(200015, 0, 700, 1.0, combo_only=True, **reap),
    ]
    c = cdo_of(bp)
    m = c.get_editor_property("mesh")
    set_props(m, skeletal_mesh_asset=unreal.load_asset("/Game/Reaper/Mesh/REAPER"), animation_mode=unreal.AnimationMode.ANIMATION_BLUEPRINT,
              anim_class=abp.generated_class(), relative_location=unreal.Vector(0, 0, -150), relative_rotation=unreal.Rotator(roll=0, pitch=0, yaw=-90))
    set_props(c.get_editor_property("capsule_component"), capsule_radius=55.0, capsule_half_height=150.0)
    death = montage("AM_Reaper_Death", "death", [(0.0, 3.5, 3.5)])
    set_props(c, monster_base_id=1139, attack_moves=blade, BladeMoves=blade, BreachMoves=breach, FuryMoves=fury,
              death_montage=death, alert_montage=None, taunt_montages=[], hit_montage=None, hit_montage_back=None,
              drop_weapons_on_death=False, enable_ragdoll_on_death=False, uninterruptible_attack=True,
              turn_rate_deg_per_sec=360.0, combat_walk_speed=230.0, strafe_speed=170.0, run_speed=430.0,
              hold_range_min=400.0, hold_range_max=580.0, engage_range=620.0, aggro_radius=1500.0)
    finish_bp(bp)
    w("BP_BoneReaper 完成")


# ---------------------------------------------------------------- 1-2 战将换模
def reskin_marshal():
    mesh = unreal.load_asset(GUARD_MESH)
    sk, wl = mesh.get_editor_property("skeleton"), unreal.load_asset("/Game/SkeletonArmy/Characters/Warlord/SK_SkeletonWarlord").get_editor_property("skeleton")
    if wl.get_path_name() not in [str(s.get_path_name()) if s else "" for s in sk.get_editor_property("compatible_skeletons")]:
        sk.modify()
        sk.add_compatible_skeleton(wl)
        save(sk)
    bp = unreal.load_asset(MARSHAL)
    _, comp = handle_by_name(bp, "WeaponR")
    set_props(comp, static_mesh=unreal.load_asset("/Game/Skeleton_Guard/Mesh_UE4/Weapon/SM_Skeleton_Guard_Weapon"),
              relative_location=unreal.Vector(0, 0, 0), relative_rotation=unreal.Rotator(roll=0, pitch=0, yaw=0))
    w("长柄刀挂 hand_r", unreal.MonsterCharacter.set_blueprint_component_socket(bp, "WeaponR", "hand_r"))
    BEL.compile_blueprint(bp)
    # Guard 比督军矮约一成，放大网格让身高和原来一致，胶囊不变
    set_props(cdo_of(bp).get_editor_property("mesh"), skeletal_mesh_asset=mesh, relative_scale3d=unreal.Vector(1.12, 1.12, 1.12))
    # 长柄刀组件自带 DropOnDeath 标签会脱手，清掉小兵父类留下的剑和盾
    cdo_of(bp).set_editor_property("death_drop_weapons", [])
    finish_bp(bp)
    w("BP_SkeletonMarshal 换模完成，WeaponR 标签", comp.get_editor_property("component_tags"))


# ---------------------------------------------------------------- 1-1 精英盾卫
ELITE_SKILLS = "/Game/TableDataExtra/Skills/Enemy/SkelArmy"
WALL_ID = 200114
WALL_NAME = "SkelGuard_FireWall"


def build_elite_firewall():
    # 法师的施法动作与盾卫骨架不同。敲盾最低点在原动画约 0.29 秒，敲击声和落火同帧。
    path = ELITE_SKILLS + "/AM_" + WALL_NAME
    am = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(ARMY + "/Montages/AM_Foot_BangShield", path)
    am.modify()
    am.set_editor_property("rate_scale", 0.75)
    AL.remove_all_animation_notify_tracks(am)
    AL.add_animation_notify_track(am, "SkillEvents", unreal.LinearColor(1.0, 0.4, 0.2, 1.0))
    strike_time = 0.29
    notify = AL.add_animation_notify_event(am, "SkillEvents", strike_time, unreal.load_class(None, K["AN_SKILL"]))
    notify.set_editor_property("event_tag", gtag("SkillAnimEvent.SpawnExecuteEffect"))
    sound = AL.add_animation_notify_event(am, "SkillEvents", strike_time, unreal.AnimNotify_PlaySound)
    sound.set_editor_property("sound", cdo_of(unreal.load_asset(ELITE_BP)).get_editor_property("guard_sound"))
    save(am)

    path = ELITE_SKILLS + "/BP_SKLG_" + WALL_NAME
    source = ELITE_SKILLS + "/BP_SKLG_SkelFire_FireWall"
    bp = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(source, path)
    set_props(cdo_of(bp), skill_montage=am, base_harm=5)
    finish_bp(bp)


def configure_elite(c):
    # 火墙参与近战抽招，贴身反击时和盾击二选一。敲盾不再用作无伤害的挑衅。
    moves = [
        make_move(200111, 0, 210, 2, 1.35, 80, 0.24, 0.46, 0.28, 240, counter=True),
        make_move(200112, 0, 220, 2, 2.1, 55, 0.24, 0.50, 0.32, 190),
        make_move(200113, 0, 255, 1.5, 2.6, 105, 0.24, 0.50, 0.28, 240, nxt=0, chance=0.45, ctime=0.75, armor=False),
        make_move(WALL_ID, 0, 220, 5, 6.5, track=0.0, counter=True),
    ]
    set_props(c, monster_base_id=1119, stage_guardian=True, attack_moves=moves, guard_chance=0.6,
              guard_counter_hits=1, poise_hits=1, attack_rounds_min=3, attack_rounds_max=4,
              attack_delay_min=0.05, attack_delay_max=0.16, back_off_chance=0.1, taunt_chance=0.0,
              run_speed=365.0, combat_walk_speed=195.0, aggro_radius=1300.0)


def build_elite():
    if not EAL.does_asset_exist(ELITE_BP):
        EAL.duplicate_asset(ARMY + "/BP_SkelGuard", ELITE_BP)
    bp = unreal.load_asset(ELITE_BP)
    add_component(bp, "FrostWeapon", unreal.NiagaraComponent, "WeaponRight_Socket", asset=unreal.load_asset("/Game/VFX/WeaponFire/NS_WeaponFrost"))
    add_component(bp, "EliteGlow", unreal.PointLightComponent, "spine_03",
                  intensity=1800.0, attenuation_radius=260.0, light_color=unreal.Color(r=70, g=150, b=255, a=255), cast_shadows=False)
    BEL.compile_blueprint(bp)
    c = cdo_of(bp)
    build_elite_firewall()
    configure_elite(c)
    finish_bp(bp)
    w("BP_SkelGuardElite 完成")


try:
    build_reaper_skills()
    build_reaper_bp()   # 先从战将复制 AI，再给战将换模
    reskin_marshal()
    build_elite()
    tables()
    w("ALL OK")
except Exception:
    w("FATAL", traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
