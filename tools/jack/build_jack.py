"""Blender (background) entry: builds Jack, writes assets/jack.jbm and preview pictures.
blender -b --factory-startup --python tools/jack/build_jack.py -- <preview folder> [pose]
"""
import os
import sys
import math
import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import jack_model as jm  # noqa: E402

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = args[0] if args else os.path.join(HERE, "preview")
os.makedirs(OUT, exist_ok=True)
ROOT = os.path.dirname(os.path.dirname(HERE))

m, P, N, T = jm.build()
os.makedirs(os.path.join(ROOT, "assets"), exist_ok=True)
tex = jm.face_texture()
jm.export(os.path.join(ROOT, "assets", "jack.jbm"), m, P, N, T, tex)
print("JACK: %d vertices, %d triangles, %d bones" % (len(P), len(T), len(jm.NAMES)))

bpy.ops.wm.read_factory_settings(use_empty=True)
mesh = bpy.data.meshes.new("Jack")
mesh.from_pydata(P.tolist(), [], T.tolist())
mesh.update()
attr = mesh.color_attributes.new("Col", "BYTE_COLOR", "POINT")
for i, c in enumerate(m.c):
    attr.data[i].color_srgb = (c[0] / 255, c[1] / 255, c[2] / 255, c[3] / 255)
uvl = mesh.uv_layers.new(name="UV")
for li, loop in enumerate(mesh.loops):
    uvl.data[li].uv = (m.uv[loop.vertex_index][0], 1 - m.uv[loop.vertex_index][1])
th_, tw_ = tex.shape[:2]
img = bpy.data.images.new("Face", tw_, th_)
px = np.concatenate([tex[::-1].astype(np.float32) / 255, np.ones((th_, tw_, 1), np.float32)], axis=2)
img.pixels.foreach_set(px.ravel())

for poly in mesh.polygons:
    poly.use_smooth = True
obj = bpy.data.objects.new("Jack", mesh)
scene = bpy.context.scene
scene.collection.objects.link(obj)
mat = bpy.data.materials.new("JackMat")
mat.use_nodes = True
nt = mat.node_tree
bsdf = nt.nodes["Principled BSDF"]
bsdf.inputs["Roughness"].default_value = 0.75
vc = nt.nodes.new("ShaderNodeVertexColor"); vc.layer_name = "Col"
it = nt.nodes.new("ShaderNodeTexImage"); it.image = img
mix = nt.nodes.new("ShaderNodeMix"); mix.data_type = "RGBA"
nt.links.new(vc.outputs["Alpha"], mix.inputs["Factor"])
nt.links.new(it.outputs["Color"], mix.inputs["A"])
nt.links.new(vc.outputs["Color"], mix.inputs["B"])
nt.links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])
obj.data.materials.append(mat)

scene.render.engine = "BLENDER_EEVEE"
for ang, en in ((( 50, 0, 40), 3.0), ((60, 0, 200), 1.5), ((-20, 0, 120), 1.0)):
    ld = bpy.data.lights.new("L", "SUN"); ld.energy = en
    lo = bpy.data.objects.new("L", ld); lo.rotation_euler = [math.radians(x) for x in ang]; scene.collection.objects.link(lo)
scene.render.resolution_x, scene.render.resolution_y = 700, 1000
world = bpy.data.worlds.new("W"); scene.world = world
world.use_nodes = True; world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.05, 0.05, 0.06, 1)
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 1.0
scene.view_settings.view_transform = "Standard"
cam_data = bpy.data.cameras.new("Cam"); cam_data.type = "ORTHO"; cam_data.ortho_scale = 185
cam = bpy.data.objects.new("Cam", cam_data); scene.collection.objects.link(cam); scene.camera = cam

views = {"front": (0,), "side": (90,), "q34": (35,), "back": (180,)}
for name, (yaw,) in views.items():
    a = math.radians(yaw)
    cam.location = (400 * math.cos(a), 400 * math.sin(a), 88)
    cam.rotation_euler = (math.radians(90), 0, a + math.radians(90))
    scene.render.filepath = os.path.join(OUT, "jack_%s.png" % name)
    bpy.ops.render.render(write_still=True)
# close-ups: head and hand
cam_data.ortho_scale = 34
cam.location = (300, 0, 158); cam.rotation_euler = (math.radians(90), 0, math.radians(90))
scene.render.filepath = os.path.join(OUT, "jack_head.png"); bpy.ops.render.render(write_still=True)
cam.location = (260 * math.cos(0.6), 260 * math.sin(0.6), 158); cam.rotation_euler = (math.radians(90), 0, 0.6 + math.radians(90))
scene.render.filepath = os.path.join(OUT, "jack_head34.png"); bpy.ops.render.render(write_still=True)
cam_data.ortho_scale = 30
h = jm.B("Bip01_L_Hand")
cam.location = (h[0], h[1] + 5, h[2] + 200); cam.rotation_euler = (0, 0, math.radians(90))
scene.render.filepath = os.path.join(OUT, "jack_hand_top.png"); bpy.ops.render.render(write_still=True)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "jack_preview.blend"))
