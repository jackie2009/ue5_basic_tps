PORTAL_TARGET = ""  # 战斗关卡里只有一个“返回营地”门
import os, unreal
p = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts", "Portal", "pie_go.py")
exec(compile(open(p, encoding="utf-8").read(), p, "exec"))
