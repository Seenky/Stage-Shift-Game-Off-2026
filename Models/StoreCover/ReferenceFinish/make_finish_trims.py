"""Author the foreground Act II cue card and the right wing gold hem."""
import bpy, math, os, ast
from pathlib import Path
from mathutils import Vector
from mathutils.bvhtree import BVHTree
root=Path(__file__).resolve().parent
source=root.parent/'StageShift_StoreCover_Theatre.blend'
bpy.ops.wm.open_mainfile(filepath=str(source))
cloth=next(o for o in bpy.context.scene.objects if o.name.startswith('Right velvet | floor-length'))
tree=BVHTree.FromPolygons([v.co[:] for v in cloth.data.vertices],[p.vertices[:] for p in cloth.data.polygons])
def cloth_y(x,z,back):
    p,n,idx,d=tree.ray_cast(Vector((x,back,z)),Vector((0,1,0)))
    return p.y if p else None
samples=[]
for i in range(96):
    t=i/95
    x=-.232+.72*t
    z=.337+.041*t+.008*math.sin(t*10)
    ys=[cloth_y(x,z+e,-2) for e in (-.026,.0,.026)]
    if None not in ys:samples.append((x,z,ys))
bpy.ops.wm.open_mainfile(filepath=str(root/'Cover_ReferenceFinish.blend'))
scene=bpy.context.scene
mats={m.name:m for m in bpy.data.materials}
code=ast.parse((root/'make_props.py').read_text())
want={'collection','surface','box','exported'}
exec(compile(ast.Module(body=[s for s in code.body if isinstance(s,ast.FunctionDef) and s.name in want],type_ignores=[]),str(root/'make_props.py'),'exec'))

c=bpy.data.collections.get('09 | Act II practical cue card')
if c:
    for ob in list(c.objects): bpy.data.objects.remove(ob,do_unlink=True)
    bpy.data.collections.remove(c)
c=collection('09 | Act II practical cue card')
box('Kraft clipboard',(0,.014,-.024),(.395,.029,.494),'OakDark',c,.005)
box('Ivory checklist',(0,-.006,-.024),(.356,.022,.446),'Paper',c,.002)
box('Black binder clip',(0,-.028,.203),(.075,.027,.045),'Iron',c,.003)
def label(name,text,x,z,size):
    data=bpy.data.curves.new(name,'FONT');data.body=text;data.size=size;data.extrude=.00015;data.align_x='LEFT'
    ob=bpy.data.objects.new(name,data);c.objects.link(ob);ob.location=(x,-.018,z);ob.rotation_euler.x=math.pi/2
    data.materials.append(mats['Ink'])
    bpy.ops.object.select_all(action='DESELECT');ob.select_set(True);bpy.context.view_layer.objects.active=ob;bpy.ops.object.convert(target='MESH')
label('Printed header','Act II',-.121,.091,.083)
for i,l in enumerate((.195,.212,.148,.173)):
    z=.037-i*.054
    label('Box','[x]' if i<2 else '[ ]',-.134,z,.027)
    box('Fine cue rule',(-.039+l/2,-.018,z+.008),(l,.0011,.003),'Ink',c,.00022)
exported(c,'SM_Cover_ReferenceChecklist')

c=bpy.data.collections.get('10 | Screen-facing gold fringe on right wing')
if c:
    for ob in list(c.objects): bpy.data.objects.remove(ob,do_unlink=True)
    bpy.data.collections.remove(c)
c=collection('10 | Screen-facing gold fringe on right wing')
verts=[];faces=[]
for x,z,ys in samples:
    for v,y in zip((-.026,0.,.026),ys):
        verts.append((x,y-.005,z+v))
for i in range(len(samples)-1):
    k=i*3
    for j in range(2):faces.append((k+j,k+j+3,k+j+4,k+j+1))
assert len(samples)>19
band=surface('Woven gold hem following the velvet',verts,faces,'Gold',c,.003)
for f in band.data.polygons:f.use_smooth=True
for i,(x,z,ys) in enumerate(samples):
    for j in range(2):
        r=.0028
        top=(x+j*.003,ys[0]-.009,z-.020)
        dy=.012+math.sin(i*.49)*.007
        drop=.073+.010*math.sin(i*.68+j)
        verts=[(top[0]+r*math.cos(k*math.pi/3),top[1]+r*math.sin(k*math.pi/3)-dy*t,top[2]-drop*t) for t in (0.,.58,1.) for k in range(6)]
        faces=[(j*6+i,j*6+(i+1)%6,(j+1)*6+(i+1)%6,(j+1)*6+i) for j in range(2) for i in range(6)]
        surface('Short woven bullion fringe',verts,faces,'Gold',c)
exported(c,'SM_Cover_ReferenceHemFinish')
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(root/'Cover_ReferenceFinish.blend'),compress=True)
print('COVER_REFERENCE_CHECKLIST_AND_HEM_OK',len(samples))