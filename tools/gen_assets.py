#!/usr/bin/env python3
"""Generate the default WildLands runtime assets (original procedural pixel art).

The generated PNG files live in assets/ and are loaded from disk at runtime by
the game. They are never compiled into the executable.

Usage:
    python3 tools/gen_assets.py [--preview /tmp/preview.png]
"""

import argparse
import math
import os
import random
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSETS = os.path.join(ROOT, "assets")
TILE = 16


# ---------------------------------------------------------------------------
# Tiny PNG writer (RGBA, 8-bit, no dependencies)
# ---------------------------------------------------------------------------

def write_png(path, pixels):
    h = len(pixels)
    w = len(pixels[0])
    raw = bytearray()
    for row in pixels:
        raw.append(0)
        for r, g, b, a in row:
            raw.extend((r & 255, g & 255, b & 255, a & 255))

    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data +
                struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
           chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


def blank(w, h, color=(0, 0, 0, 0)):
    return [[list(color) for _ in range(w)] for _ in range(h)]


def clamp8(v):
    return 0 if v < 0 else 255 if v > 255 else int(v)


def jitter(color, rng, amt):
    r, g, b = color[:3]
    a = color[3] if len(color) > 3 else 255
    return (clamp8(r + rng.randint(-amt, amt)),
            clamp8(g + rng.randint(-amt, amt)),
            clamp8(b + rng.randint(-amt, amt)), a)


def fill_rect(img, x0, y0, x1, y1, color, rng=None, amt=0):
    """Fill inclusive pixel rectangle."""
    h, w = len(img), len(img[0])
    for y in range(max(0, y0), min(h, y1 + 1)):
        for x in range(max(0, x0), min(w, x1 + 1)):
            c = jitter(color, rng, amt) if rng and amt else color
            img[y][x] = [c[0], c[1], c[2], c[3] if len(c) > 3 else 255]


def scale_nearest(img, factor):
    h, w = len(img), len(img[0])
    out = blank(w * factor, h * factor)
    for y in range(h):
        for x in range(w):
            c = img[y][x]
            for dy in range(factor):
                for dx in range(factor):
                    out[y * factor + dy][x * factor + dx] = list(c)
    return out


def resize_nn(img, w, h):
    sh, sw = len(img), len(img[0])
    out = blank(w, h)
    for y in range(h):
        for x in range(w):
            out[y][x] = list(img[min(sh - 1, y * sh // h)][min(sw - 1, x * sw // sw if False else x * sw // w)])
    return out


# ---------------------------------------------------------------------------
# Block textures (16x16)
# ---------------------------------------------------------------------------

def tex_grass_top(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            if r < 0.12:
                c = (116, 180, 78)
            elif r < 0.22:
                c = (72, 132, 48)
            else:
                c = (92, 156, 62)
            img[y][x] = list(jitter(c, rng, 10))
    return img


def tex_dirt(rng, base=(134, 96, 67)):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            if r < 0.10:
                c = (100, 72, 50)
            elif r < 0.17:
                c = (152, 113, 82)
            else:
                c = base
            img[y][x] = list(jitter(c, rng, 9))
    return img


def tex_grass_side(rng):
    img = tex_dirt(rng)
    col_top = []
    for x in range(TILE):
        depth = 3 + rng.randint(0, 2)
        if rng.random() < 0.3:
            depth += 1
        col_top.append(depth)
    for x in range(TILE):
        depth = col_top[x]
        for y in range(depth):
            if y == depth - 1:
                c = (62, 116, 46)
            elif y == 0:
                c = (106, 172, 72)
            else:
                c = (86, 148, 58)
            img[y][x] = list(jitter(c, rng, 9))
    return img


def tex_stone(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            img[y][x] = list(jitter((130, 130, 134), rng, 10))
    # a few darker cracks
    for _ in range(5):
        x = rng.randint(0, TILE - 1)
        y = rng.randint(0, TILE - 1)
        for _ in range(rng.randint(2, 4)):
            img[y % TILE][x % TILE] = list(jitter((100, 100, 106), rng, 5))
            if rng.random() < 0.5:
                x += 1
            else:
                y += 1
    return img


def tex_cobblestone(rng):
    img = blank(TILE, TILE)
    n = 6
    seeds = [(rng.uniform(0, TILE), rng.uniform(0, TILE)) for _ in range(n)]
    shades = [(118, 118, 122), (140, 140, 144), (128, 128, 132), (150, 150, 154),
              (110, 110, 116), (134, 134, 140)]
    for y in range(TILE):
        for x in range(TILE):
            dists = []
            for i, (sx, sy) in enumerate(seeds):
                dx = min(abs(x - sx), TILE - abs(x - sx))
                dy = min(abs(y - sy), TILE - abs(y - sy))
                dists.append((math.hypot(dx, dy), i))
            dists.sort()
            d1, i1 = dists[0]
            d2, _ = dists[1]
            if d2 - d1 < 1.15:
                c = (78, 78, 84)
                img[y][x] = list(jitter(c, rng, 6))
            else:
                c = shades[i1]
                img[y][x] = list(jitter(c, rng, 8))
    return img


def tex_sand(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            if r < 0.10:
                c = (198, 184, 130)
            elif r < 0.18:
                c = (232, 220, 170)
            else:
                c = (218, 204, 150)
            img[y][x] = list(jitter(c, rng, 7))
    return img


def tex_log_side(rng):
    img = blank(TILE, TILE)
    col_dark = [rng.random() < 0.25 for _ in range(TILE)]
    col_shift = [rng.randint(-8, 8) for _ in range(TILE)]
    for y in range(TILE):
        for x in range(TILE):
            base = (106, 78, 48) if not col_dark[x] else (82, 58, 36)
            c = (base[0] + col_shift[x], base[1] + col_shift[x], base[2] + col_shift[x] // 2)
            if (y + x * 3) % 7 == 0 and rng.random() < 0.5:
                c = (128, 98, 62)
            img[y][x] = list(jitter(c, rng, 7))
    return img


def tex_log_top(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            dx = x - 7.5
            dy = y - 7.5
            d = math.sqrt(dx * dx + dy * dy)
            if d >= 6.9:
                c = (92, 66, 40)
            elif d >= 5.8:
                c = (164, 128, 82)
            elif int(d * 1.15) % 2 == 0:
                c = (178, 142, 94)
            else:
                c = (148, 112, 70)
            img[y][x] = list(jitter(c, rng, 6))
    return img


def tex_leaves(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            if r < 0.14:
                c = (28, 74, 28)
            elif r < 0.42:
                c = (48, 104, 40)
            elif r < 0.74:
                c = (62, 124, 48)
            else:
                c = (82, 146, 58)
            img[y][x] = list(jitter(c, rng, 8))
    return img


def tex_planks(rng):
    img = blank(TILE, TILE)
    plank_tone = [rng.randint(-8, 8) for _ in range(4)]
    seams = [rng.randint(2, 13), rng.randint(2, 13), rng.randint(2, 13), rng.randint(2, 13)]
    for y in range(TILE):
        p = y // 4
        for x in range(TILE):
            if y % 4 == 3:
                c = (112, 82, 48)
                img[y][x] = list(jitter(c, rng, 5))
                continue
            if x == seams[p]:
                c = (118, 88, 52)
                img[y][x] = list(jitter(c, rng, 5))
                continue
            t = plank_tone[p]
            c = (168 + t, 128 + t, 78 + t // 2)
            if rng.random() < 0.15:
                c = (c[0] - 14, c[1] - 12, c[2] - 8)
            img[y][x] = list(jitter(c, rng, 6))
    return img


def tex_snow(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            c = (214, 228, 240) if r < 0.12 else (242, 247, 252)
            img[y][x] = list(jitter(c, rng, 4))
    return img


def tex_stone_bricks(rng):
    img = blank(TILE, TILE)
    brick_tone = [[rng.randint(-8, 8) for _ in range(2)] for _ in range(4)]
    for y in range(TILE):
        row = y // 4
        for x in range(TILE):
            if y % 4 == 3:
                c = (74, 74, 80)
                img[y][x] = list(jitter(c, rng, 4))
                continue
            offset = 0 if row % 2 == 0 else 4
            if (x + offset) % 8 == 0:
                c = (74, 74, 80)
                img[y][x] = list(jitter(c, rng, 4))
                continue
            tone = brick_tone[row][((x + offset) // 8) % 2]
            c = (128 + tone, 128 + tone, 132 + tone)
            img[y][x] = list(jitter(c, rng, 7))
    return img


def tex_gravel(rng):
    img = blank(TILE, TILE)
    palette = [(122, 116, 110), (144, 138, 130), (98, 94, 90), (132, 122, 108), (110, 104, 100)]
    for y in range(TILE):
        for x in range(TILE):
            img[y][x] = list(jitter(palette[rng.randrange(len(palette))], rng, 8))
    # pebbles
    for _ in range(18):
        cx = rng.randint(0, TILE - 1)
        cy = rng.randint(0, TILE - 1)
        c = palette[rng.randrange(len(palette))]
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if dx * dx + dy * dy <= 1 and rng.random() < 0.8:
                    img[(cy + dy) % TILE][(cx + dx) % TILE] = list(jitter(c, rng, 6))
    return img


def tex_bedrock(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            if r < 0.25:
                c = (36, 36, 40)
            elif r < 0.55:
                c = (58, 58, 62)
            else:
                c = (76, 76, 82)
            img[y][x] = list(jitter(c, rng, 9))
    return img


def tex_water(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            wave = math.sin((x + y * 0.5) * 0.8) + math.sin((y - x * 0.3) * 1.1)
            if y in (3, 4) or y in (10, 11):
                c = (82, 140, 224, 205)
            elif wave > 1.1:
                c = (72, 128, 214, 205)
            else:
                c = (52, 106, 194, 205)
            img[y][x] = list(jitter(c, rng, 5))
    return img


# ---------------------------------------------------------------------------
# Phase 3 block textures: granite, sandstone, cactus, ores
# ---------------------------------------------------------------------------

def tex_granite(rng):
    """Coarse pink-grey speckle."""
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            if r < 0.15:
                c = (150, 120, 130)
            elif r < 0.30:
                c = (110, 90, 100)
            else:
                c = (132, 108, 116)
            img[y][x] = list(jitter(c, rng, 10))
    return img


def tex_sandstone(rng):
    """Layered sandy bands with a lighter top rim."""
    img = blank(TILE, TILE)
    for y in range(TILE):
        band = (222, 199, 148) if (y // 4) % 2 == 0 else (208, 184, 134)
        for x in range(TILE):
            img[y][x] = list(jitter(band, rng, 7))
    for x in range(TILE):
        img[0][x] = list(jitter((232, 212, 164), rng, 5))
    return img


def tex_cactus_side(rng):
    """Green ridged cactus skin with pale spine dots."""
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            c = (72, 130, 66)
            if x % 4 == 0:
                c = (58, 108, 54)
            img[y][x] = list(jitter(c, rng, 7))
    for _ in range(10):
        x, y = rng.randrange(TILE), rng.randrange(TILE)
        img[y][x] = list(jitter((214, 228, 200), rng, 10))
    return img


def tex_cactus_top(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            c = (86, 148, 76)
            if abs(x - 8) + abs(y - 8) < 4:
                c = (60, 112, 56)
            img[y][x] = list(jitter(c, rng, 7))
    return img


def _with_veins(rng, ore_color, vein_color, count):
    """Stone base with scattered ore blobs."""
    img = tex_stone(rng)
    for _ in range(count):
        cx, cy = rng.randrange(2, TILE - 2), rng.randrange(2, TILE - 2)
        for _ in range(rng.randint(4, 8)):
            dx, dy = rng.randint(-1, 1), rng.randint(-1, 1)
            x = min(max(cx + dx, 0), TILE - 1)
            y = min(max(cy + dy, 0), TILE - 1)
            c = ore_color if rng.random() < 0.7 else vein_color
            img[y][x] = list(jitter(c, rng, 8))
    return img


def tex_coal_ore(rng):
    return _with_veins(rng, (36, 36, 38), (58, 58, 60), 5)


def tex_iron_ore(rng):
    return _with_veins(rng, (196, 160, 128), (226, 192, 160), 5)


def tex_gold_ore(rng):
    return _with_veins(rng, (224, 184, 64), (250, 216, 96), 4)


def tex_copper_ore(rng):
    return _with_veins(rng, (198, 122, 78), (232, 154, 106), 5)


def tex_ember_ore(rng):
    """Glowing ember flecks in dark stone."""
    img = tex_stone(rng)
    for _ in range(9):
        x, y = rng.randrange(1, TILE - 1), rng.randrange(1, TILE - 1)
        for dx, dy in ((0, 0), (1, 0), (0, 1)):
            if rng.random() < 0.8:
                c = (255, 128, 56) if rng.random() < 0.6 else (255, 92, 32)
                img[min(y + dy, TILE - 1)][min(x + dx, TILE - 1)] = list(jitter(c, rng, 14))
    return img


def tex_gem_ore(rng):
    """Rare cyan gems glinting in stone."""
    img = tex_stone(rng)
    for _ in range(4):
        cx = rng.randrange(3, TILE - 3)
        cy = rng.randrange(3, TILE - 3)
        size = rng.randint(1, 2)
        for dy in range(-size, size + 1):
            for dx in range(-size, size + 1):
                if abs(dx) + abs(dy) > size + 1:
                    continue
                c = (92, 220, 230) if (dx + dy) % 2 == 0 else (150, 240, 248)
                img[cy + dy][cx + dx] = list(jitter(c, rng, 10))
    return img


# ---------------------------------------------------------------------------
# Phase 3 second-pass block textures
# ---------------------------------------------------------------------------

def tex_birch_log_side(rng):
    """Pale bark with dark dashes."""
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            img[y][x] = list(jitter((216, 212, 200), rng, 8))
    for _ in range(7):
        x, y = rng.randrange(TILE), rng.randrange(TILE)
        w = rng.randint(2, 4)
        for i in range(w):
            img[y % TILE][(x + i) % TILE] = list(jitter((74, 70, 64), rng, 6))
    return img


def tex_birch_log_top(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            c = (196, 186, 166)
            if abs(x - 8) + abs(y - 8) > 7:
                c = (222, 218, 208)
            img[y][x] = list(jitter(c, rng, 7))
    return img


def tex_birch_leaves(rng):
    """Airier, lighter canopy than oak."""
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            if r < 0.28:
                c = (104, 168, 88)
            elif r < 0.38:
                c = (140, 196, 118)
            else:
                c = (124, 184, 100)
            if rng.random() < 0.10:
                c = (0, 0, 0, 0)   # small gaps
            img[y][x] = list(jitter(c, rng, 8))
    return img


def tex_red_sand(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            if r < 0.10:
                c = (166, 82, 52)
            elif r < 0.18:
                c = (198, 106, 66)
            else:
                c = (184, 94, 58)
            img[y][x] = list(jitter(c, rng, 9))
    return img


def tex_terracotta(rng):
    """Smooth baked clay with faint strata."""
    img = blank(TILE, TILE)
    for y in range(TILE):
        band = (182, 102, 70) if (y // 5) % 2 == 0 else (170, 92, 62)
        for x in range(TILE):
            img[y][x] = list(jitter(band, rng, 7))
    return img


def tex_mud(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            if r < 0.12:
                c = (66, 52, 42)
            else:
                c = (84, 66, 52)
            img[y][x] = list(jitter(c, rng, 8))
    return img


def tex_clay(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            img[y][x] = list(jitter((158, 164, 176), rng, 8))
    return img


def tex_moss(rng):
    img = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            if r < 0.20:
                c = (58, 110, 52)
            elif r < 0.3:
                c = (94, 148, 78)
            else:
                c = (76, 126, 62)
            img[y][x] = list(jitter(c, rng, 10))
    return img


def tex_flower(rng):
    """Red poppy on a stem, transparent elsewhere."""
    img = blank(TILE, TILE, (0, 0, 0, 0))
    # stem
    for y in range(7, 15):
        img[y][8] = [62, 118, 48, 255]
        if rng.random() < 0.4:
            img[y][9] = [72, 132, 56, 255]
    # petals
    img[5][8] = [214, 64, 64, 255]
    img[6][7] = [230, 84, 84, 255]
    img[6][8] = [198, 44, 44, 255]
    img[6][9] = [230, 84, 84, 255]
    img[7][8] = [244, 200, 96, 255]   # center
    img[5][7] = [222, 74, 74, 255]
    img[5][9] = [222, 74, 74, 255]
    return img


def tex_tall_grass(rng):
    """Grass blades on a transparent tile."""
    img = blank(TILE, TILE, (0, 0, 0, 0))
    for x in range(2, 14):
        if rng.random() < 0.55:
            h = rng.randint(4, 9)
            c = (98, 156, 66) if rng.random() < 0.7 else (118, 178, 78)
            for y in range(15, 15 - h, -1):
                img[y][x] = list(jitter(c, rng, 10))
    return img


def tex_reed(rng):
    """Sugar-cane-like stalks."""
    img = blank(TILE, TILE, (0, 0, 0, 0))
    for x in (4, 8, 11):
        for y in range(TILE):
            c = (150, 188, 106) if (y % 4 != 3) else (120, 156, 84)
            img[y][x] = list(jitter(c, rng, 6))
    return img


def tex_torch(rng):
    """Wooden stick with a lit head, transparent elsewhere."""
    img = blank(TILE, TILE, (0, 0, 0, 0))
    for y in range(6, 15):
        img[y][7] = list(jitter((126, 92, 58), rng, 8))
        img[y][8] = list(jitter((110, 78, 48), rng, 8))
    img[4][7] = [255, 214, 90, 255]
    img[4][8] = [255, 236, 140, 255]
    img[5][7] = [255, 176, 64, 255]
    img[5][8] = [255, 200, 80, 255]
    img[3][7] = [255, 244, 180, 255]
    return img


def tex_iron_ore(rng):
    return _with_veins(rng, (196, 160, 128), (226, 192, 160), 5)


def tex_gold_ore(rng):
    return _with_veins(rng, (224, 184, 64), (250, 216, 96), 4)


def tex_gem_ore(rng):
    """Rare cyan gems glinting in stone."""
    img = tex_stone(rng)
    for _ in range(4):
        cx = rng.randrange(3, TILE - 3)
        cy = rng.randrange(3, TILE - 3)
        size = rng.randint(1, 2)
        for dy in range(-size, size + 1):
            for dx in range(-size, size + 1):
                if abs(dx) + abs(dy) > size + 1:
                    continue
                c = (92, 220, 230) if (dx + dy) % 2 == 0 else (150, 240, 248)
                img[cy + dy][cx + dx] = list(jitter(c, rng, 10))
    return img


# ---------------------------------------------------------------------------
# Entity textures (32x16: left = body/skin, right = face)
# ---------------------------------------------------------------------------

def entity_texture(body_img, face_img):
    out = blank(32, 16)
    for y in range(16):
        for x in range(16):
            out[y][x] = body_img[y][x]
            out[y][x + 16] = face_img[y][x]
    return out


def tex_critter_white(rng):
    body = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            if r < 0.22:
                c = (216, 216, 206)
            elif r < 0.34:
                c = (198, 198, 188)
            else:
                c = (240, 240, 232)
            body[y][x] = list(jitter(c, rng, 4))
    # little curls in the wool
    for _ in range(12):
        cx = rng.randint(0, TILE - 1)
        cy = rng.randint(0, TILE - 1)
        body[cy][cx] = [204, 204, 194, 255]
        body[(cy + 1) % TILE][(cx + 1) % TILE] = [226, 226, 216, 255]

    face = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            face[y][x] = list(jitter((240, 240, 232), rng, 3))
    # wool fringe at the top
    for x in range(TILE):
        depth = 4 + (1 if (x * 7) % 5 == 0 else 0)
        for y in range(depth):
            face[y][x] = list(jitter((232, 232, 224), rng, 4))
    # face skin
    fill_rect(face, 3, 5, 12, 13, (228, 206, 182), rng, 4)
    # wool side tufts
    fill_rect(face, 1, 6, 2, 14, (236, 236, 228), rng, 3)
    fill_rect(face, 13, 6, 14, 14, (236, 236, 228), rng, 3)
    # eyes
    fill_rect(face, 4, 8, 5, 9, (28, 24, 26))
    fill_rect(face, 10, 8, 11, 9, (28, 24, 26))
    face[8][4] = [250, 250, 250, 255]
    face[8][10] = [250, 250, 250, 255]
    # snout
    fill_rect(face, 6, 11, 9, 12, (232, 168, 166), rng, 3)
    face[12][7] = [150, 92, 96, 255]
    face[12][8] = [150, 92, 96, 255]
    return entity_texture(body, face)


def tex_critter_pink(rng):
    body = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            r = rng.random()
            if r < 0.18:
                c = (218, 142, 150)
            elif r < 0.32:
                c = (246, 182, 186)
            else:
                c = (238, 168, 173)
            body[y][x] = list(jitter(c, rng, 5))
    face = blank(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            face[y][x] = list(jitter((238, 168, 173), rng, 5))
    # eyes (white with dark pupils)
    fill_rect(face, 4, 7, 5, 9, (250, 250, 250))
    fill_rect(face, 10, 7, 11, 9, (250, 250, 250))
    fill_rect(face, 5, 8, 5, 9, (30, 26, 28))
    fill_rect(face, 10, 8, 10, 9, (30, 26, 28))
    # snout
    fill_rect(face, 5, 11, 10, 13, (222, 128, 138), rng, 3)
    fill_rect(face, 6, 12, 6, 12, (150, 78, 90))
    fill_rect(face, 9, 12, 9, 12, (150, 78, 90))
    return entity_texture(body, face)


# ---------------------------------------------------------------------------
# Window icon (64x64 isometric grass block)
# ---------------------------------------------------------------------------

def tex_icon(rng):
    img = blank(16, 16)
    # Isometric cube corners (logical 16x16 grid)
    top = [(2, 4), (8, 1), (14, 4), (8, 8)]
    left = [(2, 4), (8, 8), (8, 15), (2, 11)]
    right = [(8, 8), (14, 4), (14, 11), (8, 15)]

    def poly_inside(px, py, pts):
        inside = False
        n = len(pts)
        for i in range(n):
            x1, y1 = pts[i]
            x2, y2 = pts[(i + 1) % n]
            if ((y1 > py) != (y2 > py)) and (px < (x2 - x1) * (py - y1) / (y2 - y1) + x1):
                inside = not inside
        return inside

    for y in range(16):
        for x in range(16):
            px, py = x + 0.5, y + 0.5
            if poly_inside(px, py, top):
                c = (104, 172, 74) if y < 6 else (88, 152, 62)
                if poly_inside(px, py, [(2.5, 4.5), (8, 1.8), (13.5, 4.5)]):
                    c = (122, 188, 86)
                img[y][x] = list(jitter(c, rng, 6))
            elif poly_inside(px, py, left):
                if py < 6.2:
                    c = (84, 146, 58)
                else:
                    c = (134, 96, 67) if py < 12 else (116, 82, 56)
                img[y][x] = list(jitter(c, rng, 7))
            elif poly_inside(px, py, right):
                if py < 6.2:
                    c = (70, 128, 50)
                else:
                    c = (104, 72, 48) if py < 12 else (88, 62, 42)
                img[y][x] = list(jitter(c, rng, 7))
    return scale_nearest(img, 4)


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def save_block(name, img):
    write_png(os.path.join(ASSETS, "textures", "blocks", name + ".png"), img)


def save_entity(name, img):
    write_png(os.path.join(ASSETS, "textures", "entities", name + ".png"), img)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", help="write an upscaled contact sheet for inspection")
    args = ap.parse_args()

    blocks = [
        ("grass_top", tex_grass_top(random.Random(101))),
        ("grass_side", tex_grass_side(random.Random(102))),
        ("dirt", tex_dirt(random.Random(103))),
        ("stone", tex_stone(random.Random(104))),
        ("cobblestone", tex_cobblestone(random.Random(105))),
        ("sand", tex_sand(random.Random(106))),
        ("log_side", tex_log_side(random.Random(107))),
        ("log_top", tex_log_top(random.Random(108))),
        ("leaves", tex_leaves(random.Random(109))),
        ("planks", tex_planks(random.Random(110))),
        ("snow", tex_snow(random.Random(111))),
        ("stone_bricks", tex_stone_bricks(random.Random(112))),
        ("gravel", tex_gravel(random.Random(113))),
        ("bedrock", tex_bedrock(random.Random(114))),
        ("water", tex_water(random.Random(115))),
        ("granite", tex_granite(random.Random(116))),
        ("sandstone", tex_sandstone(random.Random(117))),
        ("cactus_side", tex_cactus_side(random.Random(118))),
        ("cactus_top", tex_cactus_top(random.Random(119))),
        ("coal_ore", tex_coal_ore(random.Random(120))),
        ("iron_ore", tex_iron_ore(random.Random(121))),
        ("gold_ore", tex_gold_ore(random.Random(122))),
        ("gem_ore", tex_gem_ore(random.Random(123))),
        ("birch_log_side", tex_birch_log_side(random.Random(124))),
        ("birch_log_top", tex_birch_log_top(random.Random(125))),
        ("birch_leaves", tex_birch_leaves(random.Random(126))),
        ("red_sand", tex_red_sand(random.Random(127))),
        ("terracotta", tex_terracotta(random.Random(128))),
        ("mud", tex_mud(random.Random(129))),
        ("clay", tex_clay(random.Random(130))),
        ("moss", tex_moss(random.Random(131))),
        ("flower", tex_flower(random.Random(132))),
        ("tall_grass", tex_tall_grass(random.Random(133))),
        ("reed", tex_reed(random.Random(134))),
        ("copper_ore", tex_copper_ore(random.Random(135))),
        ("ember_ore", tex_ember_ore(random.Random(136))),
        ("torch", tex_torch(random.Random(137))),
    ]
    for name, img in blocks:
        save_block(name, img)

    entities = [
        ("critter_white", tex_critter_white(random.Random(201))),
        ("critter_pink", tex_critter_pink(random.Random(202))),
    ]
    for name, img in entities:
        save_entity(name, img)

    icon = tex_icon(random.Random(301))
    write_png(os.path.join(ASSETS, "textures", "ui", "icon.png"), icon)

    if args.preview:
        # contact sheet: 6x6 grid of 16x16 tiles scaled x4
        cols, rows = 6, 6
        cell = TILE * 4
        sheet = blank(cell * cols, cell * rows, (24, 24, 30, 255))
        for i, (_, img) in enumerate(blocks):
            if i >= cols * rows:
                break
            big = scale_nearest(img, 4)
            ox, oy = (i % cols) * cell, (i // cols) * cell
            for y in range(cell):
                for x in range(cell):
                    sheet[oy + y][ox + x] = list(big[y][x])
        write_png(args.preview, sheet)
        ent = blank(16 * 8 * 2, 16 * 8, (24, 24, 30, 255))
        # entities are 32x16 -> scale x8 => 256x128, stack two? use two rows -> 256x256
        ent = blank(256, 256, (24, 24, 30, 255))
        for i, (_, img) in enumerate(entities):
            big = scale_nearest(img, 8)
            for y in range(128):
                for x in range(256):
                    ent[i * 128 + y][x] = list(big[y][x])
        write_png(args.preview.replace(".png", "_entities.png"), ent)
        write_png(args.preview.replace(".png", "_icon.png"), scale_nearest(icon, 4))

    print("assets written to", ASSETS)


if __name__ == "__main__":
    main()
