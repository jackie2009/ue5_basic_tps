# -*- coding: utf-8 -*-
"""
第一章武器底材 → 现有 3 个武器模型（DA_WeaponVisuals.WeaponClassByItemID）。在 UE 编辑器里执行：py "<本文件>"

现在只有剑、斧、锤 3 个模型，按战斗类别对应：
  剑 / 刀：短剑 11071、弯刀 12071             → BP_Sword
  斧    ：手斧 11072                          → BP_Axe（模型是双手战斧，先顶着用）
  单手钝器：木棒 11073、铁头锤 12074、权杖 12076 → BP_Hammer
以后有了专属模型，在 DA_WeaponVisuals 里把对应 ID 改指向新蓝图即可。
结果写到 Saved/WeaponVisualsCh1.txt
"""
import unreal, os, traceback

OUT = os.path.join(unreal.Paths.project_saved_dir(), "WeaponVisualsCh1.txt")
DA_PATH = "/Game/Items/Weapons/_Common/DA_WeaponVisuals"
MAPPING = {"BP_Sword": [11071, 12071], "BP_Axe": [11072], "BP_Hammer": [11073, 12074, 12076]}
log = []

try:
    da = unreal.load_asset(DA_PATH)
    m = da.get_editor_property("weapon_class_by_item_id")
    # 复用表里已有条目的值（软引用），避免手动构造 TSoftClassPtr
    by_bp = {}
    for k in list(m.keys()):
        v = m[k]
        for bp in MAPPING:
            if bp + "." in str(v) or (bp + "_C") in str(v) or str(v).endswith(bp):
                by_bp.setdefault(bp, v)
        log.append("已有 %s → %s" % (k, v))
    for bp, ids in MAPPING.items():
        if bp not in by_bp:
            log.append("❌ 表里没有指向 %s 的条目，无法复用，请在 DA_WeaponVisuals 里手动添加 %s" % (bp, ids))
            continue
        for i in ids:
            m[i] = by_bp[bp]
            log.append("设置 %d → %s" % (i, by_bp[bp]))
    da.set_editor_property("weapon_class_by_item_id", m)
    unreal.EditorAssetLibrary.save_loaded_asset(da, False)
    m2 = da.get_editor_property("weapon_class_by_item_id")
    for bp, ids in MAPPING.items():
        for i in ids:
            log.append("回读 %d → %s" % (i, m2[i] if i in m2 else "缺失"))
    log.append("OK")
except Exception:
    log.append("FATAL " + traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
