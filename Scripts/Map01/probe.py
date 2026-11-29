# -*- coding: utf-8 -*-
# 探针：把关卡搭建需要核对的数据写到 Saved/Map01Probe.txt
import unreal, json, os, traceback

OUT = os.path.join(unreal.Paths.project_saved_dir(), "Map01Probe.txt")
lines = []
def p(*a):
    lines.append(" ".join(str(x) for x in a))

try:
    eal = unreal.EditorAssetLibrary
    # 1. MonsterBaseVo
    dt = unreal.load_asset("/Game/TableData/MonsterBaseVo")
    names = unreal.DataTableFunctionLibrary.get_data_table_row_names(dt)
    p("MonsterBaseVo rows:", [str(n) for n in names])
    try:
        js = dt.export_to_json_string() if hasattr(dt, "export_to_json_string") else unreal.DataTableFunctionLibrary.export_data_table_to_json_string(dt)
        rows = json.loads(js)
        for r in rows:
            if int(r.get("ID", 0)) >= 30 or int(r.get("ID", 0)) in (1, 11):
                p("MON", json.dumps(r, ensure_ascii=False))
    except Exception as e:
        p("export json fail", e)

    # 2. Hero side tables
    for path in ("/Game/TableData/RoleLevelBaseVo", "/Game/TableData/RoleBaseVo"):
        t = unreal.load_asset(path)
        try:
            rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(t))
            p(path, "rows", len(rows))
            for r in rows[:3]:
                p("ROW", json.dumps(r, ensure_ascii=False)[:1500])
        except Exception as e:
            p(path, "fail", e)

    # 3. Skeleton BP CDO
    cls = eal.load_blueprint_class("/Game/Enemies/SkeletonLight/BP_SkeletonLight")
    cdo = unreal.get_default_object(cls)
    p("Skeleton parent:", cls.get_super_class() if hasattr(cls, "get_super_class") else "?")
    for prop in ("monster_base_id",):
        try:
            p("CDO", prop, cdo.get_editor_property(prop))
        except Exception as e:
            p("CDO", prop, "ERR", e)
    try:
        cap = cdo.get_editor_property("capsule_component")
        p("capsule", cap.get_editor_property("capsule_half_height"), cap.get_editor_property("capsule_radius"))
        cm = cdo.get_editor_property("character_movement")
        p("walk speed", cm.get_editor_property("max_walk_speed"))
    except Exception as e:
        p("capsule err", e)

    hero = eal.load_blueprint_class("/Game/EssentialSwordShieldAnimationPack/Blueprint/BP_Hero_Sword")
    hcdo = unreal.get_default_object(hero)
    try:
        cm = hcdo.get_editor_property("character_movement")
        p("hero walk speed", cm.get_editor_property("max_walk_speed"))
    except Exception as e:
        p("hero err", e)

    # 4. Level actors in Lvl_Skill (current level)
    ss = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    p("world", world.get_path_name())
    for a in ss.get_all_level_actors():
        cn = a.get_class().get_name()
        if "Skeleton" in cn or "Wolf" in cn:
            try:
                p("LVLMON", a.get_actor_label(), cn, a.get_editor_property("monster_base_id"), a.get_actor_scale3d())
            except Exception as e:
                p("LVLMON", a.get_actor_label(), cn, e)
        elif cn in ("NavMeshBoundsVolume", "RecastNavMesh", "PlayerStart") or "Hero" in cn:
            p("ACT", a.get_actor_label(), cn, a.get_actor_location(), a.get_actor_scale3d())
        elif cn == "Actor" or "basic_tps" in a.get_class().get_path_name():
            p("OTHER", a.get_actor_label(), a.get_class().get_path_name())

    # 5. cube mesh bounds
    m = unreal.load_asset("/Game/LevelPrototyping/Meshes/SM_Cube")
    bb = m.get_bounding_box()
    p("SM_Cube bounds", bb.min, bb.max)

    # 6. material params of skeleton
    mi = unreal.load_asset("/Game/Enemies/SkeletonLight/Art/MI_SkeletonLight")
    try:
        p("MI vec params", [str(x) for x in unreal.MaterialEditingLibrary.get_vector_parameter_names(mi)])
        p("MI scalar params", [str(x) for x in unreal.MaterialEditingLibrary.get_scalar_parameter_names(mi)])
    except Exception as e:
        p("MI err", e)

    # 7. MCP plugin state
    p("templates exist:", eal.does_asset_exist("/Game/ThirdPerson/Lvl_Skill"))
except Exception:
    p("FATAL", traceback.format_exc())

open(OUT, "w", encoding="utf-8").write("\n".join(lines))
unreal.log("[Map01Probe] written " + OUT)
