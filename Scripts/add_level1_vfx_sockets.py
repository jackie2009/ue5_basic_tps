# -*- coding: utf-8 -*-
"""给第一关敌人骨骼补上 VFX_Head / VFX_Chest。

拼写、挂骨和相对变换优先抄 SK_SkeletonLight_Skeleton（BP_SkeletonLight），
该骨骼上两个插槽都有。英雄剑盾用的 UE4_Mannequin_Skeleton 只有 VFX_Chest，
脚本会把两边都打进日志；目标骨骼缺某个插槽时，再用英雄骨骼上的同名插槽补。

可重复执行。只改骨骼资产，不把插槽写进骨骼网格。

"/Volumes/SSD_UE_Game/soft/EpicGames/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
  "/Volumes/SSD_UE_Game/projects/ue5_basic_tps/basic_tps.uproject" \
  -run=pythonscript -script="/Volumes/SSD_UE_Game/projects/ue5_basic_tps/Scripts/add_level1_vfx_sockets.py" \
  -EnablePlugins=PythonScriptPlugin -unattended -nop4 -nosplash -NullRHI
"""
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "AddVfxSockets.txt")
log = []


def w(*parts):
    line = " ".join(str(p) for p in parts)
    log.append(line)
    unreal.log(line)


# 网格只用来查找插槽；真正要改的是它们引用的骨骼。
# BP_SkeletonLight 的骨骼上 VFX_Head / VFX_Chest 都有。英雄网格用的 UE4 骨骼只有 VFX_Chest。
REFS = (
    ("BP_SkeletonLight", "/Game/Enemies/SkeletonLight/Art/SK_SkeletonLight"),
    ("Hero_Sword", "/Game/MercenaryWarrior/Meshes/SK_MercenaryWarrior_WithHelmet_NoBackPack"),
)
# 第一关：刀兵/盾卫共用 Footman，寒术士 Sorcerer，Boss 骷髅王 Warlord
TARGETS = [
    "/Game/SkeletonArmy/Characters/Footman/SK_SkeletonFootman",
    "/Game/SkeletonArmy/Characters/Sorcerer/SM_SkeletonSorcerer",
    "/Game/SkeletonArmy/Characters/Warlord/SK_SkeletonWarlord",
]
WANTED = ("VFX_Head", "VFX_Chest")


def prop(obj, *names):
    last = None
    for name in names:
        try:
            return obj.get_editor_property(name)
        except Exception as exc:
            last = exc
    raise last


def fmt_socket(sock):
    loc = sock.get_editor_property("relative_location")
    rot = sock.get_editor_property("relative_rotation")
    scale = sock.get_editor_property("relative_scale")
    try:
        force = prop(sock, "force_always_animated", "b_force_always_animated")
    except Exception:
        force = "?"
    return (
        f"{sock.get_editor_property('socket_name')} bone={sock.get_editor_property('bone_name')} "
        f"loc=({loc.x:.4f},{loc.y:.4f},{loc.z:.4f}) "
        f"rot=({rot.pitch:.4f},{rot.yaw:.4f},{rot.roll:.4f}) "
        f"scale=({scale.x:.4f},{scale.y:.4f},{scale.z:.4f}) force={force}"
    )


def skeleton_of(mesh):
    return mesh.get_editor_property("skeleton") if mesh else None


def find_socket(mesh, name):
    found = mesh.find_socket_and_index(name)
    if isinstance(found, tuple):
        return found[0]
    return found


def sockets_owned_by(owner):
    found = []
    for sock in unreal.ObjectIterator(unreal.SkeletalMeshSocket):
        try:
            if sock.get_outer() == owner:
                found.append(sock)
        except Exception:
            continue
    return found


def make_transform(src):
    loc = src.get_editor_property("relative_location")
    rot = src.get_editor_property("relative_rotation")
    scale = src.get_editor_property("relative_scale")
    try:
        return unreal.Transform(loc, rot, scale)
    except Exception:
        quat = unreal.MathLibrary.conv_rotator_to_quaternion(rot) if hasattr(unreal.MathLibrary, "conv_rotator_to_quaternion") else rot
        xform = unreal.Transform()
        xform.translation = loc
        xform.rotation = quat
        xform.scale3d = scale
        return xform


def apply_pose(dst, mesh, src):
    bone_name = src.get_editor_property("bone_name")
    dst.set_socket_parent(mesh, bone_name)
    dst.set_socket_local_transform(make_transform(src))


def ensure(mesh, skel, name, src, src_label):
    bone_name = src.get_editor_property("bone_name")
    owned = {str(s.get_editor_property("socket_name")): s for s in sockets_owned_by(skel)}
    existing = owned.get(name)
    if existing is not None:
        apply_pose(existing, mesh, src)
        w(f"  update {fmt_socket(existing)} from {src_label}")
        return True

    # SocketName / BoneName 是 VisibleAnywhere，Python 不能直接写。
    # AddSocket 会先生成临时名字并复制到骨骼，再用编辑器接口改名、改挂骨和变换。
    sock = unreal.new_object(unreal.SkeletalMeshSocket, mesh)
    mesh.add_socket(sock, True)
    temp_name = str(sock.get_editor_property("socket_name"))
    renamed = unreal.SkeletalMeshEditorSubsystem.rename_socket(mesh, temp_name, name)
    w(f"  rename {temp_name} -> {name} ok={renamed}")
    if not renamed:
        return False
    for owner in (mesh, skel):
        for item in sockets_owned_by(owner):
            if str(item.get_editor_property("socket_name")) == name:
                apply_pose(item, mesh, src)
    created = {str(s.get_editor_property("socket_name")): s for s in sockets_owned_by(skel)}.get(name)
    if created is None:
        w(f"  FAILED skeleton missing {name} bone={bone_name}")
        return False
    w(f"  added {fmt_socket(created)} from {src_label}")
    return True


def main():
    refs = []
    for label, path in REFS:
        mesh = unreal.load_asset(path)
        skel = skeleton_of(mesh)
        if skel is None:
            w(f"REF MISSING {label} {path}")
            continue
        w(f"REF {label} mesh={path} skeleton={skel.get_path_name()}")
        indexed = {}
        for sock in sockets_owned_by(skel):
            n = str(sock.get_editor_property("socket_name"))
            indexed[n] = sock
            if n.startswith("VFX_"):
                w(f"  {fmt_socket(sock)}")
        refs.append((label, indexed))

    chosen = {}
    for name in WANTED:
        for label, indexed in refs:
            if name in indexed:
                chosen[name] = (label, indexed[name])
                break
        if name not in chosen:
            w(f"NO REFERENCE for {name}")

    for mesh_path in TARGETS:
        mesh = unreal.load_asset(mesh_path)
        skel = skeleton_of(mesh)
        w(f"\nTARGET {mesh_path} skeleton={skel.get_path_name() if skel else None}")
        if skel is None:
            continue
        before = sockets_owned_by(skel)
        w("  before: " + " | ".join(fmt_socket(s) for s in before))
        ok = True
        for name, (label, src) in chosen.items():
            if not ensure(mesh, skel, name, src, label):
                ok = False
        if ok:
            # 网格上的临时副本不落盘，只保存骨骼。
            try:
                with unreal.LegacyPropertyAccess():
                    current = list(mesh.get_editor_property("sockets") or [])
                    kept = [s for s in current if str(s.get_editor_property("socket_name")) not in WANTED]
                    mesh.set_editor_property("sockets", kept)
                    w(f"  mesh socket list {len(current)} -> {len(kept)}")
            except Exception as exc:
                w(f"  mesh socket list left unsaved ({exc})")
            saved = unreal.EditorAssetLibrary.save_loaded_asset(skel, False)
            w(f"  save_loaded_asset={saved}")
        after = sockets_owned_by(skel)
        w("  after: " + " | ".join(fmt_socket(s) for s in after))
        w(f"  ok={ok} {skel.get_path_name()}")


try:
    main()
except Exception:
    import traceback
    w(traceback.format_exc())

open(OUT, "w", encoding="utf-8").write("\n".join(log))
print("DONE", OUT)
