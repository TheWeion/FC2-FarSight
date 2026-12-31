"""What each part is made of, as shaders that bake.py turns into the game's diffuse, normal and specular maps."""
import os

import bpy

# base and `under` (what shows where it has worn) are sRGB; wear and dust 0 to 1; shine is the specular map's
# level, and what bare edges shine at; grain names a relief below, `relief` its depth in millimetres;
# chips is how far the paint has flaked.
SURFACES = {
    "polymer": dict(base=(58, 58, 57), under=(104, 101, 95), wear=0.55, dust=0.75, shine=0.20, edge=0.32, grain="fine", relief=0.06),
    "charcoal": dict(base=(70, 73, 76), under=(118, 118, 114), wear=0.5, dust=0.8, shine=0.22, edge=0.3, grain="fine", relief=0.07),
    "anodised": dict(base=(47, 47, 50), under=(166, 163, 156), wear=0.8, dust=0.6, shine=0.38, edge=0.85, grain="fine", relief=0.02),
    "black": dict(base=(31, 31, 32), under=(98, 96, 91), wear=0.5, dust=0.4, shine=0.24, edge=0.45, grain="fine", relief=0.05),
    "rubber": dict(base=(40, 39, 38), under=(74, 70, 65), wear=0.35, dust=1.0, shine=0.09, edge=0.12, grain="fine", relief=0.05),
    "foam": dict(base=(43, 42, 40), under=(82, 70, 55), wear=0.6, dust=0.9, shine=0.05, edge=0.06, grain="foam", relief=0.18),
    "olive": dict(base=(92, 94, 62), under=(62, 62, 50), wear=0.75, dust=0.9, shine=0.18, edge=0.35, grain="fine", relief=0.08, chips=0.6),
    "desert": dict(base=(150, 129, 94), under=(50, 49, 48), wear=0.95, dust=0.7, shine=0.14, edge=0.55, grain="fine", relief=0.06, chips=0.8),
    "hammer": dict(base=(108, 122, 108), under=(150, 146, 136), wear=0.95, dust=0.8, shine=0.42, edge=0.75, grain="hammer", relief=0.22, chips=1.0),
    "bakelite": dict(base=(48, 36, 31), under=(92, 68, 52), wear=0.5, dust=0.8, shine=0.45, edge=0.4, grain="none", relief=0.0),
    "leather": dict(base=(98, 60, 37), under=(142, 100, 66), wear=0.9, dust=0.7, shine=0.2, edge=0.14, grain="leather", relief=0.18),
    "steel": dict(base=(106, 104, 99), under=(164, 161, 154), wear=0.7, dust=0.8, shine=0.75, edge=0.95, grain="fine", relief=0.02),
    "alloy": dict(base=(112, 112, 110), under=(168, 166, 160), wear=0.7, dust=0.7, shine=0.6, edge=0.9, grain="fine", relief=0.02),
    "tape": dict(base=(136, 137, 134), under=(96, 92, 84), wear=0.5, dust=0.95, shine=0.24, edge=0.12, grain="cloth", relief=0.05),
    "conduit": dict(base=(120, 119, 114), under=(170, 168, 160), wear=0.8, dust=0.9, shine=0.6, edge=0.9, grain="coil", relief=0.5),
    "web": dict(base=(96, 98, 68), under=(128, 122, 92), wear=0.6, dust=0.9, shine=0.05, edge=0.05, grain="weave", relief=0.35),
    "webtan": dict(base=(146, 122, 86), under=(166, 146, 112), wear=0.6, dust=0.8, shine=0.05, edge=0.05, grain="weave", relief=0.35),
    "paint_white": dict(base=(206, 202, 190), under=(120, 116, 108), wear=0.3, dust=0.5, shine=0.15, edge=0.2, grain="none", relief=0.0),
    "void": dict(base=(18, 18, 18), under=(18, 18, 18), wear=0.0, dust=0.4, shine=0.04, edge=0.04, grain="none", relief=0.0),
}
# What eats into a bare metal as its gun is worn down: iron's rust, light and dark, and the white bloom of aluminium, in patches fewer.
RUST = {"steel": ((130, 74, 40), (66, 36, 24), 0.0), "anodised": ((158, 155, 146), (120, 117, 110), 0.13), "alloy": ((158, 155, 146), (120, 117, 110), 0.13)}
# The hard ones, which take a dent; the soft and the brittle do not.
DENTS = {"polymer": 0.6, "anodised": 1.3, "alloy": 1.3, "steel": 0.7, "olive": 1.6}
# The laterite of the red roads, and the paler dust that settles.
SOIL = (131, 78, 47)
DUST = (166, 122, 84)


def linear(rgb):
    return tuple((c / 255 / 12.92 if c / 255 <= 0.04045 else ((c / 255 + 0.055) / 1.055) ** 2.4) for c in rgb) + (1.0,)


class Graph:
    """Shorthand for building node trees: every method returns a socket."""
    def __init__(self, tree):
        self.tree = tree

    def node(self, kind, inputs=(), **settings):
        node = self.tree.nodes.new("ShaderNode" + kind)
        for key, value in settings.items():
            setattr(node, key, value)
        for key, value in dict(inputs).items():
            if isinstance(value, bpy.types.NodeSocket):
                self.tree.links.new(value, node.inputs[key])
            else:
                node.inputs[key].default_value = value
        return node

    def math(self, operation, a, b=0.0, clamp=False):
        return self.node("Math", {0: a, 1: b}, operation=operation, use_clamp=clamp).outputs[0]

    def step(self, value, low, high):
        return self.node("MapRange", {"Value": value, "From Min": low, "From Max": high}, interpolation_type="SMOOTHSTEP").outputs[0]

    def mix(self, factor, a, b):
        return self.node("MixRGB", {0: factor, 1: a, 2: b}).outputs[0]

    def level(self, factor, a, b):
        """a to b, for numbers."""
        return self.node("MapRange", {"Value": factor, "To Min": a, "To Max": b}).outputs[0]

    def noise(self, where, scale, detail=4.0, rough=0.55, offset=0.0):
        if offset:
            where = self.node("VectorMath", {0: where, 1: (offset, offset * 1.7, -offset)}, operation="ADD").outputs[0]
        return self.node("TexNoise", {"Vector": where, "Scale": scale, "Detail": detail, "Roughness": rough}).outputs[0]


def relief(g, kind, where):
    """A height, 0 to 1."""
    if kind == "fine":
        return g.noise(where, 1.6, 3)
    if kind == "foam":
        return g.node("TexVoronoi", {"Vector": where, "Scale": 0.9}).outputs[0]
    if kind == "hammer":
        cells = g.node("TexVoronoi", {"Vector": where, "Scale": 0.42, "Smoothness": 0.7}, feature="SMOOTH_F1").outputs[0]
        return g.step(cells, 0.05, 0.75)
    if kind == "leather":
        cells = g.node("TexVoronoi", {"Vector": where, "Scale": 0.7}, feature="DISTANCE_TO_EDGE").outputs[0]
        return g.math("MULTIPLY", g.step(cells, 0.0, 0.2), g.level(g.noise(where, 0.25), 0.6, 1.0))
    if kind == "cloth":
        return g.node("TexVoronoi", {"Vector": where, "Scale": 0.8}, distance="CHEBYCHEV").outputs[0]
    if kind in ("weave", "coil"):
        split = g.node("SeparateXYZ", {0: g.node("UVMap", uv_map="Grain").outputs[0]})
        along, across = split.outputs[0], split.outputs[1]
        if kind == "coil":
            return g.math("ADD", g.math("MULTIPLY", g.math("SINE", g.math("MULTIPLY", along, 6.2832 / 2.6)), 0.5), 0.5)
        # Ribs along, each half a pick off its neighbour, and a flat selvage.
        rib = g.math("ABSOLUTE", g.math("SINE", g.math("MULTIPLY", across, 3.1416 / 2.4)))
        shift = g.math("MULTIPLY", g.math("FLOOR", g.math("DIVIDE", across, 2.4)), 3.1416)
        pick = g.math("ADD", g.math("MULTIPLY", g.math("SINE", g.math("ADD", g.math("MULTIPLY", along, 6.2832 / 2.5), shift)), 0.5), 0.5)
        return g.math("MULTIPLY", g.math("POWER", rib, 0.6), g.level(pick, 0.45, 1.0))
    return None


def build(material, name, seed, labels, low, age=0.0, soiled=1.0):
    """Fills `material` with a tree whose three outputs, "diffuse", "specular" and "normal", bake.py reads in turn. `age` is from 0,
    looked after, to 1, about to fall apart; `soiled` how much of the country is on it."""
    material.use_nodes = True
    tree = material.node_tree
    tree.nodes.clear()
    g = Graph(tree)
    plate = name.startswith("label")
    if plate:
        # Still to be read.
        age *= 0.35
    s = dict(SURFACES["alloy"], wear=0.45, relief=0.0, grain="none", shine=0.35) if plate else SURFACES[name]
    # Millimetres.
    where = g.node("VectorMath", {0: g.node("TexCoord").outputs["Object"], 1: (1000,) * 3}, operation="MULTIPLY").outputs[0]
    where = g.node("VectorMath", {0: where, 1: (seed * 31.7,) * 3}, operation="ADD").outputs[0]

    big = g.noise(where, 0.03, 5)
    mid = g.noise(where, 0.14, 6, 0.62, 9.0)
    small = g.noise(where, 0.9, 5, 0.65, 23.0)
    # Edges are where a short ray into the solid comes out again; corners where one out of it is caught.
    if plate:
        # A sheet has what it is stuck on right behind it all over: its own outline is its edge.
        split = g.node("SeparateXYZ", {0: g.node("UVMap", uv_map="Grain").outputs[0]}).outputs
        edge = g.step(g.math("MAXIMUM", *(g.math("ABSOLUTE", g.math("SUBTRACT", split[i], 0.5)) for i in (0, 1))), 0.46, 0.51)
    else:
        edge = g.math("SUBTRACT", 1.0, g.node("AmbientOcclusion", {"Distance": 0.0014}, inside=True, samples=16).outputs[1])
    gap = g.math("SUBTRACT", 1.0, g.node("AmbientOcclusion", {"Distance": 0.006}, samples=16).outputs[1])
    room = g.node("AmbientOcclusion", {"Distance": 0.05}, samples=24).outputs[1]

    # Worn: the edges, broken up; and long scratches anywhere hands and kit rub.
    rubbed = g.math("ADD", g.math("MULTIPLY", edge, 1.7), g.math("MULTIPLY", g.math("SUBTRACT", mid, 0.52), 2.0))
    rubbed = g.step(g.math("ADD", rubbed, g.math("MULTIPLY", g.math("SUBTRACT", small, 0.5), 0.9)), 0.52 - 0.2 * age, 0.72 - 0.2 * age)
    streak = g.node("Mapping", {"Vector": where, "Rotation": (0.4, 0.9, 0.3 + seed), "Scale": (1.3, 0.05, 0.9)}).outputs[0]
    scratch = g.math("MULTIPLY", g.step(g.noise(streak, 1.0, 2, 0.5), 0.70 - 0.08 * age, 0.735 - 0.08 * age), g.step(mid, 0.5 - 0.2 * age, 0.62 - 0.2 * age))
    if age:
        # Others across them, deeper.
        streak = g.node("Mapping", {"Vector": where, "Rotation": (1.1, 0.2, 1.9 + seed), "Scale": (0.05, 1.1, 0.8)}).outputs[0]
        scratch = g.math("MAXIMUM", scratch, g.step(g.noise(streak, 1.0, 2, 0.5, 5.0), 0.76 - 0.12 * age, 0.78 - 0.12 * age))
    # Paint also comes away in flakes, most where the edges have begun it.
    chips = g.math("ADD", g.noise(where, 0.22, 8, 0.72, 41.0), g.math("MULTIPLY", edge, 0.25))
    rubbed = g.math("MAXIMUM", rubbed, g.math("MULTIPLY", g.step(chips, 0.635 - 0.07 * age, 0.65 - 0.07 * age), s.get("chips", 0.0)))
    worn = g.math("MULTIPLY", g.math("MAXIMUM", rubbed, g.math("MULTIPLY", scratch, 0.6 + 0.4 * age)), s["wear"] + (1 - s["wear"]) * age, clamp=True)
    # Knocks: a hollow in some cells of a coarse grid, no two as wide.
    dent = None
    if age > 0.5 and name in DENTS:
        cell = g.node("TexVoronoi", {"Vector": where, "Scale": 0.075})
        some = g.node("SeparateColor", {0: cell.outputs[1]}).outputs
        dent = g.math("MULTIPLY", g.step(g.math("DIVIDE", cell.outputs[0], g.level(some[1], 0.22, 0.5)), 1.0, 0.1), g.step(some[0], 1.0 - 0.6 * age, 1.02 - 0.6 * age))
    # Rust starts where the finish has gone and water stands.
    rust = None
    if age and name in RUST:
        light, dark, late = RUST[name]
        where_from = g.math("ADD", g.noise(where, 0.16, 8, 0.68, 63.0), g.math("ADD", g.math("MULTIPLY", worn, 0.10), g.math("MULTIPLY", gap, 0.14)))
        start = 0.74 - 0.34 * age + late
        rust = g.step(where_from, start, start + 0.09)

    # Soil packs the corners; dust lies on what faces up and in patches.
    up = g.node("SeparateXYZ", {0: g.node("NewGeometry").outputs["Normal"]}).outputs[2]
    packed = g.step(g.math("ADD", g.math("MULTIPLY", gap, 1.25), g.math("MULTIPLY", g.math("SUBTRACT", mid, 0.5), 1.1)), 0.32, 0.95)
    settled = g.math("MULTIPLY", g.level(up, -0.2, 0.5), g.step(g.math("ADD", big, g.math("MULTIPLY", small, 0.35)), 0.50, 0.90))
    # Low on the thing, as it is set down in the dirt.
    height = g.node("SeparateXYZ", {0: g.node("TexCoord").outputs["Object"]}).outputs[2]
    splash = g.math("MULTIPLY", g.step(height, low + 0.03, low), g.level(mid, 0.0, 0.9))

    if plate:
        base = g.node("TexImage", {0: g.node("UVMap", uv_map="Grain").outputs[0]}, image=labels[int(name[5:])], extension="EXTEND").outputs[0]
    else:
        base = g.node("HueSaturation", {"Color": linear(s["base"]), "Value": g.level(g.math("ADD", big, g.math("MULTIPLY", small, 0.4)), 0.72, 1.24),
                                        "Saturation": g.level(mid, 0.8, 1.2)}).outputs[0]
    height_map = relief(g, s["grain"], where)
    if height_map and s["grain"] in ("weave", "coil", "leather", "cloth", "foam"):
        base = g.node("MixRGB", {0: 0.55, 1: base, 2: g.node("CombineColor", {i: g.level(height_map, 0.45, 1.12) for i in range(3)}).outputs[0]},
                      blend_type="MULTIPLY").outputs[0]
    colour = g.mix(worn, base, linear(s["under"]))
    if rust:
        colour = g.mix(g.math("MULTIPLY", rust, 0.92), colour, g.mix(g.step(g.noise(where, 0.5, 6, 0.7, 77.0), 0.4, 0.62), linear(dark), linear(light)))
    colour = g.mix(g.math("MULTIPLY", settled, 0.55 * s["dust"] * soiled, clamp=True), colour, linear(DUST))
    dirt = g.math("MULTIPLY", g.math("MAXIMUM", packed, splash), 0.72 * s["dust"] * soiled, clamp=True)
    colour = g.mix(dirt, colour, linear(SOIL))
    # The game's own light knows nothing of what one part hides from another.
    shade = g.math("MULTIPLY", g.level(room, 0.42, 1.0), g.level(gap, 1.0, 0.62))
    colour = g.node("MixRGB", {0: 1.0, 1: colour, 2: g.node("CombineColor", {i: shade for i in range(3)}).outputs[0]}, blend_type="MULTIPLY").outputs[0]

    dull = g.math("SUBTRACT", 1.0, g.math("MULTIPLY", g.math("MAXIMUM", dirt, g.math("MULTIPLY", settled, 0.6)), 0.85), clamp=True)
    shine = g.math("MULTIPLY", g.level(worn, s["shine"], s["edge"]), g.math("MULTIPLY", dull, g.level(small, 0.7, 1.25)), clamp=True)
    shine = g.math("MULTIPLY", shine, g.level(room, 0.3, 1.0))
    if rust:
        shine = g.math("MULTIPLY", shine, g.level(rust, 1.0, 0.12))

    normal = g.node("Bevel", {"Radius": 0.0009}, samples=12).outputs[0]
    ground = g.math("MULTIPLY", worn, -0.06)
    if height_map:
        ground = g.math("ADD", ground, g.math("MULTIPLY", height_map, s["relief"]))
    ground = g.math("ADD", ground, g.math("MULTIPLY", dirt, g.math("MULTIPLY", small, 0.25)))
    if dent:
        ground = g.math("SUBTRACT", ground, g.math("MULTIPLY", dent, DENTS[name]))
    if rust:
        ground = g.math("ADD", ground, g.math("MULTIPLY", rust, g.math("MULTIPLY", small, 0.3)))
    if age:
        ground = g.math("SUBTRACT", ground, g.math("MULTIPLY", scratch, 0.08 * age))
    # Millimetres to metres.
    normal = g.node("Bump", {"Height": ground, "Distance": 0.001, "Strength": 1.0, "Normal": normal}).outputs[0]

    out = g.node("OutputMaterial")
    out.name = "out"
    for channel, value in (("diffuse", colour), ("specular", shine)):
        g.node("Emission", {0: value}).name = channel
    g.node("BsdfDiffuse", {"Normal": normal}).name = "normal"


def bake_images(folder):
    return [bpy.data.images.load(os.path.join(folder, "label%d.png" % i)) for i in range(8)]
