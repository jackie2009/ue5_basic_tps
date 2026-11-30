# -*- coding: utf-8 -*-
"""PIE 运行中执行：当前关卡、英雄数量/谁被控制、背包金币装备。追加写到 Saved/PortalPIE.txt"""
import unreal, os, time
OUT = os.path.join(unreal.Paths.project_saved_dir(), "PortalPIE.txt")
lines = ["---- %s" % time.strftime("%H:%M:%S")]
try:
    w = unreal.EditorLevelLibrary.get_game_world()
    lines.append("world %s" % (w.get_path_name() if w else None))
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    pawn = pc.get_controlled_pawn() if pc else None
    heroes = [a for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Character) if "Hero" in a.get_class().get_name()]
    for h in heroes:
        l = h.get_actor_location()
        lines.append("hero %s %s at (%.0f,%.0f,%.0f) controlled=%s" % (h.get_name(), h.get_class().get_name(), l.x, l.y, l.z, h == pawn))
    if pc:
        for c in pc.get_components_by_class(unreal.ActorComponent):
            n = c.get_class().get_name()
            if n == "InventoryGridComponent":
                lines.append("bag entries=%d gold=%d" % (len(c.get_entries()), c.get_editor_property("gold")))
            elif n == "EquipmentComponent":
                eq = []
                for s in unreal.EquipSlot:
                    try:
                        it = c.get_item(s)
                        if it.get_editor_property("base_id"):
                            eq.append("%s:%d" % (s.name, it.get_editor_property("base_id")))
                    except Exception:
                        pass
                lines.append("equip " + ", ".join(eq))
    portals = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.load_class(None, "/Script/basic_tps.PortalActor"))
    for p in portals:
        l = p.get_actor_location()
        lines.append("portal %s → %s at (%.0f,%.0f)" % (p.get_name(), p.get_editor_property("target_level"), l.x, l.y))
except Exception as e:
    import traceback
    lines.append("ERR " + traceback.format_exc())
open(OUT, "a", encoding="utf-8").write("\n".join(lines) + "\n")
