# -*- coding: utf-8 -*-
"""
传送门资产（编辑器里执行，可重复执行）：
  /Game/World/Portal/M_Portal               发光材质（Unlit，Color × Intensity）
  /Game/World/Portal/MI_Portal_Blue/Purple/Red/Gold
  /Game/World/Portal/BP_Portal              继承 C++ APortalActor：底座圆台 + 竖立光面
另外：BP_ThirdPersonGameMode 的默认 Pawn 改成 BP_Hero_Sword（战斗关卡不再摆英雄，由 GameMode 在 PlayerStart 生成）
并把营地 Lvl_Camp01 的布局信息写到 Saved/PortalSetup.txt，供摆放用。
"""
import unreal, os, traceback

OUT = os.path.join(unreal.Paths.project_saved_dir(), "PortalSetup.txt")
log = []
DIR = "/Game/World/Portal"
CYL = "/Engine/BasicShapes/Cylinder"
COLORS = {"Blue": (0.15, 0.45, 1.0), "Purple": (0.65, 0.2, 1.0), "Red": (1.0, 0.15, 0.1), "Gold": (1.0, 0.7, 0.2)}
INTENSITY = 1.3  # 太亮会发白

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary


def material():
    path = DIR + "/M_Portal"
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    m = at.create_asset("M_Portal", DIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    col = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -500, 0)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(0.15, 0.45, 1.0, 1.0))
    inten = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -500, 220)
    inten.set_editor_property("parameter_name", "Intensity")
    inten.set_editor_property("default_value", 4.0)
    mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -250, 100)
    mel.connect_material_expressions(col, "", mul, "A")
    mel.connect_material_expressions(inten, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    log.append("新建 M_Portal")
    return m


def instances(parent):
    out = {}
    for name, rgb in COLORS.items():
        path = f"{DIR}/MI_Portal_{name}"
        if eal.does_asset_exist(path):
            mi = unreal.load_asset(path)
        else:
            mi = at.create_asset(f"MI_Portal_{name}", DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            mi.set_editor_property("parent", parent)
        mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, "Intensity", INTENSITY)
        eal.save_loaded_asset(mi)
        out[name] = mi
    log.append("材质实例 " + ", ".join(out))
    return out


def portal_bp(mis):
    path = DIR + "/BP_Portal"
    parent = unreal.load_class(None, "/Script/basic_tps.PortalActor")
    if parent is None:
        raise RuntimeError("找不到 /Script/basic_tps.PortalActor（C++ 没编译？）")
    if eal.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        f = unreal.BlueprintFactory()
        f.set_editor_property("parent_class", parent)
        bp = at.create_asset("BP_Portal", DIR, unreal.Blueprint, f)
        log.append("新建 BP_Portal")
    gen = eal.load_blueprint_class(path)
    cdo = unreal.get_default_object(gen)
    cyl = unreal.load_asset(CYL)
    gold = unreal.load_asset("/Game/ThirdPerson/MI_ThirdPersonColWay")  # 底座用场景里的绿色，和白模统一
    frame = cdo.get_editor_property("frame")
    frame.set_editor_property("static_mesh", cyl)
    frame.set_editor_property("relative_location", unreal.Vector(0, 0, 7.5))
    frame.set_editor_property("relative_scale3d", unreal.Vector(3.0, 3.0, 0.15))
    frame.set_material(0, gold)
    surf = cdo.get_editor_property("surface")
    surf.set_editor_property("static_mesh", cyl)
    # 圆柱轴转到 Y：光面立在 XZ 平面，正反两面朝 ±Y
    surf.set_editor_property("relative_rotation", unreal.Rotator(90.0, 0.0, 0.0))
    surf.set_editor_property("relative_location", unreal.Vector(0, 0, 145))
    surf.set_editor_property("relative_scale3d", unreal.Vector(2.5, 2.5, 0.06))
    surf.set_material(0, mis["Blue"])
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    eal.save_loaded_asset(bp)
    log.append("BP_Portal 组件已配置")


def game_mode():
    gm_path = "/Game/ThirdPerson/Blueprints/BP_ThirdPersonGameMode"
    gm = unreal.load_asset(gm_path)
    gm_cdo = unreal.get_default_object(eal.load_blueprint_class(gm_path))
    hero = eal.load_blueprint_class("/Game/EssentialSwordShieldAnimationPack/Blueprint/BP_Hero_Sword")
    old = gm_cdo.get_editor_property("default_pawn_class")
    gm_cdo.set_editor_property("default_pawn_class", hero)
    unreal.BlueprintEditorLibrary.compile_blueprint(gm)
    eal.save_loaded_asset(gm)
    log.append("GameMode 默认 Pawn: %s -> %s" % (old.get_name() if old else None,
                                               unreal.get_default_object(eal.load_blueprint_class(gm_path)).get_editor_property("default_pawn_class").get_name()))


def dump_camp():
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    les.load_level("/Game/Maps/Camp/Lvl_Camp01")
    ss = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for a in ss.get_all_level_actors():
        cn = a.get_class().get_name()
        o, e = a.get_actor_bounds(False)
        if cn in ("StaticMeshActor",) and e.x * e.y < 200 * 200:
            continue
        log.append("CAMP %s | %s | loc=(%.0f,%.0f,%.0f) yaw=%.0f | bounds o=(%.0f,%.0f,%.0f) e=(%.0f,%.0f,%.0f)" % (
            a.get_actor_label(), cn, a.get_actor_location().x, a.get_actor_location().y, a.get_actor_location().z,
            a.get_actor_rotation().yaw, o.x, o.y, o.z, e.x, e.y, e.z))
        if "Hero" in cn:
            try:
                log.append("  auto_possess_player=%s" % a.get_editor_property("auto_possess_player"))
            except Exception as ex:
                log.append("  auto_possess err %s" % ex)


try:
    m = material()
    mis = instances(m)
    portal_bp(mis)
    game_mode()
    dump_camp()
    log.append("OK")
except Exception:
    log.append("FATAL " + traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
