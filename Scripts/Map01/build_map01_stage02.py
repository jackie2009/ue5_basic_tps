# -*- coding: utf-8 -*-
# 生成 / 重建骷髅山谷第 2 关：/Game/Maps/Map01/Lvl_Map01_02（布局来自 Map01_Stage02_Layout.json）
import os, unreal
MAP01_STAGE = 2
MAP01_DIR = (os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else
             os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts", "Map01"))
_p = os.path.join(MAP01_DIR, "build_stage.py")
exec(compile(open(_p, encoding="utf-8").read(), _p, "exec"))
