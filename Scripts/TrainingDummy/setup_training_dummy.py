# -*- coding: utf-8 -*-
"""
训练木桩（可重复执行）——和骷髅一样：怪物表一行数据 + 一个继承 MonsterCharacter 的蓝图，不加 C++ 类。
0. 素材：Medieval Props Vol.3（YI_BanditCamp）里只拷进来了木桩网格及其材质、贴图（42 个文件），
   这里把 /Game/YI_BanditCamp 整体移到 /Game/Enemies/TrainingDummy/Art（引擎自动修正引用），再清掉重定向器和空目录
1. MonsterBaseVo 追加 / 覆盖 900 训练木桩：HP 999，攻击 0，防御 0，Lvl 1，不掉钱
2. 蓝图 /Game/Enemies/TrainingDummy/BP_TrainingDummy（父类 MonsterCharacter，MonsterBaseID = 900）
   - 不生成 AI 控制器（不追击、不攻击），没控制器也受重力；关闭掉落
   - 网格 SM_BC_Training_Dummy 挂在胶囊下，胶囊按网格大小调整，网格底部对齐地面；碰撞 CharacterMesh（同骷髅网格）
结果写到 Saved/TrainingDummySetup.txt
执行：编辑器底部 Cmd 输入  py "/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Scripts/TrainingDummy/setup_training_dummy.py"
"""
import unreal, os, traceback, csv, io

OUT = os.path.join(unreal.Paths.project_saved_dir(), "TrainingDummySetup.txt")
lines = []
def p(*a):
    lines.append(" ".join(str(x) for x in a))

DT_PATH = "/Game/TableData/MonsterBaseVo"
SRC_DIR = "/Game/YI_BanditCamp"
DIR = "/Game/Enemies/TrainingDummy"
ART_DIR = DIR + "/Art"
MESH_PATH = ART_DIR + "/Meshes/Training_Dummy/SM_BC_Training_Dummy"
BP_NAME = "BP_TrainingDummy"
DUMMY_ID = 900

# Attributes：第 i 位 = 属性 i+1 → [HP, MP, 攻击下限, 攻击上限, 防御, (6), 暴击%, 格挡%]
ROW = {"ID": DUMMY_ID, "Name": "训练木桩", "bodyColor": "", "nameColor": "#FFFFFFFF", "PassiveFight": 1, "Appr": 0,
       "Sound": 0, "Lvl": 1, "ViewRange": 0, "Exp": 0, "avoidClosed": 0, "dropMoney": 0,
       "normalAttackSKill": 0, "attackDistance": 0, "skillIDs": [], "skillIDRnds": [], "autoHeal": 0,
       "ignoreBuffs": [], "dropID": 0, "Attributes": [999, 0, 0, 0, 0, 0, 0, 0]}

EAL = unreal.EditorAssetLibrary


def move_art():
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    reg.scan_paths_synchronous([SRC_DIR, ART_DIR], True)
    if not EAL.does_directory_exist(SRC_DIR) or not EAL.list_assets(SRC_DIR, True, False):
        p("素材已在", ART_DIR, "：", EAL.does_asset_exist(MESH_PATH))
        return
    ok = EAL.rename_directory(SRC_DIR, ART_DIR)
    p("移动素材", SRC_DIR, "->", ART_DIR, ok)
    redirectors = []
    for path in EAL.list_assets(SRC_DIR, True, False):
        obj = unreal.load_asset(path)
        if isinstance(obj, unreal.ObjectRedirector):
            redirectors.append(obj)
    if redirectors:
        unreal.AssetToolsHelpers.get_asset_tools().fixup_referencers(redirectors)
        p("修正重定向器", len(redirectors))
    EAL.save_directory(ART_DIR, False, True)
    if EAL.does_directory_exist(SRC_DIR):
        p("删除旧目录", EAL.delete_directory(SRC_DIR))


def ensure_row():
    dfl = unreal.DataTableFunctionLibrary
    dt = unreal.load_asset(DT_PATH)
    src = dfl.export_data_table_to_csv_string(dt)
    rdr = list(csv.reader(io.StringIO(src)))
    header, body = rdr[0], [r for r in rdr[1:] if r]
    col = {h: i for i, h in enumerate(header)}
    ids = {int(r[col["ID"]]): r for r in body}
    vals = dict(ROW)
    for k in ("skillIDs", "skillIDRnds", "ignoreBuffs", "Attributes"):
        vals[k] = "(" + ",".join(str(x) for x in vals[k]) + ")" if vals[k] else ""
    if DUMMY_ID in ids:
        row = ids[DUMMY_ID]; p("覆盖行", DUMMY_ID)
    else:
        row = [""] * len(header); row[0] = str(DUMMY_ID); body.append(row); p("新增行", DUMMY_ID)
    for h, v in vals.items():
        row[col[h]] = str(v)
    buf = io.StringIO()
    w = csv.writer(buf, quoting=csv.QUOTE_MINIMAL, lineterminator="\n")
    w.writerow(header); w.writerows(body)
    p("MonsterBaseVo 写入:", dfl.fill_data_table_from_csv_string(dt, buf.getvalue()))
    for l in dfl.export_data_table_to_csv_string(dt).splitlines():
        if l.split(",")[0] == str(DUMMY_ID):
            p("回读", l)
    EAL.save_loaded_asset(dt, False)


def build_bp():
    mesh = unreal.load_asset(MESH_PATH)
    if not mesh:
        raise RuntimeError("找不到木桩网格 " + MESH_PATH)
    bounds = mesh.get_bounds()
    origin, extent = bounds.origin, bounds.box_extent
    half = max(60.0, extent.z)
    radius = min(max(25.0, min(extent.x, extent.y)), 50.0)
    mesh_z = -half - (origin.z - extent.z)   # 网格底部对齐胶囊底部（地面）
    p("网格 bounds origin", origin, "extent", extent, "→ 胶囊 r", radius, "半高", half, "网格 z", mesh_z)

    bp_path = f"{DIR}/{BP_NAME}"
    if EAL.does_asset_exist(bp_path):
        bp = unreal.load_asset(bp_path)
        p("BP 已存在，只更新默认值", bp_path)
    else:
        f = unreal.BlueprintFactory()
        f.set_editor_property("parent_class", unreal.MonsterCharacter)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(BP_NAME, DIR, unreal.Blueprint, f)
        p("BP 新建", bp_path)

    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    handles = sds.k2_gather_subobject_data_for_blueprint(bp)
    obj_of = lambda h: lib.get_object(lib.get_data(h))
    comp = None
    for h in handles:
        o = obj_of(h)
        if isinstance(o, unreal.StaticMeshComponent) and "DummyMesh" in o.get_name():
            comp = o
    if comp is None:
        capsule_h = next(h for h in handles if isinstance(obj_of(h), unreal.CapsuleComponent))
        params = unreal.AddNewSubobjectParams(parent_handle=capsule_h, new_class=unreal.StaticMeshComponent, blueprint_context=bp)
        h, fail = sds.add_new_subobject(params)
        if not lib.is_handle_valid(h):
            raise RuntimeError("添加网格组件失败: " + str(fail))
        sds.rename_subobject(h, unreal.Text("DummyMesh"))
        comp = obj_of(h)
        p("添加组件 DummyMesh")
    comp.set_editor_property("static_mesh", mesh)
    comp.set_editor_property("relative_location", unreal.Vector(-origin.x, -origin.y, mesh_z))
    comp.set_collision_profile_name("CharacterMesh")
    comp.set_editor_property("can_ever_affect_navigation", False)

    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(EAL.load_blueprint_class(bp_path))
    cdo.set_editor_property("monster_base_id", DUMMY_ID)
    cdo.set_editor_property("auto_possess_ai", unreal.AutoPossessAI.DISABLED)
    cdo.set_editor_property("ai_controller_class", None)
    cap = cdo.get_editor_property("capsule_component")
    cap.set_editor_property("capsule_radius", radius)
    cap.set_editor_property("capsule_half_height", half)
    cdo.get_editor_property("character_movement").set_editor_property("run_physics_with_no_controller", True)
    cdo.get_editor_property("loot_drop_comp").set_editor_property("enable_drop", False)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(EAL.load_blueprint_class(bp_path))
    p("CDO MonsterBaseID =", cdo.get_editor_property("monster_base_id"),
      "AutoPossessAI =", cdo.get_editor_property("auto_possess_ai"),
      "AIController =", cdo.get_editor_property("ai_controller_class"),
      "掉落 =", cdo.get_editor_property("loot_drop_comp").get_editor_property("enable_drop"),
      "胶囊 =", cdo.get_editor_property("capsule_component").get_editor_property("capsule_radius"),
      cdo.get_editor_property("capsule_component").get_editor_property("capsule_half_height"))
    EAL.save_loaded_asset(bp, False)


try:
    move_art()
    ensure_row()
    build_bp()
    p("OK")
except Exception:
    p("FATAL", traceback.format_exc())

open(OUT, "w", encoding="utf-8").write("\n".join(lines))
unreal.log("[TrainingDummySetup] written " + OUT)
