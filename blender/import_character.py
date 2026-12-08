"""Convert a single skinned Blender or FBX character to portable ToyFix scene data."""
import argparse
import json
import math
from pathlib import Path
import sys

import bpy
from mathutils import Matrix

sys.path.insert(0, str(Path(__file__).resolve().parent))
from export_toyfix import BLENDER_TO_WORLD, imported_node_name, line, matrix_values, write_mesh


def convert(source, output, name, diffuse_image=None):
    extension = source.suffix.lower()
    if extension == ".blend":
        bpy.ops.wm.open_mainfile(filepath=str(source.resolve()), load_ui=False, use_scripts=False)
    elif extension == ".fbx":
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=str(source.resolve()))
    else:
        raise ValueError("Choose a .blend or .fbx file")
    image = bpy.data.images.get(diffuse_image) if diffuse_image else None
    if diffuse_image and not image:
        raise ValueError(f"No Blender image named {diffuse_image}")
    scene = bpy.context.scene
    meshes = [node for node in scene.objects if node.type == "MESH"]
    if len(meshes) != 1:
        raise ValueError("Choose a file with one skinned character mesh")
    node = meshes[0]
    deformers = [modifier for modifier in node.modifiers
                 if modifier.type == "ARMATURE" and modifier.object]
    if len(deformers) != 1:
        raise ValueError("The character must have one armature modifier")
    rig = deformers[0].object
    animation = rig.animation_data
    if not animation or not animation.action:
        raise ValueError("The imported skeleton has no animation action")

    actions = [animation.action]
    # FBX takes imported as actions on this same set of bones.
    for action in bpy.data.actions:
        if action in actions or not action.name.startswith(rig.name + "|"):
            continue
        if any(curve.data_path.startswith('pose.bones[') for curve in action.fcurves):
            actions.append(action)

    fps = scene.render.fps / scene.render.fps_base
    bone_names = [bone.name for bone in rig.data.bones if bone.use_deform]
    if not bone_names or len(bone_names) > 512:
        raise ValueError("The character needs between 1 and 512 deform bones")
    indices = {name: index for index, name in enumerate(bone_names)}
    groups = {group.index: indices[group.name] for group in node.vertex_groups if group.name in indices}
    weights = {}
    for vertex in node.data.vertices:
        entries = [(groups[group.group], group.weight) for group in vertex.groups
                   if group.group in groups and group.weight > 0]
        if entries:
            weights[vertex.index] = entries
    if not weights:
        raise ValueError("The character has no skin weights")
    if len(weights) > 1_000_000 or len(actions) > 128:
        raise ValueError("Character exceeds the ToyFix import limits")
    if any(not math.isfinite(weight) for entries in weights.values() for _, weight in entries):
        raise ValueError("The character contains an invalid skin weight")

    animation.use_nla = False
    armature_bind = rig.matrix_world.copy()
    mesh_bind = BLENDER_TO_WORLD @ node.matrix_world
    world_to_blender = BLENDER_TO_WORLD.inverted()
    inverse_bind = {bone: rig.data.bones[bone].matrix_local.inverted() @ armature_bind.inverted()
                    @ world_to_blender for bone in bone_names}
    mesh = node.data.copy()
    mesh.transform(mesh_bind)
    bpy.context.view_layer.update()
    starts = [math.floor(action.frame_range[0]) for action in actions]
    ends = [math.ceil(action.frame_range[1]) for action in actions]
    longest = max(end - start + 1 for start, end in zip(starts, ends))
    if longest > 100000 or sum(end - start + 1 for start, end in zip(starts, ends)) * len(bone_names) > 1000000:
        raise ValueError("Character clip data exceeds the ToyFix import limits")

    output.parent.mkdir(parents=True, exist_ok=True)
    node_name = imported_node_name(name or node.name)
    view = Matrix.Translation((0, -1, -5))
    projection = (2, 0, 0, 0, 0, 3.55556, 0, 0, 0, 0, -1.002, -1, 0, 0, -.2002, 0)
    with output.open("w", encoding="utf-8", newline="\n") as out:
        print("TOYFIX 3", file=out)
        print(640, 360, format(fps, ".12g"), 1, longest, 1, file=out)
        write_mesh(out, output, node_name, mesh, -1, [], {}, diffuse_image=image)
        for _ in range(longest):
            line(out, matrix_values(view))
            line(out, projection)
        print("SKINS 4 1", file=out)
        print(0, len(bone_names), len(weights), len(actions), file=out)
        for point, entries in weights.items():
            print(point, len(entries), end=" ", file=out)
            line(out, (item for entry in entries for item in entry))
        used_names = set()
        for action, first, last in zip(actions, starts, ends):
            animation.action = action
            name = action.name.rsplit("|", 1)[-1]
            if not name or name in used_names:
                name = action.name
            used_names.add(name)
            print(json.dumps(name, ensure_ascii=False), format(fps, ".12g"), last-first+1, file=out)
            for frame in range(first, last + 1):
                scene.frame_set(frame)
                evaluated = rig.evaluated_get(bpy.context.evaluated_depsgraph_get())
                to_world = BLENDER_TO_WORLD @ evaluated.matrix_world
                for bone in bone_names:
                    line(out, matrix_values(to_world @ evaluated.pose.bones[bone].matrix @ inverse_bind[bone]))
        print(0, 0, file=out)  # No movie placement or scene-node controls.
        print(len(bone_names), 0, file=out)
        for name in bone_names:
            bone = rig.data.bones[name]
            parent = bone.parent
            while parent and parent.name not in indices:
                parent = parent.parent
            pivot = inverse_bind[name].inverted().translation
            print(json.dumps(name, ensure_ascii=False), indices[parent.name] if parent else -1, 0, end=" ", file=out)
            line(out, pivot)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--name")
    parser.add_argument("--diffuse-image", help="Blender image datablock to use for diffuse color")
    args = parser.parse_args(sys.argv[sys.argv.index("--")+1:])
    convert(args.source, args.output, args.name, args.diffuse_image)
