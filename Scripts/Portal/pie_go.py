# -*- coding: utf-8 -*-
"""PIE 运行中执行：给背包塞一件测试物品 + 100 金币，然后把英雄传到第一个“非回营地”的传送门里（触发重叠）。
传送前写一行到 Saved/PortalPIE.txt"""
import unreal, os, time
OUT = os.path.join(unreal.Paths.project_saved_dir(), "PortalPIE.txt")
lines = ["---- GO %s" % time.strftime("%H:%M:%S")]
try:
    w = unreal.EditorLevelLibrary.get_game_world()
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    pawn = pc.get_controlled_pawn()
    unreal.SystemLibrary.execute_console_command(w, "prop 201")  # 测试：发一把武器进背包（会顺便创建背包组件）
    bag = None
    for c in pc.get_components_by_class(unreal.ActorComponent):
        if c.get_class().get_name() == "InventoryGridComponent":
            bag = c
    if bag:
        bag.add_gold(100)
        lines.append("bag before travel: entries=%d gold=%d" % (len(bag.get_entries()), bag.get_editor_property("gold")))
    else:
        lines.append("no bag yet (按 prop 指令 / 开背包后才会创建)")
    cls = unreal.load_class(None, "/Script/basic_tps.PortalActor")
    want = globals().get("PORTAL_TARGET", "")
    for p in unreal.GameplayStatics.get_all_actors_of_class(w, cls):
        tgt = str(p.get_editor_property("target_level"))
        if want in tgt:
            l = p.get_actor_location()
            lines.append("teleport into %s (%s)" % (p.get_name(), tgt))
            pawn.set_actor_location(unreal.Vector(l.x, l.y, l.z + 120), False, True)
            break
except Exception:
    import traceback
    lines.append("ERR " + traceback.format_exc())
open(OUT, "a", encoding="utf-8").write("\n".join(lines) + "\n")
