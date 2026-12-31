"""Studio views and shop icons of the baked objects, as they ship: blender -b -P art/render.py -- <work folder> studio|icon <name>..."""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True

import bpy
from mathutils import Vector

import bake
import devices
import export
import surfaces

VIEWS = {"front": (-0.62, 0.95, 0.42), "back": (0.78, -0.8, 0.5)}


def light(at, energy, size, aim, colour=(1, 1, 1)):
    lamp = bpy.data.lights.new("lamp", "AREA")
    lamp.energy, lamp.size, lamp.color = energy, size, colour
    obj = bpy.data.objects.new("lamp", lamp)
    obj.location = at
    obj.rotation_euler = (Vector(aim) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(obj)


def frame(camera, obj, direction, fill):
    """Aims the camera and backs it off until the object fills `fill` of the picture."""
    from bpy_extras.object_utils import world_to_camera_view as project
    scene = bpy.context.scene
    direction = Vector(direction).normalized()
    points = [obj.matrix_world @ v.co for v in obj.data.vertices]
    aim = sum((Vector(c) for c in obj.bound_box), Vector()) / 8
    distance = 1.0
    for _ in range(8):
        camera.location = aim + direction * distance
        camera.rotation_euler = (-direction).to_track_quat("-Z", "Y").to_euler()
        bpy.context.view_layer.update()
        seen = [project(scene, camera, p) for p in points]
        low, high = [min(p[i] for p in seen) for i in (0, 1)], [max(p[i] for p in seen) for i in (0, 1)]
        right, up = (camera.matrix_world.to_3x3().col[i] for i in (0, 1))
        wide = 2 * distance * math.tan(camera.data.angle_x / 2)
        tall = wide * scene.render.resolution_y / scene.render.resolution_x
        aim = aim + right * wide * ((low[0] + high[0]) / 2 - 0.5) + up * tall * ((low[1] + high[1]) / 2 - 0.5)
        distance *= max(high[0] - low[0], high[1] - low[1]) / fill


def stage(exposure=0.0):
    scene = bpy.context.scene
    scene.cycles.samples = 160
    scene.cycles.use_denoising = True
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.exposure = exposure
    world = scene.world = bpy.data.worlds.new("world")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.30, 0.32, 0.35, 1)
    camera = scene.camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    camera.data.lens = 85
    scene.collection.objects.link(camera)
    return scene, camera


def lights(middle):
    light((-0.7, 0.7, 0.9), 13, 0.5, middle, (1.0, 0.95, 0.88))
    light((0.9, 0.5, 0.5), 6, 0.5, middle, (0.85, 0.92, 1.0))
    light((0.2, -1.0, 0.8), 14, 0.4, middle)
    light((0.0, 1.2, 0.15), 3, 0.8, middle)


def studio_views(obj, out, stem, views, width=1280):
    scene, camera = stage()
    lights(obj.matrix_world @ (sum((Vector(c) for c in obj.bound_box), Vector()) / 8))
    floor = bpy.data.meshes.new("floor")
    floor.from_pydata([(-4, -4, 0), (4, -4, 0), (4, 4, 0), (-4, 4, 0)], [], [(0, 1, 2, 3)])
    ground = bpy.data.objects.new("floor", floor)
    ground.location.z = min(c[2] for c in obj.bound_box)
    paint = bpy.data.materials.new("floor")
    paint.use_nodes = True
    paint.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = surfaces.linear((150, 150, 150))
    floor.materials.append(paint)
    scene.collection.objects.link(ground)
    scene.render.resolution_x, scene.render.resolution_y = width, width * 45 // 64
    for view in views:
        frame(camera, obj, VIEWS[view], 0.8)
        scene.render.filepath = f"{out}/{stem}_{view}.png"
        bpy.ops.render.render(write_still=True)


def icon(obj, number, out):
    """The shop's: cut out, on nothing, as if photographed; tools/icons in art/build.sh sets the size."""
    scene, camera = stage(0.75)
    lights(obj.matrix_world @ (sum((Vector(c) for c in obj.bound_box), Vector()) / 8))
    scene.render.film_transparent = True
    scene.render.resolution_x, scene.render.resolution_y = 1024, 512
    scene.view_settings.look = "AgX - Medium High Contrast"
    frame(camera, obj, (-0.72, 0.8, 0.36), 0.94)
    scene.render.filepath = f"{out}/icon_{number}.png"
    bpy.ops.render.render(write_still=True)


def main(work, kind, names):
    order = [*devices.OBJECTS]
    for name in names:
        bpy.ops.wm.open_mainfile(filepath=f"{work}/{name}.blend")
        bake.gpu()
        obj = bpy.data.objects[name]
        if kind == "icon":
            if name.startswith(("sight", "module")):
                # On the one foot that brings a rail.
                obj = export.pick(obj, lambda part: part not in (export.LOW, export.HIGH, export.WOOD, export.TUBE))
                bpy.data.objects[name].hide_render = True
            icon(obj, order.index(name) if order.index(name) < 7 else name, work)
        else:
            studio_views(obj, work, name, VIEWS)


if __name__ == "__main__":
    arguments = sys.argv[sys.argv.index("--") + 1:]
    main(arguments[0], arguments[1], arguments[2:])
