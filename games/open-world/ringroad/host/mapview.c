// mapview OUT.png [seed]: the whole city, 4 px per tile, with places marked (generator check).
#include <stdio.h>
#include <stdlib.h>
#include "city.h"
#include "png.h"

int main(int argc, char **argv)
{
    uint32_t seed = argc > 2 ? (uint32_t)strtoul(argv[2], 0, 0) : 0;
    city_generate(seed);
    static uint8_t rgb[MAP_N * 4 * MAP_N * 4 * 3];
    static const uint8_t col[T_COUNT][3] = {
        [T_WATER] = {26, 66, 152}, [T_SAND] = {214, 192, 134}, [T_GRASS] = {48, 122, 54}, [T_TREE] = {22, 92, 42},
        [T_WALK] = {124, 122, 132}, [T_ROAD] = {54, 56, 66}, [T_BRIDGE] = {90, 90, 110}, [T_LOT] = {80, 82, 92},
        [T_PLAZA] = {156, 134, 122}, [T_DOCK] = {124, 86, 52}, [T_BLDG] = {0, 0, 0}, [T_PAD] = {220, 110, 230}};
    static const uint8_t sty[8][3] = {{150, 152, 162}, {150, 72, 52}, {58, 132, 146}, {204, 172, 112},
                                      {112, 82, 152}, {108, 128, 148}, {192, 64, 50}, {212, 170, 40}};
    for (int y = 0; y < MAP_N * 4; y++)
        for (int x = 0; x < MAP_N * 4; x++) {
            int tx = x / 4, ty = y / 4, t = city_tile(tx, ty);
            const uint8_t *c = col[t];
            uint8_t tmp[3];
            if (t == T_BLDG) {
                const bld_t *b = &city_bld[city_b[ty * MAP_N + tx] - 1];
                int k = b->height > 100 ? 255 : 120 + b->height;
                for (int i = 0; i < 3; i++) tmp[i] = (uint8_t)(sty[b->style][i] * k / 255);
                c = tmp;
            }
            if (city_is_road(t) && (city_info(tx, ty) & RI_X)) { tmp[0] = 80; tmp[1] = 80; tmp[2] = 96; c = tmp; }
            uint8_t *o = rgb + (y * MAP_N * 4 + x) * 3;
            o[0] = c[0], o[1] = c[1], o[2] = c[2];
        }
    for (int i = 0; i < city_nplace; i++) {
        static const uint8_t pc[PL_COUNT][3] = {{60, 220, 240}, {255, 220, 40}, {50, 112, 255}, {255, 255, 255},
                                               {230, 90, 230}, {60, 240, 120}};
        for (int dy = -2; dy < 6; dy++)
            for (int dx = -2; dx < 6; dx++) {
                int x = city_place[i].tx * 4 + dx, y = city_place[i].ty * 4 + dy;
                if (x < 0 || y < 0 || x >= MAP_N * 4 || y >= MAP_N * 4) continue;
                uint8_t *o = rgb + (y * MAP_N * 4 + x) * 3;
                static const uint8_t ty[3][3] = {{60, 240, 120}, {255, 214, 40}, {255, 70, 60}};
                const uint8_t *c = city_place[i].kind == PL_BEACON ? ty[city_place[i].tier] : pc[city_place[i].kind];
                o[0] = c[0], o[1] = c[1], o[2] = c[2];
            }
    }
    printf("buildings %d, places %d\n", city_nbld, city_nplace);
    return png_write(argv[1], rgb, MAP_N * 4, MAP_N * 4);
}
