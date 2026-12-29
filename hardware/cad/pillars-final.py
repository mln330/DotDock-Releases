import bpy,bmesh,pathlib
D=pathlib.Path('/tmp/dotdock-supportfree/all-collars')
bpy.ops.object.select_all(action='SELECT');bpy.ops.object.delete(use_global=False)
bpy.ops.wm.stl_import(filepath=str(D/'rear-pillars.stl'))
o=bpy.context.object
bpy.ops.object.mode_set(mode='EDIT');bpy.ops.mesh.select_all(action='SELECT');bpy.ops.mesh.separate(type='LOOSE');bpy.ops.object.mode_set(mode='OBJECT')
keep=[]
for o in list(bpy.context.scene.objects):
 if o.type!='MESH':continue
 b=bmesh.new();b.from_mesh(o.data);vol=b.calc_volume(signed=True);nm=sum(not e.is_manifold for e in b.edges);b.free()
 assert nm==0
 if -.25<vol<0:
  print('Filled tiny enclosed CAD sliver',vol,flush=True);bpy.data.objects.remove(o,do_unlink=True)
 else:keep.append((o,vol))
assert len(keep)==1 and keep[0][1]>0
o=keep[0][0];bpy.ops.object.select_all(action='DESELECT');o.select_set(True);bpy.context.view_layer.objects.active=o
bpy.ops.wm.stl_export(filepath=str(D/'02-Graphite-Portrait-Stand-CONTINUOUS-POSTS.stl'),ascii_format=False,export_selected_objects=True)
