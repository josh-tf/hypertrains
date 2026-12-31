"""Pictures of the trains, platforms and stations with our parts, in the game's materials. Headless Blender 4.3:

    blender -b --factory-startup --python scripts/render-looks.py -- <out dir> <look|clear|icon> <kind (tiers.py), Console or Railcar> <tier> [size]

look: finished renders to check by eye. clear: one view on nothing, for make-banner.mjs. icon: the build menu picture, by the icon lab's one camera
(../tools/icon-lab), with the tier's badge, at 512 and 256 px. Reads assets/*.obj (make-models.py) and the game's files (vanilla/).
"""
import math
import subprocess
import sys
from pathlib import Path

import bpy
from mathutils import Matrix

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent / "tools/blender-parts"))
sys.path.insert(0, str(ROOT / "scripts"))
from icons import shoot  # noqa: E402
from parts import *  # noqa: E402,F403
from tiers import TIERS  # noqa: E402

SHARED = ROOT / "vanilla/Exports/FactoryGame/Content/FactoryGame"
VANILLA = SHARED / "Buildable"
if not list(SHARED.glob("-Shared/Texture*")):
    SHARED = ROOT.parent / "hypermachines/vanilla/Exports/FactoryGame/Content/FactoryGame"
TRAIN, STATION = "Vehicle/Train/", "Factory/Train/Station/Mesh/"
MESHES = {"HyperLocomotive": [(TRAIN + "Locomotive/Mesh/SK_Locomotive", 0)], "HyperFreightCar": [(TRAIN + "Wagon/Mesh/SK_Freight_Wagon", 0), (TRAIN + "Wagon/Mesh/SM_Freight_Cargo", 0)],
          "HyperFreightPlatform": [(STATION + "SM_DockingPlatform_01", 0)], "HyperFluidPlatform": [(STATION + "SM_DockingPlatform_02", 0)], "HyperTrainStation": [(STATION + "SM_Trainstation_01", 0)], "Console": [],
          "Railcar": [(TRAIN + "Wagon/Mesh/SK_Freight_Wagon", 0)]}
VIEWS = {"HyperLocomotive": ((1, -.62, .42), (-1, .8, .55)), "HyperFreightCar": ((1, -.62, .42), (-1, .8, .55)), "Railcar": ((1, -.8, .26), (-1, -.4, .3)), "Console": ((.55, -1, .75), (-.7, .9, .5))}


def sheet(name, folder, colour, mask, paint):
    """A train texture set. paint: how the mask's channel says where the primary colour goes, or None."""
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    nodes, links = material.node_tree.nodes, material.node_tree.links
    shader = nodes["Principled BSDF"]
    base, surface = nodes.new("ShaderNodeTexImage"), nodes.new("ShaderNodeTexImage")
    base.image = bpy.data.images.load(str(VANILLA / folder / (colour + ".png")))
    surface.image = bpy.data.images.load(str(VANILLA / folder / (mask + ".png")))
    surface.image.colorspace_settings.name = "Non-Color"
    split = nodes.new("ShaderNodeSeparateColor")
    links.new(surface.outputs[0], split.inputs[0])
    links.new(split.outputs[0], shader.inputs["Metallic"])
    links.new(split.outputs[1], shader.inputs["Roughness"])
    out = base.outputs[0]
    if paint:  # near-white is paint
        bright, mix = nodes.new("ShaderNodeMath"), nodes.new("ShaderNodeMix")
        bright.operation, bright.inputs[1].default_value = "GREATER_THAN", .55
        mix.data_type, mix.blend_type = "RGBA", "MULTIPLY"
        links.new(base.outputs[0], bright.inputs[0])
        links.new(bright.outputs[0], mix.inputs[0])
        links.new(out, mix.inputs[6])
        mix.inputs[7].default_value = (*PAINT[0], 1)
        out = mix.outputs[2]
    links.new(out, shader.inputs["Base Color"])
    return material


out, mode, kind, tier, size = (sys.argv[sys.argv.index("--") + 1:] + ["1000"])[:5]
bpy.ops.wm.read_factory_settings(use_empty=True)
game = []
for path, drop in MESHES[kind]:
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(VANILLA / (path + ".glb")))
    for obj in set(bpy.data.objects) - before:
        if obj.type != "MESH":
            continue
        if not obj.name.startswith("S"):
            bpy.data.objects.remove(obj)  # the importer's bone marker
            continue
        obj.parent = None
        obj.matrix_world = Matrix.Translation((0, 0, drop)) @ Matrix.Scale(100, 4)
        game.append(obj)
own = {}
for obj in game:
    for i, slot in enumerate(obj.material_slots):
        own[obj, i] = slot.material.name if slot.material else ""
colour = linear(TIER_COLOURS[0 if kind in ("Console", "Railcar") else TIERS.index(tier)])
game_look(game, [], colour, SHARED)
special = {"MI_Train": lambda: sheet("train", TRAIN + "Locomotive/Textures", "T_TrainEngine_BC", "T_TrainEngine_Ref", False),
           "MI_Freight_Cargo": lambda: sheet("cargo", TRAIN + "Textures", "TX_FreightCargo_BC", "TX_FreightCargo_Refl", True)}
for (obj, i), name in own.items():
    if name.split(".")[0] in special:
        obj.material_slots[i].material = bpy.data.materials.get({"MI_Train": "train", "MI_Freight_Cargo": "cargo"}[name.split(".")[0]]) or special[name.split(".")[0]]()
light, factory = bpy.data.materials["glow_look"], bpy.data.materials["factory_look"]
glass = bpy.data.materials.new("glass_look")
glass.use_nodes = True
glass.surface_render_method = "BLENDED"
for name, value in (("Base Color", (.02, .035, .045, 1)), ("Roughness", .05), ("Alpha", .38)):
    glass.node_tree.nodes["Principled BSDF"].inputs[name].default_value = value
bpy.ops.wm.obj_import(filepath=str(ROOT / "assets" / ("SM_HyperTrainConsole.obj" if kind == "Console" else "SM_HyperRailcar.obj" if kind == "Railcar" else "SM_%s%s.obj" % (kind, tier))), forward_axis="Y", up_axis="Z")
for obj in bpy.context.selected_objects:
    for slot in obj.material_slots:
        slot.material = light if slot.material.name.startswith("light") else glass if slot.material.name.startswith("glass") else bpy.data.materials["decal_look"] if slot.material.name.startswith("decal") else factory
    if kind == "Console":  # the factory sheet's lamps, which the kit's look leaves dark
        uv = obj.data.uv_layers[0].data
        for name, colour_ in (("amber", (1, .45, .02)), ("in", (1, .14, 0)), ("out", (0, 1, .4))):
            obj.data.materials.append(game_material(name + "_look", glow=colour_))
            u0, v0, u1, v1 = CELLS[name]
            for face in obj.data.polygons:
                at = [uv[i].uv for i in face.loop_indices]
                if obj.data.materials[face.material_index] == factory and all(u0 - .01 <= p.x <= u1 + .01 and v0 - .01 <= p.y <= v1 + .01 for p in at):
                    face.material_index = len(obj.data.materials) - 1
bpy.context.view_layer.update()
name = "HyperTrainConsole" if kind == "Console" else "HyperRailcar" if kind == "Railcar" else kind + tier
parts = [o for o in bpy.data.objects if o.type == "MESH"]
if mode == "icon":
    turn = {"HyperLocomotive": -90, "HyperFreightCar": -90, "Railcar": -90, "Console": 0}.get(kind, 90)
    for obj in parts:
        obj.matrix_world = Matrix.Rotation(math.radians(turn), 4, "Z") @ obj.matrix_world
    big = Path(out) / ("T_%s_512.png" % name)
    shoot(parts, {512: big}, samples=int(size) if size != "1000" else 192)
    if kind not in ("Console", "Railcar"):  # the badge every tiered Hyper mod's icons wear, in the tier's colour
        label = "FLUX" if tier == "Flux" else tier.replace("Mk", "Mk.")
        width = round((.085 * len(label) + .06) * 512)
        right, low = 502, 502
        subprocess.run(["magick", big, "-fill", "#262629", "-draw", "rectangle %d,%d %d,%d" % (right - width - 10, low - 92, right, low),
                        "-fill", "rgb(%d,%d,%d)" % TIER_COLOURS[TIERS.index(tier)], "-draw", "rectangle %d,%d %d,%d" % (right - width - 5, low - 87, right - 5, low - 5),
                        "-font", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "-pointsize", "62", "-fill", "#18181a", "-gravity", "Center",
                        "-annotate", "+%d+%d" % (right - 5 - width / 2 - 256, low - 46 - 256), label, big], check=True)
    subprocess.run(["magick", big, "-resize", "256x256", str(big).replace("_512", "_256")], check=True)
else:
    views = VIEWS.get(kind, ((.62, -1, .55), (-.9, .9, .6)))
    render_look(str(Path(out) / name), views[:1] if mode == "clear" else views, int(size), None, 1.2 if kind in ("HyperLocomotive", "HyperFreightCar", "Railcar") else 1.45, clear=mode == "clear")
