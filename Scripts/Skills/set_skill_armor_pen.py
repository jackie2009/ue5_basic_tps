# -*- coding: utf-8 -*-
"""
给技能逻辑蓝图配“技能破甲%”（USkillLogicBase.ArmorPenetrationPercent，2026-12-10）：
跳斩 100010 → 60，重击 100004 → 40，盾牌冲锋 100001 → 40。
按技能表 SkillBaseVo 里这一行配的技能逻辑类去找蓝图，写类默认值后保存。可重复执行。结果写 Saved/SkillArmorPen.txt
"""
import unreal, os, csv, io, traceback

OUT = os.path.join(unreal.Paths.project_saved_dir(), "SkillArmorPen.txt")
TARGETS = {100010: 60, 100004: 40, 100001: 40}
log = []
try:
    dt = unreal.load_asset("/Game/TableData/SkillBaseVo")
    rows = list(csv.reader(io.StringIO(unreal.DataTableFunctionLibrary.export_data_table_to_csv_string(dt))))
    header = rows[0]
    col = {h: i for i, h in enumerate(header)}
    for r in rows[1:]:
        if len(r) <= col["skillVisualDataID"] or not r[col["ID"]].strip().isdigit():
            continue
        sid = int(r[col["ID"]])
        if sid not in TARGETS:
            continue
        name = r[col["MagName"]].strip()
        # skillVisualDataID = 技能逻辑蓝图相对 /Game/TableDataExtra/Skills/ 的路径
        rel = r[col["skillVisualDataID"]].strip()
        asset = rel.split("/")[-1]
        bp_path = "/Game/TableDataExtra/Skills/%s" % rel
        cls = unreal.load_class(None, "%s.%s_C" % (bp_path, asset))
        if not cls:
            log.append("%d %s: 加载失败 %s" % (sid, name, bp_path))
            continue
        cdo = unreal.get_default_object(cls)
        old = cdo.get_editor_property("armor_penetration_percent")
        cdo.set_editor_property("armor_penetration_percent", TARGETS[sid])
        unreal.EditorAssetLibrary.save_asset(bp_path, only_if_is_dirty=False)
        log.append("%d %s: %s  技能破甲 %s -> %d" % (sid, name, bp_path, old, TARGETS[sid]))
    missing = set(TARGETS) - set(int(l.split()[0]) for l in log if l[:1].isdigit())
    if missing:
        log.append("表里没找到: %s" % sorted(missing))
except Exception:
    log.append(traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log) + "\n")
"\n".join(log)
