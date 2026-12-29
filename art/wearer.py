"""What the wearer sees of each pair as it swings down: the rear of the same models, with their shading baked into the
vertices, and the swing, animated here to go with the picture in src/screen.cpp. Writes src/goggles_data.h and art/blend/swing.blend:
blender -b -P art/wearer.py -- <work folder>"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True

import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

import bake
import devices
import surfaces
from kit import Kit

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
# Half the picture's height at one unit's distance: the eye these are seen with, not the game's.
HALF = 0.6
# By device: field of view in degrees, tubes, as in src/devices.h; the eyepiece's glass: its radius, its place behind
# the housing, half the spacing.
PAIRS = {"pnv57e": (35, 2, 14, 8.6, 33), "pvs5": (40, 2, 14, 12.6, 33), "pvs7": (40, 1, 14, 8.6, 32), "pvs15": (40, 2, 14, 21.6, 33),
         "thermal160": (32, 1, 14, 12.6, 0), "thermal320": (40, 1, 17.9, 16.8, 0), "psq20": (38, 1, 14, 16.6, 0)}
# Frames of the swing at 60 a second. The picture comes into sight at the MET th, and from there on the housing turns
# as src/screen.cpp moves and squashes it; before that a hand lifts it off its catch and pushes it down.
FRAMES = 33
MET = 10
PUSH = ((0, 84.0), (4, 88.0))


def smooth(t):
    return t * t * (3 - 2 * t)


def swing():
    """The turn, keyed on a hinge in Blender and read back at every frame."""
    hinge = bpy.data.objects.new("hinge", None)
    bpy.context.scene.collection.objects.link(hinge)
    turns = [(f, math.degrees(math.acos(1 - 0.55 * (1 - smooth(f / FRAMES))))) for f in range(MET, FRAMES + 1)]
    for frame, degrees in (*PUSH, *turns):
        hinge.rotation_euler.x = math.radians(degrees)
        hinge.keyframe_insert("rotation_euler", index=0, frame=frame)
    curve = hinge.animation_data.action.layers[0].strips[0].channelbags[0].fcurves[0]
    for key in curve.keyframe_points:
        key.handle_left_type = key.handle_right_type = "AUTO_CLAMPED"
    curve.update()
    return hinge, [curve.evaluate(f) for f in range(FRAMES + 1)]


def fit(name):
    """The glass's distance from the eye, and how far in each side draws, as the two eyes' views become one."""
    fov, tubes, glass, back, apart = PAIRS[name]
    radius = min(0.48 * fov / 40, 0.49)
    away = glass / (radius * 2 * HALF)
    offset = 0.36 * radius * 2 * HALF * away if tubes == 2 else 0.0
    return dict(back=back, gather=max(apart - offset, 0.0), away=away, glass=glass, offset=min(offset, apart))


def rise(frame, away):
    """How far up the glass is: as src/screen.cpp has the picture, and before that is in sight higher, all of it off
    the screen at first. As Rise() in src/goggles.cpp."""
    return (1.05 * (1 - smooth(frame / FRAMES)) + 1.6 * max(1 - frame / FRAMES / 0.3, 0) ** 2) * 2 * HALF * away


def moved(points, away, angle, up):
    """Where points about the glass are about the eye, turned `angle` up; as src/shaders/goggles_vs.hlsl does it."""
    c, s = math.cos(angle), math.sin(angle)
    return np.stack([points[:, 0], points[:, 1] * c - points[:, 2] * s + away, points[:, 1] * s + points[:, 2] * c + up], 1)


def make(name, work, labels, curve):
    kit = Kit(name)
    keep = devices.brow, devices.harness
    devices.brow = devices.harness = lambda *a, **k: Matrix()
    devices.OBJECTS[name](kit)
    devices.brow, devices.harness = keep
    obj = kit.build(ground=False)
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    mesh = obj.data
    for material in mesh.materials:
        if material.name == "lens":
            material.use_nodes = True
            tree = material.node_tree
            tree.nodes.clear()
            g = surfaces.Graph(tree)
            tree.links.new(g.node("Emission", {0: (0.012, 0.014, 0.016, 1)}).outputs[0], g.node("OutputMaterial").inputs[0])
        else:
            surfaces.build(material, material.name, devices.SEEDS[name], labels, -10.0)
            tree = material.node_tree
            tree.links.new(tree.nodes["diffuse"].outputs[0], tree.nodes["out"].inputs[0])
    colour = mesh.color_attributes.new("shade", "FLOAT_COLOR", "CORNER")
    mesh.color_attributes.active_color = colour
    bpy.context.scene.cycles.samples = 32
    bpy.ops.object.bake(type="EMIT", target="VERTEX_COLORS")

    shown = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    points = np.empty(len(shown.vertices) * 3, np.float32)
    shown.vertices.foreach_get("co", points)
    points = points.reshape(-1, 3) * 1000
    faces = [list(p.vertices) for p in shown.polygons]
    fitted = fit(name)
    points[:, 0] -= np.clip(points[:, 0] / 10, -1, 1) * fitted["gather"]
    points[:, 1] -= fitted["back"]
    seen = set()
    for step in range(3, FRAMES + 1, 2):
        at = moved(points, fitted["away"], curve[step], rise(step, fitted["away"]))
        tree = BVHTree.FromPolygons(at.tolist(), faces)
        for index, face in enumerate(faces):
            if index in seen:
                continue
            corners = at[face]
            middle = corners.mean(0)
            for p in (middle, *(middle + (corners - middle) * 0.85)):
                if p[1] < 1.5 or abs(p[2]) > 0.7 * p[1] or abs(p[0]) > 2.2 * p[1]:
                    continue
                far = float(np.linalg.norm(p))
                hit = tree.ray_cast(Vector(), Vector(p / far))
                if hit[0] is None or hit[3] > far - 0.4:
                    seen.add(index)
                    break
    # One entry to each place and direction, its colour the mean of its corners'.
    shown.calc_loop_triangles()
    normals = np.empty(len(shown.loops) * 3, np.float32)
    shown.loops.foreach_get("normal", normals)
    shades = np.empty(len(shown.loops) * 4, np.float32)
    shown.color_attributes["shade"].data.foreach_get("color", shades)
    normals, shades = normals.reshape(-1, 3), shades.reshape(-1, 4)
    places, sums, indices = {}, [], []
    for triangle in shown.loop_triangles:
        if triangle.polygon_index not in seen:
            continue
        for loop in triangle.loops:
            vertex = shown.loops[loop].vertex_index
            key = (vertex, *np.round(normals[loop] * 5).astype(int).tolist())
            if key not in places:
                places[key] = len(sums)
                sums.append([points[vertex], np.zeros(3), np.zeros(3), 0])
            entry = sums[places[key]]
            entry[1] += normals[loop]
            entry[2] += shades[loop][:3]
            entry[3] += 1
            indices.append(places[key])
    # Dark behind the glass's rim, where the world would show between it and the ring round it.
    for side in (-1, 1) if fitted["offset"] else (0,):
        first = len(sums)
        for i in range(24):
            for reach in (0.85, 1.35):
                turn = i * math.tau / 24
                sums.append([(side * fitted["offset"] + math.cos(turn) * reach * fitted["glass"], 1.0, math.sin(turn) * reach * fitted["glass"]),
                             np.array([0, -1.0, 0]), np.full(3, 0.004), 1])
            a, b = first + 2 * i, first + 2 * ((i + 1) % 24)
            indices += [a, a + 1, b, b, a + 1, b + 1]
    data = np.zeros((len(sums), 4), np.uint32)
    for row, (place, normal, shade, count) in zip(data, sums):
        # Fiftieths of a millimetre; the direction and the shade, square-rooted, a byte each.
        x, y, z = (int(round(float(v) * 50)) & 0xFFFF for v in place)
        n = [int(v) for v in np.round((normal / np.linalg.norm(normal) * 0.5 + 0.5) * 255)]
        c = [int(min(v, 1.0) ** 0.5 * 255 + 0.5) for v in shade / count]
        row[:] = x | y << 16, z, n[0] << 16 | n[1] << 8 | n[2] | 0xFF000000, c[0] << 16 | c[1] << 8 | c[2] | 0xFF000000
    print("WEARER", name, "faces seen", len(seen), "of", len(faces), "vertices", len(sums), "triangles", len(indices) // 3)
    return obj, fitted, data, indices


def words(values):
    lines = []
    values = [f"0x{v:X}" for v in values]
    for i in range(0, len(values), 16):
        lines.append("    " + ", ".join(values[i:i + 16]) + ",")
    return "\n".join(lines)


def main(work):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bake.gpu()
    scene = bpy.context.scene
    scene.render.fps, scene.frame_start, scene.frame_end = 60, 0, FRAMES
    labels = surfaces.bake_images(work)
    hinge, curve = swing()
    out = ["// Generated by art/wearer.py from the models in art/: do not edit.", "#pragma once", "", "#include <array>", "#include <cstdint>", "",
           "namespace NightVision::Goggles {", "", "// How far up it is turned at each sixtieth of a second, in radians.",
           "inline constexpr float kSwing[] = {" + ", ".join(f"{a:.5f}f" for a in curve[:-1]) + ", 0.0f};",
           f"inline constexpr float kHalf = {HALF}f; // half the picture's height at one unit's distance", "",
           "// A pair's rear: 16 bytes a vertex, the place in fiftieths of a millimetre from the middle of the glass, the",
           "// normal and the shade; and three indices a triangle, two to a word.",
           "struct Rear {", "    const uint32_t* vertices;", "    const uint32_t* indices;", "    uint32_t vertexCount, indexCount;",
           "    float away;            // the glass from the eye", "};", ""]
    rows = []
    for name in PAIRS:
        obj, fitted, data, indices = make(name, work, labels, curve)
        if name == "pvs7":
            obj.parent = hinge
            obj.matrix_parent_inverse = Matrix.Translation([0, -fitted["back"] / 1000, 0])
            for frame in range(FRAMES + 1):
                hinge.location = (0, fitted["away"] / 1000, rise(frame, fitted["away"]) / 1000)
                hinge.keyframe_insert("location", frame=frame)
        else:
            bpy.data.objects.remove(obj)
        packed = indices + [0] * (len(indices) % 2)
        packed = [a | b << 16 for a, b in zip(packed[::2], packed[1::2])]
        title = name[0].upper() + name[1:]
        out += [f"inline constexpr uint32_t k{title}Vertices[] = {{", words(int(v) for v in data.ravel()), "};",
                f"inline constexpr uint32_t k{title}Indices[] = {{", words(packed), "};", ""]
        rows.append(f"    {{k{title}Vertices, k{title}Indices, {len(data)}, {len(indices)}, "
                    f"{fitted['away']:.3f}f}},")
    out += ["// By Device.", f"inline constexpr std::array<Rear, {len(rows)}> kRears = {{{{", *rows, "}};", "", "}", ""]
    with open(os.path.join(ROOT, "src", "goggles_data.h"), "w") as file:
        file.write("\n".join(out))
    for image in list(bpy.data.images):
        bpy.data.images.remove(image)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, "art", "blend", "swing.blend"), compress=True)


if __name__ == "__main__":
    main(*sys.argv[sys.argv.index("--") + 1:])
