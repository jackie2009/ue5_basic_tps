# -*- coding: utf-8 -*-
import os, traceback, unreal
OUT = os.path.join(unreal.Paths.project_saved_dir(), "PieDiag.txt")
L = []
def t(label, fn):
    try: L.append("%s = %s" % (label, fn()))
    except Exception as e: L.append("%s ERROR %s" % (label, e))
world = unreal.EditorLevelLibrary.get_game_world()
hero = unreal.GameplayStatics.get_player_pawn(world, 0)
sub = unreal.SkillProgressionSubsystem.get_for_actor(hero)
sc = hero.get_component_by_class(unreal.SkillComponent)
for sid in (100005, 100006, 100004):
    t("%d unlocked" % sid, lambda: sub.is_skill_unlocked(sid))
    t("%d rage" % sid, lambda: hero.get_skill_rage_cost_by_id(sid))
    t("%d ready" % sid, lambda: sc.is_skill_ready(sid))
t("equipped", lambda: [sub.get_equipped_skill(i) for i in range(4)])
t("hero slots", lambda: hero.get_editor_property("equipped_skill_slots"))
t("can attack", lambda: hero.can_hero_attack())
t("rage overrides", lambda: hero.get_editor_property("skill_rage_cost_overrides"))
t("cls leap", lambda: unreal.load_class(None, "/Game/TableDataExtra/Skills/Warrior/BP_SKLG_LeapStrike.BP_SKLG_LeapStrike_C"))
t("cls whirl", lambda: unreal.load_class(None, "/Game/TableDataExtra/Skills/Warrior/BP_SKLG_Whirlwind.BP_SKLG_Whirlwind_C"))
t("tags", lambda: hero.get_component_by_class(unreal.CharacterDataComponent).get_editor_property("action_tags"))
t("use_skill 100005 direct", lambda: sc.use_skill(100005, 1, 1, None))
open(OUT, "w", encoding="utf-8").write("\n".join(L))
