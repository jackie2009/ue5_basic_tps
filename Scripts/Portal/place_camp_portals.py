# -*- coding: utf-8 -*-
"""
营地 Lvl_Camp01：在英雄前方摆两个传送门 → 骷髅山谷第一关 / 第二关（可重复执行，先删旧的再摆）。
英雄保留营地里摆好的那个（自动控制 Player0）。结果写 Saved/PortalCamp.txt
"""
import unreal, os, math, traceback

OUT = os.path.join(unreal.Paths.project_saved_dir(), "PortalCamp.txt")
log = []
CAMP = "/Game/Maps/Camp/Lvl_Camp01"
PORTAL_BP = "/Game/World/Portal/BP_Portal"
FOLDER = "Portals"
TARGETS = [  # (目标关卡, 门上名字, 颜色, 位置 x, y)——营地 +Y 墙边那片空地（中间高台和坡道之外）
    ("/Game/Maps/Map01/Lvl_Map01_01", "骷髅山谷 · 一", "Blue", -650.0, 1500.0),
    ("/Game/Maps/Map01/Lvl_Map01_02", "骷髅山谷 · 二", "Purple", 0.0, 1500.0),
    ("/Game/Maps/Map01/Lvl_Map01_03", "骷髅山谷 · 三", "Red", 650.0, 1500.0),
]

eal = unreal.EditorAssetLibrary
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ss = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def set_soft_level(actor, prop, level_path):
    """TSoftObjectPtr<UWorld> 在 Python 里只能用加载出来的 World 对象赋值（存进去仍是软引用）。"""
    try:
        actor.set_editor_property(prop, unreal.EditorAssetLibrary.load_asset(level_path))
        return True
    except Exception as e:
        unreal.log_warning("set %s failed: %s" % (prop, e))
        return False


def ground_z(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 2000), unreal.Vector(x, y, -2000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    if hit:
        t = hit.to_tuple()
        # HitResult.to_tuple(): (blocking_hit, initial_overlap, time, distance, location, impact_point, ...)
        return t[4].z, True
    return 0.0, False


try:
    les.load_level(CAMP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = ss.get_all_level_actors()
    old = [a for a in actors if str(a.get_folder_path()).startswith(FOLDER)]
    if old:
        ss.destroy_actors(old)
    hero = [a for a in actors if "BP_Hero" in a.get_class().get_path_name()]
    ref = hero[0] if hero else [a for a in actors if a.get_class().get_name() == "PlayerStart"][0]
    hl, hyaw = ref.get_actor_location(), math.radians(ref.get_actor_rotation().yaw)
    fx, fy = math.cos(hyaw), math.sin(hyaw)
    rx, ry = -fy, fx  # 右手方向
    cls = eal.load_blueprint_class(PORTAL_BP)
    for level, name, color, x, y in TARGETS:
        z, ok_ground = ground_z(world, x, y)
        dx, dy = hl.x - x, hl.y - y
        pyaw = math.degrees(math.atan2(-dx, dy))  # 光面 +Y 朝英雄
        p = ss.spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, pyaw))
        ok = set_soft_level(p, "target_level", level)
        p.set_editor_property("display_name", unreal.Text(name))
        p.get_editor_property("surface").set_material(0, unreal.load_asset(f"/Game/World/Portal/MI_Portal_{color}"))
        p.set_actor_label("Portal_" + level.rsplit("/", 1)[1])
        p.set_folder_path(FOLDER)
        try:
            p.rerun_construction_scripts()
        except Exception:
            pass
        log.append("%s at (%.0f, %.0f, %.0f) 地面=%s yaw=%.0f target=%s %s" % (
            p.get_actor_label(), x, y, z, ok_ground, pyaw, ok, p.get_editor_property("target_level")))
    log.append("参照 %s (%.0f, %.0f) yaw %.0f" % (ref.get_actor_label(), hl.x, hl.y, math.degrees(hyaw)))
    les.save_current_level()
    # 视口相机：英雄身后抬高看向两个门
    ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    cam = unreal.Vector(0, 0, 700)
    ues.set_level_viewport_camera_info(cam, unreal.Rotator(0, -22, 90))
    log.append("OK")
except Exception:
    log.append("FATAL " + traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
