"""Small printable stage props for the cover only. Blender scene units are metres."""
import bpy, math, os
from pathlib import Path
from mathutils import Vector
root=Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.unit_settings.system='METRIC'
scene.unit_settings.scale_length=1.
paints={'Paper':(.79,.56,.31),'Ink':(.29,.12,.046),'Gold':(.92,.47,.075),'Tape':(.83,.60,.25),'Iron':(.25,.21,.2),'Brass':(.58,.40,.18)}
mats={}
for key,color in paints.items():
    m=bpy.data.materials.new(key);m.diffuse_color=(*color,1);mats[key]=m

def collection(name):
    c=bpy.data.collections.new(name);scene.collection.children.link(c);return c

def surface(name,verts,faces,mat,c,thickness=0):
    d=bpy.data.meshes.new(name);d.from_pydata(verts,[],faces);d.update()
    uv=d.uv_layers.new(name='UV0')
    for p in d.polygons:
        for i in p.loop_indices:
            x,y,z=d.vertices[d.loops[i].vertex_index].co;uv.data[i].uv=(x*3,y*3+z*3)
    o=bpy.data.objects.new(name,d);c.objects.link(o);d.materials.append(mats[mat])
    if thickness:
        m=o.modifiers.new('Stock thickness','SOLIDIFY');m.thickness=thickness
    return o

def box(name,p,dim,mat,c,bevel=.0015):
    bpy.ops.mesh.primitive_cube_add(size=1,location=p);o=bpy.context.object;o.name=name;o.dimensions=dim
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    for co in list(o.users_collection):co.objects.unlink(o)
    c.objects.link(o);o.data.materials.append(mats[mat])
    if bevel:
        b=o.modifiers.new('Soft machined edges','BEVEL');b.width=bevel;b.segments=2
    return o

def exported(c,name):
    bpy.ops.object.select_all(action='DESELECT')
    for ob in c.objects:ob.select_set(True)
    bpy.context.view_layer.objects.active=next(iter(c.objects))
    bpy.ops.export_scene.fbx(filepath=str(root/f'{name}.fbx'),use_selection=True,apply_unit_scale=True,
       apply_scale_options='FBX_SCALE_UNITS',axis_forward='-Y',axis_up='Z',bake_anim=False,
       use_mesh_modifiers=True,object_types={'MESH'})

def sheet(c,bend,xshift=0.,ink=True):
    def p(x,z,y=0):
        return (x+xshift,bend*(z*z/.025-.67*x*z/.028)+y,z)
    w,h=.155,.196
    verts=[p(-w+2*w*i/10,-h+2*h*j/12) for j in range(13) for i in range(11)]
    quads=[(j*11+i,j*11+i+1,(j+1)*11+i+1,(j+1)*11+i) for j in range(12) for i in range(10)]
    surface('Curled ivory stock',verts,quads,'Paper',c,.0016)
    if ink:
        for j in range(7):
            z=.11-.036*j
            w0=.10 if j==0 else (.095-.021*(j%3))
            pts=[p(-.108,z,-.0026),p(w0,z,-.0026),p(w0,z-.006,-.0026),p(-.108,z-.006,-.0026)]
            surface('Fine printed cue',pts,[(0,1,2,3)],'Ink',c,.00015)

c=collection('01 | Loose curled cue sheet');sheet(c,.037);exported(c,'SM_Cover_CurledCue')
c=collection('02 | Three theatrical reaction rays')
for x0,z0,x1,z1,w in ((-.10,.01,-.145,.173,.034),(0,.045,.019,.254,.049),(.093,.015,.214,.187,.044)):
    o=Vector((x0,0,z0));e=Vector((x1,0,z1));n=Vector((-(z1-z0),0,x1-x0)).normalized()
    surface('Tapered warm felt ray',[o-n*w*.23,o+n*w*.23,e+n*w,e-n*w],[(0,1,2,3)],'Gold',c,.005)
exported(c,'SM_Cover_ReactionRays')
c=collection('03 | Floor gaffer tape corner')
box('Tape across grain',(.11,0,0),(.264,.039,.0011),'Tape',c,.0005)
box('Tape return',(0,.148,0),(.039,.236,.0011),'Tape',c,.0005)
exported(c,'SM_Cover_TapeCorner')
c=collection('04 | Two-rivet flat edge repair plate')
box('Soft wrought plate',(0,0,0),(.162,.014,.077),'Iron',c,.006)
for x in (-.052,.052):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=16,ring_count=8,radius=.012,location=(x,-.011,0))
    o=bpy.context.object
    for co in list(o.users_collection):co.objects.unlink(o)
    c.objects.link(o);o.data.materials.append(mats['Brass'])
exported(c,'SM_Cover_FlatRepairPlate')
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(root/'Cover_ReferenceFinish.blend'),compress=True)
print('COVER_REF_PROPS_OK',sum(len(c.objects) for c in scene.collection.children))