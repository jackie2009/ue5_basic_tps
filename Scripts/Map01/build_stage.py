# -*- coding: utf-8 -*-
"""
骷髅山谷关卡白模生成器（通用）。由 build_map01_stage0N.py 设好 MAP01_STAGE 后调用；直接执行默认第一关。

- 关卡以 Lvl_Skill 为模板复制（灯光 / 天空 / 后处理 / 导航 / 放好的 BP_Hero_Sword 都沿用），
  然后删掉 Lvl_Skill 里的测试几何体和怪。
- 几何体、怪物、出生点全部来自同目录的 Map01_Stage01_Layout.json（由 gen_layout.py 生成）。
- 可重复执行：每次先清空 Outliner 文件夹 "Map01_Stage01" 下的东西再重建。

执行方式：编辑器 Tools > Execute Python Script，选本文件；或 MCP 里用 Python 执行。
"""
import json
import math
import os
import unreal

TEMPLATE_LEVEL = "/Game/ThirdPerson/Lvl_Skill"
STAGE = globals().get("MAP01_STAGE", 1)
LEVEL_PATH = "/Game/Maps/Map01/Lvl_Map01_%02d" % STAGE
ROOT_FOLDER = "Map01_Stage%02d" % STAGE

CUBE_MESH = "/Game/LevelPrototyping/Meshes/SM_Cube"
FLOOR_MAT = "/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray"
BLOCK_MAT = "/Game/ThirdPerson/MI_ThirdPersonColWay"
BLOCK_PHYS = "/Game/PhysicsMaterial/PM_Green"
SKELETON_BP = "/Game/Enemies/SkeletonLight/BP_SkeletonLight"
BOSS_BP = "/Game/Enemies/SkeletonLight/BP_SkeletonKing"

HERE = globals().get("MAP01_DIR") or (os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else
                                     os.path.join(unreal.Paths.project_dir(), "Scripts", "Map01"))
LAYOUT_JSON = os.path.join(HERE, "Map01_Stage%02d_Layout.json" % STAGE)

actor_ss = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_ss = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eal = unreal.EditorAssetLibrary


REPORT = []


def log(msg):
    REPORT.append(msg)
    unreal.log("[Map01] " + msg)


# ------------------------------------------------------------------ 关卡
def ensure_level():
    if eal.does_asset_exist(LEVEL_PATH):
        ok = level_ss.load_level(LEVEL_PATH)
        log(f"加载已有关卡 {LEVEL_PATH}: {ok}")
        return False
    ok = level_ss.new_level_from_template(LEVEL_PATH, TEMPLATE_LEVEL)
    if not ok:
        log("new_level_from_template 失败，改用复制资源")
        if not eal.duplicate_asset(TEMPLATE_LEVEL, LEVEL_PATH):
            raise RuntimeError("复制 Lvl_Skill 失败")
        level_ss.load_level(LEVEL_PATH)
    log(f"以 {TEMPLATE_LEVEL} 为模板新建 {LEVEL_PATH}")
    return True


def strip_template_actors():
    """删掉从 Lvl_Skill 带过来的测试几何体和怪（只在第一次新建时执行）。"""
    kill = []
    for a in actor_ss.get_all_level_actors():
        cls = a.get_class().get_name()
        path = a.get_class().get_path_name()
        if cls in ("StaticMeshActor", "GroupActor", "SkeletalMeshActor"):
            kill.append(a)
        elif "/Enemies/" in path or "BP_Wolf" in path:
            kill.append(a)
    log(f"删除模板测试物 {len(kill)} 个")
    actor_ss.destroy_actors(kill)


def clear_generated():
    kill = [a for a in actor_ss.get_all_level_actors()
            if str(a.get_folder_path()).startswith(ROOT_FOLDER)]
    if kill:
        actor_ss.destroy_actors(kill)
    log(f"清理旧生成物 {len(kill)} 个")


# ------------------------------------------------------------------ 几何
_cube = None
_cube_box = None


def cube_info():
    global _cube, _cube_box
    if _cube is None:
        _cube = unreal.load_asset(CUBE_MESH)
        bb = _cube.get_bounding_box()
        mn, mx = bb.min, bb.max
        _cube_box = (unreal.Vector((mn.x + mx.x) / 2, (mn.y + mx.y) / 2, (mn.z + mx.z) / 2),
                     unreal.Vector(mx.x - mn.x, mx.y - mn.y, mx.z - mn.z))
    return _cube, _cube_box


def spawn_box(label, folder, cx, cy, z_bottom, sx, sy, sz, yaw, mat, phys=None):
    """按“中心 XY + 底面 Z + 尺寸 + 偏航”摆一个缩放的 SM_Cube，自动处理网格枢轴。"""
    mesh, (c, size) = cube_info()
    scale = unreal.Vector(sx / size.x, sy / size.y, sz / size.z)
    # 枢轴偏移（局部，已缩放）→ 旋转到世界
    off = unreal.Vector(c.x * scale.x, c.y * scale.y, c.z * scale.z)
    a = math.radians(yaw)
    wx = off.x * math.cos(a) - off.y * math.sin(a)
    wy = off.x * math.sin(a) + off.y * math.cos(a)
    loc = unreal.Vector(cx - wx, cy - wy, z_bottom + sz / 2 - off.z)
    rot = unreal.Rotator(0.0, 0.0, yaw)  # Rotator(roll, pitch, yaw)
    actor = actor_ss.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    smc = actor.static_mesh_component
    smc.set_static_mesh(mesh)
    smc.set_material(0, mat)
    if phys:
        smc.set_phys_material_override(phys)
    actor.set_actor_scale3d(scale)
    actor.set_actor_label(label)
    actor.set_folder_path(f"{ROOT_FOLDER}/{folder}")
    return actor


def build_geometry(data):
    floor_mat = unreal.load_asset(FLOOR_MAT)
    block_mat = unreal.load_asset(BLOCK_MAT)
    phys = unreal.load_asset(BLOCK_PHYS)
    ft = data["floor_thickness"]
    for f in data["floors"]:
        top = f.get("z_offset", 0.0)
        spawn_box(f["name"], f"{f['group']}/Floor", f["cx"], f["cy"], top - ft,
                  f["sx"], f["sy"], ft, f["yaw"], floor_mat)
    for w in data["walls"]:
        spawn_box(w["name"], f"Walls/{w['group']}", w["cx"], w["cy"], -ft,
                  w["sx"], w["sy"], w["h"] + ft, w["yaw"], block_mat, phys)
    for o in data["obstacles"]:
        spawn_box(o["name"], f"{o['group']}/Blocks", o["cx"], o["cy"], 0.0,
                  o["sx"], o["sy"], o["h"], o["yaw"], block_mat, phys)
    log(f"地面 {len(data['floors'])} / 墙 {len(data['walls'])} / 障碍 {len(data['obstacles'])}")


# ------------------------------------------------------------------ 怪物
def set_base_id(actor, base_id):
    for name in ("monster_base_id", "MonsterBaseID"):
        try:
            actor.set_editor_property(name, base_id)
            return True
        except Exception:
            pass
    unreal.log_warning(f"[Map01] {actor.get_actor_label()} 设置 MonsterBaseID 失败")
    return False


def capsule_half_height(actor):
    try:
        return actor.capsule_component.get_scaled_capsule_half_height()
    except Exception:
        return 96.0


# 小怪按怪物 ID 末位（槽位 1/2/3 = A/B/C）用 SkeletonArmy 新小怪（Scripts/MonsterAI/build_skeleton_army_mobs.py 生成）
SLOT_BP = {1: "/Game/Enemies/SkeletonArmy/BP_SkelBlade", 2: "/Game/Enemies/SkeletonArmy/BP_SkelGuard",
           3: "/Game/Enemies/SkeletonArmy/BP_SkelFrostMage"}


def spawn_monsters(data):
    normal_cls = eal.load_blueprint_class(SKELETON_BP)
    slot_cls = {k: eal.load_blueprint_class(v) for k, v in SLOT_BP.items() if eal.does_asset_exist(v)}
    boss_cls = eal.load_blueprint_class(BOSS_BP) if eal.does_asset_exist(BOSS_BP) else None
    if boss_cls is None:
        unreal.log_warning("[Map01] 没找到 BP_SkeletonKing，Boss 先用 BP_SkeletonLight 代替")
    n = 0
    for m in data["monsters"]:
        cls = boss_cls if (m["boss"] and boss_cls) else slot_cls.get(m["base_id"] % 10, normal_cls)
        rot = unreal.Rotator(0.0, 0.0, m["yaw"])
        actor = actor_ss.spawn_actor_from_class(cls, unreal.Vector(m["x"], m["y"], 200.0), rot)
        sc = m.get("scale", 1.0)
        if abs(sc - 1.0) > 1e-3 and cls == normal_cls:  # 新小怪模型各不相同，不再靠体型区分
            actor.set_actor_scale3d(unreal.Vector(sc, sc, sc))
        set_base_id(actor, m["base_id"])
        z = capsule_half_height(actor) + 2.0
        actor.set_actor_location(unreal.Vector(m["x"], m["y"], z), False, False)
        actor.set_actor_label(m["name"])
        actor.set_folder_path(f"{ROOT_FOLDER}/{m['group']}/Monsters")
        n += 1
    log(f"怪物 {n} 只")


# ------------------------------------------------------------------ 出生点 / 导航
CAMP_LEVEL = "/Game/Maps/Camp/Lvl_Camp01"
PORTAL_BP = "/Game/World/Portal/BP_Portal"
PORTAL_MI = "/Game/World/Portal/MI_Portal_Gold"


def place_player(data):
    """战斗关卡不摆英雄：只放 PlayerStart，英雄由 GameMode（默认 Pawn = BP_Hero_Sword）生成。"""
    ps = data["player_start"]
    rot = unreal.Rotator(0.0, 0.0, ps["yaw"])
    heroes = []
    for a in actor_ss.get_all_level_actors():
        cls = a.get_class().get_name()
        path = a.get_class().get_path_name()
        if cls == "PlayerStart":
            a.set_actor_location_and_rotation(unreal.Vector(ps["x"], ps["y"], 100.0), rot, False, False)
            log("移动 PlayerStart 到出生点")
        elif "BP_Hero" in path:
            heroes.append(a)
    if heroes:
        actor_ss.destroy_actors(heroes)
        log("删除关卡里摆放的英雄 %d 个（改由 GameMode 生成）" % len(heroes))


def set_soft_level(actor, prop, level_path):
    """TSoftObjectPtr<UWorld> 在 Python 里只能用加载出来的 World 对象赋值（存进去仍是软引用）。"""
    try:
        actor.set_editor_property(prop, unreal.EditorAssetLibrary.load_asset(level_path))
        return True
    except Exception as e:
        unreal.log_warning("set %s failed: %s" % (prop, e))
        return False


def spawn_return_portal(data):
    """出生点身后 4.5m 放一个回营地的传送门（在生成文件夹里，重建时会一起重建）。"""
    if not eal.does_asset_exist(PORTAL_BP):
        log("没有 BP_Portal，跳过回营地传送门")
        return
    ps = data["player_start"]
    yaw = math.radians(ps["yaw"])
    fx, fy = math.cos(yaw), math.sin(yaw)
    x, y = ps["x"] - fx * 450.0, ps["y"] - fy * 450.0
    # 光面的 +Y 朝向出生点：actor yaw θ 的 +Y = (-sinθ, cosθ)
    dx, dy = ps["x"] - x, ps["y"] - y
    pyaw = math.degrees(math.atan2(-dx, dy))
    cls = eal.load_blueprint_class(PORTAL_BP)
    p = actor_ss.spawn_actor_from_class(cls, unreal.Vector(x, y, 0.0), unreal.Rotator(0.0, 0.0, pyaw))
    ok = set_soft_level(p, "target_level", CAMP_LEVEL)
    p.set_editor_property("display_name", unreal.Text("返回营地"))
    p.get_editor_property("surface").set_material(0, unreal.load_asset(PORTAL_MI))
    p.set_actor_label("Portal_ToCamp")
    p.set_folder_path(ROOT_FOLDER + "/Portals")
    try:
        p.rerun_construction_scripts()
    except Exception:
        pass
    log("回营地传送门 (%.0f, %.0f) 目标设置 %s → %s" % (x, y, ok, p.get_editor_property("target_level")))


def fit_nav_bounds(data):
    mn, mx = data["bounds"]["min"], data["bounds"]["max"]
    center = unreal.Vector((mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, 0.0)
    want = unreal.Vector((mx[0] - mn[0]) / 2, (mx[1] - mn[1]) / 2, 800.0)  # 半尺寸
    vols = [a for a in actor_ss.get_all_level_actors() if a.get_class().get_name() == "NavMeshBoundsVolume"]
    if not vols:
        vols = [actor_ss.spawn_actor_from_class(unreal.NavMeshBoundsVolume, center, unreal.Rotator())]
    v = vols[0]
    v.set_actor_rotation(unreal.Rotator(), False)
    v.set_actor_location(center, False, False)
    origin, extent = v.get_actor_bounds(False)
    s = v.get_actor_scale3d()
    v.set_actor_scale3d(unreal.Vector(s.x * want.x / max(extent.x, 1), s.y * want.y / max(extent.y, 1),
                                      s.z * want.z / max(extent.z, 1)))
    v.set_actor_location(center, False, False)
    for extra in vols[1:]:
        actor_ss.destroy_actor(extra)
    log("NavMeshBoundsVolume 已覆盖整关")


def portal_only(data):
    """只更新英雄/出生点和回营地传送门，不重建几何和怪（避免大量 actor 文件变动）。"""
    level_ss.load_level(LEVEL_PATH)
    old = [a for a in actor_ss.get_all_level_actors() if str(a.get_folder_path()).startswith(ROOT_FOLDER + "/Portals")]
    if old:
        actor_ss.destroy_actors(old)
    place_player(data)
    spawn_return_portal(data)
    level_ss.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log("只更新了英雄与传送门")


def main():
    data = json.load(open(LAYOUT_JSON, encoding="utf-8"))
    log("layout: " + LAYOUT_JSON)
    if globals().get("MAP01_PORTAL_ONLY"):
        portal_only(data)
        return
    created = ensure_level()
    if created:
        strip_template_actors()
    clear_generated()
    build_geometry(data)
    spawn_monsters(data)
    place_player(data)
    spawn_return_portal(data)
    fit_nav_bounds(data)
    level_ss.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    log("当前关卡 " + world.get_path_name())
    log("生成物数量 %d" % len([a for a in actor_ss.get_all_level_actors() if str(a.get_folder_path()).startswith(ROOT_FOLDER)]))
    if created:
        # 新建的关卡第一次 PIE 会全黑，从磁盘重新加载一次就正常（2026-11-29/30 两次复现）
        level_ss.load_level(TEMPLATE_LEVEL)
        level_ss.load_level(LEVEL_PATH)
        log("新关卡已从磁盘重新加载")
    log("完成并已保存")


try:
    main()
except Exception:
    import traceback
    REPORT.append("FATAL " + traceback.format_exc())
open(os.path.join(unreal.Paths.project_saved_dir(), "Map01Build_%02d.txt" % STAGE), "w", encoding="utf-8").write("\n".join(REPORT))
