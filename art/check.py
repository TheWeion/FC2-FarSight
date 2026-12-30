"""Reads the layer's files back, compares them with what was packed, and renders them:
blender -b -P art/check.py -- <folder of read back packs and decoded textures> <work folder> <out folder> <name>..."""
import json
import os
import sys
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True

import bpy
import numpy as np

import bake
import render
import surfaces


def show(document, number, textures, state=""):
    """A level of a pack's mesh as a Blender object, shaded as the game's Generic shader reads its maps."""
    points, faces, uvs, normals, kinds, base = [], [], [], [], [], 0
    for g in document["lods"][number]["geometry"]:
        if document["parts"][g["part"]]["name"] not in (f"BODY{state}_LOD{number}", f"RAIL{state}_LOD{number}"):
            continue
        count = g["vertex_count"]
        points += np.reshape(g["positions"], (-1, 3)).tolist()
        uvs += np.reshape(g["uvs"], (-1, 2)).tolist()
        normals += np.reshape(g["normals"], (-1, 3)).tolist()
        # Back to counter-clockwise.
        faces += [[base + i for i in t[::-1]] for t in np.reshape(g["indices"], (-1, 3)).tolist()]
        kinds += [g["cluster"]] * (len(g["indices"]) // 3)
        base += count
    mesh = bpy.data.meshes.new("shown")
    mesh.from_pydata(points, [], faces)
    layer = mesh.uv_layers.new(name="UVMap")
    corner = [0] * len(mesh.loops)
    mesh.loops.foreach_get("vertex_index", corner)
    layer.data.foreach_set("uv", [c for v in corner for c in uvs[v]])
    mesh.polygons.foreach_set("material_index", kinds)
    mesh.normals_split_custom_set_from_vertices(normals)
    for kind in ("body", "lens"):
        material = bpy.data.materials.new(kind)
        material.use_nodes = True
        g = surfaces.Graph(material.node_tree)
        link = material.node_tree.links.new
        principled = material.node_tree.nodes["Principled BSDF"]
        images = textures[kind]
        link(g.node("TexImage", image=images["d"]).outputs[0], principled.inputs["Base Color"])
        principled.inputs["Roughness"].default_value = 0.06
        if kind == "body":
            for c in "ns":
                images[c].colorspace_settings.name = "Non-Color"
            packed = g.node("TexImage", image=images["n"])
            images["n"].alpha_mode = "CHANNEL_PACKED"
            y = g.node("SeparateColor", {0: packed.outputs[0]}).outputs[1]
            normal = g.node("CombineColor", {0: packed.outputs[1], 1: y, 2: 1.0}).outputs[0]
            link(g.node("NormalMap", {1: normal}).outputs[0], principled.inputs["Normal"])
            link(g.level(g.node("TexImage", image=images["s"]).outputs[0], 0.78, 0.26), principled.inputs["Roughness"])
        mesh.materials.append(material)
    obj = bpy.data.objects.new("shown", mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def main(back, work, out, names):
    for name in names:
        read = json.loads(zipfile.ZipFile(f"{back}/{name}.fc2model").read("model/mesh.json"))
        sent = json.loads(zipfile.ZipFile(f"{work}/{name}.fc2model").read("model/mesh.json"))
        worst = {}
        for a, b in zip(read["lods"], sent["lods"], strict=True):
            for g, h in zip(a["geometry"], b["geometry"], strict=True):
                assert g["indices"] == h["indices"] and g["vertex_count"] == h["vertex_count"]
                for key in ("positions", "uvs", "normals", "tangents", "binormals"):
                    worst[key] = max(worst.get(key, 0), float(np.abs(np.subtract(g[key], h[key])).max()))
        assert worst["positions"] < 4e-5 and worst["uvs"] < 4e-5 and worst["normals"] < 0.02, worst
        assert read["materials"] == sent["materials"] and [p["name"] for p in read["parts"]] == [p["name"] for p in sent["parts"]]
        print("BACK", name, {k: round(v, 6) for k, v in worst.items()})
        if name.endswith(("_ground", "_band", "_optic", "_switch", "_mount", "_dial", "_dim", "_prev", "_rest", "_up", "_down")):
            continue
        for number in (0, 1, 2):
            bpy.ops.wm.read_factory_settings(use_empty=True)
            bake.gpu()
            load = lambda stem: bpy.data.images.load(f"{back}/{stem}.png")
            shown = show(read, number, {"body": {c: load(f"{name}_{c}") for c in "dns"}, "lens": {"d": load("lens_d")}})
            shown.name = name
            render.studio_views(shown, out, f"{name}_lod{number}", ("front", "back") if number == 0 else ("front",), 1280 if number == 0 else 640)
        for state in range(1, bake.states(name)):
            bpy.ops.wm.read_factory_settings(use_empty=True)
            bake.gpu()
            shown = show(read, 0, {"body": {c: load(f"{name}{state}_{c}") for c in "dns"}, "lens": {"d": load("lens_d")}}, state)
            shown.name = name
            render.studio_views(shown, out, f"{name}_state{state}", ("front", "back"), 1280)


if __name__ == "__main__":
    arguments = sys.argv[sys.argv.index("--") + 1:]
    main(*arguments[:3], arguments[3:])
