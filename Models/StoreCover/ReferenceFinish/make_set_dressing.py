"""Front technical road case, thread spool and re-handed crate dressing, cover-only."""
from pathlib import Path
from math import pi,cos,sin
import bpy
import bmesh
from mathutils import Matrix
HERE=Path(__file__).resolve().parent
bpy.ops.wm.open_mainfile(filepath=str(HERE/'Cover_ReferenceFinish.blend'))
scene=bpy.context.scene
source=next(c for c in scene.collection.children if c.name.startswith('05 |'))
for o in source.objects:
    if o.name.startswith(('Heavy red cue flag','Stitched gold edge','Gold star applique')):
        mirrored=Matrix.Diagonal((1.,-1.,1.,1.))@o.matrix_world
        for v in o.data.vertices:
            v.co=mirrored@v.co
        o.matrix_world=Matrix.Identity(4)
        bm=bmesh.new()
        bm.from_mesh(o.data)
        bmesh.ops.reverse_faces(bm,faces=list(bm.faces))
        bm.to_mesh(o.data)
        bm.free()
        o.data.update()

def export(c,name):
    bpy.ops.object.select_all(action='DESELECT')
    for o in c.objects:o.select_set(True)
    bpy.context.view_layer.objects.active=next(iter(c.objects))
    bpy.ops.export_scene.fbx(filepath=str(HERE/(name+'.fbx')),use_selection=True,object_types={'MESH'},
                            apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',axis_forward='-Y',
                            axis_up='Z',bake_anim=False,use_mesh_modifiers=True)

export(source,'SM_Cover_CrateStarHero')

def group(n):
    c=bpy.data.collections.new(n);scene.collection.children.link(c);return c
def assign(o,c,n,mat):
    o.name=n
    for co in list(o.users_collection):co.objects.unlink(o)
    c.objects.link(o)
    mat=bpy.data.materials.get(mat) or bpy.data.materials.new(mat)
    o.data.materials.append(mat)
def box(c,n,p,d,mat,bev=.004):
    bpy.ops.mesh.primitive_cube_add(size=1,location=p)
    o=bpy.context.object;o.dimensions=d
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    assign(o,c,n,mat)
    b=o.modifiers.new('Case edge rolloff','BEVEL');b.width=bev;b.segments=3
    return o
def cyl(c,n,p,r,h,mat,count=48,turn=None):
    bpy.ops.mesh.primitive_cylinder_add(vertices=count,radius=r,depth=h,location=p)
    o=bpy.context.object;assign(o,c,n,mat)
    if turn is not None:o.rotation_euler.y=turn
    b=o.modifiers.new('Machined rim','BEVEL');b.width=min(.002,h*.19);b.segments=3
    for f in o.data.polygons:f.use_smooth=len(f.vertices)==4
    return o

case=group('11 | Low black touring case with flat usable lid')
box(case,'Leather wrapped carcass',(0,0,.172),(.530,.882,.344),'Ink',.016)
box(case,'Separate instrument lid',(0,0,.357),(.537,.888,.061),'Ink',.010)
for x in (-.258,.258):
    for y in (-.429,.429):
        box(case,'Vertical metal extrusion',(x,y,.193),(.026,.026,.353),'Iron',.006)
        box(case,'Cast top corner',(x,y,.365),(.042,.042,.047),'Brass',.007)
        box(case,'Cast bottom corner',(x,y,.023),(.045,.045,.046),'Iron',.007)
for z in (.028,.327,.369):
    for x in (-.264,.264):box(case,'Metal edge trim',(x,0,z),(.021,.874,.026),'Iron',.006)
    for y in (-.438,.438):box(case,'Long return trim',(0,y,z),(.526,.021,.026),'Iron',.006)
for y in (-.26,.26):
    box(case,'Keyed latch plate',(-.275,y,.318),(.023,.078,.101),'Iron',.005)
    box(case,'Pressed latch clasp',(-.290,y,.319),(.016,.043,.077),'Brass',.005)
    for dy in (-.027,.027):
        for z in (.286,.348):cyl(case,'Punched stud',(-.290,y+dy,z),.006,.009,'Brass',16,pi/2)
box(case,'Black grip',(-.306,0,.245),(.049,.166,.023),'Ink',.006)
for y in (-.082,.082):box(case,'Grip mounting lug',(-.285,y,.245),(.051,.024,.038),'Iron')
export(case,'SM_Cover_TouringCase')

spool=group('12 | Upright wound theatre thread')
cyl(spool,'Lathed lower maple flange',(0,0,.008),.061,.016,'Oak',64)
cyl(spool,'Lathed upper maple flange',(0,0,.128),.059,.016,'Oak',64)
cyl(spool,'Wound cranberry thread',(0,0,.068),.045,.108,'Velvet',64)
cyl(spool,'Dark spindle hole',(0,0,.137),.013,.002,'Ink',32)
for i in range(21):
    z=.017+i*.0051
    c=cyl(spool,'Winding relief',(0,0,z),.046+.001*sin(i*.43),.0026,'Velvet',64)
export(spool,'SM_Cover_UprightSpool')
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(HERE/'Cover_SetDressing.blend'),compress=True)
print('SET_DRESSING_OK',len(source.objects),len(case.objects),len(spool.objects))
