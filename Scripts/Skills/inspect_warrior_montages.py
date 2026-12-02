# -*- coding: utf-8 -*-
"""检查跳斩 / 旋风斩蒙太奇：py "<本文件>"，结果写 Saved/WarriorMontageInspect.txt"""
import os, traceback, unreal
out = os.path.join(unreal.Paths.project_saved_dir(), "WarriorMontageInspect.txt")
L = []
try:
    for n in ("AM_Warrior_LeapStrike", "AM_Warrior_Whirlwind"):
        m = unreal.load_asset("/Game/TableDataExtra/Skills/Warrior/" + n)
        L.append("== %s len=%.3f" % (n, m.get_play_length()))
        for i in range(m.get_num_sections()):
            L.append("  section %d %s start=%.3f len=%.3f" % (i, m.get_section_name(i), m.get_anim_composite_section_start_time(i) if hasattr(m,"get_anim_composite_section_start_time") else -1, m.get_section_length(i) if hasattr(m,"get_section_length") else -1))
        for t in m.get_editor_property("slot_anim_tracks"):
            for s in t.get_editor_property("anim_track").get_editor_property("anim_segments"):
                ref = None
                try: ref = s.get_editor_property("anim_reference")
                except Exception as e: ref = "?%s" % e
                L.append("  seg %s start=%.3f [%.3f-%.3f]" % (ref.get_name() if hasattr(ref,"get_name") else ref, s.get_editor_property("start_pos"), s.get_editor_property("anim_start_time"), s.get_editor_property("anim_end_time")))
        for ev in unreal.AnimationLibrary.get_animation_notify_events(m):
            cls = ev.get_editor_property("notify_state_class") or ev.get_editor_property("notify")
            L.append("  notify %s" % (cls.get_class().get_name() if cls else "?"))
    for p in ("Charge_Begin", "Charge_Loop", "Charge_End"):
        s = unreal.load_asset("/Game/EssentialSwordShieldAnimationPack/Animation/Sequence/SSH/Attack/SSH_Attack_%s_Seq" % p)
        L.append("seq %s %.3f" % (p, s.get_play_length()))
    for p in ("SSH/Jump/SSH_Jump_Begin_Seq", "SSH/Attack_Plunge/SSH_Attack_Plunge_01_Begin_Seq", "SSH/Attack_Plunge/SSH_Attack_Plunge_01_Loop_Seq", "SSH/Attack_Plunge/SSH_Attack_Plunge_01_Landing_Seq"):
        s = unreal.load_asset("/Game/EssentialSwordShieldAnimationPack/Animation/Sequence/" + p)
        L.append("seq %s %.3f rootmotion=%s" % (p.split("/")[-1], s.get_play_length(), s.get_editor_property("enable_root_motion")))
except Exception:
    L.append("ERROR " + traceback.format_exc())
open(out, "w", encoding="utf-8").write("\n".join(L))
