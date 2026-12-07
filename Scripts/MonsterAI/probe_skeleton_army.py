# -*- coding: utf-8 -*-
"""只读：量 SkeletonArmy 动作数据（长度、原地动作的自然移动速度、攻击命中时间）和蓝图组件。结果 Saved/SkelArmyProbe.txt"""
import os, math, traceback
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "SkelArmyProbe.txt")
log = []
def w(*a):
    log.append(" ".join(str(x) for x in a))

EAL = unreal.EditorAssetLibrary
AL = unreal.AnimationLibrary
CHAINS = {
    "foot_l": ["pelvis", "thigh_l", "calf_l", "foot_l"],
    "foot_r": ["pelvis", "thigh_r", "calf_r", "foot_r"],
    "hand_r": ["pelvis", "spine_01", "spine_02", "spine_03", "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r"],
    "hand_l": ["pelvis", "spine_01", "spine_02", "spine_03", "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l"],
}

def comp_pos(anim, chain, t):
    tr = AL.get_bone_pose_for_time(anim, "root", t, False)
    for b in chain:
        local = AL.get_bone_pose_for_time(anim, b, t, False)
        tr = unreal.MathLibrary.compose_transforms(local, tr)
    return tr.translation

def sample(anim, chain, fps=60):
    L = anim.get_play_length()
    n = max(2, int(L * fps))
    pts = [comp_pos(anim, chain, L * i / (n - 1)) for i in range(n)]
    return L, n, pts

def loco_speed(anim):
    best = None
    out = []
    for foot in ("foot_l", "foot_r"):
        L, n, pts = sample(anim, CHAINS[foot])
        dt = L / (n - 1)
        zs = [p.z for p in pts]
        zmin, zmax = min(zs), max(zs)
        vs = []
        for i in range(n - 1):
            if pts[i].z <= zmin + (zmax - zmin) * 0.25:
                dx = (pts[i + 1].x - pts[i].x) / dt
                dy = (pts[i + 1].y - pts[i].y) / dt
                vs.append((dx, dy))
        if vs:
            mx = sum(v[0] for v in vs) / len(vs); my = sum(v[1] for v in vs) / len(vs)
            out.append((foot, math.hypot(mx, my), math.degrees(math.atan2(my, mx)), len(vs)))
    return out

def attack_peaks(anim):
    res = []
    for hand in ("hand_r", "hand_l"):
        L, n, pts = sample(anim, CHAINS[hand])
        dt = L / (n - 1)
        sp = [((pts[i+1] - pts[i]).length() / dt) for i in range(n - 1)]
        i = max(range(len(sp)), key=lambda k: sp[k])
        # 前向位移最大时间（手离身体最远）
        d = [math.hypot(p.x, p.y) for p in pts]
        j = max(range(len(d)), key=lambda k: d[k])
        res.append((hand, round(i * dt, 3), round(sp[i]), round(j * dt, 3), round(d[j])))
    return res

def probe_anims(folder, loco_keys, atk_keys):
    w("\n==== ", folder)
    for p in sorted(EAL.list_assets(folder, recursive=False, include_folder=False)):
        a = unreal.load_asset(p)
        if not isinstance(a, unreal.AnimSequence):
            continue
        name = a.get_name()
        L = a.get_play_length()
        rm = a.get_editor_property("enable_root_motion")
        sk = a.get_editor_property("skeleton")
        line = f"{name}: len={L:.3f} rootmotion={rm} skel={sk.get_name() if sk else None}"
        try:
            ln = name.lower()
            if any(k in ln for k in loco_keys):
                line += " LOCO=" + str([(f, round(s), round(ang)) for f, s, ang, c in loco_speed(a)])
            if any(k in ln for k in atk_keys):
                line += " PEAK=" + str(attack_peaks(a))
        except Exception as e:
            line += " ERR " + str(e)
        w(line)

def probe_bp(path):
    w("\n==== BP", path)
    bp = unreal.load_asset(path)
    if not bp:
        w("missing"); return
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = sub.k2_gather_subobject_data_for_blueprint(bp)
    for h in handles:
        d = sub.k2_find_subobject_data_from_handle(h)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(d, bp)
        if not obj:
            continue
        info = f"{obj.get_name()} [{obj.get_class().get_name()}]"
        try:
            if isinstance(obj, unreal.SceneComponent):
                info += f" parent={obj.get_attach_parent().get_name() if obj.get_attach_parent() else None} socket={obj.get_attach_socket_name()} rel={obj.get_editor_property('relative_location')} rot={obj.get_editor_property('relative_rotation')} scale={obj.get_editor_property('relative_scale3d')}"
            if isinstance(obj, unreal.StaticMeshComponent):
                sm = obj.get_editor_property("static_mesh"); info += f" mesh={sm.get_path_name() if sm else None}"
            if isinstance(obj, unreal.SkeletalMeshComponent):
                sm = obj.get_editor_property("skeletal_mesh_asset"); info += f" skmesh={sm.get_path_name() if sm else None} animmode={obj.get_editor_property('animation_mode')} animclass={obj.get_editor_property('anim_class')}"
            if isinstance(obj, unreal.CapsuleComponent):
                info += f" cap r={obj.get_editor_property('capsule_radius')} hh={obj.get_editor_property('capsule_half_height')}"
            info += f" tags={list(obj.get_editor_property('component_tags'))}"
        except Exception as e:
            info += " err " + str(e)
        w("  ", info)
    cdo = unreal.get_default_object(bp.generated_class())
    for prop in ("monster_base_id", "attack_skill_id", "hit_montage", "death_montage", "hit_sound", "death_sound", "ai_controller_class",
                 "auto_possess_ai", "turn_rate_deg_per_sec", "death_hide_material_slots", "b_drop_weapons_on_death", "idle_patrol_radius"):
        try:
            w("   cdo.", prop, "=", cdo.get_editor_property(prop))
        except Exception as e:
            w("   cdo.", prop, "ERR", e)
    try:
        cmc = cdo.get_editor_property("character_movement")
        w("   cmc maxwalk", cmc.get_editor_property("max_walk_speed"), "accel", cmc.get_editor_property("max_acceleration"))
    except Exception as e:
        w("   cmc err", e)

def probe_sockets(path):
    m = unreal.load_asset(path)
    if not m: return
    w("\n==== sockets", path, "skeleton=", m.skeleton.get_path_name() if m.skeleton else None)
    try:
        for s in m.get_editor_property("sockets") if hasattr(m, "get_editor_property") else []:
            w("  ", s.socket_name, s.bone_name, s.relative_location, s.relative_rotation)
    except Exception as e:
        w("  socket err", e)
    try:
        sk = m.skeleton
        for s in sk.get_editor_property("sockets"):
            w("  skel:", s.socket_name, s.bone_name, s.relative_location, s.relative_rotation)
    except Exception as e:
        w("  skel socket err", e)
    try:
        bounds = m.get_bounds()
        w("  bounds", bounds.origin, bounds.box_extent)
    except Exception as e:
        w("  bounds err", e)

def probe_montage(path):
    am = unreal.load_asset(path)
    if not am: return
    w("\n==== montage", path, "len", am.get_play_length(), "rate", am.get_editor_property("rate_scale"))
    for ev in AL.get_animation_notify_events(am):
        nt = ev.get_editor_property("notify")
        tag = ""
        try:
            tag = nt.get_editor_property("EventTag")
        except Exception:
            pass
        w("   notify", ev.get_editor_property("trigger_time_offset"), ev.get_editor_property("notify_name"), nt.get_class().get_name() if nt else None, tag,
          "t=", AL.get_animation_notify_event_trigger_time(ev) if hasattr(AL, "get_animation_notify_event_trigger_time") else "")

try:
    LOCO = ("walk", "run", "moving", "back", "sneak", "charging")
    ATK = ("swing", "thrust", "blow", "attack", "hit_", "spell", "shot", "charging", "straight_down", "banging", "dodge", "block", "parry", "anger", "earthquake")
    for f in ("/Game/SkeletonArmy/Animations/Footman", "/Game/SkeletonArmy/Animations/Sorcerer", "/Game/SkeletonArmy/Animations/Warlord"):
        probe_anims(f, LOCO, ATK)
    for bp in ("/Game/SkeletonArmy/Blueprints/BP_SkeletonFootman", "/Game/SkeletonArmy/Blueprints/BP_SkeletonSorcerer",
               "/Game/SkeletonArmy/Blueprints/BP_SkeletonWarlord", "/Game/Enemies/SkeletonLight/BP_SkeletonLight", "/Game/Enemies/BP_MonsterBase"):
        try:
            probe_bp(bp)
        except Exception:
            w(traceback.format_exc())
    for m in ("/Game/SkeletonArmy/Characters/Footman/SK_SkeletonFootman", "/Game/SkeletonArmy/Characters/Sorcerer/SM_SkeletonSorcerer",
              "/Game/SkeletonArmy/Characters/Warlord/SK_SkeletonWarlord", "/Game/Enemies/SkeletonLight/Art/SK_SkeletonLight"):
        probe_sockets(m)
    probe_montage("/Game/Enemies/SkeletonLight/AM_SkeletonLight_Attack")
    probe_montage("/Game/Enemies/SkeletonLight/AM_SkeletonLight_Hit")
    # 原攻击动作命中峰值，对照 notify 时间
    a = unreal.load_asset("/Game/Enemies/SkeletonLight/Art/SkeletonLight_attack_01")
    if a:
        w("SkeletonLight_attack_01 len", a.get_play_length(), "PEAK", attack_peaks(a))
    # 第一关怪
    world = unreal.EditorLevelLibrary.get_editor_world()
    w("\nworld", world.get_name())
except Exception:
    w("FATAL", traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
print("DONE", OUT)
