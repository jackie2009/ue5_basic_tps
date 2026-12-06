# -*- coding: utf-8 -*-
"""PIE 运行中执行：打印地面掉落物组件状态到 Saved/LootGlyphDebug.txt"""
import os, traceback, unreal
OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "LootGlyphDebug.txt")
log = []
try:
    world = unreal.EditorLevelLibrary.get_game_world()
    cls = unreal.load_class(None, "/Script/basic_tps.LootPickupActor")
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, cls):
        comp = a.get_editor_property("glyph_mesh")
        maps = a.get_editor_property("glyph_meshes")
        log.append(f"{a.get_name()} class={a.get_class().get_name()} label={a.get_display_label_text()}")
        log.append(f"  maps={len(maps)} mat={a.get_editor_property('glyph_material')}")
        for nm in ("glyph_mesh", "sigil_mesh", "pillar_mesh"):
            c = a.get_editor_property(nm)
            sm = c.get_editor_property("static_mesh")
            log.append(f"  {nm}: mesh={sm.get_name() if sm else None} mob={c.get_editor_property('mobility')} vis={c.is_visible()} "
                       f"rel={c.get_relative_location()} scale={c.get_relative_scale3d()} mat0={c.get_material(0).get_name() if c.get_material(0) else None}")
        p = a.get_editor_property("glyph_pivot")
        log.append(f"  pivot rel={p.get_relative_location()} scale={p.get_relative_scale3d()} world={p.get_world_location()}")
except Exception:
    log.append(traceback.format_exc())
open(OUT, "w", encoding="utf-8").write("\n".join(log))
