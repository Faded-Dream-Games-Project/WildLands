#!/usr/bin/env python3
"""Generates the HUD icon atlas: hearts, hunger, air, stamina, temperature,
wetness and one icon per status effect. Placeholder pixel art (16x16 cells,
16 columns) produced with the Python standard library only."""
import math
import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "assets", "textures", "ui", "hud.png")
CELL = 16
COLS = 16

# Cell names in atlas order. Keep in sync with HudIcon in src/hud.h.
ICONS = [
    "heart_full", "heart_half", "heart_empty", "food_full", "food_half", "food_empty", "bubble", "bubble_empty",
    "stamina", "thermometer_cold", "thermometer_hot", "droplet", "shield", "thirst", "thirst_empty", "armour",
    # status effects, in StatusEffect order
    "fx_heal", "fx_speed", "fx_strength", "fx_invisibility", "fx_water_breathing", "fx_fire_resistance",
    "fx_night_vision", "fx_leaping", "fx_regeneration", "fx_poison", "fx_weakness", "fx_slowness", "fx_antidote",
    "fx_haste", "fx_absorption", "fx_hunger",
    "fx_nausea", "fx_rested", "fx_resistance", "fx_glowing",
]


def blank():
    return [[None] * CELL for _ in range(CELL)]


def px(img, x, y, c):
    x, y = round(x), round(y)
    if 0 <= x < CELL and 0 <= y < CELL:
        img[y][x] = c


def rect(img, x0, y0, x1, y1, c):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            px(img, x, y, c)


def disc(img, cx, cy, r, c):
    for y in range(CELL):
        for x in range(CELL):
            if (x - cx) ** 2 + (y - cy) ** 2 <= r * r:
                px(img, x, y, c)


def ring(img, cx, cy, r, c):
    for y in range(CELL):
        for x in range(CELL):
            d = (x - cx) ** 2 + (y - cy) ** 2
            if (r - 0.9) ** 2 <= d <= r * r:
                px(img, x, y, c)


def line(img, x0, y0, x1, y1, c):
    x0, y0, x1, y1 = round(x0), round(y0), round(x1), round(y1)
    steps = max(abs(x1 - x0), abs(y1 - y0), 1)
    for i in range(steps + 1):
        px(img, round(x0 + (x1 - x0) * i / steps), round(y0 + (y1 - y0) * i / steps), c)


def outline(img, c):
    """Darken the outside edge of every coloured pixel."""
    add = []
    for y in range(CELL):
        for x in range(CELL):
            if img[y][x] is not None:
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < CELL and 0 <= ny < CELL and img[ny][nx] is not None:
                    add.append((x, y, c))
                    break
    for x, y, c in add:
        px(img, x, y, c)


def heart(img, fill, edge=(40, 10, 14)):
    """Classic pixel heart; fill is a function deciding colour per pixel."""
    shape = []
    for y in range(3, 13):
        for x in range(2, 14):
            dx, dy = x - 7.5, y - 8
            inside = (abs(dx) + 0.4) ** 2 + (dy + 1.5) ** 2 * 2.2 <= 24 and not (dy < -2 and abs(dx) < 1.5)
            if inside:
                shape.append((x, y))
    for x, y in shape:
        border = any((x + a, y + b) not in shape for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)))
        px(img, x, y, edge if border else fill(x, y))


def drumstick(img, fill, edge=(70, 40, 20)):
    disc(img, 9, 6, 4, fill)
    disc(img, 9, 6, 4, fill)
    line(img, 7, 9, 4, 13, edge)
    line(img, 8, 10, 5, 14, edge)
    disc(img, 4, 13, 1, (240, 230, 210))
    disc(img, 6, 14, 1, (240, 230, 210))
    for y in range(CELL):
        for x in range(CELL):
            if img[y][x] == fill and any(0 <= x + a < CELL and 0 <= y + b < CELL and img[y + b][x + a] is None
                                         for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                img[y][x] = (120, 70, 30)


def icon(name):
    img = blank()
    red = (220, 40, 50)
    dark = (30, 30, 36)
    if name in ("heart_full", "heart_half", "heart_empty"):
        if name == "heart_full":
            heart(img, lambda x, y: (250, 60, 70) if y < 7 else (210, 30, 40))
        elif name == "heart_half":
            heart(img, lambda x, y: (250, 60, 70) if x <= 7 and y < 7 else (210, 30, 40) if x <= 7 else (70, 30, 36))
        else:
            heart(img, lambda x, y: (70, 30, 36))
        outline(img, dark)
    elif name in ("food_full", "food_half", "food_empty"):
        if name == "food_empty":
            drumstick(img, (90, 60, 40))
        elif name == "food_half":
            drumstick(img, (190, 120, 60))
            for y in range(CELL):
                for x in range(8, CELL):
                    if img[y][x] in ((190, 120, 60), (120, 70, 30)):
                        img[y][x] = (90, 60, 40)
        else:
            drumstick(img, (190, 120, 60))
        outline(img, dark)
    elif name in ("bubble", "bubble_empty"):
        disc(img, 8, 8, 6, (90, 170, 250) if name == "bubble" else (40, 70, 110))
        disc(img, 8, 8, 4, (150, 210, 255) if name == "bubble" else (30, 50, 80))
        disc(img, 6, 6, 1, (255, 255, 255))
        outline(img, dark)
    elif name == "stamina":
        pts = [(9, 1), (4, 9), (8, 9), (6, 15), (12, 6), (8, 6)]
        for i in range(len(pts)):
            line(img, *pts[i], *pts[(i + 1) % len(pts)], (250, 220, 70))
        rect(img, 7, 6, 8, 8, (250, 220, 70))
        rect(img, 6, 9, 7, 10, (250, 220, 70))
        rect(img, 8, 4, 9, 5, (250, 220, 70))
        outline(img, dark)
    elif name in ("thermometer_cold", "thermometer_hot"):
        colour = (120, 190, 255) if name == "thermometer_cold" else (255, 110, 60)
        rect(img, 7, 2, 8, 10, (220, 225, 235))
        rect(img, 7, 6, 8, 10, colour)
        disc(img, 7, 12, 3, (220, 225, 235))
        disc(img, 7, 12, 2, colour)
        for y in (3, 5, 7):
            px(img, 10, y, (120, 125, 135))
        outline(img, dark)
    elif name == "droplet":
        for y in range(2, 10):
            half = (y - 1) // 2
            rect(img, 7 - half, y, 7 + half, y, (90, 170, 250))
        disc(img, 7, 10, 4, (90, 170, 250))
        disc(img, 6, 9, 1, (210, 235, 255))
        outline(img, dark)
    elif name == "shield":
        for y in range(2, 10):
            rect(img, 3, y, 12, y, (235, 200, 90))
        for y in range(10, 14):
            half = 4 - (y - 10) * 2
            rect(img, 7 - half - 1, y, 7 + half - 1, y, (235, 200, 90))
        rect(img, 7, 3, 8, 11, (170, 140, 50))
        rect(img, 5, 6, 10, 7, (170, 140, 50))
        outline(img, dark)
    elif name in ("thirst", "thirst_empty"):
        colour = (90, 170, 250) if name == "thirst" else (50, 80, 120)
        rect(img, 4, 4, 11, 13, colour)
        rect(img, 4, 4, 11, 5, (150, 210, 255) if name == "thirst" else colour)
        rect(img, 4, 2, 11, 3, (200, 210, 220))
        outline(img, dark)
    elif name == "armour":
        rect(img, 4, 3, 11, 9, (150, 150, 165))
        rect(img, 3, 4, 4, 7, (150, 150, 165))
        rect(img, 11, 4, 12, 7, (150, 150, 165))
        rect(img, 5, 10, 10, 13, (110, 110, 125))
        rect(img, 7, 5, 8, 8, (90, 90, 105))
        outline(img, dark)
    elif name == "fx_heal":
        rect(img, 6, 2, 9, 13, (250, 80, 90))
        rect(img, 2, 6, 13, 9, (250, 80, 90))
        rect(img, 7, 3, 8, 12, (255, 160, 170))
        outline(img, dark)
    elif name == "fx_speed":
        for k in range(2):
            x0 = 3 + k * 6
            line(img, x0, 3, x0 + 5, 8, (120, 230, 140))
            line(img, x0, 13, x0 + 5, 8, (120, 230, 140))
        outline(img, dark)
    elif name == "fx_strength":
        rect(img, 7, 2, 8, 13, (240, 120, 60))
        line(img, 3, 7, 7, 3, (240, 120, 60))
        line(img, 12, 7, 8, 3, (240, 120, 60))
        line(img, 3, 8, 7, 4, (240, 120, 60))
        line(img, 12, 8, 8, 4, (240, 120, 60))
        outline(img, dark)
    elif name == "fx_invisibility":
        for i in range(0, 16, 3):
            px(img, 8, 2 + i, (220, 220, 240))
            px(img, 2 + i, 8, (220, 220, 240))
            px(img, 8, 13 - i, (220, 220, 240))
            px(img, 13 - i, 8, (220, 220, 240))
        disc(img, 8, 8, 3, (200, 210, 255))
        outline(img, dark)
    elif name == "fx_water_breathing":
        disc(img, 5, 5, 2, (150, 210, 255))
        disc(img, 10, 3, 1, (150, 210, 255))
        disc(img, 12, 8, 2, (150, 210, 255))
        rect(img, 3, 10, 12, 13, (80, 110, 140))
        rect(img, 5, 11, 7, 12, (30, 40, 60))
        rect(img, 9, 11, 11, 12, (30, 40, 60))
        outline(img, dark)
    elif name == "fx_fire_resistance":
        for y in range(4, 14):
            half = min(5, (y - 3))
            rect(img, 8 - half, y, 7 + half, y, (255, 120, 40))
        rect(img, 6, 8, 9, 13, (255, 200, 60))
        line(img, 2, 14, 13, 2, (40, 60, 200))
        line(img, 3, 14, 14, 2, (40, 60, 200))
        outline(img, dark)
    elif name == "fx_night_vision":
        for x in range(2, 14):
            h = 4 - abs(x - 7) // 3
            rect(img, x, 8 - h, x, 8 + h, (240, 240, 240))
        disc(img, 8, 8, 3, (80, 200, 120))
        disc(img, 8, 8, 1, (20, 20, 20))
        outline(img, dark)
    elif name == "fx_leaping":
        line(img, 8, 14, 8, 3, (160, 230, 100))
        line(img, 8, 3, 3, 8, (160, 230, 100))
        line(img, 8, 3, 13, 8, (160, 230, 100))
        line(img, 9, 14, 9, 4, (160, 230, 100))
        line(img, 9, 4, 14, 9, (160, 230, 100))
        outline(img, dark)
    elif name == "fx_regeneration":
        heart(img, lambda x, y: (250, 90, 120))
        rect(img, 7, 5, 8, 11, (255, 255, 255))
        rect(img, 5, 7, 10, 8, (255, 255, 255))
        outline(img, dark)
    elif name == "fx_poison":
        for y in range(2, 9):
            half = (y - 1) // 2
            rect(img, 8 - half, y, 8 + half, y, (150, 220, 60))
        disc(img, 8, 10, 4, (150, 220, 60))
        rect(img, 6, 8, 7, 9, (40, 60, 20))
        rect(img, 10, 8, 11, 9, (40, 60, 20))
        outline(img, dark)
    elif name == "fx_weakness":
        line(img, 7, 2, 7, 12, (160, 160, 180))
        line(img, 8, 2, 8, 12, (160, 160, 180))
        line(img, 3, 8, 7, 13, (160, 160, 180))
        line(img, 12, 8, 8, 13, (160, 160, 180))
        outline(img, dark)
    elif name == "fx_slowness":
        ring(img, 8, 8, 6, (170, 160, 230))
        disc(img, 8, 8, 3, (170, 160, 230))
        line(img, 8, 8, 11, 5, (60, 50, 100))
        outline(img, dark)
    elif name == "fx_antidote":
        rect(img, 6, 2, 9, 13, (120, 230, 200))
        rect(img, 2, 6, 13, 9, (120, 230, 200))
        disc(img, 11, 3, 2, (80, 170, 250))
        outline(img, dark)
    elif name == "fx_haste":
        line(img, 3, 13, 11, 5, (150, 150, 170))
        for x in range(5, 14):
            rect(img, x, 2, x, 2 + (x - 4) // 3, (230, 200, 90))
        outline(img, dark)
    elif name == "fx_absorption":
        for y in range(2, 10):
            rect(img, 3, y, 12, y, (255, 210, 90))
        for y in range(10, 14):
            half = 4 - (y - 10) * 2
            rect(img, 7 - half - 1, y, 7 + half - 1, y, (255, 210, 90))
        outline(img, dark)
    elif name == "fx_hunger":
        drumstick(img, (150, 90, 50))
        line(img, 11, 3, 14, 6, (220, 60, 60))
        line(img, 14, 3, 11, 6, (220, 60, 60))
        outline(img, dark)
    elif name == "fx_nausea":
        for i in range(30):
            a = i * 0.42
            r = 1 + i * 0.17
            px(img, 8 + r * math.cos(a), 8 + r * math.sin(a), (200, 140, 220))
        outline(img, dark)
    elif name == "fx_rested":
        disc(img, 8, 8, 6, (250, 230, 130))
        disc(img, 10, 6, 5, (20, 24, 40))
        outline(img, dark)
    elif name == "fx_resistance":
        for y in range(2, 10):
            rect(img, 3, y, 12, y, (140, 190, 250))
        for y in range(10, 14):
            half = 4 - (y - 10) * 2
            rect(img, 7 - half - 1, y, 7 + half - 1, y, (140, 190, 250))
        outline(img, dark)
    elif name == "fx_glowing":
        disc(img, 8, 8, 4, (255, 240, 120))
        for a in range(0, 360, 45):
            line(img, 8 + 6 * math.cos(math.radians(a)), 8 + 6 * math.sin(math.radians(a)),
                 8 + 7 * math.cos(math.radians(a)), 8 + 7 * math.sin(math.radians(a)), (255, 240, 120))
        outline(img, dark)
    else:
        raise SystemExit("unknown icon " + name)
    return img


def write_png(path, pixels):
    h = len(pixels)
    w = len(pixels[0])
    raw = bytearray()
    for row in pixels:
        raw.append(0)
        for p in row:
            raw.extend((0, 0, 0, 0) if p is None else (p[0] & 255, p[1] & 255, p[2] & 255, 255))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


def main():
    assert len(ICONS) <= COLS * COLS
    rows = (len(ICONS) + COLS - 1) // COLS
    sheet = [[None] * (COLS * CELL) for _ in range(rows * CELL)]
    for index, name in enumerate(ICONS):
        img = icon(name)
        ox, oy = (index % COLS) * CELL, (index // COLS) * CELL
        for y in range(CELL):
            for x in range(CELL):
                sheet[oy + y][ox + x] = img[y][x]
    write_png(OUT, sheet)
    print("hud.png:", len(ICONS), "icons,", COLS * CELL, "x", rows * CELL)


if __name__ == "__main__":
    main()
