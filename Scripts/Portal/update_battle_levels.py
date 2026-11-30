# -*- coding: utf-8 -*-
# 骷髅山谷两关：删掉摆放的英雄（改由 GameMode 在 PlayerStart 生成）+ 出生点身后放“返回营地”传送门。不动几何和怪。
import os, unreal
D = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts", "Map01")
p = os.path.join(D, "build_stage.py")
code = compile(open(p, encoding="utf-8").read(), p, "exec")
for st in (1, 2):
    exec(code, {"MAP01_STAGE": st, "MAP01_DIR": D, "MAP01_PORTAL_ONLY": True, "__name__": "__main__"})
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Maps/Camp/Lvl_Camp01")
