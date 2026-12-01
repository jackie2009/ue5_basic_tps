# -*- coding: utf-8 -*-
"""英雄基础属性 + 普通攻击固定伤害：py "<本文件>"，结果写 Saved/BalanceApply.txt
  RoleLevelBaseVo 1001（英雄没有等级，永远用这一行）：HP150 体力200 攻7-8 防4
  （技能表的 Power 列已删除，技能倍率 / 固定伤害改在 SKLG 蓝图上配，这里不再改技能表）
"""
import os, csv, io, traceback, unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "BalanceApply.txt")
log = []
dfl = unreal.DataTableFunctionLibrary

def patch(path, key_col, changes):
    dt = unreal.load_asset(path)
    rdr = list(csv.reader(io.StringIO(dfl.export_data_table_to_csv_string(dt))))
    header, body = rdr[0], [r for r in rdr[1:] if r]
    col = {h: i for i, h in enumerate(header)}
    n = 0
    for r in body:
        k = r[col[key_col]]
        if k in changes:
            for h, v in changes[k].items():
                log.append("%s %s.%s: %s -> %s" % (path.split("/")[-1], k, h, r[col[h]], v))
                r[col[h]] = v
            n += 1
    buf = io.StringIO()
    csv.writer(buf, lineterminator="\n").writerows([header] + body)
    ok = dfl.fill_data_table_from_csv_string(dt, buf.getvalue())
    after = [l for l in dfl.export_data_table_to_csv_string(dt).splitlines()[1:] if l]
    log.append("%s fill=%s 改 %d 行，行数 %d -> %d" % (path, ok, n, len(body), len(after)))
    for l in after:
        if any(('"%s"' % k) in l for k in changes):
            log.append("  回读 " + l[:200])
    unreal.EditorAssetLibrary.save_loaded_asset(dt, False)

try:
    patch("/Game/TableData/RoleLevelBaseVo", "ID", {"1001": {"Attributes": "(150,200,7,8,4,0,0,0)"}})
    log.append("OK")
except Exception:
    log.append("FATAL " + traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
