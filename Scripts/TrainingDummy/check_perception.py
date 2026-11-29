import unreal, os
out=[]
out.append("class default auto_activate=%s" % unreal.get_default_object(unreal.AIPerceptionComponent).get_editor_property("auto_activate"))
out.append("dirty: %s" % [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()])
open(os.path.join(unreal.Paths.project_saved_dir(), "PerceptionCheck.txt"), "w").write("\n".join(out))
