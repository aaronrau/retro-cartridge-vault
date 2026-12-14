#!/usr/bin/env python3
"""
Pack Hero Story (games/story/isekai) 16-bit Japanese pixel-art anime backgrounds
and chroma-keyed character/villain sprites into a 256-color RGB565 C ROM table
(main/art_data.h + main/art_data.c) with LZSS backgrounds and row-RLE sprites.
"""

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
CORE_PAL_COUNT = 64  # indices 0..63 reserved for UI / FX / text (index 0 = transparent for sprites)

# Exact 64 core UI/FX colors matching gfx.h enum P_BLACK..P_BROWN_DK (padded to 64)
CORE_COLORS = [
    (  0,   0,   0),  # 0  P_BLACK (also sprite transparent key)
    ( 16,  14,  28),  # 1  P_INK
    (255, 255, 255),  # 2  P_WHITE
    (255, 246, 224),  # 3  P_CREAM
    (204, 214, 232),  # 4  P_SILVER
    (132, 144, 166),  # 5  P_GREY
    ( 56,  62,  82),  # 6  P_DGREY
    ( 48, 138, 248),  # 7  P_SKY_TOP
    ( 96, 186, 255),  # 8  P_SKY_MID
    (174, 232, 255),  # 9  P_SKY_LO
    (255, 136,  74),  # 10 P_SUNSET_HI
    (255, 210, 108),  # 11 P_SUNSET_LO
    ( 24,  28,  68),  # 12 P_NIGHT_HI
    ( 52,  48, 108),  # 13 P_NIGHT_LO
    (104, 232,  96),  # 14 P_GRASS_HI
    ( 56, 188,  72),  # 15 P_GRASS
    ( 28, 124,  48),  # 16 P_GRASS_DK
    (204, 146,  86),  # 17 P_WOOD_LT
    (152,  96,  48),  # 18 P_WOOD
    ( 92,  54,  24),  # 19 P_WOOD_DK
    (166, 174, 192),  # 20 P_STONE_LT
    (108, 118, 138),  # 21 P_STONE
    ( 64,  70,  88),  # 22 P_STONE_DK
    (116,  72, 162),  # 23 P_CASTLE_HI
    ( 68,  38, 108),  # 24 P_CASTLE
    ( 34,  18,  62),  # 25 P_CASTLE_DK
    (255, 224, 192),  # 26 P_SKIN_HI
    (250, 198, 158),  # 27 P_SKIN
    (208, 144, 104),  # 28 P_SKIN_DK
    ( 68,  82, 138),  # 29 P_HAIR_HI
    ( 28,  34,  66),  # 30 P_HAIR
    (156, 248, 255),  # 31 P_LUMI_HI
    ( 68, 214, 250),  # 32 P_LUMI
    ( 26, 142, 198),  # 33 P_LUMI_DK
    (255, 138, 176),  # 34 P_BLUSH
    (250,  86, 164),  # 35 P_PINK
    (176,  38, 108),  # 36 P_PINK_DK
    (255, 104, 108),  # 37 P_RED_HI
    (238,  44,  58),  # 38 P_RED
    (146,  18,  32),  # 39 P_RED_DK
    (255, 184,  68),  # 40 P_ORANGE_HI
    (248, 122,  26),  # 41 P_ORANGE
    (255, 252, 190),  # 42 P_GOLD_HI
    (255, 212,  42),  # 43 P_GOLD
    (184, 122,  16),  # 44 P_GOLD_DK
    (132, 248, 108),  # 45 P_GREEN_HI
    ( 48, 206,  82),  # 46 P_GREEN
    ( 20, 118,  46),  # 47 P_GREEN_DK
    (172, 252, 255),  # 48 P_CYAN_HI
    ( 46, 224, 248),  # 49 P_CYAN
    ( 16, 122, 156),  # 50 P_CYAN_DK
    ( 96, 168, 255),  # 51 P_BLUE_HI
    ( 42, 108, 236),  # 52 P_BLUE
    ( 22,  52, 134),  # 53 P_BLUE_DK
    (204, 122, 255),  # 54 P_PURPLE_HI
    (146,  62, 232),  # 55 P_PURPLE
    ( 78,  26, 134),  # 56 P_PURPLE_DK
    (186, 122,  64),  # 57 P_BROWN_HI
    (132,  76,  34),  # 58 P_BROWN
    ( 74,  40,  16),  # 59 P_BROWN_DK
    # 60..63 extra comic highlights
    (255, 224, 236),  # 60 sakura petal light
    (255, 168, 196),  # 61 sakura petal pink
    ( 38,  26,  52),  # 62 warm anime shadow
    (255, 240, 128),  # 63 bright anime flash yellow
]
assert len(CORE_COLORS) == CORE_PAL_COUNT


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
    r = ((c >> 11) & 0x1F) * 255 // 31
    g = ((c >> 5) & 0x3F) * 255 // 63
    b = (c & 0x1F) * 255 // 31
    return (r, g, b)


def is_chroma(r, g, b, mode):
    if mode == "green":
        # Pure chroma-key green (#00FF00) and JPEG fringe around it
        return g > 95 and (g - max(r, b)) > 32
    else:
        # Pure chroma-key magenta (#FF00FF) and JPEG fringe around it
        return r > 95 and b > 95 and (min(r, b) - g) > 32


def is_soft_chroma(r, g, b, mode):
    if mode == "green":
        return g > 70 and (g - max(r, b)) > 16
    else:
        return r > 70 and b > 70 and (min(r, b) - g) > 16


def extract_quadrant_sprite(sheet_img, qx, qy, mode, target_w=None, target_h=None):
    """Extract 1 quadrant (0..1, 0..1) from a 2x2 chroma-key sprite sheet,
    flood-fill background cleanly from borders, strip halos, crop tight,
    and crisp-pixel-downsample to target dimensions."""
    W, H = sheet_img.size
    qw, qh = W // 2, H // 2
    crop = sheet_img.crop((qx * qw, qy * qh, (qx + 1) * qw, (qy + 1) * qh)).convert("RGB")
    px = crop.load()

    # 1. Flood-fill exterior chroma background from all 4 quadrant edges
    bg = [[False] * qw for _ in range(qh)]
    q = deque()
    for x in range(qw):
        for y in (0, qh - 1):
            r, g, b = px[x, y]
            if is_chroma(r, g, b, mode) and not bg[y][x]:
                bg[y][x] = True
                q.append((x, y))
    for y in range(qh):
        for x in (0, qw - 1):
            r, g, b = px[x, y]
            if is_chroma(r, g, b, mode) and not bg[y][x]:
                bg[y][x] = True
                q.append((x, y))

    while q:
        x, y = q.popleft()
        for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
            if 0 <= nx < qw and 0 <= ny < qh and not bg[ny][nx]:
                r, g, b = px[nx, ny]
                if is_chroma(r, g, b, mode):
                    bg[ny][nx] = True
                    q.append((nx, ny))

    # 2. Also clean enclosed chroma holes (e.g. between legs / arms / halo!)
    # Only punch out strong pure chroma regions inside the character
    for y in range(qh):
        for x in range(qw):
            if not bg[y][x]:
                r, g, b = px[x, y]
                if mode == "green" and g > 175 and r < 95 and b < 95:
                    bg[y][x] = True
                elif mode == "magenta" and r > 175 and b > 175 and g < 95:
                    bg[y][x] = True

    # 3. Expand bg by 2 px into soft chroma anti-aliased fringe
    for _ in range(3):
        to_bg = []
        for y in range(1, qh - 1):
            for x in range(1, qw - 1):
                if not bg[y][x]:
                    if bg[y - 1][x] or bg[y + 1][x] or bg[y][x - 1] or bg[y][x + 1]:
                        r, g, b = px[x, y]
                        if is_soft_chroma(r, g, b, mode):
                            to_bg.append((x, y))
        for x, y in to_bg:
            bg[y][x] = True

    # 4. Build RGBA image + despill any remaining chroma tint on boundary pixels
    rgba = Image.new("RGBA", (qw, qh), (0, 0, 0, 0))
    out = rgba.load()
    minx, miny, maxx, maxy = qw, qh, -1, -1
    for y in range(qh):
        for x in range(qw):
            if bg[y][x]:
                continue
            r, g, b = px[x, y]
            # Despill boundary pixels
            near_bg = (
                x == 0 or y == 0 or x == qw - 1 or y == qh - 1
                or bg[y - 1][x] or bg[y + 1][x] or bg[y][x - 1] or bg[y][x + 1]
            )
            if near_bg:
                if mode == "green" and g > max(r, b):
                    g = max(r, b)
                    if r < 70 and b < 70:
                        r, g, b = 18, 16, 30  # snap dark fringe to crisp anime ink!
                elif mode == "magenta" and min(r, b) > g:
                    m = g
                    if g < 70:
                        r, g, b = 18, 16, 30
                    else:
                        r = min(r, g + 25)
                        b = min(b, g + 25)
            out[x, y] = (r, g, b, 255)
            if x < minx: minx = x
            if y < miny: miny = y
            if x > maxx: maxx = x
            if y > maxy: maxy = y

    if maxx < minx:
        raise ValueError(f"Empty sprite quadrant ({qx},{qy})")

    # Crop tight with 1px padding
    cropped = rgba.crop((max(0, minx - 1), max(0, miny - 1), min(qw, maxx + 2), min(qh, maxy + 2)))
    cw, ch = cropped.size

    # Compute pixel-art target size preserving aspect ratio
    if target_h is not None and target_w is None:
        th = target_h
        tw = max(8, int(round(cw * (th / ch))))
    elif target_w is not None and target_h is None:
        tw = target_w
        th = max(8, int(round(ch * (tw / cw))))
    else:
        scale = min(target_w / cw, target_h / ch)
        tw = max(8, int(round(cw * scale)))
        th = max(8, int(round(ch * scale)))

    # Premultiplied-alpha BOX/LANCZOS downsample (keeps crisp cel tones, zero bg bleeding!)
    # Pillow's resize on RGBA already uses premultiplied alpha internally!
    small = cropped.resize((tw, th), Image.Resampling.LANCZOS)

    # Boost crisp anime saturation & contrast slightly for small AMOLED readability
    rgb_part = ImageEnhance.Contrast(small.convert("RGB")).enhance(1.08)
    rgb_part = ImageEnhance.Color(rgb_part).enhance(1.12)
    sp = rgb_part.load()
    ap = small.getchannel("A").load()

    # Hard crisp pixel-art alpha threshold (zero fuzzy haloes!) + despill residual fringe
    final = Image.new("RGBA", (tw, th), (0, 0, 0, 0))
    fp = final.load()
    for y in range(th):
        for x in range(tw):
            if ap[x, y] >= 128:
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
    """Build 256-color RGB565 palette: 0..63 fixed core + 64..255 median-cut from all art."""
    # Pack samples from all BGs and sprites (weighted 3x for sprites so hero/villains stay vivid!)
    samples = []
    for name, img in bgs:
        px = img.load()
        for y in range(LH):
            for x in range(LW):
                dx, dy = x - LC, y - LC
                if dx * dx + dy * dy <= 78 * 78:
                    samples.append(px[x, y])
    for name, img in sprites:
        w, h = img.size
        px = img.load()
        for _ in range(3):
            for y in range(h):
                for x in range(w):
                    r, g, b, a = px[x, y]
                    if a >= 128:
                        samples.append((r, g, b))

    # Build a collage image to feed Pillow's C fast Median-Cut quantizer
    n = len(samples)
    side = int(math.ceil(math.sqrt(n)))
    collage = Image.new("RGB", (side, side), (0, 0, 0))
    collage.putdata(samples)
    q = collage.quantize(colors=256 - CORE_PAL_COUNT, method=Image.Quantize.MEDIANCUT)
    raw_pal = q.getpalette()[: (256 - CORE_PAL_COUNT) * 3]

    pal_rgb565 = []
    pal_rgb = []
    for r, g, b in CORE_COLORS:
        c565 = rgb_to_565(r, g, b)
        pal_rgb565.append(c565)
        pal_rgb.append(rgb565_to_rgb(c565))

    for i in range(256 - CORE_PAL_COUNT):
        r, g, b = raw_pal[i * 3], raw_pal[i * 3 + 1], raw_pal[i * 3 + 2]
        c565 = rgb_to_565(r, g, b)
        pal_rgb565.append(c565)
        pal_rgb.append(rgb565_to_rgb(c565))

    assert len(pal_rgb565) == 256
    return pal_rgb565, pal_rgb


# Precomputed nearest-color lookup in 5-6-5 RGB space (super fast & exact!)
def build_nearest_lut(pal_rgb, skip_zero=True):
    """Map quantized (r5,g6,b5) or (r5,g5,b5) to nearest palette index using Redmean perceptual distance."""
    start = 1 if skip_zero else 0
    # 32 x 32 x 32 LUT = 32,768 entries — builds in ~0.4s in pure Python or faster with numpy
    try:
        import numpy as np
        pal = np.array(pal_rgb[start:], dtype=np.int32)  # (N, 3)
        r = (np.arange(32) * 255 // 31).astype(np.int32)
        g = (np.arange(32) * 255 // 31).astype(np.int32)
        b = (np.arange(32) * 255 // 31).astype(np.int32)
        rr, gg, bb = np.meshgrid(r, g, b, indexing="ij")
        grid = np.stack([rr.ravel(), gg.ravel(), bb.ravel()], axis=1)  # (32768, 3)
        # Process in chunks to keep RAM tiny
        out = np.empty(32768, dtype=np.uint8)
        pr, pg, pb = pal[:, 0], pal[:, 1], pal[:, 2]
        for i in range(0, 32768, 1024):
            chunk = grid[i : i + 1024]
            cr = chunk[:, 0:1]
            cg = chunk[:, 1:2]
            cb = chunk[:, 2:3]
            rmean = (cr + pr) >> 1
            dr = cr - pr
            dg = cg - pg
            db = cb - pb
            dist = (((512 + rmean) * dr * dr) >> 8) + 4 * dg * dg + (((767 - rmean) * db * db) >> 8)
            out[i : i + 1024] = np.argmin(dist, axis=1).astype(np.uint8) + start
        return out.reshape(32, 32, 32)
    except ImportError:
        lut = [[[0] * 32 for _ in range(32)] for _ in range(32)]
        for ri in range(32):
            r = ri * 255 // 31
            for gi in range(32):
                g = gi * 255 // 31
                for bi in range(32):
                    b = bi * 255 // 31
                    best_i = start
                    best_d = 1 << 30
                    for idx in range(start, len(pal_rgb)):
                        pr, pg, pb = pal_rgb[idx]
                        rm = (r + pr) >> 1
                        dr, dg, db = r - pr, g - pg, b - pb
                        d = (((512 + rm) * dr * dr) >> 8) + 4 * dg * dg + (((767 - rm) * db * db) >> 8)
                        if d < best_d:
                            best_d = d
                            best_i = idx
                    lut[ri][gi][bi] = best_i
        return lut


BAYER2 = ((0, 2), (3, 1))


def map_bg_indices(img, lut):
    """Quantize 155x155 BG inside circular AMOLED mask (r<=78) with subtle 2x2 Bayer pixel-art dithering."""
    px = img.load()
    buf = bytearray(LW * LH)
    for y in range(LH):
        row_off = y * LW
        for x in range(LW):
            dx, dy = x - LC, y - LC
            if dx * dx + dy * dy > 78 * 78:
                buf[row_off + x] = 0  # black outside round bezel -> compresses to almost 0 bytes!
                continue
            r, g, b = px[x, y]
            d = (BAYER2[y & 1][x & 1] - 1.5) * 4.0  # very gentle 16-bit pixel-art Bayer dither
            r = max(0, min(255, int(r + d)))
            g = max(0, min(255, int(g + d)))
            b = max(0, min(255, int(b + d)))
            buf[row_off + x] = int(lut[r >> 3][g >> 3][b >> 3])
    return bytes(buf)


def map_sprite_indices(img, lut):
    """Quantize RGBA sprite cleanly (NO dither -> crisp anime cel tones + clean dark outlines)."""
    w, h = img.size
    px = img.load()
    rows = []
    for y in range(h):
        row = bytearray(w)
        for x in range(w):
            r, g, b, a = px[x, y]
            if a < 128:
                row[x] = 0
            else:
                row[x] = int(lut[r >> 3][g >> 3][b >> 3])
        rows.append(bytes(row))
    return w, h, rows


def lzss_compress(data):
    """Simple fast LZSS (flag byte: 0=literal, 1=(dist 1..4096, len 3..18)) -> tiny C decoder!"""
    n = len(data)
    out = bytearray()
    pos = 0
    # Hash 3-byte prefixes -> recent positions for fast compression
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
                key = data[pos : pos + 3]
                cand = buckets.get(key)
                if cand:
                    max_l = min(18, n - pos)
                    for prev in reversed(cand):
                        dist = pos - prev
                        if dist > 4096:
                            break
                        # Compute match length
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
                        k2 = data[p2 : p2 + 3]
                        lst = buckets.setdefault(k2, [])
                        lst.append(p2)
                        if len(lst) > 32:
                            del lst[:-32]
                pos += best_len
            else:
                out.append(data[pos])
                if pos + 3 <= n:
                    k2 = data[pos : pos + 3]
                    lst = buckets.setdefault(k2, [])
                    lst.append(pos)
                    if len(lst) > 32:
                        del lst[:-32]
                pos += 1
        out[flag_pos] = flags
    return bytes(out)


def lzss_verify(comp, orig):
    out = bytearray()
    i = 0
    n = len(comp)
    while i < n and len(out) < len(orig):
        flags = comp[i]
        i += 1
        for bit in range(8):
            if len(out) >= len(orig) or i >= n:
                break
            if flags & (1 << bit):
                code = comp[i] | (comp[i + 1] << 8)
                i += 2
                dist = (code >> 4) + 1
                length = (code & 0x0F) + 3
                start = len(out) - dist
                for k in range(length):
                    out.append(out[start + k])
            else:
                out.append(comp[i])
                i += 1
    assert bytes(out) == orig, "LZSS round-trip mismatch!"


def encode_sprite_rle(w, h, rows):
    """Row-indexed span RLE: per row, pairs of (skip, len, pixels...) terminated by (0, 0).
    Returns (row_offs[h], blob_bytes)."""
    blob = bytearray()
    offs = []
    for y in range(h):
        offs.append(len(blob))
        row = rows[y]
        x = 0
        while x < w:
            # Skip transparent pixels
            skip = 0
            while x < w and row[x] == 0 and skip < 254:
                x += 1
                skip += 1
            if x >= w:
                break
            # Count opaque pixels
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
    print(f"Loading art sources from: {SRC_DIR}")

    bg_specs = [
        ("ART_BG_TOKYO",   "bg_tokyo_v2"),
        ("ART_BG_CLOUDS",  "bg_clouds"),
        ("ART_BG_SKY",     "bg_sky"),
        ("ART_BG_GUILD",   "bg_guild"),
        ("ART_BG_MEADOW",  "bg_meadow"),
        ("ART_BG_LAVA",    "bg_lava"),
        ("ART_BG_CASTLE",  "bg_castle"),
        ("ART_BG_THRONE",  "bg_throne"),
        ("ART_BG_SUNSET",  "bg_sunset"),
        ("ART_BG_TITLE",   "title_hero_story"),
        ("ART_BG_ENDING",  "ending_art_v2"),
    ]

    bgs = []
    for cname, prefix in bg_specs:
        path = find_latest(prefix)
        print(f"  BG  {cname:16s} <- {os.path.basename(path)}")
        bgs.append((cname, prepare_bg(path)))

    # Load sprite sheets
    sh_kenji_main = Image.open(find_latest("sheet_kenji_main"))
    sh_kenji_gags = Image.open(find_latest("sheet_kenji_gags"))
    sh_lumi_gags  = Image.open(find_latest("sheet_lumi_and_gags_clean"))
    sh_villains1  = Image.open(find_latest("sheet_villains_1"))
    sh_villains2  = Image.open(find_latest("sheet_villains_2"))
    sh_props      = Image.open(find_latest("sheet_props_magenta"))
    sh_extra      = Image.open(find_latest("sheet_extra_gags"))

    sprite_specs = [
        # (enum_name, sheet_img, qx, qy, chroma_mode, target_w, target_h)
        ("SPR_KENJI_HERO",    sh_kenji_main, 0, 0, "green",   None, 56),
        ("SPR_KENJI_PANIC",   sh_kenji_main, 1, 0, "green",   None, 56),
        ("SPR_KENJI_SMUG",    sh_kenji_main, 0, 1, "green",   None, 56),
        ("SPR_KENJI_LEAP",    sh_kenji_main, 1, 1, "green",   None, 56),
        ("SPR_KENJI_DUCK",    sh_kenji_gags, 0, 0, "green",   None, 48),
        ("SPR_KENJI_DIZZY",   sh_kenji_gags, 1, 0, "green",   None, 54),
        ("SPR_KENJI_CHARRED", sh_kenji_gags, 0, 1, "green",   None, 56),
        ("SPR_KENJI_AFRO",    sh_kenji_gags, 1, 1, "green",   None, 60),
        ("SPR_LUMI_SMUG",     sh_lumi_gags,  0, 0, "green",   None, 58),
        ("SPR_LUMI_PANIC",    sh_lumi_gags,  1, 0, "green",   None, 58),
        ("SPR_KENJI_APRON",   sh_lumi_gags,  0, 1, "green",   None, 58),
        ("SPR_KENJI_HOTTUB",  sh_lumi_gags,  1, 1, "green",   64,   None),
        ("SPR_KENJI_CONE",    sh_extra,      0, 0, "magenta", None, 60),
        ("SPR_KENJI_BOXERS",  sh_extra,      1, 0, "magenta", None, 56),
        ("SPR_KENJI_SLEEP",   sh_extra,      0, 1, "magenta", None, 56),
        ("SPR_KENJI_CHUTE",   sh_extra,      1, 1, "magenta", None, 72),
        ("SPR_TRUCK",         sh_villains1,  0, 0, "green",   74,   None),
        ("SPR_SKYCOW",        sh_villains1,  1, 0, "green",   60,   None),
        ("SPR_BARBARIAN",     sh_villains1,  0, 1, "green",   None, 66),
        ("SPR_SLIME_KING",    sh_villains1,  1, 1, "green",   62,   None),
        ("SPR_MAID",          sh_villains2,  0, 0, "green",   None, 62),
        ("SPR_EDGELORD",      sh_villains2,  1, 0, "green",   None, 68),
        ("SPR_MECHADRAGON",   sh_villains2,  0, 1, "green",   78,   None),
        ("SPR_CHIBI_DRAGON",  sh_villains2,  1, 1, "green",   None, 50),
        ("SPR_CABBAGE",       sh_props,      0, 0, "magenta", None, 28),
        ("SPR_BOULDER",       sh_props,      1, 0, "magenta", 54,   None),
        ("SPR_SKILLET",       sh_props,      0, 1, "magenta", None, 34),
        ("SPR_HAYSTACK",      sh_props,      1, 1, "magenta", 48,   None),
    ]

    sprites = []
    for name, sh, qx, qy, mode, tw, th in sprite_specs:
        sp = extract_quadrant_sprite(sh, qx, qy, mode, tw, th)
        print(f"  SPR {name:18s} -> {sp.size[0]:2d}x{sp.size[1]:2d}")
        sprites.append((name, sp))

    print("Building unified 256-color RGB565 anime palette...")
    pal_565, pal_rgb = build_palette(bgs, sprites)
    lut = build_nearest_lut(pal_rgb, skip_zero=True)

    # Encode all BGs
    encoded_bgs = []
    bg_total = 0
    for name, img in bgs:
        raw = map_bg_indices(img, lut)
        comp = lzss_compress(raw)
        lzss_verify(comp, raw)
        bg_total += len(comp)
        encoded_bgs.append((name, raw, comp))
        print(f"  LZSS {name:16s}: {len(comp):6d} B ({len(comp)*100.0/len(raw):.1f}%)")

    # Encode all Sprites
    encoded_sprs = []
    spr_total = 0
    for name, img in sprites:
        w, h, rows = map_sprite_indices(img, lut)
        offs, blob = encode_sprite_rle(w, h, rows)
        spr_total += len(blob) + h * 2
        encoded_sprs.append((name, w, h, rows, offs, blob))
        print(f"  RLE  {name:18s}: {w:2d}x{h:2d} -> {len(blob):5d} B")

    print(f"TOTAL ROM ART: BGs={bg_total/1024:.1f} KB, Sprites={spr_total/1024:.1f} KB, Grand={(bg_total+spr_total)/1024:.1f} KB")

    # Write verification contact sheets (showing EXACT 256-color RGB565 watch output!)
    out_dir = os.path.join(GAME_DIR, "host", "out")
    os.makedirs(out_dir, exist_ok=True)

    # 1. BG preview sheet (4 cols x 3 rows, 2x scale)
    cols = 4
    rows_n = (len(encoded_bgs) + cols - 1) // cols
    cw, ch = LW * 2 + 8, LH * 2 + 8
    bg_sheet = Image.new("RGB", (cols * cw, rows_n * ch), (24, 24, 30))
    for i, (name, raw, _) in enumerate(encoded_bgs):
        tile = Image.new("RGB", (LW, LH))
        tp = tile.load()
        for y in range(LH):
            for x in range(LW):
                idx = raw[y * LW + x]
                dx, dy = x - LC, y - LC
                tp[x, y] = (32, 32, 36) if dx * dx + dy * dy > 77 * 77 else pal_rgb[idx]
        tile2 = tile.resize((LW * 2, LH * 2), Image.Resampling.NEAREST)
        bg_sheet.paste(tile2, ((i % cols) * cw + 4, (i // cols) * ch + 4))
    bg_sheet.save(os.path.join(out_dir, "art_bgs_preview.png"))

    # 2. Sprite preview sheet (7 cols x 4 rows, 2x scale on neutral sky/slate checkerboard!)
    scols = 7
    srows = (len(encoded_sprs) + scols - 1) // scols
    scw, sch = 170, 170
    sp_sheet = Image.new("RGB", (scols * scw, srows * sch), (58, 72, 102))
    for i, (name, w, h, rows, _, _) in enumerate(encoded_sprs):
        tile = Image.new("RGB", (w, h), (58, 72, 102))
        tp = tile.load()
        for y in range(h):
            for x in range(w):
                idx = rows[y][x]
                if idx != 0:
                    tp[x, y] = pal_rgb[idx]
                elif ((x >> 2) ^ (y >> 2)) & 1:
                    tp[x, y] = (70, 86, 118)
        tile2 = tile.resize((w * 2, h * 2), Image.Resampling.NEAREST)
        ox = (i % scols) * scw + (scw - w * 2) // 2
        oy = (i // scols) * sch + (sch - h * 2) // 2
        sp_sheet.paste(tile2, (ox, oy))
    sp_sheet.save(os.path.join(out_dir, "art_sprites_preview.png"))

    # Emit C header (main/art_data.h)
    h_path = os.path.join(MAIN_DIR, "art_data.h")
    with open(h_path, "w") as f:
        f.write("// AUTO-GENERATED by tools/pack_art.py — Hero Story 256-color pixel-art anime ROM assets.\n")
        f.write("#pragma once\n\n#include <stdbool.h>\n#include <stdint.h>\n#include \"game.h\"\n\n")
        f.write("#define ART_PAL_COUNT 256\n\n")
        f.write("typedef enum {\n")
        for i, (name, _, _) in enumerate(encoded_bgs):
            f.write(f"    {name} = {i},\n")
        f.write(f"    ART_BG_COUNT = {len(encoded_bgs)}\n}} art_bg_id_t;\n\n")
        f.write("typedef enum {\n")
        for i, (name, _, _, _, _, _) in enumerate(encoded_sprs):
            f.write(f"    {name} = {i},\n")
        f.write(f"    ART_SPR_COUNT = {len(encoded_sprs)}\n}} art_spr_id_t;\n\n")
        f.write("extern const uint16_t art_palette[ART_PAL_COUNT];\n\n")
        f.write("void art_decode_bg(art_bg_id_t id, uint8_t out[LH][LW]);\n")
        f.write("void art_draw_sprite(const band_t *B, art_spr_id_t id, int cx, int bottom_y, bool flip_x);\n")
        f.write("void art_draw_sprite_center(const band_t *B, art_spr_id_t id, int cx, int cy, bool flip_x);\n")
        f.write("int  art_sprite_w(art_spr_id_t id);\n")
        f.write("int  art_sprite_h(art_spr_id_t id);\n")

    # Emit C implementation (main/art_data.c)
    c_path = os.path.join(MAIN_DIR, "art_data.c")
    with open(c_path, "w") as f:
        f.write("// AUTO-GENERATED by tools/pack_art.py — Hero Story 256-color pixel-art anime ROM assets.\n")
        f.write("#include \"art_data.h\"\n#include <stddef.h>\n#include <string.h>\n\n")

        f.write("const uint16_t art_palette[ART_PAL_COUNT] = {\n")
        for i in range(0, 256, 8):
            vals = ", ".join(f"0x{pal_565[j]:04X}u" for j in range(i, i + 8))
            f.write(f"    {vals},\n")
        f.write("};\n\n")

        # Emit BG LZSS arrays
        for i, (name, _, comp) in enumerate(encoded_bgs):
            f.write(f"static const uint8_t s_bg_{i}[{len(comp)}] = {{\n")
            for k in range(0, len(comp), 16):
                vals = ",".join(f"{b}" for b in comp[k : k + 16])
                f.write(f"    {vals},\n")
            f.write("};\n")

        f.write("\nstatic const struct { const uint8_t *data; uint32_t len; } s_bgs[ART_BG_COUNT] = {\n")
        for i, (name, _, comp) in enumerate(encoded_bgs):
            f.write(f"    {{ s_bg_{i}, {len(comp)}u }},\n")
        f.write("};\n\n")

        # Emit Sprite row offset + RLE arrays
        for i, (name, w, h, _, offs, blob) in enumerate(encoded_sprs):
            f.write(f"static const uint16_t s_sproff_{i}[{h}] = {{")
            f.write(",".join(str(o) for o in offs))
            f.write("};\n")
            f.write(f"static const uint8_t s_sprdat_{i}[{len(blob)}] = {{\n")
            for k in range(0, len(blob), 16):
                vals = ",".join(f"{b}" for b in blob[k : k + 16])
                f.write(f"    {vals},\n")
            f.write("};\n")

        f.write("\ntypedef struct { uint8_t w, h; const uint16_t *offs; const uint8_t *data; } spr_meta_t;\n")
        f.write("static const spr_meta_t s_sprs[ART_SPR_COUNT] = {\n")
        for i, (name, w, h, _, _, _) in enumerate(encoded_sprs):
            f.write(f"    {{ {w}u, {h}u, s_sproff_{i}, s_sprdat_{i} }},\n")
        f.write("};\n\n")

        # Fast LZSS decoder + Band-clipped Row-RLE sprite blitter
        f.write(
            """void art_decode_bg(art_bg_id_t id, uint8_t out[LH][LW])
{
    if ((unsigned)id >= ART_BG_COUNT) { memset(out, 0, LW * LH); return; }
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

int art_sprite_w(art_spr_id_t id) { return (unsigned)id < ART_SPR_COUNT ? s_sprs[id].w : 0; }
int art_sprite_h(art_spr_id_t id) { return (unsigned)id < ART_SPR_COUNT ? s_sprs[id].h : 0; }

static void blit_sprite_xy(const band_t *B, art_spr_id_t id, int x0, int y0, bool flip_x)
{
    if ((unsigned)id >= ART_SPR_COUNT) return;
    const spr_meta_t *s = &s_sprs[id];
    int w = s->w, h = s->h;
    if (y0 + h <= B->y0 || y0 >= B->y1 || x0 + w <= 0 || x0 >= LW) return;

    int ry0 = B->y0 > y0 ? (B->y0 - y0) : 0;
    int ry1 = B->y1 < y0 + h ? (B->y1 - y0) : h;

    for (int ry = ry0; ry < ry1; ry++) {
        uint8_t *dst = B->px + (y0 + ry - B->y0) * LWP;
        const uint8_t *p = s->data + s->offs[ry];
        int sx = 0;
        for (;;) {
            uint8_t skip = p[0], rlen = p[1];
            p += 2;
            if (skip == 0 && rlen == 0) break;
            sx += skip;
            if (!flip_x) {
                int dx = x0 + sx;
                int c0 = 0, c1 = rlen;
                if (dx < 0) c0 = -dx;
                if (dx + c1 > LW) c1 = LW - dx;
                if (c0 < c1) memcpy(dst + dx + c0, p + c0, (size_t)(c1 - c0));
            } else {
                for (int k = 0; k < rlen; k++) {
                    int dx = x0 + (w - 1 - (sx + k));
                    if (dx >= 0 && dx < LW) dst[dx] = p[k];
                }
            }
            p += rlen;
            sx += rlen;
        }
    }
}

void art_draw_sprite(const band_t *B, art_spr_id_t id, int cx, int bottom_y, bool flip_x)
{
    if ((unsigned)id >= ART_SPR_COUNT) return;
    blit_sprite_xy(B, id, cx - s_sprs[id].w / 2, bottom_y - s_sprs[id].h, flip_x);
}

void art_draw_sprite_center(const band_t *B, art_spr_id_t id, int cx, int cy, bool flip_x)
{
    if ((unsigned)id >= ART_SPR_COUNT) return;
    blit_sprite_xy(B, id, cx - s_sprs[id].w / 2, cy - s_sprs[id].h / 2, flip_x);
}
"""
        )

    print(f"Wrote {h_path} and {c_path}")
    print(f"Preview sheets: {out_dir}/art_bgs_preview.png and {out_dir}/art_sprites_preview.png")


if __name__ == "__main__":
    main()
