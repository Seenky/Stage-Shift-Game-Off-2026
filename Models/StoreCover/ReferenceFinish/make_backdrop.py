"""Hand-cut scenic puffs and canvas cargo roll for the shop-cover set."""
import bpy
import bmesh
from math import cos, sin, pi, sqrt
from pathlib import Path
from mathutils import Vector
HERE=Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
s=bpy.context.scene
s.unit_settings.system='METRIC'
for n,c in {'Canvas':(.36,.25,.13),'Ink':(.08,.055,.029),'Hemp':(.31,.21,.10),
            'Ochre':(.28,.134,.047),'Kraft':(.15,.071,.027)}.items():
    bpy.data.materials.new(n).diffuse_color=(*c,1)

def group(n):
    g=bpy.data.collections.new(n);s.collection.children.link(g);return g

def mesh(group,name,verts,faces,material,bevel=0):
    me=bpy.data.meshes.new(name);me.from_pydata(verts,[],faces);me.update()
    bm=bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    bm.to_mesh(me)
    bm.free()
    me.update()
    ob=bpy.data.objects.new(name,me);group.objects.link(ob)
    me.materials.append(bpy.data.materials[material])
    uv=me.uv_layers.new(name='UVMap')
    for f in me.polygons:
        drop=max(range(3),key=lambda k:abs(f.normal[k]))
        axes=[k for k in range(3) if k!=drop]
        for i in f.loop_indices:
            p=me.vertices[me.loops[i].vertex_index].co
            uv.data[i].uv=(.5+p[axes[0]],.5+p[axes[1]])
    if bevel:
        b=ob.modifiers.new('Light catching hand-cut edge','BEVEL');b.width=bevel;b.segments=3
    return ob

def tube(group,name,points,r,material):
    cu=bpy.data.curves.new(name,'CURVE');cu.dimensions='3D';cu.bevel_depth=r;cu.bevel_resolution=3;cu.use_fill_caps=True
    sp=cu.splines.new('POLY');sp.points.add(len(points)-1)
    for p,(x,y,z) in zip(sp.points,points):p.co=(x,y,z,1.)
    ob=bpy.data.objects.new(name,cu);group.objects.link(ob);cu.materials.append(bpy.data.materials[material])
    bpy.ops.object.select_all(action='DESELECT');ob.select_set(True);bpy.context.view_layer.objects.active=ob
    bpy.ops.object.convert(target='MESH')

cloud=group('01 | Cloud cut from scenic stock / local YZ plane')
# A single uneven cutout, with larger lobe left of center as in the painted backing.
lobes=[(-.58,.04,.33,.135),(-.38,.104,.25,.20),(-.18,.181,.25,.272),
       (.025,.125,.30,.219),(.285,.07,.29,.17),(.59,.026,.24,.115)]
outline=[]
for i in range(97):
    y=-.89+(1.72*i/96)
    val=[z+h*sqrt(max(0.,1-((y-c)/w)**2)) for c,z,w,h in lobes if abs(y-c)<=w]
    outline.append((y,(max(val) if val else .018)-.015*abs(y)))
for i in range(95,0,-1):
    y=-.89+(1.72*i/96)
    outline.append((y,-.015-.18*sqrt(max(0.,1-((y+.03)/.86)**2))+.018*sin(13*y)))
n=len(outline)
for depth,material,ex in ((0,'Kraft',1.),(-.010,'Ochre',.987)):
    verts=[(depth+d,y*ex,z*ex) for d in (0,.010) for y,z in outline]
    faces=[tuple(reversed(range(n))),tuple(range(n,2*n))]
    faces +=[(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)]
    mesh(cloud,'Hand-cut card face '+material,verts,faces,material,.0014)

roll=group('02 | Rolled canvas with separate rope bindings / floor pivot')
# A continuous thick winding with exposed nested curves, not a normal decal.
steps=241
a0=.0
def spiral(t,edge=0):
    rad=.041+.0149*t+edge
    return (rad*cos(t),.142+rad*sin(t))
verts=[]
for y in (-.315,.315):
    for edge in (-.006,.006):
        for i in range(steps):
            t=(i/(steps-1))*6.17
            x,z=spiral(t,edge)
            offset=.008*sin(3*t)
            verts.append((x,y+offset,z+.003*sin(6*t)))
faces=[]
for i in range(steps-1):
    for a,b in ((0,1),(1,3),(3,2),(2,0)):
        faces.append((a*steps+i,a*steps+i+1,b*steps+i+1,b*steps+i))
faces.extend(((0,steps,3*steps,2*steps),(steps-1,3*steps-1,4*steps-1,2*steps-1)))
obj=mesh(roll,'One continuous winding of heavy canvas',verts,faces,'Canvas',.002)
for f in obj.data.polygons:f.use_smooth=len(f.vertices)==4
for j in range(2):
    y=-.14+(.29*j)
    tube(roll,'Hemp packing tie '+str(j),[(.145*cos(2*pi*i/100),y+.016*i/100,.145+.145*sin(2*pi*i/100)) for i in range(102)],.010,'Hemp')
tube(roll,'Loose rope end on the floor',[(.132+i*.004,.143+i*.002,.014+.014*cos(i*pi/40)) for i in range(43)],.007,'Hemp')

for g,n in ((cloud,'SM_Cover_HandcutCloudFront'),(roll,'SM_Cover_RolledCanvasFront')):
    bpy.ops.object.select_all(action='DESELECT')
    for ob in g.objects:ob.select_set(True)
    bpy.context.view_layer.objects.active=next(iter(g.objects))
    bpy.ops.export_scene.fbx(filepath=str(HERE/(n+'.fbx')),use_selection=True,object_types={'MESH'},
                            apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',
                            axis_forward='-Y',axis_up='Z',bake_anim=False)
    print('COVER_BACKDROP_QA',n,len(g.objects))
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(HERE/'Cover_Backdrop.blend'),compress=True)
