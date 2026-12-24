// ACE COURT — Native 464x464 16-Bit Retro Pixel-Art (2D-HD) Dual-Core Perspective Tennis Renderer.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pixfont.h"

uint16_t ac_xa[LH];
uint16_t ac_xb[LH];

static inline int mini(int a, int b) { return a < b ? a : b; }
static inline int maxi(int a, int b) { return a > b ? a : b; }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static inline uint16_t rgb565(int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static inline uint16_t lerp565(int r0, int g0, int b0, int r1, int g1, int b1, int t, int n)
{
    int r = r0 + (r1 - r0) * t / n;
    int g = g0 + (g1 - g0) * t / n;
    int b = b0 + (b1 - b0) * t / n;
    return rgb565(r, g, b);
}

/* --- Retro 16-Bit Court Theme & Pro Character Palettes --- */

typedef struct {
    uint16_t sky[16];
    uint16_t apron_dk, apron_md, apron_hi;
    uint16_t crt_dk, crt_md, crt_hi, crt_sun, crt_ray;
    uint16_t wall_dk, wall_md, wall_acc;
    uint16_t stand_dk, stand_md, stand_hi;
    uint16_t wood_dk, wood_hi;
    uint16_t glow, sun_beam;
    uint16_t shad_dk, shad_md, shad_apr;
} theme_t;

static theme_t T;

typedef struct {
    uint16_t skin_dk, skin_md, skin_hi;
    uint16_t hair_dk, hair_hi;
    uint16_t band_md, band_hi;
    uint16_t shirt_dk, shirt_md, shirt_hi;
    uint16_t shorts_dk, shorts_md;
    uint16_t trim;
    bool     skirt;
    bool     ponytail;
    const char *name;
    const char *spec;
} pro_style_t;

static pro_style_t PROS[CHAR_COUNT];

/* Fixed Retro 16-Bit Arcade Colors */
static struct {
    uint16_t black, ink, slate_dk, slate, steel, silver, cream, white;
    uint16_t ball_dk, ball_md, ball_hi;
    uint16_t orange, gold, gold_dk, cyan_dk, azure, cyan;
    uint16_t emer_dk, emer_md, green, red_dk, red, viol_dk, viol_hi, coral;
    uint16_t card_dk, card_md, card_bd;
    uint16_t btng_dk, btng_hi, btnb_dk, btnb_hi, btna_dk;
    uint16_t net_hi, net_dk, clay_puf;
} K;

static uint16_t col_from_id(uint8_t id)
{
    switch (id) {
    case AC_COL_GOLD:   return K.gold;
    case AC_COL_ORANGE: return K.orange;
    case AC_COL_CYAN:   return K.cyan;
    case AC_COL_GREEN:  return K.green;
    case AC_COL_RED:    return K.red;
    case AC_COL_CLAY:   return K.clay_puf;
    case AC_COL_BALL:   return K.ball_md;
    default:            return K.white;
    }
}

/* Precomputed per-frame snapshot (read-only during Core 0 & Core 1 concurrent band draw!) */
static struct {
    int   shx, shy;
    bool  blink;
    float p_sx[2], p_sy[2], p_sc[2];
    float b_sx, b_sy, b_sc;
    float b_gsx, b_gsy;
    float l_sx, l_sy, l_sc;
    float net_y;
    float net_x0, net_x1;
    float sy_far, sy_fs, sy_ns, sy_near;
    /* Chronological active trail points */
    int   n_trail;
    int   tr_x[MAX_TRAIL];
    int   tr_y[MAX_TRAIL];
    int   tr_r[MAX_TRAIL];
    uint16_t tr_col[MAX_TRAIL];
    /* Precomputed exact inverse perspective per scanline */
    float row_wy[LH];
    float row_persp[LH];
    int   row_court_x0[LH], row_court_x1[LH];
    int   row_sing_x0[LH],  row_sing_x1[LH];
} F;

/* ============================================================================
 * Hand-Crafted 16-Bit Retro Pixel-Art Tennis Athlete Sprites (24 x 34 texels)
 * Legend:
 *   . = transparent      K = dark ink outline
 *   1,2,3 = skin dk/md/hi  h,H = hair dk/hi
 *   b,B = headband md/hi   s,S,W = jersey dk/md/hi
 *   t = accent trim        p,P = shorts/skirt dk/md
 *   w,g = sneaker white/sole  e = eye ink
 * ============================================================================ */

#define SPR_W 24
#define SPR_H 34

static const char *const SPR_BACK_IDLE[SPR_H] = {
    "........KKKKKKKK........",
    "......KKhHHHHHHhKK......",
    ".....KhHHhhhhhhHHhK.....",
    "....KhhHHHHHHHHHhhhK....",
    "....KhhhhhhhhhhhhhhK....",
    "....KBBBBBBBBbbbbbbK....",
    "....KbbbbbbbbbbbbbbK....",
    "....KhhhhhhhhhhhhhhK....",
    "....K1hhhhhhhhhhhh1K....",
    ".....K1hhhhhhhhhh1K.....",
    "......K1111111111K......",
    "......KKK222222KKK......",
    "....KKWWWWSSSSSSssKK....",
    "...KWWWWSSSSSSSSSsssK...",
    "..K3KWWSSSSSSSSSSssK2K..",
    "..K2KWWSSSSSSSSSSssK2K..",
    "..K2KWWtttttttttttsK1K..",
    "..K1KWWSSSSSSSSSSssK1K..",
    "..K1KWWSSSSSSSSSSssK1K..",
    "..KbKWWSSSSSSSSSSssKbK..",
    "...KKWWssssssssssssKK...",
    "....KPPPPPPPPPPppppK....",
    "....KtPPPPPPPPpppptK....",
    "....KtPPPPPPPPpppptK....",
    "....KtPPPPKKPPpppptK....",
    "....KPPPPK..KppppK......",
    "....KKKKK....KKKKK......",
    ".....K221K..K321K.......",
    ".....K221K..K321K.......",
    ".....KwwwK..KwwwK.......",
    ".....KtttK..KtttK.......",
    "....KKwwwK..KwwwKK......",
    "...KwwtttK..KtttwwK.....",
    "...KgggggK..KgggggK.....",
};

static const char *const SPR_BACK_RUN_A[SPR_H] = {
    "........KKKKKKKK........",
    "......KKhHHHHHHhKK......",
    ".....KhHHhhhhhhHHhK.....",
    "....KhhHHHHHHHHHhhhK....",
    "....KhhhhhhhhhhhhhhK....",
    "....KBBBBBBBBbbbbbbK....",
    "....KbbbbbbbbbbbbbbK....",
    "....KhhhhhhhhhhhhhhK....",
    "....K1hhhhhhhhhhhh1K....",
    ".....K1hhhhhhhhhh1K.....",
    "......K1111111111K......",
    "......KKK222222KKK......",
    "....KKWWWWSSSSSSssKK....",
    "...KWWWWSSSSSSSSSsssK...",
    "..K3KWWSSSSSSSSSSssK2K..",
    "..K2KWWSSSSSSSSSSssK2K..",
    "..K2KWWtttttttttttsK1K..",
    "..KbKWWSSSSSSSSSSssK1K..",
    "...KKWWSSSSSSSSSSssKbK..",
    "....KWWSSSSSSSSSSssKK...",
    "....KWWssssssssssssK....",
    "....KPPPPPPPPPPppppK....",
    "....KtPPPPPPPPpppptK....",
    "....KtPPPPPPPPpppptK....",
    "...KttPPPPKKPPpppptK....",
    "...KPPPPPK..KKppppK.....",
    "...KKKKKK....K321K......",
    "....K221K....KwwwK......",
    "....K221K....KtttK......",
    "....KwwwK....KwwwKK.....",
    "....KtttK....KtttwwK....",
    "...KKwwwK....KgggggK....",
    "..KwwtttK.....KKKKK.....",
    "..KgggggK...............",
};

static const char *const SPR_BACK_RUN_B[SPR_H] = {
    "........KKKKKKKK........",
    "......KKhHHHHHHhKK......",
    ".....KhHHhhhhhhHHhK.....",
    "....KhhHHHHHHHHHhhhK....",
    "....KhhhhhhhhhhhhhhK....",
    "....KBBBBBBBBbbbbbbK....",
    "....KbbbbbbbbbbbbbbK....",
    "....KhhhhhhhhhhhhhhK....",
    "....K1hhhhhhhhhhhh1K....",
    ".....K1hhhhhhhhhh1K.....",
    "......K1111111111K......",
    "......KKK222222KKK......",
    "....KKWWWWSSSSSSssKK....",
    "...KWWWWSSSSSSSSSsssK...",
    "..K3KWWSSSSSSSSSSssK2K..",
    "..K2KWWSSSSSSSSSSssK2K..",
    "..K2KWWtttttttttttsK1K..",
    "..K1KWWSSSSSSSSSSssKbK..",
    "..KbKWWSSSSSSSSSSssKK...",
    "...KKWWSSSSSSSSSSssK....",
    "....KWWssssssssssssK....",
    "....KPPPPPPPPPPppppK....",
    "....KtPPPPPPPPpppptK....",
    "....KtPPPPPPPPpppptK....",
    "....KtPPPPKKPPpppptK....",
    ".....KPPPK..KpppppK.....",
    ".....K221K...KKKKKK.....",
    ".....KwwwK....K321K.....",
    ".....KtttK....K321K.....",
    "....KKwwwK....KwwwK.....",
    "...KwwtttK....KtttK.....",
    "...KgggggK....KwwwKK....",
    "....KKKKK.....KtttwwK...",
    "..............KgggggK...",
};

static const char *const SPR_FRONT_IDLE[SPR_H] = {
    "........KKKKKKKK........",
    "......KKhHHHHHHhKK......",
    ".....KhHHhhhhhhHHhK.....",
    "....KhhHHHHHHHHHhhhK....",
    "....KBBBBBBBBbbbbbbK....",
    "....KbbbbbbbbbbbbbbK....",
    "....Kh333322222221hK....",
    "....K33EK32222EK321K....",
    "....K13KK32222KK311K....",
    ".....K333222222211K.....",
    "......K2221111221K......",
    "......KKK222222KKK......",
    "....KKWWWWSSSSSSssKK....",
    "...KWWWWSS2222SSSsssK...",
    "..K3KWWSSSS22SSSSssK2K..",
    "..K2KWWSSSSSSSSSSssK2K..",
    "..K2KWWtttttttttttsK1K..",
    "..K1KWWSSSSSSSSSSssK1K..",
    "..K1KWWSSSSSSSSSSssK1K..",
    "..KbKWWSSSSSSSSSSssKbK..",
    "...KKWWssssssssssssKK...",
    "....KPPPPPPPPPPppppK....",
    "....KtPPPPPPPPpppptK....",
    "....KtPPPPPPPPpppptK....",
    "....KtPPPPKKPPpppptK....",
    "....KPPPPK..KppppK......",
    "....KKKKK....KKKKK......",
    ".....K221K..K321K.......",
    ".....K221K..K321K.......",
    ".....KwwwK..KwwwK.......",
    ".....KtttK..KtttK.......",
    "....KKwwwK..KwwwKK......",
    "...KwwtttK..KtttwwK.....",
    "...KgggggK..KgggggK.....",
};

static const char *const SPR_FRONT_RUN_A[SPR_H] = {
    "........KKKKKKKK........",
    "......KKhHHHHHHhKK......",
    ".....KhHHhhhhhhHHhK.....",
    "....KhhHHHHHHHHHhhhK....",
    "....KBBBBBBBBbbbbbbK....",
    "....KbbbbbbbbbbbbbbK....",
    "....Kh333322222221hK....",
    "....K33EK32222EK321K....",
    "....K13KK32222KK311K....",
    ".....K333222222211K.....",
    "......K2221111221K......",
    "......KKK222222KKK......",
    "....KKWWWWSSSSSSssKK....",
    "...KWWWWSS2222SSSsssK...",
    "..K3KWWSSSS22SSSSssK2K..",
    "..K2KWWSSSSSSSSSSssK2K..",
    "..K2KWWtttttttttttsK1K..",
    "..KbKWWSSSSSSSSSSssK1K..",
    "...KKWWSSSSSSSSSSssKbK..",
    "....KWWSSSSSSSSSSssKK...",
    "....KWWssssssssssssK....",
    "....KPPPPPPPPPPppppK....",
    "....KtPPPPPPPPpppptK....",
    "....KtPPPPPPPPpppptK....",
    "...KttPPPPKKPPpppptK....",
    "...KPPPPPK..KKppppK.....",
    "...KKKKKK....K321K......",
    "....K221K....KwwwK......",
    "....K221K....KtttK......",
    "....KwwwK....KwwwKK.....",
    "....KtttK....KtttwwK....",
    "...KKwwwK....KgggggK....",
    "..KwwtttK.....KKKKK.....",
    "..KgggggK...............",
};

static const char *const SPR_FRONT_RUN_B[SPR_H] = {
    "........KKKKKKKK........",
    "......KKhHHHHHHhKK......",
    ".....KhHHhhhhhhHHhK.....",
    "....KhhHHHHHHHHHhhhK....",
    "....KBBBBBBBBbbbbbbK....",
    "....KbbbbbbbbbbbbbbK....",
    "....Kh333322222221hK....",
    "....K33EK32222EK321K....",
    "....K13KK32222KK311K....",
    ".....K333222222211K.....",
    "......K2221111221K......",
    "......KKK222222KKK......",
    "....KKWWWWSSSSSSssKK....",
    "...KWWWWSS2222SSSsssK...",
    "..K3KWWSSSS22SSSSssK2K..",
    "..K2KWWSSSSSSSSSSssK2K..",
    "..K2KWWtttttttttttsK1K..",
    "..K1KWWSSSSSSSSSSssKbK..",
    "..KbKWWSSSSSSSSSSssKK...",
    "...KKWWSSSSSSSSSSssK....",
    "....KWWssssssssssssK....",
    "....KPPPPPPPPPPppppK....",
    "....KtPPPPPPPPpppptK....",
    "....KtPPPPPPPPpppptK....",
    "....KtPPPPKKPPpppptK....",
    ".....KPPPK..KpppppK.....",
    ".....K221K...KKKKKK.....",
    ".....KwwwK....K321K.....",
    ".....KtttK....K321K.....",
    "....KKwwwK....KwwwK.....",
    "...KwwtttK....KtttK.....",
    "...KgggggK....KwwwKK....",
    "....KKKKK.....KtttwwK...",
    "..............KgggggK...",
};

/* Flared Tennis Skirt overlay for rows 21..26 (Maya & Sora!) */
static const char *const SPR_SKIRT[6] = {
    "....KPPPPPPPPPPppppK....",
    "...KPPPPPPPPPPPPppppK...",
    "...KPPPPPPPPPPPPppppK...",
    "..KPPPPPPPPPPPPPPppppK..",
    "..KwwwwwwwwwwwwwwwwwwK..",
    "..KKKKKKKKKKKKKKKKKKKK..",
};

/* Crisp 11x13 Pixel-Art Strung Tennis Racket Head (m = frame, r = string, . = see-through!) */
#define RKT_W 11
#define RKT_H 13
static const char *const SPR_RACKET[RKT_H] = {
    "...KKKKK...",
    "..KmmmmmK..",
    ".Km.r.r.mK.",
    "KmrrrrrrrmK",
    "Km.r.r.r.mK",
    "KmrrrrrrrmK",
    "Km.r.r.r.mK",
    "KmrrrrrrrmK",
    "Km.r.r.r.mK",
    ".Km.r.r.mK.",
    "..KmmmmmK..",
    "...KKmKK...",
    "....KmK....",
};

void draw_init(void)
{
    for (int y = 0; y < LH; y++) {
        int dy = y - LC;
        int rr = VIEW_R * VIEW_R - dy * dy;
        if (rr <= 0) {
            ac_xa[y] = LW;
            ac_xb[y] = 0;
        } else {
            int dx = (int)floorf(sqrtf((float)rr));
            ac_xa[y] = (uint16_t)maxi(0, LC - dx);
            ac_xb[y] = (uint16_t)mini(LW, LC + dx + 1);
        }
    }

    K.black    = rgb565(0, 0, 0);
    K.ink      = rgb565(14, 16, 26);
    K.slate_dk = rgb565(34, 40, 56);
    K.slate    = rgb565(64, 74, 98);
    K.steel    = rgb565(114, 128, 152);
    K.silver   = rgb565(172, 184, 202);
    K.cream    = rgb565(238, 240, 232);
    K.white    = rgb565(255, 255, 255);

    K.ball_dk  = rgb565(138, 192, 18);
    K.ball_md  = rgb565(228, 255, 42);
    K.ball_hi  = rgb565(254, 255, 204);
    K.orange   = rgb565(255, 136, 30);
    K.gold     = rgb565(255, 218, 52);
    K.gold_dk  = rgb565(186, 130, 20);
    K.cyan_dk  = rgb565(22, 130, 176);
    K.azure    = rgb565(42, 166, 244);
    K.cyan     = rgb565(64, 236, 255);
    K.emer_dk  = rgb565(20, 118, 66);
    K.emer_md  = rgb565(40, 184, 94);
    K.green    = rgb565(68, 228, 114);
    K.red_dk   = rgb565(168, 28, 46);
    K.red      = rgb565(246, 68, 78);
    K.viol_dk  = rgb565(106, 52, 184);
    K.viol_hi  = rgb565(214, 88, 248);
    K.coral    = rgb565(246, 120, 154);

    K.card_dk  = rgb565(14, 22, 42);
    K.card_md  = rgb565(26, 40, 72);
    K.card_bd  = rgb565(94, 138, 192);
    K.btng_dk  = rgb565(20, 96, 54);
    K.btng_hi  = rgb565(48, 178, 96);
    K.btnb_dk  = rgb565(22, 66, 132);
    K.btnb_hi  = rgb565(48, 130, 222);
    K.btna_dk  = rgb565(166, 94, 24);

    K.net_hi   = rgb565(226, 234, 242);
    K.net_dk   = rgb565(58, 70, 86);
    K.clay_puf = rgb565(234, 138, 84);

    PROS[CHAR_KENJI] = (pro_style_t){
        .skin_dk = rgb565(194, 130, 96), .skin_md = rgb565(242, 186, 144), .skin_hi = rgb565(255, 222, 190),
        .hair_dk = rgb565(26, 28, 46),   .hair_hi = rgb565(64, 72, 106),
        .band_md = K.red, .band_hi = rgb565(255, 146, 152),
        .shirt_dk = K.silver, .shirt_md = K.cream, .shirt_hi = K.white,
        .shorts_dk = K.slate_dk, .shorts_md = K.slate,
        .trim = K.red, .skirt = false, .ponytail = false,
        .name = "KENJI", .spec = "ALL-ROUND"
    };
    PROS[CHAR_MAYA] = (pro_style_t){
        .skin_dk = rgb565(194, 130, 96), .skin_md = rgb565(244, 190, 148), .skin_hi = rgb565(255, 226, 196),
        .hair_dk = rgb565(196, 144, 34), .hair_hi = rgb565(250, 212, 86),
        .band_md = K.cyan, .band_hi = K.white,
        .shirt_dk = K.gold_dk, .shirt_md = K.gold, .shirt_hi = K.ball_hi,
        .shorts_dk = K.cyan_dk, .shorts_md = K.azure,
        .trim = K.cyan, .skirt = true, .ponytail = true,
        .name = "MAYA", .spec = "SPEED PRO"
    };
    PROS[CHAR_BRUNO] = (pro_style_t){
        .skin_dk = rgb565(122, 74, 52),  .skin_md = rgb565(174, 114, 78), .skin_hi = rgb565(214, 154, 114),
        .hair_dk = rgb565(24, 24, 34),   .hair_hi = rgb565(56, 56, 76),
        .band_md = K.orange, .band_hi = K.gold,
        .shirt_dk = K.btnb_dk, .shirt_md = K.azure, .shirt_hi = K.cyan,
        .shorts_dk = K.slate_dk, .shorts_md = K.card_md,
        .trim = K.orange, .skirt = false, .ponytail = false,
        .name = "BRUNO", .spec = "POWER ACE"
    };
    PROS[CHAR_SORA] = (pro_style_t){
        .skin_dk = rgb565(190, 128, 96), .skin_md = rgb565(240, 184, 146), .skin_hi = rgb565(255, 222, 192),
        .hair_dk = rgb565(92, 50, 32),   .hair_hi = rgb565(146, 86, 54),
        .band_md = K.viol_hi, .band_hi = K.coral,
        .shirt_dk = K.emer_dk, .shirt_md = K.emer_md, .shirt_hi = K.green,
        .shorts_dk = K.viol_dk, .shorts_md = K.viol_hi,
        .trim = K.gold, .skirt = true, .ponytail = false,
        .name = "SORA", .spec = "SPIN PRO"
    };

    /* Precompute exact inverse perspective per scanline y */
    for (int y = 0; y < LH; y++) {
        float persp = ((float)y - AC_Y_HORIZ) / AC_KG;
        if (persp < 0.10f) persp = 0.10f;
        F.row_persp[y] = persp;
        F.row_wy[y] = AC_Y_CAM - (AC_D_NEAR / persp);
        float hw_d = AC_HALF_W_NEAR * persp;
        float hw_s = AC_HALF_W_NEAR * SINGLES_X * persp;
        F.row_court_x0[y] = (int)roundf((float)LC - hw_d);
        F.row_court_x1[y] = (int)roundf((float)LC + hw_d);
        F.row_sing_x0[y]  = (int)roundf((float)LC - hw_s);
        F.row_sing_x1[y]  = (int)roundf((float)LC + hw_s);
    }

    ac_project(0.0f, -1.0f,      0.0f, NULL, &F.sy_far,  NULL);
    ac_project(0.0f, -SERVICE_Y, 0.0f, NULL, &F.sy_fs,   NULL);
    ac_project(0.0f,  SERVICE_Y, 0.0f, NULL, &F.sy_ns,   NULL);
    ac_project(0.0f,  1.0f,      0.0f, NULL, &F.sy_near, NULL);
}

void draw_sync_court_palette(void)
{
    if (A.court == COURT_GRASS) {
        /* LONDON EMERALD GRASS — Crisp 16-Bit Royal Sunlit Afternoon */
        for (int i = 0; i < 16; i++)
            T.sky[i] = lerp565(30, 120, 224, 184, 232, 252, i, 15);
        T.apron_dk = rgb565(16, 74, 40);
        T.apron_md = rgb565(22, 102, 54);
        T.apron_hi = rgb565(30, 124, 64);
        T.crt_dk   = rgb565(30, 134, 56);
        T.crt_md   = rgb565(44, 160, 70);
        T.crt_hi   = rgb565(62, 184, 82);
        T.crt_sun  = rgb565(102, 208, 98);
        T.crt_ray  = rgb565(82, 198, 88);
        T.wall_dk  = rgb565(14, 58, 38);
        T.wall_md  = rgb565(22, 88, 56);
        T.wall_acc = rgb565(244, 206, 64);
        T.stand_dk = rgb565(46, 58, 72);
        T.stand_md = rgb565(76, 90, 106);
        T.stand_hi = rgb565(112, 126, 144);
        T.wood_dk  = rgb565(116, 70, 32);
        T.wood_hi  = rgb565(184, 124, 64);
        T.glow     = rgb565(255, 248, 214);
        T.sun_beam = rgb565(232, 244, 224);
        T.shad_dk  = rgb565(16, 76, 34);
        T.shad_md  = rgb565(24, 98, 44);
        T.shad_apr = rgb565(10, 52, 28);
    } else if (A.court == COURT_CLAY) {
        /* PARIS TERRACOTTA CLAY — Golden 16-Bit Mediterranean Sun */
        for (int i = 0; i < 16; i++)
            T.sky[i] = lerp565(48, 118, 208, 252, 202, 148, i, 15);
        T.apron_dk = rgb565(126, 54, 30);
        T.apron_md = rgb565(158, 70, 40);
        T.apron_hi = rgb565(186, 86, 48);
        T.crt_dk   = rgb565(170, 74, 38);
        T.crt_md   = rgb565(198, 90, 48);
        T.crt_hi   = rgb565(218, 108, 60);
        T.crt_sun  = rgb565(242, 142, 84);
        T.crt_ray  = rgb565(232, 128, 74);
        T.wall_dk  = rgb565(18, 62, 44);
        T.wall_md  = rgb565(28, 94, 66);
        T.wall_acc = rgb565(242, 222, 184);
        T.stand_dk = rgb565(72, 58, 54);
        T.stand_md = rgb565(112, 92, 82);
        T.stand_hi = rgb565(146, 122, 110);
        T.wood_dk  = rgb565(112, 62, 32);
        T.wood_hi  = rgb565(186, 116, 62);
        T.glow     = rgb565(255, 232, 178);
        T.sun_beam = rgb565(255, 224, 178);
        T.shad_dk  = rgb565(106, 42, 22);
        T.shad_md  = rgb565(130, 54, 28);
        T.shad_apr = rgb565(84, 34, 20);
    } else {
        /* TOKYO NEON NIGHT — Electric Floodlights & Championship Hardcourt */
        for (int i = 0; i < 16; i++)
            T.sky[i] = lerp565(10, 14, 38, 46, 34, 98, i, 15);
        T.apron_dk = rgb565(12, 58, 62);
        T.apron_md = rgb565(18, 84, 86);
        T.apron_hi = rgb565(26, 110, 112);
        T.crt_dk   = rgb565(24, 68, 146);
        T.crt_md   = rgb565(36, 92, 182);
        T.crt_hi   = rgb565(52, 118, 212);
        T.crt_sun  = rgb565(86, 164, 246);
        T.crt_ray  = rgb565(68, 142, 234);
        T.wall_dk  = rgb565(18, 22, 48);
        T.wall_md  = rgb565(34, 42, 82);
        T.wall_acc = rgb565(64, 236, 255);
        T.stand_dk = rgb565(24, 28, 52);
        T.stand_md = rgb565(46, 52, 86);
        T.stand_hi = rgb565(76, 86, 128);
        T.wood_dk  = rgb565(52, 62, 84);
        T.wood_hi  = rgb565(124, 142, 176);
        T.glow     = rgb565(214, 248, 255);
        T.sun_beam = rgb565(126, 212, 255);
        T.shad_dk  = rgb565(12, 36, 90);
        T.shad_md  = rgb565(20, 54, 120);
        T.shad_apr = rgb565(8, 38, 42);
    }
}

void draw_prepare(void)
{
    if (A.shake_t > 0.0f) {
        int amp = (int)ceilf(A.shake_t * 24.0f);
        if (amp > 6) amp = 6;
        F.shx = ((int)(A.t * 127.0f) & 1 ? amp : -amp);
        F.shy = ((int)(A.t * 193.0f) & 1 ? amp : -amp);
    } else {
        F.shx = F.shy = 0;
    }
    F.blink = (((int)(A.t * 4.0f)) & 1) != 0;

    for (int i = 0; i < 2; i++) {
        ac_project(A.p[i].x, A.p[i].y, 0.0f, &F.p_sx[i], &F.p_sy[i], &F.p_sc[i]);
    }
    ac_project(A.ball.x, A.ball.y, A.ball.z, &F.b_sx, &F.b_sy, &F.b_sc);
    ac_project(A.ball.x, A.ball.y, 0.0f,     &F.b_gsx, &F.b_gsy, NULL);
    if (A.ball.land_valid) {
        ac_project(A.ball.land_x, A.ball.land_y, 0.0f, &F.l_sx, &F.l_sy, &F.l_sc);
    }
    ac_project(-1.16f, 0.0f, 0.0f, &F.net_x0, &F.net_y, NULL);
    ac_project( 1.16f, 0.0f, 0.0f, &F.net_x1, NULL, NULL);

    F.n_trail = 0;
    if (A.ball.active && A.ph == PH_RALLY) {
        for (int k = 0; k < MAX_TRAIL; k++) {
            int idx = (A.trail_head + k) % MAX_TRAIL;
            if (A.trail[idx].life <= 0.0f) continue;
            float sx, sy, sc;
            ac_project(A.trail[idx].x, A.trail[idx].y, A.trail[idx].z, &sx, &sy, &sc);
            float frac = A.trail[idx].max_life > 0.01f ? (A.trail[idx].life / A.trail[idx].max_life) : 0.0f;
            F.tr_x[F.n_trail]   = (int)roundf(sx) + F.shx;
            F.tr_y[F.n_trail]   = (int)roundf(sy) + F.shy;
            F.tr_r[F.n_trail]   = maxi(2, (int)roundf(8.5f * sc * frac));
            F.tr_col[F.n_trail] = col_from_id(A.trail[idx].col);
            F.n_trail++;
        }
    }
}

/* --- Blazing-Fast Crisp Hard-Edge Retro Pixel-Art Primitives (Zero AA Blur, 60 FPS!) --- */

static inline void px_set(const band_t *B, int x, int y, uint16_t c)
{
    if (y < B->y0 || y >= B->y1) return;
    if (x < (int)ac_xa[y] || x >= (int)ac_xb[y]) return;
    B->px[(y - B->y0) * LW + x] = c;
}

static inline void hspan(const band_t *B, int y, int x0, int x1, uint16_t c)
{
    if (y < B->y0 || y >= B->y1) return;
    int xa = (int)ac_xa[y], xb = (int)ac_xb[y];
    if (x0 < xa) x0 = xa;
    if (x1 > xb) x1 = xb;
    if (x0 >= x1) return;
    uint16_t *row = B->px + (y - B->y0) * LW;
    for (int x = x0; x < x1; x++) row[x] = c;
}

static inline void hspan_dither(const band_t *B, int y, int x0, int x1, uint16_t c)
{
    if (y < B->y0 || y >= B->y1) return;
    int xa = (int)ac_xa[y], xb = (int)ac_xb[y];
    if (x0 < xa) x0 = xa;
    if (x1 > xb) x1 = xb;
    if (x0 >= x1) return;
    uint16_t *row = B->px + (y - B->y0) * LW;
    int x = x0;
    if (((x ^ y) & 1) != 0) x++;
    for (; x < x1; x += 2) row[x] = c;
}

static void fill_rect(const band_t *B, int x, int y, int w, int h, uint16_t c)
{
    int y0 = maxi(y, B->y0);
    int y1 = mini(y + h, B->y1);
    for (int py = y0; py < y1; py++) hspan(B, py, x, x + w, c);
}

static void fill_rect_dither(const band_t *B, int x, int y, int w, int h, uint16_t c)
{
    int y0 = maxi(y, B->y0);
    int y1 = mini(y + h, B->y1);
    for (int py = y0; py < y1; py++) hspan_dither(B, py, x, x + w, c);
}

static void stroke_rect2(const band_t *B, int x, int y, int w, int h, uint16_t c)
{
    if (y + h <= B->y0 || y >= B->y1) return;
    fill_rect(B, x, y, w, 2, c);
    fill_rect(B, x, y + h - 2, w, 2, c);
    fill_rect(B, x, y, 2, h, c);
    fill_rect(B, x + w - 2, y, 2, h, c);
}

/* Stepped Retro Pixel Circle (fast integer span, hard crisp pixel edges!) */
static void fill_circle(const band_t *B, int cx, int cy, int r, uint16_t c)
{
    if (r <= 0) { px_set(B, cx, cy, c); return; }
    int y0 = maxi(cy - r, B->y0);
    int y1 = mini(cy + r + 1, B->y1);
    if (y0 >= y1) return;
    int r2 = r * r;
    for (int y = y0; y < y1; y++) {
        int dy = y - cy;
        int rem = r2 - dy * dy;
        if (rem < 0) continue;
        int dx = (int)floorf(sqrtf((float)rem));
        hspan(B, y, cx - dx, cx + dx + 1, c);
    }
}

static void fill_circle_dither(const band_t *B, int cx, int cy, int r, uint16_t c)
{
    if (r <= 0) return;
    int y0 = maxi(cy - r, B->y0);
    int y1 = mini(cy + r + 1, B->y1);
    if (y0 >= y1) return;
    int r2 = r * r;
    for (int y = y0; y < y1; y++) {
        int dy = y - cy;
        int rem = r2 - dy * dy;
        if (rem < 0) continue;
        int dx = (int)floorf(sqrtf((float)rem));
        hspan_dither(B, y, cx - dx, cx + dx + 1, c);
    }
}

static void stroke_circle(const band_t *B, int cx, int cy, int r, int th, uint16_t c)
{
    if (r <= 0) return;
    int ro = r + th / 2;
    int ri = maxi(0, r - (th + 1) / 2);
    int y0 = maxi(cy - ro, B->y0);
    int y1 = mini(cy + ro + 1, B->y1);
    if (y0 >= y1) return;
    int ro2 = ro * ro, ri2 = ri * ri;
    for (int y = y0; y < y1; y++) {
        int dy = y - cy;
        int dy2 = dy * dy;
        if (dy2 > ro2) continue;
        int dxo = (int)floorf(sqrtf((float)(ro2 - dy2)));
        if (dy2 < ri2) {
            int dxi = (int)ceilf(sqrtf((float)(ri2 - dy2)));
            hspan(B, y, cx - dxo, cx - dxi + 1, c);
            hspan(B, y, cx + dxi, cx + dxo + 1, c);
        } else {
            hspan(B, y, cx - dxo, cx + dxo + 1, c);
        }
    }
}

static void fill_ellipse(const band_t *B, int cx, int cy, int rx, int ry, uint16_t c, bool dither)
{
    if (rx <= 0 || ry <= 0) return;
    int y0 = maxi(cy - ry, B->y0);
    int y1 = mini(cy + ry + 1, B->y1);
    if (y0 >= y1) return;
    float inv_ry2 = 1.0f / (float)(ry * ry);
    for (int y = y0; y < y1; y++) {
        float dy = (float)(y - cy);
        float t = 1.0f - dy * dy * inv_ry2;
        if (t < 0.0f) continue;
        int dx = (int)floorf((float)rx * sqrtf(t));
        if (dither) hspan_dither(B, y, cx - dx, cx + dx + 1, c);
        else hspan(B, y, cx - dx, cx + dx + 1, c);
    }
}

static void stroke_ellipse(const band_t *B, int cx, int cy, int rx, int ry, int th, uint16_t c)
{
    if (rx <= 1 || ry <= 1) return;
    int rox = rx + th / 2, roy = ry + th / 2;
    int rix = maxi(0, rx - (th + 1) / 2), riy = maxi(0, ry - (th + 1) / 2);
    int y0 = maxi(cy - roy, B->y0);
    int y1 = mini(cy + roy + 1, B->y1);
    if (y0 >= y1) return;
    float inv_roy2 = 1.0f / (float)(roy * roy);
    float inv_riy2 = riy > 0 ? 1.0f / (float)(riy * riy) : 1.0f;
    for (int y = y0; y < y1; y++) {
        float dy = (float)(y - cy);
        float to = 1.0f - dy * dy * inv_roy2;
        if (to < 0.0f) continue;
        int dxo = (int)floorf((float)rox * sqrtf(to));
        if (riy > 0 && fabsf(dy) < (float)riy) {
            float ti = 1.0f - dy * dy * inv_riy2;
            int dxi = (ti > 0.0f) ? (int)ceilf((float)rix * sqrtf(ti)) : 0;
            hspan(B, y, cx - dxo, cx - dxi + 1, c);
            hspan(B, y, cx + dxi, cx + dxo + 1, c);
        } else {
            hspan(B, y, cx - dxo, cx + dxo + 1, c);
        }
    }
}

/* Crisp Hard-Edged Perspective Line (exact scanline rasterizer, sharp chalk pixels!) */
static void draw_persp_line(const band_t *B, float x0, float y0, float x1, float y1,
                            float w0, float w1, uint16_t c)
{
    if (y1 < y0) {
        float tx = x0; x0 = x1; x1 = tx;
        float ty = y0; y0 = y1; y1 = ty;
        float tw = w0; w0 = w1; w1 = tw;
    }
    int py0 = maxi((int)floorf(y0), B->y0);
    int py1 = mini((int)ceilf(y1) + 1, B->y1);
    if (py0 >= py1) return;
    float dy = fmaxf(1.0f, y1 - y0);
    for (int y = py0; y < py1; y++) {
        float t = clampf(((float)y - y0) / dy, 0.0f, 1.0f);
        float cx = x0 + (x1 - x0) * t;
        float hw = 0.5f * (w0 + (w1 - w0) * t);
        int ix0 = (int)roundf(cx - hw);
        int ix1 = (int)roundf(cx + hw);
        if (ix1 <= ix0) ix1 = ix0 + 1;
        hspan(B, y, ix0, ix1, c);
    }
}

static void draw_pixel_line(const band_t *B, int x0, int y0, int x1, int y1, int sz, uint16_t c)
{
    if (maxi(y0, y1) + sz < B->y0 || mini(y0, y1) - sz >= B->y1) return;
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int off = sz / 2;
    for (;;) {
        if (sz <= 1) px_set(B, x0, y0, c);
        else fill_rect(B, x0 - off, y0 - off, sz, sz, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* --- Crisp Retro 5x7 Pixel Font Helpers --- */

static int text_w(const char *s, int sc)
{
    int n = (int)strlen(s);
    return n > 0 ? n * PIXFONT_ADV * sc - sc : 0;
}

static void draw_text(const band_t *B, int x, int y, const char *s, uint16_t c, int sc)
{
    if (!s || !*s) return;
    int h = PIXFONT_H * sc;
    if (y + h <= B->y0 || y >= B->y1) return;
    for (; *s; s++, x += PIXFONT_ADV * sc) {
        int ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t *g = pixfont[ch - 32];
        for (int r = 0; r < PIXFONT_H; r++) {
            uint8_t bits = g[r];
            if (!bits) continue;
            int ry0 = y + r * sc;
            if (ry0 + sc <= B->y0 || ry0 >= B->y1) continue;
            for (int col = 0; col < PIXFONT_W; col++) {
                if (bits & (1u << (4 - col))) {
                    if (sc == 1) px_set(B, x + col, ry0, c);
                    else fill_rect(B, x + col * sc, ry0, sc, sc, c);
                }
            }
        }
    }
}

static void draw_text_c(const band_t *B, int cx, int y, const char *s, uint16_t c, int sc)
{
    draw_text(B, cx - text_w(s, sc) / 2, y, s, c, sc);
}

static void draw_text_shadow_c(const band_t *B, int cx, int y, const char *s, uint16_t c, uint16_t sh, int sc)
{
    int x = cx - text_w(s, sc) / 2;
    int off = sc >= 3 ? 2 : 2;
    draw_text(B, x + off, y + off, s, sh, sc);
    draw_text(B, x, y, s, c, sc);
}

/* Authentic 16-Bit Beveled Retro Arcade Button (crisp notched pixel corners + bevel + drop shadow!) */
static void draw_btn(const band_t *B, int x, int y, int w, int h,
                     uint16_t bg, uint16_t hi, uint16_t bd, const char *lbl, uint16_t tc)
{
    if (y + h + 4 <= B->y0 || y - 2 >= B->y1) return;
    /* Crisp dark pixel drop shadow */
    fill_rect(B, x + 2, y + h, w - 2, 4, K.ink);
    /* Body & top bright arcade bevel strip */
    fill_rect(B, x + 2, y + 2, w - 4, h - 4, bg);
    fill_rect(B, x + 4, y + 4, w - 8, 6, hi);
    /* Crisp 2px notched retro pixel border */
    fill_rect(B, x + 4, y, w - 8, 2, bd);
    fill_rect(B, x + 4, y + h - 2, w - 8, 2, bd);
    fill_rect(B, x, y + 4, 2, h - 8, bd);
    fill_rect(B, x + w - 2, y + 4, 2, h - 8, bd);
    /* Notched 2x2 corner pixels */
    fill_rect(B, x + 2, y + 2, 2, 2, bd);
    fill_rect(B, x + w - 4, y + 2, 2, 2, bd);
    fill_rect(B, x + 2, y + h - 4, 2, 2, bd);
    fill_rect(B, x + w - 4, y + h - 4, 2, 2, bd);
    draw_text_shadow_c(B, x + w / 2, y + (h - PIXFONT_H * 2) / 2, lbl, tc, K.ink, 2);
}

/* --- 16-Bit Retro Pixel-Art Stadium Backdrop (Dithered Sky, Pixel Clouds/Towers, Crowd, Wall) --- */

static void draw_stadium_backdrop(const band_t *B)
{
    int sx_sh = F.shx, sy_sh = F.shy;
    int wall_top = 150 + sy_sh;
    int wall_bot = 174 + sy_sh;
    if (B->y0 >= wall_bot + 4) return;

    /* 1. Classic 16-Step Dithered Retro Sky Gradient (y = 0 .. 108) */
    int sky_y0 = maxi(0, B->y0);
    int sky_y1 = mini(108 + sy_sh, B->y1);
    for (int y = sky_y0; y < sky_y1; y++) {
        int ly = y - sy_sh;
        if (ly < 0) ly = 0;
        int pos = (ly * 15 * 4) / 108;
        int idx = pos >> 2;
        int sub = pos & 3;
        if (idx > 14) { idx = 14; sub = 3; }
        hspan(B, y, ac_xa[y], ac_xb[y], T.sky[idx]);
        if (sub == 2) {
            hspan_dither(B, y, ac_xa[y], ac_xb[y], T.sky[idx + 1]);
        } else if (sub == 3) {
            hspan(B, y, ac_xa[y], ac_xb[y], T.sky[idx + 1]);
        }
    }

    /* 2. Retro Pixel Atmosphere: Stepped Sun & Pixel Clouds OR Neon Tokyo Skyline & Floodlights */
    if (B->y0 < 116 + sy_sh) {
        if (A.court == COURT_NIGHT) {
            static const uint16_t SX[14] = {104, 134, 168, 294, 326, 358, 118, 310, 82, 380, 272, 152, 344, 232};
            static const uint16_t SY[14] = {46,   32,  52,  46,  38,  54,  74,  72, 82,  80,  62,  82,  76,  16};
            for (int i = 0; i < 14; i++) {
                uint16_t col = (((int)(A.t * 3.0f) + i) & 3) == 0 ? K.white : K.cyan;
                int x = SX[i] + sx_sh, y = SY[i] + sy_sh;
                fill_rect(B, x - 1, y - 1, 2, 2, col);
                if (col == K.white) {
                    fill_rect(B, x - 3, y - 1, 6, 2, K.cyan);
                    fill_rect(B, x - 1, y - 3, 2, 6, K.cyan);
                }
            }
            fill_rect(B, 56 + sx_sh,  60 + sy_sh, 32, 52, T.wall_dk);
            fill_rect(B, 92 + sx_sh,  48 + sy_sh, 28, 64, T.stand_dk);
            fill_rect(B, 124 + sx_sh, 66 + sy_sh, 24, 46, T.wall_dk);
            fill_rect(B, 316 + sx_sh, 64 + sy_sh, 26, 48, T.wall_dk);
            fill_rect(B, 346 + sx_sh, 50 + sy_sh, 30, 62, T.stand_dk);
            fill_rect(B, 380 + sx_sh, 62 + sy_sh, 32, 50, T.wall_dk);
            for (int wy = 66; wy < 104; wy += 8) {
                fill_rect(B, 64 + sx_sh,  wy + sy_sh, 4, 4, K.cyan);
                fill_rect(B, 76 + sx_sh,  wy + sy_sh, 4, 4, K.viol_hi);
                fill_rect(B, 100 + sx_sh, wy - 6 + sy_sh, 4, 4, K.gold);
                fill_rect(B, 354 + sx_sh, wy - 4 + sy_sh, 4, 4, K.cyan);
                fill_rect(B, 366 + sx_sh, wy - 4 + sy_sh, 4, 4, K.viol_hi);
                fill_rect(B, 390 + sx_sh, wy + sy_sh, 4, 4, K.gold);
            }
            int lx[2] = {104 + sx_sh, 360 + sx_sh};
            for (int i = 0; i < 2; i++) {
                fill_rect(B, lx[i] - 3, 50 + sy_sh, 6, 62, K.steel);
                fill_rect(B, lx[i] - 1, 50 + sy_sh, 2, 62, K.silver);
                fill_circle_dither(B, lx[i], 46 + sy_sh, 18, T.glow);
                fill_rect(B, lx[i] - 14, 40 + sy_sh, 28, 12, K.ink);
                fill_rect(B, lx[i] - 12, 42 + sy_sh, 24, 8,  K.slate_dk);
                fill_rect(B, lx[i] - 10, 44 + sy_sh, 20, 4,  K.white);
            }
        } else {
            int sunx = (A.court == COURT_CLAY ? 352 : 362) + sx_sh;
            int suny = (A.court == COURT_CLAY ? 62  : 56)  + sy_sh;
            fill_circle_dither(B, sunx, suny, 22, T.glow);
            fill_circle(B, sunx, suny, 14, T.glow);
            fill_circle(B, sunx, suny, 9,  K.white);

            int drift = ((int)(A.t * 6.0f)) % 360;
            int cx0 = 56 + (drift % 340);
            int cx1 = 56 + ((drift + 188) % 340);
            fill_rect(B, cx0 - 22, 74 + sy_sh, 44, 6, T.glow);
            fill_rect(B, cx0 - 26, 70 + sy_sh, 52, 6, K.white);
            fill_rect(B, cx0 - 14, 64 + sy_sh, 30, 8, K.white);

            fill_rect(B, cx1 - 18, 90 + sy_sh, 36, 5, T.glow);
            fill_rect(B, cx1 - 22, 86 + sy_sh, 44, 5, K.white);
            fill_rect(B, cx1 - 12, 81 + sy_sh, 22, 6, K.white);
        }
    }

    /* 3. Retro Tiered Stadium Grandstands & Fluttering Pixel Flags (y = 106 .. 152) */
    int st_y0 = 106 + sy_sh;
    if (B->y1 > st_y0 - 18 && B->y0 < wall_top + 4) {
        static const uint16_t FX[4] = {80, 142, 320, 382};
        uint16_t fc[4] = {K.red, K.gold, K.green, K.orange};
        int wave = ((int)(A.t * 6.0f)) & 1 ? 2 : 0;
        for (int i = 0; i < 4; i++) {
            int fx = FX[i] + sx_sh;
            fill_rect(B, fx, st_y0 - 14, 2, 14, K.silver);
            fill_rect(B, fx + 2, st_y0 - 14 + wave, 9, 5, fc[i]);
            fill_rect(B, fx + 9, st_y0 - 12 - wave, 5, 5, fc[i]);
        }

        fill_rect(B, 18 + sx_sh, st_y0, 428, 46, T.stand_dk);
        for (int r = 0; r < 3; r++) {
            int ty = st_y0 + 2 + r * 14;
            fill_rect(B, 20 + sx_sh, ty, 424, 2, T.stand_hi);
            fill_rect(B, 20 + sx_sh, ty + 2, 424, 4, T.stand_md);
        }

        uint16_t shirts[8] = {K.white, K.red, K.gold, K.azure, K.coral, K.green, K.orange, K.cream};
        uint16_t skins[2]  = {rgb565(242, 186, 144), rgb565(174, 114, 78)};
        int cheer_phase = (A.crowd_cheer_t > 0.0f) ? (int)(A.t * 14.0f) : (int)(A.t * 2.5f);
        for (int row = 0; row < 3; row++) {
            int cy = st_y0 + 4 + row * 14;
            if (cy + 12 <= B->y0 || cy - 6 >= B->y1) continue;
            for (int px = 32; px < 434; px += 12) {
                uint32_t h = (uint32_t)(px * 37 + row * 97);
                if ((h & 7u) == 0) continue;
                int hop = 0;
                bool cheering = false;
                if (A.crowd_cheer_t > 0.0f) {
                    cheering = (((cheer_phase + (int)(h & 3u)) & 1) != 0);
                    hop = cheering ? -4 : 0;
                } else if (((cheer_phase + (int)(h & 7u)) & 7) == 0) {
                    hop = -2;
                }
                int sx = px + sx_sh;
                uint16_t skin = skins[(h >> 3) & 1u];
                uint16_t shirt = shirts[(h >> 4) & 7u];
                fill_rect(B, sx - 2, cy + hop, 4, 4, skin);
                fill_rect(B, sx - 4, cy + 4 + hop, 8, 5, shirt);
                if (cheering) {
                    fill_rect(B, sx - 6, cy + 1 + hop, 2, 4, skin);
                    fill_rect(B, sx + 4, cy + 1 + hop, 2, 4, skin);
                }
            }
        }
    }

    /* 4. Crisp Retro Beveled Stadium Back Wall & Championship Boards (y = 154 .. 178) */
    if (B->y1 > wall_top - 2 && B->y0 < wall_bot + 2) {
        fill_rect(B, 10 + sx_sh, wall_top, 444, 24, T.wall_md);
        fill_rect(B, 10 + sx_sh, wall_top, 444, 3,  T.wall_acc);
        fill_rect(B, 10 + sx_sh, wall_top + 21, 444, 3, T.wall_dk);

        fill_rect(B, 166 + sx_sh, wall_top + 3, 132, 18, T.wall_dk);
        stroke_rect2(B, 166 + sx_sh, wall_top + 3, 132, 18, T.wall_acc);
        const char *wall_txt = (A.court == COURT_GRASS) ? "LONDON" :
                               (A.court == COURT_CLAY)  ? "PARIS"  : "TOKYO";
        draw_text_shadow_c(B, LC + sx_sh, wall_top + 5, wall_txt, T.wall_acc, K.ink, 2);

        fill_rect(B, 56 + sx_sh,  wall_top + 6, 86, 12, T.wall_dk);
        fill_rect(B, 64 + sx_sh,  wall_top + 10, 70, 4,  K.gold);
        fill_rect(B, 322 + sx_sh, wall_top + 6, 86, 12, T.wall_dk);
        fill_rect(B, 330 + sx_sh, wall_top + 10, 70, 4,  K.cyan);
    }
}

/* --- Crisp High-Res 2D-HD Retro Perspective Court, Dithered Sunbeams & Sharp Chalk Lines --- */

static void draw_perspective_court(const band_t *B)
{
    int sy_sh = F.shy;
    int sx_sh = F.shx;
    int court_top = 174 + sy_sh;
    int y0 = maxi(court_top, B->y0);
    int y1 = mini(LH, B->y1);
    int sy_far_i  = (int)roundf(F.sy_far);
    int sy_near_i = (int)roundf(F.sy_near);

    for (int y = y0; y < y1; y++) {
        int ly = y - sy_sh;
        if (ly < 174) ly = 174;
        if (ly >= LH) ly = LH - 1;
        int xa = (int)ac_xa[y], xb = (int)ac_xb[y];
        if (xa >= xb) continue;

        float wy = F.row_wy[ly];
        int cx0 = F.row_court_x0[ly] + sx_sh;
        int cx1 = F.row_court_x1[ly] + sx_sh;

        /* Outer apron retro shading */
        uint16_t apron_col = (ly < 200) ? T.apron_dk : ((ly > 368) ? T.apron_hi : T.apron_md);
        hspan(B, y, xa, xb, apron_col);

        /* Dithered contact shadow along stadium back wall */
        if (ly < 181) hspan_dither(B, y, xa, xb, T.shad_apr);

        /* Inside court trapezoid (wy in [-1.0 .. +1.0]) */
        if (ly >= sy_far_i && ly <= sy_near_i) {
            int stripe = (int)floorf((wy + 1.0f) * 5.0f);
            uint16_t base_col;
            if (A.court == COURT_GRASS) {
                base_col = (stripe & 1) ? T.crt_hi : T.crt_md;
                if (ly < 202) base_col = (stripe & 1) ? T.crt_md : T.crt_dk;
            } else if (A.court == COURT_CLAY) {
                base_col = (ly < 202) ? T.crt_dk : ((stripe & 1) ? T.crt_md : T.crt_hi);
            } else {
                base_col = (ly < 202) ? T.crt_dk : ((ly > 318) ? T.crt_hi : T.crt_md);
            }

            int ix0 = maxi(cx0, xa);
            int ix1 = mini(cx1 + 1, xb);
            if (ix0 < ix1) {
                hspan(B, y, ix0, ix1, base_col);
                uint16_t *row = B->px + (y - B->y0) * LW;

                /* Classic 2D-HD Retro Pixel-Dithered Diagonal Sunbeam Ray! */
                int ray_c = 310 - (ly - sy_far_i) * 3 / 4 + sx_sh;
                int ray_w = 42 + (ly - sy_far_i) / 4;
                int rx0 = maxi(ix0, ray_c - ray_w);
                int rx1 = mini(ix1, ray_c + ray_w);
                if (rx0 < rx1) {
                    int p = ((rx0 + y) & 3);
                    for (int px = rx0; px < rx1; px++) {
                        if (p == 0) row[px] = T.crt_ray;
                        p = (p + 1) & 3;
                    }
                }

                if (A.court == COURT_CLAY) {
                    for (int px = ix0; px < ix1; px += 4) {
                        if (((px * 7 + ly * 13) & 15) == 0) row[px] = T.crt_sun;
                    }
                } else if (A.court == COURT_GRASS) {
                    int mid = LC + sx_sh;
                    if (mid >= ix0 && mid < ix1 && ((ly >> 1) & 1)) row[mid] = T.crt_dk;
                }
            }
        }
    }

    /* Razor-Sharp Retro White Perspective Chalk Court Lines! */
    float fl_x0 = (float)(F.row_court_x0[sy_far_i]  + sx_sh);
    float fl_x1 = (float)(F.row_court_x1[sy_far_i]  + sx_sh);
    float nl_x0 = (float)(F.row_court_x0[sy_near_i] + sx_sh);
    float nl_x1 = (float)(F.row_court_x1[sy_near_i] + sx_sh);
    float fs_x0 = (float)(F.row_sing_x0[sy_far_i]   + sx_sh);
    float fs_x1 = (float)(F.row_sing_x1[sy_far_i]   + sx_sh);
    float ns_x0 = (float)(F.row_sing_x0[sy_near_i]  + sx_sh);
    float ns_x1 = (float)(F.row_sing_x1[sy_near_i]  + sx_sh);

    fill_rect(B, (int)fl_x0, sy_far_i + sy_sh, (int)(fl_x1 - fl_x0) + 1, 2, K.white);
    fill_rect(B, (int)nl_x0, sy_near_i - 2 + sy_sh, (int)(nl_x1 - nl_x0) + 1, 2, K.cream);
    fill_rect(B, (int)nl_x0, sy_near_i + sy_sh, (int)(nl_x1 - nl_x0) + 1, 2, K.white);

    draw_persp_line(B, fl_x0, (float)(sy_far_i + sy_sh), nl_x0, (float)(sy_near_i + sy_sh), 2.0f, 3.0f, K.cream);
    draw_persp_line(B, fl_x1, (float)(sy_far_i + sy_sh), nl_x1, (float)(sy_near_i + sy_sh), 2.0f, 3.0f, K.cream);
    draw_persp_line(B, fs_x0, (float)(sy_far_i + sy_sh), ns_x0, (float)(sy_near_i + sy_sh), 2.0f, 4.0f, K.white);
    draw_persp_line(B, fs_x1, (float)(sy_far_i + sy_sh), ns_x1, (float)(sy_near_i + sy_sh), 2.0f, 4.0f, K.white);

    int y_fs = (int)roundf(F.sy_fs);
    int y_ns = (int)roundf(F.sy_ns);
    fill_rect(B, F.row_sing_x0[y_fs] + sx_sh, y_fs + sy_sh,
              F.row_sing_x1[y_fs] - F.row_sing_x0[y_fs] + 1, 2, K.white);
    fill_rect(B, F.row_sing_x0[y_ns] + sx_sh, y_ns + sy_sh,
              F.row_sing_x1[y_ns] - F.row_sing_x0[y_ns] + 1, 3, K.white);

    draw_persp_line(B, (float)(LC + sx_sh), (float)(y_fs + sy_sh),
                       (float)(LC + sx_sh), (float)(y_ns + sy_sh), 2.0f, 3.0f, K.white);
    fill_rect(B, LC - 1 + sx_sh, sy_far_i + sy_sh, 2, 6, K.white);
    fill_rect(B, LC - 1 + sx_sh, sy_near_i - 8 + sy_sh, 4, 8, K.white);

    /* Crisp 16-Bit Pixel-Art Umpire Chair tucked cleanly on right far apron behind the 402px wide net! */
    int ux = 414 + sx_sh, uy = 174 + sy_sh;
    if (uy + 52 > B->y0 && uy - 20 < B->y1) {
        fill_ellipse(B, ux + 4, uy + 40, 14, 5, T.shad_apr, true);
        draw_pixel_line(B, ux - 8, uy + 40, ux - 4, uy + 8, 3, T.wood_dk);
        draw_pixel_line(B, ux + 10, uy + 40, ux + 6, uy + 8, 3, T.wood_dk);
        fill_rect(B, ux - 8, uy + 19, 18, 4, T.wood_hi);
        fill_rect(B, ux - 9, uy + 29, 20, 4, T.wood_hi);
        fill_rect(B, ux - 10, uy + 6, 22, 5, T.wood_hi);
        stroke_rect2(B, ux - 10, uy + 6, 22, 5, T.wood_dk);
        fill_rect(B, ux - 7, uy - 8, 16, 14, K.ink);
        fill_rect(B, ux - 5, uy - 6, 12, 12, K.card_md);
        fill_rect(B, ux - 2, uy - 6, 5, 4, K.white);
        fill_rect(B, ux - 4, uy - 15, 9, 9, K.ink);
        fill_rect(B, ux - 2, uy - 13, 5, 5, rgb565(242, 186, 144));
        fill_rect(B, ux - 5, uy - 17, 12, 3, K.white);
        fill_rect(B, ux - 7, uy - 14, 5, 2, K.cream);
    }
}

/* --- Retro Bounce Puffs & Blinking Predicted Landing Ring --- */

static void draw_ground_effects(const band_t *B)
{
    int sx_sh = F.shx, sy_sh = F.shy;

    for (int i = 0; i < MAX_PUFFS; i++) {
        if (A.puffs[i].life <= 0.0f) continue;
        float sx, sy, sc;
        ac_project(A.puffs[i].x, A.puffs[i].y, 0.0f, &sx, &sy, &sc);
        float prog = 1.0f - A.puffs[i].life / 0.44f;
        int rx = maxi(3, (int)((6.0f + prog * 18.0f) * sc));
        int ry = maxi(2, rx * 2 / 5);
        uint16_t pcol = col_from_id(A.puffs[i].col);
        stroke_ellipse(B, (int)sx + sx_sh, (int)sy + sy_sh, rx, ry, 2, pcol);
        if (prog < 0.45f) {
            fill_ellipse(B, (int)sx + sx_sh, (int)sy + sy_sh, maxi(2, rx / 2), maxi(1, ry / 2), pcol, true);
        }
    }

    /* Crisp retro blinking predicted landing target ring */
    if (A.st == ST_PLAY && A.ph == PH_RALLY && A.ball.active && A.ball.land_valid) {
        int lx = (int)roundf(F.l_sx) + sx_sh;
        int ly = (int)roundf(F.l_sy) + sy_sh;
        int rx = maxi(8, (int)roundf(16.0f * F.l_sc));
        int ry = maxi(3, rx * 2 / 5);
        uint16_t rcol = (A.ball.shot_kind == SHOT_SMASH) ? K.orange :
                        (A.ball.land_y > 0.0f ? K.gold : K.cyan);
        stroke_ellipse(B, lx, ly + 2, rx, ry, 2, K.ink);
        stroke_ellipse(B, lx, ly, rx, ry, 2, rcol);
        if (F.blink && A.ball.land_y > 0.0f) {
            fill_rect(B, lx - 4, ly - 1, 8, 2, rcol);
            fill_rect(B, lx - 1, ly - 3, 2, 6, K.white);
        }
    }
}

/* --- Crisp 16-Bit Retro Translucent Mesh Net (y = 257 .. 289) --- */

static void draw_tennis_net(const band_t *B)
{
    int ny = (int)roundf(F.net_y) + F.shy;
    int nh = 32;
    int ny_top = ny - nh;
    if (ny + 10 < B->y0 || ny_top - 10 >= B->y1) return;

    int x0 = (int)roundf(F.net_x0) + F.shx;
    int x1 = (int)roundf(F.net_x1) + F.shx;
    int rip = (A.net_rip_t > 0.0f) ? (int)(sinf(A.t * 48.0f) * A.net_rip_t * 6.0f) : 0;

    /* Classic retro checkerboard dithered ground shadow below the net */
    fill_rect_dither(B, x0 + 2, ny + 1, x1 - x0 - 4, 6, T.shad_md);

    /* Crisp open 16-bit crisscross mesh (court & far player show cleanly through open squares!) */
    int y0 = maxi(ny_top + 4, B->y0);
    int y1 = mini(ny + 1, B->y1);
    for (int y = y0; y < y1; y++) {
        int xa = maxi(x0 + 2, (int)ac_xa[y]);
        int xb = mini(x1 - 1, (int)ac_xb[y]);
        if (xa >= xb) continue;
        uint16_t *row = B->px + (y - B->y0) * LW;
        bool horiz = ((y - ny_top) % 5) == 0;
        int vm = ((xa + rip) % 6 + 6) % 6;
        if (horiz) {
            for (int x = xa; x < xb; x++) {
                row[x] = (vm == 0) ? K.net_hi : K.net_dk;
                if (++vm == 6) vm = 0;
            }
        } else {
            for (int x = xa; x < xb; x++) {
                if (vm == 0) row[x] = K.net_dk;
                if (++vm == 6) vm = 0;
            }
        }
    }

    /* Center canvas anchor strap */
    fill_rect(B, LC + F.shx - 2, ny_top + 2, 4, nh - 1, K.cream);
    fill_rect(B, LC + F.shx - 1, ny_top + 2, 2, nh - 1, K.white);

    /* Crisp Stepped White Canvas Top Net Tape (with catenary sag & hit ripple!) */
    for (int x = x0; x <= x1; x++) {
        float u = (float)(x - LC - F.shx) / (float)maxi(1, (x1 - x0) / 2);
        int sag = (int)((1.0f - u * u) * 3.0f);
        int dy_rip = (A.net_rip_t > 0.0f) ? (int)(sinf((float)x * 0.14f + A.t * 38.0f) * A.net_rip_t * 4.5f) : 0;
        int ty = ny_top + sag + dy_rip;
        px_set(B, x, ty - 1, K.ink);
        px_set(B, x, ty,     K.white);
        px_set(B, x, ty + 1, K.white);
        px_set(B, x, ty + 2, K.cream);
        px_set(B, x, ty + 3, K.ink);
    }

    /* Crisp Beveled Metallic Pixel Net Posts with Gold Caps */
    int post_x[2] = {x0 - 2, x1 + 2};
    for (int i = 0; i < 2; i++) {
        fill_rect(B, post_x[i] - 3, ny_top - 2, 6, nh + 5, K.ink);
        fill_rect(B, post_x[i] - 2, ny_top - 1, 4, nh + 3, K.slate);
        fill_rect(B, post_x[i] - 1, ny_top - 1, 2, nh + 3, K.silver);
        fill_rect(B, post_x[i] - 4, ny_top - 6, 8, 5, K.ink);
        fill_rect(B, post_x[i] - 3, ny_top - 5, 6, 3, K.gold);
        fill_rect(B, post_x[i] - 2, ny_top - 5, 2, 2, K.ball_hi);
    }
}

/* --- Crisp Nearest-Neighbor 16-Bit Pixel-Art Pro Athlete & Pixel Racket Blitter --- */

static inline uint16_t map_spr_ch(char ch, const pro_style_t *st, bool *opaque)
{
    *opaque = true;
    switch (ch) {
    case 'K': return K.ink;
    case '1': return st->skin_dk;
    case '2': return st->skin_md;
    case '3': return st->skin_hi;
    case 'h': return st->hair_dk;
    case 'H': return st->hair_hi;
    case 'b': return st->band_md;
    case 'B': return st->band_hi;
    case 's': return st->shirt_dk;
    case 'S': return st->shirt_md;
    case 'W': return st->shirt_hi;
    case 't': return st->trim;
    case 'p': return st->shorts_dk;
    case 'P': return st->shorts_md;
    case 'w': return K.white;
    case 'g': return K.slate;
    case 'e': return K.ink;
    case 'E': return K.white;
    default:  *opaque = false; return 0;
    }
}

static void draw_pixel_racket(const band_t *B, int hx, int hy, float sw_ang, int side,
                              float psize, float rlen_mul, float rps_mul, uint16_t band_col, float swing_t, uint8_t swing_kind)
{
    int ps = maxi(2, (int)roundf(psize));
    float dir_x = sinf(sw_ang);
    float dir_y = -cosf(sw_ang);
    int rlen = (int)roundf(rlen_mul * psize);
    int head_x = hx + (int)roundf(dir_x * (float)rlen);
    int head_y = hy + (int)roundf(dir_y * (float)rlen);
    float rps = psize * rps_mul;
    int rw = (int)roundf((float)RKT_W * rps);
    int rh = (int)roundf((float)RKT_H * rps);

    /* Classic 16-Bit Stepped Retro Swing Swoosh Trail (trails behind inward strike sweep!) */
    if (swing_t > 0.03f) {
        uint16_t swc = (swing_kind == SHOT_SMASH) ? K.orange :
                       (swing_kind == SHOT_TOPSPIN ? K.gold :
                       (swing_kind == SHOT_LOB ? K.cyan : K.white));
        for (int k = 1; k <= 4; k++) {
            float a2 = sw_ang + (float)side * (float)k * 0.26f;
            int sx2 = hx + (int)roundf(sinf(a2) * (float)(rlen + ps));
            int sy2 = hy - (int)roundf(cosf(a2) * (float)(rlen + ps));
            int sr = maxi(2, (int)roundf((2.8f - 0.48f * (float)k) * psize));
            if (k >= 3) fill_circle_dither(B, sx2, sy2, sr, swc);
            else fill_circle(B, sx2, sy2, sr, k == 1 ? K.white : swc);
        }
    }

    /* Crisp pixel-art handle plugging solidly into the racket throat (zero gap at any scale!) */
    float throat_dist = fmaxf((float)rlen * 0.40f, (float)rlen - 0.44f * (float)rh);
    int tx = hx + (int)roundf(dir_x * throat_dist);
    int ty = hy + (int)roundf(dir_y * throat_dist);
    draw_pixel_line(B, hx, hy, tx, ty, ps + 1, K.ink);
    draw_pixel_line(B, hx, hy, tx, ty, maxi(2, ps - 2), K.silver);

    /* Blit Crisp 11x13 Pixel-Art Strung Racket Head centered at (head_x, head_y)! */
    int rx0 = head_x - rw / 2;
    int ry0 = head_y - rh / 2;
    if (ry0 + rh <= B->y0 || ry0 >= B->y1) return;

    for (int r = 0; r < RKT_H; r++) {
        int py0 = ry0 + (int)floorf((float)r * rps);
        int py1 = ry0 + (int)floorf((float)(r + 1) * rps);
        if (py1 <= B->y0 || py0 >= B->y1) continue;
        if (py1 <= py0) py1 = py0 + 1;
        const char *row_s = SPR_RACKET[r];
        for (int c = 0; c < RKT_W; c++) {
            char ch = row_s[c];
            if (ch == '.') continue;
            uint16_t col = (ch == 'K') ? K.ink : (ch == 'm' ? band_col : K.net_hi);
            int px0 = rx0 + (int)floorf((float)c * rps);
            int px1 = rx0 + (int)floorf((float)(c + 1) * rps);
            if (px1 <= px0) px1 = px0 + 1;
            fill_rect(B, px0, py0, px1 - px0, py1 - py0, col);
        }
    }
}

static void draw_pro_sprite(const band_t *B, float cx, float cy, float sc, uint8_t ch,
                            float vx, float anim, float swing_t, int8_t swing_side, uint8_t swing_kind,
                            float charge, bool is_near, bool idle_bounce)
{
    const pro_style_t *st = &PROS[ch % CHAR_COUNT];

    /* Natural Athletic 16-Bit Retro Pro Size:
     *   Near player rises heroically from bottom bezel (~226px full sprite, zero feet/socks visible),
     *   racket head sits cleanly at ball strike height (y ~ 284, strictly BELOW wide net at y = 236!)
     *   Far player stands crisply at far baseline (~80px tall, 20px clear below HUD!) */
    float psize = is_near ? ((0.90f + 0.10f * sc) * 6.65f)
                          : ((0.32f + 0.68f * sc) * 4.25f);
    int spr_w = (int)roundf((float)SPR_W * psize);
    int spr_h = (int)roundf((float)SPR_H * psize);
    int icx = (int)roundf(cx);
    int icy = (int)roundf(cy);
    if (icy + 20 < B->y0 || icy - spr_h - 140 >= B->y1) return;

    /* 1. Classic Retro Dithered Ground Contact Shadow (drawn for far/title players whose feet are visible) */
    if (!is_near) {
        int rx_sh = maxi(10, (int)roundf(9.2f * psize));
        int ry_sh = maxi(4,  (int)roundf(2.8f * psize));
        fill_ellipse(B, icx, icy + 2, rx_sh, ry_sh, T.shad_dk, true);
        if (charge >= 0.85f) {
            uint16_t acol = F.blink ? K.gold : K.orange;
            stroke_ellipse(B, icx, icy + 2, rx_sh + 6, ry_sh + 3, 2, acol);
        }
    }

    /* Select dynamic retro animation frame (idle vs 2-frame run stride!) */
    int bob = idle_bounce ? (int)(fabsf(sinf(A.t * 4.2f)) * 1.1f * psize)
                          : (int)(fabsf(sinf(anim)) * 1.3f * psize);
    int x0 = icx - spr_w / 2;
    int y0 = icy - spr_h - bob;

    /* Golden retro pixel sparks around shoulders when near player's Smash Charge is ready! */
    if (is_near && charge >= 0.85f) {
        uint16_t acol = F.blink ? K.gold : K.orange;
        int sp_y = y0 + (int)roundf(14.0f * psize);
        int sp_dx = (int)roundf(14.0f * psize);
        int dy_a = ((int)(A.t * 14.0f) & 1) ? -6 : 4;
        fill_rect(B, icx - sp_dx, sp_y + dy_a, 6, 6, acol);
        fill_rect(B, icx + sp_dx - 6, sp_y - dy_a, 6, 6, acol);
        fill_rect(B, icx - sp_dx + 6, sp_y - 18 - dy_a, 4, 4, K.ball_hi);
        fill_rect(B, icx + sp_dx - 10, sp_y - 18 + dy_a, 4, 4, K.ball_hi);
    }

    int side = (swing_side < 0) ? -1 : 1; /* +1 = Forehand (right), -1 = Backhand (left) */
    bool flip_x = (is_near && side < 0);  /* Pivot sprite cleanly between Forehand & Backhand! */

    bool moving = (fabsf(vx) > 0.12f) || (!idle_bounce && fmodf(anim, 6.28f) > 0.1f && A.ph == PH_RALLY);
    int rphase = ((int)(anim * 1.15f)) & 1;
    const char *const *sheet;
    if (is_near) {
        sheet = moving ? (rphase ? SPR_BACK_RUN_B : SPR_BACK_RUN_A) : SPR_BACK_IDLE;
    } else {
        sheet = moving ? (rphase ? SPR_FRONT_RUN_B : SPR_FRONT_RUN_A) : SPR_FRONT_IDLE;
    }

    /* Blit Hand-Crafted 24x34 16-Bit Pixel-Art Sprite (nearest-neighbor crisp blocks, flips cleanly for Backhand!)
     * For near player, suppress the default hanging arm on the racket side so the raised bent-elbow racket arm is clean! */
    for (int r = 0; r < SPR_H; r++) {
        int py0 = y0 + (int)floorf((float)r * psize);
        int py1 = y0 + (int)floorf((float)(r + 1) * psize);
        if (py1 <= B->y0 || py0 >= B->y1) continue;
        if (py1 <= py0) py1 = py0 + 1;
        const char *row_s = (st->skirt && r >= 21 && r <= 26) ? SPR_SKIRT[r - 21] : sheet[r];
        for (int c = 0; c < SPR_W; c++) {
            int sc_idx = flip_x ? (SPR_W - 1 - c) : c;
            if (is_near && r >= 14 && r <= 20 && sc_idx >= 20) continue; /* omit hanging arm on racket side */
            bool op;
            uint16_t col = map_spr_ch(row_s[sc_idx], st, &op);
            if (!op) continue;
            int px0 = x0 + (int)floorf((float)c * psize);
            int px1 = x0 + (int)floorf((float)(c + 1) * psize);
            if (px1 <= px0) px1 = px0 + 1;
            fill_rect(B, px0, py0, px1 - px0, py1 - py0, col);
        }
    }

    /* Animated 16-Bit Pixel Headband Flutter Tails & Ponytail (flips cleanly with Backhand/Forehand!) */
    int ps = maxi(2, (int)roundf(psize));
    if (is_near) {
        int flt = (((int)(A.t * 8.0f)) & 1) ? ps : 0;
        int hby = y0 + (int)roundf(5.5f * psize);
        if (!flip_x) {
            int hbx = x0 + (int)roundf(19.5f * psize);
            fill_rect(B, hbx, hby + flt / 2, ps * 3, ps, st->band_md);
            fill_rect(B, hbx + ps, hby + ps + flt, ps * 3, ps, st->band_md);
            fill_rect(B, hbx, hby + flt / 2, ps, ps / 2 + 1, st->band_hi);
        } else {
            int hbx = x0 + (int)roundf(4.5f * psize) - ps * 3;
            fill_rect(B, hbx, hby + flt / 2, ps * 3, ps, st->band_md);
            fill_rect(B, hbx - ps, hby + ps + flt, ps * 3, ps, st->band_md);
            fill_rect(B, hbx + ps * 2, hby + flt / 2, ps, ps / 2 + 1, st->band_hi);
        }

        if (st->ponytail) {
            int sw = (int)roundf(clampf(-vx * 1.4f, -2.0f, 2.0f) * psize);
            int ptx = icx - ps + sw / 2;
            int pty = y0 + (int)roundf(7.0f * psize);
            fill_rect(B, ptx - 2, pty, ps * 2 + 4, ps * 5 + 2, K.ink);
            fill_rect(B, ptx, pty + 1, ps * 2, ps * 4, st->hair_hi);
            fill_rect(B, ptx + sw / 2, pty + ps * 3, ps * 2, ps * 2, st->hair_dk);
        }
    }

    /* Dynamic Pixel-Art Tennis Racket:
     *   For near player: natural athletic shoulder/ear-height ready stance (NO flagpole arm!),
     *   Forehand (+1 on right) <-> Backhand (-1 on left), racket head cleanly in middle zone BELOW net! */
    float sw_ang;
    if (is_near) {
        if (swing_t > 0.0f) {
            float u = 1.0f - (swing_t / 0.26f);
            sw_ang = (0.95f - u * 1.95f) * (float)side; /* crisp outer-to-inward tennis stroke! */
        } else {
            sw_ang = 0.22f * (float)side; /* natural athletic ready tilt! */
        }
        int sh_x   = icx + side * (int)roundf(7.2f * psize);
        int sh_y   = y0 + (int)roundf(15.0f * psize);
        int el_x   = icx + side * (int)roundf(10.6f * psize);
        int el_y   = y0 + (int)roundf(14.0f * psize);
        int hand_x = icx + side * (int)roundf(11.0f * psize);
        int hand_y = y0 + (int)roundf(8.0f * psize);

        /* Subtle live ball-tracking reach when incoming ball enters our strike zone so racket meets ball! */
        if (A.st == ST_PLAY && A.ph == PH_RALLY && A.ball.active && A.ball.vy > 0.0f && A.ball.y > 0.25f) {
            float t_near = clampf((A.ball.y - 0.25f) / 0.55f, 0.0f, 1.0f);
            float est_hx = (float)hand_x + sinf(sw_ang) * (9.2f * psize);
            float est_hy = (float)hand_y - cosf(sw_ang) * (9.2f * psize);
            float dx_b = F.b_sx - est_hx;
            float dy_b = F.b_sy - est_hy;
            if (fabsf(dx_b) < 96.0f) {
                int rx_nudge = (int)roundf(clampf(dx_b * 0.40f, -16.0f, 16.0f) * t_near);
                int ry_nudge = (int)roundf(clampf(dy_b * 0.35f, -14.0f, 14.0f) * t_near);
                hand_x += rx_nudge;
                hand_y += ry_nudge;
                el_x   += rx_nudge / 2;
                el_y   += ry_nudge / 2;
                if (swing_t <= 0.0f) {
                    sw_ang += clampf(dx_b / 180.0f, -0.22f, 0.22f) * t_near;
                }
            }
        }

        /* Crisp 2-segment pixel upper arm + forearm + wristband + seamless shirt sleeve cap */
        draw_pixel_line(B, sh_x, sh_y, el_x, el_y, ps * 2, K.ink);
        draw_pixel_line(B, el_x, el_y, hand_x, hand_y, ps * 2, K.ink);
        draw_pixel_line(B, sh_x, sh_y, el_x, el_y, maxi(2, ps * 2 - 4), st->skin_md);
        draw_pixel_line(B, el_x, el_y, hand_x, hand_y, maxi(2, ps * 2 - 4), st->skin_hi);
        int sl_x = (side > 0) ? (icx + (int)roundf(6.2f * psize)) : (icx - (int)roundf(8.8f * psize));
        int sl_y = y0 + (int)roundf(13.6f * psize);
        fill_rect(B, sl_x, sl_y, (int)roundf(2.6f * psize), (int)roundf(3.0f * psize), st->shirt_hi);
        fill_rect(B, hand_x - ps + 1, hand_y - ps / 2, ps * 2 - 2, ps + 1, st->band_md);
        draw_pixel_racket(B, hand_x, hand_y, sw_ang, side, psize, 9.2f, 0.72f, st->band_md, swing_t, swing_kind);
    } else {
        if (swing_t > 0.0f) {
            float u = 1.0f - (swing_t / 0.26f);
            sw_ang = (1.10f - u * 2.35f) * (float)side;
        } else {
            sw_ang = 0.42f * (float)side;
        }
        int hand_x = icx + side * (int)roundf(10.2f * psize);
        int hand_y = y0 + (int)roundf(18.0f * psize);
        draw_pixel_racket(B, hand_x, hand_y, sw_ang, side, psize, 10.5f, 0.80f, st->band_md, swing_t, swing_kind);
    }
}

/* --- High-Visibility 16-Bit Retro Pixel-Art Tennis Ball, Dithered Shadow & Stepped Comet Trail --- */

static void draw_ball_shadow(const band_t *B)
{
    if (!A.ball.active) return;
    int gsx = (int)roundf(F.b_gsx) + F.shx;
    int gsy = (int)roundf(F.b_gsy) + F.shy;
    float h_atten = 1.0f / (1.0f + A.ball.z * 1.1f);
    int sh_rx = maxi(5, (int)roundf(11.5f * F.b_sc * h_atten));
    int sh_ry = maxi(2, (int)roundf(4.6f * F.b_sc * h_atten));
    /* Crisp retro solid center + dithered outer penumbra shadow! */
    fill_ellipse(B, gsx, gsy, sh_rx, sh_ry, K.ink, true);
    fill_ellipse(B, gsx, gsy, maxi(2, sh_rx * 2 / 3), maxi(1, sh_ry * 2 / 3), T.shad_dk, false);
}

static void draw_ball_and_trail(const band_t *B)
{
    if (!A.ball.active) return;

    /* 1. Classic 16-Bit Arcade Stepped Comet Trail (crisp pixel spheres!) */
    for (int i = 0; i < F.n_trail; i++) {
        int tr = F.tr_r[i];
        if (i < F.n_trail / 2) {
            fill_circle_dither(B, F.tr_x[i], F.tr_y[i], tr, F.tr_col[i]);
        } else {
            fill_circle(B, F.tr_x[i], F.tr_y[i], tr, F.tr_col[i]);
            if (tr >= 4) fill_circle(B, F.tr_x[i] - 1, F.tr_y[i] - 1, tr / 2, K.white);
        }
    }

    /* 2. High-Visibility Crisp 16-Bit Pixel-Art Optical Yellow-Lime Tennis Ball! */
    int bx = (int)roundf(F.b_sx) + F.shx;
    int by = (int)roundf(F.b_sy) + F.shy;
    float z_boost = 1.0f + A.ball.z * 0.25f;
    int br = (int)roundf(11.5f * F.b_sc * z_boost);
    if (br < 6) br = 6;
    if (br > 15) br = 15;
    if (by + br + 8 < B->y0 || by - br - 8 >= B->y1) return;

    /* Fiery retro pixel aura on Smashes, cyan pixel aura on Lobs */
    if (A.ball.shot_kind == SHOT_SMASH) {
        fill_circle_dither(B, bx, by, br + 6, K.orange);
        fill_circle(B, bx, by, br + 3, K.gold);
    } else if (A.ball.shot_kind == SHOT_LOB) {
        fill_circle_dither(B, bx, by, br + 4, K.cyan);
    }

    /* Bold 2px dark ink pixel outline for instant contrast anywhere on screen! */
    fill_circle(B, bx, by, br + 2, K.ink);
    /* Stepped 3-tone 16-bit sphere shading */
    fill_circle(B, bx, by, br, K.ball_dk);
    fill_circle(B, bx - 1, by - 1, maxi(2, br - 1), K.ball_md);

    /* Crisp white pixel curved tennis ball seam clipped inside ball */
    if (br >= 6) {
        int r_in = br - 1;
        int r_in2 = r_in * r_in;
        int sy0 = maxi(by - r_in, B->y0);
        int sy1 = mini(by + r_in + 1, B->y1);
        int scx = bx + br * 3 / 4;
        int scy = by + br / 6;
        int sr  = br * 3 / 4;
        int sr_lo2 = (sr - 1) * (sr - 1);
        int sr_hi2 = (sr + 1) * (sr + 1);
        for (int y = sy0; y < sy1; y++) {
            int dy = y - by;
            int rem = r_in2 - dy * dy;
            if (rem < 0) continue;
            int dxm = (int)floorf(sqrtf((float)rem));
            int dsy = y - scy;
            int dsy2 = dsy * dsy;
            int x0 = maxi(bx - dxm, (int)ac_xa[y]);
            int x1 = mini(bx + dxm + 1, (int)ac_xb[y]);
            uint16_t *row = B->px + (y - B->y0) * LW;
            for (int x = x0; x < x1; x++) {
                int dsx = x - scx;
                int d2 = dsx * dsx + dsy2;
                if (d2 >= sr_lo2 && d2 <= sr_hi2) row[x] = K.cream;
            }
        }
    }

    /* Crisp retro pixel highlight glint */
    fill_circle(B, bx - br / 3, by - br / 3, maxi(2, br / 3), K.ball_hi);
    fill_rect(B, bx - br / 2, by - br / 2, maxi(2, br / 4), maxi(2, br / 4), K.white);
}

/* --- Retro Pixel Sparks --- */

static void draw_particles(const band_t *B)
{
    for (int i = 0; i < MAX_PARTS; i++) {
        if (A.parts[i].life <= 0.0f) continue;
        int px = (int)A.parts[i].x + F.shx;
        int py = (int)A.parts[i].y + F.shy;
        int sz = A.parts[i].sz >= 3 ? 4 : 2;
        fill_rect(B, px, py, sz, sz, col_from_id(A.parts[i].col));
    }
}

/* --- Crisp Retro 16-Bit Broadcast Scorebug & Power Bar (Strictly Inside Circular Rim!) --- */

static void draw_play_hud(const band_t *B)
{
    /* Sleek Top Broadcast Scorebug + Power Bar + Sub-Tag Pill (y = 22..83, clear above stands & far player!) */
    if (B->y0 < 88) {
        fill_rect(B, 144, 24, 180, 26, K.ink);
        fill_rect(B, 142, 22, 180, 26, K.card_dk);
        stroke_rect2(B, 142, 22, 180, 26, K.gold);

        /* P1 Games badge (left) */
        fill_rect(B, 146, 26, 34, 18, PROS[A.p[0].ch % CHAR_COUNT].band_md);
        char g0[4], g1[4];
        snprintf(g0, sizeof(g0), "%u", A.p[0].games);
        snprintf(g1, sizeof(g1), "%u", A.p[1].games);
        draw_text_shadow_c(B, 163, 28, g0, K.white, K.ink, 2);

        /* P2 Games badge (right) */
        fill_rect(B, 284, 26, 34, 18, PROS[A.p[1].ch % CHAR_COUNT].band_md);
        draw_text_shadow_c(B, 301, 28, g1, K.white, K.ink, 2);

        /* Server ball dot */
        fill_circle(B, A.server == 0 ? 188 : 276, 35, 4, K.ball_md);

        static const char *const PT[4] = {"0", "15", "30", "40"};
        char ptxt[16];
        if (A.p[0].pts >= 3 && A.p[1].pts >= 3) {
            if (A.p[0].pts == A.p[1].pts) snprintf(ptxt, sizeof(ptxt), "DEUCE");
            else snprintf(ptxt, sizeof(ptxt), A.p[0].pts > A.p[1].pts ? "AD-40" : "40-AD");
        } else {
            int i0 = A.p[0].pts > 3 ? 3 : A.p[0].pts;
            int i1 = A.p[1].pts > 3 ? 3 : A.p[1].pts;
            snprintf(ptxt, sizeof(ptxt), "%s-%s", PT[i0], PT[i1]);
        }
        draw_text_shadow_c(B, LC, 28, ptxt, K.gold, K.ink, 2);

        /* Sleek Retro Power Smash Charge Bar tucked right below the scorebug! */
        int bx = 156, by = 51, bw = 152, bh = 9;
        fill_rect(B, bx, by, bw, bh, K.card_dk);
        stroke_rect2(B, bx, by, bw, bh, K.card_bd);
        int fillw = (int)(A.p[0].charge * (float)(bw - 4));
        if (fillw > bw - 4) fillw = bw - 4;
        uint16_t fcol = (A.p[0].charge >= 0.85f) ? (F.blink ? K.gold : K.orange) : K.cyan;
        if (fillw > 0) fill_rect(B, bx + 2, by + 2, fillw, bh - 4, fcol);

        /* Compact sub-tag pill (Serve/Smash Prompt OR Rally counter OR Mode badge) */
        char tag[20] = "";
        uint16_t tcol = K.cream;
        if (A.ph == PH_SERVE_WAIT && A.server == 0) {
            snprintf(tag, sizeof(tag), "TAP TO SERVE!");
            tcol = F.blink ? K.gold : K.white;
        } else if (A.ph == PH_SERVE_TOSS && A.server == 0) {
            snprintf(tag, sizeof(tag), "TAP AT PEAK!");
            tcol = K.ball_md;
        } else if (A.p[0].charge >= 0.85f && A.ph == PH_RALLY) {
            snprintf(tag, sizeof(tag), "SMASH READY!");
            tcol = K.gold;
        } else if (A.rally >= 2) {
            snprintf(tag, sizeof(tag), "RALLY %u", A.rally);
            tcol = K.ball_hi;
        } else if (A.mode == MODE_CUP_1P) {
            static const char *const RN[3] = {"CUP QF", "CUP SF", "GRAND FINAL"};
            snprintf(tag, sizeof(tag), "%s", RN[A.cup_round % 3]);
            tcol = K.cream;
        } else if (A.mode == MODE_BLE_2P) {
            snprintf(tag, sizeof(tag), "2P BLE %s", A.mp_is_host ? "H" : "G");
            tcol = K.cyan;
        } else if (A.mode == MODE_TABLETOP_2P) {
            snprintf(tag, sizeof(tag), "2P TABLETOP");
            tcol = K.orange;
        }
        if (tag[0]) {
            int pw = text_w(tag, 2) + 16;
            fill_rect(B, LC - pw / 2, 63, pw, 19, K.card_dk);
            stroke_rect2(B, LC - pw / 2, 63, pw, 19, K.card_bd);
            draw_text_c(B, LC, 66, tag, tcol, 2);
        }
    }
}

/* --- Non-Blocking Retro Umpire Callout Banner --- */

static void draw_callout(const band_t *B)
{
    if (A.callout_t <= 0.0f || !A.callout[0]) return;
    bool live_play = (A.ph == PH_RALLY || A.ph == PH_SERVE_TOSS);
    int msc = live_play ? 2 : 4;
    int bw  = maxi(text_w(A.callout, msc) + 28, text_w(A.sub_call, 2) + 28);
    if (bw > (live_play ? 300 : 376)) bw = live_play ? 300 : 376;
    int bh  = A.sub_call[0] ? (PIXFONT_H * msc + 30) : (PIXFONT_H * msc + 14);
    int y0  = live_play ? 86 : (220 - bh / 2);
    int x0  = LC - bw / 2;
    if (y0 + bh + 4 < B->y0 || y0 - 4 >= B->y1) return;

    uint16_t ccol = col_from_id(A.callout_col);
    fill_rect(B, x0 + 4, y0 + 4, bw, bh, K.ink);
    fill_rect(B, x0, y0, bw, bh, K.card_dk);
    stroke_rect2(B, x0, y0, bw, bh, ccol);
    draw_text_shadow_c(B, LC, y0 + 8, A.callout, ccol, K.ink, msc);
    if (A.sub_call[0]) {
        draw_text_shadow_c(B, LC, y0 + 13 + PIXFONT_H * msc, A.sub_call, K.white, K.ink, 2);
    }
}

/* --- Full Live 16-Bit Retro 2D-HD Match Scene --- */

static void draw_court_scene(const band_t *B, bool with_actors, bool with_hud)
{
    draw_stadium_backdrop(B);
    draw_perspective_court(B);
    if (with_actors) {
        draw_ground_effects(B);
        draw_ball_shadow(B);

        bool ball_far = (A.ball.y < 0.0f);

        if (ball_far && A.ball.y < A.p[1].y) draw_ball_and_trail(B);
        draw_pro_sprite(B, F.p_sx[1] + (float)F.shx, F.p_sy[1] + (float)F.shy, F.p_sc[1],
                        A.p[1].ch, A.p[1].vx, A.p[1].anim, A.p[1].swing_t, A.p[1].swing_side, A.p[1].swing_kind,
                        A.p[1].charge, false, A.ph == PH_SERVE_WAIT);
        if (ball_far && A.ball.y >= A.p[1].y) draw_ball_and_trail(B);

        draw_tennis_net(B);

        /* Anchor near player cleanly at bottom bezel (feet & socks strictly offscreen!) and offset torso
         * by exact racket reach (80px) via smooth vis_side so RACKET HEAD CENTER tracks 1:1 on F.p_sx[0]! */
        float p0_sy = 514.0f + clampf(A.p[0].y, 0.50f, 1.02f) * 6.0f;
        float p0_sx = clampf(F.p_sx[0] - A.p[0].vis_side * 80.0f, 114.0f, 350.0f);
        bool ball_in_front_of_p1 = (!ball_far && A.ball.y >= A.p[0].y - 0.30f);
        if (!ball_far && !ball_in_front_of_p1) draw_ball_and_trail(B);
        draw_pro_sprite(B, p0_sx + (float)F.shx, p0_sy + (float)F.shy, F.p_sc[0],
                        A.p[0].ch, A.p[0].vx, A.p[0].anim, A.p[0].swing_t, A.p[0].swing_side, A.p[0].swing_kind,
                        A.p[0].charge, true, A.ph == PH_SERVE_WAIT);
        if (ball_in_front_of_p1) {
            draw_ball_and_trail(B);
        } else if (A.ball.active) {
            /* Crisp retro optical ball indicator if ball passes briefly behind near player */
            int bx = (int)roundf(F.b_sx) + F.shx, by = (int)roundf(F.b_sy) + F.shy;
            int px = (int)roundf(p0_sx) + F.shx, py = (int)roundf(p0_sy) + F.shy;
            int ph = (int)roundf(34.0f * (0.90f + 0.10f * F.p_sc[0]) * 6.65f);
            if (abs(bx - px) < 70 && by > py - ph - 8 && by < py + 8) {
                int br = maxi(7, (int)roundf(10.5f * F.b_sc));
                fill_circle(B, bx, by, br + 2, K.ink);
                fill_circle(B, bx, by, br, K.ball_md);
                fill_rect(B, bx - br / 2, by - br / 2, maxi(2, br / 3), maxi(2, br / 3), K.white);
            }
        }

        draw_particles(B);
    } else {
        draw_tennis_net(B);
    }
    if (with_hud) {
        draw_play_hud(B);
        draw_callout(B);
    }
}

/* --- Retro Title Screen (ST_TITLE) --- */

static void draw_title(const band_t *B)
{
    draw_court_scene(B, false, false);

    /* Classic retro 50% checkerboard dithered scrim over full glass! */
    for (int y = B->y0; y < B->y1; y++) {
        if (ac_xa[y] < ac_xb[y]) hspan_dither(B, y, ac_xa[y], ac_xb[y], K.card_dk);
    }

    /* Top Golden Pill: GRAND SLAM 2D-HD */
    fill_rect(B, 130, 38, 204, 24, K.card_dk);
    stroke_rect2(B, 130, 38, 204, 24, K.gold);
    draw_text_c(B, LC, 43, "GRAND SLAM 2D-HD", K.gold, 2);

    /* Bold Retro 4x Title: ACE COURT */
    draw_text_c(B, LC + 4, 75, "ACE COURT", K.ink,     4);
    draw_text_c(B, LC + 2, 73, "ACE COURT", K.gold_dk, 4);
    draw_text_c(B, LC,     71, "ACE COURT", K.white,   4);

    /* Bouncing Retro Pixel Tennis Ball */
    int bby = 128 + (int)(sinf(A.t * 5.0f) * 5.0f);
    fill_circle(B, 86, bby, 13, K.ink);
    fill_circle(B, 86, bby, 11, K.ball_md);
    fill_circle(B, 82, bby - 4, 4, K.ball_hi);
    fill_rect(B, 80, bby - 6, 3, 3, K.white);

    /* Crisp 16-Bit Pixel-Art Hero Preview of selected Pro! */
    draw_pro_sprite(B, 146.0f, 208.0f, 0.42f, A.save.ch, 0.0f, A.t * 2.0f,
                    ((int)A.t % 3 == 0) ? 0.16f : 0.0f, 1, SHOT_TOPSPIN, 0.9f, false, true);

    /* Selected Pro Bio & Best Stats Card */
    const pro_style_t *ps = &PROS[A.save.ch % CHAR_COUNT];
    fill_rect(B, 218, 120, 166, 94, K.ink);
    fill_rect(B, 216, 118, 166, 94, K.card_dk);
    stroke_rect2(B, 216, 118, 166, 94, ps->band_md);
    draw_text_c(B, 299, 127, ps->name, K.gold, 2);
    draw_text_c(B, 299, 148, ps->spec, K.cyan, 2);
    char rec[24];
    snprintf(rec, sizeof(rec), "CUPS:%u W:%u", A.save.cups_won, A.save.wins_1p + A.save.ble_wins);
    draw_text_c(B, 299, 170, rec, K.cream, 2);
    snprintf(rec, sizeof(rec), "RALLY:%u", A.save.best_rally);
    draw_text_c(B, 299, 191, rec, K.ball_hi, 2);

    /* Exact Hitbox Retro Arcade Buttons matching handle_title_tap() in game.c! */
    draw_btn(B, 84,  228, 296, 48, K.btng_dk, K.btng_hi, K.gold, "1P GRAND SLAM CUP", K.white);
    draw_btn(B, 72,  286, 154, 46, K.btnb_dk, K.btnb_hi, K.cyan, "2P BLE", K.white);
    draw_btn(B, 238, 286, 154, 46, K.btna_dk, K.orange,  K.gold, "2P TABLE", K.white);

    static const char *const CN[3] = {"GRASS", "CLAY", "NIGHT"};
    draw_btn(B, 84,  344, 144, 40, K.card_md, K.slate, K.card_bd, CN[A.court % COURT_COUNT], K.ball_hi);
    draw_btn(B, 236, 344, 144, 40, K.card_md, K.slate, ps->band_md, ps->name, K.white);

    draw_text_shadow_c(B, LC, 400, "PWR: LIBRARY", K.silver, K.ink, 2);
}

/* --- 2P Wireless BLE Lobby (ST_LOBBY) --- */

static void draw_lobby(const band_t *B)
{
    draw_court_scene(B, false, false);
    fill_circle(B, LC, LC, 216, K.card_dk);
    stroke_circle(B, LC, LC, 212, 3, K.cyan);

    draw_text_shadow_c(B, LC, 42, "2P BLE TENNIS", K.cyan, K.ink, 2);

    /* Animated Retro BLE Radar Rings */
    int rcy = 124;
    for (int k = 0; k < 3; k++) {
        int rad = 16 + (((int)(A.t * 44.0f) + k * 18) % 44);
        stroke_circle(B, LC, rcy, rad, 2, (rad < 36) ? K.cyan : K.azure);
    }
    fill_circle(B, LC, rcy, 14, A.mp_state == PLAT_MP_CONNECTED ? K.green : K.btnb_hi);
    fill_circle(B, LC, rcy, 6,  K.ball_md);

    const char *st_txt = "AUTO PAIRING...";
    uint16_t st_col = K.gold;
    if (A.mp_state == PLAT_MP_CONNECTED) {
        st_txt = "LINKED! STARTING";
        st_col = K.green;
    } else if (A.mp_state == PLAT_MP_ADVERTISING) {
        st_txt = "HOSTING COURT...";
        st_col = K.cyan;
    } else if (A.mp_state == PLAT_MP_SCANNING) {
        st_txt = "SCANNING WATCH...";
        st_col = K.ball_hi;
    } else if (A.mp_state == PLAT_MP_CONNECTING) {
        st_txt = "CONNECTING...";
        st_col = K.orange;
    }
    draw_text_shadow_c(B, LC, 190, st_txt, st_col, K.ink, 2);

    static const char *const CN[3] = {"COURT: GRASS", "COURT: CLAY", "COURT: NIGHT"};
    char pbuf[20];
    snprintf(pbuf, sizeof(pbuf), "PRO: %s", PROS[A.save.ch % CHAR_COUNT].name);

    draw_btn(B, 88,  224, 288, 42, K.card_md, K.slate, K.gold, CN[A.court % COURT_COUNT], K.white);
    draw_btn(B, 88,  274, 288, 42, K.card_md, K.slate, PROS[A.save.ch % CHAR_COUNT].band_md, pbuf, K.white);
    draw_btn(B, 72,  326, 100, 40, K.btng_dk, K.btng_hi, K.green,  "AUTO", K.white);
    draw_btn(B, 182, 326, 100, 40, K.btnb_dk, K.btnb_hi, K.cyan,   "HOST", K.white);
    draw_btn(B, 292, 326, 100, 40, K.btna_dk, K.orange,  K.gold,   "JOIN", K.white);
    draw_btn(B, 156, 378, 152, 38, K.red_dk,  K.red,     K.silver, "BACK", K.white);
}

/* --- Pause Modal (ST_PAUSE) --- */

static void draw_pause(const band_t *B)
{
    draw_court_scene(B, true, false);
    fill_circle(B, LC, LC, 216, K.card_dk);
    stroke_circle(B, LC, LC, 212, 3, K.gold);

    draw_text_shadow_c(B, LC, 46, "MATCH PAUSED", K.gold, K.ink, 2);
    char sc[32];
    snprintf(sc, sizeof(sc), "GAMES %u-%u  RALLY %u", A.p[0].games, A.p[1].games, A.max_rally);
    draw_text_c(B, LC, 74, sc, K.silver, 2);

    static const char *const CN[3] = {"COURT: LONDON GRASS", "COURT: PARIS CLAY", "COURT: TOKYO NIGHT"};
    static const char *const DN[3] = {"AI:ROOK", "AI:PRO", "AI:LGND"};
    static const char *const SN[3] = {"SND:OFF", "SND:SFX", "SND:ALL"};

    draw_btn(B, 104, 108, 256, 42, K.btng_dk, K.btng_hi, K.gold,    "RESUME MATCH", K.white);
    draw_btn(B, 92,  160, 280, 40, K.card_md, K.slate,   K.cyan,    CN[A.court % COURT_COUNT], K.ball_hi);
    draw_btn(B, 92,  210, 134, 40, K.card_md, K.slate,   K.card_bd, DN[A.diff % 3], K.white);
    draw_btn(B, 238, 210, 134, 40, K.card_md, K.slate,   K.card_bd, SN[A.save.sound_mode % 3], K.white);
    draw_btn(B, 92,  260, 134, 40, K.card_md, K.slate,   K.card_bd, A.save.gyro_on ? "GYRO:ON" : "GYRO:NO", K.white);
    draw_btn(B, 238, 260, 134, 40, K.card_md, K.slate,   K.card_bd, "ZERO", K.cyan);
    draw_btn(B, 96,  312, 132, 40, K.btnb_dk, K.btnb_hi, K.cyan,    "RETRY", K.white);
    draw_btn(B, 236, 312, 132, 40, K.btna_dk, K.orange,  K.gold,    "TITLE", K.white);
    draw_btn(B, 124, 366, 216, 40, K.red_dk,  K.red,     K.gold,    "LIBRARY OS", K.white);
}

/* --- Game Over / Grand Slam Trophy Ceremony (ST_GAMEOVER) --- */

static void draw_trophy(const band_t *B, int cx, int cy, bool gold)
{
    uint16_t c_hi = gold ? K.ball_hi : K.white;
    uint16_t c_md = gold ? K.gold    : K.silver;
    uint16_t c_dk = gold ? K.gold_dk : K.steel;
    if (cy + 50 < B->y0 || cy - 42 >= B->y1) return;

    stroke_rect2(B, cx - 34, cy - 22, 12, 18, c_md);
    stroke_rect2(B, cx + 22, cy - 22, 12, 18, c_md);
    fill_rect(B, cx - 24, cy - 26, 48, 24, c_md);
    fill_rect(B, cx - 20, cy - 22, 12, 20, c_hi);
    fill_rect(B, cx + 12, cy - 22, 10, 20, c_dk);
    fill_rect(B, cx - 18, cy - 2,  36, 10, c_md);
    fill_rect(B, cx - 12, cy + 8,  24, 6,  c_dk);
    fill_rect(B, cx - 6,  cy + 14, 12, 14, c_md);
    fill_rect(B, cx - 20, cy + 28, 40, 8,  T.wood_hi);
    fill_rect(B, cx - 24, cy + 36, 48, 6,  T.wood_dk);
    if (gold && F.blink) {
        fill_rect(B, cx - 30, cy - 30, 12, 2, K.white);
        fill_rect(B, cx - 25, cy - 35, 2, 12, K.white);
    }
}

static void draw_gameover(const band_t *B)
{
    draw_court_scene(B, true, false);
    fill_circle(B, LC, LC, 208, K.card_dk);
    bool won = (A.winner == 0);
    stroke_circle(B, LC, LC, 204, 3, won ? K.gold : K.red);

    draw_trophy(B, LC, 84, won);

    const char *hdr = won ? ((A.mode == MODE_CUP_1P) ? "CHAMPION!" : "YOU WIN!") : "RIVAL WINS";
    draw_text_shadow_c(B, LC, 144, hdr, won ? K.gold : K.red, K.ink, 4);

    char l1[28], l2[28], l3[28];
    snprintf(l1, sizeof(l1), "FINAL GAMES: %u - %u", A.p[0].games, A.p[1].games);
    snprintf(l2, sizeof(l2), "MAX RALLY: %u%s", A.max_rally, A.new_best ? " NEW!" : "");
    if (A.mode == MODE_BLE_2P) snprintf(l3, sizeof(l3), "2P BLE WINS: %u", A.save.ble_wins);
    else snprintf(l3, sizeof(l3), "CUPS:%u  1P WINS:%u", A.save.cups_won, A.save.wins_1p);

    draw_text_c(B, LC, 198, l1, K.white, 2);
    draw_text_c(B, LC, 228, l2, A.new_best ? K.ball_md : K.cyan, 2);
    draw_text_c(B, LC, 258, l3, K.cream, 2);

    const char *again_lbl = (A.mode == MODE_BLE_2P) ? (A.mp_rematch_me ? "WAIT..." : "REMATCH") : "AGAIN";
    draw_btn(B, 92,  312, 134, 48, K.btng_dk, K.btng_hi, K.gold, again_lbl, K.white);
    draw_btn(B, 238, 312, 134, 48, K.btnb_dk, K.btnb_hi, K.cyan, "TITLE", K.white);

    draw_particles(B);
}

/* --- Main Band Entrypoint (Called Concurrently by Core 0 & Core 1!) --- */

void game_draw(const band_t *B)
{
    switch (A.st) {
    case ST_TITLE:    draw_title(B); break;
    case ST_LOBBY:    draw_lobby(B); break;
    case ST_PLAY:     draw_court_scene(B, true, true); break;
    case ST_PAUSE:    draw_pause(B); break;
    case ST_GAMEOVER: draw_gameover(B); break;
    default:          draw_title(B); break;
    }

    /* Fast crisp metallic AMOLED rim accent */
    for (int y = B->y0; y < B->y1; y++) {
        int xa = ac_xa[y], xb = ac_xb[y];
        if (xa >= xb) continue;
        if (y <= LC - VIEW_R + 2 || y >= LC + VIEW_R - 2) {
            hspan(B, y, xa, xb, K.slate_dk);
        } else {
            hspan(B, y, xa, mini(xb, xa + 2), K.slate_dk);
            hspan(B, y, maxi(xa, xb - 2), xb, K.slate_dk);
        }
    }
}
