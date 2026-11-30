"""Author and export the two handmade Stage Shift curtain-call props in Blender."""
from pathlib import Path
from math import sin,cos,pi,tau
from mathutils import Vector
import bpy, bmesh

ROOT=Path(__file__).resolve().parent
OUTPUT=ROOT/'Export'
OUTPUT.mkdir(exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
SCENE=bpy.context.scene
SCENE.unit_settings.system='METRIC'
PALETTE={'Tomato':(.58,.065,.04),'Stitch':(.86,.26,.15),'Leaf':(.15,.29,.065),'LeafRim':(.24,.38,.095),'Stem':(.20,.31,.075),
         'Kraft':(.52,.28,.12),'PaperEdge':(.73,.50,.25),'Ribbon':(.51,.065,.11),'PetalRose':(.72,.13,.21),
         'PetalCream':(.95,.73,.39),'PetalCoral':(.94,.34,.15),'FlowerHeart':(.73,.42,.05)}
MATS={}
for name,color in PALETTE.items():
    mat=bpy.data.materials.new(name); mat.diffuse_color=(*color,1);mat.use_nodes=True
    bs=mat.node_tree.nodes.get('Principled BSDF')
    bs.inputs['Base Color'].default_value=(*color,1);bs.inputs['Roughness'].default_value=.84
    MATS[name]=mat
def collection(name):
    c=bpy.data.collections.new(name); SCENE.collection.children.link(c);return c
def move(obj,c):
    for col in list(obj.users_collection):col.objects.unlink(obj)
    c.objects.link(obj)
def mesh(c,name,vs,fs,material,smooth=False):
    data=bpy.data.meshes.new(name);data.from_pydata(vs,[],fs);data.update()
    bm=bmesh.new();bm.from_mesh(data);bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces));bm.to_mesh(data);bm.free()
    obj=bpy.data.objects.new(name,data);c.objects.link(obj);data.materials.append(MATS[material])
    for face in data.polygons:face.use_smooth=smooth
    return obj
def ellipsoid(c,name,center,scale,material,axis=(0,0,1)):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=14,ring_count=8,location=center)
    ob=bpy.context.object;ob.name=name;move(ob,c)
    ob.scale=scale;ob.rotation_mode='QUATERNION';ob.rotation_quaternion=Vector(axis).to_track_quat('Z','Y')
    ob.data.materials.append(MATS[material])
    for p in ob.data.polygons:p.use_smooth=True
    return ob
def tube(c,name,pts,r,material,segments=6):
    pts=[Vector(p) for p in pts];verts=[]
    for j,p in enumerate(pts):
        direction=(pts[min(j+1,len(pts)-1)]-pts[max(j-1,0)]).normalized()
        q=direction.to_track_quat('Z','Y');rad=r[j] if isinstance(r,(tuple,list)) else r
        for i in range(segments):verts.append(p+q@Vector((rad*cos(tau*i/segments),rad*sin(tau*i/segments),0)))
    faces=[tuple(reversed(range(segments)))]
    for j in range(len(pts)-1):
        for i in range(segments):
            a=j*segments+i;b=j*segments+(i+1)%segments
            faces.append((a,b,b+segments,a+segments))
    faces.append(tuple(range((len(pts)-1)*segments,len(pts)*segments)))
    return mesh(c,name,verts,faces,material,True)
def leaf(c,name,base,tip,width,material,normal=(0,0,1)):
    base,tip=Vector(base),Vector(tip);normal=Vector(normal).normalized();side=(tip-base).cross(normal).normalized()
    vertices=[base]
    for t,w in ((.27,.78),(.57,1.),(.83,.60)):
        mid=base.lerp(tip,t)+normal*(.004*sin(t*pi))
        vertices.extend((mid+side*width*w,mid+normal*.0035,mid-side*width*w))
    vertices.append(tip)
    faces=[(0,1,2),(0,2,3),(7,10,8),(8,10,9)]
    for j in (1,4):
        faces.extend(((j,j+3,j+4,j+1),(j+1,j+4,j+5,j+2)))
    ob=mesh(c,name,vertices,faces,material,True); solid=ob.modifiers.new('Cut felt thickness','SOLIDIFY');solid.thickness=.0013
    tube(c,name+' | pressed midrib',[base,base.lerp(tip,.52)+normal*.007,base.lerp(tip,.87)+normal*.0036],(.0013,.001,.00065),'LeafRim')
    return ob
def tomato(c):
    n,m=60,24
    def p(theta,a,inflate=0.):
        sy=sin(theta); t=cos(theta)
        lobes=1+.048*cos(6*a+.2)*sy**1.25+.021*sin(3*a+.7)*sy
        r=(.093+inflate)*sy**.80*lobes
        return Vector((r*cos(a),.95*r*sin(a),(.076+inflate)*t-.012*max(0.,t)**12))
    verts=[p(0,0)]
    for j in range(1,m):
        for k in range(n):verts.append(p(pi*j/m,tau*k/n))
    verts.append(p(pi,0));last=len(verts)-1
    f=[(0,1+i,1+(i+1)%n) for i in range(n)]
    f +=[(1+j*n+i,1+(j+1)*n+i,1+(j+1)*n+(i+1)%n,1+j*n+(i+1)%n) for j in range(m-2) for i in range(n)]
    f +=[(last,1+(m-2)*n+(i+1)%n,1+(m-2)*n+i) for i in range(n)]
    mesh(c,'Stuffed lobed cloth body',verts,f,'Tomato',True)
    for i in range(6):
        a=(i+.5)*tau/6
        tube(c,'Tucked panel seam',[p(.24+j*.125,a+.018*sin(.24+j*.125),.00085) for j in range(21)],.00082,'Stitch',5)
    for i in range(5):
        a=tau*i/5+.24; length=.050+(i%3)*.004
        leaf(c,'Cut five-point green calyx',(0,0,.066),(length*cos(a),length*sin(a),.062-(i%2)*.003),.011,'Leaf')
    tube(c,'Short bent green stem',[(0,0,.061),(.003,-.003,.074),(.010,-.004,.089)],(.009,.008,.006),'Stem',9)
def bouquet(c):
    rows=5; steps=28; verts=[]
    for j in range(rows):
        t=j/(rows-1)
        for i in range(steps+1):
            u=i/steps; a=tau*u*1.15-.72
            r=(.018+.056*t)* (1+.053*cos(5*a)+.04*sin(3*a+.8)) + (.003+.004*t)*u
            z=-.146+t*.221+t**3*(.018*sin(a+.9)+.010*cos(3*a)+.013*u)
            verts.append((r*cos(a),r*.79*sin(a),z))
    faces=[(j*(steps+1)+i,j*(steps+1)+i+1,(j+1)*(steps+1)+i+1,(j+1)*(steps+1)+i) for j in range(rows-1) for i in range(steps)]
    ob=mesh(c,'Overlap-folded kraft paper sleeve',verts,faces,'Kraft',False)
    ob.data.materials.append(MATS['PaperEdge']);sol=ob.modifiers.new('Paper cut edge','SOLIDIFY');sol.thickness=.0019;sol.material_offset_rim=1
    for j in range(2):
        p=[(.033*cos(i*tau/24),.027*sin(i*tau/24),-.102+j*.006+.0018*sin(i*tau/24)) for i in range(25)]
        tube(c,'Double ribbon wrap',p,.0031,'Ribbon',7)
    ellipsoid(c,'Hand-tied knot',(.033,-.016,-.095),(.010,.008,.009),'Ribbon')
    for side in [-1,1]:
        o=Vector((.032,-.018,-.095))
        pts=[o,o+Vector((.023,-.024,side*.018)),o+Vector((.036,-.029,side*.011)),o+Vector((.022,-.021,side*.002)),o]
        tube(c,'Ribbon loop',pts,.0032,'Ribbon',6)
        tube(c,'Ribbon tail',[o,o+Vector((.018,side*.014,-.021)),o+Vector((.026,side*.020,-.055))],(.004,.0038,.0021),'Ribbon',6)
    blossoms=(((-.056,-.026,.134),(-.29,-.33,1),.046,'PetalRose',7),((.024,.026,.176),(.27,.29,1),.041,'PetalCream',7),((.059,-.042,.115),(.42,-.51,1),.036,'PetalCoral',6))
    for i,(origin,direction,radius,col,n) in enumerate(blossoms):
        z=Vector(direction).normalized();q=z.to_track_quat('Z','Y'); o=Vector(origin)
        stem_start=Vector(((i-1)*.008,-.004,-.184)); stem_end=o-z*.012
        tube(c,'Green wrapped stem',[stem_start,stem_start.lerp(stem_end,.51),stem_end],(.0045,.004,.0034),'Stem')
        ellipsoid(c,'Green felt sepals',o-z*.013,(.016,.016,.008),'Leaf',z)
        for j in range(n):
            a=tau*j/n+i*.35
            ray=q@Vector((cos(a),sin(a),0)); axis=(ray+z*(.22+.20*sin(j*2.3))).normalized()
            ellipsoid(c,'Scalloped felt petal',o+ray*radius*.53+z*.004,(radius*.33,radius*.23,radius*.51),col,axis)
        for j in range(4):
            a=j*tau/4+i*.42; ray=q@Vector((cos(a),sin(a),0))
            ellipsoid(c,'Pinched inner petal',o+ray*radius*.23+z*.013,(radius*.22,radius*.16,radius*.28),col,(ray*.60+z*.8))
        ellipsoid(c,'Mustard embroidered flower heart',o+z*.016,(radius*.26,radius*.26,.006),'FlowerHeart',z)
    for begin,end,n in (((-.025,-.021,.037),(-.107,-.047,.100),(0,-1,1)),((.025,.02,.049),(.093,.070,.136),(1,0,1)),
             ((-.022,.025,.089),(-.103,.065,.151),(0,1,1)),((.02,-.034,.057),(.017,-.096,.107),(0,-1,0))):
        leaf(c,'Scissor-cut bouquet leaf',begin,end,.018,'Leaf',n)

def export(c,asset):
    bpy.ops.object.select_all(action='DESELECT')
    clones=[]
    for source in c.objects:
        dup=source.copy();dup.data=source.data.copy();SCENE.collection.objects.link(dup);dup.select_set(True);clones.append(dup)
    bpy.context.view_layer.objects.active=clones[0]
    bpy.ops.object.convert(target='MESH'); bpy.ops.object.join()
    ob=bpy.context.object;ob.name=asset
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
    bpy.ops.object.mode_set(mode='EDIT');bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=1.15,island_margin=.007)
    bpy.ops.object.mode_set(mode='OBJECT')
    # Local origin remains world origin for stable end-over-end rotation in Unreal.
    assert len(ob.data.uv_layers)==1 and len(ob.data.polygons)>100
    print(asset,tuple(round(x,4) for x in ob.dimensions),len(ob.data.polygons),[m.name for m in ob.data.materials])
    bpy.ops.export_scene.fbx(filepath=str(OUTPUT/(asset+'.fbx')),use_selection=True,
        apply_unit_scale=True,axis_forward='-Y',axis_up='Z',add_leaf_bones=False,
        object_types={'MESH'},mesh_smooth_type='FACE',use_triangles=True)
    bpy.data.objects.remove(ob,do_unlink=True)
a=collection('01 | Tomato • stitched red cloth');tomato(a)
b=collection('02 | Bouquet • cut felt and kraft');bouquet(b)
for c,asset in ((a,'SM_Finale_Tomato'),(b,'SM_Finale_Bouquet')): export(c,asset)
for ob in b.objects:ob.location.x+=.30
# Non-destructive studio for previews only.
def point(ob,to):ob.rotation_euler=(Vector(to)-ob.location).to_track_quat('-Z','Y').to_euler()
studio=collection('99 | Preview rig (not exported)')
bpy.ops.object.camera_add(location=(.67,-.93,.54)); camera=bpy.context.object;move(camera,studio)
point(camera,(.15,0,.015));camera.data.type='ORTHO';camera.data.ortho_scale=.66;SCENE.camera=camera
for location,power,size,color in (((-.25,-.45,.68),36,.45,(1,.86,.76)),((.55,.34,.38),22,.34,(.75,.84,1)),((.21,-.55,.14),12,.29,(1,.92,.82))):
    bpy.ops.object.light_add(type='AREA',location=location);lamp=bpy.context.object;move(lamp,studio);point(lamp,(.15,0,0));lamp.data.energy=power;lamp.data.color=color;lamp.data.size=size
SCENE.world=bpy.data.worlds.new('Neutral preview');SCENE.world.use_nodes=True
SCENE.world.node_tree.nodes.get('Background').inputs[0].default_value=(.045,.037,.034,1)
SCENE.world.node_tree.nodes.get('Background').inputs[1].default_value=.65
SCENE.render.engine='CYCLES';SCENE.cycles.samples=24;SCENE.cycles.use_denoising=True
SCENE.render.resolution_x=900;SCENE.render.resolution_y=660;SCENE.render.resolution_percentage=100
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'StageFinaleProps.blend'),compress=True)
SCENE.render.filepath=str(ROOT.parent.parent/'Saved/StageShiftReview/Finale/Finale_Props_Studio.png')
bpy.ops.render.render(write_still=True)
