"""Generate a small Blender project for trying the ToyFix workflow."""
import math
import pathlib
import sys

import bpy
from mathutils import Vector

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.resolution_x = 640
scene.render.resolution_y = 360
scene.render.resolution_percentage = 100
scene.render.fps = 24
scene.frame_end = 72

bpy.ops.mesh.primitive_cube_add(location=(-1.1, 0, 0))
cube = bpy.context.object
cube.name = "Textured Cube"
material = bpy.data.materials.new("Checker")
material.use_nodes = True
image = bpy.data.images.new("Checker", width=32, height=32)
image.pixels = [
    component
    for y in range(32) for x in range(32)
    for component in ((0.12, 0.56, 0.76, 1.0) if (x // 4 + y // 4) % 2
                      else (0.9, 0.86, 0.70, 1.0))
]
image.pack()
texture = material.node_tree.nodes.new("ShaderNodeTexImage")
texture.image = image
material.node_tree.links.new(texture.outputs["Color"],
                             material.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
cube.data.materials.append(material)

bpy.ops.mesh.primitive_uv_sphere_add(location=(1.15, 0, 0))
sphere = bpy.context.object
sphere.name = "Shader Sphere"
for face in sphere.data.polygons:
    face.use_smooth = True

bpy.ops.object.camera_add()
camera = bpy.context.object
scene.camera = camera
camera.data.lens = 42
for frame, angle in [(1, -8), (72, 14)]:
    angle = math.radians(angle)
    camera.location = (7 * math.sin(angle), -7 * math.cos(angle), 3.5)
    camera.rotation_euler = (-Vector(camera.location)).to_track_quat("-Z", "Y").to_euler()
    camera.keyframe_insert(data_path="location", frame=frame)
    camera.keyframe_insert(data_path="rotation_euler", frame=frame)

scene.frame_set(1)
target = pathlib.Path(sys.argv[sys.argv.index("--") + 1]).resolve()
bpy.ops.wm.save_as_mainfile(filepath=str(target))
