"""Create /Game/Enemies/BP_MonsterBase (inheriting AMonsterCharacter) and reparent
BP_Wolf, BP_SkeletonLight (-> BP_SkeletonKing), and BP_TrainingDummy to BP_MonsterBase.

Run with Unreal Editor closed:
"/Volumes/SSD_UE_Game/soft/EpicGames/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd" \
  "/Volumes/SSD_UE_Game/projects/ue5_basic_tps/basic_tps.uproject" \
  -run=pythonscript -script="/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Scripts/setup_monster_base.py" \
  -EnablePlugins=PythonScriptPlugin -unattended -nop4 -nosplash -NullRHI
"""
import os
import shutil
import unreal

MONSTER_BASE_PATH = "/Game/Enemies/BP_MonsterBase"
WOLF_PATH = "/Game/AnimalsWolf/Blueprints/BP_Wolf"
SKEL_LIGHT_PATH = "/Game/Enemies/SkeletonLight/BP_SkeletonLight"
SKEL_KING_PATH = "/Game/Enemies/SkeletonLight/BP_SkeletonKing"
DUMMY_PATH = "/Game/Enemies/TrainingDummy/BP_TrainingDummy"

BTTASK_PATHS = [
    "/Game/AnimalsWolf/Blueprints/BTTask_Attack",
    "/Game/AnimalsWolf/Blueprints/BTTask_ResetIdlePos",
    "/Game/Enemies/SkeletonLight/BTTask_SkeletonLightAttack",
    "/Game/Enemies/SkeletonLight/BTTask_SkeletonLightResetIdlePos",
]


def backup_assets():
    backup_dir = os.path.join(unreal.Paths.project_saved_dir(), "MonsterBaseBackup")
    os.makedirs(backup_dir, exist_ok=True)
    rel_paths = [
        "AnimalsWolf/Blueprints/BP_Wolf.uasset",
        "AnimalsWolf/Blueprints/BTTask_Attack.uasset",
        "AnimalsWolf/Blueprints/BTTask_ResetIdlePos.uasset",
        "Enemies/SkeletonLight/BP_SkeletonLight.uasset",
        "Enemies/SkeletonLight/BP_SkeletonKing.uasset",
        "Enemies/SkeletonLight/BTTask_SkeletonLightAttack.uasset",
        "Enemies/SkeletonLight/BTTask_SkeletonLightResetIdlePos.uasset",
        "Enemies/TrainingDummy/BP_TrainingDummy.uasset",
    ]
    for rel in rel_paths:
        src = os.path.join(unreal.Paths.project_content_dir(), rel)
        dst = os.path.join(backup_dir, os.path.basename(rel) + ".before")
        if os.path.exists(src) and not os.path.exists(dst):
            shutil.copy2(src, dst)


def load_req(path):
    obj = unreal.load_asset(path)
    assert obj is not None, f"Failed to load asset: {path}"
    return obj


def compile_and_save(bp, label):
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert bp.generated_class() is not None, f"Failed to compile {label}"
    assert unreal.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False), f"Failed to save {label}"
    unreal.log_warning(f"[MonsterBase] Compiled & saved: {label}")


def main():
    backup_assets()

    # 1. Create /Game/Enemies/BP_MonsterBase by duplicating BP_SkeletonLight (preserves BP_DamagePopUp, NewHUD, AIPerception!)
    if unreal.EditorAssetLibrary.does_asset_exist(MONSTER_BASE_PATH):
        unreal.EditorAssetLibrary.delete_asset(MONSTER_BASE_PATH)

    assert unreal.EditorAssetLibrary.duplicate_asset(SKEL_LIGHT_PATH, MONSTER_BASE_PATH), (
        f"Failed to duplicate {SKEL_LIGHT_PATH} -> {MONSTER_BASE_PATH}"
    )
    base_bp = load_req(MONSTER_BASE_PATH)
    assert unreal.MonsterCharacter.prune_monster_base_blueprint(base_bp), "PruneMonsterBaseBlueprint failed"

    # Clear skeleton-specific mesh/anim/AI/ID defaults on BP_MonsterBase so it's a clean base class
    unreal.BlueprintEditorLibrary.compile_blueprint(base_bp)
    base_cdo = unreal.get_default_object(base_bp.generated_class())
    base_cdo.set_editor_property("monster_base_id", 0)
    base_cdo.set_editor_property("ai_controller_class", None)
    base_cdo.set_editor_property("attack_skill_id", 0)
    base_cdo.set_editor_property("hit_montage", None)
    base_cdo.set_editor_property("death_montage", None)
    base_cdo.set_editor_property("hit_sound", None)
    base_cdo.set_editor_property("death_sound", None)
    base_cdo.set_editor_property("enable_ragdoll_on_death", True)
    base_cdo.set_editor_property("drop_weapons_on_death", False)
    base_cdo.set_editor_property("enable_aggro_on_hurt", True)
    if base_cdo.mesh:
        base_cdo.mesh.set_skeletal_mesh_asset(None)
        base_cdo.mesh.set_anim_instance_class(None)
    compile_and_save(base_bp, MONSTER_BASE_PATH)
    base_gen_cls = base_bp.generated_class()

    # 2. Reparent & clean BP_Wolf -> BP_MonsterBase
    wolf_bp = load_req(WOLF_PATH)
    wolf_bp.modify()
    unreal.BlueprintEditorLibrary.reparent_blueprint(wolf_bp, base_gen_cls)
    assert unreal.MonsterCharacter.cleanup_monster_child_blueprint(wolf_bp), "Cleanup BP_Wolf failed"
    unreal.BlueprintEditorLibrary.compile_blueprint(wolf_bp)
    wolf_cdo = unreal.get_default_object(wolf_bp.generated_class())
    wolf_cdo.set_editor_property("attack_skill_id", 200003)
    wolf_cdo.set_editor_property("hit_montage", load_req("/Game/AnimalsWolf/Meshes/Animations/Hit_Stand_L01_Montage"))
    wolf_cdo.set_editor_property("death_montage", load_req("/Game/AnimalsWolf/Meshes/Animations/Death_Stand_L01_Montage"))
    wolf_cdo.set_editor_property("hit_sound", load_req("/Game/AnimalsWolf/Audio/Cues/Hit_02_Cue"))
    wolf_cdo.set_editor_property("death_sound", load_req("/Game/AnimalsWolf/Audio/Wavs/Death_01"))
    wolf_cdo.set_editor_property("enable_ragdoll_on_death", True)
    wolf_cdo.set_editor_property("drop_weapons_on_death", False)
    wolf_cdo.set_editor_property("enable_aggro_on_hurt", True)
    compile_and_save(wolf_bp, WOLF_PATH)

    # 3. Reparent & clean BP_SkeletonLight -> BP_MonsterBase
    skel_bp = load_req(SKEL_LIGHT_PATH)
    skel_bp.modify()
    unreal.BlueprintEditorLibrary.reparent_blueprint(skel_bp, base_gen_cls)
    assert unreal.MonsterCharacter.cleanup_monster_child_blueprint(skel_bp), "Cleanup BP_SkeletonLight failed"
    unreal.BlueprintEditorLibrary.compile_blueprint(skel_bp)
    skel_cdo = unreal.get_default_object(skel_bp.generated_class())
    skel_cdo.set_editor_property("monster_base_id", 31)
    skel_cdo.set_editor_property("attack_skill_id", 200009)
    skel_cdo.set_editor_property("hit_montage", load_req("/Game/Enemies/SkeletonLight/AM_SkeletonLight_Hit"))
    skel_cdo.set_editor_property("death_montage", load_req("/Game/Enemies/SkeletonLight/AM_SkeletonLight_Death"))
    skel_cdo.set_editor_property("hit_sound", load_req("/Game/Audio/Impact/SurfaceImpactBase_Hit2"))
    skel_cdo.set_editor_property("death_sound", load_req("/Game/Audio/Impact/SurfaceImpactBase_Hit2"))
    skel_cdo.set_editor_property("enable_ragdoll_on_death", True)
    skel_cdo.set_editor_property("drop_weapons_on_death", True)
    skel_cdo.set_editor_property("enable_aggro_on_hurt", True)
    compile_and_save(skel_bp, SKEL_LIGHT_PATH)

    # 4. Recompile & save BP_SkeletonKing (stays child of BP_SkeletonLight -> BP_MonsterBase)
    king_bp = load_req(SKEL_KING_PATH)
    compile_and_save(king_bp, SKEL_KING_PATH)

    # 5. Reparent BP_TrainingDummy directly to BP_MonsterBase (no longer inherits SkeletonLight!)
    dummy_bp = load_req(DUMMY_PATH)
    dummy_bp.modify()
    unreal.BlueprintEditorLibrary.reparent_blueprint(dummy_bp, base_gen_cls)
    unreal.BlueprintEditorLibrary.compile_blueprint(dummy_bp)
    dummy_cdo = unreal.get_default_object(dummy_bp.generated_class())
    dummy_cdo.set_editor_property("monster_base_id", 900)
    dummy_cdo.set_editor_property("ai_controller_class", None)
    dummy_cdo.set_editor_property("attack_skill_id", 0)
    dummy_cdo.set_editor_property("hit_montage", None)
    dummy_cdo.set_editor_property("death_montage", None)
    dummy_cdo.set_editor_property("hit_sound", load_req("/Game/Audio/Impact/SurfaceImpactBase_Hit2"))
    dummy_cdo.set_editor_property("death_sound", None)
    dummy_cdo.set_editor_property("enable_ragdoll_on_death", False)
    dummy_cdo.set_editor_property("drop_weapons_on_death", False)
    dummy_cdo.set_editor_property("enable_aggro_on_hurt", False)
    if dummy_cdo.mesh:
        dummy_cdo.mesh.set_skeletal_mesh_asset(
            load_req("/Game/Enemies/TrainingDummy/Art/Meshes/Training_Dummy/SKM_BC_Training_Dummy")
        )
        dummy_cdo.mesh.set_anim_instance_class(None)
    compile_and_save(dummy_bp, DUMMY_PATH)

    # 6. Rebind BTTask Attack / ResetIdleTarget calls cleanly to AMonsterCharacter
    for bt_path in BTTASK_PATHS:
        bt_bp = load_req(bt_path)
        rebound = unreal.MonsterCharacter.rebind_bt_task_to_monster_base(bt_bp)
        unreal.log_warning(f"[MonsterBase] {bt_path}: rebound {rebound} call node(s)")
        compile_and_save(bt_bp, bt_path)

    # 7. Verify Lvl_Skill and Lvl_Map02_01 load cleanly with all reparented monsters
    lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for map_path in ("/Game/ThirdPerson/Lvl_Skill", "/Game/Maps/Map02/Lvl_Map02_01"):
        assert lvl_sub.load_level(map_path), f"Failed to load {map_path}"
        monsters = [
            a for a in actor_sub.get_all_level_actors()
            if unreal.MathLibrary.class_is_child_of(a.get_class(), base_gen_cls)
        ]
        unreal.log_warning(f"[MonsterBase] Verified {map_path}: {len(monsters)} monsters inherit BP_MonsterBase!")

    unreal.log_warning("MONSTER_BASE_MIGRATION_SUCCESS")


main()
