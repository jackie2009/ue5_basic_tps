# -*- coding: utf-8 -*-
"""技能表 Power 列删除后的收尾：py "<本文件>"，结果写 Saved/SklgDamageDefaults.txt
原则：普通攻击 = 100% + 0，伤害只来自角色属性（英雄看角色等级表 + 装备，怪物看怪物表攻击力），怪物表就是怪的真实强度；
      只有特殊技能才在 SKLG 类默认值里填“技能倍率% / 技能固定伤害”。
  1. 狼普攻 200003 原来靠技能表 Power (100,12) 多 12 点：把 12 加进狼的怪物表攻击力（下限、上限各 +12），SKLG 保持 100% + 0
  2. 重新保存技能表，资产里去掉已删除的 Power 列
"""
import os, csv, io, traceback, unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "SklgDamageDefaults.txt")
log = []
WOLF_EXTRA = 12
ATK_L, ATK_H = 3, 4  # 属性 ID（数组下标 = ID - 1）
dfl = unreal.DataTableFunctionLibrary
try:
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    wolf_ids = set()
    for d in reg.get_assets_by_path("/Game", recursive=True):
        n = str(d.asset_name)
        if n.startswith("BP_Wolf") and str(d.asset_class_path.asset_name) == "Blueprint":
            cls = unreal.EditorAssetLibrary.load_blueprint_class(str(d.package_name))
            mid = unreal.get_default_object(cls).get_editor_property("monster_base_id")
            log.append("%s monster_base_id=%s" % (d.package_name, mid))
            if mid: wolf_ids.add(str(mid))
    dt = unreal.load_asset("/Game/TableData/MonsterBaseVo")
    rdr = list(csv.reader(io.StringIO(dfl.export_data_table_to_csv_string(dt))))
    header, body = rdr[0], [r for r in rdr[1:] if r]
    col = {h: i for i, h in enumerate(header)}
    for r in body:
        if r[col["ID"]] in wolf_ids:
            a = [int(x) for x in r[col["Attributes"]].strip("()").split(",") if x.strip()]
            old = list(a)
            a[ATK_L - 1] += WOLF_EXTRA; a[ATK_H - 1] += WOLF_EXTRA
            r[col["Attributes"]] = "(" + ",".join(map(str, a)) + ")"
            log.append("怪物 %s %s 攻击 %d-%d → %d-%d" % (r[col["ID"]], r[col["Name"]], old[2], old[3], a[2], a[3]))
    if wolf_ids:
        buf = io.StringIO(); csv.writer(buf, lineterminator="\n").writerows([header] + body)
        log.append("MonsterBaseVo fill=%s" % dfl.fill_data_table_from_csv_string(dt, buf.getvalue()))
        unreal.EditorAssetLibrary.save_loaded_asset(dt, False)
    sk = unreal.load_asset("/Game/TableData/SkillBaseVo")
    log.append("SkillBaseVo 列: " + dfl.export_data_table_to_csv_string(sk).splitlines()[0])
    unreal.EditorAssetLibrary.save_loaded_asset(sk, False)
    log.append("OK")
except Exception:
    log.append("FATAL " + traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
