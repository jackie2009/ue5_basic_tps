import os, unreal
world = unreal.EditorLevelLibrary.get_game_world()
hero = unreal.GameplayStatics.get_player_pawn(world, 0)
anim = hero.mesh.get_anim_instance(); m = anim.get_current_active_montage()
cdo = unreal.get_default_object(hero.get_class())
s = "mesh yaw now %.1f, CDO mesh yaw %.1f, montage %s, stamina %d" % (hero.mesh.get_editor_property("relative_rotation").yaw,
    cdo.mesh.get_editor_property("relative_rotation").yaw, m.get_name() if m else "-", hero.get_component_by_class(unreal.CharacterDataComponent).get_current_mp())
open(os.path.join(unreal.Paths.project_saved_dir(), "PieState.txt"), "w", encoding="utf-8").write(s)
