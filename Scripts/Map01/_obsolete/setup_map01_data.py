# -*- coding: utf-8 -*-
"""
Map01 第一关数据准备（可重复执行）：
1. MonsterBaseVo 追加 / 覆盖两行：
   302 骷髅精兵（蓝名 = 精英阶级，走 Default 兜底掉落）
   301 腐朽骷髅王（紫名 #A335EE = Boss，不会被冻结；dropID 38 → Boss_SkeletonKing 掉落方案）
2. 新建 BP_SkeletonKing（继承 BP_SkeletonLight，MonsterBaseID = 301）
结果写到 Saved/Map01Setup.txt
"""
import unreal, json, os, traceback

OUT = os.path.join(unreal.Paths.project_saved_dir(), "Map01Setup.txt")
lines = []
def p(*a):
    lines.append(" ".join(str(x) for x in a))

DT_PATH = "/Game/TableData/MonsterBaseVo"
PARENT_BP = "/Game/Enemies/SkeletonLight/BP_SkeletonLight"
BOSS_DIR = "/Game/Enemies/SkeletonLight"
BOSS_NAME = "BP_SkeletonKing"

# Attributes：第 i 位 = 属性 i+1 → [HP, MP, 攻击下限, 攻击上限, 防御, (6), 暴击%, 格挡%]
# 参照：骷髅战士 31 = HP56 攻16-16 防8 Lvl7；英雄 1 级 = HP100 攻3-3 防4
NEW_ROWS = [
    {"ID": 302, "Name": "骷髅精兵", "bodyColor": "", "nameColor": "#0070DDFF", "PassiveFight": 0, "Appr": 31,
     "Sound": 960, "Lvl": 8, "ViewRange": 8, "Exp": 260, "avoidClosed": 0, "dropMoney": 180,
     "normalAttackSKill": 0, "attackDistance": 150, "skillIDs": [], "skillIDRnds": [100], "autoHeal": 0,
     "ignoreBuffs": [], "dropID": 0, "Attributes": [140, 0, 18, 24, 12, 0, 5, 0]},
    {"ID": 301, "Name": "腐朽骷髅王", "bodyColor": "", "nameColor": "#A335EEFF", "PassiveFight": 0, "Appr": 38,
     "Sound": 320, "Lvl": 10, "ViewRange": 11, "Exp": 1200, "avoidClosed": 0, "dropMoney": 600,
     "normalAttackSKill": 0, "attackDistance": 240, "skillIDs": [], "skillIDRnds": [100], "autoHeal": 0,
     "ignoreBuffs": [10, 29], "dropID": 38, "Attributes": [650, 0, 22, 30, 16, 0, 5, 0]},
]

OLD_NAMES = {1: "僵尸", 2: "迅猛魔", 3: "洞穴蜘蛛", 4: "犬尸", 5: "犬尸头目", 6: "厚皮者", 11: "哥布林战士",
             12: "哥布林勇士", 13: "哥布林弓箭手", 14: "哥布林头目", 21: "花纹蜘蛛", 22: "血蜘蛛", 23: "钢牙蜘蛛",
             24: "天狼蜘蛛", 25: "蜘蛛女王", 31: "骷髅战士", 32: "骷髅战士", 33: "骷髅勇士", 34: "骷髅弓箭手",
             35: "骷髅统领", 36: "骷髅勇士", 37: "骷髅弓箭勇士", 38: "骷髅王"}


def arr(v):
    return "(" + ",".join(str(x) for x in v) + ")" if v else ""


try:
    import csv, io
    dfl = unreal.DataTableFunctionLibrary
    dt = unreal.load_asset(DT_PATH)
    src = dfl.export_data_table_to_csv_string(dt)
    rdr = list(csv.reader(io.StringIO(src)))
    header, body = rdr[0], [r for r in rdr[1:] if r]
    col = {h: i for i, h in enumerate(header)}
    before = len(body)
    ids = {int(r[col["ID"]]): r for r in body}
    # 1) 恢复显示名（只改 Name 列，且只在 Name 仍等于行名时改）
    fixed = 0
    for i, r in ids.items():
        if i in OLD_NAMES and r[col["Name"]] == r[0]:
            r[col["Name"]] = OLD_NAMES[i]; fixed += 1
    p("恢复显示名", fixed, "行")
    # 2) 新增 / 覆盖 301 302
    for nr in NEW_ROWS:
        vals = dict(nr)
        for k in ("skillIDs", "skillIDRnds", "ignoreBuffs", "Attributes"):
            vals[k] = arr(vals[k])
        if nr["ID"] in ids:
            row = ids[nr["ID"]]; p("覆盖行", nr["ID"], nr["Name"])
        else:
            row = [""] * len(header); row[0] = str(nr["ID"]); body.append(row); p("新增行", nr["ID"], nr["Name"])
        for h, v in vals.items():
            row[col[h]] = str(v)
    buf = io.StringIO()
    w = csv.writer(buf, quoting=csv.QUOTE_MINIMAL, lineterminator="\n")
    w.writerow(header); w.writerows(body)
    ok = dfl.fill_data_table_from_csv_string(dt, buf.getvalue())
    after = dfl.export_data_table_to_csv_string(dt)
    p("fill csv:", ok, "行数", before, "->", len([l for l in after.splitlines()[1:] if l]))
    for l in after.splitlines():
        if l.split(",")[0] in ("16", "301", "302", "23") or l.startswith("---"):
            p("回读", l)
    unreal.EditorAssetLibrary.save_loaded_asset(dt, False)

    # Boss 蓝图
    bp_path = f"{BOSS_DIR}/{BOSS_NAME}"
    parent_cls = unreal.EditorAssetLibrary.load_blueprint_class(PARENT_BP)
    if unreal.EditorAssetLibrary.does_asset_exist(bp_path):
        bp = unreal.load_asset(bp_path)
        p("BP 已存在", bp_path)
    else:
        f = unreal.BlueprintFactory()
        f.set_editor_property("parent_class", parent_cls)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(BOSS_NAME, BOSS_DIR, unreal.Blueprint, f)
        p("BP 新建", bp)
    gen = unreal.EditorAssetLibrary.load_blueprint_class(bp_path)
    cdo = unreal.get_default_object(gen)
    cdo.set_editor_property("monster_base_id", 301)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    gen = unreal.EditorAssetLibrary.load_blueprint_class(bp_path)
    p("BP CDO MonsterBaseID =", unreal.get_default_object(gen).get_editor_property("monster_base_id"))
    unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
    p("OK")
except Exception:
    p("FATAL", traceback.format_exc())

open(OUT, "w", encoding="utf-8").write("\n".join(lines))
unreal.log("[Map01Setup] written " + OUT)
