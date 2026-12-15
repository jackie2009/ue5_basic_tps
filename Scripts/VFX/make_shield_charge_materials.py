# 盾牌冲锋特效用的两个程序化加色材质（无贴图），颜色/透明度全部来自粒子颜色：
#   M_SC_Ring   —— 冲击气浪环：细亮环 + 内侧淡淡的压力光晕
#   M_SC_Streak —— 风压速度线：横向窄、纵向两端渐隐的细长光条（配合速度朝向的粒子）
# 通过 unreal-mcp 的 PythonScriptingTools.execute_python 运行（最后一行是返回值）。
PATH = '/Game/VFX/ShieldCharge'
MEL = unreal.MaterialEditingLibrary
CODES = {
    'M_SC_Ring': (
        "float2 p=UV*2-1; float d=length(p);"
        "float r=pow(saturate(1-abs(d-0.86)/0.10),2.2);"
        "float inner=pow(saturate(d/0.86),4.0)*step(d,0.86)*0.18;"
        "return Col.rgb*Alpha*(r+inner)*step(d,1);"),
    'M_SC_Streak': (
        "float x=abs(UV.x*2-1); float y=UV.y;"
        "float w=pow(saturate(1-x),2.5);"
        "float l=smoothstep(0.0,0.35,y)*smoothstep(1.0,0.75,y);"
        "return Col.rgb*Alpha*w*l;"),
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
    for flag in ('used_with_niagara_sprites', 'used_with_particle_sprites'):
        try: m.set_editor_property(flag, True)
        except Exception: pass
    tc = MEL.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -600, 0)
    pc = MEL.create_material_expression(m, unreal.MaterialExpressionParticleColor, -600, 200)
    cu = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -300, 0)
    cu.set_editor_property('code', code)
    cu.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ins = []
    for n in ('UV', 'Col', 'Alpha'):
        i = unreal.CustomInput(); i.set_editor_property('input_name', n); ins.append(i)
    cu.set_editor_property('inputs', ins)
    MEL.connect_material_expressions(tc, '', cu, 'UV')
    MEL.connect_material_expressions(pc, '', cu, 'Col')
    MEL.connect_material_expressions(pc, 'A', cu, 'Alpha')
    MEL.connect_material_property(cu, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    made.append(m.get_path_name())
made
