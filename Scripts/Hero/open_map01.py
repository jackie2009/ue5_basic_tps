import unreal, os, traceback
out=[]
try:
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    out.append("before " + unreal.EditorLevelLibrary.get_editor_world().get_name())
    try:
        ok = les.load_level("/Game/Maps/Map01/Lvl_Map01_01", unsaved_changes_policy=unreal.LevelEditorUnsavedChangesPolicy.DISCARD)
    except Exception as e:
        out.append("policy arg err " + str(e))
        ok = les.load_level("/Game/Maps/Map01/Lvl_Map01_01")
    out.append(f"load_level={ok}")
    out.append("after " + unreal.EditorLevelLibrary.get_editor_world().get_name())
except Exception:
    out.append(traceback.format_exc())
open(os.path.join(unreal.Paths.project_saved_dir(), "OpenMap.txt"), "w").write("\n".join(out))
