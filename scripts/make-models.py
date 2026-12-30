"""Builds the parts Hypertrains bolts onto the game's train models, one mesh per kind and tier, and the Train Console. Headless Blender 4.3:

    blender -b --factory-startup --python scripts/make-models.py -- [preview dir or -] [name ...]     name: a tier, a kind (tiers.py) or Console

Output: assets/SM_<kind><tier>.obj, assets/SM_HyperTrainConsole.obj (imported by make-assets.py), assets/T_HypertrainsLight*.png and assets/bounds/,
all committed, so a build needs none of this. It needs the shared parts kit (../tools/blender-parts) and the game's files
(tools/asset-export/export.sh hypertrains/vanilla Buildable/Factory/Train Buildable/Vehicle/Train; Coffee Stain's, kept out of git).

Places measured with tools/model-survey (cm, the game's meshes as Blender imports them; trains run along x, the front at +x):
locomotive x +-814, chassis deck z 300 out to y +-290, roof units x -190..390 to z 720, engine house x -680..-210 to z 710 and y +-150, nose x 700.
freight car deck z 320, x +-705, y +-248, stakes at x +-471 and +-221 to z 472; its cargo fills |x| < 670, |y| < 210, z 254..711 and is lifted
straight up, so nothing goes over it. Platforms and stations: train along x through y -400..400, decks z 100, gantry columns near y +-1370, belts at y -1700.
"""
import json
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parent / "tools/blender-parts"))
sys.path.insert(0, str(ROOT / "scripts"))
from parts import *  # noqa: E402,F403
from tiers import KINDS, TIERS  # noqa: E402

VANILLA = ROOT / "vanilla/Exports/FactoryGame/Content/FactoryGame/Buildable"
MESH = {"HyperLocomotive": "Vehicle/Train/Locomotive/Mesh/SK_Locomotive", "HyperFreightCar": "Vehicle/Train/Wagon/Mesh/SK_Freight_Wagon",
        "HyperFreightPlatform": "Factory/Train/Station/Mesh/SM_DockingPlatform_01", "HyperFluidPlatform": "Factory/Train/Station/Mesh/SM_DockingPlatform_02",
        "HyperTrainStation": "Factory/Train/Station/Mesh/SM_Trainstation_01"}
# The game's own outline, but a train's parts may stand a little higher: it passes under every platform and signal with metres to spare.
LIMITS = {"HyperLocomotive": ((-814, -345, 0), (814, 345, 790)), "HyperFreightCar": ((-745, -285, 0), (745, 285, 790)),
          "HyperFreightPlatform": ((-800, -1720, 0), (800, 1700, 2110)), "HyperFluidPlatform": ((-800, -1720, 0), (800, 1700, 2110)),
          "HyperTrainStation": ((-945, -1720, 0), (815, 1700, 2180)), "HyperTrainConsole": ((-155, -65, 0), (155, 65, 135))}
FLUX = 7
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"


def cast(start, direction):
    hit, where, normal, *_ = bpy.context.scene.ray_cast(bpy.context.view_layer.depsgraph, Vector(start), Vector(direction))
    if not hit:
        raise RuntimeError("Nothing of the game's there: from %s towards %s" % (start, direction))
    return where


def side(x, z, s):
    """How far out the skin is at (x, z), seen from the side s."""
    return cast((x, s * 3000, z), (0, -s, 0)).y


def strip(a, b, normal, width=14, depth=8, cell="glow"):
    """A lit strip from a to b on a surface that faces normal, in a steel tray."""
    a, b, n = Vector(a), Vector(b), Vector(normal).normalized()
    along = (b - a).normalized()
    frame = Matrix((along, n.cross(along), n)).transposed().to_4x4()
    for size, lift, c in (((((b - a).length + 10), width + 10, depth * .7), depth * .25, "steel"), (((b - a).length, width, depth), depth * .5, cell)):
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1, matrix=Matrix.Translation((a + b) / 2 + n * lift) @ frame @ Matrix.Diagonal((*size, 1)))
        add(bm, c, bevel=1)


def plate(at, normal, tier, height=70):
    """The tier, in lit letters on a steel plate: a mark to read, for whom the colour says nothing."""
    label = "FLUX" if tier == FLUX else "MK.%d" % tier
    n = Vector(normal).normalized()
    right = Vector((0, 0, 1)).cross(n).normalized()
    up = n.cross(right)
    frame = Matrix.Translation(at) @ Matrix((right, up, n)).transposed().to_4x4()
    bpy.ops.object.text_add()
    text = bpy.context.object
    text.data.body, text.data.font = label, bpy.data.fonts.load(FONT, check_existing=True)
    text.data.size, text.data.align_x, text.data.align_y, text.data.extrude, text.data.resolution_u = height * .8, "CENTER", "CENTER", 2, 3
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(text.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    width = text.dimensions.x
    bpy.data.objects.remove(text)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.transform(bm, matrix=frame @ Matrix.Translation((0, 0, 9)), verts=bm.verts)
    add(bm, "glow")
    for size, lift, cell in (((width + 34, height + 14, 8), 0, "steel"), ((width + 22, height + 2, 4), 5, "rubber")):
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1, matrix=frame @ Matrix.Translation((0, 0, lift)) @ Matrix.Diagonal((*size, 1)))
        add(bm, cell, bevel=1.5)
    return width + 34


def pod(tail, y, z, r, length):
    """A thruster lying along x, its nozzle at tail, facing back."""
    for profile, cell in (([(r * .62, 2), (r * .84, 0), (r, 26), (r, 34), (r * .62, 34)], "steel"), ([(0, 12), (r * .62, 12), (r * .62, 16), (0, 16)], "glow"),
                          ([(0, 34), (r * .92, 34), (r * .92, length - r), (r * .7, length - r * .35), (r * .3, length), (0, length)], "primary"),
                          ([(r * .8, 52), (r + 1, 52), (r + 1, 62), (r * .8, 62)], "glow"), ([(r * .8, 47), (r + 3, 47), (r + 3, 52), (r * .8, 52)], "steel"),
                          ([(r * .8, 62), (r + 3, 62), (r + 3, 67), (r * .8, 67)], "steel")):
        lathe(0, 0, profile, cell, 20).matrix_world = Matrix.Translation((tail, y, z)) @ Matrix.Rotation(math.radians(90), 4, "Y")


def locomotive(tier, game):
    for s in (-1, 1):
        # Every tier: its name on the side below the roof, and a light along the edge of the chassis.
        y = max(abs(side(x, 560, s)) for x in (-90, 0, 90)) + 5
        plate((60, s * y, 560), (0, s, 0), tier, 80)
        for x0, x1, y in ((190, 680, 290), (-640, -200, 170)):  # behind the ladder on the one side
            strip((x0, s * y, 270), (x1, s * y, 270), (0, s, 0), 14)
        if tier >= 2:  # the sides of the roof units
            y = max(abs(side(x, 655, s)) for x in (-150, 100, 350)) + 1
            strip((-180, s * y, 655), (380, s * y, 655), (0, s, 0), 14)
        if tier >= 3:  # up the nose, beside the lamps
            points = [cast((3000, s * 190, z), (-1, 0, 0)) for z in (325, 395)]
            x = max(p.x for p in points) + 1
            strip((x, s * 190, 325), (x, s * 190, 395), (1, 0, 0), 16)
        if tier >= 4:  # boosters on the engine house
            z = max(ground(x, s * 90, 1500) for x in (-640, -450, -260))
            pod(-690, s * 92, z + 34, 34, 190 if tier < 6 else 250)
            box((-600, s * 92, z + 4), (90, 40, 16), "steel", 2)
        if tier >= 5:  # and at its flanks
            y = max(abs(side(x, 640, s)) for x in (-600, -500, -400)) + 26
            pod(-700, s * (y + 4), 655, 28, 260)
            box((-560, s * (y - 14), 655), (110, 40, 14), "steel", 2)
        if tier >= 6:  # a fin on each roof unit
            z = max(ground(x, s * 150, 1500) for x in (200, 300))
            for size, cell, lift in (((190, 10, 44), "primary", 20), ((180, 5, 8), "glow", 45)):
                box((250, s * 150, z + lift), size, cell, 1.5)
    if tier >= 3:  # a brow over the windows
        x = max(cast((3000, y, 665), (-1, 0, 0)).x for y in (-120, 0, 120)) + 1
        strip((x, -125, 665), (x, 125, 665), (1, 0, 0), 14)
    if tier >= 2:
        beacon(-250, 0, ground(-250, 0, 1500), 15, 60)
    if tier == FLUX:  # a light right along the back
        z = max(ground(x, 0, 1500) for x in (-650, -500, -330)) + 1
        strip((-670, 0, z), (-300, 0, z), (0, 0, 1), 26)


def freight_car(tier, game):
    stakes = (-471, -221, 221, 471)
    for s in (-1, 1):
        edge = max(abs(side(x, 300, s)) for x in (-650, -370, 0, 330, 600)) + 1
        plate((-20, s * (abs(side(-20, 245, s)) + 5), 245), (0, s, 0), tier, 62)
        for x0, x1 in (((-690, -495), (495, 690)) if tier == 1 else ((-690, -495), (-445, -245), (-130, 130), (245, 445), (495, 690))):
            strip((x0, s * edge, 305), (x1, s * edge, 305), (0, s, 0), 12, 7)
        for e in (-1, 1):
            if tier >= 2:  # corner posts, clear of the cargo's ends
                top = {2: 430, 3: 520}.get(tier, 640)
                column(e * 692, s * 226, ground(e * 692, s * 226, 1500), top, 11, 1 + tier // 3)
                if tier >= 5:
                    beacon(e * 692, s * 226, top, 12, 50)
            if tier >= 6:  # lit lengths on the stakes' feet
                for x in stakes:
                    y = abs(side(x, 400, s)) + 1
                    strip((x, s * y, 345), (x, s * y, 455), (0, s, 0), 9, 6)
        if tier >= 5:  # canisters under the deck, between the wheels
            tank(190, 34, Matrix.Translation((-115, s * 215, 150)) @ Matrix.Rotation(math.radians(90), 4, "Y"), "primary", 1)
    if tier >= 4:  # a bar across each end
        for e in (-1, 1):
            box((e * 692, 0, 622), (16, 440, 22), "steel", 2)
            strip((e * 700, -200, 622), (e * 700, 200, 622), (e, 0, 0), 12, 6)
            if tier == FLUX:
                box((e * 692, 0, 500), (14, 440, 16), "steel", 2)
                strip((e * 699, -200, 500), (e * 699, 200, 500), (e, 0, 0), 9, 6)


def deck_edges(tier, z=100):
    """Lights along both platform edges, longer each tier."""
    reach = 330 + 62 * tier
    for s in (-1, 1):
        y = s * 640  # on the flat, back from the slope down to the track
        strip((-reach, y, ground(reach - 20, y, 300) + 1), (reach, y, ground(reach - 20, y, 300) + 1), (0, 0, 1), 22, 14)


def platform(tier, game):
    for s in (-1, 1):
        gantry = lambda x, y: abs(x) < 330 and s * y > 1200
        for z, t in ((1640, 1), (1080, 4)):  # bands round the gantry's columns
            if tier >= t:
                hug(section(game, z, gantry), z, 26 if z > 1500 else 20)
        beam = max(abs(cast((s * 3000, y, 1850), (-s, 0, 0)).x) for y in (-600, 0, 600)) + 1
        plate((s * (beam + 5), 0, 1880), (s, 0, 0), tier, 190)
        if tier >= 3:  # along the beam
            for a, b in ((-1050, -420), (420, 1050)):
                strip((s * beam, a, 1760), (s * beam, b, 1760), (s, 0, 0), 20, 15)
        if tier >= 5:
            for x in (-150, 110):
                beacon(x, s * 1000, ground(x, s * 1000, 2500), 18, 80)
        if tier == FLUX:
            for a, b in ((-1050, -420), (420, 1050)):
                strip((s * beam, a, 1960), (s * beam, b, 1960), (s, 0, 0), 12, 15)
    if tier >= 2:
        deck_edges(tier)
    if tier >= 6:  # beacons on the corners of the decks
        for x in (-755, 755):
            for y in (-640, 640):
                beacon(x, y, ground(x, y, 300), 18, 90)


def station(tier, game):
    for s in (-1, 1):
        pillar = lambda x, y: -150 < x < 560 and s * y > 1150
        for z, t in ((1480, 1), (980, 4)):
            if tier >= t:
                hug(section(game, z, pillar), z, 26 if z > 1200 else 20)
        plate((195, s * (abs(side(195, 690, s)) + 5), 690), (0, s, 0), tier, 120)
        if tier >= 5:
            beacon(330, s * 700, ground(330, s * 700, 2600), 22, 90)
        if tier >= 6:
            for x in (-755, 755):
                beacon(x, s * 640, ground(x, s * 640, 300), 18, 90)
    rear = max(cast((3000, y, 1960), (-1, 0, 0)).x for y in (-800, 0, 800))
    plate((rear + 5, 0, 1985), (1, 0, 0), tier, 110)
    if tier >= 2:
        deck_edges(tier)
    if tier >= 3:  # over the arch at the front
        arch = [cast((-3000, y, 1850), (1, 0, 0)) for y in range(-1300, 1301, 100)]
        for z, t in ((1850, 3), (1800, FLUX)):
            for a, b in zip(arch, arch[1:]):
                if tier >= t and abs(a.x - b.x) < 110:
                    a2, b2 = Vector((a.x, a.y, z)), Vector((b.x, b.y, z))
                    strip(a2, b2, Vector((-(b2 - a2).y, (b2 - a2).x, 0)), 18 if t == 3 else 9, 15)


def console():
    """A dispatcher's desk, 3 m wide, its user at -y: a sloped panel with the network on it, three screens, keys and two levers."""
    slope = math.radians(22)
    frame = Matrix.Translation((0, -8, 91)) @ Matrix.Rotation(slope, 4, "X")

    def on(at, size, cell, bevel=1.0):
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1, matrix=frame @ Matrix.Translation(at) @ Matrix.Diagonal((*size, 1)))
        add(bm, cell, bevel=min(bevel, min(size) * .25))
    for x in (-126, 126):  # legs
        box((x, 6, 36), (36, 92, 72), "primary", 3)
        box((x, 6, 4), (44, 108, 8), "steel", 2)
        box((x, -41, 40), (24, 3, 46), "rubber", 1)
        box((x, -43, 58), (18, 3, 5), "glow", .5)
    box((0, 34, 44), (218, 14, 60), "secondary", 2)
    for x in (-66, 0, 66):
        box((x, 26, 44), (52, 4, 40), "grey", 1)
    box((0, 26, 82), (296, 62, 20), "secondary", 3)
    box((0, 53, 98), (296, 8, 30), "primary", 2)
    on((0, 0, 0), (296, 104, 12), "primary", 3)
    on((0, 0, 6), (284, 94, 4), "steel", 1)
    # The network: a double line with stations, a branch and a loop.
    on((0, 14, 8), (150, 54, 3), "rubber", 1)
    for at, size in (((0, 24, 10), (132, 2.4, 2)), ((-22, 6, 10), (88, 2.4, 2)), ((-66, 15, 10), (2.4, 20, 2)), ((22, 15, 10), (2.4, 20, 2)), ((44, 10, 10), (2.4, 30, 2)), ((54, -4, 10), (22, 2.4, 2))):
        on(at, size, "glow", .3)
    for x, y in ((-48, 24), (0, 24), (62, 24), (-40, 6), (4, 6), (64, -4)):
        on((x, y, 11), (8, 8, 3), "amber", .5)
    for x in (-108, 108):  # a screen each side
        on((x, 14, 9), (56, 54, 5), "rubber", 1.5)
        for i in range(5):
            on((x - 4 + (i % 2) * 5, 32 - i * 9, 12), (36 - (i % 2) * 10, 3, 1), "glow", .2)
            on((x + 21, 32 - i * 9, 12), (5, 3, 1), "amber" if i == 2 else "glow", .2)
    for i in range(12):  # keys
        for row in range(2):
            on((-66 + i * 12, -24 - row * 11, 10), (8, 7, 5), "glow" if (i + row * 5) % 7 == 0 else "grey", .8)
    for x in (-118, -98):  # levers
        on((x, -28, 9), (10, 30, 3), "rubber", .5)
        on((x, -30, 19), (3, 3, 22), "chrome", .5)
        on((x, -30, 30), (9, 9, 9), "amber", 2)
    for x in (100, 122):
        on((x, -28, 10), (13, 13, 6), "in" if x == 100 else "out", 2)
    box((0, -47, 69), (270, 2.5, 4), "glow", .5)


BUILD = {"HyperLocomotive": locomotive, "HyperFreightCar": freight_car, "HyperFreightPlatform": platform, "HyperFluidPlatform": platform, "HyperTrainStation": station}


def finish(name, objects, limits):
    settle(objects)
    low, high = export(ROOT / "assets" / ("SM_%s.obj" % name), objects)
    if any(a < b for a, b in zip(low, limits[0])) or any(a > b for a, b in zip(high, limits[1])):
        raise RuntimeError("%s sticks out: %s %s" % (name, low, high))
    (ROOT / "assets/bounds" / (name + ".json")).write_text(json.dumps([[round(v, 1) for v in low], [round(v, 1) for v in high]]) + "\n")


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    previews, only = Path(args[0]) if args and args[0] != "-" else None, args[1:]
    (ROOT / "assets/bounds").mkdir(parents=True, exist_ok=True)
    light_textures(ROOT / "assets", "T_HypertrainsLight", TIERS)
    views = {"HyperLocomotive": ((1, -.5, .3), (-1, .8, .6)), "HyperFreightCar": ((1, -.8, .5), (-1, .8, .6))}
    for kind in KINDS:
        for tier, name in enumerate(TIERS, 1):
            if only and not {kind, name} & set(only) or any(k in only for k in KINDS) and kind not in only or any(t in only for t in TIERS) and name not in only:
                continue
            bpy.ops.wm.read_factory_settings(use_empty=True)
            game = import_game_mesh(VANILLA / (MESH[kind] + ".glb"))
            game = [o for o in game if o.name.startswith("S") or bpy.data.objects.remove(o)]  # not the importer's bone marker
            BUILD[kind](tier, game)
            finish(kind + name, [o for o in bpy.data.objects if o.type == "MESH" and o not in game], LIMITS[kind])
            if previews:
                shade_ours(linear(TIER_COLOURS[tier - 1]))
                preview(previews / (kind + name), views.get(kind, ((1, -.8, .5), (-1, .8, .6))), distance=1.25)
    if not only or "Console" in only:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        console()
        finish("HyperTrainConsole", [o for o in bpy.data.objects if o.type == "MESH"], LIMITS["HyperTrainConsole"])
        if previews:
            shade_ours(linear(TIER_COLOURS[0]))
            preview(previews / "Console", ((.5, -1, .9), (-.7, .8, .5)), distance=1.1)


if __name__ == "__main__":
    main()
