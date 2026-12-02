# -*- coding: utf-8 -*-
"""PIE：t=1s 放旋风斩（槽位 0 按住检测临时改成 E），记录 6 秒，测松开收招；结果写 Saved/PieWhirlRelease.txt"""
import os, traceback, unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "PieWhirlRelease.txt")
L = []; st = {"t": 0.0, "next": 0.0, "h": None, "cast": False}
world = unreal.EditorLevelLibrary.get_game_world()
hero = unreal.GameplayStatics.get_player_pawn(world, 0)
hd = hero.get_component_by_class(unreal.CharacterDataComponent)
hero.set_editor_property("skill_rage_cost_overrides", {100005: 0, 100006: 0})
sub = unreal.SkillProgressionSubsystem.get_for_actor(hero)
sub.add_bonus_skill_points(0)
L.append("学习 %s %s 装备 %s %s" % (sub.learn_skill(100005), sub.learn_skill(100006), sub.equip_skill_to_slot(1, 100005), sub.equip_skill_to_slot(0, 100006)))
acts = list(hero.get_editor_property("skill_slot_input_actions")); acts[0] = acts[2]
hero.set_editor_property("skill_slot_input_actions", acts)
def tick(dt):
    try:
        st["t"] += dt
        if not st["cast"] and st["t"] >= 2.5:
            st["cast"] = True
            L.append("%.2f 释放旋风斩 %s" % (st["t"], hero.use_skill_slot(0, 1, None)))
        if st["t"] >= st["next"]:
            st["next"] += 0.2
            anim = hero.mesh.get_anim_instance(); m = anim.get_current_active_montage()
            L.append("%.2f 体力%d 怒气%.2f 蒙太奇%s/%s 模型朝向%.0f" % (st["t"], hd.get_current_mp(), hero.get_current_rage(),
                m.get_name() if m else "-", anim.montage_get_current_section(m) if m else "", hero.mesh.get_editor_property("relative_rotation").yaw))
        open(OUT, "w", encoding="utf-8").write("\n".join(L))
        if st["t"] > 8.0:
            unreal.unregister_slate_post_tick_callback(st["h"])
    except Exception:
        L.append(traceback.format_exc()); open(OUT, "w", encoding="utf-8").write("\n".join(L)); unreal.unregister_slate_post_tick_callback(st["h"])
st["h"] = unreal.register_slate_post_tick_callback(tick)
