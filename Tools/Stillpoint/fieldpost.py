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
# Slim perimeter emitters. The 25 cm collision core stays in the level.
box(0,0,160,26,26,320,steel,4)
box(0,0,25,32,34,50,dark,4)
box(0,0,304,31,31,32,dark,4)
for h in (49,285):
    box(0,0,h,29,29,6,yellow,1)
for side in (-1,1):
    box(0,side*13,165,17,4,213,dark,1.75)
    box(0,side*15,165,5,1.5,190,'62DBEF',.6)
    for z in (24,32,40,300,308):
        box(0,side*17,z,17,2,2,silver,.5)
    for z in (61,271):
        for x in (-6,6):disk(x,side*15,z,1.6,2,silver,6)
export('SM_FieldPost')

