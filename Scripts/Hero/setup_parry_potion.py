# -*- coding: utf-8 -*-
"""英雄瞬间格挡（右键）+ 药水（C 键）：输入动作、键位、蒙太奇、英雄蓝图默认值、技能槽键位文案。可重复执行。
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


def montage(name, seq_path, rate, lock_move=False):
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
    AL.remove_all_animation_notify_tracks(am)
    if lock_move:
        AL.add_animation_notify_track(am, "Locks", unreal.LinearColor(0.2, 0.7, 1.0, 1.0))
        st = AL.add_animation_notify_state_event(am, "Locks", 0.0, am.get_play_length() * 0.9, unreal.ANS_CombatActionLock)
        st.set_editor_property("lock_tag", _tag("State.Busy.LockMove"))
    EAL.save_loaded_asset(am, False)
    w(f"蒙太奇 {name}: 动画长 {seq.get_play_length():.3f}s 播放速度 {rate}")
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
    imc.map_key(sk1, key("R"))
    imc.map_key(sk4, key("T"))
    imc.map_key(ia_parry, key("RightMouseButton"))
    imc.map_key(ia_potion, key("C"))
    EAL.save_loaded_asset(imc, False)
    for m in imc.get_editor_property("default_key_mappings").get_editor_property("mappings"):
        w("  键位", m.action.get_name() if m.action else None, "<-", m.key.get_editor_property("key_name"))

    # 2. 蒙太奇
    am_parry = montage("AM_Hero_Parry", SSH + "Guard/SSH_Guard_Begin_Seq", 0.8)
    am_impact = montage("AM_Hero_ParryImpact", SSH + "Guard/SSH_Guard_Hit_01_Seq", 1.2)
    am_drink = montage("AM_Hero_Potion", SSH + "Potion/SSH_Potion_01_Seq", 1.6, lock_move=True)
    drink_real = am_drink.get_play_length()
    sip = round(drink_real * 0.55, 2)

    # 3. 英雄蓝图默认值
    props = dict(parry_input_action=ia_parry, potion_input_action=ia_potion,
                 parry_montage=am_parry, parry_impact_montage=am_impact, drink_montage=am_drink, potion_sip_time=sip,
                 parry_sound=unreal.load_asset("/Game/Sword_Fighting_SFX/Cues/Sword_Hit_Shield_2_Cue"),
                 parry_effect=unreal.load_asset("/Game/ARPGVFXPack02/NS/Impack/NS_Impack"))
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
        for index, label in ((0, "R"), (3, "T")):
            if index < len(cats):
                cats[index].set_editor_property("key_cap_label", unreal.Text(label))
        da.set_editor_property("slot_catalogs", cats)
        EAL.save_loaded_asset(da, False)
    w("完成")
except Exception:
    w("FATAL", traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
