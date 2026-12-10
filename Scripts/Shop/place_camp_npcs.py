# -*- coding: utf-8 -*-
"""
营地 Lvl_Camp01 摆三个商人（C++ AShopNpcActor，形象先是方块，以后换模型）。可重复执行：先删 Shops 文件夹里的旧商人再摆。
位置在英雄出生点后方 / 两侧的空地（传送门在 +Y 墙边）。摆完检查附近 2.5 米内有没有别的东西挡着，写进报告。
结果写 Saved/ShopCamp.txt
"""
import unreal, os, math, traceback

OUT = os.path.join(unreal.Paths.project_saved_dir(), "ShopCamp.txt")
log = []
CAMP = "/Game/Maps/Camp/Lvl_Camp01"
FOLDER = "Shops"
# (种类, 名字, 颜色, x, y)：英雄在 (-760, 480) 朝 +X；传送门在 y = 1500 一排；中间高台约 x∈[-300,300] y∈[-600,600]，商人排在 -Y 侧平地
NPCS = [
    (unreal.ShopType.POTION, "药水商人", unreal.LinearColor(1.0, 0.45, 0.40, 1.0), -650.0, -1000.0),
    (unreal.ShopType.BLACKSMITH, "铁匠", unreal.LinearColor(1.0, 0.70, 0.35, 1.0), 0.0, -1100.0),
    (unreal.ShopType.GAMBLE, "赌博商人", unreal.LinearColor(0.75, 0.55, 1.0, 1.0), 650.0, -1000.0),
]

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ss = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def ground_z(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 2000), unreal.Vector(x, y, -2000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    if hit:
        return hit.to_tuple()[4].z, True
    return 0.0, False


try:
    les.load_level(CAMP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = ss.get_all_level_actors()
    old = [a for a in actors if isinstance(a, unreal.ShopNpcActor)]
    if old:
        ss.destroy_actors(old)
        log.append("删除旧商人 %d 个" % len(old))
    actors = ss.get_all_level_actors()
    hero = [a for a in actors if "BP_Hero" in a.get_class().get_path_name()]
    hl = hero[0].get_actor_location() if hero else unreal.Vector(-760, 480, 0)

    for shop_type, name, color, x, y in NPCS:
        # 地面高度：先把自己排除不了，就从高处往下打到第一个挡住的东西
        z, ok_ground = ground_z(world, x, y)
        yaw = math.degrees(math.atan2(hl.y - y, hl.x - x))  # 正面朝英雄出生点
        npc = ss.spawn_actor_from_class(unreal.ShopNpcActor, unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw))
        npc.set_editor_property("shop_type", shop_type)
        npc.set_editor_property("display_name", name)
        npc.set_editor_property("label_color", color)
        npc.set_actor_label("Shop_" + str(shop_type).split(".")[-1].rstrip(">").strip())
        npc.set_folder_path(FOLDER)
        near = []
        for a in actors:
            if a == npc:
                continue
            l = a.get_actor_location()
            d = math.hypot(l.x - x, l.y - y)
            if d < 250 and abs(l.z - z) < 300:
                near.append("%s(%.0f)" % (a.get_actor_label(), d))
        log.append("%s  (%.0f, %.0f, %.1f) 落地=%s  朝向 %.0f  附近: %s" % (name, x, y, z, ok_ground, yaw, ", ".join(near) or "无"))

    les.save_current_level()
    log.append("已保存 %s" % CAMP)
except Exception:
    log.append(traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log) + "\n")
unreal.log("\n".join(log))
