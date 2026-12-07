# 诊断：动画蓝图图表 / 混合空间 / PIE 里小怪的 AnimInstance 变量。结果 Saved/AnimDiag.txt
import unreal, os, traceback
out = []
BEL = unreal.BlueprintEditorLibrary; PIN = unreal.BlueprintGraphPinLibrary
try:
    for key in ("Foot", "Sorc"):
        abp = unreal.load_asset(f"/Game/Enemies/SkeletonArmy/ABP_{key}")
        out.append(f"== ABP_{key} parent={BEL.get_blueprint_parent_class(abp)}")
        for g in BEL.list_graphs(abp):
            ge = unreal.BlueprintGraphEditor.get_graph_editor(g)
            out.append(f" graph {g.get_name()} nodes={len(ge.list_all_nodes())} errors={[BEL.get_node_title(n) for n in ge.list_nodes_with_errors()]} warns={[BEL.get_node_title(n) for n in ge.list_nodes_with_warnings()]}")
            if g.get_name() != "AnimGraph":
                continue
            for n in ge.list_all_nodes():
                pins = []
                for p in BEL.list_all_pins(n):
                    links = [BEL.get_node_title(PIN.get_owning_node(q)) + "." + str(PIN.get_pin_name(q)) for q in PIN.list_connected_pins(p)]
                    pins.append(f"{PIN.get_pin_name(p)}={PIN.get_pin_value(p)}->{links}")
                out.append(f"  node {BEL.get_node_title(n)} [{n.get_class().get_name()}] {pins}")
        bs = unreal.load_asset(f"/Game/Enemies/SkeletonArmy/BS_{key}_Loco")
        for prop in ("axis_to_scale_animation", "notify_trigger_mode"):
            try: out.append(f" bs.{prop}={bs.get_editor_property(prop)}")
            except Exception as e: out.append(f" bs.{prop} err")
    world = unreal.EditorLevelLibrary.get_game_world()
    if world:
        mobs = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MonsterCharacter) if a.get_class().get_name().startswith("BP_Skel")]
        for m in mobs[:6]:
            ai = m.mesh.get_anim_instance()
            v = m.get_velocity()
            out.append(f"PIE {m.get_name()} animinst={ai.get_class().get_name() if ai else None} speed={ai.get_editor_property('speed') if ai else '-'} dir={ai.get_editor_property('direction') if ai else '-'} vel={v.length():.0f} mode={m.mesh.get_editor_property('animation_mode')} skm={m.mesh.get_editor_property('skeletal_mesh_asset').get_name()}")
except Exception:
    out.append(traceback.format_exc())
open(os.path.join(unreal.Paths.project_saved_dir(), "AnimDiag.txt"), "w", encoding="utf-8").write("\n".join(out))
