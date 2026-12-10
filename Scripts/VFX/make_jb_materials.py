# 为 NS_JudgementBurst 新建两个程序化加色材质（无贴图）：
#   M_JB_Ring  —— 光环：细亮环 + 内部柔光
#   M_JB_Sigil —— 圣光符阵：三重圆环 + 六向辐条 + 刻度
# 颜色/透明度全部来自粒子颜色（Particle Color），可在 Niagara 里调。
# 通过 unreal-mcp 的 PythonScriptingTools.execute_python 运行（最后一行是返回值）。
PATH = '/Game/VFX/JudgementBurst'
MEL = unreal.MaterialEditingLibrary
CODES = {
    'M_JB_Ring': (
        "float2 p=UV*2-1; float d=length(p);"
        "float r=pow(saturate(1-abs(d-0.84)/0.12),2.5);"
        "float inner=pow(saturate(1-d),3.0)*0.22;"
        "return Col.rgb*Alpha*(r+inner)*step(d,1);"),
    'M_JB_Sigil': (
        "float2 p=UV*2-1; float d=length(p); float a=atan2(p.y,p.x);"
        "float r1=saturate(1-abs(d-0.93)/0.022);"
        "float r2=saturate(1-abs(d-0.78)/0.014);"
        "float r3=saturate(1-abs(d-0.36)/0.018);"
        "float sp=pow(abs(cos(a*3.0)),80.0)*step(0.36,d)*step(d,0.78);"
        "float tk=pow(abs(cos(a*24.0)),24.0)*step(0.80,d)*step(d,0.91);"
        "float star=pow(saturate(1-abs(d*abs(cos(a*3.0+1.5708))-0.3)/0.02),2.0)*step(d,0.78);"
        "float glow=pow(saturate(1-d),2.0)*0.12;"
        "return Col.rgb*Alpha*(r1+r2+0.8*r3+0.7*sp+0.6*tk+0.6*star+glow)*step(d,1);"),
}
made = []
for name, code in CODES.items():
    full = PATH + '/' + name
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        unreal.EditorAssetLibrary.delete_asset(full)
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, PATH, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('two_sided', True)
    for flag in ('used_with_niagara_sprites', 'used_with_particle_sprites', 'used_with_niagara_ribbons'):
        try: m.set_editor_property(flag, True)
        except Exception: pass
    tc = MEL.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -600, 0)
    pc = MEL.create_material_expression(m, unreal.MaterialExpressionParticleColor, -600, 200)
    cu = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -300, 0)
    cu.set_editor_property('code', code)
    cu.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    i1 = unreal.CustomInput(); i1.set_editor_property('input_name', 'UV')
    i2 = unreal.CustomInput(); i2.set_editor_property('input_name', 'Col')
    i3 = unreal.CustomInput(); i3.set_editor_property('input_name', 'Alpha')
    cu.set_editor_property('inputs', [i1, i2, i3])
    MEL.connect_material_expressions(tc, '', cu, 'UV')
    MEL.connect_material_expressions(pc, '', cu, 'Col')
    MEL.connect_material_expressions(pc, 'A', cu, 'Alpha')
    MEL.connect_material_property(cu, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    made.append(m.get_path_name())
made
