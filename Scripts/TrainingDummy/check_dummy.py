import unreal, os
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
out = ["world %s" % w.get_path_name()]
for a in eas.get_all_level_actors():
    n = a.get_class().get_name()
    if "Dummy" in n or "Hero" in n:
        out.append("%s | %s | %s | folder=%s" % (a.get_actor_label(), n, a.get_actor_location(), a.get_folder_path()))
out.append("total %d" % len(eas.get_all_level_actors()))
open(os.path.join(unreal.Paths.project_saved_dir(), "TrainingDummyCheck.txt"), "w", encoding="utf-8").write("\n".join(out))
