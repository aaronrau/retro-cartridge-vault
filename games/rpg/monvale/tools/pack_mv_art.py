#!/usr/bin/env python3
"""
Pack Monster Vale (games/rpg/monvale) 16-bit Japanese pixel-art anime biome backgrounds,
all 16 monster archetypes (40x40 battle/dex + 18x18 overworld buddy), anime cast, and
overworld props into a 256-color RGB565 C ROM table (main/mv_art_data.h + main/mv_art_data.c)
with LZSS backgrounds, row-RLE sprites, and 6-element HSV-preserving anime hue-remap LUTs.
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

# Exact 80 base colors matching games/rpg/monvale/main/gfx.h enum P_BG..P_CRYSTAL (0..79)
BASE_COLORS = [
    (  0,   0,   0),  # 0  P_BG (also sprite transparent key)
    (102, 208,  86),  # 1  P_GRASS
    ( 62, 162,  66),  # 2  P_GRASS_DK
    (164, 240, 112),  # 3  P_GRASS_HI
    ( 48, 164,  60),  # 4  P_TALL
    (138, 236,  96),  # 5  P_TALL_HI
    (234, 200, 134),  # 6  P_ROAD
    (194, 152,  92),  # 7  P_ROAD_DK
    (228, 218, 182),  # 8  P_PLAZA
    (178, 166, 132),  # 9  P_PLAZA_DK
    ( 54, 166, 246),  # 10 P_WATER
    (168, 236, 255),  # 11 P_WATER_HI
    ( 34, 118, 208),  # 12 P_WATER_DK
    (248, 224, 148),  # 13 P_SAND
    (212, 178, 102),  # 14 P_SAND_DK
    (186, 122,  82),  # 15 P_ASH
    (138,  82,  54),  # 16 P_ASH_DK
    (248, 102,  32),  # 17 P_LAVA
    (255, 228,  84),  # 18 P_LAVA_HI
    (124, 104, 206),  # 19 P_STAR_G
    ( 86,  68, 162),  # 20 P_STAR_DK
    (188, 156, 252),  # 21 P_STAR_HI
    ( 50, 166,  72),  # 22 P_TREE
    ( 28, 108,  48),  # 23 P_TREE_DK
    (134, 228,  98),  # 24 P_TREE_HI
    (162, 146, 132),  # 25 P_ROCK
    (106,  92,  84),  # 26 P_ROCK_DK
    (214, 202, 184),  # 27 P_ROCK_HI
    (176, 114,  58),  # 28 P_WOOD
    (118,  70,  34),  # 29 P_WOOD_DK
    (252, 214,  76),  # 30 P_SHRINE
    (255, 252, 210),  # 31 P_SHRINE_HI
    ( 44,  92,  58),  # 32 P_SHADOW
    (248,  84,  42),  # 33 P_FIRE
    (255, 212,  76),  # 34 P_FIRE_HI
    (166,  42,  24),  # 35 P_FIRE_DK
    ( 52, 172, 252),  # 36 P_AQUA
    (168, 240, 255),  # 37 P_AQUA_HI
    ( 26, 104, 186),  # 38 P_AQUA_DK
    ( 72, 212,  92),  # 39 P_LEAF
    (178, 252, 134),  # 40 P_LEAF_HI
    ( 32, 134,  54),  # 41 P_LEAF_DK
    (255, 222,  48),  # 42 P_BOLT
    (255, 252, 182),  # 43 P_BOLT_HI
    (186, 136,  18),  # 44 P_BOLT_DK
    (194, 150, 102),  # 45 P_STONE
    (240, 210, 162),  # 46 P_STONE_HI
    (128,  90,  54),  # 47 P_STONE_DK
    (174,  96, 244),  # 48 P_SHAD
    (234, 178, 255),  # 49 P_SHAD_HI
    ( 98,  46, 162),  # 50 P_SHAD_DK
    ( 22,  26,  34),  # 51 P_INK
    (255, 255, 255),  # 52 P_WHITE
    (254, 248, 224),  # 53 P_CREAM
    (252, 208, 168),  # 54 P_SKIN
    (214, 154, 114),  # 55 P_SKIN_DK
    (132,  74,  40),  # 56 P_HAIR
    (196, 126,  72),  # 57 P_HAIR_HI
    (242,  66,  68),  # 58 P_RED
    (162,  32,  42),  # 59 P_RED_DK
    ( 58, 132, 242),  # 60 P_BLUE
    ( 32,  76, 164),  # 61 P_BLUE_DK
    ( 40, 198, 194),  # 62 P_TEAL
    (122, 252, 246),  # 63 P_TEAL_HI
    ( 68, 172, 250),  # 64 P_SKY_TOP
    (136, 214, 255),  # 65 P_SKY_MID
    (254, 242, 194),  # 66 P_SKY_WARM
    (224,  76,  64),  # 67 P_ROOF
    (154,  44,  40),  # 68 P_ROOF_DK
    (172, 182, 194),  # 69 P_GREY
    ( 88, 102, 114),  # 70 P_DGREY
    ( 22,  46,  54),  # 71 P_NIGHT (rich deep anime forest-indigo UI!)
    ( 32,  74,  82),  # 72 P_PANEL
    ( 52, 122, 118),  # 73 P_PANEL_HI
    (246, 232, 168),  # 74 P_PANEL_EDGE
    (255, 218,  56),  # 75 P_GOLD
    (176, 120,  22),  # 76 P_GOLD_DK
    ( 76, 240, 114),  # 77 P_HP
    (255, 210,  46),  # 78 P_HP_MID
    (252,  76,  68),  # 79 P_HP_LOW
    ( 86, 202, 255),  # 80 P_XP
    (250, 114, 216),  # 81 P_CRYSTAL
]
CORE_PAL_COUNT = len(BASE_COLORS)  # 82! Let's assert exact match with gfx.h!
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


def is_chroma(r, g, b, mode, extra_halo=False):
    if mode == "green":
        return g > 95 and (g - max(r, b)) > 32
    else:
        if r > 95 and b > 95 and (min(r, b) - g) > 32:
            return True
        if extra_halo and r > 175 and b > 140 and (r - g) > 22 and (b - g) > 12:
            return True
        return False


def is_soft_chroma(r, g, b, mode, extra_halo=False):
    if mode == "green":
        return g > 70 and (g - max(r, b)) > 16
    else:
        if r > 70 and b > 70 and (min(r, b) - g) > 16:
            return True
        if extra_halo and r > 150 and b > 120 and (b - g) > 8 and (r - g) > 14:
            return True
        return False


def extract_quadrant_rgba(sheet_img, qx, qy, mode, extra_halo=False):
    """Extract clean cropped RGBA sprite from 1 quadrant of a 2x2 chroma-key sheet."""
    W, H = sheet_img.size
    qw, qh = W // 2, H // 2
    crop = sheet_img.crop((qx * qw, qy * qh, (qx + 1) * qw, (qy + 1) * qh)).convert("RGB")
    px = crop.load()

    bg = [[False] * qw for _ in range(qh)]
    q = deque()
    for x in range(qw):
        for y in (0, qh - 1):
            if is_chroma(*px[x, y], mode, extra_halo) and not bg[y][x]:
                bg[y][x] = True
                q.append((x, y))
    for y in range(qh):
        for x in (0, qw - 1):
            if is_chroma(*px[x, y], mode, extra_halo) and not bg[y][x]:
                bg[y][x] = True
                q.append((x, y))

    while q:
        x, y = q.popleft()
        for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
            if 0 <= nx < qw and 0 <= ny < qh and not bg[ny][nx]:
                if is_chroma(*px[nx, ny], mode, extra_halo):
                    bg[ny][nx] = True
                    q.append((nx, ny))

    # Clean enclosed pure chroma pockets (between legs, wings, antlers, etc.)
    for y in range(qh):
        for x in range(qw):
            if not bg[y][x]:
                r, g, b = px[x, y]
                if mode == "green" and g > 175 and r < 95 and b < 95:
                    bg[y][x] = True
                elif mode == "magenta" and r > 175 and b > 175 and g < 95:
                    bg[y][x] = True

    # Strip anti-aliased chroma fringe
    passes = 6 if extra_halo else 3
    for _ in range(passes):
        to_bg = []
        for y in range(1, qh - 1):
            for x in range(1, qw - 1):
                if not bg[y][x]:
                    if bg[y - 1][x] or bg[y + 1][x] or bg[y][x - 1] or bg[y][x + 1]:
                        if is_soft_chroma(*px[x, y], mode, extra_halo):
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
                    if r < 70 and b < 70:
                        r, g, b = 20, 22, 32
                elif mode == "magenta" and min(r, b) > g:
                    if g < 70:
                        r, g, b = 20, 22, 32
                    else:
                        r = min(r, g + 22)
                        b = min(b, g + 22)
            out[x, y] = (r, g, b, 255)
            if x < minx: minx = x
            if y < miny: miny = y
            if x > maxx: maxx = x
            if y > maxy: maxy = y

    if maxx < minx:
        raise ValueError(f"Empty quadrant ({qx},{qy})")
    return rgba.crop((max(0, minx - 1), max(0, miny - 1), min(qw, maxx + 2), min(qh, maxy + 2)))


def resize_sprite(cropped, max_w, max_h, mode):
    cw, ch = cropped.size
    scale = min(max_w / cw, max_h / ch)
    tw = max(8, int(round(cw * scale)))
    th = max(8, int(round(ch * scale)))
    small = cropped.resize((tw, th), Image.Resampling.LANCZOS)
    rgb_part = ImageEnhance.Contrast(small.convert("RGB")).enhance(1.08)
    rgb_part = ImageEnhance.Color(rgb_part).enhance(1.12)
    sp = rgb_part.load()
    ap = small.getchannel("A").load()
    final = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
    fp = final.load()
    for y in range(th):
        for x in range(tw):
            if ap[x, y] >= 122:
                r, g, b = sp[x, y]
                if mode == "green" and g > max(r, b) + 22:
                    g = max(r, b)
                elif mode == "magenta" and min(r, b) > g + 22:
                    r = min(r, g + 20)
                    b = min(b, g + 20)
                fp[x, y] = (r, g, b, 255)
    return final


def prepare_bg(path):
    img = Image.open(path).convert("RGB")
    small = img.resize((LW, LH), Image.Resampling.LANCZOS)
    small = ImageEnhance.Contrast(small).enhance(1.06)
    small = ImageEnhance.Color(small).enhance(1.10)
    return small


def build_palette(bgs, sprites):
    samples = []
    for _, img in bgs:
        px = img.load()
        for y in range(LH):
            for x in range(LW):
                dx, dy = x - LC, y - LC
                if dx * dx + dy * dy <= 76 * 76:
                    samples.append(px[x, y])
    for _, img in sprites:
        w, h = img.size
        px = img.load()
        for _ in range(3):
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


def build_elem_remaps(pal_rgb, lut):
    """Build 6 elemental HSV-preserving anime hue-remap tables [6][256].
    Preserves ink outlines, whites, creams, eye shine, and skin; shifts rich chromatic
    body hues cleanly into Fire, Water, Leaf, Bolt, Stone, or Shadow palettes."""
    # Target (hue_deg, sat_mult, val_mult) for EL_FIRE..EL_SHADOW
    TARGETS = [
        ( 16.0, 1.05, 1.02),  # 0 EL_FIRE   (crimson / fiery orange)
        (202.0, 1.05, 1.02),  # 1 EL_WATER  (sparkling aqua / azure)
        (118.0, 1.02, 1.00),  # 2 EL_LEAF   (vibrant emerald / lime)
        ( 49.0, 1.08, 1.06),  # 3 EL_BOLT   (electric golden yellow)
        ( 30.0, 0.58, 0.94),  # 4 EL_STONE  (warm sandstone / ochre)
        (274.0, 1.02, 0.96),  # 5 EL_SHADOW (mystical royal violet)
    ]
    remaps = []
    for target_h, smul, vmul in TARGETS:
        tbl = [0]
        for idx in range(1, 256):
            r, g, b = pal_rgb[idx]
            h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
            # Keep dark outlines, neutral greys, pure whites, warm creams, and light anime human skin untouched!
            h_deg = h * 360.0
            is_skin = (10.0 <= h_deg <= 38.0 and s <= 0.48 and v >= 0.68)
            if s < 0.24 or v < 0.22 or (v > 0.90 and s < 0.36) or is_skin:
                tbl.append(idx)
                continue
            # Preserve subtle tonal variation around target hue (brighter highlights skew slightly warmer/gold)
            nh = (target_h + (v - 0.55) * 18.0) % 360.0
            ns = max(0.18, min(1.0, s * smul))
            nv = max(0.18, min(1.0, v * vmul))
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
    print(f"Packing Monster Vale pixel-art anime assets from: {SRC_DIR}")

    bg_specs = [
        ("MV_BG_STARTER", "mv_bg_starter"),
        ("MV_BG_MEADOW",  "mv_bg_meadow"),
        ("MV_BG_EMBER",   "mv_bg_ember"),
        ("MV_BG_LAGOON",  "mv_bg_lagoon"),
        ("MV_BG_STAR",    "mv_bg_star"),
    ]
    bgs = []
    for cname, prefix in bg_specs:
        path = find_latest(prefix)
        print(f"  BG  {cname:16s} <- {os.path.basename(path)}")
        bgs.append((cname, prepare_bg(path)))

    sh_m1   = Image.open(find_latest("mv_mons_1"))
    sh_m2   = Image.open(find_latest("mv_mons_2"))
    sh_m3   = Image.open(find_latest("mv_mons_3"))
    sh_m4   = Image.open(find_latest("mv_mons_4"))
    sh_cast = Image.open(find_latest("mv_cast"))
    sh_prop = Image.open(find_latest("mv_world_props"))

    # 16 Monster Archetypes matching MON_ROM shape 0..15!
    mon_sources = [
        (sh_m1, 0, 0, "magenta"),  # 0  Fox (Pyrokit)
        (sh_m1, 1, 0, "magenta"),  # 1  Axolotl (Dewfin)
        (sh_m1, 0, 1, "magenta"),  # 2  Dino (Mosskin)
        (sh_m1, 1, 1, "magenta"),  # 3  Bird (Zapwing)
        (sh_m2, 0, 0, "green"),    # 4  Golem (Pebblek)
        (sh_m2, 1, 0, "green"),    # 5  Phantom (Gloomie)
        (sh_m2, 0, 1, "green"),    # 6  Drake (Cindrake / Pyrolord)
        (sh_m2, 1, 1, "green"),    # 7  Serpent (Coralis)
        (sh_m3, 0, 0, "magenta"),  # 8  Stag (Thornelk)
        (sh_m3, 1, 0, "magenta"),  # 9  Wolf (Voltfox)
        (sh_m3, 0, 1, "magenta"),  # 10 Rhino (Craghorn)
        (sh_m3, 1, 1, "magenta"),  # 11 Owl (Umbralyn)
        (sh_m4, 0, 0, "magenta"),  # 12 Slime (Dewblob)
        (sh_m4, 1, 0, "magenta"),  # 13 Crab (Pinchy)
        (sh_m4, 0, 1, "magenta"),  # 14 Moth (Sunmoth)
        (sh_m4, 1, 1, "magenta"),  # 15 Knight (Ironknt)
    ]

    sprites = []
    raw_mons = []
    for i, (sh, qx, qy, mode) in enumerate(mon_sources):
        crop = extract_quadrant_rgba(sh, qx, qy, mode)
        raw_mons.append((crop, mode))
        big = resize_sprite(crop, 40, 40, mode)
        sprites.append((f"MV_SPR_MON_{i}", big))

    for i, (crop, mode) in enumerate(raw_mons):
        mini = resize_sprite(crop, 18, 18, mode)
        sprites.append((f"MV_SPR_MINI_{i}", mini))

    # Cast & World Props
    extra_specs = [
        ("MV_SPR_HERO_BATTLE", sh_cast, 0, 0, "green",   38, 42, False),
        ("MV_SPR_HERO_FRONT",  sh_cast, 1, 0, "green",   20, 22, False),
        ("MV_SPR_HERO_SIDE",   sh_cast, 0, 1, "green",   20, 22, False),
        ("MV_SPR_NPC",         sh_cast, 1, 1, "green",   20, 22, False),
        ("MV_SPR_TREE",        sh_prop, 0, 0, "magenta", 22, 24, False),
        ("MV_SPR_FOUNTAIN",    sh_prop, 1, 0, "magenta", 22, 22, False),
        ("MV_SPR_LANTERN",     sh_prop, 0, 1, "magenta", 16, 22, True),
        ("MV_SPR_ROCK",        sh_prop, 1, 1, "magenta", 20, 19, False),
    ]
    for name, sh, qx, qy, mode, mw, mh, halo in extra_specs:
        crop = extract_quadrant_rgba(sh, qx, qy, mode, extra_halo=halo)
        sp = resize_sprite(crop, mw, mh, mode)
        sprites.append((name, sp))
        print(f"  SPR {name:20s} -> {sp.size[0]:2d}x{sp.size[1]:2d}")

    print("Building unified 256-color RGB565 anime palette & 6-element hue-remap LUTs...")
    pal_565, pal_rgb = build_palette(bgs, sprites)
    lut = build_nearest_lut(pal_rgb)
    elem_remaps = build_elem_remaps(pal_rgb, lut)

    encoded_bgs = []
    bg_total = 0
    for name, img in bgs:
        raw = map_bg_indices(img, lut)
        comp = lzss_compress(raw)
        bg_total += len(comp)
        encoded_bgs.append((name, raw, comp))
        print(f"  LZSS {name:16s}: {len(comp):6d} B ({len(comp)*100.0/len(raw):.1f}%)")

    encoded_sprs = []
    spr_total = 0
    for name, img in sprites:
        w, h, rows = map_sprite_indices(img, lut)
        offs, blob = encode_sprite_rle(w, h, rows)
        spr_total += len(blob) + h * 2
        encoded_sprs.append((name, w, h, rows, offs, blob))

    print(f"TOTAL MONVALE ROM ART: BGs={bg_total/1024:.1f} KB, Sprites={spr_total/1024:.1f} KB, "
          f"Remap=1.5 KB, Grand={(bg_total+spr_total+1536)/1024:.1f} KB")

    # Render verification preview sheets!
    out_dir = os.path.join(GAME_DIR, "host", "out")
    os.makedirs(out_dir, exist_ok=True)

    # 1. All 5 BGs preview
    bg_sheet = Image.new("RGB", (5 * 316, 316), (22, 24, 32))
    for i, (_, raw, _) in enumerate(encoded_bgs):
        tile = Image.new("RGB", (LW, LH))
        tp = tile.load()
        for y in range(LH):
            for x in range(LW):
                dx, dy = x - LC, y - LC
                tp[x, y] = (28, 30, 38) if dx * dx + dy * dy > 76 * 76 else pal_rgb[raw[y * LW + x]]
        bg_sheet.paste(tile.resize((LW * 2, LH * 2), Image.Resampling.NEAREST), (i * 316 + 3, 3))
    bg_sheet.save(os.path.join(out_dir, "mv_art_bgs_preview.png"))

    # 2. All 16 Monsters + Cast + Props preview (6 cols x 4 rows)
    show_list = encoded_sprs[:16] + encoded_sprs[32:]
    scols, srows = 6, 4
    scw, sch = 104, 104
    sp_sheet = Image.new("RGB", (scols * scw, srows * sch), (54, 70, 96))
    for i, (_, w, h, rows, _, _) in enumerate(show_list):
        tile = Image.new("RGB", (w, h), (54, 70, 96))
        tp = tile.load()
        for y in range(h):
            for x in range(w):
                idx = rows[y][x]
                if idx != 0:
                    tp[x, y] = pal_rgb[idx]
                elif ((x >> 2) ^ (y >> 2)) & 1:
                    tp[x, y] = (66, 84, 114)
        t2 = tile.resize((w * 2, h * 2), Image.Resampling.NEAREST)
        sp_sheet.paste(t2, ((i % scols) * scw + (scw - w * 2) // 2, (i // scols) * sch + (sch - h * 2) // 2))
    sp_sheet.save(os.path.join(out_dir, "mv_art_sprites_preview.png"))

    # 3. Elemental variant showcase (Drake 6 elements + Fox 6 elements!)
    var_sheet = Image.new("RGB", (6 * 96, 2 * 96), (48, 60, 84))
    for row_i, mon_i in enumerate((0, 6)):
        _, w, h, rows, _, _ = encoded_sprs[mon_i]
        for el in range(6):
            tile = Image.new("RGB", (w, h), (48, 60, 84))
            tp = tile.load()
            rm = elem_remaps[el]
            for y in range(h):
                for x in range(w):
                    idx = rows[y][x]
                    if idx != 0:
                        tp[x, y] = pal_rgb[rm[idx]]
            t2 = tile.resize((w * 2, h * 2), Image.Resampling.NEAREST)
            var_sheet.paste(t2, (el * 96 + (96 - w * 2) // 2, row_i * 96 + (96 - h * 2) // 2))
    var_sheet.save(os.path.join(out_dir, "mv_art_variants_preview.png"))

    # Emit main/mv_art_data.h
    h_path = os.path.join(MAIN_DIR, "mv_art_data.h")
    with open(h_path, "w") as f:
        f.write("// AUTO-GENERATED by tools/pack_mv_art.py — Monster Vale 256-color pixel-art anime assets.\n")
        f.write("#pragma once\n\n#include <stdbool.h>\n#include <stdint.h>\n#include \"gfx.h\"\n\n")
        f.write("typedef enum {\n")
        for i, (name, _, _) in enumerate(encoded_bgs):
            f.write(f"    {name} = {i},\n")
        f.write(f"    MV_BG_COUNT = {len(encoded_bgs)}\n}} mv_bg_id_t;\n\n")
        f.write("typedef enum {\n")
        for i, (name, _, _, _, _, _) in enumerate(encoded_sprs):
            f.write(f"    {name} = {i},\n")
        f.write(f"    MV_SPR_COUNT = {len(encoded_sprs)}\n}} mv_spr_id_t;\n\n")
        f.write("extern const uint16_t mv_art_palette[256];\n")
        f.write("extern const uint8_t  mv_elem_remap[6][256];\n")
        f.write("extern const uint8_t  mv_shape_native_elem[16];\n\n")
        f.write("void mv_decode_bg(mv_bg_id_t id, uint8_t out[LH][LW]);\n")
        f.write("void mv_draw_sprite(const band_t *B, mv_spr_id_t id, int cx, int bottom_y,\n"
                "                    bool flip_x, const uint8_t *remap, uint8_t solid_tint);\n")
        f.write("void mv_draw_sprite_center(const band_t *B, mv_spr_id_t id, int cx, int cy,\n"
                "                           bool flip_x, const uint8_t *remap, uint8_t solid_tint);\n")
        f.write("void mv_draw_mon(const band_t *B, uint8_t sp, int cx, int bottom_y,\n"
                "                 bool flip_x, uint8_t solid_tint);\n")
        f.write("void mv_draw_mon_center(const band_t *B, uint8_t sp, int cx, int cy,\n"
                "                        bool flip_x, uint8_t solid_tint);\n")
        f.write("void mv_draw_mon_mini(const band_t *B, uint8_t sp, int cx, int bottom_y, bool flip_x);\n")

    # Emit main/mv_art_data.c
    c_path = os.path.join(MAIN_DIR, "mv_art_data.c")
    with open(c_path, "w") as f:
        f.write("// AUTO-GENERATED by tools/pack_mv_art.py — Monster Vale 256-color pixel-art anime assets.\n")
        f.write("#include \"mv_art_data.h\"\n#include \"mons.h\"\n#include <stddef.h>\n#include <string.h>\n\n")
        f.write("const uint8_t mv_shape_native_elem[16] = {\n"
                "    EL_FIRE, EL_WATER, EL_LEAF, EL_BOLT,\n"
                "    EL_STONE, EL_SHADOW, EL_FIRE, EL_WATER,\n"
                "    EL_LEAF, EL_BOLT, EL_STONE, EL_SHADOW,\n"
                "    EL_LEAF, EL_WATER, EL_LEAF, EL_STONE\n};\n\n")

        f.write("const uint16_t mv_art_palette[256] = {\n")
        for i in range(0, 256, 8):
            f.write("    " + ", ".join(f"0x{pal_565[j]:04X}u" for j in range(i, i + 8)) + ",\n")
        f.write("};\n\n")

        f.write("const uint8_t mv_elem_remap[6][256] = {\n")
        for el in range(6):
            f.write("    {\n")
            for i in range(0, 256, 16):
                f.write("        " + ",".join(str(elem_remaps[el][j]) for j in range(i, i + 16)) + ",\n")
            f.write("    },\n")
        f.write("};\n\n")

        for i, (_, _, comp) in enumerate(encoded_bgs):
            f.write(f"static const uint8_t s_bg_{i}[{len(comp)}] = {{\n")
            for k in range(0, len(comp), 16):
                f.write("    " + ",".join(str(b) for b in comp[k : k + 16]) + ",\n")
            f.write("};\n")
        f.write("\nstatic const struct { const uint8_t *data; uint32_t len; } s_bgs[MV_BG_COUNT] = {\n")
        for i, (_, _, comp) in enumerate(encoded_bgs):
            f.write(f"    {{ s_bg_{i}, {len(comp)}u }},\n")
        f.write("};\n\n")

        for i, (_, w, h, _, offs, blob) in enumerate(encoded_sprs):
            f.write(f"static const uint16_t s_off_{i}[{h}] = {{{','.join(str(o) for o in offs)}}};\n")
            f.write(f"static const uint8_t s_dat_{i}[{len(blob)}] = {{\n")
            for k in range(0, len(blob), 16):
                f.write("    " + ",".join(str(b) for b in blob[k : k + 16]) + ",\n")
            f.write("};\n")

        f.write("\ntypedef struct { uint8_t w, h; const uint16_t *offs; const uint8_t *data; } mv_spr_t;\n")
        f.write("static const mv_spr_t s_sprs[MV_SPR_COUNT] = {\n")
        for i, (_, w, h, _, _, _) in enumerate(encoded_sprs):
            f.write(f"    {{ {w}u, {h}u, s_off_{i}, s_dat_{i} }},\n")
        f.write("};\n\n")

        f.write(
            """void mv_decode_bg(mv_bg_id_t id, uint8_t out[LH][LW])
{
    if ((unsigned)id >= MV_BG_COUNT) { memset(out, 0, LW * LH); return; }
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

static void blit_mv_xy(const band_t *B, mv_spr_id_t id, int x0, int y0,
                       bool flip_x, const uint8_t *remap, uint8_t solid_tint)
{
    if ((unsigned)id >= MV_SPR_COUNT) return;
    const mv_spr_t *s = &s_sprs[id];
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
                    if (solid_tint) {
                        memset(dst + dx + c0, solid_tint, (size_t)(c1 - c0));
                    } else if (remap) {
                        for (int k = c0; k < c1; k++) dst[dx + k] = remap[p[k]];
                    } else {
                        memcpy(dst + dx + c0, p + c0, (size_t)(c1 - c0));
                    }
                }
            } else {
                for (int k = 0; k < rlen; k++) {
                    int dx = x0 + (w - 1 - (sx + k));
                    if (dx >= xa && dx < xb) {
                        dst[dx] = solid_tint ? solid_tint : (remap ? remap[p[k]] : p[k]);
                    }
                }
            }
            p += rlen;
            sx += rlen;
        }
    }
}

void mv_draw_sprite(const band_t *B, mv_spr_id_t id, int cx, int bottom_y,
                    bool flip_x, const uint8_t *remap, uint8_t solid_tint)
{
    if ((unsigned)id >= MV_SPR_COUNT) return;
    blit_mv_xy(B, id, cx - s_sprs[id].w / 2, bottom_y - s_sprs[id].h, flip_x, remap, solid_tint);
}

void mv_draw_sprite_center(const band_t *B, mv_spr_id_t id, int cx, int cy,
                           bool flip_x, const uint8_t *remap, uint8_t solid_tint)
{
    if ((unsigned)id >= MV_SPR_COUNT) return;
    blit_mv_xy(B, id, cx - s_sprs[id].w / 2, cy - s_sprs[id].h / 2, flip_x, remap, solid_tint);
}

static const uint8_t *mon_remap_for(uint8_t sp)
{
    uint8_t shp = mon_sp_shape(sp) & 15u;
    uint8_t el  = mon_sp_elem(sp);
    if (el >= EL_COUNT || el == mv_shape_native_elem[shp]) return NULL;
    return mv_elem_remap[el];
}

void mv_draw_mon(const band_t *B, uint8_t sp, int cx, int bottom_y,
                 bool flip_x, uint8_t solid_tint)
{
    uint8_t shp = mon_sp_shape(sp) & 15u;
    mv_draw_sprite(B, (mv_spr_id_t)(MV_SPR_MON_0 + shp), cx, bottom_y,
                   flip_x, solid_tint ? NULL : mon_remap_for(sp), solid_tint);
}

void mv_draw_mon_center(const band_t *B, uint8_t sp, int cx, int cy,
                        bool flip_x, uint8_t solid_tint)
{
    uint8_t shp = mon_sp_shape(sp) & 15u;
    mv_draw_sprite_center(B, (mv_spr_id_t)(MV_SPR_MON_0 + shp), cx, cy,
                          flip_x, solid_tint ? NULL : mon_remap_for(sp), solid_tint);
}

void mv_draw_mon_mini(const band_t *B, uint8_t sp, int cx, int bottom_y, bool flip_x)
{
    uint8_t shp = mon_sp_shape(sp) & 15u;
    mv_draw_sprite(B, (mv_spr_id_t)(MV_SPR_MINI_0 + shp), cx, bottom_y,
                   flip_x, mon_remap_for(sp), 0);
}
"""
        )

    print(f"Wrote {h_path} and {c_path}")


if __name__ == "__main__":
    main()
