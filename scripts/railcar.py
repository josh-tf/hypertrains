"""The Railcar's model: run by make-models.py with its helpers, over the game's freight car, whose wheels and couplers it keeps."""
# The Bullet: rows of points up one side (skirt, sill, floor line, belt, shoulder, roof edge) at stations along the car, mirrored to both sides and ends.
FLAT = [(262, 226), (274, 240), (272, 336), (281, 424), (266, 490), (232, 596), (128, 640)]
def at(xs): return [(x, y, z) for x, (y, z) in zip(xs, FLAT)]
PLACES = [at([58] * 7), at([72] * 7), at([330, 330, 330, 330, 318, 268, 232]), at([346, 346, 346, 346, 334, 284, 248]),
          [(505, 262, 226), (505, 273, 240), (505, 269, 336), (505, 271, 418), (480, 254, 484), (420, 200, 566), (400, 104, 592)],
          [(640, 254, 226), (640, 266, 240), (640, 258, 336), (640, 246, 394), (625, 194, 436), (614, 148, 462), (610, 78, 470)],
          [(712, 240, 228), (714, 256, 242), (714, 242, 334), (712, 212, 366), (704, 158, 396), (698, 118, 416), (695, 64, 421)],
          [(746, 226, 232), (752, 244, 246), (772, 214, 332), (785, 178, 346), (785, 140, 360), (783, 100, 369), (781, 54, 372)]]
TAIL = PLACES[:4] + [[(505, 262, 226), (505, 274, 240), (505, 272, 336), (505, 281, 424), (505, 266, 486), (490, 226, 576), (480, 122, 612)],
                     [(640, 262, 226), (640, 274, 240), (640, 272, 336), (640, 279, 424), (640, 262, 478), (630, 218, 552), (624, 116, 584)],
                     [(712, 258, 228), (714, 270, 242), (714, 268, 336), (714, 272, 420), (712, 254, 470), (704, 208, 534), (700, 110, 562)],
                     [(740, 246, 232), (744, 256, 246), (746, 254, 336), (746, 256, 414), (744, 240, 460), (738, 196, 518), (734, 104, 544)]]
SPANS = ["jamb", "window", "pillar", "canopy1", "canopy2", "bonnet", "tip"]
def P(i, j, e, s): x, y, z = (PLACES if e > 0 else TAIL)[i][j]; return (e * x, s * y, z)
def quads():
    """(span, band, end, side) -> four corners, facing out"""
    q = {}
    for j in range(7):
        for s in ((-1, 1) if j < 6 else (0,)):
            def pair(i, e): return (P(i, j, e, s), P(i, j + 1, e, s)) if s else (P(i, 6, e, -1), P(i, 6, e, 1))
            for e in (-1, 1):
                for n, span in enumerate(SPANS):
                    a, b = pair(n, e); c, d = pair(n + 1, e); q[span, j, e, s] = (a, c, d, b)
            a, b = pair(0, -1); c, d = pair(0, 1); q["door", j, 0, s] = (a, c, d, b)
    for e in (-1, 1):
        for j in range(6): q["cap", j, e, 0] = (P(7, j, e, -1), P(7, j, e, 1), P(7, j + 1, e, 1), P(7, j + 1, e, -1))
    return q
Q = quads()
def patch(keys):
    bm, known = bmesh.new(), {}
    for k in keys:
        pts = Q[k]; c = sum((Vector(p) for p in pts), Vector()) / 4; n = (Vector(pts[2]) - Vector(pts[0])).cross(Vector(pts[3]) - Vector(pts[1]))
        if n.dot(c - Vector((max(-420, min(420, c.x)), 0, 400))) < 0: pts = pts[::-1]
        bm.faces.new([known.setdefault(tuple(round(v, 2) for v in p), None) or known.__setitem__(tuple(round(v, 2) for v in p), bm.verts.new(p)) or known[tuple(round(v, 2) for v in p)] for p in pts])
    bm.normal_update(); return bm
def shell(bm, low, high, cell, bevel):
    """The patch as a plate from low to high over the skin."""
    bm.normal_update(); out = bmesh.new(); vs = {}
    for v in bm.verts:
        if not v.link_faces: continue
        n = v.normal; k = 1 / max(.6, sum(n.dot(f.normal) for f in v.link_faces) / len(v.link_faces))
        vs[v] = [out.verts.new(v.co + n * h * k) for h in (low, high)]
    for f in bm.faces: out.faces.new([vs[v][1] for v in f.verts]); out.faces.new([vs[v][0] for v in reversed(f.verts)])
    for e in bm.edges:
        if len(e.link_faces) == 1: a, b = e.verts; out.faces.new((vs[a][0], vs[b][0], vs[b][1], vs[a][1]))
    bm.free(); return add(out, cell, bevel=bevel)
def border(bm, width):
    """Splits a patch into its edge strip and what is inside it."""
    strip = bmesh.ops.inset_region(bm, faces=bm.faces[:], thickness=width, use_boundary=True, use_even_offset=True)["faces"]
    inner = bm.copy(); at_ = {f.index for f in strip}; bm.faces.index_update()
    at_ = {f.index for f in strip}; inner = bm.copy(); inner.faces.ensure_lookup_table(); bm.faces.ensure_lookup_table()
    bmesh.ops.delete(inner, geom=[inner.faces[i] for i in at_], context="FACES")
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.index not in at_], context="FACES")
    return bm, inner
def panel(keys, cell="primary", low=-5, high=0, seam=.9, bevel=1.6):
    strip, inner = border(patch(keys), seam); strip.free(); return shell(inner, low, high, cell, bevel)
def glazed(keys, inner_cell="glass", width=7, sunk=-2.4):
    strip, inner = border(patch(keys), .6); strip.free(); strip, inner = border(inner, width)
    shell(strip, -5, .8, "steel", .8); shell(inner, sunk - 1.2, sunk, inner_cell, 0)
def chair(x, y, d):
    """A captain's chair on a plinth, looking along d. A passenger sits as in the Factory Cart, whose seat is 51 cm under them and 26 cm over their feet:
    at x + 35 and z 480 (HypertrainsRailcar.cpp), with their feet on the rest."""
    B = Matrix.Translation((x, y, 350)) @ Matrix.Scale(1.25, 4) @ Matrix.Translation((0, 0, -350))  # a Pioneer's suit is wide
    U = B @ Matrix.Translation((0, 0, -20)) @ Matrix(((d, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))
    slab(B, cut(46, 46, 12), 350, 356, "steel", 1.5); slab(B, cut(22, 22, 5), 356, 384, "chrome", 1)
    slab(U, [(-32, 402), (18, 402), (26, 410), (24, 420), (-30, 416), (-38, 410)], -31, 31, "steel", 2.5)
    slab(U, [(8, 381), (30, 381), (56, 407), (56, 411), (28, 411), (28, 407), (44, 407), (26, 387), (8, 387)], -5, 5, "secondary", .8); slab(U, [(26, 410), (55, 410), (57, 413), (26, 413)], -24, 24, "rubber", .8)  # the footrest
    slab(U, [(-24, 416), (20, 420), (26, 424), (24, 432), (-22, 427)], -22, 22, "primary", 3)
    slab(U, [(-30, 414), (-20, 417), (-39, 500), (-47, 532), (-56, 532), (-51, 496)], -28, 28, "steel", 3)
    slab(U, [(-19, 428), (-13, 430), (-31, 494), (-38, 494)], -20, 20, "primary", 2.5); slab(U, [(-40, 503), (-32, 503), (-39, 529), (-46, 529)], -16, 16, "secondary", 2.5)
    for s in (-1, 1):
        slab(U, [(-26, 418), (20, 422), (18, 434), (-24, 434)], s * 27 - 4, s * 27 + 4, "secondary", 2.5); slab(U, [(-20, 430), (-15, 430), (-33, 492), (-38, 492)], s * 24 - 4, s * 24 + 4, "secondary", 2)
        slab(U, [(-30, 452), (22, 452), (26, 456), (22, 460), (-32, 460)], s * 37 - 4, s * 37 + 4, "rubber", 1.5); slab(U, [(-28, 418), (-20, 418), (-22, 453), (-30, 453)], s * 37 - 2.5, s * 37 + 2.5, "steel", .8)
def helm(e):
    loft([[(e * x, y, z) for x, z in ((548, 424), (596, 424), (596, 434), (548, 434))] for y in (-150, 150)], 'rubber', 1)
    """The desk under each canopy: two lit screens, a yoke on the driver's side."""
    loft([[(e * x, y, z) for x, z in ((430, 350), (470, 350), (560, 400), (560, 430), (424, 462), (408, 448))] for y in (-194, 194)], "steel", 3)
    top = lambda y: facing((e * 470, y, 451.6), (-e * .25, 0, 1))
    for y in (-105, 105):
        f = facing((e * 414, y, 474), (-e, 0, .62)); slab(f, cut(104, 46, 7), -5, 2, "steel", 1.5, cut(94, 36, 5)); slab(f, cut(95, 37, 5), -5, -.6, "glass", 0)
        for i, w in enumerate((60, 44, 52)): dash(f, (-w / 2, 9 - i * 9), (w / 2 - 6, 9 - i * 9), 2.6, "glow", .2)
        tube([(e * 432, y, 440), (e * 424, y, 462)], 7, "steel", 8)
    f = facing((e * 414, 0, 474), (-e, 0, .62)); slab(f, cut(103, 46, 7), -5, 2, "steel", 1.5, cut(95, 36, 5)); slab(f, cut(96, 37, 5), -5, -.6, "rubber", 0); rail_map(f @ Matrix.Translation((0, 0, -3)))  # the network
    y = -105 * e
    tube([(e * 412, y, 440), (e * 364, y, 451), (e * 340, y, 455)], 3.2, "chrome", 8); tube([(e * 336, y - 20, 472), (e * 340, y - 18, 455), (e * 340, y + 18, 455), (e * 336, y + 20, 472)], 3.6, "rubber", 8)
def lamp(e, s):
    """A dark lens along the nose's edge, right out to its tip, with two raked blades of light in it."""
    glazed([("bonnet", 3, e, s), ("tip", 3, e, s)], "rubber", 4, -2.6)
    low, high = ([Vector(P(i, j, e, s)) for i in (5, 6, 7)] for j in (3, 4))
    def at_(u, v, h):
        i = min(1, int(u)); a, b = low[i].lerp(low[i + 1], u - i), high[i].lerp(high[i + 1], u - i)
        n = (low[2] - low[0]).cross(high[1] - low[1]).normalized(); return a.lerp(b, v) + (n if n.z > 0 else -n) * h
    for v0, v1, u0, u1 in ((.17, .37, .1, 1.82), (.58, .80, .14, 1.12)):
        us = [u0] + ([1] if u1 > 1.2 else []) + [u1]
        loft([[at_(u + .10 * k * (u == u0), v, h) for k, v, h in ((0, v0, -4), (0, v0, .5), (1, v1, .5), (1, v1, -4))] for u in us], "glow", 0)
def pod(s):
    """An engine pod grown out of the roof's edge, with an intake and a swept fin at each end."""
    low, high = Vector((0, s * 232, 596)), Vector((0, s * 128, 640)); t = (high - low).normalized(); n = Vector((0, s * 44, 104)).normalized(); mid = low.lerp(high, .5)
    ring_ = lambda x, w, h, k=.7: [Vector((x, 0, 0)) + mid + t * a + n * b for a, b in ((-w, -4), (-w, h * .35), (-w * k, h), (w * k, h), (w, h * .35), (w, -4))]
    loft([ring_(x, w, h) for x, w, h in ((-236, 44, 1), (-196, 47, 25), (-60, 50, 30), (60, 50, 30), (196, 47, 25), (236, 44, 1))], "primary", 2)
    F = lambda x, h: Matrix.Translation(Vector((x, 0, 0)) + mid + n * h) @ Matrix((Vector((1, 0, 0)), n.cross(Vector((1, 0, 0))), n)).transposed().to_4x4()
    A = Matrix.Translation(mid) @ Matrix((Vector((1, 0, 0)), n, Vector((1, 0, 0)).cross(n))).transposed().to_4x4()  # the ridge: one long fin, swept at both ends
    slab(A, [(-186, 22), (176, 22), (-84, 66), (-160, 66)], -4.5, 4.5, "steel", 2); slab(A, [(-159, 65), (-84, 65), (-88, 68.5), (-157, 68.5)], -2.4, 2.4, "glow", .4)
    slab(A, [(-150, 26), (150, 26), (136, 33), (-136, 33)], -9, 9, "steel", 2)
    for k in (-1, 1):
        for x in (-66, 0, 66): slab(F(0, 30), cut(46, 9, 3, x, k * 22), -2, 1, "rubber", .5)
    for e in (-1, 1):
        N = (Vector((e * 24, 0, 0)) + n * 40).normalized(); at_ = Vector((e * 216, 0, 0)) + mid + n * 13.4  # the raked mouth
        X = t; M = Matrix.Translation(at_) @ Matrix((X, N.cross(X), N)).transposed().to_4x4()
        slab(M, cut(66, 34, 8), -4, 2.4, "steel", 1, cut(58, 26, 6)); slab(M, cut(60, 28, 6), -4, -.8, "rubber", 0)
        for k in (-1, 1): slab(M, cut(46, 4.4, 1.5, 0, k * 6), -3, 1, "glow", 0)
def outward(k):
    pts = [Vector(p) for p in Q[k]]; c = sum(pts, Vector()) / 4; n = (pts[2] - pts[0]).cross(pts[3] - pts[1])
    return pts if n.dot(c - Vector((max(-420, min(420, c.x)), 0, 400))) > 0 else pts[::-1]
def booster(y, z, r, deep):
    """A rocket bell out of the tail: a steel throat, a chrome lip, a stepped burner and its light inside."""
    place = Matrix.Translation((-746 - deep, y, z)) @ Matrix.Rotation(math.radians(90), 4, "Y")
    for profile, cell, sides in (([(r * .80, 3), (r * .93, 0), (r, 5), (r * .90, deep * .55), (r * .97, deep + 10), (r * .70, deep + 10), (r * .62, deep * .7)], "steel", 28),
                                 ([(r * .935, deep * .42), (r * 1.0, deep * .42), (r * 1.0, deep * .42 + 6), (r * .935, deep * .42 + 6)], "chrome", 28),
                                 ([(r * .95, deep - 12), (r * 1.03, deep - 12), (r * 1.12, deep - 7), (r * 1.12, deep + 8), (r * .95, deep + 8)], "steel", 28),
                                 ([(r * .97, 7), (r * 1.035, 8.5), (r * 1.035, 14), (r * .97, 15.5)], "primary", 28),
                                 ([(0, deep * .62), (r * .68, deep * .62), (r * .68, deep * .62 + 5), (0, deep * .62 + 5)], "rubber", 28),
                                 ([(r * .46, deep * .52), (r * .60, deep * .52), (r * .60, deep * .7), (r * .46, deep * .7)], "glow", 28),
                                 ([(0, deep * .30), (r * .10, deep * .32), (r * .27, deep * .66), (0, deep * .66)], "glow", 20)):
        lathe(0, 0, profile, cell, sides).matrix_world = place
    for k in range(6):  # vanes
        a = math.pi * k / 3 + math.pi / 6; o = box((0, 0, 0), (r * .52, 3, deep * .3), "steel", .5)
        o.matrix_world = place @ Matrix.Rotation(a, 4, "Z") @ Matrix.Translation((r * .64, 0, deep * .5))
def tail():
    skin = ("canopy1", "canopy2", "bonnet", "tip"); e = -1
    for s in (-1, 1):
        panel([("pillar", 4, e, s)], "steel", seam=.1); panel([("canopy1", 4, e, s), ("canopy2", 4, e, s)], "steel")  # the window band runs on, dark, over the engine
        panel([("bonnet", 4, e, s), ("tip", 4, e, s)] + [(n, 5, e, s) for n in skin])
        f = facet(outward(("canopy1", 4, e, s)), 13, -3, 2, "secondary", 1); f = facet(outward(("canopy1", 4, e, s)), 17, -3, 2.6, "rubber", 0)
        q = outward(("canopy1", 4, e, s)); f = facing(sum(q, Vector()) / 4, f.to_3x3().col[2])
        for k in range(5): slab(f, cut(76, 6, 1.5, 0, -30 + k * 15), 1, 4.4, "steel", .8)
        # a scoop in the flank feeds it
        q = outward(("canopy2", 3, e, s)); f = facet(q, 9, -3, 2.2, "steel", 1.4); facet(q, 14, -2, 2.8, "rubber", 0)
        for k in range(4): slab(f, [(-44 + k * 26, -19), (-36 + k * 26, -19), (-26 + k * 26, 19), (-34 + k * 26, 19)], 1, 5, "primary", .8)
        f = facing((-745.5, s * 226, 420), (-1, 0, 0)); slab(f, cut(17, 86, 5), -4, 3, "steel", 1, cut(10, 79, 3)); slab(f, cut(11, 80, 3), -4, 1.6, "glow", 0)  # tail lights
        printed("hazard", facing((-746.6, s * 172, 300), (-1, 0, 0)), 0, 0, 108, 20)
    panel([(n, 6, e, 0) for n in skin], "secondary")
    f = facet(outward(("canopy2", 6, e, 0)), 13, -3, 2.4, "steel", 1.4); slab(f, cut(150, 92, 10), 0, 4, "grey", 1); vents(f @ Matrix.Translation((0, 0, 4)), 0, 0, 122, 7, 11)
    panel([("cap", j, e, 0) for j in range(6)], "steel", seam=.01)
    f = facing((-745.5, 0, 261), (-1, 0, 0)); slab(f, cut(176, 70, 16), -3, 6, "steel", 2, cut(146, 44, 10)); slab(f, cut(148, 46, 10), -3, 1.4, "rubber", 0)
    f = facing((-745.5, 0, 450), (-1, 0, 0))  # what the boosters are bolted to
    ring_ = [(-205, -64), (-108, -66), (-74, -99), (74, -99), (108, -66), (205, -64), (205, 42), (112, 52), (72, 86), (-72, 86), (-112, 52), (-205, 42)]
    slab(f, ring_, -3, 3.4, "secondary", 2)
    for x in (-194, 194):
        for y in (-52, 30): bolt(f, x, y, 3.4)
    for s in (-1, 1):  # a diffuser under each tape
        g = facing((-745.5, s * 172, 263), (-1, 0, 0)); slab(g, cut(112, 36, 8), -3, 4, "steel", 1.2, cut(100, 24, 5)); slab(g, cut(102, 26, 5), -3, 1, "rubber", 0)
        for k in range(5): slab(g, cut(5, 26, 1.2, (k - 2) * 19), 0, 9, "steel", 1)
    booster(0, 452, 84, 50)
    for s in (-1, 1): booster(s * 149, 440, 44, 34)
    # the bulkhead behind the seats, with lockers
    ring_ = [(224, 350), (224, 484), (204, 588), (114, 624)]; ring_ = ring_ + [(-y, z) for y, z in ring_[::-1]]
    loft([[(x, y, z) for y, z in ring_] for x in (-346, -334)], "steel", 1)
    f = facing((-334, 0, 440), (1, 0, 0))
    for x in (-140, 0, 140): slab(f, cut(128, 150, 10, x), -2, 5, "secondary", 1.4); slab(f, cut(116, 40, 7, x, 46), 4, 7, "primary", 1); slab(f, cut(30, 5, 1.5, x, 12), 4, 9, "chrome", .6); vents(f @ Matrix.Translation((0, 0, 5)), x, -34, 84, 4, 11)
def Bullet():
    ends, sides, ALL = (-1, 1), (-1, 1), ("jamb", "window", "pillar")
    for s in sides:
        panel([("door", j, 0, s) for j in (0, 1)] + [(n, j, e, s) for n in SPANS for j in (0, 1) for e in ends], "steel", seam=0.01, bevel=2)
        # the flanks in panels, with shut lines round the door, over a dark lining
        flank_ = [[("door", j, 0, s) for j in (2, 3)] + [("jamb", j, e, s) for j in (2, 3) for e in ends]]
        flank_ += [[(n, j, e, s) for n in ("window", "pillar", "canopy1") for j in (2, 3)] for e in ends]
        flank_ += [[("canopy2", j, 1, s) for j in (2, 3)] + [(n, 2, 1, s) for n in SPANS[5:]], [(n, j, -1, s) for n in SPANS[4:] for j in (2, 3)]]
        for part in flank_: panel(part)
        panel(sum(flank_, []), "rubber", -10, -6.2, .01, 0)
        G = facing((0, s * 277.4, 388), (0, s, -.1))  # lines of speed, running into the engine's scoop
        for front, y, h in ((-118, 17, 7), (-196, 3, 5), (-274, -9, 3.4)):
            slab(G, [(-s * x, v) for x, v in ((-492, y), (front - 14, y), (front, y + h), (-492, y + h))][::-s], -2, .9, "steel", 0)
        glazed([("door", 4, 0, s)] + [(n, 4, e, s) for e in ends for n in (SPANS[:5] if e > 0 else SPANS[:2])], width=8)  # one band of glass
        lamp(1, s)
    roof = [("door", 6, 0, 0)] + [(n, 6, e, 0) for n in ALL for e in ends]; hips = [("door", 5, 0, s) for s in sides] + [(n, 5, e, s) for n in ALL for e in ends for s in sides]
    for s in sides: panel([k for k in hips if k[3] == s])
    panel(roof, "secondary"); panel(roof + hips, "grey", -13, -8, 1, 0)
    tail()
    for e in (1,):
        glazed([(n, 5, e, s) for n in ("canopy1", "canopy2") for s in sides] + [(n, 6, e, 0) for n in ("canopy1", "canopy2")], width=9)
        panel([(n, j, e, s) for n in ("bonnet", "tip") for j in (4, 5) for s in sides] + [(n, 6, e, 0) for n in ("bonnet", "tip")] + [("cap", j, e, 0) for j in (3, 4, 5)])
        panel([("cap", j, e, 0) for j in (0, 1, 2)], "steel", seam=.01)
        n = Vector((e * 86, 0, -20)); f = facing((e * 755.5, 0, 261), n); slab(f, cut(176, 70, 16), -3, 6, "steel", 2, cut(146, 44, 10)); slab(f, cut(148, 46, 10), -3, 1.4, "rubber", 0)
        for y in (-150, 150):
            printed("hazard", facing((e * 765.6, y, 302), n), 0, 0, 92, 17)
            g = facing((e * 755.5, y, 264), n); slab(g, cut(98, 36, 9), -3, 4, "steel", 1.2, cut(86, 24, 6)); slab(g, cut(88, 26, 6), -3, .8, "rubber", 0)
            for k in (-1, 0, 1): slab(g, cut(84, 3.4, 1, 0, k * 7.6), 0, 3, "secondary", .6)
            slab(g, cut(15, 25, 3, math.copysign(30, y)), 0, 5, "steel", 1, cut(9, 19, 2, math.copysign(30, y))); slab(g, cut(10, 20, 2, math.copysign(30, y)), 0, 3.4, "glow", 0)
        for s in sides:  # the splitter under the nose
            slab(Matrix(), [(e * x, s * y) for x, y in ((640, 238), (640, 274), (742, 252), (774, 204), (774, 108), (744, 96))][::e * s], 234, 243, "primary", 2)
            slab(Matrix(), [(e * x, s * y) for x, y in ((656, 236), (656, 268), (738, 248), (767, 202), (767, 112), (744, 102))][::e * s], 226, 235, "rubber", 1)
    bpy.context.view_layer.update()
    hit = lambda p, d: surface(p, Vector(d).normalized())[0]
    for e in ends:  # one line of light round each end
        half = [(hit((e * x, 500, 345), (0, -1, 0)), (e * nx, 1 - nx, 0)) for x, nx in ((86, 0), (330, 0), (496, .02), (640, .12), (708, .3))]
        if e < 0: half = half[:4] + [(hit((-714, 500, 345), (0, -1, 0)), (-.1, .9, 0)), (hit((-860, 366, 345), (1, -1, 0)), (-.7, .7, 0)), (hit((-900, 170, 345), (1, 0, 0)), (-1, .02, 0))]
        else: half += [(hit((e * 748, 500, 346), (0, -1, 0)), (e * .45, .89, 0)), (Vector((e * 785.5, 179, 347.5)), (e * .8, .6, 0)), (hit((e * 900, 130, 350), (-e, 0, 0)), (e, .03, 0))]
        inlay(half + [(Vector((p.x, -p.y, p.z)), (n[0], -n[1], 0)) for p, n in half[::-1]], 5, 3.4, 12)
    loft([[(x, -w, z0), (x, -w * .8, z1), (x, w * .8, z1), (x, w, z0)] for x, w, z0, z1 in ((-222, 26, 638, 640.6), (-170, 52, 638, 652), (170, 52, 638, 652), (222, 26, 638, 640.6))], "steel", 2)
    for x in (-88, 88): slab(Matrix.Translation((x, 0, 652)), cut(150, 62, 12), -2, 2.4, "grey", 1); vents(Matrix.Translation((x, 0, 654.4)), 0, 0, 120, 5, 10)
    for s in sides:
        pod(s)
        f = facing((0, s * 278.6, 398), (0, s, -.1)); slab(f, cut(32, 10, 3, 30, 0), -2, 1.2, "rubber", .6); slab(f, cut(26, 3.6, 1, 30, 0), 1, 5, "chrome", .6)
        printed("ficsit", facing((200, s * 277.4, 388), (0, s, -.1)), 0, 0, 122, 33)
        loft([[(x, s * y, z) for y, z in ((190, z0), (244, z0), (266, z0 + 14), (266, 262), (190, 262))] for x, z0 in ((-176, 230), (-140, 194), (140, 194), (176, 230))], "steel", 3)
        g = facing((0, s * 266, 236), (0, s, 0))
        for x in (-86, 86): slab(g, cut(70, 40, 8, x), -3, 2.2, "grey", 1.2); vents(g @ Matrix.Translation((0, 0, 2.2)), x, 0, 52, 3, 9)
        slab(g, cut(74, 40, 8), -3, 2.2, "primary", 1.2); printed("electric", g @ Matrix.Translation((0, 0, 2.3)), 0, -1, 25, 23)
        g = facing((0, s * 274, 292), (0, s, 0)); slab(g, cut(118, 36, 8), -3, 2, "steel", 1, cut(104, 23, 5)); slab(g, cut(106, 25, 5), -6, -1, "rubber", 0); slab(g, [(-52, -11), (52, -11), (52, -7), (-52, -7)], -4, 5, "chrome", .6)
        for e in ends:  # raked skirt panels over the wheels
            m = -s; G = facing((e * 350, s * 274, 288), (0, s, 0)); rake = lambda a, b, h, k=.9: [(m * (x) - m * k * y, y) for x, y in ((a, -h), (b, -h), (b, h), (a, h))]
            slab(G, rake(-150, 178, 30), -3, 1.4, "secondary", 1, rake(-145, 173, 26)); slab(G, rake(-148, 176, 28), -3, .6, "steel", 0)
            for x, y in ((-128, 18), (-128, -18), (62, 18), (62, -18)): bolt(G, m * x - m * .9 * y, y, .6, 1.8)
            for i in range(3): slab(G, rake(118 - i * 24, 132 - i * 24, 19), -1, 1.5, "primary", .4)
        slab(Matrix(), [(-336, s * 218), (440, s * 218), (440, s * 226), (-336, s * 226)][::s], 350, 482, "secondary", 1)
        slab(Matrix(), [(-326, s * 210), (326, s * 210), (326, s * 256), (-326, s * 256)][::s], 484, 488, "steel", .8)
        dash(Matrix.Translation((0, s * 90, 625)) @ Matrix.Rotation(math.pi, 4, "X"), (-215, 0), (215, 0), 8, "glow", 0)
    slab(Matrix(), [(-340, -226), (470, -226), (470, 226), (-340, 226)], 340, 350, "rubber", 0); slab(Matrix(), cut(400, 62, 10), 349, 351.5, "grey", .6)
    helm(1)
    for x in (262, -138):
        for y in (-105, 105): chair(x, y, 1)
