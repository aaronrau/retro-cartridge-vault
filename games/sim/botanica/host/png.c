// Minimal zlib-backed 24-bit RGB PNG writer for native 464x464 RGB565 frames.
#include "png.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static bool write_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len)
{
    uint8_t hdr[8];
    put_be32(hdr, len);
    memcpy(hdr + 4, type, 4);
    if (fwrite(hdr, 1, 8, f) != 8) return false;
    if (len && fwrite(data, 1, len, f) != len) return false;
    uLong crc = crc32(0, (const Bytef *)type, 4);
    if (len) crc = crc32(crc, data, len);
    uint8_t cb[4];
    put_be32(cb, (uint32_t)crc);
    return fwrite(cb, 1, 4, f) == 4;
}

bool png_write_rgb565(const char *path, const uint16_t *fb, int w, int h, bool circular_mask)
{
    size_t raw_sz = (size_t)h * (1 + (size_t)w * 3);
    uint8_t *raw = malloc(raw_sz);
    if (!raw) return false;

    float cx = w * 0.5f, cy = h * 0.5f, r2 = (w * 0.5f - 1.0f) * (w * 0.5f - 1.0f);
    for (int y = 0; y < h; y++) {
        uint8_t *row = raw + (size_t)y * (1 + (size_t)w * 3);
        row[0] = 0; /* filter = None */
        for (int x = 0; x < w; x++) {
            uint8_t r = 0, g = 0, b = 0;
            bool inside = true;
            if (circular_mask) {
                float dx = (float)x + 0.5f - cx;
                float dy = (float)y + 0.5f - cy;
                inside = (dx * dx + dy * dy <= r2);
            }
            if (inside) {
                uint16_t c = fb[y * w + x];
                int r5 = (c >> 11) & 31;
                int g6 = (c >> 5) & 63;
                int b5 = c & 31;
                r = (uint8_t)((r5 << 3) | (r5 >> 2));
                g = (uint8_t)((g6 << 2) | (g6 >> 4));
                b = (uint8_t)((b5 << 3) | (b5 >> 2));
            }
            row[1 + x * 3 + 0] = r;
            row[1 + x * 3 + 1] = g;
            row[1 + x * 3 + 2] = b;
        }
    }

    uLong comp_sz = compressBound((uLong)raw_sz);
    uint8_t *comp = malloc(comp_sz);
    if (!comp) { free(raw); return false; }
    if (compress2(comp, &comp_sz, raw, (uLong)raw_sz, 6) != Z_OK) {
        free(raw); free(comp); return false;
    }
    free(raw);

    FILE *f = fopen(path, "wb");
    if (!f) { free(comp); return false; }
    static const uint8_t SIG[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    bool ok = fwrite(SIG, 1, 8, f) == 8;
    uint8_t ihdr[13];
    put_be32(ihdr + 0, (uint32_t)w);
    put_be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8;  /* bit depth */
    ihdr[9] = 2;  /* RGB */
    ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    ok = ok && write_chunk(f, "IHDR", ihdr, 13);
    ok = ok && write_chunk(f, "IDAT", comp, (uint32_t)comp_sz);
    ok = ok && write_chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(comp);
    return ok;
}
