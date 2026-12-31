"""Hard-surface building blocks. Millimetres: x to the wearer's right, y the way they look, z up, the eyes at 0."""
import math

import bmesh
import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

TAU = 2 * math.pi
# How thick a data plate is, in millimetres.
PROUD = 0.15
# What works the picture's mode is SWITCH, or that is the next one and BACK the one before, and its brightness UP and DOWN, or UP alone
# where one thing does both.
OPTIC, BAND, SWITCH, RAIL, UP, DOWN, BACK, LOW, HIGH, WOOD, TUBE = range(11)


def place(at=(0, 0, 0), axis=(0, 1, 0), turn=0.0):
    """A frame at `at` whose own y runs along `axis`, turned about it by `turn` degrees."""
    axis = Vector(axis).normalized()
    turned = Vector((0, 1, 0)).rotation_difference(axis)
    if axis.y < -0.9999:
        turned = Matrix.Rotation(math.pi, 3, "Z").to_quaternion()
    return Matrix.Translation(at) @ turned.to_matrix().to_4x4() @ Matrix.Rotation(math.radians(turn), 4, "Y")


def oval(w, h, power=2.0, count=32, x=0.0, z=0.0):
    """A superellipse, counter-clockwise seen from behind: power 2 is an ellipse, more is squarer."""
    points = []
    for i in range(count):
        a = TAU * (i + 0.5) / count
        c, s = math.cos(a), math.sin(a)
        points.append((x + w / 2 * math.copysign(abs(c) ** (2 / power), c),
                       z + h / 2 * math.copysign(abs(s) ** (2 / power), s)))
    return points


class Kit:
    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.materials = []
        self.uv = self.bm.loops.layers.uv.new("UVMap")
        # Labels and lenses come with their own UVs: 1 marks a face whose map is set.
        # Millimetres along and across webbing and conduit, for their weave; 0 to 1 over a data plate.
        self.grain = self.bm.loops.layers.uv.new("Grain")
        self.fixed = self.bm.faces.layers.int.new("fixed")
        self.at = Matrix()
        # Worn on a head, art/worn.py's Fit; what turns about the hinge apart from what stays on the head and from what is pressed
        # or turned to change the picture; and each face's place in the order made, by which the worn pieces find the map of the
        # same pieces lying down.
        self.worn = None
        self.part = OPTIC
        self.parts = self.bm.faces.layers.int.new("part")
        self.order = self.bm.faces.layers.int.new("order")

    def slot(self, material):
        if material not in self.materials:
            self.materials.append(material)
        return self.materials.index(material)

    def _finish(self, verts, faces, material, frame, bevel=0.0, segments=2, angle=30.0, recalc=True):
        """Adds one closed piece, with its edges over `angle` rounded by `bevel`."""
        piece = bmesh.new()
        made = [piece.verts.new(v) for v in verts]
        for face in faces:
            if len({*face}) > 2:
                piece.faces.new([made[i] for i in dict.fromkeys(face)])
        bmesh.ops.remove_doubles(piece, verts=piece.verts, dist=1e-4)
        if recalc:
            bmesh.ops.recalc_face_normals(piece, faces=piece.faces)
            if piece.calc_volume(signed=True) < 0:
                bmesh.ops.reverse_faces(piece, faces=piece.faces)
        if bevel > 0:
            sharp = [e for e in piece.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(angle)]
            bmesh.ops.bevel(piece, geom=sharp, offset=bevel, segments=segments, profile=0.5, affect="EDGES",
                            clamp_overlap=True)
        mesh = bpy.data.meshes.new("piece")
        piece.to_mesh(mesh)
        piece.free()
        before = len(self.bm.faces)
        mesh.transform(self.at @ (frame or Matrix()))
        self.bm.from_mesh(mesh)
        bpy.data.meshes.remove(mesh)
        self.bm.faces.ensure_lookup_table()
        index = self.slot(material)
        new = self.bm.faces[before:]
        for number, face in enumerate(new):
            face[self.parts], face[self.order] = self.part, before + number
            face.material_index = index
            face.smooth = True
        return new

    def lathe(self, profile, material, frame=None, count=24, ribs=0, depth=1.0, bevel=0.0):
        """Turns (y, radius) pairs about y. `ribs` cuts that many grips into it, `depth` deep."""
        count = ribs * 4 if ribs else count
        verts, faces = [], []
        rows = [(profile[0][0], 0.0), *profile, (profile[-1][0], 0.0)]
        for y, r in rows:
            for i in range(count):
                inner = depth if ribs and i % 4 > 1 and r > 0 else 0.0
                a = TAU * (i + (0.18 * (1 if i % 2 else -1) if ribs else 0.5)) / count
                verts.append(((r - inner) * math.cos(a), y, (r - inner) * math.sin(a)))
        for j in range(len(rows) - 1):
            for i in range(count):
                n = (i + 1) % count
                quad = [j * count + i, j * count + n, (j + 1) * count + n, (j + 1) * count + i]
                if rows[j][1] == 0:
                    quad = [j * count, quad[2], quad[3]]
                elif rows[j + 1][1] == 0:
                    quad = [quad[0], quad[1], (j + 1) * count]
                faces.append(quad)
        used = sorted({i for f in faces for i in f})
        renumber = {old: new for new, old in enumerate(used)}
        return self._finish([verts[i] for i in used], [[renumber[i] for i in f] for f in faces], material, frame, bevel)

    def loft(self, sections, material, frame=None, bevel=0.0, segments=1, angle=35.0, closed=False):
        """Skins (y, [(x, z)...]) sections; or [(x, y, z)...] ones. `closed` joins the last to the first."""
        rows = []
        for section in sections:
            if isinstance(section, tuple) and not hasattr(section[0], "__len__"):
                rows.append([(x, section[0], z) for x, z in section[1]])
            else:
                rows.append(list(section))
        n = len(rows[0])
        verts = [v for row in rows for v in row]
        faces = []
        spans = len(rows) if closed else len(rows) - 1
        for j in range(spans):
            k = (j + 1) % len(rows)
            for i in range(n):
                m = (i + 1) % n
                faces.append([j * n + i, j * n + m, k * n + m, k * n + i])
        if not closed:
            faces += [list(range(n)), list(range((len(rows) - 1) * n, len(rows) * n))]
        return self._finish(verts, faces, material, frame, bevel, segments, angle)

    def slab(self, outline, y0, y1, material, frame=None, bevel=1.0, segments=1):
        """An (x, z) outline pushed from y0 to y1."""
        return self.loft([(y0, outline), (y1, outline)], material, frame, bevel, segments)

    def box(self, size, at, material, bevel=1.5, segments=0, frame=None):
        x, y, z = (s / 2 for s in size)
        # Small ones get a plain chamfer: the bake rounds it.
        segments = segments or (2 if min(size) > 20 else 1)
        frame = (frame or Matrix()) @ Matrix.Translation(at)
        return self.slab([(-x, -z), (x, -z), (x, z), (-x, z)], -y, y, material, frame, bevel, segments)

    def sweep(self, path, section, material, ups=None, steps=0, frame=None, closed=False, scale=None):
        """Runs an (across, up) section along a path. `ups` is each point's own up; `steps` smooths the path."""
        path = [Vector(p) for p in path]
        ups = [Vector(u) for u in ups] if ups else [Vector((0, 0, 1))] * len(path)
        if steps:
            path, ups = smooth(path, steps, closed), smooth(ups, steps, closed)
        rows = []
        for i, point in enumerate(path):
            before = path[i - 1] if i or closed else point
            after = path[(i + 1) % len(path)] if i + 1 < len(path) or closed else point
            along = (after - before).normalized()
            across = along.cross(ups[i]).normalized()
            up = across.cross(along)
            size = scale(i / (len(path) - 1)) if scale else 1.0
            rows.append([tuple(point + across * a * size + up * b * size) for a, b in section])
        return self.loft(rows, material, frame, closed=closed)

    def strap(self, path, width, material="web", thick=2.2, ups=None, steps=4, closed=False):
        """Webbing: flat, its width across the path and its face along `ups`."""
        w, t = width / 2, thick / 2
        section = [(-w, 0), (-w + 1, -t), (w - 1, -t), (w, 0), (w - 1, t), (-w + 1, t)]
        return self._lay(self.sweep(path, section, material, ups, steps, closed=closed), path, steps, ups)

    def cable(self, path, radius, material="rubber", steps=4, sides=6):
        ring = [(radius * math.cos(TAU * i / sides), radius * math.sin(TAU * i / sides)) for i in range(sides)]
        return self._lay(self.sweep(path, ring, material, [(0.13, 0.21, 1)] * len(path), steps), path, steps)

    def _lay(self, faces, path, steps, ups=None):
        """Writes how far along the path and across it each corner lies."""
        line = smooth([Vector(p) for p in path], steps) if steps else [Vector(p) for p in path]
        ups = smooth([Vector(u) for u in ups or [(0, 0, 1)] * len(path)], steps)
        run = [0.0]
        for a, b in zip(line, line[1:]):
            run.append(run[-1] + (b - a).length)
        inverse = self.at.inverted()
        for face in faces:
            for loop in face.loops:
                p = inverse @ loop.vert.co
                i = min(range(len(line)), key=lambda n: (line[n] - p).length)
                along = (line[min(i + 1, len(line) - 1)] - line[max(i - 1, 0)]).normalized()
                loop[self.grain].uv = (run[i], (p - line[i]).dot(along.cross(ups[i]).normalized()))
        return faces

    def buckle(self, at, width, along, up, material="polymer"):
        """A tri-glide lying on webbing."""
        along, up = Vector(along).normalized(), Vector(up).normalized()
        across = along.cross(up).normalized()
        frame = Matrix.Translation(at) @ Matrix((across, along, across.cross(along))).transposed().to_4x4()
        for y in (-7, 0, 7):
            self.box((width + 3, 2.6, 2.8), (0, y, 1.6), material, 0, 1, frame)
        for x in (-1, 1):
            self.box((3, 16.6, 3.2), (x * (width / 2 + 2.2), 0, 1.5), material, 0.7, 1, frame)

    def screw(self, at, out, radius=2.2, material="steel", kind="slot"):
        """A screw head standing 0.8 out of the surface."""
        frame = place(at, out, 33.0 * (at[0] + 2 * at[2]))
        r = radius
        if kind == "hex":
            self.lathe([(-1, r), (1.1, r), (1.1, r * 0.55), (0.3, r * 0.5)], material, frame, 8)
        else:
            self.lathe([(-1, r), (0.5, r), (1.0, r * 0.7)], material, frame, 9)
            self.box((r * 1.7, 0.5, r * 0.3), (0, 0.85, 0), "void", 0, 1, frame)

    def lens(self, radius, y, coating, frame=None, bulge=0.18, count=20, facing=1):
        """A dome of coated glass; `coating` is a cell of the shared lens texture."""
        frame = frame or Matrix()
        rings = [(radius, 0.0), (radius * 0.6, bulge * radius * 0.64)]
        verts = [(r * math.cos(TAU * i / count), y + facing * d, r * math.sin(TAU * i / count))
                 for r, d in rings for i in range(count)] + [(0, y + facing * bulge * radius, 0)]
        faces = [[j * count + i, j * count + (i + 1) % count, (j + 1) * count + (i + 1) % count, (j + 1) * count + i]
                 for i in range(count) for j in (0,)]
        faces += [[count + i, count + (i + 1) % count, 2 * count] for i in range(count)]
        if facing > 0:
            faces = [f[::-1] for f in faces]
        new = self._finish(verts, faces, "lens", frame, recalc=False)
        inverse = (self.at @ frame).inverted()
        for face in new:
            face[self.fixed] = 1
            for loop in face.loops:
                p = inverse @ loop.vert.co
                loop[self.uv].uv = ((coating % 2 + 0.5 + p.x / radius * 0.48) / 2, (coating // 2 + 0.5 + p.z / radius * 0.48) / 2)
        return new

    def plate(self, at, out, up, size, cell):
        """A data plate showing the label texture's `cell`: cut out of what its part already has under it, so that it lies on that all over."""
        turn = self.at.to_3x3()
        at, out, up = self.at @ Vector(at), (turn @ Vector(out)).normalized(), (turn @ Vector(up)).normalized()
        w, h = size[0] / 2, size[1] / 2
        patch = self.bm.copy()
        bmesh.ops.delete(patch, geom=[f for f in patch.faces if f[patch.faces.layers.int["part"]] != self.part], context="FACES")
        patch.normal_update()
        tree = BVHTree.FromBMesh(patch)
        # Squarely onto the surface where it is stuck, whichever way that turns out to face there.
        spots = [tree.ray_cast(at + out * 3 + up.cross(out) * w * a + up * h * b, -out, 15)[:2] for a in (-0.6, 0, 0.6) for b in (-0.6, 0, 0.6)]
        at, out = spots[4][0], sum((normal for _, normal in spots), Vector()).normalized()
        right = up.cross(out).normalized()
        up = out.cross(right)
        bmesh.ops.delete(patch, geom=[f for f in patch.faces if f.normal.dot(out) < 0.2 or any(
            min(side * ((v.co - at).dot(way)) for v in f.verts) > reach for way, reach in ((right, w), (up, h), (out, 10)) for side in (-1, 1))],
            context="FACES")
        bmesh.ops.triangulate(patch, faces=patch.faces)
        for way, reach in ((right, w), (up, h), (-right, w), (-up, h)):
            bmesh.ops.bisect_plane(patch, geom=[*patch.verts, *patch.edges, *patch.faces], plane_co=at + way * reach, plane_no=way, clear_outer=True)
        # Only what is uppermost: a strap well over it hides nothing.
        hidden = [f for f in patch.faces if tree.ray_cast(f.calc_center_median() + out * PROUD, out, 3)[0]]
        bmesh.ops.delete(patch, geom=hidden, context="FACES")
        backed = sum(f.calc_area() * f.normal.dot(out) for f in patch.faces) / (4 * w * h)
        assert backed > 0.99, f"{self.name}: only {backed:.0%} of label{cell} has something under it"
        patch.verts.index_update()
        back = self.at.inverted()
        faces = self._finish([tuple(back @ (v.co + out * PROUD)) for v in patch.verts], [[v.index for v in f.verts] for f in patch.faces],
                             "label%d" % cell, None, recalc=False)
        patch.free()
        for face in faces:
            for loop in face.loops:
                off = loop.vert.co - at
                loop[self.grain].uv = (off.dot(right) / w / 2 + 0.5, off.dot(up) / h / 2 + 0.5)

    def cull(self):
        """Drops the faces buried in other pieces: those from which nothing outside can be seen."""
        self.bm.normal_update()
        self.bm.faces.index_update()
        tree = BVHTree.FromBMesh(self.bm)
        golden = math.pi * (3 - math.sqrt(5))
        sky = [Vector((math.cos(golden * i) * math.sqrt(1 - z * z), math.sin(golden * i) * math.sqrt(1 - z * z), z))
               for i in range(48) for z in [1 - (2 * i + 1) / 48]]

        def clear(face, start, along):
            at, _, index, _ = tree.ray_cast(start, along)
            if index == face.index:
                # A twisted quad bulges past its own middle.
                index = tree.ray_cast(at + along * 0.05, along)[2]
            return index is None
        buried = []
        for face in self.bm.faces:
            middle = face.calc_center_median()
            points = [middle] + [middle.lerp(v.co, reach) for v in face.verts for reach in (0.5, 0.9)]
            if not any(clear(face, p + face.normal * 0.05, d) for p in points for d in sky if d.dot(face.normal) > 0.05):
                buried.append(face)
        bmesh.ops.delete(self.bm, geom=buried, context="FACES")

    def build(self, ground=True):
        """The object, in metres, standing on the ground."""
        self.cull()
        mesh = bpy.data.meshes.new(self.name)
        self.bm.normal_update()
        for edge in self.bm.edges:
            if len(edge.link_faces) == 2 and (edge.calc_face_angle(0) > math.radians(38)
                                              or edge.link_faces[0].material_index != edge.link_faces[1].material_index):
                edge.smooth = False
        self.bm.to_mesh(mesh)
        low = min(v.co.z for v in mesh.vertices)
        middle = [(min(v.co[i] for v in mesh.vertices) + max(v.co[i] for v in mesh.vertices)) / 2 for i in range(2)]
        if ground:
            mesh.transform(Matrix.Scale(0.001, 4) @ Matrix.Translation((-middle[0], -middle[1], -low)))
        else:
            mesh.transform(Matrix.Scale(0.001, 4))
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        for name in self.materials:
            mesh.materials.append(bpy.data.materials.get(name) or bpy.data.materials.new(name))
        obj.modifiers.new("Weighted", "WEIGHTED_NORMAL").keep_sharp = True
        return obj


def smooth(points, steps, closed=False):
    """Catmull-Rom through every point."""
    out = []
    n = len(points)
    spans = n if closed else n - 1

    def at(i):
        return points[i % n] if closed else points[max(0, min(n - 1, i))]

    for i in range(spans):
        a, b, c, d = at(i - 1), at(i), at(i + 1), at(i + 2)
        for s in range(steps):
            t = s / steps
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    if not closed:
        out.append(points[-1])
    return out
