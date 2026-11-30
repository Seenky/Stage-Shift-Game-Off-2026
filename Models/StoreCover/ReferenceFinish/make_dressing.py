"""Build the unique small props seen in the reference, without changing gameplay assets."""
import bpy, math, os, ast, random
from pathlib import Path
from mathutils import Vector
root=Path(__file__).resolve().parent
bpy.ops.wm.open_mainfile(filepath=str(root/'Cover_ReferenceFinish.blend'))
scene=bpy.context.scene
mats={m.name:m for m in bpy.data.materials}
for name,col in {'Oak':(.39,.18,.065),'OakDark':(.22,.087,.026),'Velvet':(.22,.018,.035),'Hemp':(.32,.194,.086),'Canvas':(.39,.272,.162)}.items():
    m=mats.get(name) or bpy.data.materials.new(name);m.diffuse_color=(*col,1);mats[name]=m
fn={'collection','surface','box','exported'}
source=ast.parse((root/'make_props.py').read_text())
exec(compile(ast.Module(body=[s for s in source.body if isinstance(s,ast.FunctionDef) and s.name in fn],type_ignores=[]),str(root/'make_props.py'),'exec'))
def move(o,c,mat):
    for cc in list(o.users_collection):cc.objects.unlink(o)
    c.objects.link(o);o.data.materials.append(mats[mat]);return o
def cylinder(name,p,r,length,mat,c,axis=None):
    bpy.ops.mesh.primitive_cylinder_add(vertices=32,radius=r,depth=length,location=p)
    o=bpy.context.object;o.name=name
    if axis: o.rotation_euler=Vector(axis).to_track_quat('Z','Y').to_euler()
    move(o,c,mat)
    b=o.modifiers.new('Rounded edges','BEVEL');b.width=min(.003,r*.12);b.segments=2
    return o
def tube(name,points,r,mat,c):
    d=bpy.data.curves.new(name,'CURVE');d.dimensions='3D';d.resolution_u=10;d.bevel_depth=r;d.bevel_resolution=2
    s=d.splines.new('BEZIER');s.bezier_points.add(len(points)-1)
    for b,p in zip(s.bezier_points,points):b.co=p;b.handle_left_type='AUTO';b.handle_right_type='AUTO'
    o=bpy.data.objects.new(name,d);c.objects.link(o);d.materials.append(mats[mat])
    bpy.ops.object.select_all(action='DESELECT');o.select_set(True);bpy.context.view_layer.objects.active=o;bpy.ops.object.convert(target='MESH')
    return bpy.context.object
def star(name,c,p,size):
    x,y,z=p
    loop=[(x,y+math.sin(j*math.pi/5)*size*(1 if j%2==0 else .48),z+math.cos(j*math.pi/5)*size*(1 if j%2==0 else .48)) for j in range(10)]
    surface(name,loop,[tuple(range(10))],'Gold',c,.002)
c=collection('05 | Oak flight crate, diagonals and pinned star flag')
for i in range(6):
    z=.056+i*.114
    box('Front sawn board',(-.257,0,z),(.035,.651,.11),'OakDark' if i in (1,5) else 'Oak',c,.0021)
    for sign in (-1,1):box('Side sawn board',(0,sign*.325,z),(.505,.031,.11),'Oak',c,.002)
for sign in (-1,1):box('Standing corner brace',(-.282,sign*.302,.35),(.06,.06,.70),'Oak',c,.006)
for z in (.036,.663):box('Exposed horizontal rail',(-.286,0,z),(.06,.669,.067),'Oak',c,.004)
for d in (-1,1):
    o=box('Diagonal load brace',(-.321,0,.34),(.041,.075,.804),'OakDark',c,.004)
    o.rotation_euler.x=d*.72
box('Supported lid',(0,0,.716),(.57,.70,.054),'Oak',c,.006)
for y in (-.29,.29):
    box('Iron corner guard',(-.314,y,.69),(.029,.08,.046),'Iron',c,.002)
    cylinder('Domed pin',(-.337,y,.69),.011,.012,'Brass',c,(1,0,0))
verts=[]
for j in range(17):
    t=j/16
    for i in range(21):
        q=i/20
        # Lays on the box top before rolling over the edge of the front face.
        x=.12-.52*min(1.,t/.40)-.02*math.sin(q*13+5*t)*t
        y=-.36+.29*q+.029*math.sin(t*6)*q
        z=.752-.475*max(0.,(t-.40)/.60)+.023*math.sin(q*12+5*t)*(t+.25)
        verts.append((x,y,z))
faces=[(j*21+i,j*21+i+1,(j+1)*21+i+1,(j+1)*21+i) for j in range(16) for i in range(20)]
flag=surface('Heavy red cue flag',verts,faces,'Velvet',c,.007)
for p in flag.data.polygons:p.use_smooth=True
tube('Stitched gold edge',verts[-21:],.0037,'Gold',c)
star('Gold star applique',c,(-.427,-.212,.411),.083)
exported(c,'SM_Cover_ReferenceCrate')

c=collection('06 | Fly lines, pulley block and sandbag')
for i,(y,drop) in enumerate(((-.44,.73),(-.23,1.06))):
    tube('Hanging flax catenary',[(0,y-.26,2.54),(0,y-.20,2.03),(0,y-.10,1.65-drop*.30),(0,y+.10,1.56-drop*.30),(0,y+.30,1.82-drop*.10),(0,y+.35,2.46)],.019,'Hemp',c)
tube('Loaded fly line',[(0,.05,2.64),(0,.060,2.06),(.004,.046,1.51),(.007,.096,1.10)],.016,'Hemp',c)
tube('Return fly line',[(0,.24,2.64),(0,.24,2.19),(.005,.23,1.53),(.001,.16,1.09)],.014,'Hemp',c)
for x in (-.036,.034):
    cylinder('Pulley cheek',(x,.14,1.35),.13,.053,'Oak',c,(1,0,0))
cylinder('Dark pulley groove',(0,.14,1.35),.111,.099,'Iron',c,(1,0,0))
for z in (1.315,1.382):cylinder('Machined hub',(-.068,.14,z),.020,.014,'Brass',c,(1,0,0))
tube('Sandbag hanging eye',[(0,.14,1.20),(0,.115,1.074),(0,.14,1.005),(0,.165,1.074),(0,.142,1.20)],.019,'Iron',c)
verts=[]; n=32
for z,r in ((.56,.083),(.62,.146),(.76,.147),(.92,.105),(.996,.046),(1.032,.061)):
    for i in range(n):
        a=i*2*math.pi/n
        k=r*(1+.065*math.sin(a*7+z*6))
        verts.append((math.cos(a)*k*.75,.14+math.sin(a)*k,z))
faces=[tuple(reversed(range(n)))]
faces.extend((j*n+i,j*n+(i+1)%n,(j+1)*n+(i+1)%n,(j+1)*n+i) for j in range(5) for i in range(n))
faces.append(tuple(range(n*5,n*6)))
bag=surface('Gathered canvas counterweight',verts,faces,'Canvas',c)
for f in bag.data.polygons:f.use_smooth=True
pts=[(.048*math.cos(j*2*math.pi/44),.14+.053*math.sin(j*2*math.pi/44),.986) for j in range(45)]
tube('Bag lashing',pts,.008,'Hemp',c)
exported(c,'SM_Cover_ReferenceFlyRig')

c=collection('07 | Flax fringe tieback tassel')
for z,h,r in ((-.013,.028,.021),(-.039,.023,.030),(-.067,.030,.033)):
    cylinder('Tassel knot collar',(0,0,z),r,h,'Hemp',c)
r0=random.Random(21)
for i in range(42):
    a=(i%17)*2*math.pi/17; rad=.012+.011*(i//17)
    length=r0.uniform(.111,.139)
    tube('Fanned fringe yarn',[(rad*math.cos(a)*.74,rad*math.sin(a)*.74,-.066),
       (rad*math.cos(a)*.98,rad*math.sin(a)*.98,-.109),
       (rad*math.cos(a)*1.25,rad*math.sin(a)*1.19,-.066-length)],.0028,'Hemp',c)
exported(c,'SM_Cover_ReferenceTassel')

c=collection('08 | Hand-held rolled script')
verts=[]
for z,r in ((-.10,.026),(-.049,.035),(.061,.049),(.147,.055)):
    for i in range(65):
       a=i*2*math.pi/60
       rr=r*(1+.018*i/65)
       verts.append((rr*math.cos(a),rr*math.sin(a),z))
faces=[(j*65+i,j*65+i+1,(j+1)*65+i+1,(j+1)*65+i) for j in range(3) for i in range(64)]
paper=surface('Continuous curled scroll',verts,faces,'Paper',c,.0019)
for f in paper.data.polygons:f.use_smooth=True
exported(c,'SM_Cover_ReferenceScroll')
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(root/'Cover_ReferenceFinish.blend'),compress=True)
print('COVER_REF_DETAIL_MODELS_OK',sum(len(c.objects) for c in scene.collection.children))