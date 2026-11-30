"""Editable hero Fresnel and oil lantern; dimensions in metres, Fresnel points +X."""
from math import cos, pi, sin
from pathlib import Path
import bpy
import bmesh
from mathutils import Vector

HERE = Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
palette = dict(Iron=(.055,.046,.039), Brass=(.38,.206,.074),
               Lens=(1.,.66,.28), Soot=(.021,.016,.014))
for name, rgb in palette.items():
    bpy.data.materials.new(name).diffuse_color = (*rgb, 1.)

def collection(label):
    c = bpy.data.collections.new(label)
    scene.collection.children.link(c)
    return c

def part(name, vertices, faces, slot, group, smooth=True):
    data = bpy.data.meshes.new(name)
    data.from_pydata(vertices, [], faces)
    data.validate()
    bm = bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    assert all(edge.is_manifold for edge in bm.edges), name
    bm.to_mesh(data)
    bm.free()
    data.update()
    obj = bpy.data.objects.new(name, data)
    group.objects.link(obj)
    data.materials.append(bpy.data.materials[slot])
    for f in data.polygons:
        f.use_smooth = smooth
    uv = data.uv_layers.new(name='UVMap')
    for face in data.polygons:
        normal = face.normal
        drop = max(range(3), key=lambda i: abs(normal[i]))
        a, b = [i for i in range(3) if i != drop]
        for index in face.loop_indices:
            p = data.vertices[data.loops[index].vertex_index].co
            uv.data[index].uv = (.5 + 2*p[a], .5 + 2*p[b])
    return obj

def lathe(name, profile, slot, group, axis='X', center=(0,0,0), sides=96):
    # Positive radii and a closed profile give a clean machined rim or cap.
    verts = []
    for h, r in profile:
        assert r > 0
        for i in range(sides):
            t = 2*pi*i/sides
            x,y = r*cos(t),r*sin(t)
            p = (h,x,y) if axis=='X' else (x,y,h)
            verts.append(tuple(a+b for a,b in zip(p,center)))
    faces = [((j*sides)+i,(j*sides)+(i+1)%sides,((j+1)%len(profile))*sides+(i+1)%sides,
              ((j+1)%len(profile))*sides+i) for j in range(len(profile)) for i in range(sides)]
    obj = part(name,verts,faces,slot,group)
    uv = obj.data.uv_layers.active
    for f in obj.data.polygons:
        j,i = divmod(f.index,sides)
        # Assign from the actual loop indices: normals may have flipped faces.
        for k in f.loop_indices:
            v = obj.data.loops[k].vertex_index
            ring,s = divmod(v,sides)
            uv.data[k].uv = ((s if s or i!=sides-1 else sides)/sides,
                             (ring if ring or j!=len(profile)-1 else len(profile))/len(profile))
    return obj

def bar(name,path,r,slot,group,sides=16,closed=False):
    p=[Vector(x) for x in path]
    verts=[]
    for i,v in enumerate(p):
        t=(p[(i+1)%len(p)]-p[i-1]).normalized() if closed else (p[min(i+1,len(p)-1)]-p[max(i-1,0)]).normalized()
        reference=Vector((0,1,0)) if abs(t.y)<.9 else Vector((0,0,1))
        normal=t.cross(reference).normalized()
        binormal=t.cross(normal).normalized()
        verts.extend(tuple(v+r*(normal*cos(2*pi*j/sides)+binormal*sin(2*pi*j/sides))) for j in range(sides))
    rings=len(p) if closed else len(p)-1
    faces=[(i*sides+j,i*sides+(j+1)%sides,((i+1)%len(p))*sides+(j+1)%sides,((i+1)%len(p))*sides+j)
           for i in range(rings) for j in range(sides)]
    if not closed:
        faces.extend([tuple(reversed(range(sides))),tuple((len(p)-1)*sides+j for j in range(sides))])
    return part(name,verts,faces,slot,group)

def cap(name,h,r,slot,g,axis='Z',center=(0,0,0)):
    return lathe(name,[(h-.009,.001),(h-.009,r*.89),(h-.006,r),(h+.005,r),(h+.011,r*.86),(h+.011,.001)],
                 slot,g,axis,center)

stage=collection('01 | Fresnel / lens origin, +X optical axis')
lathe('Spin-formed steel body with rear rolled lip',
      [(-.422,.069),(-.421,.130),(-.413,.165),(-.387,.184),(-.343,.191),(-.034,.193),
       (-.020,.181),(-.023,.169),(-.341,.169),(-.373,.157),(-.397,.110),(-.398,.069)],'Iron',stage)
lathe('Front cast brass bezel',
      [(-.052,.180),(-.046,.206),(-.030,.213),(.005,.214),(.015,.206),(.018,.181),(.007,.173),(-.035,.171)],'Brass',stage)
lathe('Soot black lens gasket',[(-.018,.158),(-.019,.181),(.013,.181),(.015,.159)],'Soot',stage)
lens=[(-.028,.0003),(-.028,.172),(.009,.172)]
for i in range(13,0,-1):
    r=.168*i/13
    z=.024-.015*(r/.168)**2
    lens.extend(((z-.0015,r),(z,r-.0011)))
lens.append((.026,.0003))
lathe('Convex stepped Fresnel glass',lens,'Lens',stage)
cap('Back cap',-.414,.142,'Iron',stage,'X')
for j in range(16):
    a=j*2*pi/16
    bar('Rear heat grille %02d'%j,[(-.36+i*.013,.191*cos(a),.191*sin(a)) for i in range(21)],.005,'Soot',stage,12)
for j in range(6):
    a=j*2*pi/6
    cap('Bezel screw %02d'%j,.016,.009,'Soot',stage,'X',(0,.195*cos(a),.195*sin(a)))
for side in (-1,1):
    bar('Yoke arm %s'%side,[(-.230,side*y,z) for y,z in ((.182,.008),(.250,.008),(.267,.024),(.271,.214),(.260,.270),(.227,.294),
        (.185,.300),(.082,.300),(0.,.300))],.015,'Brass',stage)
    bar('Locking knob %s'%side,[(-.230,side*.151,.008),(-.230,side*.265,.008),(-.230,side*.289,.008)],.045,'Iron',stage,32)
bar('Cable loop', [(-.20-.022*sin(i*pi/24),.238+.062*sin(i*pi/24),.29-i*.016) for i in range(25)],.006,'Soot',stage)
bar('Top clamp', [(-.230,0,.288),(-.230,0,.403),(-.264,0,.417),(-.300,0,.411)],.022,'Iron',stage,24)

oil=collection('02 | Caged oil lantern / floor pivot')
lathe('Weighted stepped base',[(0,.001),(0,.123),(.006,.137),(.024,.137),(.030,.126),(.047,.118),
                                (.057,.094),(.063,.047),(.063,.001)],'Iron',oil,'Z')
lathe('Bronze tank shoulder',[(.021,.093),(.023,.129),(.040,.128),(.054,.107),(.060,.071),(.064,.068)],'Brass',oil,'Z')
lathe('Vented spun roof',[(.283,.081),(.284,.112),(.295,.119),(.310,.110),(.328,.082),
                           (.342,.048),(.367,.043),(.372,.033),(.369,.023),(.341,.025),(.309,.067)],'Iron',oil,'Z')
lathe('Chimney lip',[(.357,.027),(.358,.045),(.367,.047),(.375,.041),(.377,.029)],'Brass',oil,'Z')
for i,h in enumerate((.067,.105,.195,.266,.280)):
    r=(.104,.111,.116,.106,.114)[i]
    lathe('Cage hoop %02d'%i,[(h-.004,r-.005),(h-.006,r+.003),(h-.002,r+.007),
                              (h+.005,r+.006),(h+.007,r-.001),(h+.004,r-.005)],'Iron' if i in (1,2,3) else 'Brass',oil,'Z')
for i in range(8):
    a=i*2*pi/8
    p=[(r*cos(a),r*sin(a),z) for r,z in ((.105,.065),(.110,.082),(.116,.181),(.113,.218),(.106,.270),(.100,.286))]
    bar('Rounded cage upright %02d'%i,p,.0057,'Iron',oil)
# Glass contact fittings are separate. Open cage uses the actual light and emissive flame,
# with no opaque fake amber window hiding the wick.
lathe('Wick burner',[(.060,.001),(.060,.053),(.069,.053),(.074,.035),(.091,.031),(.091,.001)],'Brass',oil,'Z')
lathe('Warm flame',[(.085,.002),(.093,.018),(.125,.021),(.154,.011),(.178,.0012)],'Lens',oil,'Z',sides=64)
bar('Rounded hinged handle',[(.054*cos(j*2*pi/48),0,.389+.043*sin(j*2*pi/48)) for j in range(48)],
    .006,'Iron',oil,18,True)
for i in range(4):
    a=i*2*pi/4
    cap('Roof cap rivet %02d'%i,.294,.006,'Brass',oil,'Z',(.107*cos(a),.107*sin(a),0))

for group,name in ((stage,'SM_Cover_FresnelMachined'),(oil,'SM_Cover_LanternMachined')):
    bpy.ops.object.select_all(action='DESELECT')
    for obj in group.objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active=next(iter(group.objects))
    bpy.ops.export_scene.fbx(filepath=str(HERE/(name+'.fbx')),use_selection=True,object_types={'MESH'},
                            apply_unit_scale=True,apply_scale_options='FBX_SCALE_UNITS',
                            axis_forward='-Y',axis_up='Z',bake_anim=False)
    print('LAMP_QA',name,len(group.objects),sum(len(o.data.polygons) for o in group.objects),
          sorted({m.name for o in group.objects for m in o.data.materials}))
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(HERE/'Cover_Lamps.blend'),compress=True)
