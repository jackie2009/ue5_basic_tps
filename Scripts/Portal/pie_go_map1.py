PORTAL_TARGET = "Lvl_Map01_01"
import os, unreal
p = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts", "Portal", "pie_go.py")
exec(compile(open(p, encoding="utf-8").read(), p, "exec"))
