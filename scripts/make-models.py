"""Builds the parts Hypertrains bolts onto the game's train models, one mesh per kind and tier, and the Train Console. Headless Blender 4.3:

    blender -b --factory-startup --python scripts/make-models.py -- [preview dir or -] [name ...]     name: a tier, a kind (tiers.py), Console or Railcar

Output: assets/SM_<kind><tier>.obj, assets/SM_HyperTrainConsole.obj, assets/SM_HyperRailcar.obj (railcar.py; imported by make-assets.py), assets/T_HypertrainsLight*.png and assets/bounds/,
all committed, so a build needs none of this. It needs the shared parts kit (../tools/blender-parts) and the game's files
(tools/asset-export/export.sh hypertrains/vanilla Buildable/Factory/Train Buildable/Vehicle/Train; Coffee Stain's, kept out of git).

Places measured with tools/model-survey (cm, the game's meshes as Blender imports them; trains run along x, the front at +x):
locomotive x +-814, chassis deck z 300 out to y +-290, painted stripe along the side z 440..474, roof units x -190..390 to z 720, engine house x -680..-210 to z 710 and y +-150, nose x 700.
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
          "HyperTrainStation": ((-945, -1720, 0), (815, 1700, 2180)), "HyperTrainConsole": ((-150, -60, 0), (150, 60, 117)),
          "HyperRailcar": ((-800, -290, 190), (800, 290, 720))}
FLUX = 7
WING = math.radians(26)  # how far the console's wings turn in; make-assets.py's collision boxes follow
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"


def surface(start, direction):
    """Where the game's skin is from start along direction, and which way it faces there."""
    hit, where, normal, *_ = bpy.context.scene.ray_cast(bpy.context.view_layer.depsgraph, Vector(start), Vector(direction))
    if not hit:
        raise RuntimeError("Nothing of the game's there: from %s towards %s" % (start, direction))
    return where, normal.normalized() * (-1 if normal.dot(Vector(direction)) > 0 else 1)


def flank(x, z, s):
    """The skin at (x, z) seen from the side s: the point and its normal."""
    return surface((x, s * 3000, z), (0, -s, 0))


def seat(x, z, s, width, height):
    """Where a plate that size sits on the flank at (x, z): over ribs and grooves, not in them."""
    hits = [flank(x + width * i / 8, z + height * j / 8, s) for i in range(-4, 5) for j in range(-4, 5)]
    n = sum((h[1] for h in hits if abs(h[1].y) > .9), Vector()).normalized()
    middle = Vector((x, hits[40][0].y, z))
    return middle + n * max(0, max((h[0] - middle).dot(n) for h in hits)), n


def facing(at, normal):
    """A frame on a surface: x to the right and y up for who looks at it, z out of it."""
    n = Vector(normal).normalized()
    right = Vector((0, 0, 1)).cross(n)
    right = right.normalized() if right.length > .01 else Vector((1, 0, 0))
    return Matrix.Translation(at) @ Matrix((right, n.cross(right), n)).transposed().to_4x4()


def cut(width, height, corner, x=0, y=0):
    """A rectangle round (x, y) with its corners cut off, as the game's own panels have."""
    w, h, c = width / 2, height / 2, corner
    return [(x + a, y + b) for a, b in ((-w, c - h), (c - w, -h), (w - c, -h), (w, c - h), (w, h - c), (w - c, h), (c - w, h), (-w, h - c))]


def slab(frame, points, low, high, cell, bevel=1.0, hole=None):
    """An outline in the frame's x and y, pushed from low to high along its z. hole: an inner outline with as many points."""
    bm, n = bmesh.new(), len(points)
    ends = [[bm.verts.new(frame @ Vector((*p, z))) for p in points] for z in (low, high)]
    if hole:
        ends += [[bm.verts.new(frame @ Vector((*p, z))) for p in hole] for z in (high, low)]
        for a, b in zip(ends, ends[1:] + ends[:1]):
            for i in range(n):
                bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    else:
        loft_faces(bm, ends)
    return add(bm, cell, bevel=bevel)


def loft_faces(bm, rings):
    n = len(rings[0])
    for a, b in zip(rings, rings[1:]):
        for i in range(n):
            bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])


def loft(sections, cell, bevel=2.0):
    """A solid through outlines with as many points each, given in 3D."""
    bm = bmesh.new()
    loft_faces(bm, [[bm.verts.new(p) for p in points] for points in sections])
    return add(bm, cell, bevel=bevel)


def inlay(path, width=8, rise=5, tip=12):
    """A light let into a low steel rail that runs along path [(point, normal), ...] and dies away into the skin at both ends."""
    path = [(Vector(p), Vector(n).normalized()) for p, n in path]
    alongs = [((path[min(i + 1, len(path) - 1)][0]) - path[max(i - 1, 0)][0]).normalized() for i in range(len(path))]
    w, o = width / 2, width / 2 + 5

    def across(i, points, shift=0.0):
        (p, n), t = path[i], alongs[i]
        side_ = n.cross(t).normalized()
        return [p + t * shift + side_ * a + n * b for a, b in points]
    rail = [(-o, -3), (-o + 2.5, rise), (-w, rise), (-w, rise - 3), (w, rise - 3), (w, rise), (o - 2.5, rise), (o, -3)]
    loft([across(i, rail) for i in range(len(path))], "steel", 0)
    loft([across(i, [(-w, rise - 4), (-w, rise - 1.4), (w, rise - 1.4), (w, rise - 4)]) for i in range(len(path))], "glow", 0)
    full, thin = [(-o, -3), (-o + 2.5, rise), (o - 2.5, rise), (o, -3)], [(-w, -3), (-w + 1, .3), (w - 1, .3), (w, -3)]
    for i, d in ((0, -1), (len(path) - 1, 1)):
        loft([across(i, full), across(i, full, d * 3), across(i, thin, d * tip)], "steel", 0)


def letters(frame, words, size, cell="glow", depth=1.5, align="CENTER"):
    """Words standing depth out of the frame's plane. Returns how wide they are."""
    bpy.ops.object.text_add()
    text = bpy.context.object
    text.data.body, text.data.font = words, bpy.data.fonts.load(FONT, check_existing=True)
    text.data.size, text.data.align_x, text.data.align_y, text.data.extrude, text.data.resolution_u = size, align, "CENTER", depth / 2, 2
    bpy.context.view_layer.update()
    mesh, width = bpy.data.meshes.new_from_object(text.evaluated_get(bpy.context.evaluated_depsgraph_get())), text.dimensions.x
    bpy.data.objects.remove(text)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.transform(bm, matrix=frame @ Matrix.Translation((0, 0, depth / 2)), verts=bm.verts)
    add(bm, cell)
    return width


def bolt(frame, x, y, z, radius=2.4):
    for obj in (lathe(0, 0, [(0, -1), (radius * 1.5, -1), (radius * 1.5, .4), (0, .4)], "steel", 10, False),
                lathe(0, 0, [(0, 0), (radius, 0), (radius, 1.8), (0, 1.8)], "chrome", 6, False)):
        obj.data.transform(frame @ Matrix.Translation((x, y, z)))


def badge(at, normal, tier, height=70):
    """The tier, in lit letters sunk into a cut-cornered plate: a mark to read, for whom the colour says nothing."""
    frame, k = facing(at, normal), height / 70
    width = letters(frame @ Matrix.Translation((0, 0, 3)), "FLUX" if tier == FLUX else "MK.%d" % tier, height * .56) + 34 * k
    outer, inner = cut(width + 16 * k, height, 14 * k), cut(width, height - 16 * k, 9 * k)
    slab(frame, outer, -4, 7, "secondary", 1.5, inner)
    slab(frame, inner, -4, 3, "rubber", 0)
    for s in (-1, 1):
        bolt(frame, s * (width / 2 + 4 * k), 0, 7, 1.7 * k)
    return width


def pack(at, normal, width, height, cells):
    """A power pack let into a panel: cells glowing at the bottom of a cut-cornered frame."""
    frame = facing(at, normal)
    inner = cut(width - 12, height - 12, 5)
    slab(frame, cut(width, height, 10), -4, 8, "secondary", 1.5, inner)
    slab(frame, inner, -4, 2, "rubber", 0)
    step = (width - 20) / cells
    for i in range(cells):
        slab(frame, cut(step - 7, height - 22, 2.5, (i + .5 - cells / 2) * step), 1, 5, "glow", .6)


def nozzle(tail, y, z, r):
    """An exhaust facing back (-x): a flared steel lip with its light deep inside, behind two vanes."""
    for profile, cell in (([(r * .72, 1), (r * .86, 0), (r, 8), (r, 38), (r * .72, 38)], "steel"), ([(0, 13), (r * .72, 13), (r * .72, 17), (0, 17)], "glow"),
                          ([(r * .95, 18), (r + 2.5, 18), (r + 2.5, 24), (r * .95, 24)], "chrome")):
        lathe(0, 0, profile, cell, 20).matrix_world = Matrix.Translation((tail, y, z)) @ Matrix.Rotation(math.radians(90), 4, "Y")
    for size in ((6, r * 1.46, 3), (6, 3, r * 1.46)):
        box((tail + 7, y, z), size, "steel", .5)


def collar(shape, z, height=16):
    """A clamp round a column, its light sunk between two chamfered lips."""
    h = height / 2
    outline_ring(shape, z - h, z + h, "glow", -1, 6)
    for a, b in ((-h - 13, -h), (h, h + 13)):
        bm = bmesh.new()
        heights = (a, a + 7, b, b) if a < 0 else (a, a, b - 7, b)
        rings = [[bm.verts.new((x, y, z + up)) for x, y in loop] for loop, up in zip([grow(shape, -1), grow(shape, 9), grow(shape, 9)] + [grow(shape, -1)], heights)]
        n = len(shape)
        for p, q in zip(rings, rings[1:] + rings[:1]):
            for i in range(n):
                bm.faces.new((p[i], p[(i + 1) % n], q[(i + 1) % n], q[i]))
        add(bm, "secondary")


def stud(x, y, z, length=54):
    """A marker light let into the deck, low enough to walk over."""
    frame = Matrix.Translation((x, y, z))
    slab(frame, cut(length, 26, 6), -2, 3.5, "steel", 1, cut(length - 16, 11, 2.5))
    slab(frame, cut(length - 16, 11, 2.5), -2, 2.4, "glow", 0)


def locomotive(tier, game):
    for s in (-1, 1):
        # Every tier: its name on the side, clear of the FICSIT logo, and a light in the dark stripe the game paints along the side.
        badge(*flank(145, 560, s), tier, 74)
        inlay([flank(x, 457, s) for x in (-72, 322)])
        if tier >= 2:  # the rest of the stripe: past the door, and up the slope at the back
            inlay([flank(x, 457, s) for x in (476, 536)])
            inlay([flank(-126, 490, s), flank(-172, 543, s)])
        if tier >= 3:  # the groove round the chassis, and the marker lamps beside the cab's brow
            for x0, x1 in ((-660, -225), (165, 245), (515, 680)):
                inlay([flank(x0, 274, s), flank(x1, 274, s)], 7, 4)
            inlay([surface((3000, s * 130, z), (-1, 0, 0)) for z in (622, 668)], 8, 4, 6)
        if tier >= 5:  # an engine on each flank, grown out of the ledge over the coolers
            y = abs(flank(-500, 600, s)[0].y)

            def shell(x, out):
                return [(x, s * (y + d * out if d > 0 else y + d), z) for d, z in ((-34, 574), (12, 578), (27, 592), (27, 622), (6, 650), (-34, 660))]
            loft([shell(-652, .9), shell(-640, 1), shell(-450, 1), shell(-330, .1)], "primary", 2.5)
            loft([[(x, s * (y + d), z) for d, z in ((0, 588), (30, 596), (30, 606), (0, 606))] for x in (-616, -470)], "steel", 1)
            nozzle(-668, s * (y + 1), 613, 21)
        if tier >= 6:  # under each roof unit
            for x0, x1 in ((-172, -14), (22, 180), (216, 374)):
                inlay([flank(x0, 640, s), flank(x1, 640, s)], 7, 4, 8)
    if tier >= 4:  # a turbine under a cowl on the engine house
        base = min(ground(x, y, 1500) for x in (-640, -500, -340) for y in (-80, 0, 80)) - 3
        tall = 56 if tier < 6 else 66

        def cowl(x, wide, high):
            return [(x, y, base + z) for y, z in ((-wide, 0), (-wide + 4, high * .45), (-wide + 4 + high * .55, high), (wide - 4 - high * .55, high), (wide - 4, high * .45), (wide, 0))]
        loft([cowl(-664, 104, 12), cowl(-268, 104, 12)], "steel", 2)
        loft([cowl(-672, 92, tall - 4), cowl(-660, 94, tall), cowl(-430, 94, tall), cowl(-330, 88, tall * .5), cowl(-280, 82, 13)], "primary", 2.5)
        slab(Matrix.Translation((-672, 0, base)) @ Matrix(((0, 0, -1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))), cut(150, tall - 16, 10, 0, tall * .5 - 1), -2, 3, "rubber", 0)
        for y in (-38, 38):
            nozzle(-694, y, base + tall * .5 - 1, 21)
        for x in (-560, -500, -440):  # ribs over it
            loft([[(x + d, y, z + (1.5 if z > base else 0)) for _, y, z in cowl(0, 95.5, tall)] for d in (-5, 5)], "secondary", 1)
        for i in range(4):  # and its intake, in the slope at the front
            x = -416 + i * 20
            high = tall * (1 - .5 * (x + 430) / 100)
            box((x, 0, base + high), (7, 90, 3.5), "rubber", .5)
        if tier == FLUX:
            inlay([((-645, 0, base + tall), (0, 0, 1)), ((-575, 0, base + tall), (0, 0, 1))], 14, 5)
            for y in (-122, 122):
                inlay([(surface((x, y, 1500), (0, 0, -1))) for x in (-630, -240)], 7, 4)


def freight_car(tier, game):
    for s in (-1, 1):
        badge(*seat(0, 246, s, 150, 50), tier, 60)
        for x0, x1 in ((-598, -453), (-415, -272), (272, 415), (453, 598)):  # in the bays of the frame, below their hazard stripes
            inlay([flank(x0, 234, s), flank(x1, 234, s)], 8, 4, 8)
        if tier >= 2:  # along the deck's rim, between its clamps and stakes
            for x0, x1 in ((-446, -248), (-108, 108), (248, 446)):
                inlay([flank(x0, 297, s), flank(x1, 297, s)], 7, 4, 8)
        if tier >= 3:  # up the stakes, under a cap
            for x in (-471, -221, 221, 471):
                inlay([flank(x, 345, s), flank(x, 448, s)], 7, 4, 8)
                slab(Matrix.Translation((x, s * 241, 0)), cut(36, 19, 5), 462, 481, "primary", 2)
        if tier >= 5:  # a power pack in the middle of the frame
            pack(*seat(0, 186, s, 200, 30), 216, 38, 5)
    if tier >= 4:  # a guard at each end, standing on the buffers, clear of the cargo
        arch = [(-168, 326), (-168, 606), (-130, 650), (130, 650), (168, 606), (168, 326), (112, 326), (112, 584), (98, 602), (-98, 602), (-112, 584), (-112, 326)]
        for e in (-1, 1):
            outward = Matrix(((0, 0, e, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1)))
            slab(outward, arch, 690, 716, "primary", 3)
            for s in (-1, 1):
                foot = surface((e * 703, s * 140, 345), (0, 0, -1))[0].z
                slab(Matrix.Translation((e * 704, s * 138, foot)), cut(42, 74, 6), -2, 13, "secondary", 2)
                bolt(facing((e * 716, s * 140, 344), (e, 0, 0)), 0, 0, 0, 3.2)
                inlay([((e * 716, s * 140, z), (e, 0, 0)) for z in (374, 574)], 9, 4)
                if tier >= 6:  # armour on its shoulders
                    corner = [(s * a, b) for a, b in ((171, 560), (171, 607), (131, 653), (88, 653), (96, 640), (124, 640), (158, 601), (158, 566))]
                    slab(outward, corner, 687, 721, "secondary", 1.5)
            inlay([((e * 716, y, 626), (e, 0, 0)) for y in (-84, 84)], 9, 4)
            if tier == FLUX:  # and a rail across
                slab(outward, [(-114, 470), (114, 470), (114, 496), (-114, 496)], 694, 712, "secondary", 2)
                inlay([((e * 712, y, 483), (e, 0, 0)) for y in (-92, 92)], 8, 4)


def studs(tier):
    """Marker lights along both platform edges, more of them each tier."""
    for s in (-1, 1):
        for i in range(2 * tier):
            x = (i + .5 - tier) * 108
            stud(x, s * 640, ground(x, s * 640, 300))


def platform(tier, game, band=1626):
    for s in (-1, 1):
        gantry = lambda x, y: abs(x) < 330 and s * y > 1200
        for z, t in ((band, 1), (1052, 4)):  # on the solid parts of the lattice columns
            if tier >= t:
                collar(section(game, z, gantry), z)
        badge(*surface((s * 3000, 0, 1850), (-s, 0, 0)), tier, 150)
        along = lambda z, reach: [inlay([surface((s * 3000, e * y, z), (-s, 0, 0)) for y in (240, reach)], 14, 6, 24) for e in (-1, 1)]
        if tier >= 3:  # in the beam's long panels
            along(1752, 640 + 60 * tier)
        if tier >= 6:
            along(1938, 760)
        if tier >= 5:  # power packs on the beam
            top = max(ground(s * 185, y, 2600) for y in (-150, 0, 150))
            for y in ((0,) if tier < FLUX else (-480, 0, 480)):
                housing(s * 185, y, top, 330 if y == 0 else 240, 84, s)
    if tier >= 2:
        studs(tier)


def housing(x, y, z, length, width, s):
    """A power pack standing on a beam that runs along y, its cells to the side s."""
    w = width / 2

    def ends(d, high):
        return [(x + a, y + d, z + b) for a, b in ((-w, -3), (-w, high * .55), (-w + high * .35, high), (w - high * .35, high), (w, high * .55), (w, -3))]
    half = length / 2
    loft([ends(-half, 16), ends(-half + 26, 50), ends(half - 26, 50), ends(half, 16)], "primary", 3)
    for d in (-half + 44, half - 44):
        loft([[(px + (2 if px > x else -2), y + d + e, pz + (2 if pz > z else 0)) for px, _, pz in ends(0, 50)] for e in (-7, 7)], "secondary", 1.5)
    pack((x + s * w, y, z + 14), (s, 0, 0), length - 130, 30, 4)


def station(tier, game):
    for s in (-1, 1):
        pillar = lambda x, y: -150 < x < 560 and s * y > 1150
        for z, t in ((1404, 1), (1101, 4)):  # on the bars between the pillar's windows
            if tier >= t:
                collar(section(game, z, pillar), z)
        badge(*flank(219, 725, s), tier, 120)
        if tier >= 6:  # up the pillar, beside its windows
            for x in (-8, 444):
                inlay([flank(x, z, s) for z in (690, 1040)], 12, 5, 20)
        if tier >= 5:
            for y in ((880,) if tier < FLUX else (520, 880)):
                housing(330, s * y, ground(330, s * y, 2600), 260, 84, 1)
    badge(*surface((3000, 0, 1985), (-1, 0, 0)), tier, 110)
    if tier >= 2:
        studs(tier)
    if tier >= 3:  # along the front of the roof
        for z, t, w in ((1852, 3, 14), (1800, FLUX, 8)):
            if tier >= t:
                arch = [surface((-3000, y, z), (1, 0, 0)) for y in range(-1000, 1001, 100)]
                runs = [[arch[0]]]
                for a, b in zip(arch, arch[1:]):  # broken where the roof steps
                    if abs(a[0].x - b[0].x) < 110:
                        runs[-1].append(b)
                    else:
                        runs.append([b])
                for run in runs:
                    if len(run) > 1:
                        inlay([(p, (n.x, n.y, 0)) for p, n in run], w, 6, 24)


# The game's sheet of printed details, which its own buildings wear too: left, top, right, bottom, from the top left.
DECALS = {"hazard": (0, .88, 1, .998), "ficsit": (.813, .447, 1, .497), "electric": (.75, .758, .876, .869)}
UPRIGHT = Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1)))  # outlines in (y, z), pushed along x


def printed(what, frame, x, y, width, height):
    """One printed detail flat on a frame. The hazard tape runs on for as long as it is wide."""
    u0, v0, u1, v1 = DECALS[what]
    if what == "hazard":
        u1 = u0 + (v1 - v0) * width / height
    bm = bmesh.new()
    layer = bm.loops.layers.uv.new("UVMap")
    corners = ((-1, -1), (1, -1), (0, 1)) if what == "electric" else ((-1, -1), (1, -1), (1, 1), (-1, 1))  # its neighbours come right up to the triangle
    face = bm.faces.new([bm.verts.new(frame @ Vector((x + a * width / 2, y + b * height / 2, .5))) for a, b in corners])
    for loop, (a, b) in zip(face.loops, corners):
        loop[layer].uv = (u0 + (u1 - u0) * (a + 1) / 2, 1 - v1 + (v1 - v0) * (b + 1) / 2)
    mesh = bpy.data.meshes.new("decal")
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(bpy.data.materials.get("decal") or bpy.data.materials.new("decal"))
    bpy.context.collection.objects.link(bpy.data.objects.new("decal", mesh))


def tube(points, radius, cell="rubber", sides=8):
    """A cable or a bent rail through points."""
    points, rings, across = [Vector(p) for p in points], [], None
    for i, p in enumerate(points):
        along = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        across = (across - along * across.dot(along)).normalized() if across else along.orthogonal().normalized()
        other = along.cross(across)
        rings.append([p + (across * math.cos(t) + other * math.sin(t)) * radius for t in (2 * math.pi * k / sides for k in range(sides))])
    loft(rings, cell, 0)


def turned_on(frame, x, y, profile, cell, sides=16):
    """A turned part standing on a frame."""
    lathe(x, y, profile, cell, sides, False).data.transform(frame)


def facet(points, shrink, low, high, cell, bevel=1.0):
    """A plate on a flat four-sided face, set in from its edges with its corners cut. Returns the plate's frame."""
    points = [Vector(p) for p in points]
    middle = sum(points, Vector()) / 4
    n = (points[1] - points[0]).cross(points[2] - points[0]).normalized()
    up = ((points[2] + points[3]) - (points[0] + points[1])).normalized()
    frame = Matrix.Translation(middle) @ Matrix((up.cross(n), up, n)).transposed().to_4x4()
    flat = [(frame.inverted() @ p).to_2d() for p in points]
    outline = []
    for i in range(4):
        before, at, after = flat[i - 1], flat[i], flat[(i + 1) % 4]
        a, b = (before - at).normalized(), (after - at).normalized()
        inner = at + (a + b) * shrink / abs(a.x * b.y - a.y * b.x)
        outline += [inner + a * 4, inner + b * 4]
    slab(frame, [tuple(p) for p in outline], low, high, cell, bevel)
    return frame


def rail_map(frame):
    """The network as a line map: two lines that join, share a stretch and part again, stations as rings, two trains."""
    lines = (((-44, 9), (-20, 9), (-11, 0), (14, 0), (23, 9), (44, 9)), ((-44, -9), (-20, -9), (-11, 0)), ((14, 0), (23, -9), (44, -9)))
    for i, path in enumerate(lines):  # each a little higher than what it joins, or they would flicker
        for j, (a, b) in enumerate(zip(path, path[1:])):
            dash(frame, a, b, 1.4, high=.7 + .3 * (j % 2 + 2 * i))
    for x, y in ((-44, 9), (-44, -9), (1.5, 0), (44, 9), (44, -9)):
        turned_on(frame, x, y, [(0, 3), (3.1, 3), (3.1, 5.6), (0, 5.6)], "glow", 14)
        turned_on(frame, x, y, [(0, 5), (1.7, 5), (1.7, 6.2), (0, 6.2)], "rubber", 14)
    for x, y in ((-29, 9), (35, -9)):  # an engine and two cars each
        slab(frame, [(x + p, y + q) for p, q in ((1.5, -1.8), (4, -1.8), (5.8, 0), (4, 1.8), (1.5, 1.8))], 3, 6, "amber", 0)
        for back in (-1, -4.3):
            slab(frame, cut(2.5, 3.6, .4, x + back, y), 3, 5.7, "amber", 0)


def dash(frame, a, b, width, cell="glow", z=3.0, high=.8):
    """A line drawn on a frame."""
    a, b = Vector((*a, 0)), Vector((*b, 0))
    place = frame @ Matrix.Translation(((a.x + b.x) / 2, (a.y + b.y) / 2, z)) @ Matrix.Rotation(math.atan2((b - a).y, (b - a).x), 4, "Z")
    slab(place, cut((b - a).length + width * .6, width, width * .3), -.4, high, cell, 0)


def train_list(frame, first):
    """Three trains and their loads."""
    for i, load in enumerate((.8, .25, 1) if first == 1 else (.55, .9, .7)):
        y = 9 - i * 9
        letters(frame @ Matrix.Translation((-8.7, y, 3)), "%02d" % (first + i), 5, "glow", .7)
        dash(frame, (-3, y), (12, y), 2.2, "grey", 3, .3)
        dash(frame, (-3, y), (-3 + 15 * load, y), 2.2, "amber" if load < .3 else "glow", 3, .9)


def screen(frame, width, height, armour):
    """A dark glass in a deep cut-cornered frame."""
    slab(frame, cut(width, height, 6), -1, 6, "steel", 1.2, cut(width - 7, height - 7, 4.5))
    slab(frame, cut(width - 7, height - 7, 4.5), -1, 2.6, "rubber", 0)
    w, h = width / 2 + 1.2, height / 2 + 1.2
    for a in (-1, 1):
        for b in (-1, 1):
            if armour:
                slab(frame, [(a * p, b * q) for p, q in ((w, h - 13), (w, h - 6), (w - 6, h), (w - 16, h), (w - 13, h - 5), (w - 6, h - 5), (w - 5, h - 6), (w - 5, h - 10))], 1, 7.4, "primary", .6)


def keyboard(frame, x, rows, lit=()):
    """Keys in a tray. rows: each row's key widths, in keys."""
    pitch, width = 5.6, max(map(sum, rows)) * 5.6
    slab(frame, cut(width + 5, len(rows) * 5 + 5, 2.4, x), -1, 2.8, "steel", .6, cut(width + 1.4, len(rows) * 5 + 1.4, 1.2, x))
    slab(frame, cut(width + 1.4, len(rows) * 5 + 1.4, 1.2, x), -1, .8, "rubber", 0)
    for j, row in enumerate(rows):
        at, y = x - width / 2, ((len(rows) - 1) / 2 - j) * 5
        for i, keys in enumerate(row):
            slab(frame, cut(keys * pitch - 1.1, 3.9, .7, at + keys * pitch / 2, y), 0, 2.9, lit.get((i, j), "grey") if lit else "grey", .45)
            at += keys * pitch


def push_button(frame, x, cell):
    """A big one, in a guard ring."""
    turned_on(frame, x, 0, [(4.7, -1), (6.4, -1), (6.4, 2.6), (5.7, 3.4), (4.7, 3.4)], "steel", 18)
    turned_on(frame, x, 0, [(0, -1), (4.1, -1), (4.1, 3.2), (3, 4.4), (0, 4.4)], cell, 18)


def throttle(frame, x, lean):
    """A lever in its gate, with marks along it."""
    slab(frame, cut(16, 23, 3, x), -1, 2, "steel", .7)
    slab(frame, cut(3.6, 19, 1.2, x), 0, 2.5, "rubber", 0)
    for i in range(6):
        for e in (-1, 1):
            dash(frame, (x + e * 4.6 - 1, -7.5 + i * 3), (x + e * 4.6 + 1, -7.5 + i * 3), .7, "glow" if i == 3 else "in" if i == 5 else "chrome", 2.2, .5)
    arm = frame @ Matrix.Translation((x, 0, 0)) @ Matrix.Rotation(lean, 4, "X")
    turned_on(arm, 0, 0, [(0, 0), (1.3, 0), (1.1, 11), (0, 11)], "chrome", 10)
    slab(arm, cut(11, 5, 1.6), 10, 15, "primary", 1)
    slab(arm, cut(6, 5.4, 1), 11.4, 13.4, "rubber", 0)


def vents(frame, x, y, width, count, step=5):
    for i in range(count):
        slab(frame, cut(width, 2.6, 1, x, y + ((count - 1) / 2 - i) * step), -1, .7, "rubber", 0)


def console():
    """A dispatcher's desk, 3 m wide, its user at -y: three bays round them between thick pillars, as at the game's HUB terminal. The network in the
    middle, the trains on both wings. Low, so that a screen of Hypermonitors' fits over it."""
    body = [(-10, 9), (46, 9), (46, 100), (40, 108), (35, 110), (6, 77), (-24, 68), (-24, 62), (-10, 54)]
    frame = [(-15, 0), (49, 0), (49, 102), (42, 111.5), (34, 114), (4, 81.5), (-28, 72), (-28, 59), (-15, 50)]  # the pillars' outline, round the body

    def slope(place, a, b):
        """A bay's face from (y, z) a up to b, seen from outside."""
        a, b = Vector((0, *a)), Vector((0, *b))
        up = (b - a).normalized()
        return place @ Matrix.Translation((a + b) / 2) @ Matrix((Vector((1, 0, 0)), up, Vector((1, 0, 0)).cross(up))).transposed().to_4x4()

    wings = {s: Matrix.Translation((s * 64, -28, 0)) @ Matrix.Rotation(-s * WING, 4, "Z") @ Matrix.Translation((0, 28, 0)) for s in (-1, 1)}
    for s, wing in wings.items():
        near, far = [Vector((s * 59, *p)) for p in frame], [wing @ Vector((s * 4, *p)) for p in frame]
        loft([near, far], "steel", 1.5)  # the pillar at the bend, wider to the back
        face = lambda i, j: (near[i], far[i], far[j], near[j]) if s > 0 else (far[i], near[i], near[j], far[j])
        plate = facet(face(5, 4), 3, -1, 2, "secondary")
        vents(plate @ Matrix.Translation((0, 0, 2)), 0, 0, 10, 3, 6)
        rear = facet((face(1, 2)[1], face(1, 2)[0], face(1, 2)[3], face(1, 2)[2]), 5, -1, 2, "secondary")
        vents(rear @ Matrix.Translation((0, 0, 2)), 0, 18, 14, 5, 6)
        slab(rear, cut(18, 26, 4, 0, -20), 1, 6, "grey", 1)  # a junction box, its cables down into the floor
        bolt(rear, -5.5, -11, 6, 1)
        bolt(rear, 5.5, -11, 6, 1)
        for x in (-4, 4):
            tube([rear @ Vector(p) for p in ((x, -30, 3.4), (x, -35, 3.6), (x * 1.3, -41, 3.4), (x * 1.3, -49, 3.2))], 1.8)
        slab(wing @ UPRIGHT, frame, *sorted((s * 46, s * 53)), "steel", 2)  # the end
        end = wing @ Matrix.Translation((s * 53, 0, 0)) @ Matrix(((0, 0, s, 0), (s, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1)))
        slab(end, [(s * a, b) for a, b in ((-8, 8), (40, 8), (43, 12), (43, 96), (38, 103), (10, 73), (-8, 60))], -1, 2, "primary", 1.2)
        out = end @ Matrix.Translation((0, 0, 2))
        vents(out, s * 18, 26, 34, 4, 6)
        slab(end, cut(32, 20, 4, s * 23, 60), 1, 3.4, "steel", .8)  # a handle to carry it by
        tube([end @ Vector((s * 23 + a, 60, z)) for a, z in ((-11, 2), (-11, 5.2), (-9, 7), (9, 7), (11, 5.2), (11, 2))], 1.5, "chrome")
        for a, b in ((-4, 13), (38, 13), (38, 92), (-4, 57)):
            bolt(end, s * a, b, 2, 1.3)

    for at, place, width in ((0, Matrix(), 120), (-1, wings[-1] @ Matrix.Translation((-24.25, 0, 0)), 45.5), (1, wings[1] @ Matrix.Translation((24.25, 0, 0)), 45.5)):
        slab(place @ UPRIGHT, body, -width / 2, width / 2, "secondary", 0)
        slab(place @ UPRIGHT, [(-20, 1), (50, 1), (50, 9), (-16, 9), (-20, 6)], -width / 2, width / 2, "steel", 1)
        printed("hazard", slope(place, (-20, 1.5), (-20, 6)), 0, 0, width, 4)
        front, desk, face, back = slope(place, (-10, 10), (-10, 53)), slope(place, (-24, 68), (6, 77)), slope(place, (6, 77), (35, 110)), slope(place, (46, 100), (46, 9))
        back = back @ Matrix.Rotation(math.pi, 4, "Z")  # upright for who stands behind it
        doors = 2 if at == 0 else 1
        for i in range(doors):
            w = (width - 6) / doors - 3
            x = (i - (doors - 1) / 2) * (w + 3)
            slab(front, cut(w, 38, 5, x), -1, 2.6, "primary", 1)
            vents(front @ Matrix.Translation((0, 0, 2.6)), x, -7, w - 22, 3)
            slab(front, cut(13, 5.4, 1.4, x, 11), 2, 3.4, "steel", .5)  # its latch
            slab(front, cut(9, 2, .6, x, 11), 3, 4.6, "chrome", .4)
        inlay([(place @ Vector((x, -24.2, 65)), place.to_3x3() @ Vector((0, -1, 0))) for x in (-width / 2 + 8, width / 2 - 8)], 2.4, 2, 4)
        slab(back, cut(width - 8, 78, 7), -1, 2, "primary", 1)
        vents(back @ Matrix.Translation((0, 0, 2)), 0, -12, width - 34, 5, 7)
        for a in (-1, 1):
            for b in (-1, 1):
                bolt(back, a * (width / 2 - 9), b * 34, 2, 1.4)
        if at == 0:
            screen(face, 112, 40, True)
            rail_map(face)
            keyboard(desk, -17, ([1] * 11, [1.5, *[1] * 8, 1.5], [1, 1, 1, 5, 1, 1, 1]), {(0, 0): "glow", (10, 0): "amber"})
            push_button(desk, 31, "out")
            push_button(desk, 47, "in")
            printed("ficsit", back @ Matrix.Translation((0, 0, 2)), -26, 24, 40, 10.6)
            printed("electric", back @ Matrix.Translation((0, 0, 2)), 40, 23.5, 15, 13.5)
        else:
            screen(face, 38, 40, False)
            train_list(face, 1 if at < 0 else 4)
            if at < 0:
                throttle(desk, 0, -.3)
            else:
                keyboard(desk, 0, ([1] * 3,) * 3, {(2, 2): "amber"})


BUILD = {"HyperLocomotive": locomotive, "HyperFreightCar": freight_car, "HyperFreightPlatform": platform,
         "HyperFluidPlatform": lambda tier, game: platform(tier, game, 1260),  # below the drop on its columns
         "HyperTrainStation": station}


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
    if not only or "Railcar" in only:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        for marker in [o for o in import_game_mesh(VANILLA / (MESH["HyperFreightCar"] + ".glb")) if not o.name.startswith("S")]:
            bpy.data.objects.remove(marker)
        game = set(bpy.data.objects)
        # Its parts are written in this file's helpers, and measure against each other as they are placed.
        exec(compile((ROOT / "scripts/railcar.py").read_text(), "railcar.py", "exec"), globals())
        Bullet()
        finish("HyperRailcar", [o for o in bpy.data.objects if o.type == "MESH" and o not in game], LIMITS["HyperRailcar"])


if __name__ == "__main__":
    main()
