#!/usr/bin/env python3
"""
Pack Mini GP (games/racing/minigp) 16-bit Japanese pixel-art anime arcade racing assets
into a unified 256-color RGB565 C ROM table (main/mg_art_data.h + main/mg_art_data.c):
  - 2 LZSS 155x155 backgrounds: MG_BG_TITLE, MG_BG_GARAGE
  - 5 Row-RLE 3/4 showcase karts with chibi helmeted drivers: MG_SPR_SHOW_0..4
  - 5 Row-RLE track scenery & item box sprites: Pine, Snow Pine, Canyon Rock, Neon Pylon, ? Cube
  - 5 Raw supersampled (~38x26) top-down arcade karts + 1 raw (~22x12) flaming homing rocket
    for crisp fixed-point 360-degree affine rotation with ground shadow, boost flames & drift sparks!
  - 6-color HSV-preserving livery remap LUTs (KC_RED..KC_GREEN) preserving outlines, tires, chrome & whites.
"""

import colorsys
import glob
import math
import os
import sys
from collections import deque
from PIL import Image, ImageEnhance

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.dirname(SCRIPT_DIR)
MAIN_DIR = os.path.join(GAME_DIR, "main")

DEFAULT_SRC_DIR = "/home/aaronrau/.gemini/antigravity-cli/brain/b566f4d7-e6dd-416e-b6e3-9dc12f7cae1e"
SRC_DIR = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_SRC_DIR

LW, LH, LC = 155, 155, 77

# Exact 82 base colors matching games/racing/minigp/main/gfx.h enum P_BG..P_MAGENTA (0..81)
BASE_COLORS = [
    (  0,   0,   0),  # 0  P_BG (also sprite transparent key)
    ( 62,  66,  78),  # 1  P_ROAD
    ( 48,  52,  62),  # 2  P_ROAD_DK
    (236, 240, 248),  # 3  P_LINE_W
    (255, 212,  48),  # 4  P_LINE_Y
    (232,  48,  48),  # 5  P_CURB_R
    (242, 242, 248),  # 6  P_CURB_W
    (178, 120,  62),  # 7  P_DIRT
    (144,  92,  44),  # 8  P_DIRT_DK
    (232, 194, 118),  # 9  P_SAND
    (204, 162,  86),  # 10 P_SAND_DK
    ( 96,  62,  34),  # 11 P_MUD
    ( 70,  44,  22),  # 12 P_MUD_DK
    ( 52, 146,  58),  # 13 P_GRASS
    ( 36, 112,  44),  # 14 P_GRASS_DK
    ( 98, 188,  78),  # 15 P_GRASS_HI
    (214, 232, 246),  # 16 P_SNOW
    (174, 198, 222),  # 17 P_SNOW_DK
    (104, 198, 246),  # 18 P_ICE
    (176, 236, 255),  # 19 P_ICE_HI
    ( 30,  32,  52),  # 20 P_NEON_RD
    ( 22,  22,  38),  # 21 P_NEON_DK
    ( 36, 242, 255),  # 22 P_NEON_C
    (255,  58, 214),  # 23 P_NEON_M
    ( 22,  68, 162),  # 24 P_WATER
    ( 84, 152, 242),  # 25 P_WATER_HI
    ( 14,  42, 108),  # 26 P_WATER_DK
    (132,  92,  74),  # 27 P_ROCK
    (174, 128, 104),  # 28 P_ROCK_HI
    ( 84,  54,  44),  # 29 P_ROCK_DK
    ( 30, 116,  58),  # 30 P_PINE
    ( 18,  76,  38),  # 31 P_PINE_DK
    ( 76, 164,  92),  # 32 P_PINE_HI
    (138,  92,  52),  # 33 P_WOOD
    ( 96,  62,  32),  # 34 P_WOOD_DK
    (255, 164,  18),  # 35 P_BOOST
    (255, 246, 112),  # 36 P_BOOST_HI
    ( 24,  24,  34),  # 37 P_OIL
    (102,  76, 148),  # 38 P_OIL_HI
    ( 16,  18,  26),  # 39 P_SHADOW
    # P_KART (6 x 2 = 12 entries: 40..51)
    (242,  46,  46),  # 40 KC_RED main
    (154,  20,  26),  # 41 KC_RED shade
    ( 38, 214, 238),  # 42 KC_CYAN main
    ( 18, 120, 152),  # 43 KC_CYAN shade
    (250, 136,  28),  # 44 KC_ORANGE main
    (172,  76,  14),  # 45 KC_ORANGE shade
    (178,  74, 244),  # 46 KC_PURPLE main
    (102,  36, 154),  # 47 KC_PURPLE shade
    (252, 214,  40),  # 48 KC_YELLOW main
    (176, 132,  14),  # 49 KC_YELLOW shade
    ( 68, 224,  92),  # 50 KC_GREEN main
    ( 32, 132,  48),  # 51 KC_GREEN shade
    ( 18,  18,  24),  # 52 P_TIRE
    (248, 248, 255),  # 53 P_HELMET
    ( 34,  58, 108),  # 54 P_VISOR
    (116, 120, 134),  # 55 P_WHEEL_HI
    (255, 128,  16),  # 56 P_FIRE
    (255, 244, 128),  # 57 P_FIRE_HI
    (136, 140, 152),  # 58 P_SMOKE
    (210, 214, 224),  # 59 P_SMOKE_HI
    ( 64, 188, 255),  # 60 P_SPARK_B
    (255, 218,  44),  # 61 P_SPARK_G
    (255, 255, 255),  # 62 P_SPARK_W
    (248, 198,  32),  # 63 P_ITEM_BG
    (255, 244, 154),  # 64 P_ITEM_HI
    (128, 240, 255),  # 65 P_ZAP
    (255, 255, 255),  # 66 P_WHITE
    (154, 160, 176),  # 67 P_GREY
    ( 76,  82,  98),  # 68 P_DGREY
    ( 22,  26,  42),  # 69 P_DARK
    ( 18,  24,  48),  # 70 P_PANEL
    ( 44,  58, 114),  # 71 P_PANEL_HI
    (112, 136, 216),  # 72 P_PANEL_EDGE
    (255, 212,  44),  # 73 P_GOLD
    (148,  96,  12),  # 74 P_GOLD_DK
    (212, 222, 236),  # 75 P_SILVER
    (218, 132,  68),  # 76 P_BRONZE
    ( 74, 242, 116),  # 77 P_GREEN
    (255,  74,  68),  # 78 P_RED
    ( 68, 236, 246),  # 79 P_CYAN
    ( 24, 118, 138),  # 80 P_CYAN_DK
    (246,  86, 224),  # 81 P_MAGENTA
]
CORE_PAL_COUNT = len(BASE_COLORS)
assert CORE_PAL_COUNT == 82


def find_latest(prefix):
    paths = sorted(glob.glob(os.path.join(SRC_DIR, f"{prefix}_*.jpg")))
    if not paths:
        paths = sorted(glob.glob(os.path.join(SRC_DIR, f"{prefix}*.png")))
    if not paths:
        raise FileNotFoundError(f"Missing art asset matching {prefix} in {SRC_DIR}")
    return paths[-1]


def rgb_to_565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def rgb565_to_rgb(c):
    return (((c >> 11) & 0x1F) * 255 // 31, ((c >> 5) & 0x3F) * 255 // 63, (c & 0x1F) * 255 // 31)


def is_chroma(r, g, b, mode):
    if mode == "green":
        return g > 95 and (g - max(r, b)) > 32
    else:
        return r > 95 and b > 95 and (min(r, b) - g) > 32


def is_soft_chroma(r, g, b, mode):
    if mode == "green":
        return g > 68 and (g - max(r, b)) > 15
    else:
        return r > 68 and b > 68 and (min(r, b) - g) > 15


def extract_quadrant_rgba(sheet_img, qx, qy, mode):
    """Extract clean cropped RGBA sprite from 1 quadrant of a 2x2 chroma-key sheet."""
    W, H = sheet_img.size
    qw, qh = W // 2, H // 2
    crop = sheet_img.crop((qx * qw, qy * qh, (qx + 1) * qw, (qy + 1) * qh)).convert("RGB")
    px = crop.load()

    bg = [[False] * qw for _ in range(qh)]
    q = deque()
    for x in range(qw):
        for y in (0, qh - 1):
            if is_chroma(*px[x, y], mode) and not bg[y][x]:
                bg[y][x] = True
                q.append((x, y))
    for y in range(qh):
        for x in (0, qw - 1):
            if is_chroma(*px[x, y], mode) and not bg[y][x]:
                bg[y][x] = True
                q.append((x, y))

    while q:
        x, y = q.popleft()
        for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
            if 0 <= nx < qw and 0 <= ny < qh and not bg[ny][nx]:
                if is_chroma(*px[nx, ny], mode):
                    bg[ny][nx] = True
                    q.append((nx, ny))

    # Punch enclosed chroma pockets (roll-cage openings on Dune Bug, suspension wishbones on Apex GT, etc.)
    for y in range(qh):
        for x in range(qw):
            if not bg[y][x]:
                r, g, b = px[x, y]
                if mode == "green" and g > 145 and (g - max(r, b)) > 55:
                    bg[y][x] = True
                elif mode == "magenta" and r > 155 and b > 155 and (min(r, b) - g) > 60:
                    bg[y][x] = True

    # Strip anti-aliased chroma fringe
    for _ in range(3):
        to_bg = []
        for y in range(1, qh - 1):
            for x in range(1, qw - 1):
                if not bg[y][x]:
                    if bg[y - 1][x] or bg[y + 1][x] or bg[y][x - 1] or bg[y][x + 1]:
                        if is_soft_chroma(*px[x, y], mode):
                            to_bg.append((x, y))
        for x, y in to_bg:
            bg[y][x] = True

    rgba = Image.new("RGBA", (qw, qh), (0, 0, 0, 0))
    out = rgba.load()
    minx, miny, maxx, maxy = qw, qh, -1, -1
    for y in range(qh):
        for x in range(qw):
            if bg[y][x]:
                continue
            r, g, b = px[x, y]
            near_bg = (
                x == 0 or y == 0 or x == qw - 1 or y == qh - 1
                or bg[y - 1][x] or bg[y + 1][x] or bg[y][x - 1] or bg[y][x + 1]
            )
            if near_bg:
                if mode == "green" and g > max(r, b):
                    g = max(r, b)
                    if r < 75 and b < 75:
                        r, g, b = 18, 20, 30
                elif mode == "magenta" and min(r, b) > g:
                    if g < 75:
                        r, g, b = 18, 20, 30
                    else:
                        r = min(r, g + 20)
                        b = min(b, g + 20)
            out[x, y] = (r, g, b, 255)
            if x < minx: minx = x
            if y < miny: miny = y
            if x > maxx: maxx = x
            if y > maxy: maxy = y

    if maxx < minx:
        raise ValueError(f"Empty quadrant ({qx},{qy})")
    return rgba.crop((max(0, minx - 1), max(0, miny - 1), min(qw, maxx + 2), min(qh, maxy + 2)))


def resize_sprite(cropped, max_w, max_h, mode, contrast=1.10, color=1.14, alpha_cut=118):
    cw, ch = cropped.size
    scale = min(max_w / cw, max_h / ch)
    tw = max(8, int(round(cw * scale)))
    th = max(8, int(round(ch * scale)))
    small = cropped.resize((tw, th), Image.Resampling.LANCZOS)
    rgb_part = ImageEnhance.Contrast(small.convert("RGB")).enhance(contrast)
    rgb_part = ImageEnhance.Color(rgb_part).enhance(color)
    sp = rgb_part.load()
    ap = small.getchannel("A").load()
    final = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
    fp = final.load()
    for y in range(th):
        for x in range(tw):
            if ap[x, y] >= alpha_cut:
                r, g, b = sp[x, y]
                if mode == "green" and g > max(r, b) + 18:
                    g = max(r, b)
                elif mode == "magenta" and min(r, b) > g + 18:
                    r = min(r, g + 18)
                    b = min(b, g + 18)
                fp[x, y] = (r, g, b, 255)
    return final


def prepare_bg_title(path):
    img = Image.open(path).convert("RGB")
    small = img.resize((LW, LH), Image.Resampling.LANCZOS)
    small = ImageEnhance.Contrast(small).enhance(1.08)
    small = ImageEnhance.Color(small).enhance(1.12)
    return small


def prepare_bg_garage(path):
    """Shift garage turntable upward by ~11% so the glowing spotlight podium sits cleanly at y=42..67
    right under the 3/4 showcase kart while leaving dark midnight showroom floor for stat bars & NEXT >."""
    img = Image.open(path).convert("RGB")
    w, h = img.size
    shift_y = int(h * 0.115)
    shifted = Image.new("RGB", (w, h), (10, 14, 26))
    shifted.paste(img.crop((0, shift_y, w, h)), (0, 0))
    # Smoothly fade bottom 28% into deep midnight showroom navy so stat bars pop with crisp contrast
    small = shifted.resize((LW, LH), Image.Resampling.LANCZOS)
    small = ImageEnhance.Contrast(small).enhance(1.08)
    small = ImageEnhance.Color(small).enhance(1.12)
    px = small.load()
    for y in range(74, LH):
        t = min(1.0, (y - 74) / 48.0)
        k = 1.0 - 0.58 * t
        for x in range(LW):
            r, g, b = px[x, y]
            px[x, y] = (
                int(r * k + 10 * (1.0 - k)),
                int(g * k + 14 * (1.0 - k)),
                int(b * k + 28 * (1.0 - k)),
            )
    return small


def build_palette(bgs, rle_sprites, raw_sprites):
    samples = []
    for _, img in bgs:
        px = img.load()
        for y in range(LH):
            for x in range(LW):
                dx, dy = x - LC, y - LC
                if dx * dx + dy * dy <= 76 * 76:
                    samples.append(px[x, y])
    for _, img in rle_sprites:
        w, h = img.size
        px = img.load()
        for _ in range(4):
            for y in range(h):
                for x in range(w):
                    r, g, b, a = px[x, y]
                    if a >= 128:
                        samples.append((r, g, b))
    for _, img in raw_sprites:
        w, h = img.size
        px = img.load()
        for _ in range(5):
            for y in range(h):
                for x in range(w):
                    r, g, b, a = px[x, y]
                    if a >= 128:
                        samples.append((r, g, b))

    side = int(math.ceil(math.sqrt(len(samples))))
    collage = Image.new("RGB", (side, side), (0, 0, 0))
    collage.putdata(samples)
    extra = 256 - CORE_PAL_COUNT
    q = collage.quantize(colors=extra, method=Image.Quantize.MEDIANCUT)
    raw_pal = q.getpalette()[: extra * 3]

    pal_565, pal_rgb = [], []
    for r, g, b in BASE_COLORS:
        c565 = rgb_to_565(r, g, b)
        pal_565.append(c565)
        pal_rgb.append(rgb565_to_rgb(c565))
    for i in range(extra):
        c565 = rgb_to_565(raw_pal[i * 3], raw_pal[i * 3 + 1], raw_pal[i * 3 + 2])
        pal_565.append(c565)
        pal_rgb.append(rgb565_to_rgb(c565))
    assert len(pal_565) == 256
    return pal_565, pal_rgb


def build_nearest_lut(pal_rgb):
    lut = [[[0] * 32 for _ in range(32)] for _ in range(32)]
    n = len(pal_rgb)
    for ri in range(32):
        r = ri * 255 // 31
        for gi in range(32):
            g = gi * 255 // 31
            for bi in range(32):
                b = bi * 255 // 31
                best_i = 1
                best_d = 1 << 30
                for idx in range(1, n):
                    pr, pg, pb = pal_rgb[idx]
                    rm = (r + pr) >> 1
                    dr, dg, db = r - pr, g - pg, b - pb
                    d = (((512 + rm) * dr * dr) >> 8) + 4 * dg * dg + (((767 - rm) * db * db) >> 8)
                    if d < best_d:
                        best_d = d
                        best_i = idx
                lut[ri][gi][bi] = best_i
    return lut


def build_kart_col_remaps(pal_rgb, lut):
    """Build 6 vibrant kart livery HSV-preserving remap LUTs [KC_COUNT][256].
    Preserves black ink outlines, dark rubber tires, silver chrome, white racing stripes/helmets,
    dark glass visors/windshields, and bright yellow headlights; shifts chassis paint cleanly."""
    # Target (hue_deg, sat_mult, val_mult) for KC_RED..KC_GREEN
    TARGETS = [
        (  4.0, 1.06, 1.02),  # 0 KC_RED    (Zipster crimson)
        (194.0, 1.04, 1.02),  # 1 KC_CYAN   (Apex GT electric cyan)
        ( 26.0, 1.08, 1.03),  # 2 KC_ORANGE (Dune Bug fiery orange)
        (278.0, 1.05, 0.98),  # 3 KC_PURPLE (Drift X neon purple)
        ( 48.0, 1.08, 1.05),  # 4 KC_YELLOW (Tanker racing gold)
        (130.0, 1.06, 1.00),  # 5 KC_GREEN  (6th emerald AI racer!)
    ]
    remaps = []
    for target_h, smul, vmul in TARGETS:
        tbl = [0]
        for idx in range(1, 256):
            r, g, b = pal_rgb[idx]
            h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
            h_deg = h * 360.0
            # Keep ink outlines, dark tires, neutral chrome/silver, white stripes/helmets, dark visors
            is_headlight = (44.0 <= h_deg <= 64.0 and v > 0.88 and s < 0.72)
            if s < 0.28 or v < 0.24 or (v > 0.88 and s < 0.32) or is_headlight:
                tbl.append(idx)
                continue
            nh = (target_h + (v - 0.55) * 14.0) % 360.0
            ns = max(0.24, min(1.0, s * smul))
            nv = max(0.20, min(1.0, v * vmul))
            nr, ng, nb = colorsys.hsv_to_rgb(nh / 360.0, ns, nv)
            ri = max(0, min(31, int(nr * 255.0) >> 3))
            gi = max(0, min(31, int(ng * 255.0) >> 3))
            bi = max(0, min(31, int(nb * 255.0) >> 3))
            tbl.append(int(lut[ri][gi][bi]))
        remaps.append(tbl)
    return remaps


BAYER2 = ((0, 2), (3, 1))


def map_bg_indices(img, lut):
    px = img.load()
    buf = bytearray(LW * LH)
    for y in range(LH):
        row_off = y * LW
        for x in range(LW):
            dx, dy = x - LC, y - LC
            if dx * dx + dy * dy > 76 * 76:
                buf[row_off + x] = 0
                continue
            r, g, b = px[x, y]
            d = (BAYER2[y & 1][x & 1] - 1.5) * 4.0
            r = max(0, min(255, int(r + d)))
            g = max(0, min(255, int(g + d)))
            b = max(0, min(255, int(b + d)))
            buf[row_off + x] = int(lut[r >> 3][g >> 3][b >> 3])
    return bytes(buf)


def map_sprite_indices(img, lut):
    w, h = img.size
    px = img.load()
    rows = []
    for y in range(h):
        row = bytearray(w)
        for x in range(w):
            r, g, b, a = px[x, y]
            row[x] = 0 if a < 128 else int(lut[r >> 3][g >> 3][b >> 3])
        rows.append(bytes(row))
    return w, h, rows


def lzss_compress(data):
    n = len(data)
    out = bytearray()
    pos = 0
    buckets = {}
    while pos < n:
        flag_pos = len(out)
        out.append(0)
        flags = 0
        for bit in range(8):
            if pos >= n:
                break
            best_len = 0
            best_dist = 0
            if pos + 3 <= n:
                cand = buckets.get(data[pos : pos + 3])
                if cand:
                    max_l = min(18, n - pos)
                    for prev in reversed(cand):
                        dist = pos - prev
                        if dist > 4096:
                            break
                        ml = 3
                        while ml < max_l and data[prev + ml] == data[pos + ml]:
                            ml += 1
                        if ml > best_len:
                            best_len = ml
                            best_dist = dist
                            if best_len == 18:
                                break
            if best_len >= 3:
                flags |= 1 << bit
                code = ((best_dist - 1) << 4) | (best_len - 3)
                out.append(code & 0xFF)
                out.append((code >> 8) & 0xFF)
                for k in range(best_len):
                    p2 = pos + k
                    if p2 + 3 <= n:
                        lst = buckets.setdefault(data[p2 : p2 + 3], [])
                        lst.append(p2)
                        if len(lst) > 32:
                            del lst[:-32]
                pos += best_len
            else:
                out.append(data[pos])
                if pos + 3 <= n:
                    lst = buckets.setdefault(data[pos : pos + 3], [])
                    lst.append(pos)
                    if len(lst) > 32:
                        del lst[:-32]
                pos += 1
        out[flag_pos] = flags
    return bytes(out)


def encode_sprite_rle(w, h, rows):
    blob = bytearray()
    offs = []
    for y in range(h):
        offs.append(len(blob))
        row = rows[y]
        x = 0
        while x < w:
            skip = 0
            while x < w and row[x] == 0 and skip < 254:
                x += 1
                skip += 1
            if x >= w:
                break
            start = x
            rlen = 0
            while x < w and row[x] != 0 and rlen < 254:
                x += 1
                rlen += 1
            blob.append(skip)
            blob.append(rlen)
            blob.extend(row[start : start + rlen])
        blob.append(0)
        blob.append(0)
    return offs, bytes(blob)


def main():
    print(f"Packing Mini GP pixel-art anime arcade kart assets from: {SRC_DIR}")

    title_path = find_latest("mg_bg_title")
    garage_path = find_latest("mg_bg_garage")
    print(f"  BG  MG_BG_TITLE      <- {os.path.basename(title_path)}")
    print(f"  BG  MG_BG_GARAGE     <- {os.path.basename(garage_path)}")
    bgs = [
        ("MG_BG_TITLE",  prepare_bg_title(title_path)),
        ("MG_BG_GARAGE", prepare_bg_garage(garage_path)),
    ]

    sh_34a = Image.open(find_latest("mg_karts_34_a"))
    sh_34b = Image.open(find_latest("mg_karts_34_b"))
    sh_tp1 = Image.open(find_latest("mg_top_karts_1"))
    sh_tp2 = Image.open(find_latest("mg_top_karts_2"))

    # Row-RLE sprites: 5 showcase 3/4 karts + 5 scenery/item props
    rle_specs = [
        ("MG_SPR_SHOW_0",    sh_34a, 0, 0, "green",   64, 45),  # ZIPSTER
        ("MG_SPR_SHOW_1",    sh_34a, 1, 0, "green",   64, 45),  # APEX GT
        ("MG_SPR_SHOW_2",    sh_34a, 0, 1, "green",   64, 45),  # DUNE BUG
        ("MG_SPR_SHOW_3",    sh_34a, 1, 1, "green",   64, 45),  # DRIFT X
        ("MG_SPR_SHOW_4",    sh_34b, 0, 0, "magenta", 64, 45),  # TANKER
        ("MG_SPR_PINE",      sh_34b, 1, 0, "magenta", 18, 18),  # Sunny lush pine
        ("MG_SPR_SNOW_PINE", sh_34b, 0, 1, "magenta", 18, 18),  # Frost alpine pine
        ("MG_SPR_ITEMBOX",   sh_34b, 1, 1, "magenta", 14, 14),  # Glowing ? mystery cube
        ("MG_SPR_ROCK",      sh_tp2, 1, 0, "magenta", 18, 18),  # Desert canyon boulder
        ("MG_SPR_PYLON",     sh_tp2, 0, 1, "magenta", 16, 16),  # Neon cyberpunk pylon
    ]
    rle_sprites = []
    for name, sh, qx, qy, mode, mw, mh in rle_specs:
        crop = extract_quadrant_rgba(sh, qx, qy, mode)
        sp = resize_sprite(crop, mw, mh, mode)
        rle_sprites.append((name, sp))
        print(f"  RLE {name:18s} -> {sp.size[0]:2d}x{sp.size[1]:2d}")

    # Raw supersampled top-down rotatable sprites (5 karts + 1 homing rocket)
    raw_specs = [
        ("MG_TOP_0",      sh_tp1, 0, 0, "green",   38, 28),  # ZIPSTER top-down
        ("MG_TOP_1",      sh_tp1, 1, 0, "green",   38, 28),  # APEX GT top-down
        ("MG_TOP_2",      sh_tp1, 0, 1, "green",   38, 28),  # DUNE BUG top-down
        ("MG_TOP_3",      sh_tp1, 1, 1, "green",   38, 28),  # DRIFT X top-down
        ("MG_TOP_4",      sh_tp2, 0, 0, "magenta", 38, 28),  # TANKER top-down
        ("MG_TOP_ROCKET", sh_tp2, 1, 1, "magenta", 22, 12),  # Homing rocket top-down
    ]
    raw_sprites = []
    for name, sh, qx, qy, mode, mw, mh in raw_specs:
        crop = extract_quadrant_rgba(sh, qx, qy, mode)
        sp = resize_sprite(crop, mw, mh, mode, contrast=1.14, color=1.16, alpha_cut=112)
        raw_sprites.append((name, sp))
        print(f"  RAW {name:18s} -> {sp.size[0]:2d}x{sp.size[1]:2d}")

    print("Building unified 256-color RGB565 Mini GP palette & 6-color livery remap LUTs...")
    pal_565, pal_rgb = build_palette(bgs, rle_sprites, raw_sprites)
    lut = build_nearest_lut(pal_rgb)
    col_remaps = build_kart_col_remaps(pal_rgb, lut)

    encoded_bgs = []
    bg_total = 0
    for name, img in bgs:
        raw = map_bg_indices(img, lut)
        comp = lzss_compress(raw)
        bg_total += len(comp)
        encoded_bgs.append((name, raw, comp))
        print(f"  LZSS {name:16s}: {len(comp):6d} B ({len(comp)*100.0/len(raw):.1f}%)")

    encoded_rle = []
    rle_total = 0
    for name, img in rle_sprites:
        w, h, rows = map_sprite_indices(img, lut)
        offs, blob = encode_sprite_rle(w, h, rows)
        rle_total += len(blob) + h * 2
        encoded_rle.append((name, w, h, rows, offs, blob))

    encoded_raw = []
    raw_total = 0
    for name, img in raw_sprites:
        w, h, rows = map_sprite_indices(img, lut)
        flat = b"".join(rows)
        raw_total += len(flat)
        encoded_raw.append((name, w, h, rows, flat))

    print(f"TOTAL MINIGP ROM ART: BGs={bg_total/1024:.1f} KB, RLE={rle_total/1024:.1f} KB, "
          f"RAW_TOP={raw_total/1024:.1f} KB, Remap=1.5 KB, "
          f"Grand={(bg_total+rle_total+raw_total+1536)/1024:.1f} KB")

    # Render verification preview sheets!
    out_dir = os.path.join(GAME_DIR, "host", "out")
    os.makedirs(out_dir, exist_ok=True)

    # 1. Both BGs preview
    bg_sheet = Image.new("RGB", (2 * 316, 316), (22, 24, 32))
    for i, (_, raw, _) in enumerate(encoded_bgs):
        tile = Image.new("RGB", (LW, LH))
        tp = tile.load()
        for y in range(LH):
            for x in range(LW):
                dx, dy = x - LC, y - LC
                tp[x, y] = (28, 30, 38) if dx * dx + dy * dy > 76 * 76 else pal_rgb[raw[y * LW + x]]
        bg_sheet.paste(tile.resize((LW * 2, LH * 2), Image.Resampling.NEAREST), (i * 316 + 3, 3))
    bg_sheet.save(os.path.join(out_dir, "mg_art_bgs_preview.png"))

    # 2. All 5 showcase karts + 5 scenery/item sprites preview (5 cols x 2 rows)
    scols, srows = 5, 2
    scw, sch = 148, 112
    sp_sheet = Image.new("RGB", (scols * scw, srows * sch), (40, 48, 68))
    for i, (_, w, h, rows, _, _) in enumerate(encoded_rle):
        tile = Image.new("RGB", (w, h), (40, 48, 68))
        tp = tile.load()
        for y in range(h):
            for x in range(w):
                idx = rows[y][x]
                if idx != 0:
                    tp[x, y] = pal_rgb[idx]
                elif ((x >> 2) ^ (y >> 2)) & 1:
                    tp[x, y] = (52, 62, 86)
        sc = 2 if w > 30 else 3
        t2 = tile.resize((w * sc, h * sc), Image.Resampling.NEAREST)
        sp_sheet.paste(t2, ((i % scols) * scw + (scw - w * sc) // 2, (i // scols) * sch + (sch - h * sc) // 2))
    sp_sheet.save(os.path.join(out_dir, "mg_art_show_preview.png"))

    # 3. All 5 top-down karts + rocket + green AI remap preview (6 cols x 2 rows: native + rotated 35 deg)
    tcols, trows = 6, 2
    tcw, tch = 104, 88
    tp_sheet = Image.new("RGB", (tcols * tcw, trows * tch), (62, 66, 78))
    for i in range(6):
        _, w, h, rows, _ = encoded_raw[i]
        tile = Image.new("RGB", (w, h), (62, 66, 78))
        tp = tile.load()
        for y in range(h):
            for x in range(w):
                idx = rows[y][x]
                if idx != 0:
                    tp[x, y] = pal_rgb[idx]
        t2 = tile.resize((w * 2, h * 2), Image.Resampling.NEAREST)
        tp_sheet.paste(t2, (i * tcw + (tcw - w * 2) // 2, (tch - h * 2) // 2))

        # Row 2: test KC_GREEN (5) AI remap for first 5 karts, and KC_CYAN for Zipster in slot 5
        src_i = i if i < 5 else 0
        rm = col_remaps[5] if i < 5 else col_remaps[1]
        _, w2, h2, rows2, _ = encoded_raw[src_i]
        tile2 = Image.new("RGB", (w2, h2), (62, 66, 78))
        tp2 = tile2.load()
        for y in range(h2):
            for x in range(w2):
                idx = rows2[y][x]
                if idx != 0:
                    tp2[x, y] = pal_rgb[rm[idx]]
        t3 = tile2.resize((w2 * 2, h2 * 2), Image.Resampling.NEAREST)
        tp_sheet.paste(t3, (i * tcw + (tcw - w2 * 2) // 2, tch + (tch - h2 * 2) // 2))
    tp_sheet.save(os.path.join(out_dir, "mg_art_top_preview.png"))

    # Emit main/mg_art_data.h
    h_path = os.path.join(MAIN_DIR, "mg_art_data.h")
    with open(h_path, "w") as f:
        f.write("// AUTO-GENERATED by tools/pack_mg_art.py — Mini GP 256-color pixel-art anime assets.\n")
        f.write("#pragma once\n\n#include <stdbool.h>\n#include <stdint.h>\n#include \"gfx.h\"\n\n")
        f.write("typedef enum {\n")
        for i, (name, _, _) in enumerate(encoded_bgs):
            f.write(f"    {name} = {i},\n")
        f.write(f"    MG_BG_COUNT = {len(encoded_bgs)}\n}} mg_bg_id_t;\n\n")

        f.write("typedef enum {\n")
        for i, (name, _, _, _, _, _) in enumerate(encoded_rle):
            f.write(f"    {name} = {i},\n")
        f.write(f"    MG_SPR_COUNT = {len(encoded_rle)}\n}} mg_spr_id_t;\n\n")

        f.write("extern const uint16_t mg_art_palette[256];\n")
        f.write("extern const uint8_t  mg_col_remap[KC_COUNT][256];\n\n")
        f.write("void mg_decode_bg(mg_bg_id_t id, uint8_t out[LH][LW]);\n")
        f.write("void mg_draw_sprite(const band_t *B, mg_spr_id_t id, int cx, int bottom_y,\n"
                "                    bool flip_x, const uint8_t *remap);\n")
        f.write("void mg_draw_sprite_center(const band_t *B, mg_spr_id_t id, int cx, int cy,\n"
                "                           bool flip_x, const uint8_t *remap);\n")
        f.write("void mg_draw_top_kart(const band_t *B, int cx, int cy, float ang, int spec, int col,\n"
                "                      int native_col, float scale, bool star, bool boost, int drift_lvl, int anim);\n")
        f.write("void mg_draw_rocket(const band_t *B, int cx, int cy, float ang, int anim);\n")

    # Emit main/mg_art_data.c
    c_path = os.path.join(MAIN_DIR, "mg_art_data.c")
    with open(c_path, "w") as f:
        f.write("// AUTO-GENERATED by tools/pack_mg_art.py — Mini GP 256-color pixel-art anime assets.\n")
        f.write("#include \"mg_art_data.h\"\n#include <math.h>\n#include <stddef.h>\n#include <string.h>\n\n")

        f.write("const uint16_t mg_art_palette[256] = {\n")
        for i in range(0, 256, 8):
            f.write("    " + ", ".join(f"0x{pal_565[j]:04X}u" for j in range(i, i + 8)) + ",\n")
        f.write("};\n\n")

        f.write("const uint8_t mg_col_remap[KC_COUNT][256] = {\n")
        for c in range(6):
            f.write("    {\n")
            for i in range(0, 256, 16):
                f.write("        " + ",".join(str(col_remaps[c][j]) for j in range(i, i + 16)) + ",\n")
            f.write("    },\n")
        f.write("};\n\n")

        for i, (_, _, comp) in enumerate(encoded_bgs):
            f.write(f"static const uint8_t s_bg_{i}[{len(comp)}] = {{\n")
            for k in range(0, len(comp), 16):
                f.write("    " + ",".join(str(b) for b in comp[k : k + 16]) + ",\n")
            f.write("};\n")
        f.write("\nstatic const struct { const uint8_t *data; uint32_t len; } s_bgs[MG_BG_COUNT] = {\n")
        for i, (_, _, comp) in enumerate(encoded_bgs):
            f.write(f"    {{ s_bg_{i}, {len(comp)}u }},\n")
        f.write("};\n\n")

        for i, (_, w, h, _, offs, blob) in enumerate(encoded_rle):
            f.write(f"static const uint16_t s_off_{i}[{h}] = {{{','.join(str(o) for o in offs)}}};\n")
            f.write(f"static const uint8_t s_dat_{i}[{len(blob)}] = {{\n")
            for k in range(0, len(blob), 16):
                f.write("    " + ",".join(str(b) for b in blob[k : k + 16]) + ",\n")
            f.write("};\n")

        f.write("\ntypedef struct { uint8_t w, h; const uint16_t *offs; const uint8_t *data; } mg_spr_t;\n")
        f.write("static const mg_spr_t s_sprs[MG_SPR_COUNT] = {\n")
        for i, (_, w, h, _, _, _) in enumerate(encoded_rle):
            f.write(f"    {{ {w}u, {h}u, s_off_{i}, s_dat_{i} }},\n")
        f.write("};\n\n")

        for i, (_, w, h, _, flat) in enumerate(encoded_raw):
            f.write(f"static const uint8_t s_raw_{i}[{len(flat)}] = {{\n")
            for k in range(0, len(flat), 16):
                f.write("    " + ",".join(str(b) for b in flat[k : k + 16]) + ",\n")
            f.write("};\n")

        f.write("\ntypedef struct { uint8_t w, h; const uint8_t *px; } mg_raw_t;\n")
        f.write("static const mg_raw_t s_top_karts[5] = {\n")
        for i in range(5):
            _, w, h, _, _ = encoded_raw[i]
            f.write(f"    {{ {w}u, {h}u, s_raw_{i} }},\n")
        f.write("};\n")
        _, rw, rh, _, _ = encoded_raw[5]
        f.write(f"static const mg_raw_t s_top_rocket = {{ {rw}u, {rh}u, s_raw_5 }};\n\n")

        f.write(
            """void mg_decode_bg(mg_bg_id_t id, uint8_t out[LH][LW])
{
    if ((unsigned)id >= MG_BG_COUNT) { memset(out, 0, LW * LH); return; }
    const uint8_t *src = s_bgs[id].data;
    uint32_t slen = s_bgs[id].len, si = 0;
    uint8_t *dst = &out[0][0];
    uint32_t di = 0, total = (uint32_t)(LW * LH);
    while (si < slen && di < total) {
        uint8_t flags = src[si++];
        for (int bit = 0; bit < 8 && di < total && si < slen; bit++) {
            if (flags & (1u << bit)) {
                uint16_t code = (uint16_t)src[si] | ((uint16_t)src[si + 1] << 8);
                si += 2;
                uint32_t dist = (uint32_t)(code >> 4) + 1u;
                uint32_t len  = (uint32_t)(code & 0x0Fu) + 3u;
                if (dist > di) { di = total; break; }
                uint32_t sp = di - dist;
                while (len-- && di < total) dst[di++] = dst[sp++];
            } else {
                dst[di++] = src[si++];
            }
        }
    }
}

static void blit_mg_xy(const band_t *B, mg_spr_id_t id, int x0, int y0,
                       bool flip_x, const uint8_t *remap)
{
    if ((unsigned)id >= MG_SPR_COUNT) return;
    const mg_spr_t *s = &s_sprs[id];
    int w = s->w, h = s->h;
    if (y0 + h <= B->y0 || y0 >= B->y1 || x0 + w <= 0 || x0 >= LW) return;

    int ry0 = B->y0 > y0 ? (B->y0 - y0) : 0;
    int ry1 = B->y1 < y0 + h ? (B->y1 - y0) : h;

    for (int ry = ry0; ry < ry1; ry++) {
        int yy = y0 + ry;
        int xa = gfx_xa[yy], xb = gfx_xb[yy];
        if (xa >= xb) continue;
        uint8_t *dst = B->px + (yy - B->y0) * LWP;
        const uint8_t *p = s->data + s->offs[ry];
        int sx = 0;
        for (;;) {
            uint8_t skip = p[0], rlen = p[1];
            p += 2;
            if (skip == 0 && rlen == 0) break;
            sx += skip;
            if (!flip_x) {
                int dx = x0 + sx;
                int c0 = xa > dx ? (xa - dx) : 0;
                int c1 = xb < dx + rlen ? (xb - dx) : rlen;
                if (c0 < c1) {
                    if (remap) {
                        for (int k = c0; k < c1; k++) dst[dx + k] = remap[p[k]];
                    } else {
                        memcpy(dst + dx + c0, p + c0, (size_t)(c1 - c0));
                    }
                }
            } else {
                for (int k = 0; k < rlen; k++) {
                    int dx = x0 + (w - 1 - (sx + k));
                    if (dx >= xa && dx < xb) dst[dx] = remap ? remap[p[k]] : p[k];
                }
            }
            p += rlen;
            sx += rlen;
        }
    }
}

void mg_draw_sprite(const band_t *B, mg_spr_id_t id, int cx, int bottom_y,
                    bool flip_x, const uint8_t *remap)
{
    if ((unsigned)id >= MG_SPR_COUNT) return;
    blit_mg_xy(B, id, cx - s_sprs[id].w / 2, bottom_y - s_sprs[id].h, flip_x, remap);
}

void mg_draw_sprite_center(const band_t *B, mg_spr_id_t id, int cx, int cy,
                           bool flip_x, const uint8_t *remap)
{
    if ((unsigned)id >= MG_SPR_COUNT) return;
    blit_mg_xy(B, id, cx - s_sprs[id].w / 2, cy - s_sprs[id].h / 2, flip_x, remap);
}

void mg_draw_top_kart(const band_t *B, int cx, int cy, float ang, int spec, int col,
                      int native_col, float scale, bool star, bool boost, int drift_lvl, int anim)
{
    const mg_raw_t *k = &s_top_karts[((spec % 5) + 5) % 5];
    int tw = k->w, th = k->h;
    /* Supersampled mapping: ~38x26 source texture -> ~24x16.5 crisp screen pixels at scale=1.0 */
    float inv_s = 1.56f / (scale > 0.1f ? scale : 1.0f);
    int rad = (int)((tw * 0.55f + (boost ? 12.0f : (drift_lvl > 0 ? 8.0f : 4.0f))) / inv_s) + 3;
    if (cy + rad < B->y0 || cy - rad >= B->y1 || cx + rad < 0 || cx - rad >= LW) return;

    float ca = cosf(ang), sa = sinf(ang);
    int dux = (int)lroundf(ca * inv_s * 65536.0f);
    int duy = (int)lroundf(sa * inv_s * 65536.0f);
    int dvx = (int)lroundf(-sa * inv_s * 65536.0f);
    int dvy = (int)lroundf(ca * inv_s * 65536.0f);

    int hwf = tw << 15;
    int hhf = th << 15;
    /* Shadow sample shift (-1, -2) in screen space -> kart silhouette shadow cast at (+1, +2) */
    int sh_du = -dux - 2 * duy;
    int sh_dv = -dvx - 2 * dvy;

    const uint8_t *remap = NULL;
    if (star) {
        remap = mg_col_remap[(anim / 2) % KC_COUNT];
    } else if (col != native_col) {
        remap = mg_col_remap[((col % KC_COUNT) + KC_COUNT) % KC_COUNT];
    }

    int sy0 = gfx_maxi(B->y0, cy - rad);
    int sy1 = gfx_mini(B->y1, cy + rad + 1);
    int sx0_base = gfx_maxi(0, cx - rad);
    int sx1_base = gfx_mini(LW, cx + rad + 1);
    int flame_len = (anim & 1) ? 11 : 8;

    for (int py = sy0; py < sy1; py++) {
        int xa = gfx_maxi(sx0_base, gfx_xa[py]);
        int xb = gfx_mini(sx1_base, gfx_xb[py]);
        if (xa >= xb) continue;
        uint8_t *row = B->px + (py - B->y0) * LWP;
        int dy = py - cy;
        int dx0 = xa - cx;
        int uf = hwf + dx0 * dux + dy * duy;
        int vf = hhf + dx0 * dvx + dy * dvy;

        for (int px = xa; px < xb; px++, uf += dux, vf += dvx) {
            int u = uf >> 16;
            int v = vf >> 16;
            uint8_t c = 0;
            if ((unsigned)u < (unsigned)tw && (unsigned)v < (unsigned)th) {
                c = k->px[v * tw + u];
                if (c) {
                    if (star && (((px + py + anim) & 7) == 0)) c = P_WHITE;
                    else if (remap) c = remap[c];
                    row[px] = c;
                    continue;
                }
            }
            /* Blazing twin turbo exhaust flames behind tail (u < 0) */
            if (boost && u < 1 && u >= -flame_len) {
                int lv = v - (th >> 1);
                int alv = lv < 0 ? -lv : lv;
                int fmax = 6 - ((-u) * 5) / flame_len;
                if (alv <= fmax && (alv >= 1 || u > -4)) {
                    row[px] = (u > -(flame_len >> 1)) ? P_FIRE_HI : P_FIRE;
                    continue;
                }
            }
            /* Blue / Gold drift sparks bursting off rear tires */
            if (drift_lvl > 0 && u < 4 && u >= -9) {
                int lv = v - (th >> 1);
                int alv = lv < 0 ? -lv : lv;
                if (alv >= (th >> 1) - 5 && alv <= (th >> 1) + 4) {
                    if (((px * 3 + py * 5 + anim) & 3) == 0) {
                        row[px] = (drift_lvl >= 2) ? P_SPARK_G : P_SPARK_B;
                        continue;
                    }
                }
            }
            /* Crisp ground drop-shadow in exact rotated silhouette of the kart */
            int su = (uf + sh_du) >> 16;
            int sv = (vf + sh_dv) >> 16;
            if ((unsigned)su < (unsigned)tw && (unsigned)sv < (unsigned)th) {
                if (k->px[sv * tw + su]) row[px] = P_SHADOW;
            }
        }
    }
}

void mg_draw_rocket(const band_t *B, int cx, int cy, float ang, int anim)
{
    int tw = s_top_rocket.w, th = s_top_rocket.h;
    float inv_s = 1.45f;
    int rad = 11;
    if (cy + rad < B->y0 || cy - rad >= B->y1 || cx + rad < 0 || cx - rad >= LW) return;

    float ca = cosf(ang), sa = sinf(ang);
    int dux = (int)lroundf(ca * inv_s * 65536.0f);
    int duy = (int)lroundf(sa * inv_s * 65536.0f);
    int dvx = (int)lroundf(-sa * inv_s * 65536.0f);
    int dvy = (int)lroundf(ca * inv_s * 65536.0f);
    int hwf = tw << 15;
    int hhf = th << 15;

    int sy0 = gfx_maxi(B->y0, cy - rad);
    int sy1 = gfx_mini(B->y1, cy + rad + 1);
    int sx0_base = gfx_maxi(0, cx - rad);
    int sx1_base = gfx_mini(LW, cx + rad + 1);

    for (int py = sy0; py < sy1; py++) {
        int xa = gfx_maxi(sx0_base, gfx_xa[py]);
        int xb = gfx_mini(sx1_base, gfx_xb[py]);
        if (xa >= xb) continue;
        uint8_t *row = B->px + (py - B->y0) * LWP;
        int dy = py - cy;
        int dx0 = xa - cx;
        int uf = hwf + dx0 * dux + dy * duy;
        int vf = hhf + dx0 * dvx + dy * dvy;

        for (int px = xa; px < xb; px++, uf += dux, vf += dvx) {
            int u = uf >> 16;
            int v = vf >> 16;
            if ((unsigned)u < (unsigned)tw && (unsigned)v < (unsigned)th) {
                uint8_t c = s_top_rocket.px[v * tw + u];
                if (c) {
                    if (u < 6 && ((anim + px) & 1)) c = P_FIRE_HI;
                    row[px] = c;
                }
            }
        }
    }
}
"""
        )

    print(f"Wrote {h_path}")
    print(f"Wrote {c_path}")
    print(f"Previews saved in {out_dir}")


if __name__ == "__main__":
    main()
