"""Builds an object, bakes its maps and keeps it as a .blend: blender -b -P art/bake.py -- <work folder> <name>..."""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True

import bpy
import numpy as np

import devices
import surfaces

SIZE = 1024
# What is on a gun wears with it, from looked after to about to fall apart: src/scope_rules.h.
STATES = 4
# How large webbing and data plates are drawn on the map, against the rest.
SCALES = {"web": 0.85, "webtan": 0.85, "leather": 0.85, "foam": 0.7, "label": 2.4}


def gpu():
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    preferences = bpy.context.preferences.addons["cycles"].preferences
    preferences.compute_device_type = "OPTIX"
    preferences.get_devices()
    cards = [d for d in preferences.devices if d.type == "OPTIX"]
    # The spare card, where there are two: the other draws the desktop.
    for device in preferences.devices:
        device.use = device in cards[-1:]
    scene.cycles.device = "GPU" if cards else "CPU"


def states(name):
    return STATES if name.startswith("sight") else 1


def unwrap(obj):
    mesh = obj.data
    mesh.uv_layers.active = mesh.uv_layers["UVMap"]
    fixed = [bool(v.value) for v in mesh.attributes["fixed"].data]
    kept = {i: mesh.uv_layers["UVMap"].data[i].uv.copy() for p in mesh.polygons if fixed[p.index] for i in p.loop_indices}
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(62), island_margin=0.0, area_weight=0.3)
    bpy.ops.uv.average_islands_scale()
    bpy.ops.object.mode_set(mode="OBJECT")
    uv = mesh.uv_layers["UVMap"].data
    for p in mesh.polygons:
        name = mesh.materials[p.material_index].name
        scale = 0.0 if fixed[p.index] else SCALES.get(name.rstrip("0123"), 1.0)
        for i in p.loop_indices:
            uv[i].uv *= scale
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.pack_islands(rotate=True, margin_method="FRACTION", margin=0.0035, shape_method="CONCAVE")
    bpy.ops.object.mode_set(mode="OBJECT")
    uv = mesh.uv_layers["UVMap"].data
    for i, value in kept.items():
        uv[i].uv = value


def bake(obj, channel, size):
    image = bpy.data.images.new(f"{obj.name}_{channel[0]}", size, size, is_data=channel != "diffuse")
    if channel == "normal":
        image.generated_color = (0.5, 0.5, 1, 1)
    for material in obj.data.materials:
        tree = material.node_tree
        target = tree.nodes.get("target") or tree.nodes.new("ShaderNodeTexImage")
        target.name = "target"
        tree.nodes.active = target
        if material.name == "lens":
            # Its map is its own; keep it from writing over the object's.
            target.image = bpy.data.images.get("sink") or bpy.data.images.new("sink", 8, 8)
            continue
        target.image = image
        tree.links.new(tree.nodes[channel].outputs[0], tree.nodes["out"].inputs[0])
    scene = bpy.context.scene
    scene.cycles.samples = 48
    bpy.ops.object.bake(type="NORMAL" if channel == "normal" else "EMIT", margin=5, margin_type="EXTEND")
    return image


def save(image, path):
    image.filepath_raw = path
    image.file_format = "PNG"
    image.save()


def studio(name, work):
    """The materials the renders and the .blend are left with: the baked maps, nothing else."""
    shown = {}
    for kind, stem in (("body", name), ("lens", "lens")):
        material = bpy.data.materials.new(kind)
        material.use_nodes = True
        g = surfaces.Graph(material.node_tree)
        principled = material.node_tree.nodes["Principled BSDF"]
        link = material.node_tree.links.new
        maps = {c: g.node("TexImage", image=bpy.data.images.load(f"{work}/{stem}_{c}.png")) for c in ("dns" if kind == "body" else "d")}
        link(maps["d"].outputs[0], principled.inputs["Base Color"])
        if kind == "body":
            for c in "ns":
                maps[c].image.colorspace_settings.name = "Non-Color"
            link(g.node("NormalMap", {1: maps["n"].outputs[0]}).outputs[0], principled.inputs["Normal"])
            link(g.level(maps["s"].outputs[0], 0.78, 0.26), principled.inputs["Roughness"])
        else:
            principled.inputs["Roughness"].default_value = 0.06
            principled.inputs["Coat Weight"].default_value = 1.0
        shown[kind] = material
    return shown


def main(work, names):
    for name in names:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        gpu()
        obj = devices.make(name)
        unwrap(obj)
        labels = surfaces.bake_images(work)
        # A sight on its gun is never set down in the dirt.
        # What is on a gun is not set down in the dirt; and a module is as clean as the scope it goes on.
        module = name.startswith("module")
        low = min(v.co.z for v in obj.data.vertices) if states(name) == 1 and not module else -1.0
        for material in obj.data.materials:
            if material.name == "lens":
                material.use_nodes = True
            else:
                surfaces.build(material, material.name, devices.SEEDS[name], labels, low, soiled=0.35 if module else 1.0)
        # A floor under it would soil the bake with its own shade: baked in the air.
        for state in range(states(name)):
            for material in obj.data.materials if state else ():
                if material.name != "lens":
                    surfaces.build(material, material.name, devices.SEEDS[name], labels, low, state / (STATES - 1))
            for channel in ("diffuse", "normal", "specular"):
                save(bake(obj, channel, SIZE), f"{work}/{name}{state or ''}_{channel[0]}.png")
        shown = studio(name, work)
        mesh = obj.data
        lens = mesh.materials.find("lens")
        index = [int(p.material_index == lens) for p in mesh.polygons]
        mesh.materials.clear()
        for kind in ("body", "lens"):
            mesh.materials.append(shown[kind])
        mesh.polygons.foreach_set("material_index", index)
        for data in (bpy.data.materials, bpy.data.images, bpy.data.meshes):
            for block in list(data):
                if not block.users or block.name.startswith("label") or block.name == "sink":
                    data.remove(block)
        d = np.empty(SIZE * SIZE * 4, np.float32)
        shown["body"].node_tree.nodes["Image Texture"].image.pixels.foreach_get(d)
        print("BAKED", name, "mean", [round(float(v), 3) for v in d.reshape(-1, 4).mean(0)[:3]])
        bpy.ops.wm.save_as_mainfile(filepath=f"{work}/{name}.blend", compress=True, relative_remap=False)


if __name__ == "__main__":
    arguments = sys.argv[sys.argv.index("--") + 1:]
    main(arguments[0], arguments[1:])
