import unreal
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
d = next(a for a in eas.get_all_level_actors() if a.get_class().get_name().startswith("BP_TrainingDummy"))
t = d.get_actor_location()
cam = t + unreal.Vector(-280, -180, 60)
rot = unreal.MathLibrary.find_look_at_rotation(cam, t + unreal.Vector(0, 0, 10))
unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, rot)
eas.set_selected_level_actors([d])
