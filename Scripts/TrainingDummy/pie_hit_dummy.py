# PIE 运行中执行：对木桩造成 37 点附加伤害，记录血量和飘字（BP_DamagePopUp）数量
import unreal, os
out = []
w = unreal.EditorLevelLibrary.get_game_world()
if not w:
    out.append("没有在 PIE")
else:
    actors = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.CombatCharacter)
    dummy = next((a for a in actors if a.get_class().get_name().startswith("BP_TrainingDummy")), None)
    hero = next((a for a in actors if a.get_class().get_name().startswith("BP_Hero")), None)
    def hp(a):
        d = a.get_editor_property("character_data_comp")
        return "%s/%s" % (d.get_current_hp(), d.get_max_hp())
    def popups():
        return len([a for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor) if "DamagePopUp" in a.get_class().get_name()])
    out.append("dummy=%s hero=%s" % (dummy, hero))
    if dummy:
        out.append("前 HP %s 飘字 %d 名字 %s" % (hp(dummy), popups(), dummy.get_editor_property("character_data_comp").get_editor_property("display_name")))
        dealt = unreal.CombatCalculator.apply_extra_damage(hero, dummy, -1, 37.0)
        out.append("造成 %s，后 HP %s 飘字 %d" % (dealt, hp(dummy), popups()))
open(os.path.join(unreal.Paths.project_saved_dir(), "PieHitDummy.txt"), "w", encoding="utf-8").write("\n".join(out))
