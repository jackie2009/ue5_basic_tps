"""Add UWeaponFireEnchantComponent to BP_WeaponBase and turn off equipment sync on the rifle children.

Run with Unreal Editor closed:
"E:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "E:/basic_tps_demo/basic_tps.uproject" ^
  -run=pythonscript -script="E:/basic_tps_demo/Scripts/setup_weapon_fire_enchant.py" ^
  -EnablePlugins=PythonScriptPlugin -unattended -nop4 -nosplash -NullRHI
"""
import os
import shutil
import unreal

BP_DIR = "/Game/Items/AdvanceWeaponPack/Blueprints"
BASE_PATH = f"{BP_DIR}/BP_WeaponBase"
# 远程武器没有元素外观，不跟随主手武器的词缀
NO_SYNC_PATHS = [f"{BP_DIR}/BP_Rifle", f"{BP_DIR}/BP_FPS_Rifle"]
VERIFY_PATHS = [f"{BP_DIR}/BP_Sword", f"{BP_DIR}/BP_Axe", f"{BP_DIR}/BP_Hammer"] + NO_SYNC_PATHS
COMPONENT_NAME = "WeaponFireEnchant"

lib = unreal.SubobjectDataBlueprintFunctionLibrary
subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)


def backup_assets():
    backup_dir = os.path.join(unreal.Paths.project_saved_dir(), "WeaponFireBackup")
    os.makedirs(backup_dir, exist_ok=True)
    for path in [BASE_PATH] + NO_SYNC_PATHS:
        rel = path.replace("/Game/", "") + ".uasset"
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
    unreal.log_warning(f"[WeaponFire] Compiled & saved: {label}")


def find_fire_handle(bp):
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(bp):
        data = lib.get_data(handle)
        if str(lib.get_variable_name(data)) == COMPONENT_NAME:
            return handle, data
    return None, None


def main():
    backup_assets()

    # 1. BP_WeaponBase 加组件（已存在则跳过）
    base_bp = load_req(BASE_PATH)
    handle, _ = find_fire_handle(base_bp)
    if handle is None:
        root = subsystem.k2_gather_subobject_data_for_blueprint(base_bp)[0]
        params = unreal.AddNewSubobjectParams(
            parent_handle=root,
            new_class=unreal.WeaponFireEnchantComponent,
            blueprint_context=base_bp,
        )
        new_handle, fail_reason = subsystem.add_new_subobject(params)
        assert lib.is_handle_valid(new_handle), f"Add component failed: {fail_reason}"
        assert subsystem.rename_subobject(new_handle, unreal.Text(COMPONENT_NAME)), "Rename component failed"
        unreal.log_warning("[WeaponFire] Added WeaponFireEnchant to BP_WeaponBase")
    else:
        unreal.log_warning("[WeaponFire] BP_WeaponBase already has WeaponFireEnchant")
    compile_and_save(base_bp, BASE_PATH)

    # 2. 远程武器子类：覆盖继承来的组件模板，关掉装备同步
    for path in NO_SYNC_PATHS:
        bp = load_req(path)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        handle, data = find_fire_handle(bp)
        assert handle is not None, f"{path} does not inherit WeaponFireEnchant"
        template = lib.get_object_for_blueprint(data, bp)
        assert template is not None, f"No editable template in {path}"
        template.set_editor_property("sync_with_equipment", False)
        compile_and_save(bp, path)

    # 3. 校验：每把武器都带组件、能分析出轮廓
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for path in VERIFY_PATHS:
        cls = load_req(path).generated_class()
        actor = actor_sub.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0))
        fire = actor.get_component_by_class(unreal.WeaponFireEnchantComponent)
        assert fire is not None, f"{path}: missing WeaponFireEnchant"
        meshes = [m for m in actor.get_components_by_class(unreal.MeshComponent)
                  if (isinstance(m, unreal.StaticMeshComponent) and m.static_mesh)
                  or (isinstance(m, unreal.SkeletalMeshComponent) and m.get_skeletal_mesh_asset())]
        if not meshes:
            unreal.log_warning(f"[WeaponFire] {path}: no mesh asset assigned, skipped profile check")
            actor_sub.destroy_actor(actor)
            continue
        mesh = max(meshes, key=lambda m: m.bounds.sphere_radius)
        settings = fire.get_editor_property("profile_settings")
        for prop in ("blade_start_socket", "blade_end_socket"):
            try:
                settings.set_editor_property(prop, actor.get_editor_property(prop))
            except Exception:
                pass
        ok, profile = unreal.WeaponFireEnchantComponent.build_fire_profile(mesh, settings)
        assert ok, f"{path}: BuildFireProfile failed"
        unreal.log_warning(
            f"[WeaponFire] {path}: sync={fire.get_editor_property('sync_with_equipment')} mesh={mesh.get_class().get_name()} "
            f"blade=({settings.blade_start_socket},{settings.blade_end_socket}) "
            f"points={len(profile.points)} length={profile.length:.1f} geometry={profile.from_geometry}")
        actor_sub.destroy_actor(actor)

    unreal.log_warning("WEAPON_FIRE_SETUP_SUCCESS")


main()
