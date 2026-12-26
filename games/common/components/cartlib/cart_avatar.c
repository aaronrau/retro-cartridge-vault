// Portable HD-2D 16-Bit JRPG Pixel Avatar (24x30): 3-tone shading, expressive eyes & crisp silhouette.
#include "cart_avatar.h"

#include <stdio.h>
#include <string.h>

static uint16_t mk565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
}

void cart_avatar_default(cart_avatar_t *av)
{
    if (!av) return;
    memset(av, 0, sizeof(*av));
    av->magic      = CART_AVATAR_MAGIC;
    av->registered = 0;
    av->demo       = AV_DEMO_EAST_ASIAN;
    av->skin       = AV_SKIN_PEACH;
    av->hair_style = AV_HAIR_SPIKY;
    av->hair_color = AV_HCOL_BLACK;
    av->body       = AV_BODY_AVERAGE;
    av->gender     = AV_GEN_NB;
    av->age        = AV_AGE_TEEN;
    av->outfit     = AV_OUTFIT_RED;
    av->accessory  = AV_ACC_PARK_EARS;
    snprintf(av->name, sizeof(av->name), "PLAYER1");
}

void cart_avatar_sanitize(cart_avatar_t *av)
{
    if (!av) return;
    av->magic = CART_AVATAR_MAGIC;
    av->registered = av->registered ? 1 : 0;
    if (av->demo       >= AV_DEMO_COUNT)   av->demo       = AV_DEMO_CUSTOM;
    if (av->skin       >= AV_SKIN_COUNT)   av->skin       = AV_SKIN_PEACH;
    if (av->hair_style >= AV_HAIR_COUNT)   av->hair_style = AV_HAIR_SHORT;
    if (av->hair_color >= AV_HCOL_COUNT)   av->hair_color = AV_HCOL_BLACK;
    if (av->body       >= AV_BODY_COUNT)   av->body       = AV_BODY_AVERAGE;
    if (av->gender     >= AV_GEN_COUNT)    av->gender     = AV_GEN_NB;
    if (av->age        >= AV_AGE_COUNT)    av->age        = AV_AGE_TEEN;
    if (av->outfit     >= AV_OUTFIT_COUNT) av->outfit     = AV_OUTFIT_RED;
    if (av->accessory  >= AV_ACC_COUNT)    av->accessory  = AV_ACC_NONE;

    av->name[CART_AVATAR_NAME_MAX - 1] = '\0';
    int out = 0;
    for (int i = 0; av->name[i] && out < CART_AVATAR_NAME_MAX - 1; i++) {
        unsigned char c = (unsigned char)av->name[i];
        if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ' ') {
            av->name[out++] = (char)c;
        }
    }
    av->name[out] = '\0';
    if (out == 0) snprintf(av->name, sizeof(av->name), "GUEST");
}

void cart_avatar_apply_demo(cart_avatar_t *av, uint8_t demo)
{
    if (!av) return;
    av->demo = demo % AV_DEMO_COUNT;
    switch (av->demo) {
    case AV_DEMO_EAST_ASIAN:
        av->skin = AV_SKIN_PEACH;
        av->hair_style = (av->gender == AV_GEN_FEM) ? AV_HAIR_BOB : AV_HAIR_SPIKY;
        av->hair_color = AV_HCOL_BLACK;
        break;
    case AV_DEMO_SOUTH_ASIAN:
        av->skin = AV_SKIN_CHESTNUT;
        av->hair_style = (av->gender == AV_GEN_FEM) ? AV_HAIR_LONG : AV_HAIR_SHORT;
        av->hair_color = AV_HCOL_BLACK;
        break;
    case AV_DEMO_BLACK:
        av->skin = AV_SKIN_UMBER;
        av->hair_style = (av->gender == AV_GEN_FEM) ? AV_HAIR_LOCS
                       : (av->gender == AV_GEN_MASC) ? AV_HAIR_FADE : AV_HAIR_AFRO;
        av->hair_color = AV_HCOL_BLACK;
        break;
    case AV_DEMO_LATINO:
        av->skin = AV_SKIN_CARAMEL;
        av->hair_style = (av->gender == AV_GEN_FEM) ? AV_HAIR_PONYTAIL : AV_HAIR_CURLY;
        av->hair_color = AV_HCOL_DK_BROWN;
        break;
    case AV_DEMO_MID_EAST:
        av->skin = AV_SKIN_OLIVE;
        av->hair_style = (av->gender == AV_GEN_FEM) ? AV_HAIR_HIJAB : AV_HAIR_CURLY;
        av->hair_color = AV_HCOL_BLACK;
        break;
    case AV_DEMO_EUROPEAN:
        av->skin = AV_SKIN_PORCELAIN;
        av->hair_style = (av->gender == AV_GEN_FEM) ? AV_HAIR_PIGTAILS : AV_HAIR_SHORT;
        av->hair_color = AV_HCOL_BLONDE;
        break;
    case AV_DEMO_INDIGENOUS:
        av->skin = AV_SKIN_CARAMEL;
        av->hair_style = AV_HAIR_LONG;
        av->hair_color = AV_HCOL_BLACK;
        av->accessory  = AV_ACC_BANDANA;
        break;
    default:
        break;
    }
    if (av->age == AV_AGE_ELDER) av->hair_color = AV_HCOL_SILVER;
    cart_avatar_sanitize(av);
}

static uint32_t xorshift32(uint32_t *s)
{
    uint32_t x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

void cart_avatar_randomize(cart_avatar_t *av, uint32_t seed)
{
    if (!av) return;
    static const char *const NAMES[16] = {
        "KAI", "MAYA", "ZARA", "LEO", "HANA", "OMAR", "NIA", "MATEO",
        "PRIYA", "FINN", "SORA", "AMARA", "TALA", "JUDE", "MEI", "REMI"
    };
    uint32_t r = seed ^ 0xA511E9B3u;
    av->magic     = CART_AVATAR_MAGIC;
    av->gender    = (uint8_t)(xorshift32(&r) % AV_GEN_COUNT);
    av->age       = (uint8_t)(xorshift32(&r) % AV_AGE_COUNT);
    av->body      = (uint8_t)(xorshift32(&r) % AV_BODY_COUNT);
    av->outfit    = (uint8_t)(xorshift32(&r) % AV_OUTFIT_COUNT);
    av->accessory = (uint8_t)(xorshift32(&r) % AV_ACC_COUNT);
    uint8_t demo  = (uint8_t)(xorshift32(&r) % (AV_DEMO_COUNT - 1));
    cart_avatar_apply_demo(av, demo);
    if ((xorshift32(&r) & 3u) == 0) av->hair_style = (uint8_t)(xorshift32(&r) % AV_HAIR_COUNT);
    if ((xorshift32(&r) & 3u) == 0) av->hair_color = (uint8_t)(xorshift32(&r) % AV_HCOL_COUNT);
    snprintf(av->name, sizeof(av->name), "%s", NAMES[xorshift32(&r) & 15u]);
    cart_avatar_sanitize(av);
}

uint32_t cart_avatar_pack(const cart_avatar_t *av)
{
    if (!av) return 0;
    uint32_t dna = 0;
    dna |= ((uint32_t)(av->demo       & 0x07u)) << 0;
    dna |= ((uint32_t)(av->skin       & 0x07u)) << 3;
    dna |= ((uint32_t)(av->hair_style & 0x0Fu)) << 6;
    dna |= ((uint32_t)(av->hair_color & 0x07u)) << 10;
    dna |= ((uint32_t)(av->body       & 0x03u)) << 13;
    dna |= ((uint32_t)(av->gender     & 0x03u)) << 15;
    dna |= ((uint32_t)(av->age        & 0x03u)) << 17;
    dna |= ((uint32_t)(av->outfit     & 0x07u)) << 19;
    dna |= ((uint32_t)(av->accessory  & 0x07u)) << 22;
    return dna;
}

void cart_avatar_unpack(uint32_t dna, cart_avatar_t *av)
{
    if (!av) return;
    av->magic      = CART_AVATAR_MAGIC;
    av->registered = 1;
    av->demo       = (uint8_t)((dna >> 0)  & 0x07u);
    av->skin       = (uint8_t)((dna >> 3)  & 0x07u);
    av->hair_style = (uint8_t)((dna >> 6)  & 0x0Fu);
    av->hair_color = (uint8_t)((dna >> 10) & 0x07u);
    av->body       = (uint8_t)((dna >> 13) & 0x03u);
    av->gender     = (uint8_t)((dna >> 15) & 0x03u);
    av->age        = (uint8_t)((dna >> 17) & 0x03u);
    av->outfit     = (uint8_t)((dna >> 19) & 0x07u);
    av->accessory  = (uint8_t)((dna >> 22) & 0x07u);
    if (!av->name[0]) snprintf(av->name, sizeof(av->name), "GUEST");
    cart_avatar_sanitize(av);
}

const char *cart_av_demo_label(uint8_t v)
{
    static const char *const L[AV_DEMO_COUNT] = {
        "EAST ASIAN", "SO. ASIAN", "BLACK", "LATINO",
        "MID EAST",   "EUROPEAN",  "INDIGENOUS", "CUSTOM"
    };
    return L[v < AV_DEMO_COUNT ? v : AV_DEMO_CUSTOM];
}

const char *cart_av_skin_label(uint8_t v)
{
    static const char *const L[AV_SKIN_COUNT] = {
        "FAIR", "PEACH", "GOLD", "OLIVE", "TAN", "BROWN", "UMBER", "EBONY"
    };
    return L[v < AV_SKIN_COUNT ? v : 0];
}

const char *cart_av_hair_label(uint8_t v)
{
    static const char *const L[AV_HAIR_COUNT] = {
        "SHORT", "SPIKY", "LONG", "PONY", "TWIN", "AFRO",
        "LOCS",  "CURLY", "BOB",  "BUN",  "FADE", "BALD", "HIJAB"
    };
    return L[v < AV_HAIR_COUNT ? v : 0];
}

const char *cart_av_hcol_label(uint8_t v)
{
    static const char *const L[AV_HCOL_COUNT] = {
        "BLACK", "DK BROWN", "CHESTNUT", "BLONDE", "AUBURN", "SILVER", "BLUE", "PINK"
    };
    return L[v < AV_HCOL_COUNT ? v : 0];
}

const char *cart_av_body_label(uint8_t v)
{
    static const char *const L[AV_BODY_COUNT] = {"SLIM", "AVG", "BROAD", "PLUS"};
    return L[v < AV_BODY_COUNT ? v : 1];
}

const char *cart_av_gender_label(uint8_t v)
{
    static const char *const L[AV_GEN_COUNT] = {"FEM", "MASC", "NB"};
    return L[v < AV_GEN_COUNT ? v : 2];
}

const char *cart_av_age_label(uint8_t v)
{
    static const char *const L[AV_AGE_COUNT] = {"KID", "TEEN", "ADULT", "ELDER"};
    return L[v < AV_AGE_COUNT ? v : 1];
}

const char *cart_av_outfit_label(uint8_t v)
{
    static const char *const L[AV_OUTFIT_COUNT] = {
        "RED", "BLUE", "GREEN", "GOLD", "PURPLE", "TEAL", "ORANGE", "PINK"
    };
    return L[v < AV_OUTFIT_COUNT ? v : 0];
}

const char *cart_av_acc_label(uint8_t v)
{
    static const char *const L[AV_ACC_COUNT] = {
        "NONE", "CAT EARS", "CAP", "GLASSES", "BOW", "CROWN", "BANDANA", "SHADES"
    };
    return L[v < AV_ACC_COUNT ? v : 0];
}

uint16_t cart_av_skin_tone_rgb565(uint8_t skin, uint8_t tone)
{
    static const uint8_t HI[AV_SKIN_COUNT][3] = {
        {255, 242, 232}, {255, 226, 202}, {250, 212, 168}, {234, 192, 146},
        {216, 162, 114}, {186, 126,  82}, {146,  94,  62}, {108,  70,  50},
    };
    static const uint8_t BASE[AV_SKIN_COUNT][3] = {
        {250, 222, 206}, {244, 198, 168}, {234, 184, 134}, {212, 164, 116},
        {190, 132,  84}, {156,  96,  56}, {116,  68,  40}, { 80,  46,  30},
    };
    static const uint8_t SHD[AV_SKIN_COUNT][3] = {
        {214, 170, 154}, {204, 152, 120}, {190, 136,  90}, {166, 118,  74},
        {144,  90,  50}, {112,  62,  32}, { 78,  40,  20}, { 48,  24,  14},
    };
    uint8_t i = skin < AV_SKIN_COUNT ? skin : 1;
    const uint8_t *c = (tone == 0) ? HI[i] : (tone == 2 ? SHD[i] : BASE[i]);
    return mk565(c[0], c[1], c[2]);
}

uint16_t cart_av_hair_tone_rgb565(uint8_t hcol, uint8_t tone)
{
    static const uint8_t HI[AV_HCOL_COUNT][3] = {
        { 86,  94, 126}, {134,  90,  60}, {202, 128,  74}, {255, 242, 162},
        {246, 122,  74}, {246, 250, 255}, {136, 224, 255}, {255, 162, 220},
    };
    static const uint8_t BASE[AV_HCOL_COUNT][3] = {
        { 38,  42,  60}, { 86,  56,  36}, {150,  86,  44}, {244, 204,  84},
        {198,  72,  36}, {208, 216, 236}, { 56, 168, 248}, {238,  92, 176},
    };
    static const uint8_t SHD[AV_HCOL_COUNT][3] = {
        { 18,  20,  34}, { 50,  30,  18}, {100,  50,  22}, {188, 144,  40},
        {134,  40,  18}, {142, 154, 178}, { 26, 102, 180}, {168,  44, 116},
    };
    uint8_t i = hcol < AV_HCOL_COUNT ? hcol : 0;
    const uint8_t *c = (tone == 0) ? HI[i] : (tone == 2 ? SHD[i] : BASE[i]);
    return mk565(c[0], c[1], c[2]);
}

uint16_t cart_av_outfit_tone_rgb565(uint8_t outfit, uint8_t tone)
{
    static const uint8_t HI[AV_OUTFIT_COUNT][3] = {
        {255, 118, 124}, {118, 186, 255}, {122, 244, 162}, {255, 234, 124},
        {204, 146, 255}, {108, 242, 220}, {255, 182, 104}, {255, 154, 212},
    };
    static const uint8_t BASE[AV_OUTFIT_COUNT][3] = {
        {234,  62,  72}, { 56, 134, 244}, { 58, 202, 108}, {244, 194,  50},
        {156,  84, 236}, { 40, 198, 174}, {244, 132,  40}, {238,  92, 174},
    };
    static const uint8_t SHD[AV_OUTFIT_COUNT][3] = {
        {146,  24,  36}, { 26,  68, 154}, { 24, 118,  60}, {174, 122,  18},
        { 90,  38, 152}, { 18, 108,  96}, {162,  68,  16}, {154,  38, 108},
    };
    uint8_t i = outfit < AV_OUTFIT_COUNT ? outfit : 0;
    const uint8_t *c = (tone == 0) ? HI[i] : (tone == 2 ? SHD[i] : BASE[i]);
    return mk565(c[0], c[1], c[2]);
}

uint16_t cart_av_skin_rgb565(uint8_t skin, bool shade) { return cart_av_skin_tone_rgb565(skin, shade ? 2 : 1); }
uint16_t cart_av_hair_rgb565(uint8_t hcol, bool shade) { return cart_av_hair_tone_rgb565(hcol, shade ? 2 : 1); }
uint16_t cart_av_outfit_rgb565(uint8_t outfit, bool shade) { return cart_av_outfit_tone_rgb565(outfit, shade ? 2 : 1); }

uint16_t cart_av_token_rgb565(const cart_avatar_t *av, uint8_t token)
{
    cart_avatar_t def;
    if (!av) { cart_avatar_default(&def); av = &def; }
    switch (token) {
    case AV_PX_INK:       return mk565(18, 18, 32);
    case AV_PX_SKIN_HI:   return cart_av_skin_tone_rgb565(av->skin, 0);
    case AV_PX_SKIN:      return cart_av_skin_tone_rgb565(av->skin, 1);
    case AV_PX_SKIN_DK:   return cart_av_skin_tone_rgb565(av->skin, 2);
    case AV_PX_BLUSH:     return mk565(246, 134, 148);
    case AV_PX_EYE_HI:    return mk565(254, 254, 255);
    case AV_PX_EYE_IRIS:
        if (av->demo == AV_DEMO_EUROPEAN) return mk565(56, 142, 224);
        if (av->hair_color == AV_HCOL_BLUE) return mk565(46, 186, 236);
        if (av->hair_color == AV_HCOL_PINK) return mk565(212, 76, 152);
        return mk565(74, 54, 42);
    case AV_PX_HAIR_HI:   return cart_av_hair_tone_rgb565(av->hair_color, 0);
    case AV_PX_HAIR:      return cart_av_hair_tone_rgb565(av->hair_color, 1);
    case AV_PX_HAIR_DK:   return cart_av_hair_tone_rgb565(av->hair_color, 2);
    case AV_PX_OUTFIT_HI: return cart_av_outfit_tone_rgb565(av->outfit, 0);
    case AV_PX_OUTFIT:    return cart_av_outfit_tone_rgb565(av->outfit, 1);
    case AV_PX_OUTFIT_DK: return cart_av_outfit_tone_rgb565(av->outfit, 2);
    case AV_PX_TRIM:      return mk565(250, 244, 228);
    case AV_PX_PANTS:     return mk565(58, 72, 114);
    case AV_PX_PANTS_DK:  return mk565(36, 44, 74);
    case AV_PX_BOOT:      return mk565(74, 48, 36);
    case AV_PX_ACC:
        switch (av->accessory) {
        case AV_ACC_CROWN:   return mk565(255, 214, 62);
        case AV_ACC_BOW:     return mk565(246, 72, 136);
        case AV_ACC_BANDANA: return mk565(238, 62, 68);
        case AV_ACC_CAP:     return cart_av_outfit_tone_rgb565(av->outfit, 1);
        case AV_ACC_GLASSES: return mk565(96, 232, 248);
        case AV_ACC_SHADES:  return mk565(24, 28, 44);
        default:             return mk565(34, 34, 52); /* Park ears */
        }
    case AV_PX_ACC2:
        switch (av->accessory) {
        case AV_ACC_PARK_EARS: return mk565(246, 102, 152);
        case AV_ACC_CROWN:     return mk565(72, 232, 248);
        case AV_ACC_CAP:       return mk565(252, 246, 226);
        default:               return mk565(254, 254, 255);
        }
    default: return 0;
    }
}

static inline void pset(uint8_t g[CART_AVATAR_H][CART_AVATAR_W], int x, int y, uint8_t tok)
{
    if (x >= 1 && x < CART_AVATAR_W - 1 && y >= 1 && y < CART_AVATAR_H - 1) g[y][x] = tok;
}

static void prect(uint8_t g[CART_AVATAR_H][CART_AVATAR_W], int x, int y, int w, int h, uint8_t tok)
{
    for (int ry = y; ry < y + h; ry++)
        for (int rx = x; rx < x + w; rx++)
            pset(g, rx, ry, tok);
}

void cart_avatar_raster(const cart_avatar_t *in_av, uint8_t dir, uint8_t walk_phase,
                        uint8_t g[CART_AVATAR_H][CART_AVATAR_W])
{
    memset(g, AV_PX_NONE, CART_AVATAR_H * CART_AVATAR_W);
    cart_avatar_t av;
    if (in_av) { av = *in_av; cart_avatar_sanitize(&av); }
    else       { cart_avatar_default(&av); }

    bool blinking = (walk_phase == 3);
    uint8_t step  = (walk_phase == 1 || walk_phase == 2) ? walk_phase : 0;

    /* Proportions by Age (24x30 canvas, center x=11.5) */
    int y0  = (av.age == AV_AGE_KID) ? 3 : (av.age == AV_AGE_TEEN ? 1 : 0);
    int bob = (step != 0) ? -1 : 0;
    int hy  = y0 + 6 + bob;              /* Head top: 12w x 10h rounded JRPG head (x=6..17, y=hy..hy+9) */
    int by  = hy + 10;                   /* Torso top */
    int bh  = (av.age == AV_AGE_KID) ? 5 : 7;
    int ly  = by + bh;                   /* Legs top */

    /* Body width by build: SLIM=8, AVG=10, BROAD=12, PLUS=14 */
    int bw = (av.body == AV_BODY_SLIM) ? 8
           : (av.body == AV_BODY_AVERAGE) ? 10
           : (av.body == AV_BODY_BROAD) ? 12 : 14;
    int bx = (CART_AVATAR_W - bw) / 2;

    bool front = (dir == AV_DIR_DOWN);
    bool back  = (dir == AV_DIR_UP);
    bool left  = (dir == AV_DIR_LEFT);
    bool right = (dir == AV_DIR_RIGHT);
    bool side  = left || right;

    /* 1. Back Hair Layer (lush depth behind shoulders!) */
    if (av.hair_style == AV_HAIR_LONG) {
        prect(g, 5, hy + 2, 14, 16, AV_PX_HAIR_DK);
        prect(g, 6, hy + 3, 12, 14, AV_PX_HAIR);
        prect(g, 7, hy + 4, 10, 2,  AV_PX_HAIR_HI);
    } else if (av.hair_style == AV_HAIR_LOCS) {
        prect(g, 5, hy + 2, 14, 15, AV_PX_HAIR_DK);
        for (int x = 5; x <= 17; x += 2) {
            prect(g, x, hy + 3, 1, 14, AV_PX_HAIR);
            pset(g, x, hy + 6, AV_PX_HAIR_HI);
            pset(g, x, hy + 12, AV_PX_HAIR_HI);
        }
    } else if (av.hair_style == AV_HAIR_AFRO) {
        prect(g, 3, hy - 3, 18, 12, AV_PX_HAIR_DK);
        prect(g, 4, hy - 4, 16, 12, AV_PX_HAIR);
        prect(g, 6, hy - 5, 12, 2,  AV_PX_HAIR);
        pset(g, 7,  hy - 3, AV_PX_HAIR_HI);
        pset(g, 11, hy - 4, AV_PX_HAIR_HI);
        pset(g, 15, hy - 3, AV_PX_HAIR_HI);
        pset(g, 5,  hy + 1, AV_PX_HAIR_HI);
        pset(g, 18, hy + 1, AV_PX_HAIR_HI);
    } else if (av.hair_style == AV_HAIR_PIGTAILS) {
        int dy = (step != 0) ? 1 : 0;
        prect(g, 3,  hy + 3 + dy, 3, 9, AV_PX_HAIR);
        prect(g, 3,  hy + 9 + dy, 3, 3, AV_PX_HAIR_DK);
        prect(g, 18, hy + 3 + dy, 3, 9, AV_PX_HAIR);
        prect(g, 18, hy + 9 + dy, 3, 3, AV_PX_HAIR_DK);
        prect(g, 4,  hy + 3 + dy, 2, 1, AV_PX_OUTFIT_HI); /* ribbons */
        prect(g, 18, hy + 3 + dy, 2, 1, AV_PX_OUTFIT_HI);
    } else if (av.hair_style == AV_HAIR_PONYTAIL) {
        if (back) {
            prect(g, 9, hy + 4, 6, 11, AV_PX_HAIR);
            prect(g, 10, hy + 5, 4, 2, AV_PX_HAIR_HI);
            prect(g, 10, hy + 3, 4, 2, AV_PX_OUTFIT_HI);
        } else {
            int px = left ? 16 : (right ? 5 : 17);
            prect(g, px, hy + 3, 3, 9, AV_PX_HAIR_DK);
            prect(g, px, hy + 4, 2, 6, AV_PX_HAIR);
        }
    } else if (av.hair_style == AV_HAIR_HIJAB) {
        prect(g, 5, hy, 14, 15, AV_PX_OUTFIT);
        prect(g, 6, hy + 11, 12, 4, AV_PX_OUTFIT_DK);
    }

    /* 2. Legs & Shaded Boots */
    int ly_l = ly + (step == 1 ? -1 : 0);
    int ly_r = ly + (step == 2 ? -1 : 0);
    int leg_h = (av.age == AV_AGE_KID) ? 4 : 5;
    if (side) {
        int sx1 = (step == 1) ? 8 : (step == 2 ? 12 : 10);
        int sx2 = (step == 1) ? 12 : (step == 2 ? 8 : 10);
        prect(g, sx2, ly, 4, leg_h - 1, AV_PX_PANTS_DK);
        prect(g, sx2, ly + leg_h - 2, 4, 2, AV_PX_BOOT);
        prect(g, sx1, ly, 4, leg_h - 1, AV_PX_PANTS);
        prect(g, sx1, ly + leg_h - 2, 4, 2, AV_PX_BOOT);
    } else {
        int lx1 = (bw <= 8) ? 8 : 7;
        int lx2 = (bw <= 8) ? 12 : 13;
        prect(g, lx1, ly_l, 4, leg_h - 1, AV_PX_PANTS);
        prect(g, lx1, ly_l + leg_h - 2, 4, 2, AV_PX_BOOT);
        prect(g, lx1 + 1, ly_l, 1, leg_h - 2, AV_PX_PANTS_DK);

        prect(g, lx2, ly_r, 4, leg_h - 1, AV_PX_PANTS);
        prect(g, lx2, ly_r + leg_h - 2, 4, 2, AV_PX_BOOT);
        prect(g, lx2 + 2, ly_r, 1, leg_h - 2, AV_PX_PANTS_DK);
    }

    /* 3. Tailored 3-Tone Park Outfit / Torso */
    int side_bw = (av.body == AV_BODY_PLUS || av.body == AV_BODY_BROAD) ? 10 : 8;
    int tx = side ? (CART_AVATAR_W - side_bw) / 2 : bx;
    int tw = side ? side_bw : bw;
    prect(g, tx, by, tw, bh, AV_PX_OUTFIT);
    prect(g, tx + 1, by, tw - 2, 2, AV_PX_OUTFIT_HI);      /* shoulder sunlight highlight */
    prect(g, tx, by + bh - 2, tw, 2, AV_PX_OUTFIT_DK);     /* lower fold shading */

    if (av.body == AV_BODY_PLUS && !side) {
        prect(g, tx - 1, by + 2, 1, bh - 2, AV_PX_OUTFIT_DK);
        prect(g, tx + tw, by + 2, 1, bh - 2, AV_PX_OUTFIT_DK);
    }

    if (av.gender == AV_GEN_FEM) {
        /* Flared pleated tunic/skirt + crisp collar & ribbon */
        prect(g, tx - 1, by + bh - 1, tw + 2, 2, AV_PX_OUTFIT);
        prect(g, tx,     by + bh,     tw,     1, AV_PX_OUTFIT_DK);
        if (!side) {
            prect(g, 9, by, 6, 2, AV_PX_TRIM);
            prect(g, 11, by + 2, 2, 1, AV_PX_OUTFIT_HI);
        }
    } else if (av.gender == AV_GEN_MASC) {
        /* Open JRPG hero jacket + cream inner tee + belt buckle */
        if (front) {
            prect(g, 10, by, 4, bh - 1, AV_PX_TRIM);
            prect(g, 10, by + bh - 2, 4, 1, AV_PX_BOOT);
        } else if (side) {
            prect(g, right ? (tx + tw - 2) : tx, by, 2, bh - 1, AV_PX_TRIM);
        }
    } else {
        /* Stylish Park varsity hoodie with horizontal stripe & drawstrings */
        prect(g, tx, by + 2, tw, 2, AV_PX_TRIM);
        if (front) {
            pset(g, 10, by + 1, AV_PX_TRIM);
            pset(g, 13, by + 1, AV_PX_TRIM);
        }
    }
    if (av.age == AV_AGE_ELDER && !side) {
        prect(g, tx, by, tw, 2, AV_PX_TRIM); /* Warm knit shawl/cardigan collar */
    }

    /* Articulated Sleeves & Hands */
    if (!side) {
        int ay_l = by + 1 + (step == 2 ? -1 : 0);
        int ay_r = by + 1 + (step == 1 ? -1 : 0);
        int al = tx - 2;
        int ar = tx + tw;
        if (al >= 2) {
            prect(g, al, ay_l, 2, 3, AV_PX_OUTFIT_DK);
            prect(g, al, ay_l + 3, 2, 2, AV_PX_SKIN);
        }
        if (ar <= 20) {
            prect(g, ar, ay_r, 2, 3, AV_PX_OUTFIT_DK);
            prect(g, ar, ay_r + 3, 2, 2, AV_PX_SKIN);
        }
    } else {
        int ax = right ? (tx + tw / 2 - 1) : (tx + tw / 2 - 1);
        prect(g, ax, by + 2, 3, 3, AV_PX_OUTFIT_DK);
        prect(g, ax, by + 5, 3, 2, AV_PX_SKIN);
    }

    /* 4. Sculpted Rounded 12x10 JRPG Head (x=6..17, y=hy..hy+9) */
    prect(g, 7, hy,     10, 1, AV_PX_SKIN_HI); /* lit crown/forehead */
    prect(g, 6, hy + 1, 12, 7, AV_PX_SKIN);    /* main face */
    prect(g, 7, hy + 1, 10, 2, AV_PX_SKIN_HI); /* upper face bounce */
    prect(g, 7, hy + 8, 10, 1, AV_PX_SKIN);    /* cheeks -> jaw */
    prect(g, 8, hy + 9,  8, 1, AV_PX_SKIN_DK); /* softly rounded chin shadow */
    /* Neck shadow under chin */
    prect(g, 10, by, 4, 1, AV_PX_SKIN_DK);

    /* Side ears */
    if (!back && av.hair_style != AV_HAIR_HIJAB) {
        if (front || right) { pset(g, 5, hy + 5, AV_PX_SKIN); pset(g, 5, hy + 6, AV_PX_SKIN_DK); }
        if (front || left)  { pset(g, 18, hy + 5, AV_PX_SKIN); pset(g, 18, hy + 6, AV_PX_SKIN_DK); }
    }

    /* Expressive HD-2D Anime-JRPG Face (3x3 shaded eyes + iris + catchlight + blush + smile!) */
    if (front) {
        if (blinking) {
            prect(g, 7,  hy + 6, 3, 1, AV_PX_INK);
            prect(g, 14, hy + 6, 3, 1, AV_PX_INK);
        } else {
            /* Left eye (x=7..9, y=hy+4..hy+6): bright white sclera + expressive iris + dark pupil */
            prect(g, 7, hy + 4, 3, 3, AV_PX_INK);
            prect(g, 7, hy + 4, 1, 3, AV_PX_EYE_HI);   /* crisp outer white sclera */
            pset(g,  8, hy + 4, AV_PX_EYE_HI);          /* top catchlight glint */
            prect(g, 8, hy + 6, 2, 1, AV_PX_EYE_IRIS);  /* vibrant iris rim */

            /* Right eye (x=14..16, y=hy+4..hy+6) */
            prect(g, 14, hy + 4, 3, 3, AV_PX_INK);
            prect(g, 16, hy + 4, 1, 3, AV_PX_EYE_HI);
            pset(g,  15, hy + 4, AV_PX_EYE_HI);
            prect(g, 14, hy + 6, 2, 1, AV_PX_EYE_IRIS);

            if (av.gender == AV_GEN_FEM) {
                pset(g, 6,  hy + 4, AV_PX_INK); /* delicate outer lash */
                pset(g, 17, hy + 4, AV_PX_INK);
            }
        }
        /* Subtle rosy cheeks + friendly warm smile */
        if (av.age == AV_AGE_KID || av.gender == AV_GEN_FEM) {
            pset(g, 7,  hy + 7, AV_PX_BLUSH);
            pset(g, 16, hy + 7, AV_PX_BLUSH);
        }
        prect(g, 11, hy + 8, 2, 1, AV_PX_SKIN_DK);

        if (av.age == AV_AGE_ELDER) {
            prect(g, 7,  hy + 3, 3, 1, AV_PX_HAIR);
            prect(g, 14, hy + 3, 3, 1, AV_PX_HAIR);
            if (av.gender == AV_GEN_MASC) {
                prect(g, 9, hy + 7, 6, 2, AV_PX_HAIR); /* tidy mustache */
            }
        }
    } else if (left) {
        if (blinking) prect(g, 7, hy + 6, 3, 1, AV_PX_INK);
        else {
            prect(g, 7, hy + 4, 3, 3, AV_PX_INK);
            pset(g,  7, hy + 4, AV_PX_EYE_HI);
            pset(g,  8, hy + 6, AV_PX_EYE_IRIS);
        }
        if (av.age == AV_AGE_KID) prect(g, 7, hy + 7, 2, 1, AV_PX_BLUSH);
    } else if (right) {
        if (blinking) prect(g, 14, hy + 6, 3, 1, AV_PX_INK);
        else {
            prect(g, 14, hy + 4, 3, 3, AV_PX_INK);
            pset(g,  16, hy + 4, AV_PX_EYE_HI);
            pset(g,  15, hy + 6, AV_PX_EYE_IRIS);
        }
        if (av.age == AV_AGE_KID) prect(g, 15, hy + 7, 2, 1, AV_PX_BLUSH);
    }

    /* 5. Top & Front Layered Hair with Glossy Anime Highlight Band & Textured Bangs */
    if (av.hair_style == AV_HAIR_BALD) {
        prect(g, 9, hy + 1, 3, 1, AV_PX_EYE_HI);
    } else if (av.hair_style == AV_HAIR_HIJAB) {
        prect(g, 6, hy - 2, 12, 3, AV_PX_OUTFIT);
        prect(g, 8, hy - 2,  8, 1, AV_PX_OUTFIT_HI);
        prect(g, 5, hy + 1,  2, 9, AV_PX_OUTFIT);
        prect(g, 17, hy + 1, 2, 9, AV_PX_OUTFIT);
        prect(g, 6, hy + 9, 12, 2, AV_PX_OUTFIT_DK);
        prect(g, 9, hy,      6, 1, AV_PX_TRIM);
        if (back) prect(g, 5, hy - 1, 14, 14, AV_PX_OUTFIT);
    } else {
        if (back) {
            prect(g, 6, hy - 2, 12, 11, AV_PX_HAIR);
            prect(g, 8, hy,      8,  2, AV_PX_HAIR_HI);
            prect(g, 6, hy + 7, 12,  2, AV_PX_HAIR_DK);
        } else {
            prect(g, 6, hy - 2, 12, 4, AV_PX_HAIR);
            prect(g, 8, hy - 1,  8, 1, AV_PX_HAIR_HI); /* anime crown shine */
            prect(g, 6, hy + 2,  2, 2, AV_PX_HAIR_DK);
            prect(g, 16, hy + 2, 2, 2, AV_PX_HAIR_DK);
            /* Natural layered JRPG bangs */
            if (front) {
                prect(g, 7,  hy + 2, 2, 2, AV_PX_HAIR);
                pset(g,  11, hy + 2, AV_PX_HAIR);
                prect(g, 14, hy + 2, 2, 2, AV_PX_HAIR);
            }
        }

        switch (av.hair_style) {
        case AV_HAIR_SPIKY:
            prect(g, 5,  hy - 3, 2, 2, AV_PX_HAIR);
            prect(g, 9,  hy - 4, 2, 3, AV_PX_HAIR_HI);
            prect(g, 13, hy - 4, 2, 3, AV_PX_HAIR);
            prect(g, 17, hy - 3, 2, 2, AV_PX_HAIR);
            if (!back) {
                pset(g, 8,  hy + 3, AV_PX_HAIR_DK);
                pset(g, 12, hy + 3, AV_PX_HAIR);
                pset(g, 15, hy + 3, AV_PX_HAIR_DK);
            }
            break;
        case AV_HAIR_CURLY:
            prect(g, 5, hy - 2, 14, 4, AV_PX_HAIR);
            prect(g, 7, hy - 3, 3, 2, AV_PX_HAIR_HI);
            prect(g, 14, hy - 3, 3, 2, AV_PX_HAIR_HI);
            prect(g, 4, hy + 2, 2, 5, AV_PX_HAIR);
            prect(g, 18, hy + 2, 2, 5, AV_PX_HAIR);
            break;
        case AV_HAIR_BOB:
            prect(g, 5,  hy, 2, 9, AV_PX_HAIR);
            prect(g, 17, hy, 2, 9, AV_PX_HAIR);
            prect(g, 6,  hy + 8, 2, 1, AV_PX_HAIR_DK);
            prect(g, 16, hy + 8, 2, 1, AV_PX_HAIR_DK);
            break;
        case AV_HAIR_BUN:
            prect(g, 9,  hy - 5, 6, 3, AV_PX_HAIR);
            prect(g, 10, hy - 5, 4, 1, AV_PX_HAIR_HI);
            prect(g, 9,  hy - 2, 6, 1, AV_PX_OUTFIT_HI);
            break;
        case AV_HAIR_FADE:
            prect(g, 6, hy - 4, 12, 4, AV_PX_HAIR);
            prect(g, 8, hy - 4,  8, 1, AV_PX_HAIR_HI);
            prect(g, 6, hy,     12, 2, AV_PX_HAIR_DK);
            break;
        case AV_HAIR_AFRO:
            prect(g, 4, hy - 4, 16, 5, AV_PX_HAIR);
            prect(g, 6, hy - 5, 12, 2, AV_PX_HAIR_HI);
            prect(g, 3, hy,      3, 5, AV_PX_HAIR);
            prect(g, 18, hy,     3, 5, AV_PX_HAIR);
            break;
        case AV_HAIR_LOCS:
            /* Rich textured shoulder-length locs framing the face with subtle braid sheen */
            prect(g, 4,  hy - 1, 3, 12, AV_PX_HAIR);
            prect(g, 17, hy - 1, 3, 12, AV_PX_HAIR);
            pset(g,  5,  hy + 2, AV_PX_HAIR_HI); pset(g, 5, hy + 6, AV_PX_HAIR_HI);
            pset(g,  18, hy + 2, AV_PX_HAIR_HI); pset(g, 18, hy + 6, AV_PX_HAIR_HI);
            pset(g,  4,  hy + 4, AV_PX_HAIR_DK); pset(g, 19, hy + 4, AV_PX_HAIR_DK);
            break;
        case AV_HAIR_LONG:
            prect(g, 5,  hy, 2, 11, AV_PX_HAIR);
            prect(g, 17, hy, 2, 11, AV_PX_HAIR);
            pset(g,  5,  hy + 3, AV_PX_HAIR_HI);
            pset(g,  18, hy + 3, AV_PX_HAIR_HI);
            break;
        default:
            break;
        }
    }

    /* 6. Detailed Amusement Park Accessories */
    switch (av.accessory) {
    case AV_ACC_PARK_EARS:
        prect(g, 3,  hy - 5, 5, 5, AV_PX_ACC);
        prect(g, 4,  hy - 4, 3, 3, AV_PX_ACC2);
        prect(g, 16, hy - 5, 5, 5, AV_PX_ACC);
        prect(g, 17, hy - 4, 3, 3, AV_PX_ACC2);
        prect(g, 8,  hy - 2, 8, 1, AV_PX_ACC);
        if (av.gender == AV_GEN_FEM) {
            prect(g, 10, hy - 3, 4, 2, AV_PX_ACC2);
            prect(g, 11, hy - 3, 2, 1, AV_PX_EYE_HI);
        }
        break;
    case AV_ACC_CAP:
        prect(g, 6, hy - 3, 12, 3, AV_PX_ACC);
        prect(g, 8, hy - 3,  8, 1, AV_PX_ACC2);
        if (front || right) prect(g, 6, hy, 14, 2, AV_PX_OUTFIT_DK);
        else                prect(g, 4, hy, 14, 2, AV_PX_OUTFIT_DK);
        break;
    case AV_ACC_GLASSES:
        if (front) {
            prect(g, 6,  hy + 4, 5, 3, AV_PX_ACC);
            prect(g, 13, hy + 4, 5, 3, AV_PX_ACC);
            prect(g, 11, hy + 5, 2, 1, AV_PX_ACC);
            prect(g, 7,  hy + 5, 3, 1, AV_PX_INK);
            prect(g, 14, hy + 5, 3, 1, AV_PX_INK);
            pset(g,  7,  hy + 4, AV_PX_EYE_HI);
            pset(g,  14, hy + 4, AV_PX_EYE_HI);
        } else if (side) {
            prect(g, left ? 6 : 13, hy + 4, 5, 3, AV_PX_ACC);
        }
        break;
    case AV_ACC_BOW:
        prect(g, 7,  hy - 4, 4, 3, AV_PX_ACC);
        prect(g, 13, hy - 4, 4, 3, AV_PX_ACC);
        prect(g, 11, hy - 3, 2, 2, AV_PX_ACC2);
        break;
    case AV_ACC_CROWN:
        prect(g, 7, hy - 3, 10, 3, AV_PX_ACC);
        prect(g, 7, hy - 5,  2, 2, AV_PX_ACC);
        prect(g, 11, hy - 5, 2, 2, AV_PX_ACC);
        prect(g, 15, hy - 5, 2, 2, AV_PX_ACC);
        prect(g, 11, hy - 2, 2, 2, AV_PX_ACC2);
        break;
    case AV_ACC_BANDANA:
        prect(g, 6,  hy,     12, 2, AV_PX_ACC);
        prect(g, 18, hy + 1,  3, 2, AV_PX_ACC);
        prect(g, 19, hy + 3,  2, 2, AV_PX_ACC);
        break;
    case AV_ACC_SHADES:
        if (front) {
            prect(g, 6,  hy + 4, 12, 3, AV_PX_ACC);
            prect(g, 7,  hy + 4,  2, 1, AV_PX_ACC2);
            prect(g, 14, hy + 4,  2, 1, AV_PX_ACC2);
        } else if (side) {
            prect(g, left ? 6 : 13, hy + 4, 5, 3, AV_PX_ACC);
        }
        break;
    default:
        break;
    }

    /* 7. Crisp 1-Pixel 16-Bit JRPG Outer Silhouette Outline */
    uint8_t src[CART_AVATAR_H][CART_AVATAR_W];
    memcpy(src, g, sizeof(src));
    for (int y = 0; y < CART_AVATAR_H; y++) {
        for (int x = 0; x < CART_AVATAR_W; x++) {
            if (src[y][x] != AV_PX_NONE) continue;
            bool adj = (x > 0 && src[y][x - 1] != AV_PX_NONE) ||
                       (x + 1 < CART_AVATAR_W && src[y][x + 1] != AV_PX_NONE) ||
                       (y > 0 && src[y - 1][x] != AV_PX_NONE) ||
                       (y + 1 < CART_AVATAR_H && src[y + 1][x] != AV_PX_NONE);
            if (adj) g[y][x] = AV_PX_INK;
        }
    }
}
