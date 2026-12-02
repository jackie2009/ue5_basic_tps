# -*- coding: utf-8 -*-
"""生成跳斩 / 旋风斩资产：py "<本文件>"，结果写 Saved/WarriorSkillBuild.txt（生成器自己写），异常写 Saved/WarriorSkillBuildPy.txt"""
import os, traceback, unreal
out = os.path.join(unreal.Paths.project_saved_dir(), "WarriorSkillBuildPy.txt")
try:
    names = [n for n in dir(unreal) if "Warrior" in n]
    ok = unreal.WarriorSkillAssetBuilder.build_leap_and_whirlwind_assets()
    msg = "names=%s result=%s" % (names, ok)
except Exception:
    msg = "ERROR " + traceback.format_exc() + "\nnames=%s" % [n for n in dir(unreal) if "Warrior" in n or "SkillAsset" in n]
open(out, "w", encoding="utf-8").write(msg)
