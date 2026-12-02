import os, unreal
cls = unreal.EditorAssetLibrary.load_blueprint_class("/Game/EssentialSwordShieldAnimationPack/Blueprint/BP_Hero_Sword")
cdo = unreal.get_default_object(cls)
s = "CDO mesh rel rot %s" % cdo.mesh.get_editor_property("relative_rotation")
for a in unreal.EditorLevelLibrary.get_all_level_actors():
    if "Hero" in a.get_class().get_name():
        s += "\n%s mesh rel rot %s" % (a.get_name(), a.mesh.get_editor_property("relative_rotation"))
open(os.path.join(unreal.Paths.project_saved_dir(), "MeshYaw.txt"), "w", encoding="utf-8").write(s)
