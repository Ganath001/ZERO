import bpy as b,struct,os,math
from mathutils import Vector
folder=os.path.abspath(os.path.join(b.path.abspath('//'),'../../Content/RosterArt/Field'))
os.makedirs(folder,exist_ok=True)
names=['Sidewinder','Hornet','Wasp','Ranger','AK-9 Vermillion','Needle','Longshot']
for ob in b.context.scene.objects:
 if ob.type=='CURVE':ob.data.resolution_u=4;ob.data.bevel_resolution=2
 for q in ob.modifiers:
  if q.type=='BEVEL':q.segments=2
dg=b.context.evaluated_depsgraph_get()
for i,n in enumerate(names):
 data=[];inds=[];idx={}
 for ob in b.data.objects[n].children:
  if ob.type not in ['MESH','CURVE']:continue
  obj=ob.evaluated_get(dg);me=obj.to_mesh();me.calc_loop_triangles()
  mat=ob.active_material;p=mat.node_tree.nodes.get('Principled BSDF')
  color=mat.diffuse_color[:3];glow=p.inputs['Emission Strength'].default_value>1
  rough=p.inputs['Roughness'].default_value;met=p.inputs['Metallic'].default_value
  matx=ob.matrix_local;norm=matx.to_3x3().inverted_safe().transposed()
  def point(v):return (-v.x,v.y,v.z)
  for tri in me.loop_triangles:
   for j in tri.loops:
    pos=matx@me.vertices[me.loops[j].vertex_index].co
    normal=(norm@me.corner_normals[j].vector).normalized()
    c=color
    if mat.name in ('Fawn','Sage'):
     t=math.sin(pos.x*1.5+pos.z*3+math.sin(pos.y*4+pos.x*2.7))
     c=(.15,.185,.115) if t<-.24 else (.48,.34,.214) if t<.66 else (.26,.29,.21)
    key=struct.pack('<6f4B2f',*point(pos),*point(normal),*[round(255*v**(1/2.2)) for v in c],255 if glow else 0,met,rough)
    if key not in idx:idx[key]=len(data);data.append(key)
    inds.append(idx[key])
  obj.to_mesh_clear()
 with open(os.path.join(folder,str(i)+'.zsf'),'wb') as f:
  f.write(struct.pack('<4sii',b'ZSF1',len(data),len(inds)));f.write(b''.join(data));f.write(struct.pack('<%di'%len(inds),*inds))
 print(n,len(data),len(inds))
