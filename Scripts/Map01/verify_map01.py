# -*- coding: utf-8 -*-
import unreal, os, json, collections
out = []
ss = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
world = ues.get_editor_world()
out.append("world " + world.get_path_name())
actors = ss.get_all_level_actors()
c = collections.Counter(a.get_class().get_name() for a in actors)
out.append("total %d" % len(actors))
out.append(json.dumps(c, ensure_ascii=False))
try:
    wp = world.get_world_partition() if hasattr(world, "get_world_partition") else None
    out.append("world partition: %s" % wp)
except Exception as e:
    out.append("wp err %s" % e)
# 怪物 BaseID
for a in actors:
    cn = a.get_class().get_name()
    if "Skeleton" in cn and False:
        l = a.get_actor_location()
        out.append("MON %s %s id=%s z=%.0f scale=%.2f" % (a.get_actor_label(), cn, a.get_editor_property("monster_base_id"), l.z, a.get_actor_scale3d().x))
# 导航
nav = unreal.NavigationSystemV1.get_navigation_system(world)
for a in actors:
    cn = a.get_class().get_name()
    if cn in ("RecastNavMesh", "NavMeshBoundsVolume", "PlayerStart") or "Hero" in cn:
        o, e = a.get_actor_bounds(False)
        out.append("ACT %s %s loc=%s ext=%s" % (a.get_actor_label(), cn, a.get_actor_location(), e))
try:
    for a in actors:
        if "Skeleton" in a.get_class().get_name():
            p = unreal.NavigationSystemV1.project_point_to_navigation(world, a.get_actor_location(), None, None, unreal.Vector(100, 100, 300))
            if p is None:
                out.append("NAV MISSING %s" % a.get_actor_label())
    out.append("navproj checked")
except Exception as e:
    out.append("nav proj err %s" % e)
# 寻路：出生点到 Boss
try:
    ps = [a for a in actors if a.get_class().get_name() == "PlayerStart"][0].get_actor_location()
    bk = [a for a in actors if "King" in a.get_class().get_name()][0]
    out.append("boss %s id=%s scale=%.2f" % (bk.get_actor_label(), bk.get_editor_property("monster_base_id"), bk.get_actor_scale3d().x))
    ids = collections.Counter(a.get_editor_property("monster_base_id") for a in actors if "Skeleton" in a.get_class().get_name())
    out.append("monster ids " + json.dumps(ids))
    boss = bk.get_actor_location()
    path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, ps, boss)
    pts = path.get_editor_property("path_points") if path else []
    L = sum((pts[i+1]-pts[i]).length() for i in range(len(pts)-1)) if pts else 0
    out.append("path start->boss points=%d length=%.0fcm partial=%s" % (len(pts), L, path.is_partial() if path else None))
except Exception as e:
    out.append("path err %s" % e)
# 俯视相机
nb = [a for a in actors if a.get_class().get_name() == "NavMeshBoundsVolume"][0]
o, e = nb.get_actor_bounds(False)
ues.set_level_viewport_camera_info(unreal.Vector(o.x, o.y, max(e.x, e.y) * 1.25), unreal.Rotator(0, -89.9, 0))
out.append("camera set")
open(os.path.join(unreal.Paths.project_saved_dir(), "Map01Verify.txt"), "w", encoding="utf-8").write("\n".join(out))
