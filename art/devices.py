"""The thirteen objects. Dimensions in docs/devices.md where they are known, by eye where not."""
import math

from mathutils import Matrix, Vector

from kit import BACK, BAND, DOWN, HIGH, LOW, OPTIC, RAIL, SWITCH, TAU, TUBE, UP, WOOD, Kit, oval, place, smooth

# Cells of the lens texture.
GREEN, AMBER, GERMANIUM, INFRARED = range(4)


def eyecup(k, x, z=0.0, y=20.0, radius=20.0, flare=0.0, material="rubber", glass=14.0):
    """A soft cup behind the eyepiece at `y`; `flare` draws its outer side back round the temple."""
    side = math.copysign(1, x) if x else 1
    count = 24
    rows = []
    # Out along the back, over the lip and in again to the glass.
    for back, wide, reach in ((0, 0.0, 0), (4, 0.2, 0.05), (5, -1.0, 0.05), (9, 0.4, 0.4), (13, 2.5, 1),
                              (13.6, 1.2, 1), (8, -2.6, 0.35), (1.5, -4.2, 0)):
        row = []
        for i in range(count):
            a = TAU * i / count
            pull = (1 + side * math.cos(a)) / 2 * flare * reach
            r = radius + wide + pull * 0.45
            row.append((x + r * math.cos(a), y - back - pull * 1.25, z + r * math.sin(a)))
        rows.append(row)
    k.loft(rows, material)
    k.lens(glass, y - 2.4, AMBER, place((x, 0, z)), facing=-1, bulge=0.1)


def eyepiece(k, x, z=0.0, front=40.0, radius=20.0, flare=0.0):
    """The barrel from the housing back to the cup, with its focus ring."""
    at = place((x, 0, z))
    k.lathe([(front, radius - 1), (front - 7, radius - 1), (front - 7.6, radius - 2), (front - 9, radius - 2)], "anodised", at)
    k.lathe([(front - 9, radius + 0.6), (front - 9.8, radius + 1.4), (front - 16.2, radius + 1.4), (front - 17, radius + 0.6)],
            "polymer", at, ribs=16, depth=1.1)
    k.lathe([(front - 17, radius - 0.5), (front - 21, radius - 0.5)], "anodised", at)
    eyecup(k, x, z, front - 19, radius, flare)


def objective(k, x, z, y, radius, coating, ring_length=18.0, ribs=20, glass=None, ring_material="polymer", barrel="anodised"):
    """Neck, ribbed focus ring, bezel and recessed glass, forward from `y`. Returns the front."""
    at = place((x, 0, z))
    glass = glass or radius * 0.8
    k.lathe([(y - 2, radius - 1), (y + 3, radius - 1), (y + 4, radius - 2.5), (y + 6, radius - 2.5)], barrel, at, 28)
    a, b = y + 6, y + 6 + ring_length
    k.lathe([(a, radius), (a + 1.2, radius + 1.2), (b - 1.2, radius + 1.2), (b, radius)], ring_material, at, ribs=ribs, depth=1.5)
    k.lathe([(b, radius - 1), (b + 1, radius - 0.4), (b + 7, radius - 0.4), (b + 8, radius - 1.4), (b + 8, glass + 1.2),
             (b + 6.8, glass + 0.4), (b + 1, glass)], barrel, at, 28)
    # The retaining ring's step, then the glass.
    k.lathe([(b + 2.6, glass), (b + 2.6, glass - 1.4), (b + 1.5, glass - 1.8)], barrel, at, 28)
    k.lens(glass - 1.7, b + 1.7, coating, at)
    return b + 8


def knob(k, at, axis, radius, height, ribs=10, material="polymer", pointer=True, base=True):
    frame = place(at, axis)
    if base:
        k.lathe([(-1.5, radius + 1.6), (0.9, radius + 1.6), (1.5, radius + 1)], "anodised", frame, 20)
    k.lathe([(1.5, radius - 0.6), (2.3, radius), (height - 1.4, radius), (height, radius - 1.4)], material, frame, ribs=ribs, depth=1.3)
    if pointer:
        k.box((1.4, 0.8, radius * 0.8), (0, height, radius * 0.45), "paint_white", 0, 1, frame)


def battery(k, at, axis, radius, length, material="anodised"):
    """A battery tube with a gripped, coin-slotted cap at its end."""
    frame = place(at, axis)
    k.lathe([(-4, radius * 0.6), (-2.4, radius * 0.85), (0, radius), (length, radius), (length + 0.8, radius - 0.8)], material, frame, 24)
    k.lathe([(length + 0.8, radius + 0.4), (length + 1.8, radius + 1.4), (length + 8.6, radius + 1.4), (length + 10, radius)],
            "polymer", frame, ribs=14, depth=1.3)
    k.lathe([(length + 9, radius - 3), (length + 10.6, radius - 3), (length + 11, radius - 3.6)], "anodised", frame, 20)
    k.box((radius * 1.2, 0.8, 2.2), (0, length + 10.9, 0), "void", 0, 1, frame)


def rail(k, at, length, frame=None, slots=5, width=21.2, material="anodised"):
    """A Picatinny rail along y, its top at `at`."""
    x, y, z = at
    frame = (frame or Matrix()) @ Matrix.Translation((x, y, z))
    h = width / 2
    k.slab([(-h + 3, -8), (h - 3, -8), (h - 3, -5.6), (h, -2.8), (h - 2.2, 0), (-h + 2.2, 0), (-h, -2.8), (-h + 3, -5.6)],
           -length / 2, length / 2, material, frame, 0.5, 1)
    pitch = length / slots
    for i in range(slots):
        k.box((width - 2.4, pitch * 0.48, 2.8), (0, (i - (slots - 1) / 2) * pitch, 1.2), material, 0.5, 1, frame)


def brow(k, width=104.0, height=34.0, z=66.0, y=8.0, shell="polymer", pad="foam"):
    """The curved plate on the forehead and the cushion behind it."""
    k.part, bend = BAND, 0.0062
    if k.worn:
        z, bend = k.worn.brow, k.worn.bend
    def row(depth, w, h, n=9):
        points = []
        for turn, top in ((1, 1), (-1, -1)):
            for i in range(n):
                x = turn * (-1 + 2 * i / (n - 1)) * w / 2
                edge = 1 - 0.28 * abs(2 * x / w) ** 3
                points.append((x, y + depth - bend * x * x, z + top * h / 2 * edge))
        return points
    k.loft([row(0, width, height), row(1.2, width + 2, height + 2), row(4.4, width + 2, height + 2), row(5.6, width, height)], shell)
    k.loft([row(-9, width - 12, height - 8), row(-7, width - 2, height), row(-1, width - 1, height + 1), row(0.4, width - 4, height - 3)], pad)
    for x in (-1, 1):
        k.screw((x * width * 0.3, y + 5.2 - bend * (width * 0.3) ** 2, z + 8), (x * 0.35, 1, 0), 2.6)
    k.part = OPTIC


def harness(k, low, material="web", z=66.0, y=8.0, width=104.0, strap=20.0, buckles="polymer", top=True, reach=182.0):
    """The head straps, lying slack behind the device, or on a head; `low` is the ground's height. Returns what takes
    things made for the slack straps' far end to where that end is."""
    k.part, h, steps, z = BAND, width / 2, 4, k.worn.brow if k.worn else z
    back = low + strap / 2 + 0.6
    side = [(h - 6, y - 14, z), (h + 16, y - 34, z - 8), (h + 30, y - 78, (z + back) / 2 + 6), (h + 14, y - 136, back + 9),
            (0, y - reach, back), (-h - 14, y - 136, back + 9), (-h - 30, y - 78, (z + back) / 2 + 6), (-h - 16, y - 34, z - 8),
            (-h + 6, y - 14, z)]
    ups = [(0.6, 0.8, 0), (0.95, 0.3, 0.05), (1, 0, 0.1), (0.8, -0.6, 0.12), (0, -1, 0.1), (-0.8, -0.6, 0.12), (-1, 0, 0.1),
           (-0.95, 0.3, 0.05), (-0.6, 0.8, 0)]
    nape = Matrix()
    if k.worn:
        side, ups = k.worn.round(33, h - 6, strap, 5.5)
        steps, nape = 1, Matrix.Translation((0, side[16][1] - y + reach, side[16][2] - back))
    k.strap(side, strap, material, ups=ups, steps=steps)
    line, out = smooth([Vector(p) for p in side], steps), smooth([Vector(u) for u in ups], steps)
    for x, first, step in ((1, 6, 1), (-1, len(line) - 7, -1)):
        # The loop that takes the strap at the plate, then the slider and the loose end lying on the strap.
        k.box((3.4, 15, strap + 9), (x * (h - 1), y - 13 if not k.worn else line[0].y + 1, z), buckles, 1.0)
        at = line[first] + out[first].normalized() * 0.8
        k.buckle(at, strap, line[first + step] - line[first - step], out[first], buckles)
        loose = [first + step * i for i in range(1, 6)]
        k.strap([line[i] + out[i].normalized() * (2.2 + 0.5 * n) for n, i in enumerate(loose)], strap - 1, material, 1.8,
                [out[i] for i in loose], 1)
    if top and k.worn:
        over, up = k.worn.over(21, (0, y - 4, z + 15), (0, line[16].y, line[16].z + 6), strap)
        k.strap(over, strap, material, ups=up, steps=1)
        k.buckle(Vector(over[9]) + Vector(up[9]).normalized() * 0.8, strap, Vector(over[10]) - Vector(over[8]), up[9], buckles)
    elif top:
        k.strap([(0, y - 5, z + 18), (4, y - 34, z + 31), (9, y - 84, z + 24), (7, y - 136, (z + back) / 2 + 14), (1, y - reach + 3, back + 8)],
                strap, material, ups=[(0, 0.7, 0.7), (0.02, 0.25, 1), (0.05, -0.3, 1), (0.03, -0.6, 0.8), (0, -1, 0.4)], steps=5)
        k.buckle((8, y - 70, z + 30), strap, (0.1, -1, -0.1), (0, -0.12, 1), buckles)
    # The nape pad.
    k.at = nape
    pad = []
    for depth, w, tall in ((-6, 54, 26), (-4.6, 60, 32), (4.6, 60, 32), (6, 54, 26)):
        pad.append([(x, y - reach + 1.5 + depth + 0.004 * x * x, back + 5.6 + zz) for x, zz in oval(w, tall, 3.4, 16)])
    k.loft(pad, "foam")
    k.at, k.part = Matrix(), OPTIC
    return nape


def jarm(k, shoe_y, shoe_z, z=66.0, y=13.0, metal="anodised"):
    """The flip mount: the socket over the device's shoe, its latch and slide, and the hinge on the brow plate."""
    aside = 0
    if k.worn:
        z, aside = k.worn.brow, k.worn.aside
        k.worn.hinge = (0, y + 13, z + 3)
    k.at = Matrix.Translation((aside, 0, 0))
    k.slab([(-19, -6), (19, -6), (19, 3), (14, 8), (-14, 8), (-19, 3)], shoe_y - 17, shoe_y + 17, metal, place((0, 0, shoe_z + 7)), 1.4)
    k.box((26, 5, 6), (0, shoe_y + 18.5, shoe_z + 6), "polymer", 1.4)
    for x in (-1, 1):
        k.box((4, 22, 7), (x * 20.6, shoe_y, shoe_z + 6), "polymer", 1.3)
        k.screw((x * 11, shoe_y + 10, shoe_z + 14.6), (0, 0, 1), 2.2, kind="hex")
    # The slide for eye relief, up to the hinge.
    k.slab([(-10, -4), (10, -4), (10, 4), (-10, 4)], y + 16, shoe_y + 9, metal, place((0, 0, shoe_z + 17)), 1.2)
    knob(k, (10, shoe_y - 10, shoe_z + 17), (1, 0, 0), 5.4, 8, 8, pointer=False)
    k.at = Matrix()
    # Hinge: a barrel across between two lugs on the plate.
    hinge = (0, y + 13, z + 3)
    k.lathe([(-16, 6.2), (16, 6.2)], metal, place(hinge, (1, 0, 0)), 20, bevel=0.6)
    k.sweep([(0, y + 13, z + 3), (aside / 2, y + 20, (z + shoe_z + 22) / 2), (aside, y + 20, shoe_z + 17)], [(-9, -4), (9, -4), (9, 4), (-9, 4)], metal,
            [(0, 1, 0.2), (0, 1, 0), (0, 1, 0)])
    k.part = BAND
    for x in (-1, 1):
        k.slab([(-10, -9), (2, -11), (8, -5), (8, 5), (2, 11), (-10, 9)], -2.6, 2.6, metal,
               place((x * 20, y + 6, z + 3), (1, 0, 0)) @ Matrix.Rotation(math.radians(-90), 4, "Y"), 0.9)
        k.lathe([(0, 4.6), (2.2, 4.6), (3, 3.8)], "steel", place((x * 22.4, y + 13, z + 3), (x, 0, 0)), 14)
    k.box((48, 5, 27), (0, y + 1.6, z + 2), metal, 1.6)
    for x in (-1, 1):
        for up in (-1, 1):
            k.screw((x * 19.5, y + 4.2, z + 2 + up * 9.6), (0, 1, 0), 1.9, kind="hex")
    k.part = OPTIC


def beside(k):
    """One eye's device hangs before the right eye when it is worn; lying down it is in the middle."""
    k.at = Matrix.Translation((k.worn.aside, 0, 0)) if k.worn else Matrix()


def pvs7(k):
    """One objective splayed to two eyepieces, the Cyclops face, on the standard head mount."""
    k.loft([(34, oval(116, 56, 4, 40)), (36, oval(122, 61, 4, 40)), (62, oval(125, 64, 4, 40)), (72, oval(116, 63, 3.4, 40)),
            (84, oval(90, 60, 2.9, 40)), (95, oval(66, 57, 2.3, 40)), (102, oval(58, 56, 2, 40))], "polymer")
    k.loft([(27, oval(112, 52, 4, 40)), (29, oval(117, 57, 4, 40)), (33, oval(117, 57, 4, 40)), (34.5, oval(114, 54, 4, 40))], "anodised")
    k.lathe([(100, 29.6), (103, 29.6), (104.4, 28.4)], "anodised", place(), 32)
    objective(k, 0, 0, 104, 27.5, GREEN, 21, 24, 21)
    for x in (-1, 1):
        eyepiece(k, x * 32, 0, 30, 20, 11)
        for z in (-1, 1):
            k.screw((x * 53, 34.4, z * 21), (0, -1, 0), 1.9)
        # The slider that sets the eyepieces apart.
        k.box((9, 11, 5), (x * 40, 47, 32), "polymer", 1.2)
        for i in range(3):
            k.box((1, 9, 1.4), (x * 40 - 2.4 + i * 2.4, 47, 34.6), "polymer", 0, 1)
    # Switch on the left shoulder, battery on the right.
    k.lathe([(-10, 14.5), (3, 14.5), (4, 13.5)], "polymer", place((-43, 77, 2), (-0.32, 1, 0)), 24)
    k.part = SWITCH
    knob(k, (-44.6, 82, 2), (-0.32, 1, 0), 10.5, 11, 10)
    k.part = OPTIC
    battery(k, (43, 60, 2), (0.16, 1, 0), 14, 25, "polymer")
    k.cable([(56, 92, 8), (66, 84, 14), (64, 68, 15), (56, 60, 14)], 1.3)
    # Lamp, light sensor and tie-down.
    k.lathe([(0, 6.4), (7, 6.4), (8, 5.4), (8, 4.2), (6.2, 4)], "anodised", place((23, 88, -17), (0.12, 1, -0.05)), 16)
    k.lens(3.9, 6.4, INFRARED, place((23, 88, -17), (0.12, 1, -0.05)), count=12)
    k.lathe([(0, 4.6), (3.4, 4.6), (4.2, 3.8), (4.2, 3), (3, 2.8)], "anodised", place((-25, 90, -14), (-0.2, 1, -0.05)), 14)
    k.lens(2.7, 3.1, AMBER, place((-25, 90, -14), (-0.2, 1, -0.05)), count=10)
    k.slab([(-13, -4), (13, -4), (16, 4), (-16, 4)], 48, 78, "anodised", place((0, 0, 35)), 1.1)
    k.plate((0, 64, -32.2), (0, 0, -1), (0, 1, 0), (44, 22), 0)
    k.plate((-62.8, 52, 0), (-1, 0, 0), (0, 0, 1), (22, 11), 1)
    k.cable([(61, 50, -14), (72, 40, -22), (74, 14, -28), (66, -12, -29), (56, 6, -29), (61, 34, -24), (61.5, 44, -16)], 1.4)
    jarm(k, 62, 39)
    brow(k)
    harness(k, -31)


def pvs15(k):
    """Two slim barrels hung from a bridge with the battery in its nose."""
    for x in (-33, 33):
        at = place((x, 0, 0))
        side = math.copysign(1, x)
        # Stepped down from the eye to the lens, whose sleeve slides in and out to focus.
        k.lathe([(40, 23), (41, 24), (82, 24), (84, 22), (84, 20.8), (93, 20.8), (94, 19.8)], "anodised", at, 28)
        k.lathe([(93, 18.4), (103, 18.4), (104, 17.6)], "steel", at)
        k.lathe([(103, 18.6), (104, 19.4), (112, 19.4), (113, 18.4), (120, 17.8), (121, 17), (121, 15.4), (115, 14.4)], "anodised", at, 28)
        k.lens(14.3, 115.2, GREEN, at)
        k.lathe([(40, 26), (39, 27.4), (29, 27.4), (28, 26)], "polymer", at, ribs=22, depth=1.2)
        k.lathe([(28, 22), (22, 21)], "anodised", at)
        eyecup(k, x, 0, 24, 21, 3)
        # The collar that clasps the barrel, and its pinch screw.
        k.lathe([(53, 25), (54, 26), (69, 26), (70, 25)], "polymer", at)
        k.box((9, 15, 9), (x + side * 24, 61.5, -9), "polymer", 1.6)
        k.screw((x + side * 28.7, 61.5, -9), (side, 0, 0), 2.5, kind="hex")
        k.cable([(x + side * 20, 46, -14), (x + side * 27, 50, -24), (x + side * 24, 70, -29), (x + side * 18, 88, -12)], 1.0, sides=6)
        k.screw((x, 47, 23.8), (0, 0, 1), 1.8)
        # The arm to the bridge.
        k.slab([(-13, -7), (13, -11), (13, 7), (-13, 9)] if side > 0 else [(-13, -11), (13, -7), (13, 9), (-13, 7)], 53, 70, "polymer",
               place((side * 20, 0, 17)), 1.8)
    k.loft([(38, oval(28, 24, 3.4, 28, 0, 19)), (40, oval(33, 29, 3.4, 28, 0, 19)), (74, oval(33, 30, 3.4, 28, 0, 18)),
            (78, oval(30, 28, 2.6, 28, 0, 18))], "polymer")
    battery(k, (0, 40, 18), (0, -1, 0), 11.5, 5)
    k.part = SWITCH
    knob(k, (0, 77, 17), (0, 1, 0), 10, 11, 10)
    k.part = OPTIC
    for x in (-1, 1):
        k.lathe([(0, 5.4), (4.6, 5.4), (5.4, 4.6)], "steel", place((x * 15.5, 46, 24), (x, 0, 0)), ribs=9, depth=0.8)
        k.screw((x * 11, 72, 31), (0, 0, 1), 1.8, kind="hex")
    k.lens(2.6, 0.3, INFRARED, place((11.5, 77, 27.5), (0, 1, 0)), count=10)
    k.slab([(-13, -4), (13, -4), (16, 4), (-16, 4)], 46, 74, "anodised", place((0, 0, 35)), 1.1)
    k.plate((-32.9, 61, -26.2), (0, 0, -1), (0, 1, 0), (14, 13), 1)
    k.plate((33, 76, -24.2), (0, 0, -1), (0, 1, 0), (15, 9), 2)
    jarm(k, 60, 39)
    brow(k)
    harness(k, -28)


def pvs5(k):
    """The full face mask of the Vietnam years: a deep box round both eyes, foam to the skin, two short barrels."""
    def face(w, h, notch):
        points = []
        for x, z in oval(w, h, 3.6, 56):
            if z < 0:
                z += notch * math.exp(-(x / 19) ** 2)
            points.append((x, z))
        return points
    k.loft([(43, face(122, 66, 6)), (30, face(134, 74, 26)), (9, face(146, 86, 33)), (8, face(166, 104, 34)), (10, face(170, 108, 34)), (30, face(166, 104, 30)), (40, face(150, 88, 18)), (47, face(142, 80, 8)),
            (49, face(138, 76, 7))], "olive")
    # Foam: a fat ring on the mask's rear edge.
    outer, inner = face(170, 108, 34), face(134, 74, 30)
    rows = []
    for depth, blend in ((9.5, 0.0), (0, 0.02), (-7, 0.14), (-10.5, 0.4), (-10, 0.7), (-5, 0.94), (9.5, 1.0)):
        rows.append([(a[0] + (b[0] - a[0]) * blend, depth - (0.005 if k.worn else 0.0011) * a[0] ** 2 * (1 if depth < 5 else 0), a[1] + (b[1] - a[1]) * blend)
                     for a, b in zip(outer, inner)])
    k.loft(rows, "foam", closed=True)
    k.slab(oval(132, 62, 4.6, 40), 48, 52.5, "anodised", None, 1.2)
    for x in (-33, 33):
        k.lathe([(51, 27), (54, 27), (55.5, 25.5), (57, 24), (78, 24), (80, 22.5), (83, 22.5)], "anodised", place((x, 0, 0)), 32)
        objective(k, x, 0, 82, 25.5, GREEN, 17, 22, 19.5)
        eyepiece(k, x, 0, 34, 19, 0)
        k.lathe([(80, 23), (81, 25.8), (86, 25.8), (87, 23)], "steel", place((x, 0, 0)), 32)
    for x in (-60, 60):
        for z in (-22, 22):
            k.screw((x, 52.2, z), (0, 1, 0), 2.6)
    # Between the barrels: the lamp above, the switch below.
    k.lathe([(48, 9), (61, 9), (62, 8), (62, 6), (59, 5.6)], "anodised", place((0, 0, 19)), 18)
    k.lens(5.5, 59.2, INFRARED, place((0, 0, 19)), count=14)
    k.part = SWITCH
    knob(k, (0, 52.5, -17), (0, 1, 0), 8.5, 13, 8)
    k.part = OPTIC
    # Battery at the right temple, pressure valve at the left.
    battery(k, (72, 24, 8), (1, 0.12, 0), 11.5, 13, "olive")
    k.lathe([(0, 9), (5, 9), (6.4, 7.6)], "polymer", place((-79, 24, 8), (-1, 0.1, 0)), 20)
    for x in (-1, 1):
        # Strap lugs at the four corners.
        for z in (-26, 32):
            k.box((5, 15, 26), (x * 84, 17, z), "steel", 1.2)
            k.screw((x * 86.6, 17, z), (x, 0, 0), 2.6)
    # Straps: upper and lower pairs drawn to a pad at the back.
    # Worn, the mask and these are pushed up together about the pad, and the strap over the head stays.
    low = -54
    for z, bend, drop in ((32, 10, -20), (-26, -2, -44)):
        for x in (-1, 1):
            if k.worn:
                path, ups = k.worn.side(21, x, (87, 24, z), 22, (40, 4) if z > 0 else (18, -16))
                k.strap(path, 22, "web", ups=ups, steps=1)
                k.buckle(Vector(path[7]) + Vector(ups[7]) * 0.8, 22, Vector(path[8]) - Vector(path[6]), ups[7], "steel")
                continue
            k.strap([(x * 87, 24, z), (x * 88.5, 4, z), (x * 96, -44, z * 0.6 + bend * 0.5 - 6), (x * 76, -108, drop + 14), (x * 26, -150, drop + 6)],
                    22, "web", ups=[(1 * x, 0, 0), (1 * x, 0.05, 0), (1 * x, 0, 0.1), (0.75 * x, -0.65, 0.1), (0.3 * x, -0.95, 0.1)], steps=5)
            k.buckle((x * 93.2, -22, z * 0.82 + bend * 0.3 - 1.5), 22, (x * 0.13, -1, -0.12), (x, 0.1, 0.03), "steel")
    k.part = BAND
    if k.worn:
        k.worn.hinge = (0, *k.worn.back(-6, 54, 3))
        k.at = Matrix.Translation((0, k.worn.hinge[1] + 153, k.worn.hinge[2] + 26))
    k.loft([[(x, -153 + d + 0.005 * x * x, -26 + zz) for x, zz in oval(w, h, 3.2, 24)] for d, w, h in
            ((-4, 66, 46), (-2.6, 74, 54), (2.6, 74, 54), (4, 66, 46))], "leather")
    k.at = Matrix()
    if k.worn:
        over, up = k.worn.over(21, (0, 30, 50), (0, k.worn.hinge[1] - 2, k.worn.hinge[2] + 14), 22)
        k.strap(over, 22, "web", ups=up, steps=1)
    else:
        k.strap([(0, 34, 50), (0, 14, 56), (3, -34, 74), (6, -92, 52), (0, -146, 2)], 22, "web",
                ups=[(0, 0.2, 1), (0, 0.1, 1), (0, 0, 1), (0, -0.6, 0.8), (0, -1, 0.3)], steps=5)
    k.part = OPTIC
    k.box((30, 14, 5), (0, 26, 53), "steel", 1.2)
    k.part = BAND
    if k.worn:
        k.buckle(Vector(over[9]) + Vector(up[9]).normalized() * 0.8, 22, Vector(over[10]) - Vector(over[8]), up[9], "steel")
    else:
        k.buckle((3, -30, 74.5), 22, (0.05, -1, -0.05), (0, -0.05, 1), "steel")
    k.part = OPTIC
    k.plate((46, 34.6, 49.6), (0, 0.6, 1), (0, 1, -0.6), (36, 13), 0)


def pnv57e(k):
    """The Soviet driver's binocular: a cast hammertone body, lens caps like jam jars, a lamp above and a power box on a cable."""
    def twin(w, h, waist, n=48):
        points = []
        for x, z in oval(w, h, 2.7, n):
            points.append((x, z * (1 - waist * math.exp(-(x / 15) ** 2))))
        return points
    k.loft([(31, twin(120, 60, 0.12)), (33, twin(126, 66, 0.14)), (52, twin(128, 68, 0.16)), (86, twin(126, 64, 0.2)), (90, twin(122, 60, 0.2))], "hammer")
    k.loft([(24, twin(116, 56, 0.1)), (25.5, twin(121, 61, 0.1)), (30, twin(121, 61, 0.1)), (31.5, twin(118, 58, 0.1))], "hammer")
    for x in (-33, 33):
        at = place((x, 0, 0))
        k.lathe([(88, 29), (91, 29), (92, 28), (97, 28), (98, 27)], "hammer", at, 32)
        k.lathe([(98, 28), (99, 29.2), (112, 29.2), (113, 28.4)], "bakelite", at, ribs=16, depth=1.6)
        k.lathe([(113, 27), (119, 27), (120, 26), (120, 23), (114.6, 22)], "alloy", at, 32)
        k.lens(21.9, 114.8, AMBER, at, bulge=0.24)
        k.lathe([(25, 21), (18, 21), (17, 20)], "alloy", at, 28)
        k.lathe([(17, 21.4), (16, 22.4), (10, 22.4), (9, 21.4)], "bakelite", at, ribs=14, depth=1.3)
        eyecup(k, x, 0, 11, 20.5, 2)
        side = math.copysign(1, x)
        for z in (-19, 19):
            k.screw((x + side * 24, 24.2, z), (0, -1, 0), 2.4)
        # The clamp by which it hangs from the head frame.
        k.box((7, 26, 14), (side * 65, 48, 4), "steel", 1.6)
        k.part = SWITCH if side > 0 else OPTIC
        knob(k, (side * 68.6, 48, 4), (side, 0, 0), 7.5, 9, 10, "bakelite", pointer=False)
        k.part = OPTIC
    # The eyepieces' spreading wheel, in the waist.
    k.box((22, 24, 9), (0, 58, 30), "hammer", 2)
    k.lathe([(-7, 11), (-6, 12), (6, 12), (7, 11)], "alloy", place((0, 58, 38), (1, 0, 0)), ribs=20, depth=1)
    # Lamp with its black glass, on a post from the head frame.
    # Worn it is at the left temple, out of the binocular's way as that turns up.
    k.at, k.part = Matrix.Translation(k.worn.temple) if k.worn else Matrix(), BAND
    lamp = place((0, 24, 98))
    k.lathe([(-14, 9), (-12, 15), (-4, 23), (4, 27), (22, 28.5)], "hammer", lamp, 32)
    k.lathe([(22, 29.5), (23, 30.6), (31, 30.6), (32, 29.6), (32, 25.4), (28, 25)], "alloy", lamp, 32)
    k.lens(24.9, 28.2, INFRARED, lamp, bulge=0.2)
    for i in range(3):
        a = math.radians(90 + 120 * i)
        k.screw((29.9 * math.cos(a), 51, 98 + 29.9 * math.sin(a)), (math.cos(a), 0, math.sin(a)), 2)
    k.box((12, 8, 20), (0, 28, 65), "steel", 1.4)
    k.lathe([(-9, 5), (9, 5)], "steel", place((0, 28, 72), (1, 0, 0)), 14, bevel=0.6)
    k.at, k.part = Matrix(), OPTIC
    # Steel frame: up from the clamps and across the brow.
    for x in (-1, 1):
        k.sweep([(x * 65, 46, 8), (x * 65, 34, 34), (x * 56, 18, 58), (x * 30, 16, 66), (0, 17, 67)], [(-6, -1.5), (6, -1.5), (6, 1.5), (-6, 1.5)],
                "steel", [(x, 0.2, 0), (x, 0.6, 0.1), (x * 0.5, 1, 0.2), (0, 1, 0), (0, 1, 0)], 5)
    if k.worn:
        k.worn.hinge = (0, 20, 66)
    brow(k, 118, 38, 66, 9, "leather", "leather")
    nape = harness(k, -36, "leather", 66, 9, 118, 24, "steel")
    # The power unit at the back of the head, and the high tension lead in its metal conduit.
    k.at, k.part = nape, BAND
    y, z = -198, -10
    k.box((112, 40, 58), (0, y, z), "hammer", 5, 3)
    k.box((115, 3, 61), (0, y + 4, z), "hammer", 1)
    k.lathe([(-2, 17), (5, 17), (6, 16)], "hammer", place((-30, y - 20, z + 4), (0, -1, 0)), 24)
    k.lathe([(5, 14), (6, 15.4), (13, 15.4), (14, 14.4)], "bakelite", place((-30, y - 20, z + 4), (0, -1, 0)), ribs=14, depth=1.3)
    k.lathe([(0, 7), (3, 7), (3, 4), (5, 4)], "steel", place((34, y - 4, z + 29), (0, 0, 1)), 16)
    k.lathe([(4, 2), (15, 2.8), (17, 2)], "steel", place((34, y - 4, z + 29), (0.3, 0, 1)), 10)
    for x in (-1, 1):
        for up in (-1, 1):
            k.screw((x * 50, y - 20, z + up * 23), (0, -1, 0), 2.6)
    k.plate((22, y - 20.1, z), (0, -1, 0), (0, 0, 1), (38, 25), 3)
    k.lathe([(-2, 8), (10, 8), (11, 6), (16, 5)], "bakelite", place((55, y + 4, z), (1, 0.3, 0)), 16)
    lead = [(69, y + 9, z), (92, y + 34, z + 2), (110, -120, 4), (112, -66, 26), (104, -14, 38), (92, 30, 22), (80, 46, 6), (64, 60, -8)]
    k.at = Matrix()
    # Worn it goes to the frame's hinge, about which the binocular turns.
    k.cable(*((k.worn.lead(36, nape @ Vector(lead[0]), (60, 0, 62), 4, 24), 4, "conduit", 1) if k.worn else (lead, 4, "conduit", 5)), 8)
    k.part = OPTIC
    k.lathe([(-2, 7), (7, 7), (8, 5.4), (13, 5)], "bakelite", place((60, 62, -10), (1, -0.6, 0.2)), 16)


def thermal160(k):
    """A flat pocket camera never meant for a head: strapped under an angle bracket with tape and a cable tie."""
    beside(k)
    def pod(w, h, z=0.0):
        return oval(w, h, 2.9, 40, 0, z)
    k.loft([(30, pod(62, 36)), (32, pod(68, 41)), (50, pod(92, 46)), (74, pod(106, 49)), (98, pod(102, 48)), (116, pod(80, 45)), (124, pod(58, 41)),
            (126, pod(52, 37))], "charcoal")
    # Grips moulded round the widest part, and the parting line.
    for x in (-1, 1):
        for i in range(6):
            k.box((5, 3.4, 26 - abs(i - 2.5) * 2), (x * (50.6 - 0.05 * (i * 7 - 14) ** 2), 62 + i * 7, 0), "rubber", 1.4)
    k.loft([(75, pod(107.4, 50)), (75.6, pod(108, 50.6)), (77.4, pod(108, 50.6)), (78, pod(107.4, 50))], "charcoal")
    # The screwed-on wide lens.
    k.lathe([(124, 19.5), (129, 19.5), (130, 18.4)], "anodised", place(), 28)
    k.lathe([(130, 20.4), (131, 21.4), (140, 21.4), (141, 20.4)], "anodised", place(), ribs=22, depth=1)
    k.lathe([(140, 20), (147, 20), (148, 19), (148, 17.6), (142.4, 16)], "anodised", place(), 28)
    k.lens(15.9, 142.6, GERMANIUM, place(), bulge=0.28)
    eyepiece(k, 0, 0, 34, 18.5, 7)
    # Buttons at the back of the top.
    k.slab(oval(44, 15, 3, 24), 0, 1.6, "rubber", place((0, 101, 21.6), (0, -0.16, 1)), 0.7)
    for x in (-14, 0, 14):
        k.part = {-14: BACK, 0: SWITCH, 14: OPTIC}[x]
        k.lathe([(0, 4), (3, 4), (3.8, 3.2)], "rubber", place((x, 101, 22), (0, -0.16, 1)), 14)
    # The dial that switches it on and turns its display up, on the side toward the wearer at the end of the body.
    dial = place((41.3, 43, 0), (0.83, -0.55, 0))
    k.lathe([(-9, 13.4), (-0.6, 13.4), (0.4, 12.4)], "charcoal", dial, 28)
    k.part = UP
    knob(k, (41.3, 43, 0), (0.83, -0.55, 0), 10, 10, 12)
    k.part = OPTIC
    # Bracket: under the tripod thread, up the left side, over to the mount.
    k.sweep([(14, 72, -27), (-50, 72, -27), (-59, 72, -18), (-59, 72, 27), (-50, 72, 36), (17, 72, 36)],
            [(-12, -1.5), (12, -1.5), (12, 1.5), (-12, 1.5)], "alloy", [(0, 0, -1), (-0.3, 0, -1), (-1, 0, -0.3), (-1, 0, 0.3), (-0.3, 0, 1), (0, 0, 1)])
    k.lathe([(0, 10), (5, 10), (6, 9)], "alloy", place((0, 72, -27), (0, 0, -1)), ribs=16, depth=0.8)
    for z in (-6, 14):
        k.screw((-60.4, 72, z), (-1, 0, 0), 2.6, kind="hex")
    k.box((34, 40, 9), (0, 66, 29.5), "polymer", 1.6)
    # Tape round it all, twice and crooked, and the cable tie.
    for y, lean, w, h in ((56.5, 0.07, 101, 50.5), (91, -0.05, 107.6, 51.4)):
        band = []
        for depth, grow in ((-11, 0), (-10.6, 0.8), (10.6, 0.8), (11, 0)):
            band.append([(x, y + depth + lean * z + 0.02 * x, z) for x, z in pod(w + grow, h + grow)])
        k.loft(band, "tape")
    for turn, grow in ((0, 0),):
        band = []
        for depth in (-2.2, 2.2):
            band.append([(x, 74 + 34 + depth, z) for x, z in pod(95, 49)])
        k.loft(band, "polymer")
    k.box((6, 7, 5), (30, 108, 22), "polymer", 0.8)
    k.box((2, 3.4, 13), (32, 108, 28), "polymer", 0.4)
    k.lens(1.4, 0.3, INFRARED, place((22, 101, 21.6), (0, -0.16, 1)), count=8)
    k.cable([(48, 96, -8), (62, 86, -20), (70, 60, -27), (60, 28, -27), (48, 32, -27), (52, 60, -25), (49, 90, -14)], 1.7)
    k.slab([(-13, -4), (13, -4), (16, 4), (-16, 4)], 50, 78, "anodised", place((0, 0, 41)), 1.1)
    jarm(k, 63, 45, 74)
    brow(k, z=74)
    harness(k, -33, z=74)


def thermal320(k):
    """The good imager: a machined, finned body in desert paint with a big germanium lens."""
    beside(k)
    eight = [(-26, -34), (26, -34), (38, -22), (38, 20), (25, 33), (-25, 33), (-38, 20), (-38, -22)]
    inner = [(x * 0.93, z * 0.93) for x, z in eight]
    k.loft([(32, inner), (36, eight), (108, eight), (112, inner)], "desert", bevel=1.8)
    k.slab([(x * 0.86, z * 0.86) for x, z in eight], 27, 33, "anodised", None, 1.4)
    k.slab([(x * 0.95, z * 0.95) for x, z in eight], 110, 116, "anodised", None, 1.6)
    # Cooling fins round the core.
    for i in range(1, 7):
        y = 58 + i * 6
        k.slab([(x * 1.07, z * 1.05) for x, z in eight], y, y + 2.6, "desert", None, 0.7, 1)
    objective(k, 0, 0, 115, 33, GERMANIUM, 19, 26, 26.5)
    k.lathe([(29, 21), (24, 21), (23, 24), (20, 25), (18.6, 22), (16, 22), (14.6, 25.6), (11.6, 26.4), (10.2, 23), (7.6, 23), (6, 27), (0, 29.4),
             (-0.8, 28.4), (6, 24.6), (12, 19), (17, 18)], "rubber", place(), 28)
    k.lens(17.9, 16.8, AMBER, place(), facing=-1, bulge=0.1)
    # Its keys in a row on the upper left: the sun for the brightness nearest the eye and the half-dark screen for the next polarity, and
    # the other way round one for the last, where the real one has a magnifier for a zoom that is left out, and a low sun to darken it.
    half = math.sqrt(0.5)
    keys = Matrix(((0, -half, half, -31), (1, 0, 0, 48.5), (0, half, half, 27.3), (0, 0, 0, 1)))
    k.slab(oval(36.5, 13, 6, 28, 4.25), -1, 0.9, "anodised", keys, 0.5)
    for part, along in ((UP, -8.5), (SWITCH, 0), (BACK, 8.5), (DOWN, 17)):
        k.part = part
        key = keys @ Matrix.Translation((along, 0, 0))
        k.slab(oval(7.2, 8.8, 6, 20), 0.5, 3, "rubber", key, 0.6)
        def mark(w, h, x=0.0, z=0.0):
            k.box((w, 0.5, h), (x, 3, z), "paint_white", 0, 1, key)
        if part == UP:
            k.lathe([(2.8, 1.2), (3.3, 1.2)], "paint_white", key, 10)
            mark(4.4, 0.5)
            mark(0.5, 4.4)
        elif part != DOWN:
            way = 1 if part == SWITCH else -1
            mark(1.6, 3.4, -0.8 * way)
            mark(0.5, 3.4, 1.6 * way)
            for z in (-1.5, 1.5):
                mark(1.6, 0.5, 0.7 * way, z)
        else:
            k.lathe([(2.8, 0.9), (3.3, 0.9)], "paint_white", key, 10)
            for x, z in ((-1.7, 0), (1.7, 0), (0, -1.7), (0, 1.7)):
                mark(0.6, 0.6, x, z)
    k.part = OPTIC
    battery(k, (-47, 44, -10), (0, 1, 0), 12.5, 54, "desert")
    k.box((13, 60, 15), (-37, 74, -10), "desert", 2)
    side = Matrix.Translation((50, 80, 0)) @ Matrix.Rotation(math.radians(90), 4, "Y")
    rail(k, (0, 0, 0), 52, side, 5)
    k.box((8, 52, 14), (39.5, 80, 0), "anodised", 1.0)
    knob(k, (36, 46, -2), (1, 0, 0), 9, 11, 10)
    for x in (-1, 1):
        for z in (-1, 1):
            k.screw((x * 29, 116, z * 23), (0, 1, 0), 2.1, kind="hex")
            k.screw((x * 25, 27.2, z * 23), (0, -1, 0), 2.0, kind="hex")
    k.lathe([(0, 6), (7, 6), (8, 5)], "rubber", place((-20, 30, -20), (-0.3, -1, -0.2)), 14)
    k.plate((0, 47, -34.1), (0, 0, -1), (0, 1, 0), (40, 18), 0)
    k.slab([(-13, -4), (13, -4), (16, 4), (-16, 4)], 36, 57, "anodised", place((0, 0, 36)), 1.1)
    jarm(k, 47, 40)
    brow(k, shell="polymer")
    harness(k, -35, "webtan")


def psq20(k):
    """The fusion monocular: the thermal core stacked on the intensifier in one stubby shell, its batteries at the nape."""
    beside(k)
    k.loft([(36, oval(46, 48, 3, 44)), (38, oval(51, 54, 3, 44, 0, 2)), (52, oval(58, 80, 3.2, 44, 0, 14)), (60, oval(60, 88, 3.4, 44, 0, 18)),
            (86, oval(60, 88, 3.4, 44, 0, 18)), (92, oval(54, 82, 3.4, 44, 0, 18))], "polymer")
    k.loft([(63.8, oval(59.6, 87.6, 3.4, 44, 0, 18)), (65, oval(63, 91, 3.4, 44, 0, 18)), (70, oval(63, 91, 3.4, 44, 0, 18)), (71.2, oval(59.6, 87.6, 3.4, 44, 0, 18))],
           "anodised")
    objective(k, 0, 0, 91, 23, GREEN, 15, 20, 19)
    # The thermal window above.
    hot = place((0, 0, 42))
    k.lathe([(90, 15.6), (96, 15.6), (97, 14.8), (102, 14.8), (103.4, 13.4), (103.4, 12.4), (97, 11.4)], "anodised", hot)
    k.lens(11.3, 97.4, GERMANIUM, hot, bulge=0.28)
    k.lathe([(90, 4.4), (94, 4.4), (94.6, 3.8), (94.6, 3)], "anodised", place((22, 0, 30)), 14)
    k.lens(2.8, 94.8, INFRARED, place((22, 0, 30)), count=10)
    eyepiece(k, 0, 0, 38, 20, 9)
    # Mode knob and the smaller brightness one at the right, the plugged port at the left.
    k.part = SWITCH
    knob(k, (29.6, 78, 6), (1, 0, 0), 10.5, 11, 10)
    k.part = UP
    knob(k, (29.6, 74, 33), (1, 0, 0), 8.6, 10, 8)
    k.part = OPTIC
    k.lathe([(0, 7), (3, 7), (4.4, 5.6)], "rubber", place((-29.6, 80, 6), (-1, 0, 0)), 16)
    k.box((2.4, 5, 17), (-30.6, 80, 14), "rubber", 0.8)
    for x, z in ((-19, 52), (19, 52), (-21, -15), (21, -15)):
        k.screw((x, 91.4, z), (0, 1, 0), 1.9, kind="hex")
    k.plate((-30.2, 78, 34), (-1, 0, 0), (0, 0, 1), (21, 12), 1)
    k.slab([(-13, -4), (13, -4), (16, 4), (-16, 4)], 48, 76, "anodised", place((0, 0, 64)), 1.1)
    top = 88
    jarm(k, 62, 68, top)
    brow(k, z=top)
    nape = harness(k, -29, "webtan", z=top, reach=186)
    # Battery pack behind, and its lead along the strap.
    k.at, k.part = nape, BAND
    k.box((66, 27, 42), (0, -194, -6), "polymer", 4, 3)
    k.box((68, 9, 44), (0, -199, -6), "polymer", 2.4)
    k.box((16, 4, 8), (0, -208, 12), "steel", 1.2)
    k.plate((0, -207.6, -10), (0, -1, 0), (0, 0, 1), (38, 17), 2)
    k.lathe([(0, 5), (10, 5), (11, 4), (16, 3)], "rubber", place((33, -190, -14), (1, 0.4, 0)), 14)
    lead = [(48, -184, -14), (68, -166, -14), (90, -122, 0), (95, -70, 36), (82, -22, 58), (62, 20, 48), (46, 46, 24), (30, 56, 16)]
    k.at = Matrix()
    if k.worn:
        k.cable(k.worn.lead(36, nape @ Vector(lead[0]), (50, 2, 60), 2.6, 20), 2.6, steps=1)
    else:
        k.cable(lead, 2.6, steps=5)
    k.part = OPTIC
    beside(k)
    k.lathe([(-2, 5), (9, 5), (10, 4), (14, 3.2)], "rubber", place((24, 60, 15), (0.9, -0.5, 0.1)), 14)


# The one knob of whatever goes on a gun and has a tube: its radius and height, which the hand in src/arm_pose.h is made to.
KNOB = (8.5, 8.4)

# Nothing of a scope module is lower under the scope's axis than this but what holds it: the Dragunov's gas tube, 17 under, is the most in the
# way of any gun's. It lies on that axis and is hardly thicker than the scopes, as black as they are.
UNDERSIDE = -16.4


def collar(k):
    """A slim split ring on the scope's bell, behind it the soft lip that closes on the narrower tube, and the glass inside."""
    k.lathe([(-9, 17.6), (-13, 15.6), (-14, 16.2), (-14, 18.4), (-12.6, 19.4), (-9, 19.4)], "rubber", place(), 32)
    k.lathe([(-9.6, 19.2), (-9, 20.2), (-1, 20.2), (-0.4, 19.4)], "black", place(), 40)
    # The split and the bolt through its ears.
    for z in (-2.6, 2.6):
        k.box((4.4, 7, 3.8), (20.6, -5, z), "black", 0.7)
    k.lathe([(-1, 1.5), (1, 1.5)], "steel", place((21, -5, 0), (0, 0, 1)), 8)
    k.screw((21, -5, 4.5), (0, 0, 1), 1.8, kind="hex")
    k.lens(17, 1.2, AMBER, place(), facing=-1, bulge=0.1)


def housing(width=41.0, grow=0.0):
    """The outline of a module's box: flat under the scope's axis, its shoulders rounded."""
    return oval(width + 2 * grow, 21.4 - UNDERSIDE + 2 * grow, 4.6, 44, 0, (21.4 + UNDERSIDE) / 2)


# What carries a module on each gun, so that it does not hang from the glass, and how far aside it is made, as FEET below.
BRIDGES = {RAIL: 0, LOW: 150, HIGH: -150, WOOD: 300, TUBE: -300}


def bridge(k):
    """A clamp on the gun's rail: the AR-16's before its scope, LOW, and the M249's, HIGH, where the scope makes room for it. The FAL and the G3
    have but the one their scope came with, which ends there, and so it brings more of it, RAIL. The M1903 and the Dragunov have none: there
    it stands astride the wood, WOOD, above where his fingers are, and with two bands round the cover of the gas tube, TUBE."""
    for part, aside in BRIDGES.items():
        k.part, k.at = part, Matrix.Translation((aside, 0, 0))
        if part in (WOOD, TUBE):
            side = ([(9, -29.6), (13.6, -33), (16.6, -37), (17.6, -41)] if part == WOOD else
                    [(11, -15.4), (15.6, -19), (16.6, -26), (18, -32.5), (21, -38), (21.2, -46)])
            k.box((23, 48, 3.4), (0, 31, -17), "black", 1)
            for y in (13, 49):
                k.slab([(-x, z) for x, z in reversed(side)] + side, y - 5, y + 5, "black", None, 0.8)
                if part == WOOD:
                    k.box((17, 10, 15), (0, y, -23.4), "black", 1)
                for x in (-1, 1):
                    k.screw((x * (side[-1][0] - 0.6), y, side[-1][1] + (3 if part == WOOD else 4.4)), (x, 0, 0), 2.3, kind="hex")
            continue
        y, lower = 17 if part == HIGH else 21, -5.2 if part == LOW else 1.1
        k.box((23, 30, 8.4), (0, y, -19.4), "black", 1.2)
        grab(k, y, 32, lower, "black")
        if part == RAIL:
            rail(k, (0, 31.3, -34.2), 61.4, None, 6, material="black")
            k.box((14, 44, 9), (0, 24, -45), "black", 1)
            k.box((23, 12, 6), (0, 54, -40), "black", 1)
            for x in (-1, 1):
                k.screw((x * 11.5, 54, -40), (x, 0, 0), 2.4, kind="hex")
    k.part, k.at = OPTIC, Matrix()


def module_nv(k):
    """A clip-on night sight: a box for the tube, and before it a mirror lens, its spider in the middle of the glass."""
    collar(k)
    k.loft([(-0.8, housing(38, -0.6)), (1, housing()), (38, housing()), (41, housing(37, -1.4))], "black", bevel=0.6)
    k.lathe([(38, 19.4), (45, 19.4), (45.6, 18.8), (47, 18.8)], "black", place(), 40)
    k.lathe([(46.4, 19), (47.4, 20.2), (57, 20.2), (58, 19.2)], "rubber", place(), ribs=26, depth=1.1)
    k.lathe([(57.6, 19.2), (62, 19.2), (63, 18.4), (63, 17), (58.6, 16.4)], "black", place(), 40)
    k.lens(16.3, 58.8, GREEN, place(), bulge=0.1, count=32)
    k.lathe([(58, 6.6), (62.2, 6.6), (62.8, 6), (62.8, 2.4), (62.2, 1.9)], "black", place(), 24)
    # Its lid, the coin slotted cap of the battery on the right, and the gain on the left, which src/devices.h has the place of, as of the
    # other three's keys.
    k.slab(oval(30, 30, 6, 32), 0, 1.6, "black", place((0, 19.5, 20.6), (0, 0, 1)), 0.6)
    for x in (-1, 1):
        for y in (7.5, 31.5):
            k.screw((x * 12, y, 22), (0, 0, 1), 1.5, kind="hex")
    k.plate((0, 19.5, 22.3), (0, 0, 1), (0, 1, 0), (18, 9), 2)
    k.lathe([(-1, 8.6), (1, 8.6), (1.6, 8)], "black", place((20, 20, 2), (1, 0, 0)), 28)
    k.lathe([(1, 7.4), (4, 7.4), (4.8, 6.6)], "black", place((20, 20, 2), (1, 0, 0)), ribs=14, depth=0.9)
    k.box((8.8, 0.8, 1.8), (0, 4.6, 0), "void", 0, 1, place((20, 20, 2), (1, 0, 0)))
    k.part = SWITCH
    knob(k, (-20.4, 20, 2), (-1, 0, 0), *KNOB, 12)
    k.part = OPTIC
    bridge(k)


def module_thermal(k):
    """A clip-on thermal sight: a finned box with a germanium eye."""
    collar(k)
    k.loft([(-0.8, housing(38, -0.6)), (1, housing()), (44, housing()), (47, housing(37, -1.4))], "black", bevel=0.6)
    for i in range(5):
        y = 26.4 + i * 3.6
        k.slab(housing(41, 0.8), y, y + 1.6, "black", None, 0.4, 1)
    k.lathe([(44, 19.2), (50, 19.2), (50.6, 18.4), (52, 18.4)], "black", place(), 40)
    k.lathe([(51.4, 18.8), (52.4, 20), (61, 20), (62, 19)], "rubber", place(), ribs=22, depth=1.2)
    k.lathe([(61.6, 19), (66, 19), (67, 18.2), (67, 16.2), (62.6, 15.4)], "black", place(), 40)
    k.lens(15.4, 62.8, GERMANIUM, place(), bulge=0.12, count=32)
    # The keys on top of the rear.
    k.slab(oval(37, 16, 4, 28), 0, 1.6, "rubber", place((0, 15.5, 20.4), (0, 0, 1)), 0.6)
    for x in (-12, 0, 12):
        # The menu with its dimple, less and more.
        k.part = {-12: SWITCH, 0: DOWN, 12: UP}[x]
        k.lathe([(0, 4.2), (2, 4.2), (2.8, 3.4)], "rubber", place((x, 15.5, 21.8), (0, 0, 1)), 14)
        if x < 0:
            k.lathe([(2.6, 1.4), (3.3, 0.9)], "paint_white", place((x, 15.5, 21.8), (0, 0, 1)), 10)
        else:
            k.box((3.4, 0.6, 0.5), (x, 15.5, 24.6), "paint_white", 0, 1)
        if x > 0:
            k.box((0.6, 3.4, 0.5), (x, 15.5, 24.6), "paint_white", 0, 1)
    k.part = OPTIC
    # The battery's lid on the right, under a catch.
    k.box((2.4, 17, 17), (20.4, 13, 2), "black", 0.9)
    k.box((2.2, 7, 3.4), (21.8, 13, 7.4), "steel", 0.6)
    k.plate((-20.6, 13, 2), (-1, 0, 0), (0, 0, 1), (16, 8), 2)
    bridge(k)


# A thermal sight's round screen, 74 behind the middle of the holographic window it replaces, and its radius: src/scope_rules.h. Both
# sights keep to that red dot's room, from y -71 to 10 and down to z -35, but for the eyepiece behind it and 9 more above: a hand that
# works the gun's bolt passes them as it did the red dot. The real ones are half as long again.
SCREEN, SCREEN_RADIUS = -74, 18.5


def hull(*circles, count=48):
    """The outline round (x, z, radius) circles, counter-clockwise seen from behind."""
    points = []
    for i in range(count):
        a = TAU * (i + 0.5) / count
        c, s = math.cos(a), math.sin(a)
        x, z, r = max(circles, key=lambda o: o[0] * c + o[1] * s + o[2])
        points.append((x + r * c, z + r * s))
    return points


def eyering(k, material, ribs, depth, front):
    """The eyepiece: a gripped ring round the screen, from its lip forward to `front`."""
    r = SCREEN_RADIUS
    # A turned piece is closed at both ends, so none may begin or end behind the screen.
    k.lathe([(SCREEN + 0.4, r), (SCREEN - 5, r + 0.1), (SCREEN - 6, r + 0.6), (SCREEN - 6, r + 1.4), (SCREEN - 5, r + 2.2), (SCREEN + 1.6, r + 2.2), (SCREEN + 2, r + 1)], "rubber", count=48)
    k.lathe([(SCREEN + 1, r + 1.4), (SCREEN + 2, r + 2.6), (front - 1, r + 2.6), (front, r + 1.4)], material, ribs=ribs, depth=depth)
    k.lathe([(SCREEN + 0.2, r + 0.3), (SCREEN - 0.1, r + 0.3)], "void", count=48)


# Each gun's rail lies at its own height under the window: 30.7 for the one a sight brings along, for the guns that have none, 34.2 for
# the AR-16's and 28.9 for the M249's. The foot for each is a part of its own, made well apart from the others so that none shades or
# hides another, and put back in its place by art/export.py.
FEET = {RAIL: (0, 0.0), LOW: (150, 3.5), HIGH: (-150, -1.8)}


def grab(k, y, length, lower, material="anodised", stars=False):
    """A clamp on a rail that lies `lower` than the one a sight brings along."""
    # No wider: the SPAS-12's folded stock lies along both its sides.
    k.slab([(-15.4, -9), (-10.4, -9), (-10.4, -4.6), (-7.6, -2), (7.6, -2), (10.4, -4.6), (10.4, -9), (15.4, -9), (15.4, 4), (12.4, 7), (-12.4, 7), (-15.4, 4)],
           y - length / 2, y + length / 2, material, place((0, 0, -28.7 - lower)), 0.9, 1)
    for side in ((-1, 1) if length > 20 else (0,)):
        at = place((-15.4, y + side * (length / 2 - 9), -31.6 - lower), (-1, 0, 0))
        if stars:
            k.lathe([(0, 3), (4, 3)], "steel", at, 12)
            k.lathe([(3, 7), (4, 8), (8, 8), (9, 7)], material, at, 40, ribs=4, depth=3.4)
        else:
            k.lathe([(0, 4.2), (1, 4.2), (1.5, 3.6)], "steel", at, 6)
    # The lug in the rail's slots.
    k.box((10, length - 4, 9), (0, y, -32 - lower), material, 0.8)


def foot(k, y, length, top, stars=False, low=None):
    """A clamp under a sight, from `top` down, for each height of rail, and the rail for the guns that have none of their own. `low` is
    where it is on the AR-16, if elsewhere."""
    middle = y
    for part, (aside, lower) in FEET.items():
        k.part, k.at = part, Matrix.Translation((aside, 0, 0))
        y = low if part == LOW and low is not None else middle
        grab(k, y, length, lower, stars=stars and part != RAIL)
        bottom = -28 - lower
        k.box((25, length - 1, top - bottom), (0, y, (top + bottom) / 2), "anodised", 1.2)
        if part == RAIL:
            # Where the red dot's lay.
            rail(k, (0, -22.5, -33.3), 100, None, 10, material="anodised")
            # Down between the guns' tops, the lowest of which, the SPAS-12's, is 44 under the window: in the others it is out of sight.
            k.box((14, 84, 8), (0, -21, -42), "anodised", 1)
            for end in (-58, 14):
                k.box((23, 13, 6), (0, end, -41), "anodised", 1)
                for x in (-1, 1):
                    k.screw((x * 11.5, end, -41), (x, 0, 0), 2.6, kind="hex")
    k.part, k.at = OPTIC, Matrix()


def side_arm(k, y0, y1, top):
    """A steel arm from under a sight out to the right and down the receiver's side to the clamp on a Kalashnikov's rail, which in this
    game is on that side."""
    y = (y0 + y1) / 2
    k.box((22, y1 - y0 + 14, 6), (0, y, top - 1.8), "steel", 1.2)
    k.slab([(-6, top), (-6, top - 5.4), (12.6, top - 5.4), (15, top - 8.4), (15, -82), (20.6, -82), (20.6, top - 5.4), (15.4, top)], y0, y1, "steel", None, 1)
    k.box((8, 60, 13), (17.6, -33, -76), "steel", 1.4)
    k.lathe([(0, 6), (4, 6), (5, 5)], "steel", place((21.4, -33, -76), (1, 0, 0)), 20)
    k.sweep([(25.6, -33, -76), (27, -22, -75), (27.4, -4, -73)], [(-3.6, -1.4), (3.6, -1.4), (3.6, 1.4), (-3.6, 1.4)], "steel", [(1, 0, 0)] * 3, 4)
    for end in (y0 + 6, y1 - 6):
        k.screw((20.6, end, -47), (1, 0, 0), 2.4)


def sight_nato(k):
    """The AN/PAS-23 mini thermal monocular: a black moulded body, the batteries in a lobe low on its right, a ribbed ring at each end."""
    main, lobe = (0, 0, 19.6), (8.5, -16.5, 11.5)
    def outline(size, main=main, lobe=lobe):
        return hull((main[0], main[1], main[2] * size), (lobe[0], lobe[1], lobe[2] * size))
    eyering(k, "polymer", 14, 1.5, -60)
    k.lathe([(-61, 18.4), (-55, 18.4)], "anodised", count=40)
    # Its waist, where the two halves of the casting meet.
    k.loft([(-56.5, outline(0.86)), (-54, outline(0.97)), (-51, outline(1.0)), (-33, outline(1.02)), (-31.6, outline(0.985)), (-30.6, outline(0.985)),
            (-29.2, outline(1.02)), (-17, outline(1.0)), (-12, outline(0.95)), (-9, outline(0.84))], "polymer")
    k.lathe([(-10, 17.6), (-6.6, 17.6)], "anodised", count=40)
    k.lathe([(-7.4, 18), (-6.4, 19.2), (3, 19.2), (4, 18.2)], "polymer", ribs=16, depth=1.4)
    k.lathe([(3, 17.8), (9.2, 17.8), (10, 17), (10, 15.4), (8.8, 14.8), (4.2, 14.6)], "anodised", count=40)
    k.lens(14.4, 4.6, GERMANIUM, bulge=0.12, count=32)
    # The keys on its back: the round one for the menu, and right of it the two arrows in a row, less nearest the eye and more ahead.
    k.slab(oval(27, 32, 5, 32), -4.4, 1.6, "rubber", place((0, -34, 18.9), (0, 0, 1)), 0.6)
    k.part = SWITCH
    k.lathe([(1, 6.8), (2.6, 6.8), (3.4, 5.9)], "rubber", place((-6.2, -34, 18.9), (0, 0, 1)), 24)
    for x, z in ((0, 2.3), (-2.3, -1.6), (2.3, -1.6)):
        k.box((1.4, 0.5, 1.4), (-6.2 + x, -34 + z, 22.4), "paint_white", 0, 1)
    for y in (-1, 1):
        k.part = UP if y > 0 else DOWN
        k.slab(oval(9.6, 13, 4, 20), 1, 3, "rubber", place((6.8, -34 + 7.2 * y, 18.9), (0, 0, 1)), 0.7)
        k.box((1.3, 5.4, 0.5), (6.8, -34 + 7.2 * y, 22), "paint_white", 0, 1)
        for i in range(3):
            k.box((4.6 - 1.4 * i, 0.9, 0.5), (6.8, -34 + (7.2 + 0.9 + 0.9 * i) * y, 22), "paint_white", 0, 1)
    k.part = OPTIC
    # The battery's knurled cap in front, the laser's window over it, and its button behind.
    k.lathe([(-10, 10), (-8.4, 10.8), (0, 10.8), (1.4, 9.4)], "polymer", place((8.5, 0, -16.5)), ribs=18, depth=1.0)
    k.lathe([(-16, 4), (-9.4, 4), (-8.8, 3.2)], "anodised", place((-12.6, 0, 11.6)), 16)
    k.lens(2.8, -8.7, INFRARED, place((-12.6, 0, 11.6)), bulge=0.1, count=12)
    k.lathe([(0, 7.4), (2.2, 7.4), (3, 6.4)], "rubber", place((8.5, -55.6, -16.5), (0, -1, 0)), 24)
    k.cable([(17, -53, -21), (21, -58, -26), (20, -62, -30), (15, -58, -31)], 0.9)
    k.plate((-19.7, -40, 2), (-1, 0, 0.1), (0, 0, 1), (17, 8.5), 4)
    for y in (-46, -18):
        k.screw((-15.2, y, 12.4), (-0.78, 0, 0.62), 1.6, kind="hex")
    foot(k, -34, 50, -22)


def sight_soviet(k):
    """The Katran-2 on its side: an olive casting in ribbed black rubber, its batteries under the optics, on a steel arm to the
    Kalashnikov's rail, which in this game is on the right."""
    main, low = (0, 0, 19.4), (0, -14.5, 18.6)
    def outline(size, grow=0.0):
        return hull((main[0], main[1], main[2] * size + grow), (low[0], low[1], low[2] * size + grow))
    eyering(k, "rubber", 10, 2.2, -62)
    k.lathe([(-63, 18.2), (-55, 18.2)], "olive", count=40)
    k.loft([(-57, outline(0.84)), (-53, outline(0.96)), (-50, outline(1.0)), (-12, outline(1.0)), (-8, outline(0.96)), (-5, outline(0.84))], "olive")
    # The rubber's ribs, open over the top, where the olive shows and a pad of its own lies.
    for i in range(7):
        y = -46.5 + i * 5.6
        ring = [p for p in outline(1.0, 0.9) if p[1] < 14.5]
        start = max(range(len(ring)), key=lambda n: math.dist(ring[n], ring[n - 1]))
        ring = ring[start:] + ring[:start]
        middle = len(ring) // 2
        ups = [(x, 0, z + 7) for x, z in ring]
        k.sweep([(x, y, z) for x, z in ring], [(-2.1, -1.2), (2.1, -1.2), (1.7, 0.7), (0.8, 1.2), (-0.8, 1.2), (-1.7, 0.7)], "rubber", ups)
    k.slab(oval(26, 35, 5, 28), -4.4, 1.6, "rubber", place((0, -30, 18.6), (0, 0, 1)), 0.7)
    for i in range(3):
        for j in range(2, 4):
            k.lathe([(1.2, 1.1), (2.2, 0.8)], "rubber", place((-5 + 5 * i, -43 + 5.2 * j, 18.6), (0, 0, 1)), 7)
    # Two keys before them, more and less, a finger's width apart, and one behind.
    for x in (-1, 1):
        k.part = UP if x > 0 else DOWN
        k.lathe([(1, 3.8), (3.4, 3.8), (4.1, 3.1)], "rubber", place((x * 8.6, -20, 18.6), (0, 0, 1)), 16)
        k.box((3.2, 0.8, 0.5), (x * 8.6, -20, 22.8), "paint_white", 0, 1)
        if x > 0:
            k.box((0.8, 3.2, 0.5), (x * 8.6, -20, 22.8), "paint_white", 0, 1)
    k.part = SWITCH
    k.lathe([(1, 5.6), (3.8, 5.6), (4.6, 4.6)], "rubber", place((0, -40.4, 18.6), (0, 0, 1)), 20)
    k.box((1.2, 5.2, 0.5), (0, -40.4, 23.3), "paint_white", 0, 1)
    k.part = OPTIC
    # The lens deep in a petalled bumper.
    k.lathe([(-7, 17.4), (-3, 17.4)], "olive", count=40)
    k.lathe([(-4, 17), (-2.4, 19.4), (7.6, 19.4), (10, 17.4), (10, 14.4), (7, 13), (0, 12.6)], "rubber", ribs=10, depth=2.6)
    k.lens(12.4, 0.6, GERMANIUM, bulge=0.12, count=32)
    # The battery's lid at the front of the lower half, its steel latch, and the socket beside it.
    k.box((21, 6, 13), (0, -5, -24.5), "olive", 1.6)
    k.box((9, 2.4, 5), (0, -1.6, -25), "steel", 0.7)
    k.lathe([(0, 3.4), (2, 3.4), (2.6, 2.8)], "steel", place((-13, -9, -21), (0, 1, 0)), 14)
    side_arm(k, -56, -10, -31.6)
    k.plate((20.7, -33, -59), (1, 0, 0), (0, 0, 1), (22, 11), 5)


def sight_pvs17(k):
    """The AN/PVS-17B miniature night sight: a boxy body under a screwed lid, bellows behind it and a large lens before, on an arm that
    reaches forward to its rail clamp."""
    r = SCREEN_RADIUS
    eyering(k, "polymer", 40, 0.7, -62)
    # The bellows, open round the screen.
    k.lathe([(-75, r + 1.2), (-77, r + 3.6), (-79.4, r + 4), (-81, r + 2.6), (-82.6, r + 4.2), (-85, r + 4.6), (-86.6, r + 3.2), (-88.2, r + 4.8), (-91, r + 5.4),
             (-92.4, r + 4.6), (-92, r + 3.2), (-88, r + 2.2), (-80, r + 1.6), (-76, r + 0.6)], "rubber", count=40)
    # The body, its lid and the lid's screws.
    k.loft([(-63, oval(36, 35, 6, 44)), (-61, oval(39.5, 38, 6, 44)), (-20, oval(39.5, 38, 6, 44)), (-15, oval(37, 36, 5, 44)), (-10, oval(34, 34, 2.4, 44))], "charcoal")
    k.slab(oval(33, 38, 6, 36), 0, 2.4, "charcoal", place((0, -40.5, 18.2), (0, 0, 1)), 0.7)
    for x in (-1, 1):
        for y in (-56, -40.5, -25):
            k.screw((x * 13.6, y, 20.6), (0, 0, 1), 1.5, kind="hex")
    # On it the zero's knob, and before that the button for a moment's look, in its well.
    k.box((13, 13, 2.6), (0, -50, 21), "charcoal", 1)
    k.lathe([(0, 4.6), (3.4, 4.6), (4.4, 3.4)], "anodised", place((0, -50, 21.6), (0, 0, 1)), 24, ribs=4, depth=1.2)
    k.lathe([(0, 6.2), (1.4, 6.2), (1.8, 5.4), (0.8, 4.8)], "charcoal", place((0, -32, 20.2), (0, 0, 1)), 24)
    k.lathe([(0, 4.4), (0.9, 4.4), (1.3, 3.4)], "rubber", place((0, -32, 20.2), (0, 0, 1)), 20)
    # The barrel, stepped, to the ring that focuses it, and the lens, whose cap is off: only the lug for it shows.
    k.lathe([(-14, 16.4), (-3, 16.4), (-2.4, 17.4), (2, 17.4), (3, 18.4), (6, 18.4)], "anodised", count=40)
    k.lathe([(5, 19.4), (6, 20.6), (13, 20.6), (14, 19.6)], "polymer", count=40, ribs=24, depth=1.1)
    k.lathe([(13, 19), (14, 20.8), (22.6, 20.8), (24, 19.6), (24, 17.8), (17, 16.8)], "rubber", count=40)
    k.lens(16.7, 17.4, GREEN, bulge=0.14, count=32)
    k.box((10, 7, 5), (0, 17, 21.4), "rubber", 1)
    # Low on its left the switch, and behind that the wheel for the red dot, whose wedge says which way is more.
    k.lathe([(-56, 7.6), (-55, 8.6), (-19, 8.6), (-18, 7.6)], "charcoal", place((-15.4, 0, -13.4)), 28)
    k.lathe([(-17.4, 7.4), (-12.4, 7.4), (-11.6, 6.6)], "polymer", place((-15.4, 0, -13.4)), 24, ribs=8, depth=1.2)
    k.box((2.2, 9, 3), (-23.6, -15, -13.4), "polymer", 0.7)
    k.part = SWITCH
    knob(k, (-23.4, -47, -13.4), (-1, 0, 0), *KNOB, 12)
    k.part = OPTIC
    for i in range(4):
        k.box((0.4, 1.2, 1.2 + 1.1 * i), (-24.1, -38 + 2 * i, -13.4), "paint_white", 0, 1)
    k.lathe([(0, 4), (2.4, 4), (3, 3.2)], "rubber", place((-15.4, -28, -21.6), (0, 0, -1)), 16)
    # The battery along its right.
    battery(k, (17.4, -54, -13.6), (0, 1, 0), 7.4, 30, "charcoal")
    k.plate((19.95, -38, 4), (1, 0, 0), (0, 0, 1), (24, 12), 6)
    # The arm.
    k.loft([(-58, oval(22, 6, 6, 28, 0, -20.4)), (-30, oval(22, 6, 6, 28, 0, -20.6)), (-2, oval(22, 5, 6, 28, 0, -22.4)), (4, oval(20, 4, 6, 28, 0, -22.8))], "anodised")
    for y in (-52, -42):
        k.screw((0, y, -23.4), (0, 0, -1), 2.6)
    foot(k, -17, 44, -21, stars=True, low=-30)


def sight_malysh(k):
    """The 1PN93-1: a plain tube with a flared rubber eyeshield, on a flat box for its electronics and a steel arm to the
    Kalashnikov's rail."""
    r = SCREEN_RADIUS
    eyering(k, "polymer", 18, 1.2, -63)
    # Two flares, one in the other's lap.
    k.lathe([(-75, r + 1.2), (-77, r + 3), (-80, r + 3.4), (-83, r + 7), (-83.8, r + 6.6), (-81.4, r + 3), (-86, r + 3.2), (-90.4, r + 8.4), (-91.6, r + 8.2),
             (-91, r + 6.8), (-87, r + 2), (-80, r + 1.2), (-76, r + 0.6)], "rubber", count=40)
    k.lathe([(-64, 18.4), (-60, 19.6), (-26, 19.6), (-24, 18.4), (-20, 17.6), (-9, 17.6)], "hammer", count=44)
    for y in (-57, -30):
        k.lathe([(y, 20), (y + 0.6, 20.6), (y + 3, 20.6), (y + 3.6, 20)], "hammer", count=44)
    # The lens, whose filter is off: only the thread for it shows.
    k.lathe([(-10, 17), (-7, 20.6), (-5, 21.4), (12, 21.4), (13, 20.8), (13, 19.6), (22, 19.6), (23, 18.6), (23, 17.2), (15, 16.6)], "hammer", count=44)
    k.lathe([(-3, 21.8), (-2, 22.6), (8, 22.6), (9, 21.8)], "polymer", count=44, ribs=26, depth=1.0)
    k.lens(16.5, 15.6, GREEN, bulge=0.14, count=32)
    # The zero's two screws under their caps: height on top, sideways on the right.
    k.box((13, 13, 4), (0, -43.4, 19.6), "hammer", 1)
    k.lathe([(0, 5.4), (4.4, 5.4), (5.4, 4.4)], "polymer", place((0, -43.4, 21), (0, 0, 1)), 24, ribs=12, depth=0.9)
    k.box((4, 13, 13), (19.4, -43.4, 0), "hammer", 1)
    k.lathe([(0, 5.4), (4.4, 5.4), (5.4, 4.4)], "polymer", place((21, -43.4, 0), (1, 0, 0)), 24, ribs=12, depth=0.9)
    # The box under it with the battery's cap at its back and the switch beside that.
    k.loft([(-62, oval(26, 19, 8, 40, 0, -25)), (-60.6, oval(28, 21, 8, 40, 0, -25)), (-8, oval(28, 21, 8, 40, 0, -25)), (-4, oval(24, 17, 8, 40, 0, -24))], "hammer")
    k.lathe([(0, 7), (3, 7), (4, 6)], "polymer", place((-3, -61, -26), (0, -1, 0)), 24, ribs=12, depth=1.0)
    k.lathe([(0, 2.4), (2, 2.4)], "steel", place((9.4, -61, -22), (0, -1, 0)), 14)
    k.lathe([(1.4, 1.3), (8, 1.7), (9, 1.1)], "steel", place((9.4, -61, -22), (0, -1, 0.5)), 12)
    # The reticle's wheel, low on its left in front.
    k.part = SWITCH
    knob(k, (-14, -17, -25), (-1, 0, 0), *KNOB, 14)
    k.part = OPTIC
    for y in (-55, -31):
        k.screw((-14.1, y, -31), (-1, 0, 0), 1.6)
    k.plate((-14.1, -43, -25), (-1, 0, 0), (0, 0, 1), (22, 11), 7)
    side_arm(k, -54, -12, -34)


# In the order of src/devices.h, then the two modules and the four sights.
OBJECTS = {"pnv57e": pnv57e, "pvs5": pvs5, "pvs7": pvs7, "pvs15": pvs15, "thermal160": thermal160, "thermal320": thermal320,
           "psq20": psq20, "module_nv": module_nv, "module_thermal": module_thermal,
           "sight_nato": sight_nato, "sight_soviet": sight_soviet, "sight_pvs17": sight_pvs17, "sight_malysh": sight_malysh}

# Each its own wear.
SEEDS = {name: 1.0 + i for i, name in enumerate(OBJECTS)}


def make(name):
    kit = Kit(name)
    OBJECTS[name](kit)
    # The scope modules keep their origin where they meet the scope, on its axis; the sights in the window they stand in for.
    return kit.build(ground=not name.startswith(("module", "sight")))
