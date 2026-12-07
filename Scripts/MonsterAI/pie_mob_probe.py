# -*- coding: utf-8 -*-
"""PIE 里用（先开 PIE、Shift+F1）：在英雄前方刷新小怪，记录 N 秒行为到 Saved/MobProbe.txt。
   py ".../pie_mob_probe.py" [刷哪些: blade,guard,mage] [秒数=20] [距离=900]"""
import os, sys, math
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "MobProbe.txt")
which = (sys.argv[1] if len(sys.argv) > 1 else "blade,guard,mage").split(",")
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 20.0
dist = float(sys.argv[3]) if len(sys.argv) > 3 else 900.0
BP = {"blade": ("/Game/Enemies/SkeletonArmy/BP_SkelBlade", 1111), "guard": ("/Game/Enemies/SkeletonArmy/BP_SkelGuard", 1112),
      "mage": ("/Game/Enemies/SkeletonArmy/BP_SkelFrostMage", 1113)}

world = unreal.EditorLevelLibrary.get_game_world()
hero = unreal.GameplayStatics.get_player_pawn(world, 0)
lines = []
mobs = []
try:
    allm = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter)
            if a.get_class().get_name().startswith("BP_Skel") and a.get_class().get_name() != "BP_SkeletonKing_C"]
    want = [w_.strip() for w_ in which]
    kind = {"BP_SkelBlade_C": "blade", "BP_SkelGuard_C": "guard", "BP_SkelFrostMage_C": "mage"}
    # 选一只想要类型的怪作为中心，英雄传送到它前方 dist 处
    cands = [a for a in allm if kind.get(a.get_class().get_name()) in want]
    def crowd(x):
        return sum(1 for o in allm if o != x and unreal.MathLibrary.vector_distance(o.get_actor_location(), x.get_actor_location()) < 1300)
    cands.sort(key=crowd)  # 优先周围同伴最少的（单挑测试）
    center = cands[0] if cands else None
    if hero and center:
        c = center.get_actor_location()
        f = center.get_actor_forward_vector()
        hero.set_actor_location(unreal.Vector(c.x + f.x * dist, c.y + f.y * dist, c.z + 20), False, True)
        ctrl = hero.get_controller()
        rot = unreal.MathLibrary.find_look_at_rotation(hero.get_actor_location(), c)
        if ctrl:
            ctrl.set_control_rotation(unreal.Rotator(0, -10, rot.yaw))
        for a in allm:
            if unreal.MathLibrary.vector_distance(a.get_actor_location(), c) < 1600:
                mobs.append((kind.get(a.get_class().get_name(), "?") + a.get_name()[-2:], a))
    lines.append(f"tracking {[k for k, m in mobs]} center={center.get_name() if center else None}")
except Exception as e:
    import traceback
    lines.append("spawn err " + traceback.format_exc())
    open(OUT, "w", encoding="utf-8").write("\n".join(lines))

state = {"t": 0.0, "acc": 0.0}

def montage_name(c):
    try:
        ai = c.mesh.get_anim_instance()
        m = ai.get_current_active_montage() if ai else None
        return m.get_name() if m else "-"
    except Exception as e:
        return "err"

def tick(dt):
    state["t"] += dt; state["acc"] += dt
    if state["acc"] >= 0.25:
        state["acc"] = 0.0
        try:
            hl = hero.get_actor_location()
            row = [f"{state['t']:5.2f} hero={montage_name(hero)}"]
            for k, m in mobs:
                if not m or not unreal.SystemLibrary.is_valid(m):
                    row.append(f"{k}:dead"); continue
                l = m.get_actor_location(); v = m.get_velocity()
                d = math.hypot(l.x - hl.x, l.y - hl.y)
                to = unreal.MathLibrary.find_look_at_rotation(l, hl).yaw
                face = (m.get_actor_rotation().yaw - to + 540) % 360 - 180
                hp_ = m.get_editor_property("character_data_comp").get_current_hp() if m.get_editor_property("character_data_comp") else -1
                row.append(f"{k}: d={d:4.0f} v={math.hypot(v.x, v.y):3.0f} face={face:4.0f} {montage_name(m)} hp={hp_}")
            lines.append(" | ".join(row))
        except Exception as e:
            lines.append("err " + str(e))
    if state["t"] >= secs:
        unreal.unregister_slate_post_tick_callback(handle)
        open(OUT, "w", encoding="utf-8").write("\n".join(lines))
        unreal.log("[MobProbe] written")

handle = unreal.register_slate_post_tick_callback(tick)
