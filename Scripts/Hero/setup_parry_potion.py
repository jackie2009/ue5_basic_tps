# -*- coding: utf-8 -*-
"""英雄持续举盾（按住 Ctrl）+ 药水（C 键）+ 重击右键 / 槽位4 R：输入动作、键位、蒙太奇、英雄蓝图默认值、技能槽键位文案。可重复执行。
结果 Saved/ParryPotionSetup.txt"""
import os, traceback
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "ParryPotionSetup.txt")
log = []
def w(*a):
    log.append(" ".join(str(x) for x in a))

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
AL = unreal.AnimationLibrary
ACT_DIR = "/Game/Input/Actions"
MONT_DIR = "/Game/Combat/Hero"
SSH = "/Game/EssentialSwordShieldAnimationPack/Animation/Sequence/SSH/"


def key(name):
    k = unreal.Key()
    k.set_editor_property("key_name", unreal.Name(name))
    return k


def input_action(name):
    path = f"{ACT_DIR}/{name}"
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    fac = None
    for fname in ("InputAction_Factory", "InputActionFactory"):
        if hasattr(unreal, fname):
            fac = getattr(unreal, fname)()
            break
    ia = AT.create_asset(name, ACT_DIR, unreal.InputAction, fac)
    EAL.save_loaded_asset(ia, False)
    w("新建", path)
    return ia


def _set_blend(am, bi_sec, bo_sec):
    bi = am.get_editor_property("blend_in")
    bi.set_editor_property("blend_time", float(bi_sec))
    am.set_editor_property("blend_in", bi)
    bo = am.get_editor_property("blend_out")
    bo.set_editor_property("blend_time", float(bo_sec))
    am.set_editor_property("blend_out", bo)
    am.set_editor_property("blend_out_trigger_time", -1.0)


def montage(name, seq_path, rate, lock_move=False, blend_in=None, blend_out=None, lock_move_duration=None):
    path = f"{MONT_DIR}/{name}"
    seq = unreal.load_asset(seq_path)
    if EAL.does_asset_exist(path):
        am = unreal.load_asset(path)
    else:
        if not EAL.does_directory_exist(MONT_DIR):
            EAL.make_directory(MONT_DIR)
        f = unreal.AnimMontageFactory()
        f.set_editor_property("source_animation", seq)
        f.set_editor_property("target_skeleton", seq.get_editor_property("skeleton"))
        am = AT.create_asset(name, MONT_DIR, unreal.AnimMontage, f)
    am.modify()
    am.set_editor_property("rate_scale", float(rate))
    if blend_in is not None and blend_out is not None:
        _set_blend(am, blend_in, blend_out)
    AL.remove_all_animation_notify_tracks(am)
    if lock_move:
        AL.add_animation_notify_track(am, "Locks", unreal.LinearColor(0.2, 0.7, 1.0, 1.0))
        dur = float(lock_move_duration) if lock_move_duration is not None else am.get_play_length() * 0.9
        st = AL.add_animation_notify_state_event(am, "Locks", 0.0, dur, unreal.ANS_CombatActionLock)
        st.set_editor_property("lock_tag", _tag("State.Busy.LockMove"))
    EAL.save_loaded_asset(am, False)
    w(f"蒙太奇 {name}: 动画长 {am.get_play_length():.3f}s 播放速度 {rate}")
    return am


def _make_seg(seq, start_pos, anim_start, anim_end, play_rate, loop_count=1):
    s = unreal.AnimSegment()
    ref = seq.get_path_name()
    s.import_text(
        f"(AnimReference=/Script/Engine.AnimSequence'{ref}',"
        f"StartPos={start_pos:.6f},AnimStartTime={anim_start:.6f},"
        f"AnimEndTime={anim_end:.6f},AnimPlayRate={play_rate:.6f},LoopingCount={int(loop_count)})"
    )
    return s


def _set_slot_and_segs(am, slot_name, segs):
    tracks = list(am.get_editor_property("slot_anim_tracks"))
    t0 = tracks[0]
    t0.set_editor_property("slot_name", unreal.Name(slot_name))
    anim_track = t0.get_editor_property("anim_track")
    anim_track.set_editor_property("anim_segments", segs)
    t0.set_editor_property("anim_track", anim_track)
    am.set_editor_property("slot_anim_tracks", [t0])


def build_guard_montage():
    seq_begin = unreal.load_asset(SSH + "Guard/SSH_Guard_Begin_Seq")
    seq_idle = unreal.load_asset(SSH + "Guard/SSH_Guard_Idle_Seq")
    am = montage("AM_Hero_Parry", SSH + "Guard/SSH_Guard_Begin_Seq", 1.0, lock_move=False, blend_in=0.06, blend_out=0.14)
    am.modify()
    d1 = seq_begin.get_play_length() / 2.4
    new_segs = [
        _make_seg(seq_begin, 0.0, 0.0, seq_begin.get_play_length(), 2.4, 1),
        _make_seg(seq_idle, d1, 0.0, seq_idle.get_play_length(), 1.0, 200),
    ]
    _set_slot_and_segs(am, "UpperBody", new_segs)
    _set_blend(am, 0.06, 0.14)
    AL.remove_all_animation_notify_tracks(am)
    AL.add_animation_notify_track(am, "Motion", unreal.LinearColor(0.2, 0.7, 1.0, 1.0))
    AL.add_animation_notify_state_event(am, "Motion", 0.0, d1 + seq_idle.get_play_length() * 200.0, unreal.AnimNotifyState_DisableRootMotion)
    EAL.save_loaded_asset(am, False)
    # 重新加载一次触发 PostLoad 重算 SequenceLength 并保存
    am = unreal.load_asset(f"{MONT_DIR}/AM_Hero_Parry")
    EAL.save_loaded_asset(am, False)
    w(f"持续举盾蒙太奇 AM_Hero_Parry: UpperBody, 循环起始 {d1:.3f}s")
    return am, round(d1, 3)


def build_guard_impact_montage():
    seq_hit = unreal.load_asset(SSH + "Guard/SSH_Guard_Hit_01_Seq")
    am = montage("AM_Hero_ParryImpact", SSH + "Guard/SSH_Guard_Hit_01_Seq", 1.0, lock_move=False, blend_in=0.02, blend_out=0.08)
    am.modify()
    trim_end = min(0.50, seq_hit.get_play_length())
    dur = trim_end / 1.8
    _set_slot_and_segs(am, "UpperBody", [_make_seg(seq_hit, 0.0, 0.0, trim_end, 1.8, 1)])
    _set_blend(am, 0.02, 0.08)
    AL.remove_all_animation_notify_tracks(am)
    AL.add_animation_notify_track(am, "Motion", unreal.LinearColor(0.2, 0.7, 1.0, 1.0))
    AL.add_animation_notify_state_event(am, "Motion", 0.0, dur, unreal.AnimNotifyState_DisableRootMotion)
    EAL.save_loaded_asset(am, False)
    am = unreal.load_asset(f"{MONT_DIR}/AM_Hero_ParryImpact")
    EAL.save_loaded_asset(am, False)
    w(f"震盾蒙太奇 AM_Hero_ParryImpact: UpperBody, 时长 {dur:.3f}s")
    return am


def build_guard_break_montage():
    seq_brk = unreal.load_asset(SSH + "Guard/SSH_Guard_Break_Seq")
    am = montage("AM_Hero_GuardBreak", SSH + "Guard/SSH_Guard_Break_Seq", 1.0, lock_move=False, blend_in=0.05, blend_out=0.15)
    am.modify()
    trim_end = min(1.0, seq_brk.get_play_length())
    dur = trim_end / 1.5
    _set_slot_and_segs(am, "DefaultSlot", [_make_seg(seq_brk, 0.0, 0.0, trim_end, 1.5, 1)])
    _set_blend(am, 0.05, 0.15)
    AL.remove_all_animation_notify_tracks(am)
    AL.add_animation_notify_track(am, "Locks", unreal.LinearColor(1.0, 0.4, 0.2, 1.0))
    AL.add_animation_notify_track(am, "Motion", unreal.LinearColor(0.2, 0.7, 1.0, 1.0))
    st_m = AL.add_animation_notify_state_event(am, "Locks", 0.0, min(0.55, dur), unreal.ANS_CombatActionLock)
    st_m.set_editor_property("lock_tag", _tag("State.Busy.LockMove"))
    st_s = AL.add_animation_notify_state_event(am, "Locks", 0.0, min(0.55, dur), unreal.ANS_CombatActionLock)
    st_s.set_editor_property("lock_tag", _tag("State.Busy.LockSkill"))
    AL.add_animation_notify_state_event(am, "Motion", 0.0, dur, unreal.AnimNotifyState_DisableRootMotion)
    EAL.save_loaded_asset(am, False)
    am = unreal.load_asset(f"{MONT_DIR}/AM_Hero_GuardBreak")
    EAL.save_loaded_asset(am, False)
    w(f"破盾硬直蒙太奇 AM_Hero_GuardBreak: DefaultSlot, 时长 {dur:.3f}s")
    return am


def _tag(n):
    t = unreal.GameplayTag()
    t.import_text(f'(TagName="{n}")')
    return t


try:
    # 1. 输入动作 + 键位
    ia_parry = input_action("IA_Parry")
    ia_potion = input_action("IA_Potion")
    imc = unreal.load_asset("/Game/Input/IMC_Default")
    acts = {m.action.get_name(): m.action for m in imc.get_editor_property("default_key_mappings").get_editor_property("mappings") if m.action}
    sk1 = acts.get("IA_Skill1") or unreal.load_asset(ACT_DIR + "/IA_Skill1")
    sk4 = acts.get("IA_Skill4") or unreal.load_asset(ACT_DIR + "/IA_Skill4")
    eq = acts.get("IA_Equip") or unreal.load_asset(ACT_DIR + "/IA_Equip")
    imc.unmap_key(sk1, key("RightMouseButton"))
    imc.unmap_key(sk1, key("R"))
    imc.unmap_key(sk4, key("R"))
    imc.unmap_key(sk4, key("T"))
    imc.unmap_key(eq, key("One"))
    imc.unmap_all_keys_from_action(ia_parry)
    imc.unmap_all_keys_from_action(ia_potion)
    imc.map_key(sk1, key("RightMouseButton"))
    imc.map_key(sk4, key("R"))
    imc.map_key(ia_parry, key("LeftControl"))
    imc.map_key(ia_potion, key("C"))
    EAL.save_loaded_asset(imc, False)
    for m in imc.get_editor_property("default_key_mappings").get_editor_property("mappings"):
        w("  键位", m.action.get_name() if m.action else None, "<-", m.key.get_editor_property("key_name"))

    # 2. 蒙太奇
    am_parry, loop_start = build_guard_montage()
    am_impact = build_guard_impact_montage()
    am_break = build_guard_break_montage()
    am_drink = montage("AM_Hero_Potion", SSH + "Potion/SSH_Potion_01_Seq", 1.6, lock_move=True)
    drink_real = am_drink.get_play_length()
    sip = round(drink_real * 0.55, 2)

    # 3. 英雄蓝图默认值
    props = dict(parry_input_action=ia_parry, potion_input_action=ia_potion,
                 parry_montage=am_parry, parry_impact_montage=am_impact,
                 guard_break_montage=am_break, guard_loop_start_time=loop_start,
                 parry_angle=150.0, guard_move_speed_scale=0.65,
                 guard_melee_range=350.0, guard_melee_stamina_cost=14,
                 guard_ranged_stamina_cost=6, guard_break_recovery_seconds=1.0,
                 drink_montage=am_drink, potion_sip_time=sip,
                 parry_sound=unreal.load_asset("/Game/Sword_Fighting_SFX/Cues/Sword_Hit_Shield_2_Cue"))
    for bp_path in ("/Game/Characters/BP_Hero", "/Game/EssentialSwordShieldAnimationPack/Blueprint/BP_Hero_Sword"):
        if not EAL.does_asset_exist(bp_path):
            found = [a for a in EAL.list_assets("/Game/Characters", True, False) if a.split(".")[0].endswith("/" + bp_path.split("/")[-1])]
            if not found:
                w("找不到", bp_path); continue
            bp_path = found[0].split(".")[0]
        bp = unreal.load_asset(bp_path)
        cdo = unreal.get_default_object(bp.generated_class())
        for k, v in props.items():
            try:
                cdo.set_editor_property(k, v)
            except Exception as e:
                w(f"  !! {bp_path}.{k}: {e}")
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        EAL.save_loaded_asset(bp, False)
        w("英雄蓝图", bp_path, "喝下时间点", sip)

    # 4. 同步技能槽 1 和 4 的键位显示
    da = unreal.load_asset("/Game/Data/Skill/DA_SkillSystemConfig")
    if da:
        cats = list(da.get_editor_property("slot_catalogs"))
        for index, label in ((0, "右键"), (3, "R")):
            if index < len(cats):
                cats[index].set_editor_property("key_cap_label", unreal.Text(label))
        da.set_editor_property("slot_catalogs", cats)
        EAL.save_loaded_asset(da, False)
    w("完成")
except Exception:
    w("FATAL", traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
