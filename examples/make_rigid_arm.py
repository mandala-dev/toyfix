"""Generate the Blender source for the ToyFix rigid-arm example."""
import math
import pathlib
import sys

import bpy
from mathutils import Vector


def material(name, color):
    result = bpy.data.materials.new(name)
    result.diffuse_color = (*color, 1.0)
    return result


def joint(name, location, parent=None):
    obj = bpy.data.objects.new(name, None)
    bpy.context.collection.objects.link(obj)
    obj.parent = parent
    obj.location = location
    return obj


def part(add, name, parent, location, scale, surface, rotation=(0, 0, 0)):
    add()
    obj = bpy.context.object
    obj.name = name
    obj.parent = parent
    obj.location = location
    obj.scale = scale
    obj.rotation_euler = rotation
    obj.data.materials.append(surface)
    return obj


def animate(node, keys):
    for frame, angles in keys:
        node.rotation_euler = tuple(math.radians(angle) for angle in angles)
        node.keyframe_insert(data_path="rotation_euler", frame=frame)


bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.resolution_x = 640
scene.render.resolution_y = 360
scene.render.resolution_percentage = 100
scene.render.fps = 24
scene.frame_end = 120

metal = material("Dark steel", (0.20, 0.28, 0.39))
amber = material("Safety orange", (0.96, 0.46, 0.12))
teal = material("Teal enamel", (0.11, 0.72, 0.76))
silver = material("Polished steel", (0.66, 0.74, 0.82))
cube = bpy.ops.mesh.primitive_cube_add
cylinder = bpy.ops.mesh.primitive_cylinder_add

base = joint("Base", (-1.45, 0, 0))
part(cylinder, "Pedestal", base, (0, 0, 0.12), (0.61, 0.61, 0.12), metal)
part(cylinder, "Turntable", base, (0, 0, 0.32), (0.39, 0.39, 0.14), silver)
shoulder = joint("Shoulder", (0, 0, 0.61), base)
part(cylinder, "Shoulder Housing", shoulder, (0, 0, 0), (0.32, 0.32, 0.21), metal)
part(cube, "Upper Link", shoulder, (0.95, 0, 0), (0.92, 0.22, 0.19), amber)
part(cube, "Upper Link Inset", shoulder, (0.94, 0, 0.19), (0.59, 0.12, 0.025), metal)

elbow = joint("Elbow", (1.90, 0, 0), shoulder)
part(cylinder, "Elbow Housing", elbow, (0, 0, 0), (0.30, 0.30, 0.23), silver,
     (math.pi / 2, 0, 0))
part(cube, "Forearm Link", elbow, (0.77, 0, 0), (0.74, 0.16, 0.15), teal)
wrist = joint("Wrist", (1.53, 0, 0), elbow)
part(cylinder, "Wrist Housing", wrist, (0, 0, 0), (0.23, 0.23, 0.16), metal)
for side, offset in (("Left", -0.18), ("Right", 0.18)):
    part(cube, f"{side} Gripper", wrist, (0.31, offset, 0), (0.27, 0.057, 0.075), silver)
    part(cube, f"{side} Grip Pad", wrist, (0.51, offset * 0.8, 0), (0.065, 0.06, 0.08), amber)

animate(shoulder, [(1, (0, -21, -25)), (40, (0, -32, 15)),
                   (82, (0, -12, 37)), (120, (0, -21, -25))])
animate(elbow, [(1, (0, 36, 0)), (40, (0, -20, 0)),
                (82, (0, 54, 0)), (120, (0, 36, 0))])
animate(wrist, [(1, (0, 0, -16)), (40, (0, 0, 30)),
                (82, (0, 0, -38)), (120, (0, 0, -16))])

bpy.ops.object.camera_add(location=(6.2, -9.0, 5.0))
camera = bpy.context.object
camera.rotation_euler = (Vector((0.1, 0, 1.72)) - camera.location).to_track_quat("-Z", "Y").to_euler()
camera.data.type = "ORTHO"
camera.data.ortho_scale = 7.55
scene.camera = camera
scene.frame_set(1)

target = pathlib.Path(sys.argv[sys.argv.index("--") + 1]).resolve()
bpy.ops.wm.save_as_mainfile(filepath=str(target))


