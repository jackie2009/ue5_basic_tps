# -*- coding: utf-8 -*-
"""
骷髅山谷三关：只按布局 JSON 同步怪物的 ID / 体型 / 名字（不重建几何，不动其它 actor）。
适用于 gen_layout.py 只改了“某区放几只什么怪”、怪物位置没变的情况。
在 UE 编辑器里执行：py "<本文件>"
结果写到 Saved/Map01SyncMonsters.txt
"""
import unreal, os, json, math, traceback

HERE = (os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else
        os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts", "Map01"))
OUT = os.path.join(unreal.Paths.project_saved_dir(), "Map01SyncMonsters.txt")
STAGES = (1, 2, 3)
log = []

level_ss = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actor_ss = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def get_id(a):
    for n in ("monster_base_id", "MonsterBaseID"):
        try:
            return a.get_editor_property(n)
        except Exception:
            pass
    return None


def set_id(a, v):
    for n in ("monster_base_id", "MonsterBaseID"):
        try:
            a.set_editor_property(n, v)
            return True
        except Exception:
            pass
    return False


try:
    for st in STAGES:
        data = json.load(open(os.path.join(HERE, "Map01_Stage%02d_Layout.json" % st), encoding="utf-8"))
        path = "/Game/Maps/Map01/Lvl_Map01_%02d" % st
        level_ss.load_level(path)
        mons = [a for a in actor_ss.get_all_level_actors() if "Skeleton" in a.get_class().get_name()]
        changed = 0
        for m in data["monsters"]:
            # 按水平位置匹配（布局里的 x / y 就是生成时的位置）
            best = min(mons, key=lambda a: math.hypot(a.get_actor_location().x - m["x"], a.get_actor_location().y - m["y"]))
            loc = best.get_actor_location()
            if math.hypot(loc.x - m["x"], loc.y - m["y"]) > 5.0:
                log.append("❌ %s 在关卡里找不到对应的怪（最近 %s）" % (m["name"], best.get_actor_label()))
                continue
            sc = m.get("scale", 1.0)
            old = (best.get_actor_label(), get_id(best), round(best.get_actor_scale3d().x, 2))
            if old == (m["name"], m["base_id"], round(sc, 2)):
                continue
            best.set_actor_scale3d(unreal.Vector(sc, sc, sc))
            set_id(best, m["base_id"])
            try:
                z = best.capsule_component.get_scaled_capsule_half_height() + 2.0
            except Exception:
                z = loc.z
            best.set_actor_location(unreal.Vector(loc.x, loc.y, z), False, False)
            best.set_actor_label(m["name"])
            changed += 1
            log.append("关 %d：%s id=%s scale=%s → %s id=%d scale=%.2f" % (st, old[0], old[1], old[2], m["name"], m["base_id"], sc))
        level_ss.save_current_level()
        log.append("关 %d：同步 %d 只，已保存" % (st, changed))
    log.append("OK")
except Exception:
    log.append("FATAL " + traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
