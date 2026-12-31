"""Pictures of the models for the mod's pages and trailer, from art/blend as they ship:
  blender -b -P art/promo.py -- <out folder> still <name>... | banner <name> | all | sights | spin <name> <frames>
A still is one object in a dark room, `banner` the same at the right of a wide picture with room for letters, `all` the seven goggles
together, `sights` what goes on a gun, and `spin` a turn of one, frame by frame. The .blend files find their maps in the work folder art/build.sh made them in: run that first if
it is gone."""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True

import bpy
from mathutils import Matrix, Vector

import bake
import export
import render

BLEND = os.path.join(os.path.dirname(os.path.abspath(__file__)), "blend")
GOGGLES = ["pnv57e", "pvs5", "pvs7", "pvs15", "thermal160", "thermal320", "psq20"]
# Where each stands, in metres, and how it is turned. From the front x runs to the left, so the oldest are on that side.
GROUP = {"pnv57e": (0.57, -0.06, -26), "pvs7": (0.29, 0.06, -14), "pvs15": (0.0, 0.12, 0), "psq20": (-0.29, 0.06, 14),
         "thermal320": (-0.57, -0.06, 26), "pvs5": (0.155, -0.26, -8), "thermal160": (-0.155, -0.26, 8)}
GUNS = {"sight_malysh": (0.21, -0.02, -28), "sight_soviet": (0.07, -0.02, -28), "sight_pvs17": (-0.07, -0.02, -28), "sight_nato": (-0.21, -0.02, -28),
        "module_nv": (0.115, 0.17, -28), "module_thermal": (-0.165, 0.17, -28)}


def bring(name):
    """The object out of its file, on the one foot that brings a rail, standing on the ground about its own middle."""
    with bpy.data.libraries.load(os.path.join(BLEND, name + ".blend")) as (_, into):
        into.objects = [name]
    obj = into.objects[0]
    if name in GUNS:
        obj = export.pick(obj, lambda part: part not in (export.LOW, export.HIGH, export.WOOD, export.TUBE))
    else:
        bpy.context.scene.collection.objects.link(obj)
    box = [Vector(c) for c in obj.bound_box]
    low, high = [Vector(f(c[i] for c in box) for i in range(3)) for f in (min, max)]
    obj.data.transform(Matrix.Translation((-(low.x + high.x) / 2, -(low.y + high.y) / 2, -low.z)))
    return obj


def room(wide, tall, samples):
    """Dark, with a wet floor, a cold light behind each side and a warm one in front."""
    bake.gpu()
    scene, camera = render.stage(0.35)
    scene.cycles.samples = samples
    scene.cycles.denoiser = "OPTIX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.010, 0.012, 0.014, 1)
    scene.render.resolution_x, scene.render.resolution_y = wide, tall
    mesh = bpy.data.meshes.new("floor")
    mesh.from_pydata([(-6, -6, 0), (6, -6, 0), (6, 6, 0), (-6, 6, 0)], [], [(0, 1, 2, 3)])
    floor = bpy.data.objects.new("floor", mesh)
    paint = bpy.data.materials.new("floor")
    paint.use_nodes = True
    look = paint.node_tree.nodes["Principled BSDF"].inputs
    look["Base Color"].default_value, look["Roughness"].default_value = (0.010, 0.012, 0.013, 1), 0.42
    look["Specular IOR Level"].default_value = 0.16
    mesh.materials.append(paint)
    scene.collection.objects.link(floor)
    return scene, camera


def lights(aim, reach):
    """`reach` is how far across what is lit is, in metres."""
    s = reach / 0.25
    far = lambda x, y, z: (aim[0] + x * s, aim[1] + y * s, aim[2] + z * s)
    render.light(far(-0.55, -0.55, 0.50), 6 * s * s, 0.25 * s, aim, (0.45, 1.0, 0.55))
    render.light(far(0.60, -0.50, 0.45), 6 * s * s, 0.25 * s, aim, (1.0, 0.45, 0.16))
    render.light(far(-0.35, 0.75, 0.70), 11 * s * s, 0.40 * s, aim, (1.0, 0.94, 0.86))
    render.light(far(0.55, 0.65, 0.20), 2.5 * s * s, 0.50 * s, aim, (0.80, 0.90, 1.0))


def middle(objs):
    points = [o.matrix_world @ Vector(c) for o in objs for c in o.bound_box]
    return sum(points, Vector()) / len(points)


def write(scene, path):
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def one(out, name, frames=0, banner=False):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene, camera = room(*((2600, 744) if banner else (1920, 1080)), 32 if frames else 256)
    obj = bring(name)
    bpy.context.view_layer.update()
    reach = max(obj.dimensions)
    lights(middle([obj]), reach)
    if banner:
        render.frame(camera, obj, (-0.62, 0.95, 0.34), 0.88)
        camera.data.shift_x = -0.31
        return write(scene, f"{out}/banner.png")
    if not frames:
        render.frame(camera, obj, (-0.62, 0.95, 0.34), 0.74)
        return write(scene, f"{out}/{name}.png")
    # The camera holds still for the widest the thing gets as it turns.
    target = Vector((0, 0, obj.dimensions.z * 0.48))
    across = math.hypot(obj.dimensions.x, obj.dimensions.y)
    away = max(across / 0.62 / (2 * math.tan(camera.data.angle_x / 2)), obj.dimensions.z / 0.62 / (2 * math.tan(camera.data.angle_y / 2)))
    direction = Vector((0, 1, 0.26)).normalized()
    camera.location = target + direction * away
    camera.rotation_euler = (-direction).to_track_quat("-Z", "Y").to_euler()
    scene.render.use_persistent_data = True
    scene.render.image_settings.file_format = "JPEG"
    scene.render.image_settings.quality = 95
    for i in range(frames):
        at = i / max(frames - 1, 1)
        obj.rotation_euler.z = math.radians(52 - 104 * (at * at * (3 - 2 * at)))
        write(scene, f"{out}/{name}_{i:04d}.jpg")


def many(out, stem, places, wide, tall, direction, fill, reach):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene, camera = room(wide, tall, 256)
    objs = []
    for name, (x, y, turn) in places.items():
        obj = bring(name)
        obj.location, obj.rotation_euler.z = (x, y, 0), math.radians(turn)
        objs.append(obj)
    bpy.context.view_layer.update()
    lights(middle(objs), reach)
    # One mesh of all their corners, for the camera to be set by.
    mesh = bpy.data.meshes.new("all")
    mesh.from_pydata([o.matrix_world @ Vector(c) for o in objs for c in o.bound_box], [], [])
    render.frame(camera, bpy.data.objects.new("all", mesh), direction, fill)
    write(scene, f"{out}/{stem}.png")


def main(out, kind, *names):
    os.makedirs(out, exist_ok=True)
    if kind == "all":
        many(out, "all", GROUP, 2600, 1100, (0.0, 1.0, 0.46), 0.94, 0.62)
    elif kind == "sights":
        many(out, "sights", GUNS, 1920, 1080, (0.0, 1.0, 0.42), 0.86, 0.40)
    elif kind == "banner":
        one(out, names[0], banner=True)
    elif kind == "spin":
        one(out, names[0], int(names[1]))
    else:
        for name in names:
            one(out, name)


if __name__ == "__main__":
    main(*sys.argv[sys.argv.index("--") + 1:])
