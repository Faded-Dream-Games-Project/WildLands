#!/usr/bin/env python3
"""Placeholder glTF rigs for WildLands (Python standard library only).

Writes skinned GLB models with animations into assets/models/rigs/ and the
distance "cards" (impostor sprites) into assets/textures/entities/. Every
model follows the drop-in rules documented in assets/models/rigs/README.md:
one unit is one block, +Y is up, the model faces -Z, the origin is at the
feet (critters) and animations are named idle/walk/run/attack/hit/die.

Usage: python3 tools/gen_models.py
"""
import json
import math
import os
import struct
import sys
import zlib

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
RIG_DIR = os.path.join(ROOT, "assets", "models", "rigs")
ENTITY_DIR = os.path.join(ROOT, "assets", "textures", "entities")

# ------------------------------------------------------------------ math ----
# Quaternions are (w, x, y, z) in this file; glTF stores (x, y, z, w), which
# gltf_quat() produces at the boundary. Transforms are dicts with t, q, s.


def quat_axis(axis, degrees):
    half = math.radians(degrees) * 0.5
    n = math.sqrt(sum(a * a for a in axis)) or 1.0
    return (math.cos(half), *(math.sin(half) * a / n for a in axis))


def quat_mul(a, b):
    aw, ax, ay, az = a
    bw, bx, by, bz = b
    return (aw * bw - ax * bx - ay * by - az * bz,
            aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw)


def quat_conj(q):
    return (q[0], -q[1], -q[2], -q[3])


def quat_rotate(q, v):
    x, y, z = v
    qv = (0.0, x, y, z)
    r = quat_mul(quat_mul(q, qv), quat_conj(q))
    return r[1:]


def gltf_quat(q):
    """(w, x, y, z) -> glTF's (x, y, z, w) order."""
    return [q[1], q[2], q[3], q[0]]


def trs(t=(0, 0, 0), q=(1, 0, 0, 0), s=(1, 1, 1)):
    return {"t": tuple(float(c) for c in t), "q": tuple(float(c) for c in q),
            "s": tuple(float(c) for c in s)}


def compose(parent, local):
    """Global transform of `local` under `parent` (both TRS dicts)."""
    t = quat_rotate(parent["q"], tuple(parent["s"][i] * local["t"][i] for i in range(3)))
    return trs(tuple(parent["t"][i] + t[i] for i in range(3)), quat_mul(parent["q"], local["q"]),
               tuple(parent["s"][i] * local["s"][i] for i in range(3)))


def mat_mul(a, b):
    out = [0.0] * 16
    for c in range(4):
        for r in range(4):
            out[c * 4 + r] = sum(a[k * 4 + r] * b[c * 4 + k] for k in range(4))
    return out


def trs_matrix(tr):
    """Column-major 4x4 matrix of a TRS transform."""
    w, x, y, z = tr["q"]
    sx, sy, sz = tr["s"]
    rot = [1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y), 0,
           2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x), 0,
           2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y), 0,
           0, 0, 0, 1]
    scale = [sx, 0, 0, 0, 0, sy, 0, 0, 0, 0, sz, 0, 0, 0, 0, 1]
    trans = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, tr["t"][0], tr["t"][1], tr["t"][2], 1]
    return mat_mul(trans, mat_mul(rot, scale))


def trs_inverse(tr):
    """Inverse of a TRS transform as a column-major matrix: S^-1 R^-1 T^-1."""
    w, x, y, z = tr["q"]
    rot_inv = [1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y), 0,
               2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x), 0,
               2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y), 0,
               0, 0, 0, 1]
    sx, sy, sz = tr["s"]
    scale_inv = [1 / sx, 0, 0, 0, 0, 1 / sy, 0, 0, 0, 0, 1 / sz, 0, 0, 0, 0, 1]
    tx, ty, tz = tr["t"]
    trans_inv = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -tx, -ty, -tz, 1]
    return mat_mul(scale_inv, mat_mul(rot_inv, trans_inv))


# --------------------------------------------------------------- GLB writer --
FLOAT, UBYTE, USHORT, UINT = 5126, 5121, 5123, 5125
ARRAY, ELEMENT_ARRAY = 34962, 34963


class Glb:
    def __init__(self):
        self.bin = bytearray()
        self.views = []
        self.accessors = []
        self.nodes = []
        self.meshes = []
        self.materials = []
        self.textures = []
        self.images = []
        self.samplers = []
        self.animations = []
        self.skins = []
        self.node_offset = 0 # added to track node indices (bones start at node 1)

    def data(self, raw, target=None):
        """Appends bytes to the binary buffer and returns a bufferView index."""
        while len(self.bin) % 4:
            self.bin.append(0)
        view = {"buffer": 0, "byteOffset": len(self.bin), "byteLength": len(raw)}
        if target:
            view["target"] = target
        self.bin += raw
        self.views.append(view)
        return len(self.views) - 1

    def accessor(self, values, columns, kind, target=None):
        """Adds a float accessor (columns components per element)."""
        flat = [float(c) for v in values for c in v]
        raw = struct.pack("<%df" % len(flat), *flat)
        self.accessors.append({"bufferView": self.data(raw, target), "componentType": kind,
                               "count": len(values), "type": {1: "SCALAR", 2: "VEC2", 3: "VEC3",
                                                              4: "VEC4", 16: "MAT4"}[columns]})
        return len(self.accessors) - 1

    def short_accessor(self, values):
        raw = struct.pack("<%dH" % len(values), *values)
        self.accessors.append({"bufferView": self.data(raw, ELEMENT_ARRAY), "componentType": USHORT,
                               "count": len(values), "type": "SCALAR"})
        return len(self.accessors) - 1

    def byte_accessor(self, values):
        raw = bytes(values)
        self.accessors.append({"bufferView": self.data(raw, ARRAY), "componentType": UBYTE,
                               "count": len(values) // 4, "type": "VEC4"})
        return len(self.accessors) - 1

    def image(self, png, name):
        view = self.data(png)
        self.images.append({"name": name, "bufferView": view, "mimeType": "image/png"})
        self.textures.append({"sampler": 0, "source": len(self.images) - 1})
        return len(self.textures) - 1

    def animation(self, name, tracks):
        """tracks: {node index: {"t": [(time, xyz)], "q": [(time, qwxyz)], "s": [...]}}."""
        channels, samplers = [], []
        for node, paths in tracks.items():
            for path, key in (("translation", "t"), ("rotation", "q"), ("scale", "s")):
                if key not in paths:
                    continue
                keys = paths[key]
                times = self.accessor([(k[0],) for k in keys], 1, FLOAT)
                if path == "rotation":
                    out = self.accessor([gltf_quat(k[1]) for k in keys], 4, FLOAT)
                else:
                    out = self.accessor([k[1] for k in keys], 3, FLOAT)
                samplers.append({"input": times, "output": out, "interpolation": "LINEAR"})
                channels.append({"sampler": len(samplers) - 1, "target": {"node": node + self.node_offset, "path": path}})
        self.animations.append({"name": name, "channels": channels, "samplers": samplers})

    def write(self, path):
        gltf = {"asset": {"version": "2.0", "generator": "WildLands gen_models.py"},
                "scene": 0, "scenes": [{"nodes": [0]}], "nodes": self.nodes, "meshes": self.meshes,
                "skins": self.skins, "materials": self.materials, "animations": self.animations,
                "accessors": self.accessors, "bufferViews": self.views,
                "buffers": [{"byteLength": len(self.bin)}]}
        if self.images:
            gltf.update({"images": self.images, "textures": self.textures, "samplers": self.samplers})
        js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
        js += b" " * (-len(js) % 4)
        self.bin += b"\0" * (-len(self.bin) % 4)
        total = 12 + 8 + len(js) + 8 + len(self.bin)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(struct.pack("<III", 0x46546C67, 2, total))
            f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
            f.write(struct.pack("<II", len(self.bin), 0x004E4942) + self.bin)
        return total


# --------------------------------------------------------------- mesh tools --
# Faces: normal, four corners (CCW from outside) as unit-cube offsets.
FACES = [
    ((1, 0, 0), ((1, 0, 1), (1, 0, 0), (1, 1, 0), (1, 1, 1))),
    ((-1, 0, 0), ((0, 0, 0), (0, 0, 1), (0, 1, 1), (0, 1, 0))),
    ((0, 1, 0), ((0, 1, 1), (1, 1, 1), (1, 1, 0), (0, 1, 0))),
    ((0, -1, 0), ((0, 0, 0), (1, 0, 0), (1, 0, 1), (0, 0, 1))),
    ((0, 0, -1), ((1, 0, 0), (0, 0, 0), (0, 1, 0), (1, 1, 0))),  # front (-Z)
    ((0, 0, 1), ((0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1))),
]
UV = ((0, 1), (1, 1), (1, 0), (0, 0))  # corners in face order, texture v runs down


class Skin:
    """A skinned mesh under construction: rigid boxes bound to one bone each.
    Box coordinates are given in the bone's own frame; vertices are stored in
    model space (the bind pose), which is what glTF skinning expects. The
    placeholder rigs have identity bind rotations and unit scale, so a bone's
    frame is its global bind position."""

    def __init__(self, bones):
        self.pos, self.nrm, self.uv, self.joints, self.weights, self.idx = [], [], [], [], [], []
        self.globals = []
        for i, (name, parent, tr) in enumerate(bones):
            self.globals.append(tr if parent < 0 else compose(self.globals[parent], tr))

    def box(self, bone, lo, hi, uv_rects):
        """Box from lo to hi in the bone's frame. uv_rects: six (u0, v0, u1, v1)
        rectangles in face order, or one for all faces."""
        rects = uv_rects * 6 if len(uv_rects) == 1 else uv_rects
        origin = self.globals[bone]["t"]
        lo = tuple(lo[i] + origin[i] for i in range(3))
        hi = tuple(hi[i] + origin[i] for i in range(3))
        base = len(self.pos)
        for (normal, corners), rect in zip(FACES, rects):
            u0, v0, u1, v1 = rect
            for k, c in enumerate(corners):
                self.pos.append((lo[0] + c[0] * (hi[0] - lo[0]), lo[1] + c[1] * (hi[1] - lo[1]),
                                 lo[2] + c[2] * (hi[2] - lo[2])))
                self.nrm.append(normal)
                self.uv.append((u0 + UV[k][0] * (u1 - u0), v0 + UV[k][1] * (v1 - v0)))
                self.joints += [bone, 0, 0, 0]
                self.weights += [1.0, 0.0, 0.0, 0.0]
            self.idx += [base, base + 1, base + 2, base, base + 2, base + 3]
            base += 4

    def add_to(self, glb, material):
        prims = [{"attributes": {"POSITION": glb.accessor(self.pos, 3, FLOAT, ARRAY),
                                 "NORMAL": glb.accessor(self.nrm, 3, FLOAT, ARRAY),
                                 "TEXCOORD_0": glb.accessor(self.uv, 2, FLOAT, ARRAY),
                                 "JOINTS_0": glb.byte_accessor(self.joints),
                                 "WEIGHTS_0": glb.accessor([tuple(self.weights[i:i + 4])
                                                            for i in range(0, len(self.weights), 4)], 4, FLOAT, ARRAY)},
                  "indices": glb.short_accessor(self.idx), "material": material}]
        glb.meshes.append({"primitives": prims})
        return len(glb.meshes) - 1


def node_dict(tr, name, children):
    d = {"name": name, "translation": list(tr["t"]), "rotation": gltf_quat(tr["q"]), "scale": list(tr["s"])}
    if children:
        d["children"] = children
    return d


def build_rig(glb, bones, skin, material):
    """Adds the skeleton and the skinned mesh. Layout: node 0 is an identity
    "model" node carrying the mesh and the skin; the bones follow as nodes
    1..N (bone index + 1), the first bone being a child of the model node and
    the root of the skeleton. raylib bakes the mesh node's transform into the
    vertices, so that node must stay at the origin."""
    mesh = skin.add_to(glb, material)
    ibm = glb.accessor([tuple(m) for m in (trs_inverse(g) for g in skin.globals)], 16, FLOAT)
    nodes = []
    glb.node_offset = 1
    glb.nodes.append({"name": "model", "mesh": mesh, "skin": 0})
    for i, (name, parent, tr) in enumerate(bones):
        glb.nodes.append(node_dict(tr, name, []))
        nodes.append(i + 1)
    for i, (name, parent, tr) in enumerate(bones):
        if parent >= 0:
            glb.nodes[parent + 1].setdefault("children", []).append(i + 1)
        else:
            glb.nodes[0].setdefault("children", []).append(i + 1)
    glb.skins.append({"joints": nodes, "inverseBindMatrices": ibm, "skeleton": nodes[0]})
    return nodes


# --------------------------------------------------------------- textures ----
def write_png(path, rows):
    h, w = len(rows), len(rows[0])
    raw = bytearray()
    for row in rows:
        raw.append(0)
        for p in row:
            raw.extend(p)

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


def read_png_rgba(path):
    """Decodes an 8-bit RGBA, non-interlaced PNG (the format our tools write)."""
    data = open(path, "rb").read()
    pos, idat, width, height = 8, b"", 0, 0
    while pos < len(data):
        length, tag = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if tag == b"IHDR":
            width, height, depth, ctype = struct.unpack(">IIBB", body[:10])
            assert depth == 8 and ctype == 6, "expected 8-bit RGBA PNG"
        elif tag == b"IDAT":
            idat += body
        pos += 12 + length
    raw = zlib.decompress(idat)
    stride = width * 4
    return [[tuple(raw[y * (stride + 1) + 1 + x * 4:y * (stride + 1) + 1 + x * 4 + 4]) for x in range(width)]
            for y in range(height)]


def pixel_texture(pixels, name, glb):
    """Embeds a 2D array of RGBA tuples as the model texture."""
    rows = [[tuple(p) for p in row] for row in pixels]
    path = os.path.join(RIG_DIR, ".tmp_%s.png" % name)
    write_png(path, rows)
    png = open(path, "rb").read()
    os.remove(path)
    return glb.image(png, name)


# ---------------------------------------------------------------- critters ---
# Texture layout: 32x16 like the shipped critter textures. Left tile = body
# skin, right tile = face. Boxes map whole tiles onto their faces.
BODY_TILE = (0, 0, 0.5, 1)
FACE_TILE = (0.5, 0, 1, 1)
LEG_TILE = (0, 0.5, 0.25, 1)


def critter_pixels(base, shade, belly, eye):
    """32x16 pixel art: body tile (left), face tile (right)."""
    px = [[(0, 0, 0, 0)] * 32 for _ in range(16)]
    for y in range(16):
        for x in range(16):
            c = base if (x + y) % 7 else shade
            if y > 11:
                c = belly
            px[y][x] = c
    for y in range(16):
        for x in range(16, 32):
            c = base if (x + y) % 5 else shade
            px[y][x] = c
    for ex in (4, 11):  # eyes and mouth belong to the face tile (x >= 16)
        for dy in range(2):
            for dx in range(2):
                px[6 + dy][16 + ex + dx] = eye
    for x in range(6, 10):
        px[11][16 + x] = shade
    return px


def critter_card(base, shade, belly, eye):
    """32x32 side-view sprite for the distance impostor (faces left)."""
    px = [[(0, 0, 0, 0)] * 32 for _ in range(32)]
    for y in range(11, 20):
        for x in range(6, 27):
            px[y][x] = base if (x + y) % 7 else shade
    for y in range(20, 22):
        for x in range(8, 25):
            px[y][x] = belly
    for y in range(6, 15):
        for x in range(0, 9):
            px[y][x] = base if (x + y) % 5 else shade
    px[8][2] = px[8][3] = eye
    for lx in (8, 13, 19, 24):
        for y in range(22, 31):
            for x in range(lx, lx + 3):
                px[y][x] = shade
    return px


CRITTER_BONES = [
    ("root", -1, trs((0, 0.45, 0))),
    ("body", 0, trs()),
    ("head", 0, trs((0, 0.12, -0.42))),
    ("leg_fl", 0, trs((-0.2, -0.2, -0.3))),
    ("leg_fr", 0, trs((0.2, -0.2, -0.3))),
    ("leg_bl", 0, trs((-0.2, -0.2, 0.3))),
    ("leg_br", 0, trs((0.2, -0.2, 0.3))),
    ("attach_back", 0, trs((0, 0.3, 0.05))),
    ("attach_head", 2, trs((0, 0.3, 0))),
]
ROOT, BODY, HEAD, LEG_FL, LEG_FR, LEG_BL, LEG_BR = range(7)

# Body shapes of the roster, in bone space (blocks). body and head are
# (width, height, length); front legs double as arms for bipeds (arms=True).
BEASTS = {
    "critter_white": dict(colours=((238, 236, 228, 255), (214, 210, 200, 255), (250, 248, 242, 255), (40, 40, 60, 255)),
                          body=(.56, .5, .84), head=(.42, .42, .42), head_off=(0, .12, -.42), leg=(.16, .25),
                          leg_pos=(.2, .2, .3), arms=False),
    "critter_pink": dict(colours=((236, 160, 186, 255), (210, 128, 158, 255), (248, 196, 212, 255), (60, 30, 50, 255)),
                         body=(.56, .5, .84), head=(.42, .42, .42), head_off=(0, .12, -.42), leg=(.16, .25),
                         leg_pos=(.2, .2, .3), arms=False),
    "sheep": dict(colours=((245, 244, 240, 255), (222, 220, 214, 255), (250, 250, 248, 255), (30, 30, 40, 255)),
                  body=(.8, .6, 1.1), head=(.42, .42, .45), head_off=(0, .1, -.62), leg=(.18, .45), leg_pos=(.28, .2, .4),
                  arms=False),
    "pig": dict(colours=((236, 150, 160, 255), (210, 120, 134, 255), (246, 186, 194, 255), (40, 30, 40, 255)),
                body=(.7, .55, 1), head=(.45, .4, .4), head_off=(0, -.02, -.58), leg=(.17, .3), leg_pos=(.22, .15, .32),
                arms=False),
    "cow": dict(colours=((120, 86, 60, 255), (96, 66, 46, 255), (240, 236, 228, 255), (30, 24, 20, 255)),
                body=(.85, .7, 1.3), head=(.5, .5, .5), head_off=(0, .1, -.78), leg=(.2, .65), leg_pos=(.28, .25, .48),
                arms=False),
    "chicken": dict(colours=((245, 240, 230, 255), (220, 210, 190, 255), (255, 252, 246, 255), (20, 20, 30, 255)),
                    body=(.45, .5, .55), head=(.3, .3, .3), head_off=(0, .2, -.3), leg=(.07, .3), leg_pos=(.12, .2, 0),
                    arms=True, arm=(.06, .2)),
    "rabbit": dict(colours=((200, 180, 160, 255), (170, 148, 128, 255), (240, 232, 222, 255), (40, 30, 50, 255)),
                   body=(.4, .4, .55), head=(.3, .28, .3), head_off=(0, .15, -.3), leg=(.08, .2), leg_pos=(.13, .15, .18),
                   arms=False),
    "wolf": dict(colours=((140, 138, 134, 255), (110, 108, 104, 255), (200, 196, 190, 255), (40, 30, 30, 255)),
                 body=(.5, .45, 1), head=(.4, .35, .45), head_off=(0, .1, -.55), leg=(.13, .45), leg_pos=(.17, .2, .35),
                 arms=False),
    "horse": dict(colours=((140, 92, 54, 255), (110, 70, 40, 255), (200, 170, 130, 255), (30, 20, 20, 255)),
                  body=(.65, .7, 1.5), head=(.35, .4, .6), head_off=(0, .35, -.8), leg=(.15, .85), leg_pos=(.22, .3, .55),
                  arms=False),
    "crawler": dict(colours=((60, 50, 70, 255), (40, 32, 50, 255), (90, 70, 110, 255), (220, 60, 60, 255)),
                    body=(1.2, .4, 1.2), head=(.4, .3, .4), head_off=(0, .05, -.7), leg=(.12, .45), leg_pos=(.5, .1, .45),
                    arms=False),
    "archer": dict(colours=((226, 222, 210, 255), (190, 184, 170, 255), (240, 238, 230, 255), (20, 20, 20, 255)),
                   body=(.5, .7, .3), head=(.35, .35, .35), head_off=(0, .42, 0), leg=(.12, .75), leg_pos=(.14, .3, 0),
                   arms=True, arm=(.08, .5)),
    "stalker": dict(colours=((60, 41, 61, 255), (40, 26, 42, 255), (90, 60, 90, 255), (255, 120, 40, 255)),
                    body=(.6, .9, .35), head=(.4, .4, .4), head_off=(0, .55, 0), leg=(.15, .95), leg_pos=(.17, .4, 0),
                    arms=True, arm=(.1, .6)),
    # Villagers and guards share the archer's upright build with their own colours.
    "villager": dict(colours=((168, 112, 72, 255), (120, 78, 50, 255), (226, 196, 160, 255), (30, 24, 20, 255)),
                     body=(.5, .7, .3), head=(.35, .35, .35), head_off=(0, .42, 0), leg=(.12, .75), leg_pos=(.14, .3, 0),
                     arms=True, arm=(.08, .5)),
    "guard": dict(colours=((96, 108, 124, 255), (64, 74, 88, 255), (210, 214, 222, 255), (20, 20, 20, 255)),
                  body=(.5, .7, .3), head=(.35, .35, .35), head_off=(0, .42, 0), leg=(.12, .75), leg_pos=(.14, .3, 0),
                  arms=True, arm=(.09, .5)),
}


def beast_bones(spec):
    """Bones for a body shape: the feet rest on y = 0."""
    lx, ly, lz = spec["leg_pos"]
    leg_len = spec["leg"][1]
    return [
        ("root", -1, trs((0, ly + leg_len, 0))),
        ("body", 0, trs()),
        ("head", 0, trs(spec["head_off"])),
        ("leg_fl", 0, trs((-lx, -ly, -lz))),
        ("leg_fr", 0, trs((lx, -ly, -lz))),
        ("leg_bl", 0, trs((-lx, -ly, lz))),
        ("leg_br", 0, trs((lx, -ly, lz))),
        ("attach_back", 0, trs((0, spec["body"][1] * 0.5, .05))),
        ("attach_head", 2, trs((0, spec["head"][1] * 0.5, 0))),
    ]


def beast_skin(bones, spec):
    skin = Skin(bones)
    bw, bh, bl = spec["body"]
    hw, hh, hl = spec["head"]
    skin.box(BODY, (-bw / 2, -bh / 2, -bl / 2), (bw / 2, bh / 2, bl / 2), [BODY_TILE])
    skin.box(HEAD, (-hw / 2, -hh / 2, -hl / 2), (hw / 2, hh / 2, hl / 2),
             [BODY_TILE, BODY_TILE, BODY_TILE, BODY_TILE, FACE_TILE, BODY_TILE])
    t, length = spec["leg"]
    for leg in (LEG_BL, LEG_BR):
        skin.box(leg, (-t, -length, -t), (t, 0, t), [LEG_TILE])
    if spec.get("arms"):
        at, al = spec["arm"]
        for leg in (LEG_FL, LEG_FR):  # arms hang from the shoulder joints
            skin.box(leg, (-at, -al, -at), (at, 0, at), [BODY_TILE])
    else:
        for leg in (LEG_FL, LEG_FR):
            skin.box(leg, (-t, -length, -t), (t, 0, t), [LEG_TILE])
    return skin


def key(tracks, node, path, keys):
    tracks.setdefault(node, {})[path] = keys


def critter_animations(glb):
    q = quat_axis
    # idle: a slow breath and a look around.
    t = {}
    key(t, ROOT, "t", [(0, (0, 0.45, 0)), (1, (0, 0.465, 0)), (2, (0, 0.45, 0))])
    key(t, HEAD, "q", [(0, q((0, 1, 0), 0)), (0.7, q((0, 1, 0), 12)), (1.4, q((0, 1, 0), -10)), (2, q((0, 1, 0), 0))])
    glb.animation("idle", t)
    # walk: diagonal leg pairs, body bobbing twice per cycle.
    for name, period, swing, bob, lean in (("walk", 0.8, 32, 0.025, 0), ("run", 0.5, 52, 0.05, 8)):
        t = {}
        half = period / 2
        # Diagonal legs move together; the other pair is half a cycle behind.
        for leg, phase in ((LEG_FL, 0), (LEG_BR, 0), (LEG_FR, 1), (LEG_BL, 1)):
            key(t, leg, "q", [(k * period / 4, q((1, 0, 0), swing * math.sin(k * math.pi / 2 + phase * math.pi)))
                              for k in range(5)])
        key(t, ROOT, "t", [(0, (0, 0.45, 0)), (period / 4, (0, 0.45 + bob, 0)), (half, (0, 0.45, 0)),
                           (3 * period / 4, (0, 0.45 + bob, 0)), (period, (0, 0.45, 0))])
        if lean:
            key(t, BODY, "q", [(0, q((1, 0, 0), lean)), (period, q((1, 0, 0), lean))])
        glb.animation(name, t)
    # attack: a lunge with the head.
    t = {}
    key(t, ROOT, "t", [(0, (0, 0.45, 0)), (0.2, (0, 0.47, -0.18)), (0.6, (0, 0.45, 0))])
    key(t, HEAD, "q", [(0, q((1, 0, 0), 0)), (0.15, q((1, 0, 0), -35)), (0.35, q((1, 0, 0), 25)), (0.6, q((1, 0, 0), 0))])
    glb.animation("attack", t)
    # hit: recoil backwards.
    t = {}
    key(t, ROOT, "t", [(0, (0, 0.45, 0)), (0.1, (0, 0.45, 0.12)), (0.4, (0, 0.45, 0))])
    key(t, ROOT, "q", [(0, q((1, 0, 0), 0)), (0.1, q((1, 0, 0), 14)), (0.4, q((1, 0, 0), 0))])
    glb.animation("hit", t)
    # die: fall over onto the right side and stay down.
    t = {}
    fall = [(0.0, 0), (0.15, 20), (0.3, 45), (0.45, 72), (0.6, 90), (1.2, 90)]
    key(t, ROOT, "q", [(time, q((0, 0, 1), angle)) for time, angle in fall])
    key(t, ROOT, "t", [(0.0, (0, 0.45, 0)), (0.15, (0, 0.45, 0)), (0.45, (0.18, 0.35, 0)), (0.6, (0.26, 0.21, 0)),
                       (1.2, (0.26, 0.21, 0))])
    key(t, HEAD, "q", [(0.0, q((1, 0, 0), 0)), (0.6, q((1, 0, 0), 20)), (1.2, q((1, 0, 0), 20))])
    glb.animation("die", t)


def make_beast(name, spec):
    base, shade, belly, eye = spec["colours"]
    glb = Glb()
    glb.samplers = [{"magFilter": 9728, "minFilter": 9728, "wrapS": 33071, "wrapT": 33071}]
    tex = pixel_texture(critter_pixels(base, shade, belly, eye), name, glb)
    glb.materials = [{"name": "fur", "pbrMetallicRoughness": {"baseColorTexture": {"index": tex},
                                                               "metallicFactor": 0.0, "roughnessFactor": 1.0},
                      "alphaMode": "MASK", "alphaCutoff": 0.5, "doubleSided": False}]
    bones = beast_bones(spec)
    build_rig(glb, bones, beast_skin(bones, spec), 0)
    critter_animations(glb)
    size = glb.write(os.path.join(RIG_DIR, "%s.glb" % name))
    write_png(os.path.join(ENTITY_DIR, "%s_card.png" % name), critter_card(base, shade, belly, eye))
    return size


# ------------------------------------------------------------------- hand ---
HAND_BONES = [
    ("arm", -1, trs((0.42, -0.5, -0.4))),
    ("hand", 0, trs((0, 0.26, -0.18))),
    ("attach_hand", 1, trs((0, 0.06, -0.1))),
]
ARM, HAND, ATTACH = range(3)


def hand_pixels():
    """16x16: sleeve tile (left half) and skin tile (right half)."""
    px = [[(0, 0, 0, 0)] * 16 for _ in range(16)]
    for y in range(16):
        for x in range(8):
            px[y][x] = (74, 92, 130, 255) if (x + y) % 4 else (62, 78, 112, 255)
        for x in range(8, 16):
            px[y][x] = (232, 190, 150, 255) if (x + y) % 5 else (212, 170, 132, 255)
    return px


SLEEVE = (0, 0, 0.5, 1)
SKIN = (0.5, 0, 1, 1)


def make_hand():
    glb = Glb()
    glb.samplers = [{"magFilter": 9728, "minFilter": 9728, "wrapS": 33071, "wrapT": 33071}]
    tex = pixel_texture(hand_pixels(), "hand", glb)
    glb.materials = [{"name": "arm", "pbrMetallicRoughness": {"baseColorTexture": {"index": tex},
                                                              "metallicFactor": 0.0, "roughnessFactor": 1.0},
                      "alphaMode": "MASK", "alphaCutoff": 0.5}]
    skin = Skin(HAND_BONES)
    # Forearm rising from the lower right towards the centre, hand block on top.
    skin.box(ARM, (-0.07, -0.06, -0.07), (0.07, 0.3, 0.07), [SLEEVE])
    skin.box(HAND, (-0.06, -0.05, -0.05), (0.06, 0.08, 0.05), [SKIN])
    build_rig(glb, HAND_BONES, skin, 0)
    q = quat_axis
    # idle: a gentle bob.
    t = {}
    key(t, ARM, "q", [(0, q((1, 0, 0), 0)), (1.2, q((1, 0, 0), 2)), (2.4, q((1, 0, 0), 0))])
    glb.animation("idle", t)
    # swing: raise, chop down, recover.
    t = {}
    key(t, ARM, "q", [(0, q((1, 0, 0), 0)), (0.08, q((1, 0, 0), 35)), (0.18, q((1, 0, 0), -42)),
                      (0.35, q((1, 0, 0), 0))])
    key(t, ARM, "t", [(0, (0.42, -0.5, -0.4)), (0.08, (0.42, -0.44, -0.48)), (0.18, (0.3, -0.54, -0.54)),
                      (0.35, (0.42, -0.5, -0.4))])
    glb.animation("swing", t)
    # place: a short push forward.
    t = {}
    key(t, ARM, "t", [(0, (0.42, -0.5, -0.4)), (0.1, (0.36, -0.48, -0.56)), (0.25, (0.42, -0.5, -0.4))])
    glb.animation("place", t)
    # eat: hand to the mouth and back, twice.
    t = {}
    key(t, ARM, "t", [(0, (0.42, -0.5, -0.4)), (0.25, (0.14, -0.32, -0.48)), (0.5, (0.42, -0.5, -0.4))])
    key(t, ARM, "q", [(0, q((1, 0, 0), 0)), (0.25, q((1, 0, 0), 30)), (0.5, q((1, 0, 0), 0))])
    glb.animation("eat", t)
    # equip: rises from below.
    t = {}
    key(t, ARM, "t", [(0, (0.42, -0.84, -0.4)), (0.3, (0.42, -0.5, -0.4))])
    glb.animation("equip", t)
    return glb.write(os.path.join(RIG_DIR, "hand.glb"))


def main():
    total = 0
    for name, spec in BEASTS.items():
        size = make_beast(name, spec)
        total += size
        print("%s.glb: %d bytes" % (name, size))
    print("hand.glb: %d bytes" % make_hand())
    print("%d beast rigs and cards written to assets/" % len(BEASTS))
    return 0


if __name__ == "__main__":
    sys.exit(main())
