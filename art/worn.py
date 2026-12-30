"""The goggles on the player's head: the harness reshaped round the playable mercenaries' own heads and the housing that
turns about its hinge, made of the same pieces as the ones lying down and so with their maps.
blender -b -P art/worn.py -- <work folder>, with every body in <work folder>/bodies as jackall-cli packs it.
Writes <name>_band.fc2model and <name>_optic.fc2model there, <name>_switch, what works its picture, and <name>_mount, the piece of housing
that is on, which the wearer sees; <name>_dial where the brightness has its own, <name>_dim where less of it has another, <name>_prev for the mode before, and <name>_rest where the
brightness is on another piece; and
src/worn_data.h."""
import json
import math
import os
import sys
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector
from mathutils.bvhtree import BVHTree

import devices
import export
from kit import BACK, BAND, DOWN, OPTIC, SWITCH, UP, Kit

HEADER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "worn_data.h")
HEADS = ("andrehyppolite", "frankbilders", "hakimechebbi", "josipidromeno", "martyalencar", "paulferenc", "quarbani", "warrenclyde", "xianyongbai")
# Loose hair, which lies over a strap rather than under it: Warren Clyde's spikes and Andre Hyppolite's locks.
HAIR = ("CROMAGNOLI-M-2008030651031699", "HTRANDAFIR-M-2008052048783095")
# Nor the knot of Quarbani Singh's turban, over the strap's way: what of him is higher and further ahead than this.
KNOT = ("quarbani", 85.0, 186.0)
# The skulls differ more than the faces: how much further ahead and higher than by his forehead and eyes, in
# millimetres, a man wears his, so that one size is close on all.
FITTED = {"frankbilders": (-4, 0), "hakimechebbi": (3, 0), "paulferenc": (0, 7), "quarbani": (-4, -5), "warrenclyde": (3, 0)}
# How far up each optic is stowed, in degrees, and what it moves besides, in millimetres.
STOWED = {"pnv57e": (112, (0, 0, 0)), "pvs5": (17, (0, 3, 3)), "pvs7": (112, (0, 0, 0)), "pvs15": (112, (0, 0, 0)),
          "thermal160": (112, (0, 0, 0)), "thermal320": (112, (0, 0, 0)), "psq20": (112, (0, 0, 0))}
MONOCULARS = ("thermal160", "thermal320", "psq20")
# How much of the housing about its button or knob the wearer sees as he works it: in the kit's millimetres, from one corner to another.
MOUNTS = {"thermal160": ((-50, 87, 6), (9, 122, 28)), "thermal320": ((-60, 32, 10), (-4, 74, 36)), "psq20": ((21, 63, -9), (44, 92, 46)),
          "pnv57e": ((57, 34, -12), (80, 63, 24)), "pvs5": ((-15, 43, -34), (15, 55, 3)), "pvs7": ((-60, 68, -14), (-33, 84, 18)),
          "pvs15": ((-14, 67, 2), (14, 80, 35))}
RESTS = {"thermal160": ((27, 28, -17), (57, 61, 17))}
BROW, BEND = 66.0, 0.0085
# How deep the forehead sits in the plate's cushion, where it comes furthest.
PRESSED = 4.0


class Head:
    """A mercenary's head in millimetres about the Head bone's place, upright: x to his right, y ahead, z up."""
    def __init__(self, work, name):
        mesh = json.loads(zipfile.ZipFile(f"{work}/bodies/{name}.fc2model").read("model/mesh.json"))
        nodes, world = mesh["nodes"], []
        for node in mesh["nodes"]:
            x, y, z, w = node["rotation"]
            own = Matrix.Translation(node["translation"]) @ Quaternion((w, x, y, z)).to_matrix().to_4x4()
            world.append(world[node["parent"]] @ own if node["parent"] < len(world) else own)
        rest = {node["name"]: matrix for node, matrix in zip(nodes, world)}
        self.name, self.bone = name, rest["Head"]
        root = Matrix.Translation(-self.bone.translation) @ rest["Root"]
        points, faces = [], []
        for g in mesh["lods"][0]["geometry"]:
            base = len(points)
            points += [root @ Vector(p) * 1000 for p in np.reshape(g["positions"], (-1, 3)).tolist()]
            material = mesh["materials"][mesh["parts"][g["part"]]["clusters"][g["cluster"]]["material_index"]]
            loose = any(h in material for h in HAIR)
            for t in np.reshape(g["indices"], (-1, 3)).tolist():
                corners = [points[base + i] for i in t]
                if not loose and not (name == KNOT[0] and min(c.y for c in corners) > KNOT[1] and min(c.z for c in corners) > KNOT[2]):
                    faces.append([base + i for i in t[::-1]])
        self.points = points
        self.skin = BVHTree.FromPolygons(points, faces)
        self.eyes = (rest["L_Eye"].translation + rest["R_Eye"].translation) / 2 * 1000 - self.bone.translation * 1000
        further, higher = FITTED.get(name, (0, 0))
        self.eyes.z += higher
        # Set back from the plate until the forehead is pressed into it.
        ahead = max(hit.y + BEND * x * x for x in range(-40, 41, 5) for z in range(int(BROW) - 15, int(BROW) + 16, 5)
                    for hit in [self.skin.ray_cast(Vector((x, 400, self.eyes.z + z)), Vector((0, -1, 0)))[0]] if hit)
        self.origin = Vector((0, ahead + 1 - PRESSED + further, self.eyes.z))


def hull(points):
    """The convex outline round points in a plane, counter-clockwise."""
    points = sorted({(round(a, 4), round(b, 4)) for a, b in points})
    def half(points):
        out = []
        for p in points:
            while len(out) > 1 and (out[-1][0] - out[-2][0]) * (p[1] - out[-2][1]) <= (out[-1][1] - out[-2][1]) * (p[0] - out[-2][0]):
                out.pop()
            out.append(p)
        return out[:-1]
    return half(points) + half(points[::-1])


def reach(outline, centre, along):
    """How far out from `centre` an outline is; the centre itself may lie on it."""
    far = 0.0
    for a, b in zip(outline, outline[1:] + outline[:1]):
        e = (b[0] - a[0], b[1] - a[1])
        d = along[0] * e[1] - along[1] * e[0]
        if abs(d) > 1e-9:
            w = (a[0] - centre[0], a[1] - centre[1])
            t, s = (w[0] * e[1] - w[1] * e[0]) / d, (w[0] * along[1] - w[1] * along[0]) / d
            if -1e-6 <= s <= 1 + 1e-6:
                far = max(far, t)
    assert far > 20, "no outline there"
    return far


class Fit:
    """What art/devices.py asks of the heads, in a device's own axes: millimetres about its origin, between the eyes."""
    CLEAR = 1.6  # from the skin to the webbing's middle

    def __init__(self, heads, name):
        self.heads = heads
        self.brow, self.bend = BROW, BEND
        self.aside = 32.0 if name in MONOCULARS else 0.0
        self.temple = (-90, -26, -16)
        self.hinge = None
        self.axis = -sum(h.origin.y for h in heads) / len(heads) - 5

    def out(self, turn, z):
        """The furthest any head comes from the axis at a height, `turn` radians round from ahead to the right."""
        along = Vector((math.sin(turn), math.cos(turn), 0))
        far = 0.0
        for head in self.heads:
            start = Vector((0, self.axis, z)) + head.origin + along * 300
            hit = head.skin.ray_cast(start, -along, 300)
            if hit[0]:
                far = max(far, 300 - hit[3])
        return far

    def band(self, turns, heights, width, clear, ends=()):
        """Webbing drawn taut round the heads through those turns and heights: its middle and its outward side."""
        rows = []
        for turn, z in zip(turns, heights):
            low, mid, high = (self.out(turn, z + d * width / 2) for d in (-0.95, 0, 0.95))
            lean = max(-0.6, min(0.6, (low - high) / (0.95 * width)))
            rows.append((max(mid, (low + high) / 2), lean))
        places = [(math.sin(t) * (r + clear), self.axis + math.cos(t) * (r + clear)) for t, (r, _) in zip(turns, rows)]
        outline = hull(places + [(e[0], e[1]) for e in ends] + ([(0, self.axis)] if ends else []))
        path, ups = [], []
        for turn, z, (_, lean) in zip(turns, heights, rows):
            along = (math.sin(turn), math.cos(turn))
            far = reach(outline, (0, self.axis), along)
            path.append(Vector((along[0] * far, self.axis + along[1] * far, z)))
        for i, (_, lean) in enumerate(rows):
            run = path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]
            side = run.cross(Vector((0, 0, 1))).normalized()
            if side.dot(path[i] - Vector((0, self.axis, path[i].z))) < 0:
                side = -side
            ups.append((side + Vector((0, 0, lean))).normalized())
        return path, ups

    def round(self, count, half, width, pad):
        """From the brow plate's right end over the ears, round below the skull's bulge and back to its left end."""
        start = Vector((half, 8 - self.bend * half * half - 3, self.brow))
        first = math.atan2(start.x, start.y - self.axis)
        turns = [first + (2 * math.pi - 2 * first) * i / (count - 1) for i in range(count)]
        def height(turn):
            round_ = math.degrees(min(turn, 2 * math.pi - turn))
            return float(np.interp(round_, (math.degrees(first), 50, 75, 95, 120, 150, 180), (self.brow, 62, 53, 44, 28, 10, 4)))
        heights = [height(t) for t in turns]
        path, ups = self.band(turns, heights, width, self.CLEAR, [(start.x, start.y), (-start.x, start.y)])
        # Over the nape pad's own thickness.
        for i, t in enumerate(turns):
            near = max(0.0, 1 - abs(t - math.pi) / 0.55)
            path[i] += Vector((math.sin(t), math.cos(t), 0)) * pad * near * near * (3 - 2 * near)
        path[0], path[-1] = start, Vector((-start.x, start.y, start.z))
        self.belt = (turns, path, ups)
        return path, ups

    def side(self, count, x, start, width, heights):
        """One side strap of the face mask: from its lug above the ear to the pad behind."""
        first = math.atan2(abs(start[0]), start[1] - self.axis)
        turns = [first + (math.pi - 0.16 - first) * i / (count - 1) for i in range(count)]
        levels = [float(np.interp(math.degrees(t), (math.degrees(first), 100, 170), (start[2] * 0.8, *heights))) for t in turns]
        path, ups = self.band(turns, levels, width, self.CLEAR + (0 if start[2] > 0 else 0.6), [(abs(start[0]), start[1]), (-abs(start[0]), start[1])])
        return [Vector((x * p.x, p.y, p.z)) for p in path], [Vector((x * u.x, u.y, u.z)) for u in ups]

    def back(self, z, tall, thick):
        """Where the middle of a pad that tall lies on the back of the heads."""
        far = max(self.out(math.pi, z + d * tall) for d in (-0.4, -0.2, 0, 0.2, 0.4))
        return self.axis - far - thick, z

    def over(self, count, start, end, width):
        """Over the crown in the middle, from the plate to the pad."""
        low = 30.0
        def polar(p):
            return math.atan2(p[2] - low, p[1] - self.axis)
        first, last = polar(start), polar(end) % (2 * math.pi)
        turns = [first + (last - first) * i / (count - 1) for i in range(count)]
        places = [(start[1], start[2]), (end[1], end[2]), (self.axis, low)]
        for i in range(61):
            t = first + (last - first) * i / 60
            along = Vector((0, math.cos(t), math.sin(t)))
            far = 0.0
            for head in self.heads:
                for x in (-0.45 * width, 0, 0.45 * width):
                    hit = head.skin.ray_cast(Vector((x, self.axis, low)) + head.origin + along * 300, -along, 300)
                    if hit[0]:
                        far = max(far, 300 - hit[3])
            # Its ends are within the plate and the pad, whatever is there.
            if 3 < i < 55:
                places.append((self.axis + along.y * (far + self.CLEAR), low + along.z * (far + self.CLEAR)))
        outline = hull(places)
        path = [Vector(start)]
        for t in turns[1:-1]:
            far = reach(outline, (self.axis, low), (math.cos(t), math.sin(t)))
            path.append(Vector((0, self.axis + math.cos(t) * far, low + math.sin(t) * far)))
        path.append(Vector(end))
        ups = []
        for i in range(count):
            run = path[min(i + 1, count - 1)] - path[max(i - 1, 0)]
            up = Vector((1, 0, 0)).cross(run).normalized()
            ups.append(up if up.dot(path[i] - Vector((0, self.axis, low))) > 0 else -up)
        return path, ups

    def lead(self, count, start, end, radius, width):
        """A cable from the box behind to the right end of the brow plate, tied along under the side strap."""
        turns, path, ups = self.belt
        half = len(turns) // 2
        near = [i for i in range(half, -1, -1) if 0.5 < turns[i] < 2.55]
        rail = [Vector(start)]
        for i in near:
            z = path[i].z - width / 2 - radius - 1
            far = max(self.out(turns[i], z + d) for d in (-radius, 0, radius)) + radius + 0.8
            far = max(far, math.hypot(path[i].x, path[i].y - self.axis) - 1)
            rail.append(Vector((math.sin(turns[i]) * far, self.axis + math.cos(turns[i]) * far, z)))
        rail.append(Vector(end))
        run = [0.0]
        for a, b in zip(rail, rail[1:]):
            run.append(run[-1] + (b - a).length)
        places = np.linspace(0, run[-1], count)
        return [Vector([float(np.interp(p, run, [v[i] for v in rail])) for i in range(3)]) for p in places]


def pieces(name, kit):
    """The kit's faces nothing of their own part covers, by order: what of the band the optic hides shows when it is up."""
    whole, shown = kit.bm, {}
    for part in sorted({f[whole.faces.layers.int["part"]] for f in whole.faces}):
        kit.bm = whole.copy()
        layer, order = kit.bm.faces.layers.int["part"], kit.bm.faces.layers.int["order"]
        bmesh.ops.delete(kit.bm, geom=[f for f in kit.bm.faces if f[layer] != part], context="FACES")
        kit.cull()
        shown[part] = {f[order] for f in kit.bm.faces}
        kit.bm.free()
    kit.bm = whole
    return shown


def cut(bm, low, high):
    """Leaves the block between two corners, and closes it where that cuts it with the surface of its largest side."""
    chart = bm.loops.layers.uv["UVMap"]
    for corner, way in ((low, -1), (high, 1)):
        for i in range(3):
            out = Vector([way * (i == j) for j in range(3)])
            made = bmesh.ops.bisect_plane(bm, geom=[*bm.verts, *bm.edges, *bm.faces], plane_co=corner, plane_no=out, clear_outer=True)
            bm.normal_update()
            open_ = {e for e in made["geom_cut"] if isinstance(e, bmesh.types.BMEdge) and len(e.link_faces) == 1}
            while open_:
                # Round it, and straight across where what is hidden was left out.
                edge = open_.pop()
                ring = [*edge.verts]
                for _ in range(2):
                    while following := next((e for e in ring[-1].link_edges if e in open_), None):
                        open_.discard(following)
                        ring.append(following.other_vert(ring[-1]))
                    ring.reverse()
                ring = list(dict.fromkeys(ring))
                area = sum(((ring[k - 1].co - ring[0].co).cross(v.co - ring[0].co) for k, v in enumerate(ring)), Vector())
                if len(ring) < 3 or area.length < 8.0:
                    continue
                like = max((f for f in bm.faces if not f.material_index), key=lambda f: f.calc_area())
                try:
                    cap = bm.faces.new(ring if area.dot(out) > 0 else ring[::-1])
                except ValueError:
                    continue
                # Within that side's own piece of the map.
                cap.material_index = 0
                middle, side = sum((v.co for v in cap.verts), Vector()) / len(cap.verts), Vector([float(j == (i + 1) % 3) for j in range(3)])
                far = max((v.co - middle).length for v in cap.verts)
                a, b, c = (like.loops[k][chart].uv for k in (0, len(like.loops) // 3, 2 * len(like.loops) // 3))
                for loop in cap.loops:
                    at = (loop.vert.co - middle) / far
                    loop[chart].uv = (a + b + c) / 3 + (b - a) * (0.3 * at.dot(side)) + (c - a) * (0.3 * at.dot(out.cross(side)))


def shape(name, work, fit):
    """The two meshes, in metres in a device's axes, wearing the maps of the one lying down."""
    lying = devices.make(name)
    with bpy.data.libraries.load(f"{work}/{name}.blend") as (_, into):
        into.objects = [name]
    baked = into.objects[0].data
    mine = lying.data
    assert len(baked.polygons) == len(mine.polygons), f"{name}.blend is not of this art/devices.py"
    order = [v.value for v in mine.attributes["order"].data]
    uv, maps, centres = baked.uv_layers["UVMap"].data, {}, {}
    for i, (a, b) in enumerate(zip(mine.polygons, baked.polygons)):
        assert (a.center - b.center).length < 1e-5 and a.loop_total == b.loop_total, f"{name}.blend is not of this art/devices.py"
        maps[order[i]] = [uv[l].uv.copy() for l in b.loop_indices]
    kit = Kit(name)
    kit.worn = fit
    devices.OBJECTS[name](kit)
    slack = Kit(name)
    devices.OBJECTS[name](slack)
    # The maps are found by the order of making, so the worn pieces must be face for face those lying down.
    assert [len(f.verts) for f in kit.bm.faces] == [len(f.verts) for f in slack.bm.faces], f"{name} is not made of the same faces worn"
    shown = pieces(name, kit)
    kit.bm.normal_update()
    known = np.array(sorted(maps))
    made, bare = {}, 0
    stems = [(BAND, "band"), (OPTIC, "optic"), (SWITCH, "switch"), (OPTIC, "mount")]
    stems += [(UP, "dial")] * (UP in shown) + [(DOWN, "dim")] * (DOWN in shown) + [(BACK, "prev")] * (BACK in shown) + [(OPTIC, "rest")] * (name in RESTS)
    boxes = {"mount": MOUNTS, "rest": RESTS}
    for part, stem in stems:
        bm = kit.bm.copy()
        index, layer, chart = bm.faces.layers.int["order"], bm.faces.layers.int["part"], bm.loops.layers.uv["UVMap"]
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f[index] not in shown[part]], context="FACES")
        lens = kit.materials.index("lens")
        for face in bm.faces:
            face.material_index = int(face.material_index == lens)
            here = maps.get(face[index])
            if here is None:
                # It was hidden in the one lying down: it borrows its neighbour's map.
                bare += 1
                here = maps[int(known[np.abs(known - face[index]).argmin()])]
            for i, loop in enumerate(face.loops):
                loop[chart].uv = here[i % len(here)]
        if stem in boxes:
            cut(bm, *(Vector(corner) + Vector((fit.aside, 0, 0)) for corner in boxes[stem][name]))
        for edge in bm.edges:
            if len(edge.link_faces) == 2 and (edge.calc_face_angle(0) > math.radians(38) or edge.link_faces[0].material_index != edge.link_faces[1].material_index):
                edge.smooth = False
        mesh = bpy.data.meshes.new(f"{name}_{stem}")
        bm.to_mesh(mesh)
        bm.free()
        mesh.transform(Matrix.Scale(0.001, 4))
        obj = bpy.data.objects.new(mesh.name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        for kind in ("body", "lens"):
            mesh.materials.append(bpy.data.materials.get(kind) or bpy.data.materials.new(kind))
        obj.modifiers.new("Weighted", "WEIGHTED_NORMAL").keep_sharp = True
        made[stem] = obj
    print("WORN", name, "faces", [len(o.data.polygons) for o in made.values()], "borrowed maps", bare)
    return made


def covered(name, made, heads, middle):
    """What share of the band is under each man's skin: the insides of the cushions, and no more."""
    worst = {}
    mesh = made["band"].data
    for head in heads:
        inside = 0
        for v in mesh.vertices:
            p = v.co * 1000 + head.origin
            hit = head.skin.ray_cast(p, Vector((p.x, p.y - middle, max(p.z - head.origin.z - 40, 0))).normalized(), 40)
            inside += hit[0] is not None
        worst[head.name] = round(inside / len(mesh.vertices), 3)
    print("UNDER", name, worst)
    assert max(worst.values()) < 0.03, "more than the cushions is under the skin"


def header(heads, base, hinges, sides):
    def row(values):
        return ", ".join(f"{v:.6f}f" for v in values)
    bone = heads[0].bone.to_3x3()
    assert all(abs(a - b) < 1e-4 for h in heads for m, n in zip(h.bone.to_3x3(), bone) for a, b in zip(m, n))
    lines = ["// Generated by art/worn.py from the game's own bodies and the models in art/: do not edit.", "#pragma once", "",
             "namespace NightVision::Worn {", "",
             "// Row vectors, as the engine keeps them: takes a worn model's axes (x to the wearer's right, y ahead, z up, about the",
             "// Head bone's place) into the Head bone's own, which run up, ahead and to the left.",
             "inline constexpr float kHead[16] = {"]
    lines += [f"    {row(bone[i])}, 0.0f," for i in range(3)] + ["    0.0f, 0.0f, 0.0f, 1.0f,", "};", "",
              "// Between the eyes, in the same axes.", f"inline constexpr float kEyes[3] = {{{row(base / 1000)}}};", "",
             "// What the optic turns about; how far up it is stowed, in radians about x, its front rising; and how far it moves",
              "// besides when it is, in metres; and its left side, where a hand takes it. By Device.",
              "struct Hinge {", "    float place[3];", "    float up;", "    float lift[3];", "    float side[3];", "};",
              f"inline constexpr Hinge kHinges[{len(hinges)}] = {{"]
    for name, hinge in hinges.items():
        angle, lift = STOWED[name]
        place = (Vector(hinge) + base) / 1000
        lines.append(f"    {{{{{row(place)}}}, {math.radians(angle):.6f}f, {{{row(v / 1000 for v in lift)}}}, {{{row(sides[name] + base / 1000)}}}}}, // {name}")
    lines += ["};", "", "// How far each playable character's brow is from where the models have it, in the models' axes: added to both before",
              "// kHead. `model` is in the path of his body, graphics\\actors\\buddy_<model>\\<model>.xbg.",
              "struct Wearer {", "    const char* model;", "    float shift[3];", "};", f"inline constexpr Wearer kWearers[{len(heads)}] = {{"]
    lines += [f"    {{\"{h.name}\", {{{row((h.origin - base) / 1000)}}}}}," for h in heads]
    lines += ["};", "", "}", ""]
    with open(HEADER, "w") as file:
        file.write("\n".join(lines))


def main(work):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    heads = [Head(work, name) for name in HEADS]
    base = Vector([(min(h.origin[i] for h in heads) + max(h.origin[i] for h in heads)) / 2 for i in range(3)])
    print("ORIGINS", {h.name: [round(v, 1) for v in h.origin - base] for h in heads}, "about", [round(v, 1) for v in base])
    hinges, sides = {}, {}
    for name in devices.OBJECTS:
        if name not in STOWED:
            continue
        fit = Fit(heads, name)
        made = shape(name, work, fit)
        hinges[name] = fit.hinge
        covered(name, made, heads, sum(h.origin.y for h in heads) / len(heads) + fit.axis)
        # Its middle ahead, level with the eyes.
        sides[name] = Vector((min(v.co.x for v in made["optic"].data.vertices if 0.07 < v.co.y < 0.1 and v.co.z < 0.05), 0.085, 0))
        total = sum(len(p.vertices) - 2 for stem, o in made.items() if stem not in ("mount", "rest") for p in o.data.polygons)
        for stem, obj in made.items():
            obj.data.transform(Matrix.Translation(base / 1000))
            own = sum(len(p.vertices) - 2 for p in obj.data.polygons)
            export.write(work, name, f"{name}_{stem}", obj, int(min(1, export.FULL / total) * own), maps=False)
    header(heads, base, hinges, sides)
    bpy.ops.wm.save_as_mainfile(filepath=f"{work}/worn.blend", compress=True)


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1])
