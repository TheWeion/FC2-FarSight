"""Packs the baked objects as .fc2model, for jackall-cli to write as the game's files:
blender -b -P art/export.py -- <work folder> <name>..."""
import hashlib
import json
import os
import sys
import zipfile
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True

import bmesh
import bpy
import numpy as np
from mathutils import Matrix

import bake
import devices
from kit import DOWN, HIGH, LOW, RAIL, SWITCH, TUBE, UP, WOOD

ROOT = "graphics\\objects\\nightvision"
# How far each level is drawn to, in metres, and its share of the triangles, of at most FULL at the nearest.
LEVELS = ((6, 1.0), (22, 0.38), (60, 0.16))
FULL = 8000
STATIC = 0x0BCA
MODULES = ("module_nv", "module_thermal")
# What a sight stands on, of which a gun shows one: by name the part, and how far aside art/devices.py has it, in metres.
FEET = {"RAIL": (RAIL, 0), "LOW": (LOW, 0.15), "HIGH": (HIGH, -0.15), "WOOD": (WOOD, 0.3), "TUBE": (TUBE, -0.3)}


def level(obj, triangles):
    """The object with at most that many triangles, as arrays with one entry to a vertex."""
    copy = obj.copy()
    copy.data = obj.data.copy()
    bpy.context.scene.collection.objects.link(copy)
    copy.data.calc_loop_triangles()
    have = len(copy.data.loop_triangles)
    if have > triangles:
        thin = copy.modifiers.new("thin", "DECIMATE")
        thin.ratio = triangles / have
        thin.use_collapse_triangulate = True
        copy.modifiers.move(len(copy.modifiers) - 1, 0)
    copy.modifiers.new("triangles", "TRIANGULATE").keep_custom_normals = True
    mesh = bpy.data.meshes.new_from_object(copy.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.objects.remove(copy)
    mesh.calc_tangents(uvmap="UVMap")
    n = len(mesh.loops)
    def read(items, name, width):
        out = np.empty(len(items) * width, np.float32)
        items.foreach_get(name, out)
        return out.reshape(-1, width)
    vertex = np.empty(n, np.int32)
    mesh.loops.foreach_get("vertex_index", vertex)
    normal, tangent = read(mesh.loops, "normal", 3), read(mesh.loops, "tangent", 3)
    binormal = np.cross(normal, tangent) * read(mesh.loops, "bitangent_sign", 1)
    uv = read(mesh.uv_layers["UVMap"].data, "uv", 2)
    corners = np.concatenate([read(mesh.vertices, "co", 3)[vertex], uv, normal, tangent, binormal], 1)
    faces = np.arange(n).reshape(-1, 3)
    kind = np.empty(len(mesh.polygons), np.int32)
    mesh.polygons.foreach_get("material_index", kind)
    # A sliver the file's 16 bits would flatten is worth nothing.
    p = np.round(corners[:, :3], 5)[faces]
    solid = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1) > 1e-10
    return corners, faces[solid], kind[solid]


def cluster(corners, faces, part, index):
    """One material's share, its equal corners shared."""
    rounded, first, back = np.unique(np.round(corners[faces.ravel()], 4 + 1), axis=0, return_index=True, return_inverse=True)
    data = corners[faces.ravel()][first]
    count = len(data)
    # The file winds clockwise.
    triangles = back.reshape(-1, 3)[:, ::-1]
    def flat(a, digits=6):
        return [round(float(v), digits) for v in a.ravel()]
    uv = flat(data[:, 3:5])
    return dict(buffer=0, part=part, cluster=index, vertex_count=count, positions=flat(data[:, :3]), uvs=uv, uvs1=uv,
                normals=flat(data[:, 5:8]), tangents=flat(data[:, 8:11]), binormals=flat(data[:, 11:14]),
                colours=[1.0] * (4 * count), indices=[int(i) for i in triangles.ravel()])


def bounds(points):
    low, high = points.min(0), points.max(0)
    middle = (low + high) / 2
    radius = float(np.linalg.norm(points - middle, axis=1).max())
    return [float(v) for v in middle] + [radius], [float(v) for v in low] + [float(v) for v in high]


def pick(obj, wanted, aside=0):
    """Of its faces those of the parts wanted, brought back from so far aside."""
    copy = obj.copy()
    copy.data = obj.data.copy()
    bpy.context.scene.collection.objects.link(copy)
    mesh = bmesh.new()
    mesh.from_mesh(copy.data)
    part = mesh.faces.layers.int["part"]
    bmesh.ops.delete(mesh, geom=[f for f in mesh.faces if not wanted(f[part])], context="FACES")
    mesh.to_mesh(copy.data)
    mesh.free()
    copy.data.transform(Matrix.Translation((-aside, 0, 0)))
    return copy


def document(obj, name, path, most=FULL, states=1):
    """Of what wears a part for each state, all alike but for their material, and so each of its feet."""
    has = {v.value for v in obj.data.attributes["part"].data} if "part" in obj.data.attributes else set()
    feet = {piece: (own, aside) for piece, (own, aside) in FEET.items() if own in has}
    pieces = [("BODY", pick(obj, lambda part: part not in [own for own, _ in feet.values()]) if feet else obj)]
    pieces += [(piece, pick(obj, lambda part, own=own: part == own, aside)) for piece, (own, aside) in feet.items()]
    parts, triangles, everything = [], [], []
    # A band has no glass.
    kinds = sorted({p.material_index for p in obj.data.polygons})
    materials = [f"{ROOT}\\{name}\\{name}{state or ''}.xbm" for state in range(states)] + [f"{ROOT}\\lens.xbm"] * (len(kinds) - 1)
    lods = [dict(distance=distance, buffer_flags=[STATIC], geometry=[]) for distance, _ in LEVELS]
    for piece, shape in pieces:
        shape.data.calc_loop_triangles()
        full = min(most, len(shape.data.loop_triangles))
        levels = [level(shape, int(full * share)) for _, share in LEVELS]
        triangles.append([len(faces) for _, faces, _ in levels])
        for state in range(states):
            for number, (corners, faces, kind) in enumerate(levels):
                points = corners[faces.ravel(), :3]
                everything.append(points)
                sphere, box = bounds(points)
                has = [k for k in kinds if (kind == k).any()]
                lods[number]["geometry"] += [cluster(corners, faces[kind == k], len(parts), i) for i, k in enumerate(has)]
                parts.append(dict(name=f"{piece}{state or ''}_LOD{number}", lod_metric=LEVELS[number][0], bounds=sphere + box, placement_node=65535,
                                  clusters=[dict(material_index=states if k else state, flags=STATIC, palette=[-1] * 48) for k in has]))
    sphere, box = bounds(np.concatenate(everything))
    return dict(header_word=zlib.crc32(path.encode()), material_word=0, materials=materials, box=box, sphere=sphere,
                # A metre either way, and a map from -0.02 to 1.02.
                pos_compress=[0, 1 / 32767], uv_compress=[0.5, 0.52 / 32767],
                nodes=[dict(name="BODY", parent=4294967295, rotation=[0, 0, 0, 1], translation=[0, 0, 0], scale=[1, 1, 1],
                            skin_index=-1, extent=sphere[3] ** 2)],
                bind_matrices=[], parts=parts, lods=lods,
                chunks=[dict(tag=t, body="") for t in ("LTMR", "EDON", "DIKS", "DNKS", "SDOL", "XOBB", "HPSB", "DOL\0", "PMCP", "PMCU")]
                ), triangles


def material(name, textures, floats, integers):
    """Generic: diffuse, specular and either a normal map or a cube of sky, as retail's own combinations are."""
    slots = [slot for slot, _ in textures]
    return dict(header_word=zlib.crc32(name.encode()), name=name, shader="Generic", preamble="AAAAAAA=", trailing=0,
                textures=[dict(slot=s, path=p) for s, p in textures],
                floats=[dict(key=k, value=v) for k, v in floats],
                integers=[dict(key=k, value=v) for k, v in [
                    ("AlphaTestEnabled", 0), ("AlphaBlendEnabled", 0), ("RainOccluder", 0), ("Maskable", 0), ("AmbientOcclusion", 1),
                    ("VertexColorEnabled", 1), ("LogicalMaterialId", integers), ("UVGroupMapChannel0", 0), ("UVGroupMapChannel1", 0),
                    ("UVGroupMapChannel2", 0), ("UVGroupMapChannel3", 0), *((s + "Priority", 1 + i) for i, s in enumerate(slots))]])


def png(pixels):
    """Through Blender, which has no Pillow: rows top down, RGBA bytes."""
    import struct
    h, w = pixels.shape[:2]
    raw = b"".join(b"\0" + row.tobytes() for row in pixels)
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")


def texture(path, halve=False, normal=False):
    image = bpy.data.images.load(path, check_existing=False)
    image.colorspace_settings.name = "Non-Color"
    w, h = image.size
    p = np.empty(w * h * 4, np.float32)
    image.pixels.foreach_get(p)
    p = p.reshape(h, w, 4)[::-1]
    if halve:
        p = (p[::2, ::2] + p[1::2, ::2] + p[::2, 1::2] + p[1::2, 1::2]) / 4
    p = (p * 255 + 0.5).astype(np.uint8)
    p[..., 3] = 255
    if normal:
        # The game keeps x in alpha and y in green.
        p = np.stack([p[..., 1], p[..., 1], p[..., 1], p[..., 0]], -1)
    return png(p), p.shape[0]


WHITE = [1, 1, 1]
LENS = material("NV_LENS", [("DiffuseTexture1", f"{ROOT}\\lens_d.xbt"), ("SpecularTexture1", f"{ROOT}\\lens_s.xbt"),
                            ("ReflectionTexture", "graphics\\_textures\\cubemap\\lens_cubemap.xbt")],
                [("SpecularPower", [60]), ("ReflectionPower", [0.6]), ("DiffuseTiling1", [1, 1]), ("SpecularTiling1", [1, 1]),
                 ("DiffuseColor1", WHITE), ("DiffuseColorBase", WHITE), ("SpecularColor1", [1.5] * 3), ("SpecularColorBase", [0.3] * 3)], 11)


def write(work, name, stem, shape, most=FULL, maps=True):
    """One model of a device's folder, and with `maps` the materials and textures they all share."""
    folder = f"{ROOT}\\{name}"
    path = f"{folder}\\{stem}.xbg".replace("\\", "/")
    mesh, triangles = document(shape, name, path, most, bake.states(name) if stem == name else 1)
    files, entries = {}, []

    def add(game, file, kind, data, **more):
        files[file] = data
        entries.append(dict(path=game.replace("\\", "/"), file=file, kind=kind, role="owned", sha256=hashlib.sha256(data).hexdigest(), origin_sha256="", **more))
    add(path, "model/mesh.json", "mesh", json.dumps(mesh).encode())
    if maps:
        textures = [(f"{ROOT}\\lens_d.xbt", "lens_d", "DXT1", {}), (f"{ROOT}\\lens_s.xbt", "lens_s", "DXT1", {})]
        for map in (f"{name}{state or ''}" for state in range(bake.states(name))):
            body = material("NV_" + map.upper(), [("DiffuseTexture1", f"{folder}\\{map}_d.xbt"), ("SpecularTexture1", f"{folder}\\{map}_s.xbt"),
                                                  ("NormalTexture1", f"{folder}\\{map}_n.xbt")],
                            [("SpecularPower", [22]), ("DiffuseTiling1", [1, 1]), ("SpecularTiling1", [1, 1]), ("NormalTiling1", [1, 1]),
                             ("DiffuseColor1", WHITE), ("DiffuseColorBase", WHITE), ("SpecularColor1", [1.2] * 3), ("SpecularColorBase", [0] * 3)], 11)
            add(f"{folder}\\{map}.xbm", f"materials/{map}.json", "material", json.dumps(body).encode())
            textures += [(f"{folder}\\{map}_d.xbt", f"{map}_d", "DXT1", {}), (f"{folder}\\{map}_n.xbt", f"{map}_n", "DXT5", dict(normal=True)),
                         (f"{folder}\\{map}_s.xbt", f"{map}_s", "DXT1", dict(halve=True))]
        add(f"{ROOT}\\lens.xbm", "materials/lens.json", "material", json.dumps(LENS).encode())
        for game, file, codec, options in textures:
            data, size = texture(f"{work}/{file}.png", **options)
            add(game, f"textures/{file}.png", "texture", data, codec=codec, levels=size.bit_length())
    manifest = dict(format="fc2model", version=2, requires_reader=2, generator="art/export.py", model=path,
                    limits=dict(max_cluster_triangles=21845, max_buffer_vertices=65535, max_palette_slots=48, max_uv_sets=2),
                    entries=entries, clips=[])
    files["manifest.json"] = json.dumps(manifest, indent=1).encode()
    with zipfile.ZipFile(f"{work}/{stem}.fc2model", "w", zipfile.ZIP_DEFLATED) as pack:
        for file, data in files.items():
            pack.writestr(file, data)
    print("PACKED", stem, "triangles", triangles, "vertices", [sum(g["vertex_count"] for g in l["geometry"]) for l in mesh["lods"]],
          "box", [round(v, 3) for v in mesh["box"]])


def main(work, names):
    for name in names:
        bpy.ops.wm.open_mainfile(filepath=f"{work}/{name}.blend")
        obj = bpy.data.objects[name]
        # What is on a gun has its buttons or knob apart, as those move; a pair of goggles has them apart only where it is worn.
        shapes = {name: obj}
        if name.startswith(("module", "sight")):
            moving = {"_switch": SWITCH, "_up": UP, "_down": DOWN}
            has = {v.value for v in obj.data.attributes["part"].data}
            shapes = {name: pick(obj, lambda part: part not in moving.values())}
            shapes |= {name + stem: pick(obj, lambda part, own=own: part == own) for stem, own in moving.items() if own in has}
        if name in MODULES:
            # The same, set down on the ground, for lying in the world.
            low = min(v.co.z for v in obj.data.vertices)
            y = [v.co.y for v in obj.data.vertices]
            fallen = obj.copy()
            fallen.data = obj.data.copy()
            fallen.data.transform(Matrix.Translation((0, -(min(y) + max(y)) / 2, -low)))
            bpy.context.scene.collection.objects.link(fallen)
            shapes[name + "_ground"] = fallen
        for stem, shape in shapes.items():
            write(work, name, stem, shape, maps=stem == name)


if __name__ == "__main__":
    arguments = sys.argv[sys.argv.index("--") + 1:]
    main(arguments[0], arguments[1:])
