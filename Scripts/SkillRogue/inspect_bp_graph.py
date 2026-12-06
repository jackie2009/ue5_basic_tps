# 只读：用 UE 5.9 的 Python 蓝图接口导出蓝图图表（节点、引脚默认值、连线）。
# 改下面 BP 再跑；结果 Saved/BPGraphDump.txt
import unreal, os
import sys
BP = os.environ.get("BP_DUMP", "/Game/CombatActors/MagicEffect/ShieldThrow/MGEF_ShieldThrow")
out = []
def w(*a): out.append(" ".join(str(x) for x in a))
BEL, BGE, PIN = unreal.BlueprintEditorLibrary, unreal.BlueprintGraphEditor, unreal.BlueprintGraphPinLibrary
try:
    for f in [BGE.get_graph_editor, BGE.get_graph_editor_by_name, BGE.get_graph]:
        w("SIG", f.__name__, (f.__doc__ or "").split("\n")[0][:200])
    bp = unreal.load_asset(BP)
    for g in BEL.list_graphs(bp):
        w("=== GRAPH", g.get_name())
        nodes = BGE.get_graph_editor(g).list_all_nodes()
        ids = {n.get_name(): i for i, n in enumerate(nodes)}
        for i, n in enumerate(nodes):
            w(f"[{i}] {str(BEL.get_node_title(n)).replace(chr(10), ' / ')}  ({n.get_class().get_name()})")
            for p in BEL.list_all_pins(n):
                name = PIN.get_pin_name(p)
                d = PIN.get_pin_direction(p)
                links = [f"{ids.get(PIN.get_owning_node(c).get_name(), '?')}.{PIN.get_pin_name(c)}" for c in PIN.list_connected_pins(p)]
                val = PIN.get_pin_value(p)
                if links or (val not in ("", None) and str(d).endswith("INPUT")):
                    w(f"     {'<-' if str(d).endswith('INPUT') else '->'} {name} = {val!r} {links}")
except Exception:
    import traceback; w("ERROR", traceback.format_exc())
open(os.path.join(unreal.Paths.project_dir(), "Saved", "BPGraphDump.txt"), "w", encoding="utf-8").write("\n".join(out))
