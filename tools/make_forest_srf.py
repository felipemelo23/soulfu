#!/usr/bin/env python3
"""Generates datadir/FOREST000.SRF (forest room, invisible walls, one door on the east side).

Run from the repo root:  python3 tools/make_forest_srf.py

Format notes: notes/Room Format.txt.  Numbers are big endian, coordinates are 1/256 ft.
The room must stay inside +-112 ft (the heightmap is 256 ft wide and wraps around).

Why the walls are invisible: exterior wall flag 2 (NO_WALL) selects WALLSET0 base model 2,
which is empty.  Collision does not come from walls but from the heightmap, which is 'very
high' everywhere there is no floor triangle, so the player cannot leave the polygon.
Flag 3 (DOOR) on the east wall makes the door that connects to the town.
"""
import math
import random
import struct
import sys

OUT = sys.argv[1] if len(sys.argv) > 1 else "datadir/FOREST000.SRF"
rnd = random.Random(20261208)

# Size variants: a plopped DDD takes its size from the 2 byte scale in its header (feet = coord *
# scale / 20000), so we make copies of existing models with another scale or shape.
import os
DATADIR = os.path.dirname(os.path.abspath(OUT))
TREE_VARIANTS = [("TREESM.DDD", 15), ("TREE.DDD", 17), ("TREE.DDD", 17), ("TREEMD.DDD", 19), ("TREELG.DDD", 21)]


def ddd_read(name):
    return open(os.path.join(DATADIR, name), "rb").read()


def ddd_write(name, data):
    open(os.path.join(DATADIR, name), "wb").write(data)


def ddd_layout(d):
    """Returns (nv, ntv, nj, nb, vertex_offset, offset_after_triangle_lists)."""
    o = 12
    nv, ntv, nj, nb = struct.unpack_from(">HHHH", d, o)
    o += 8
    vo = o
    o += 9 * nv + 4 * ntv
    for _ in range(4):
        mode = d[o]
        o += 1
        if mode:
            n = struct.unpack_from(">H", d, o + 2)[0]
            o += 4 + 12 * n
    return nv, ntv, nj, nb, vo, o


_tree = ddd_read("TREE.DDD")
assert struct.unpack_from(">H", _tree, 0)[0] == 17
for _name, _scale in TREE_VARIANTS:
    if _name != "TREE.DDD":
        ddd_write(_name, struct.pack(">H", _scale) + _tree[2:])


def squashed(src, scale, zfactor):
    """Copy of a stalagmite with its height reduced: looks like a boulder."""
    d = bytearray(ddd_read(src))
    nv, ntv, nj, nb, vo, _ = ddd_layout(bytes(d))
    struct.pack_into(">H", d, 0, scale)
    for i in range(nv):
        z = struct.unpack_from(">h", d, vo + 9 * i + 4)[0]
        struct.pack_into(">h", d, vo + 9 * i + 4, int(z * zfactor))
    return bytes(d)


ROCKS = [("ROCKA.DDD", "STALAG00.DDD", 6, 0.5), ("ROCKB.DDD", "STALAG02.DDD", 5, 0.5), ("ROCKC.DDD", "STALAG01.DDD", 6, 0.45)]
for _n, _src2, _sc, _zf in ROCKS:
    ddd_write(_n, squashed(_src2, _sc, _zf))





def tree_obj(x, y):
    name = rnd.choice(TREE_VARIANTS)[0]
    return (name, 0x01, 0, rnd.randrange(256), x, y, z_at(x, y, False) - 0.3)

FT = 256  # units per foot


def ft(v):
    return int(round(v * FT))


# ---------------------------------------------------------------------------
# Outline (counter-clockwise).  Organic blob, with a straight 30 ft wall facing +x for the door.
# ---------------------------------------------------------------------------
N = 28
RX, RY = 92.0, 72.0
DOOR_LEN = 30.0
outline = []
for i in range(N):
    a = 2 * math.pi * i / N
    k = 1.0 + rnd.uniform(-0.10, 0.10)
    outline.append([math.cos(a) * RX * k, math.sin(a) * RY * k])

# Door wall: replace the vertices around angle 0 with two vertices on x = DOOR_X, y = -15 / +15.
# CCW order on the east side goes upward (+y), so the wall normal (wy, -wx) points to +x.
DOOR_X = 90.0
outline = [p for p in outline if not (abs(math.atan2(p[1], p[0])) < 0.34)]
# sort by angle (CCW) and insert the door vertices at the start/end of the east side
outline.sort(key=lambda p: math.atan2(p[1], p[0]))
south_east = [DOOR_X, -DOOR_LEN / 2]
north_east = [DOOR_X, DOOR_LEN / 2]
# angles go from -pi..pi; the east side belongs between the last and the first element
outline = [south_east, north_east] + outline  # north_east -> first (angle ~0.34) -> ... -> last -> south_east
# rotate so that the order is CCW starting at south_east: south_east, north_east, then ccw angles from 0.34
# (angles from 0.34 up to pi, then -pi up to -0.34)
tail = [p for p in outline[2:] if math.atan2(p[1], p[0]) >= 0]
head = [p for p in outline[2:] if math.atan2(p[1], p[0]) < 0]
outline = [south_east, north_east] + tail + head

# vertex index of the door wall: wall i goes from vertex i-1 to i, so wall 1 is south_east -> north_east.
DOOR_WALL = 1

# ---------------------------------------------------------------------------
# Vertices: center, rings at 0.33 / 0.66 and the outline
# ---------------------------------------------------------------------------
verts = []   # (x, y, z) in feet
cx, cy = 0.0, 0.0


def z_at(x, y, edge):
    if edge:
        return 0.0
    return 0.45 * math.sin(x * 0.07) * math.cos(y * 0.09) + 0.25 * math.sin(x * 0.19 + y * 0.13)


verts.append((cx, cy, z_at(cx, cy, False)))
ring_idx = []
for s in (0.33, 0.66, 1.0):
    idxs = []
    for (px, py) in outline:
        # a little jitter on the inner rings so it does not look like a perfect web
        jr = 1.0 if s < 0.5 else 2.0
        jx = rnd.uniform(-jr, jr) if s < 1.0 else 0.0
        jy = rnd.uniform(-jr, jr) if s < 1.0 else 0.0
        x, y = px * s + jx, py * s + jy
        verts.append((x, y, z_at(x, y, s == 1.0)))
        idxs.append(len(verts) - 1)
    ring_idx.append(idxs)

n = len(outline)
tris = []  # (a, b, c) vertex indices, CCW seen from above
# center fan
for i in range(n):
    tris.append((0, ring_idx[0][i], ring_idx[0][(i + 1) % n]))
for r in range(2):
    for i in range(n):
        a0, a1 = ring_idx[r][i], ring_idx[r][(i + 1) % n]
        b0, b1 = ring_idx[r + 1][i], ring_idx[r + 1][(i + 1) % n]
        tris.append((a0, b0, b1))
        tris.append((a0, b1, a1))


def tex_uv(v):
    # 20 ft per texture repeat, 256 units per repeat (matches the arena: vertex / 20)
    return (int(round(v[0] * FT / 20.0)), int(round(v[1] * FT / 20.0)))


texverts = []
tv_index = {}


def tv(v):
    uv = tex_uv(v)
    if uv not in tv_index:
        tv_index[uv] = len(texverts)
        texverts.append(uv)
    return tv_index[uv]


# ---------------------------------------------------------------------------
# Texture table
# ---------------------------------------------------------------------------
NOLINE, NOHEIGHT, FLOORTEX, NODRAW, ALPHATRANS, NOSHADOW, PAPERDOLL, SMOOTH = 1, 2, 4, 8, 16, 32, 64, 128
tex_names = [""] * 32
tex_flags = [0] * 32
tex_names[0], tex_flags[0] = "MPFL01A", NOLINE | FLOORTEX           # grass floor
tex_names[1], tex_flags[1] = "MPWL01B", NOLINE | NOHEIGHT           # door frame (walls are empty)
tex_names[2], tex_flags[2] = "MPCP01B", NOLINE | NOHEIGHT
tex_names[3], tex_flags[3] = "MPWL01B", NOLINE | NOHEIGHT
tex_names[4], tex_flags[4] = "MPWL01B", 0
tex_names[5], tex_flags[5] = "MPCP01B", 0
tex_names[6], tex_flags[6] = "MPWL01B", 0
tex_names[7], tex_flags[7] = "MPFL00A", NOLINE | FLOORTEX           # dirt (door floor of lower levels)
tex_names[8], tex_flags[8] = "MPFL01A", NOLINE | FLOORTEX
tex_names[9], tex_flags[9] = "=MPBR01A", NOLINE | ALPHATRANS
tex_names[10], tex_flags[10] = "MPFL00A", NOLINE | FLOORTEX
tex_names[11], tex_flags[11] = "=MPBR00A", NOLINE | ALPHATRANS
tex_names[12], tex_flags[12] = "MPFL05A", NOLINE | FLOORTEX
tex_names[13], tex_flags[13] = "MPBR05A", NOLINE | ALPHATRANS
# plopped DDD models use slots 16+nibble
tex_names[16], tex_flags[16] = "DYELLOW", NOSHADOW | SMOOTH   # tree trunk (solid).  SMOOTH+NOSHADOW makes room_draw fade it when it is in front of the player
tex_names[17], tex_flags[17] = "DGREEN", NOHEIGHT | NOSHADOW | SMOOTH   # leaves (walk under them)
tex_names[18], tex_flags[18] = "DGREEN", NOHEIGHT | NOSHADOW | SMOOTH
tex_names[19], tex_flags[19] = "DYELLOW", NOHEIGHT | NOSHADOW | SMOOTH
tex_names[20], tex_flags[20] = "DRED", NOHEIGHT | NOSHADOW | SMOOTH      # rose head
tex_names[21], tex_flags[21] = "DYELLOW", NOHEIGHT | NOSHADOW | SMOOTH   # yellow rose head
tex_names[22], tex_flags[22] = "MPWL01B", SMOOTH                         # rocks (solid)
tex_names[28], tex_flags[28] = "FLOOR", 13                           # same as arena/town
tex_names[29], tex_flags[29] = "DECAL", 21
tex_names[30], tex_flags[30] = "WATER", 3
tex_names[31], tex_flags[31] = "WATER", 7

# ---------------------------------------------------------------------------
# Objects: (name, b1, team, facing, x, y, z) in feet
# ---------------------------------------------------------------------------
objects = []


def inside(x, y, margin):
    """True if (x,y) is inside the outline shrunk by margin feet (approx: radial test)."""
    ang = math.atan2(y, x)
    d = math.hypot(x, y)
    best, bd = None, 1e9
    for (px, py) in outline:
        da = abs((math.atan2(py, px) - ang + math.pi) % (2 * math.pi) - math.pi)
        if da < bd:
            bd, best = da, math.hypot(px, py)
    return d < best - margin


def far_enough(x, y, d, items):
    return all(math.hypot(x - ox, y - oy) >= d for (ox, oy) in items)


placed = []
# Trees all around the edge (they hide the invisible wall and the void behind it)
for i in range(n):
    (px, py), (qx, qy) = outline[i], outline[(i + 1) % n]
    seg = math.hypot(qx - px, qy - py)
    steps = max(1, int(seg / 16.0))
    for s in range(steps):
        t = (s + rnd.uniform(0.2, 0.8)) / steps
        x, y = px + (qx - px) * t, py + (qy - py) * t
        l = math.hypot(x, y) or 1.0
        inward = rnd.uniform(2.0, 5.0)
        x, y = x - x / l * inward, y - y / l * inward
        # keep the door clear
        if x > DOOR_X - 22 and abs(y) < DOOR_LEN / 2 + 8:
            continue
        if far_enough(x, y, 9.0, placed):
            placed.append((x, y))
            objects.append(tree_obj(x, y))
# scattered trees inside, leaving a clearing near the door and the middle
for _ in range(60):
    r = rnd.uniform(0.15, 0.95)
    a = rnd.uniform(0, 2 * math.pi)
    x, y = math.cos(a) * RX * r, math.sin(a) * RY * r
    if not inside(x, y, 9.0):
        continue
    if x > DOOR_X - 38 and abs(y) < 26:           # clearing in front of the door
        continue
    if math.hypot(x, y) < 14:                     # small glade in the middle
        continue
    if far_enough(x, y, 18.0, placed):
        placed.append((x, y))
        objects.append(tree_obj(x, y))

trees = len(objects)
# Bushes
bushes = 0
for _ in range(400):
    a = rnd.uniform(0, 2 * math.pi)
    r = rnd.uniform(0.2, 1.0)
    x, y = math.cos(a) * RX * r, math.sin(a) * RY * r
    if not inside(x, y, 5.0):
        continue
    if x > DOOR_X - 30 and abs(y) < 20:
        continue
    if far_enough(x, y, 6.5, placed):
        placed.append((x, y))
        objects.append(("BUSH.DDD", 0x11, 0x11, 0, x, y, z_at(x, y, False)))
        bushes += 1
        if bushes >= 12:
            break

# Rocks: a big one with a couple of small ones next to it
rocks = 0
for _ in range(200):
    a = rnd.uniform(0, 2 * math.pi)
    r = rnd.uniform(0.25, 0.95)
    x, y = math.cos(a) * RX * r, math.sin(a) * RY * r
    if not inside(x, y, 8.0) or (x > DOOR_X - 30 and abs(y) < 20) or math.hypot(x, y) < 10:
        continue
    if not far_enough(x, y, 9.0, placed):
        continue
    placed.append((x, y))
    big = rnd.choice(["ROCKB.DDD", "ROCKC.DDD"])
    objects.append((big, 0x66, 0x66, rnd.randrange(256), x, y, z_at(x, y, False) - 0.2))
    for _k in range(rnd.randint(1, 2)):
        ox, oy = x + rnd.uniform(-4.5, 4.5), y + rnd.uniform(-4.5, 4.5)
        if inside(ox, oy, 4.0) and far_enough(ox, oy, 3.0, placed):
            placed.append((ox, oy))
            objects.append(("ROCKA.DDD", 0x66, 0x66, rnd.randrange(256), ox, oy, z_at(ox, oy, False) - 0.1))
    rocks += 1
    if rocks >= 9:
        break

# Sprites (PFLUFF particles, see datadir/PFLUFF.SRC): 4 blue flower, 5 yellow flower, 6/7 mushrooms,
# 8/9 small rocks.  Flowers come in patches, the rest is scattered.
SPRITE_H = 1.2          # half of the sprite size: the particle position is its center
flowers = 0
for _ in range(60):
    a = rnd.uniform(0, 2 * math.pi)
    r = rnd.uniform(0.15, 0.9)
    cx_, cy_ = math.cos(a) * RX * r, math.sin(a) * RY * r
    if not inside(cx_, cy_, 10.0) or (cx_ > DOOR_X - 30 and abs(cy_) < 12):
        continue
    kind = rnd.choice([4, 5])
    pts = []
    for _k in range(rnd.randint(4, 7)):
        x, y = cx_ + rnd.uniform(-4.0, 4.0), cy_ + rnd.uniform(-4.0, 4.0)
        if inside(x, y, 6.0) and far_enough(x, y, 3.0, placed) and far_enough(x, y, 1.8, pts):
            pts.append((x, y))
            objects.append(("PFLUFF.RUN", 0xF0 | kind, 0, 0, x, y, z_at(x, y, False) + SPRITE_H))
            flowers += 1
    if flowers >= 40:
        break
extras = 0
for _ in range(300):
    a = rnd.uniform(0, 2 * math.pi)
    r = rnd.uniform(0.1, 0.95)
    x, y = math.cos(a) * RX * r, math.sin(a) * RY * r
    if not inside(x, y, 6.0) or (x > DOOR_X - 30 and abs(y) < 12):
        continue
    if far_enough(x, y, 4.0, placed):
        placed.append((x, y))
        objects.append(("PFLUFF.RUN", 0xF0 | rnd.choice([6, 7, 8, 9]), 0, 0, x, y, z_at(x, y, False) + SPRITE_H))
        extras += 1
        if extras >= 30:
            break

# Mushrooms (character) and flowers are optional decoration; kept out to stay under MAX_CHARACTER.

# Decal near the door, like the other rooms have
# (no decal: it would need the DECAL02 model; the door already has its own frame)

# ---------------------------------------------------------------------------
# Serialise
# ---------------------------------------------------------------------------


def s16(v):
    v = int(v)
    assert -32768 <= v <= 32767, v
    return struct.pack(">h", v)


def u16(v):
    return struct.pack(">H", v)


def u32(v):
    return struct.pack(">I", v)


vertex_blob = u16(len(verts)) + b"".join(s16(ft(x)) + s16(ft(y)) + s16(ft(z)) for x, y, z in verts)

# triangles per texture + texvertices
tri_by_tex = {0: []}
for (a, b, c) in tris:
    tri_by_tex[0].append((a, b, c))
tri_blob = b""
tv_blob_pairs = []
for t in range(32):
    lst = tri_by_tex.get(t, [])
    tri_blob += u16(len(lst))
    for (a, b, c) in lst:
        for vi in (a, b, c):
            tri_blob += u16(vi) + u16(tv(verts[vi]))
texvert_blob = u16(len(texverts)) + b"".join(s16(u) + s16(v) for u, v in texverts)

# exterior wall: base vertices of the outline ring, in order
outline_start = ring_idx[2][0]
ext_blob = u16(n)
for i in range(n):
    flag = 2                          # NO_WALL => nothing is drawn
    if i == DOOR_WALL:
        flag = 3                      # DOOR
    ext_blob += u16(ring_idx[2][i]) + bytes([flag])

tex_blob = bytes(tex_flags) + b"".join(nm.encode("latin1")[:8].ljust(8, b"\0") for nm in tex_names)

wp_blob = bytes([0, 0]) + u16(0)           # 0 waypoints, 0 waypoint lines
bridge_blob = bytes([0, 255])


# minimap: ear clipping of the outline polygon (CCW)
def ear_clip(idx):
    pts = {i: (verts[i][0], verts[i][1]) for i in idx}
    poly = list(idx)
    out = []

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    def in_tri(p, a, b, c):
        return cross(a, b, p) >= 0 and cross(b, c, p) >= 0 and cross(c, a, p) >= 0

    guard = 0
    while len(poly) > 3 and guard < 10000:
        guard += 1
        for k in range(len(poly)):
            a, b, c = poly[k - 1], poly[k], poly[(k + 1) % len(poly)]
            if cross(pts[a], pts[b], pts[c]) <= 0:
                continue
            if any(in_tri(pts[p], pts[a], pts[b], pts[c]) for p in poly if p not in (a, b, c)):
                continue
            out.append((a, b, c))
            poly.pop(k)
            break
        else:
            break
    out.append(tuple(poly))
    return out


mm = ear_clip(ring_idx[2])
mm_blob = u16(len(mm)) + b"".join(u16(a) + u16(b) + u16(c) for a, b, c in mm)


def obj_entry(name, b1, team, facing, x, y, z):
    nm = name.encode("latin1")
    assert len(nm) <= 12, name
    return nm.ljust(13, b"\0") + bytes([b1, team, facing]) + s16(ft(x)) + s16(ft(y)) + s16(ft(z))


og_blob = u16(1) + u16(len(objects)) + b"".join(obj_entry(*o) for o in objects)

# assemble
header_len = 96
off = header_len
offs = {}
body = b""


def add(key, blob):
    global body, off
    offs[key] = off + len(body)
    body += blob


add("vertex", vertex_blob)
add("texvertex", texvert_blob)
add("triangle", tri_blob)
add("exterior", ext_blob)
add("texture", tex_blob)
add("waypoint", wp_blob)
add("bridge", bridge_blob)
add("minimap", mm_blob)
add("object", og_blob)

name = b"The Forest"
header = name.ljust(32, b"\0")
header += bytes([255, 0, 0, 0, 2, 4, 11, 12])  # flags, water type, water level (0 = -50ft = off), box item, random monsters
header += u32(offs["vertex"]) + u32(offs["texvertex"]) + u32(offs["triangle"]) + u32(offs["exterior"])
header += u32(offs["texture"]) + u32(0) + u32(offs["waypoint"]) + u32(offs["bridge"])
header += u32(offs["minimap"]) + u32(offs["object"]) + u32(0)
header = header.ljust(header_len, b"\0")

data = header + body
with open(OUT, "wb") as f:
    f.write(data)
print(f"{OUT}: {len(data)} bytes, {len(verts)} vertices, {len(tris)} triangles, outline {n} walls, "
      f"{trees} trees, {bushes} bushes, {rocks} rocks, {flowers} flowers, {extras} mushrooms/pebbles, door wall index {DOOR_WALL}")
