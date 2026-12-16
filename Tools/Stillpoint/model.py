import bpy as b, os, math
from math import pi, sin, cos
from mathutils import Vector
folder=os.path.dirname(os.path.abspath(__file__))
b.ops.wm.read_factory_settings(use_empty=True)
s=b.context.scene
s.unit_settings.system='METRIC'
s.unit_settings.scale_length=.01
steel='65757B';dark='303840';void='131D25';cream='B8B5A7';yellow='DFA14F';silver='95A5AB';teal='398B8A'
def finish(o,color,bevel=0):
    if bevel:
        m=o.modifiers.new('Edge breaks','BEVEL')
        m.width=bevel;m.segments=3;m.limit_method='ANGLE';m.harden_normals=True
        b.ops.object.modifier_apply(modifier=m.name)
    c=tuple((int(color[i:i+2],16)/255)**2.2 for i in (0,2,4))+(1,)
    a=o.data.color_attributes.new(name='Paint',type='BYTE_COLOR',domain='POINT')
    for p in a.data:p.color=c
    o.data.color_attributes.active_color=a
    return o
# x along wall, -y faces aisle. Blender units in cm.
def box(x,y,z,l,w,h,c,bv=0):
    b.ops.mesh.primitive_cube_add(size=1,location=(x,-y,z))
    o=b.context.object;o.scale=(l,w,h)
    b.ops.object.transform_apply(location=False,rotation=False,scale=True)
    return finish(o,c,bv)
def disk(x,y,z,r,d,c,n=48):
    b.ops.mesh.primitive_cylinder_add(vertices=n,radius=r,depth=d,location=(x,-y,z),rotation=(pi/2,0,0))
    return finish(b.context.object,c)
def hoop(x,y,z,r,w,c):
    b.ops.mesh.primitive_torus_add(major_radius=r,minor_radius=w,major_segments=48,minor_segments=6,location=(x,-y,z),rotation=(pi/2,0,0))
    return finish(b.context.object,c)
def export(name):
    b.ops.object.select_all(action='SELECT')
    b.ops.object.join()
    o=b.context.object;o.name=name
    b.ops.object.transform_apply(location=True,rotation=True,scale=True)
    b.ops.export_scene.fbx(filepath=os.path.join(folder,name+'.fbx'),object_types={'MESH'},bake_anim=False,colors_type='LINEAR',axis_forward='-Y',axis_up='Z')
    print(name,len(o.data.vertices))
    b.ops.object.delete()
box(0,4,0,248,14,131,dark,6)
box(0,11,0,241,7,125,cream,3)
box(0,14,0,233,5,115,steel,2)
box(0,15,58,234,5,4,yellow,1)
for x in [-58,58]:
    disk(x,17,0,54,3,void)
    hoop(x,20,0,52,3,dark);hoop(x,22,0,49,1,silver)
    for i in range(9):
        a=i*2*pi/9
        o=box(x+29*cos(a),20,29*sin(a),36,3,12,steel,1.35)
        o.rotation_euler=(.25,-a-.25,0)
    disk(x,22,0,14,6,dark);disk(x,25,0,9,2,yellow)
    for r in [17,27,37,46]:hoop(x,27,0,r,.83,dark)
    for i in range(4):
        o=box(x,27,0,101,2,1.7,dark)
        o.rotation_euler.y=i*pi/4
    for a in [-1,1]:
        for k in [-1,1]: disk(x+49*a,17,k*49,2.6,3,dark,6)
export('SM_ShelterExhaust')
# Folded steel ribs, with a swept curved knee into the ceiling.
path=[(0,0,14),(120,0,14),(132,0,9),(380,0,9),(424,0,12),(450,0,12)]
for j in range(1,13):
    a=j*pi/24
    path.append((450+138*sin(a),138*(1-cos(a)),12))
path.append((588,202,12))
def channel(x,w,offset,thick,c):
    v=[];f=[]
    for i,(z,y,d) in enumerate(path):
        ang=max(0,min(pi/2,(i-5)*pi/24))
        for dx,r in [(-w,0),(w,0),(w,thick),(-w,thick)]:
            h=offset+r+(d-12)
            v.append((x+dx,-y-h*cos(ang),z-h*sin(ang)))
        if i:
            for k in range(4):
                a=(i-1)*4+k;j=(i-1)*4+(k+1)%4
                f.append((a,j,j+4,a+4))
    m=b.data.meshes.new('Formed rail');m.from_pydata(v,[],f);m.update()
    o=b.data.objects.new('Channel',m);s.collection.objects.link(o)
    b.context.view_layer.objects.active=o;o.select_set(True)
    finish(o,c)
channel(0,12,0,9,dark)
for x in [-10,10]:channel(x,2.5,5,10,silver)
channel(0,4,9,1.1,steel)
box(0,10,69,30,18,138,steel,3)
box(0,20,97,28,4,13,yellow,1.8)
box(0,10,406,29,20,51,cream,3)
for z in (10,124,391,420):
    for x in (-9,9):disk(x,20,z,2.2,3,dark,6)
export('SM_ArcBrace')
# Fixture surround, open center leaves the switchable diffuser visible.
for side in (-1,1):
    box(19*side,0,0,11,206,15,steel,3)
    box(15*side,0,-5,3,186,6,silver,1)
    box(0,96*side,0,42,11,16,dark,2)
    box(0,96*side,-8,22,6,2,yellow,.8)
    for i in range(-8,9): box(20*side,i*9,-7.6,5,4,1,void)
export('SM_LinearFrame')

