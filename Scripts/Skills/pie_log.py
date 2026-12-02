# -*- coding: utf-8 -*-
"""PIE 里记录英雄状态 8 秒（不做任何操作），结果写 Saved/PieLog.txt"""
import os, traceback, unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "PieLog.txt")
L = []; st = {"t": 0.0, "next": 0.0, "h": None}
world = unreal.EditorLevelLibrary.get_game_world()
hero = unreal.GameplayStatics.get_player_pawn(world, 0)
hd = hero.get_component_by_class(unreal.CharacterDataComponent)
dummies = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter)
def tick(dt):
    try:
        st["t"] += dt
        if st["t"] >= st["next"]:
            st["next"] += 0.15
            anim = hero.mesh.get_anim_instance(); m = anim.get_current_active_montage()
            hl = hero.get_actor_location()
            hps = [d.get_component_by_class(unreal.CharacterDataComponent).get_current_hp() for d in dummies]
            L.append("%.2f 英雄(%d,%d,%d) 体力%d 怒气%.2f 木桩HP%s 蒙太奇%s/%s 槽位%s" % (st["t"], hl.x, hl.y, hl.z, hd.get_current_mp(), hero.get_current_rage(), hps,
                m.get_name() if m else "-", anim.montage_get_current_section(m) if m else "", hero.get_editor_property("active_skill_slot_index")))
            open(OUT, "w", encoding="utf-8").write("\n".join(L))
        if st["t"] > 8.0:
            unreal.unregister_slate_post_tick_callback(st["h"])
    except Exception:
        L.append(traceback.format_exc()); open(OUT, "w", encoding="utf-8").write("\n".join(L)); unreal.unregister_slate_post_tick_callback(st["h"])
st["h"] = unreal.register_slate_post_tick_callback(tick)
