import unreal, os, traceback
out=[]
try:
    for cls in (unreal.BlueprintGraphEditor, unreal.BlueprintEditorLibrary, unreal.BlueprintGraphPinLibrary):
        out.append("== "+cls.__name__)
        out += [m for m in dir(cls) if not m.startswith("_")]
    abp = unreal.load_asset("/Game/Enemies/SkeletonArmy/ABP_Foot")
    g = next(g for g in unreal.BlueprintEditorLibrary.list_graphs(abp) if g.get_name()=="AnimGraph")
    ge = unreal.BlueprintGraphEditor.get_graph_editor(g)
    out.append("== var nodes")
    for t in ge.list_available_nodes([]):
        s=str(t)
        if "变量" in s or "Variable" in s or "Speed" in s or "Direction" in s and "Blend" not in s:
            out.append(s)
except Exception:
    out.append(traceback.format_exc())
open(os.path.join(unreal.Paths.project_saved_dir(),"ApiProbe.txt"),"w",encoding="utf-8").write("\n".join(out))
