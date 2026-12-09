"""ToyFix scene export for Blender's File menu and background mode."""
bl_info = {
    "name": "ToyFix Scene Exporter",
    "author": "ToyFix contributors",
    "version": (1, 0, 0),
    "blender": (4, 0, 0),
    "location": "File > Export > ToyFix Scene (.toyfix)",
    "description": "Export evaluated meshes, UV textures, rigid animation and the active camera",
    "category": "Import-Export",
}

import filecmp
import hashlib
import json
import pathlib
import shutil
import sys
import tempfile

import bpy
from bpy.props import StringProperty
from bpy_extras.io_utils import ExportHelper

from mathutils import Matrix


BLENDER_TO_WORLD = Matrix(((1, 0, 0, 0), (0, 0, 1, 0),
                           (0, -1, 0, 0), (0, 0, 0, 1)))


def matrix_values(matrix):
    return (matrix[row][col] for col in range(4) for row in range(4))


def line(output, values):
    print(" ".join(format(value, ".9g") for value in values), file=output)


def texture_image(material):
    if not material or not material.use_nodes:
        return None
    for node in material.node_tree.nodes:
        if node.type == "BSDF_PRINCIPLED":
            for link in node.inputs["Base Color"].links:
                source = link.from_node
                if source.type == "TEX_IMAGE" and source.image:
                    return source.image
    return None


def export_texture(image, target):
    width, height = image.size
    if not width or not height:
        raise ValueError(f"Cannot read texture {image.name}")
    import numpy as np
    pixels = np.empty(width * height * 4, dtype=np.float32)
    image.pixels.foreach_get(pixels)
    rgb = np.clip(pixels.reshape(-1, 4)[:, :3], 0, 1)
    # Float Blender images have linear RGB values.
    if image.is_float and image.colorspace_settings.name != "Non-Color":
        rgb = np.where(rgb <= 0.0031308, rgb * 12.92, 1.055 * rgb ** (1 / 2.4) - 0.055)
    with target.open("wb") as output:
        output.write(f"P6\n{width} {height}\n255\n".encode("ascii"))
        # Keep Blender's bottom-up row order for direct OpenGL uploads.
        output.write(np.rint(rgb * 255).astype(np.uint8).tobytes())


def ordered_nodes(graph, camera):
    meshes = {obj.original for obj in graph.objects if obj.type == "MESH" and not obj.hide_render}
    nodes = {}
    for obj in graph.objects:
        original = obj.original
        if original not in meshes and original != camera:
            continue
        branch = []
        while original is not None and original not in nodes:
            branch.append(original)
            original = original.parent
        for node in reversed(branch):
            nodes[node] = len(nodes)
    return nodes, meshes


def capture_animation(scene, camera, nodes, start, end, width, height):
    poses = {node: [] for node in nodes}
    cameras = []
    for frame in range(start, end + 1):
        scene.frame_set(frame)
        graph = bpy.context.evaluated_depsgraph_get()
        worlds = {node: BLENDER_TO_WORLD @ node.evaluated_get(graph).matrix_world for node in nodes}
        worlds[camera] = worlds[camera].normalized()
        for node, world in worlds.items():
            local = worlds[node.parent].inverted() @ world if node.parent else world
            poses[node].append(tuple(matrix_values(local)))

        evaluated = camera.evaluated_get(graph)
        if evaluated.data.type not in {"PERSP", "ORTHO"}:
            raise ValueError("ToyFix supports perspective and orthographic cameras")
        projection = evaluated.calc_matrix_camera(
            graph, x=width, y=height,
            scale_x=scene.render.pixel_aspect_x, scale_y=scene.render.pixel_aspect_y,
        )
        view = worlds[camera].inverted()
        cameras.append((tuple(matrix_values(view)), tuple(matrix_values(projection))))
    for node, samples in poses.items():
        if all(sample == samples[0] for sample in samples[1:]):
            poses[node] = samples[:1]
    return poses, cameras


def imported_node_name(name):
    return "".join("_" if c.isspace() or ord(c) < 32 or 127 <= ord(c) <= 133 else c
                   for c in name) or "Node"


def write_mesh(out, path, name, mesh, parent, poses, textures, *, diffuse_image=None):
    groups = {}
    if mesh is not None:
        mesh.calc_loop_triangles()
        if bpy.app.version < (4, 1, 0):
            mesh.calc_normals_split()
        for polygon in mesh.polygons:
            if polygon.loop_total in (3, 4):
                groups.setdefault(polygon.material_index, []).append(tuple(polygon.loop_indices))
        for triangle in mesh.loop_triangles:
            if mesh.polygons[triangle.polygon_index].loop_total > 4:
                groups.setdefault(triangle.material_index, []).append(tuple(triangle.loops))
    print(json.dumps(name, ensure_ascii=False), parent, len(groups), len(poses), file=out)
    for index, faces in groups.items():
        uv_layer = mesh.uv_layers.active
        material = mesh.materials[index] if index < len(mesh.materials) else None
        image = diffuse_image or texture_image(material)
        if image and not uv_layer:
            raise ValueError(f"Mesh {name} has a texture but no UV map")
        if image and image not in textures:
            filename = f"{path.name}.texture-{len(textures)}.ppm"
            export_texture(image, path.parent / filename)
            # A changed image gets a new name, so publishing it cannot change
            # textures referenced by the previous scene if an export fails.
            asset = path.parent / filename
            with asset.open("rb") as stream:
                digest = hashlib.sha256()
                for block in iter(lambda: stream.read(1024 * 1024), b""):
                    digest.update(block)
            filename = f"{path.name}.texture-{digest.hexdigest()[:20]}.ppm"
            asset.replace(path.parent / filename)
            textures[image] = filename
        print(json.dumps(textures.get(image, ""), ensure_ascii=False),
              len(faces), file=out)
        color = material.diffuse_color[:3] if material else (0.8,) * 3
        line(out, (1, 1, 1) if image else color)
        for face in faces:
            print(len(face), file=out)
            for loop_index in face:
                vertex_index = mesh.loops[loop_index].vertex_index
                position = mesh.vertices[vertex_index].co
                normal = (mesh.corner_normals[loop_index].vector
                          if bpy.app.version >= (4, 1, 0)
                          else mesh.loops[loop_index].normal)
                uv = uv_layer.data[loop_index].uv if uv_layer else (0, 0)
                print(vertex_index, end=" ", file=out)
                line(out, (*position, *normal, *uv))
    for pose in poses:
        line(out, pose)


def _write_scene(path):
    scene = bpy.context.scene
    if scene.camera is None:
        raise ValueError("Set an active scene camera before exporting")
    camera = scene.camera
    render = scene.render
    width = max(1, render.resolution_x * render.resolution_percentage // 100)
    height = max(1, render.resolution_y * render.resolution_percentage // 100)
    fps = render.fps / render.fps_base
    start, end = scene.frame_start, scene.frame_end
    original_frame, original_subframe = scene.frame_current, scene.frame_subframe
    path.parent.mkdir(parents=True, exist_ok=True)
    textures = {}

    try:
        scene.frame_set(start)
        nodes, meshes = ordered_nodes(bpy.context.evaluated_depsgraph_get(), camera)
        poses, cameras = capture_animation(scene, camera, nodes, start, end, width, height)

        scene.frame_set(start)
        graph = bpy.context.evaluated_depsgraph_get()
        with path.open("w", encoding="utf-8", newline="\n") as out:
            print("TOYFIX 4", file=out)
            print(width, height, format(fps, ".12g"), start, end, len(nodes), file=out)
            used_names = set()
            for node in nodes:
                base = name = imported_node_name(node.name)
                suffix = 2
                while name in used_names:
                    name = f"{base}_{suffix}"
                    suffix += 1
                used_names.add(name)
                parent = nodes.get(node.parent, -1)
                if node in meshes:
                    obj = node.evaluated_get(graph)
                    mesh = obj.to_mesh()
                    try:
                        write_mesh(out, path, name, mesh, parent, poses[node], textures)
                    finally:
                        obj.to_mesh_clear()
                else:
                    write_mesh(out, path, name, None, parent, poses[node], textures)
            for view, projection in cameras:
                line(out, view)
                line(out, projection)
            projections = [projection for _, projection in cameras]
            animated = any(sample != projections[0] for sample in projections[1:])
            print("STAGE 1", 0, 1, file=out)
            print(nodes[camera], "p" if animated else "c", file=out)
            for sample in projections if animated else projections[:1]:
                line(out, sample)
            print(0, file=out)
    finally:
        scene.frame_set(original_frame, subframe=original_subframe)


def export_scene(path):
    path = pathlib.Path(path).resolve()
    path.parent.mkdir(parents=True, exist_ok=True)
    directory = pathlib.Path(tempfile.mkdtemp(dir=path.parent, prefix=".toyfix-export-"))
    keep_backups = False
    try:
        staged = directory / path.name
        _write_scene(staged)
        installed = []
        try:
            for texture in staged.parent.glob("*.ppm"):
                target = path.parent / texture.name
                backup = None
                if target.exists():
                    if filecmp.cmp(texture, target, shallow=False):
                        continue
                    backup = texture.with_suffix(".backup")
                    shutil.copy2(target, backup)
                texture.replace(target)
                installed.append((target, backup))
            staged.replace(path)
        except OSError as error:
            failures = []
            for target, backup in reversed(installed):
                try:
                    if backup is None:
                        target.unlink()
                    else:
                        backup.replace(target)
                except OSError as recovery_error:
                    failures.append(str(recovery_error))
            if failures:
                keep_backups = True
                raise RuntimeError(f"{error}. Recovery files in {directory}. " + ", ".join(failures)) from error
            raise
    finally:
        if not keep_backups:
            shutil.rmtree(directory)
    print(f"Exported {path}")


class EXPORT_SCENE_OT_toyfix(bpy.types.Operator, ExportHelper):
    """Export the scene's meshes and active camera over the render frame range"""
    bl_idname = "export_scene.toyfix"
    bl_label = "Export ToyFix Scene"
    filename_ext = ".toyfix"
    filter_glob: StringProperty(default="*.toyfix", options={"HIDDEN"})

    def execute(self, context):
        try:
            export_scene(bpy.path.abspath(self.filepath))
        except (OSError, ValueError, RuntimeError) as error:
            self.report({"ERROR"}, str(error))
            return {"CANCELLED"}
        self.report({"INFO"}, f"Exported {pathlib.Path(self.filepath).name}")
        return {"FINISHED"}


def export_menu(self, context):
    self.layout.operator(EXPORT_SCENE_OT_toyfix.bl_idname, text="ToyFix Scene (.toyfix)")


def register():
    bpy.utils.register_class(EXPORT_SCENE_OT_toyfix)
    bpy.types.TOPBAR_MT_file_export.append(export_menu)


def unregister():
    bpy.types.TOPBAR_MT_file_export.remove(export_menu)
    bpy.utils.unregister_class(EXPORT_SCENE_OT_toyfix)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if len(args) != 1:
        raise SystemExit("Usage: blender -b scene.blend -P export_toyfix.py -- scene.toyfix")
    export_scene(pathlib.Path(args[0]).resolve())
