# -*- coding: utf-8 -*-
"""
第一章（骷髅山谷）需要在 UE 编辑器里执行的三步，一次跑完：py "<本文件>"
  1. Scripts/Map01/series_skeleton_valley.py   怪物表：小怪 dropID 改成 1110 / 1120 / 1130（按关掉落）
  2. Scripts/Map01/sync_monsters_from_layout.py 关卡：1-1、1-2 的 Boss 前厅各把一只怪换成盾卫 B
  3. Scripts/Items/apply_weapon_visuals_ch1.py  DA_WeaponVisuals：第一章 6 把武器对应到剑 / 斧 / 锤模型
各步结果分别看 Saved/Map01Series.txt、Saved/Map01SyncMonsters.txt、Saved/WeaponVisualsCh1.txt
"""
import os, unreal

ROOT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts")
for rel in ("Map01/series_skeleton_valley.py", "Map01/sync_monsters_from_layout.py", "Items/apply_weapon_visuals_ch1.py"):
    p = os.path.join(ROOT, rel)
    unreal.log("[Ch1] 执行 " + p)
    g = {"__file__": p, "__name__": "__main__"}
    exec(compile(open(p, encoding="utf-8").read(), p, "exec"), g)
unreal.log("[Ch1] 完成")
