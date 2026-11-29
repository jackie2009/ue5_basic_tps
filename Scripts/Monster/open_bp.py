# 打开 Saved/OpenBP.txt 里写的蓝图编辑器（每行一个资源路径）
import unreal, os
p = os.path.join(unreal.Paths.project_saved_dir(), "OpenBP.txt")
paths = [l.strip() for l in open(p, encoding="utf-8") if l.strip()]
assets = [unreal.load_asset(x) for x in paths]
unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([a for a in assets if a])
