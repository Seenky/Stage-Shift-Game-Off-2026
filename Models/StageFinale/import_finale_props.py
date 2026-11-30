"""Publish source FBXs and shaded props through Unreal Editor Python. Saves only Finale packages."""
from pathlib import Path
import json
import unreal as u

ROOT=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
DEST='/Game/DEV/Stage/Finale'
SURFACES='/Game/MATERIALS/Showcase/Textures'
ASSET=u.EditorAssetLibrary
TOOLS=u.AssetToolsHelpers.get_asset_tools()
MATERIAL=u.MaterialEditingLibrary
# Reuse the project's baked fiber, paper and cord surfaces. Only the dyes differ.
SWATCHES={
    'Tomato':('Felt',(.86,.075,.035),.47),
    'Stitch':('Hemp',(.63,.20,.112),.37),
    'Leaf':('Felt',(.12,.31,.054),.47),
    'LeafRim':('Felt',(.25,.43,.115),.34),
    'Stem':('Felt',(.19,.31,.085),.39),
    'Kraft':('KraftCard',(.79,.50,.26),.50),
    'PaperEdge':('KraftCard',(.95,.73,.49),.38),
    'Ribbon':('Canvas',(.55,.061,.10),.44),
    'PetalRose':('Felt',(.89,.145,.245),.52),
    'PetalCream':('Felt',(1.0,.85,.55),.49),
    'PetalCoral':('Felt',(.98,.39,.14),.46),
    'FlowerHeart':('Hemp',(.79,.48,.082),.45),
}
def load(path):
    obj=ASSET.load_asset(path)
    assert obj,path
    return obj
def save(obj):
    assert ASSET.save_loaded_asset(obj,False),obj.get_path_name()
def p(obj,key):
    return obj.get_editor_property(key)
mat_parent=load('/Game/MATERIALS/PBR/M_Surface')
# Neutral paper albedo preserves project pigment variation without multiplying by the Felt sample's own burgundy dye.
base=load(SURFACES+'/Sample_WarmPaper_BaseColor')
MATS={}
for name,(surface,tint,strength) in SWATCHES.items():
    label='MI_Finale_'+name
    path=DEST+'/Materials/'+label
    instance=load(path) if ASSET.does_asset_exist(path) else TOOLS.create_asset(label,DEST+'/Materials',
        u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew())
    MATERIAL.set_material_instance_parent(instance,mat_parent)
    MATERIAL.set_material_instance_texture_parameter_value(instance,'Base Color Map',base)
    MATERIAL.set_material_instance_texture_parameter_value(instance,'Normal Map',load(SURFACES+f'/Sample_{surface}_Normal'))
    MATERIAL.set_material_instance_texture_parameter_value(instance,'ORM Map',load(SURFACES+f'/Sample_{surface}_ORM'))
    MATERIAL.set_material_instance_static_switch_parameter_value(instance,'Use ORM',True)
    MATERIAL.set_material_instance_static_switch_parameter_value(instance,'Use Base Color Tint',True)
    MATERIAL.set_material_instance_vector_parameter_value(instance,'Base Color Tint',u.LinearColor(*tint,1))
    MATERIAL.set_material_instance_scalar_parameter_value(instance,'Normal Strength',strength)
    MATERIAL.update_material_instance(instance)
    save(instance)
    MATS[name]=instance
results={}
for name,allowed in {'SM_Finale_Tomato':(18,21),'SM_Finale_Bouquet':(36,42)}.items():
    path=DEST+'/'+name
    exists=ASSET.does_asset_exist(path)
    ui=u.FbxImportUI()
    ui.set_editor_properties(dict(automated_import_should_detect_type=False,mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH,
        import_mesh=True,import_as_skeletal=False,import_materials=False,import_textures=False))
    p(ui,'static_mesh_import_data').set_editor_properties(dict(combine_meshes=True,auto_generate_collision=False,
        generate_lightmap_u_vs=True,convert_scene=True,convert_scene_unit=True))
    task=u.AssetImportTask()
    task.set_editor_properties(dict(automated=True,filename=(ROOT/'Models/StageFinale/Export'/f'{name}.fbx').as_posix(),
        destination_path=DEST,destination_name=name,replace_existing=exists,save=False,options=ui,factory=u.FbxFactory()))
    TOOLS.import_asset_tasks([task])
    mesh=next((a for a in task.get_objects() if isinstance(a,u.StaticMesh)),None)
    assert mesh,name
    slots={}
    for i,slot in enumerate(p(mesh,'static_materials')):
        label=str(p(slot,'imported_material_slot_name'))
        if label not in MATS: label=str(p(slot,'material_slot_name'))
        assert label in MATS,(name,label)
        mesh.set_material(i,MATS[label])
        slots[label]=MATS[label].get_path_name()
    assert len(slots)==(5 if name.endswith('Tomato') else 10),slots
    box=mesh.get_bounds()
    dims=tuple(round(2*v,3) for v in box.box_extent.to_tuple())
    assert allowed[0]<=max(dims)<=allowed[1],(name,dims)
    assert name.endswith('Tomato') or dims[2]==max(dims),(name,dims)
    save(mesh)
    results[name]=dict(path=mesh.get_path_name(),dimensions_cm=dims,origin_cm=box.origin.to_tuple(),slots=slots)
report=ROOT/'Saved/StageShiftReview/Finale/props-import.json'
report.parent.mkdir(exist_ok=True,parents=True)
report.write_text(json.dumps(results,indent=2),encoding='utf8')
print('FINALE_PROP_IMPORT_OK',json.dumps(results))
