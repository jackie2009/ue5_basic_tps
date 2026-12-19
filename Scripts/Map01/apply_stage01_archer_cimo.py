# -*- coding: utf-8 -*-
"""
第一关正式图 Lvl_Map01_01_Thornfall：
  - 三只骷髅寒术士换成骷髅弓箭手（形象/AI 用 BP_SkelArcher，数值沿用第一关寒术士 1113）
  - 侧翼、枢纽、前厅各加 1 只刺犬魔（数值按第二关 1125 缩到第一关）
可重复执行。在编辑器里：py "<本文件>"
结果写 Saved/Stage01ArcherCiMo.txt
"""
import csv, io, math, os, traceback
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "Stage01ArcherCiMo.txt")
LEVEL = "/Game/Maps/Map01/Lvl_Map01_01_Thornfall"
ARCHER_BP = "/Game/Enemies/SkeletonArmy/BP_SkelArcher"
CIMO_BP = "/Game/Enemies/CiMo/BP_CiMo"
ARCHER_ID = 1114
CIMO_ID = 1115
ARCHER_SCALE = 0.92
CIMO_SCALE = 1.0

# 刺犬魔：侧翼 / 枢纽 / 前厅各 1 只，避开现有怪和走廊口
CIMO_SPAWNS = [
    dict(label="Area1_Side_CiMo19", folder="Map01_Stage01/Area1_Side/Monsters", x=3000.0, y=-1300.0, face=(-300.0, -100.0)),
    dict(label="Area2_Hub_CiMo20", folder="Map01_Stage01/Area2_Hub/Monsters", x=1800.0, y=3600.0, face=(-300.0, -100.0)),
    dict(label="Area4_Tight_CiMo21", folder="Map01_Stage01/Area4_Tight/Monsters", x=5100.0, y=5300.0, face=(1800.0, 3200.0)),
]

log = []


def w(msg):
    log.append(msg)
    unreal.log("[Stage01ArcherCiMo] " + msg)


def yaw_to(x, y, tx, ty):
    return math.degrees(math.atan2(ty - y, tx - x))


def ground_z(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(
        world, unreal.Vector(x, y, 2000), unreal.Vector(x, y, -2000),
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    if not hit:
        return 0.0
    return hit.to_tuple()[4].z


def upsert_table():
    dfl = unreal.DataTableFunctionLibrary
    dt = unreal.load_asset("/Game/TableData/MonsterBaseVo")
    rdr = list(csv.reader(io.StringIO(dfl.export_data_table_to_csv_string(dt))))
    header, body = rdr[0], [r for r in rdr[1:] if r]
    col = {h: i for i, h in enumerate(header)}
    by_id = {int(r[col["ID"]]): r for r in body}

    def clone_from(src_id):
        src = by_id[src_id]
        row = list(src)
        return row

    def setv(row, key, value):
        row[col[key]] = str(value)

    # 弓箭手：战斗数值抄第一关寒术士，名字和远程距离按弓箭手
    mage = by_id[1113]
    archer = clone_from(1113)
    setv(archer, "ID", ARCHER_ID)
    archer[0] = str(ARCHER_ID)
    setv(archer, "Name", "骷髅弓箭手")
    setv(archer, "Lvl", mage[col["Lvl"]])
    setv(archer, "ViewRange", 15)
    setv(archer, "Exp", mage[col["Exp"]])
    setv(archer, "dropMoney", mage[col["dropMoney"]])
    setv(archer, "attackDistance", 1700)
    setv(archer, "dropID", 1110)
    # 生命/攻击/防御/暴击与寒术士相同，去掉冰伤
    setv(archer, "Attributes", "(34,0,9,12,5,0,5)")

    cimo = clone_from(1125)
    setv(cimo, "ID", CIMO_ID)
    cimo[0] = str(CIMO_ID)
    setv(cimo, "Name", "刺犬魔")
    setv(cimo, "Lvl", 7)
    setv(cimo, "ViewRange", 11)
    setv(cimo, "Exp", 130)
    setv(cimo, "dropMoney", 35)
    setv(cimo, "attackDistance", 300)
    setv(cimo, "dropID", 1110)
    setv(cimo, "Attributes", "(31,0,12,15,5,0,5)")

    for nr in (archer, cimo):
        iid = int(nr[col["ID"]])
        if iid in by_id:
            idx = body.index(by_id[iid])
            body[idx] = nr
        else:
            body.append(nr)
        by_id[iid] = nr
        w("表 %s %s Lvl%s HP/攻/防 %s 经验%s 金币%s drop%s" % (
            nr[col["ID"]], nr[col["Name"]], nr[col["Lvl"]], nr[col["Attributes"]],
            nr[col["Exp"]], nr[col["dropMoney"]], nr[col["dropID"]]))

    buf = io.StringIO()
    csv.writer(buf, lineterminator="\n").writerows([header] + body)
    ok = dfl.fill_data_table_from_csv_string(dt, buf.getvalue())
    unreal.EditorAssetLibrary.save_loaded_asset(dt, False)
    w("MonsterBaseVo fill=%s" % ok)


def place_level():
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    ass = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    les.load_level(LEVEL)
    world = ues.get_editor_world()
    archer_cls = unreal.EditorAssetLibrary.load_blueprint_class(ARCHER_BP)
    cimo_cls = unreal.EditorAssetLibrary.load_blueprint_class(CIMO_BP)

    replaced = 0
    for a in list(ass.get_all_level_actors()):
        if a.get_class().get_name() != "BP_SkelFrostMage_C":
            continue
        loc, rot = a.get_actor_location(), a.get_actor_rotation()
        label, folder = a.get_actor_label(), a.get_folder_path()
        gz = ground_z(world, loc.x, loc.y)
        z = gz + 96.0 * ARCHER_SCALE + 2.0
        new = ass.spawn_actor_from_class(archer_cls, unreal.Vector(loc.x, loc.y, z), rot)
        new.set_actor_scale3d(unreal.Vector(ARCHER_SCALE, ARCHER_SCALE, ARCHER_SCALE))
        new.set_editor_property("monster_base_id", ARCHER_ID)
        new_label = label.replace("_C", "_Archer") if "_C" in label else (label + "_Archer")
        new.set_actor_label(new_label)
        new.set_folder_path(folder)
        ass.destroy_actor(a)
        replaced += 1
        w("替换 %s -> %s id=%d at (%.1f, %.1f, %.1f)" % (label, new_label, ARCHER_ID, loc.x, loc.y, z))

    # 已有刺犬魔则先清掉再摆，保证可重复执行
    for a in list(ass.get_all_level_actors()):
        if a.get_class().get_name() == "BP_CiMo_C":
            w("移除旧刺犬魔 %s" % a.get_actor_label())
            ass.destroy_actor(a)

    spawned = 0
    for spec in CIMO_SPAWNS:
        gz = ground_z(world, spec["x"], spec["y"])
        z = gz + 72.0 * CIMO_SCALE + 2.0
        yaw = yaw_to(spec["x"], spec["y"], spec["face"][0], spec["face"][1])
        actor = ass.spawn_actor_from_class(
            cimo_cls, unreal.Vector(spec["x"], spec["y"], z), unreal.Rotator(0.0, 0.0, yaw))
        actor.set_actor_scale3d(unreal.Vector(CIMO_SCALE, CIMO_SCALE, CIMO_SCALE))
        actor.set_editor_property("monster_base_id", CIMO_ID)
        actor.set_actor_label(spec["label"])
        actor.set_folder_path(spec["folder"])
        spawned += 1
        w("放置 %s id=%d at (%.1f, %.1f, %.1f) yaw=%.1f" % (spec["label"], CIMO_ID, spec["x"], spec["y"], z, yaw))

    les.save_current_level()
    w("关卡已保存：替换法师 %d，放置刺犬魔 %d" % (replaced, spawned))


try:
    upsert_table()
    place_level()
    w("OK")
except Exception:
    w("FATAL " + traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
