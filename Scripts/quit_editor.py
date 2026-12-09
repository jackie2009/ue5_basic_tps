import os, unreal
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
open(os.path.join(unreal.Paths.project_saved_dir(), "QuitMarker.txt"), "w").write("quit requested")
unreal.SystemLibrary.quit_editor()
