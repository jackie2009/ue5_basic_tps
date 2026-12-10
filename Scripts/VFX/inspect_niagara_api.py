# 只读：列出 UE 5.9 Python 里可编辑 Niagara 的接口（方法名 + 第一行说明）。结果 Saved/NiagaraApi.txt
import unreal, os
out = []
def pub(o): return [n for n in dir(o) if not n.startswith("_")]
base = set(pub(unreal.Object))
for c in ["NiagaraToolset", "NiagaraSystemConversionContext", "NiagaraEmitterConversionContext", "NiagaraScriptConversionContext",
          "NiagaraClipboardEditorScriptingUtilities", "NiagaraStackEntry", "NiagaraStackModuleItem", "NiagaraEditorDataBase"]:
    if not hasattr(unreal, c):
        out.append(f"== {c}: missing"); continue
    cls = getattr(unreal, c)
    out.append(f"== {c}")
    for n in pub(cls):
        if n in base: continue
        doc = (getattr(getattr(cls, n), "__doc__", "") or "").strip().replace("\n", " ")
        out.append(f"  {n}: {doc[:260]}")
open(os.path.join(unreal.Paths.project_dir(), "Saved", "NiagaraApi.txt"), "w", encoding="utf-8").write("\n".join(out))
