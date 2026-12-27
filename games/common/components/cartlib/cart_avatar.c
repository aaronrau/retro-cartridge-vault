// Portable Studio-Grade 48x60 Native Anime 16-Bit JRPG Pixel Avatar Engine & 32-bit DNA Codec.
// Modeled off dedicated 4-direction anime pixel-art turnaround sheets (Front, Back, Left/Right Profile + Walk):
//   - Crisp sculpted anime jawline, 5x6 glossy eyes with dual catchlights, eyebrows, blush & curved smile
//   - True anime side profile (projecting nose/lips/chin, single side-facing eye, ear, sweeping bangs, stride!)
//   - Rich back views (layered hair shine bands, collars, jacket yokes, pockets, heels & wagging pet tails!)
//   - True quadruped side-profile + sitting front/back for all 12 Dog & Cat breeds!
//   - Zero heap & zero big stack arrays (in-place 1px outer silhouette ink outline!).
#include "cart_avatar.h"

#include <stdio.h>
#include <stdlib.h>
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
    if (av->gender     >= AV_GEN_COUNT)    av->gender     = AV_GEN_NB;
    if (av->gender == AV_GEN_PET) {
        if (av->hair_style >= AV_PET_COUNT) av->hair_style = AV_PET_SHIBA;
    } else {
        if (av->hair_style >= AV_HAIR_COUNT) av->hair_style = AV_HAIR_SHORT;
    }
    if (av->hair_color >= AV_HCOL_COUNT)   av->hair_color = AV_HCOL_BLACK;
    if (av->body       >= AV_BODY_COUNT)   av->body       = AV_BODY_AVERAGE;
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
    if (av->gender == AV_GEN_PET) av->gender = AV_GEN_NB;
    av->demo = demo % AV_DEMO_COUNT;
    switch (av->demo) {
    case AV_DEMO_EAST_ASIAN:
        av->skin = AV_SKIN_PEACH;
        av->hair_style = (av->gender == AV_GEN_FEM) ? AV_HAIR_LONG : AV_HAIR_SPIKY;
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

void cart_avatar_apply_pet(cart_avatar_t *av, uint8_t breed)
{
    if (!av) return;
    breed %= AV_PET_COUNT;
    av->gender     = AV_GEN_PET;
    av->demo       = AV_DEMO_CUSTOM;
    av->hair_style = breed;
    av->accessory  = AV_ACC_NONE;
    switch (breed) {
    case AV_PET_SHIBA:
        av->hair_color = AV_HCOL_AUBURN;
        av->skin       = AV_SKIN_PORCELAIN;
        av->body       = AV_BODY_AVERAGE;
        av->outfit     = AV_OUTFIT_RED;
        break;
    case AV_PET_CORGI:
        av->hair_color = AV_HCOL_CHESTNUT;
        av->skin       = AV_SKIN_PORCELAIN;
        av->body       = AV_BODY_BROAD;
        av->outfit     = AV_OUTFIT_TEAL;
        break;
    case AV_PET_GOLDEN:
        av->hair_color = AV_HCOL_BLONDE;
        av->skin       = AV_SKIN_PEACH;
        av->body       = AV_BODY_AVERAGE;
        av->outfit     = AV_OUTFIT_BLUE;
        break;
    case AV_PET_HUSKY:
        av->hair_color = AV_HCOL_SILVER;
        av->skin       = AV_SKIN_PORCELAIN;
        av->body       = AV_BODY_BROAD;
        av->outfit     = AV_OUTFIT_BLUE;
        break;
    case AV_PET_POODLE:
        av->hair_color = AV_HCOL_PINK;
        av->skin       = AV_SKIN_PORCELAIN;
        av->body       = AV_BODY_SLIM;
        av->outfit     = AV_OUTFIT_PURPLE;
        break;
    case AV_PET_PUG:
        av->hair_color = AV_HCOL_BLONDE;
        av->skin       = AV_SKIN_GOLDEN;
        av->body       = AV_BODY_PLUS;
        av->outfit     = AV_OUTFIT_ORANGE;
        break;
    case AV_PET_TABBY:
        av->hair_color = AV_HCOL_AUBURN;
        av->skin       = AV_SKIN_PEACH;
        av->body       = AV_BODY_AVERAGE;
        av->outfit     = AV_OUTFIT_RED;
        break;
    case AV_PET_TUXEDO:
        av->hair_color = AV_HCOL_BLACK;
        av->skin       = AV_SKIN_PORCELAIN;
        av->body       = AV_BODY_SLIM;
        av->outfit     = AV_OUTFIT_RED;
        break;
    case AV_PET_CALICO:
        av->hair_color = AV_HCOL_SILVER;
        av->skin       = AV_SKIN_PORCELAIN;
        av->body       = AV_BODY_AVERAGE;
        av->outfit     = AV_OUTFIT_PINK;
        break;
    case AV_PET_SIAMESE:
        av->hair_color = AV_HCOL_BLONDE;
        av->skin       = AV_SKIN_PORCELAIN;
        av->body       = AV_BODY_SLIM;
        av->outfit     = AV_OUTFIT_PURPLE;
        break;
    case AV_PET_PERSIAN:
        av->hair_color = AV_HCOL_SILVER;
        av->skin       = AV_SKIN_PORCELAIN;
        av->body       = AV_BODY_PLUS;
        av->outfit     = AV_OUTFIT_PINK;
        break;
    case AV_PET_VOID_CAT:
    default:
        av->hair_color = AV_HCOL_BLACK;
        av->skin       = AV_SKIN_EBONY;
        av->body       = AV_BODY_SLIM;
        av->outfit     = AV_OUTFIT_GOLD;
        break;
    }
    cart_avatar_sanitize(av);
}

int cart_av_preset_count(void)
{
    return (AV_DEMO_COUNT - 1) + AV_PET_COUNT; /* 7 Human + 6 Dog + 6 Cat = 19 presets */
}

int cart_av_preset_index(const cart_avatar_t *av)
{
    if (!av) return 0;
    if (av->gender == AV_GEN_PET) {
        return (AV_DEMO_COUNT - 1) + (int)(av->hair_style % AV_PET_COUNT);
    }
    if (av->demo < (AV_DEMO_COUNT - 1)) return (int)av->demo;
    return -1;
}

void cart_avatar_apply_preset(cart_avatar_t *av, int idx)
{
    if (!av) return;
    int total = cart_av_preset_count();
    idx = ((idx % total) + total) % total;
    if (idx < (AV_DEMO_COUNT - 1)) {
        cart_avatar_apply_demo(av, (uint8_t)idx);
    } else {
        cart_avatar_apply_pet(av, (uint8_t)(idx - (AV_DEMO_COUNT - 1)));
    }
}

const char *cart_av_pet_label(uint8_t breed)
{
    static const char *const L[AV_PET_COUNT] = {
        "SHIBA", "CORGI", "GOLDEN", "HUSKY", "POODLE", "PUG",
        "TABBY", "TUXEDO", "CALICO", "SIAMESE", "PERSIAN", "VOID CAT"
    };
    return L[breed < AV_PET_COUNT ? breed : 0];
}

const char *cart_av_pet_preset_label(uint8_t breed)
{
    static const char *const L[AV_PET_COUNT] = {
        "SHIBA DOG", "CORGI DOG", "GOLDEN", "HUSKY DOG", "POODLE", "PUG DOG",
        "TABBY CAT", "TUX CAT", "CALICO", "SIAMESE", "PERSIAN", "BLACK CAT"
    };
    return L[breed < AV_PET_COUNT ? breed : 0];
}

const char *cart_av_preset_label(const cart_avatar_t *av)
{
    if (!av) return "CUSTOM";
    if (av->gender == AV_GEN_PET) return cart_av_pet_preset_label(av->hair_style);
    return cart_av_demo_label(av->demo);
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
    av->age       = (uint8_t)(xorshift32(&r) % AV_AGE_COUNT);
    av->body      = (uint8_t)(xorshift32(&r) % AV_BODY_COUNT);
    av->outfit    = (uint8_t)(xorshift32(&r) % AV_OUTFIT_COUNT);
    av->accessory = (uint8_t)(xorshift32(&r) % AV_ACC_COUNT);
    if ((xorshift32(&r) & 3u) == 0) {
        uint8_t breed = (uint8_t)(xorshift32(&r) % AV_PET_COUNT);
        cart_avatar_apply_pet(av, breed);
        av->outfit = (uint8_t)(xorshift32(&r) % AV_OUTFIT_COUNT);
        av->accessory = ((xorshift32(&r) & 1u) == 0) ? AV_ACC_NONE : (uint8_t)(xorshift32(&r) % AV_ACC_COUNT);
    } else {
        av->gender = (uint8_t)(xorshift32(&r) % (AV_GEN_COUNT - 1));
        uint8_t demo = (uint8_t)(xorshift32(&r) % (AV_DEMO_COUNT - 1));
        cart_avatar_apply_demo(av, demo);
        if ((xorshift32(&r) & 3u) == 0) av->hair_style = (uint8_t)(xorshift32(&r) % AV_HAIR_COUNT);
        if ((xorshift32(&r) & 3u) == 0) av->hair_color = (uint8_t)(xorshift32(&r) % AV_HCOL_COUNT);
    }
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
    static const char *const L[AV_GEN_COUNT] = {"FEM", "MASC", "NB", "PET"};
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

/* Warm, lush 16-bit anime cel-shading ramps tuned directly from our reference sheets */
uint16_t cart_av_skin_tone_rgb565(uint8_t skin, uint8_t tone)
{
    static const uint8_t HI[AV_SKIN_COUNT][3] = {
        {255, 244, 236}, {255, 232, 208}, {252, 218, 174}, {238, 198, 152},
        {220, 168, 118}, {190, 130,  86}, {150,  98,  66}, {112,  74,  54},
    };
    static const uint8_t BASE[AV_SKIN_COUNT][3] = {
        {252, 224, 208}, {248, 204, 172}, {236, 188, 138}, {214, 168, 120},
        {192, 136,  86}, {158,  98,  58}, {118,  70,  42}, { 82,  48,  32},
    };
    static const uint8_t SHD[AV_SKIN_COUNT][3] = {
        {214, 168, 152}, {208, 148, 118}, {192, 136,  90}, {168, 118,  74},
        {144,  90,  50}, {112,  62,  32}, { 78,  40,  22}, { 48,  26,  16},
    };
    uint8_t i = skin < AV_SKIN_COUNT ? skin : 1;
    const uint8_t *c = (tone == 0) ? HI[i] : (tone == 2 ? SHD[i] : BASE[i]);
    return mk565(c[0], c[1], c[2]);
}

uint16_t cart_av_hair_tone_rgb565(uint8_t hcol, uint8_t tone)
{
    static const uint8_t HI[AV_HCOL_COUNT][3] = {
        { 98, 108, 136}, {148, 102,  68}, {228, 156,  88}, {255, 244, 168},
        {252, 176,  88}, {246, 250, 255}, {136, 226, 255}, {255, 168, 224},
    };
    static const uint8_t BASE[AV_HCOL_COUNT][3] = {
        { 46,  52,  72}, { 92,  60,  38}, {182, 108,  52}, {244, 206,  88},
        {234, 142,  62}, {208, 216, 236}, { 56, 168, 248}, {238,  96, 178},
    };
    static const uint8_t SHD[AV_HCOL_COUNT][3] = {
        { 26,  30,  46}, { 54,  34,  20}, {126,  66,  28}, {188, 144,  42},
        {176,  92,  34}, {142, 154, 178}, { 26, 102, 180}, {168,  46, 118},
    };
    uint8_t i = hcol < AV_HCOL_COUNT ? hcol : 0;
    const uint8_t *c = (tone == 0) ? HI[i] : (tone == 2 ? SHD[i] : BASE[i]);
    return mk565(c[0], c[1], c[2]);
}

uint16_t cart_av_outfit_tone_rgb565(uint8_t outfit, uint8_t tone)
{
    static const uint8_t HI[AV_OUTFIT_COUNT][3] = {
        {255, 118, 124}, {116, 186, 255}, {122, 244, 162}, {255, 234, 124},
        {204, 146, 255}, {108, 242, 220}, {255, 182, 104}, {255, 172, 214},
    };
    static const uint8_t BASE[AV_OUTFIT_COUNT][3] = {
        {222,  56,  68}, { 54, 134, 228}, { 58, 198, 106}, {244, 194,  50},
        {156,  84, 236}, { 40, 198, 174}, {244, 132,  40}, {242, 118, 172},
    };
    static const uint8_t SHD[AV_OUTFIT_COUNT][3] = {
        {142,  26,  38}, { 28,  76, 152}, { 26, 118,  60}, {174, 122,  18},
        { 90,  38, 152}, { 18, 108,  96}, {162,  68,  16}, {182,  66, 118},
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
    bool pet = (av->gender == AV_GEN_PET);
    switch (token) {
    case AV_PX_INK:       return pet ? mk565(34, 24, 26) : mk565(24, 22, 38);
    case AV_PX_SKIN_HI:   return cart_av_skin_tone_rgb565(av->skin, 0);
    case AV_PX_SKIN:      return cart_av_skin_tone_rgb565(av->skin, 1);
    case AV_PX_SKIN_DK:   return cart_av_skin_tone_rgb565(av->skin, 2);
    case AV_PX_BLUSH:
        if (!pet && av->skin >= AV_SKIN_CHESTNUT) return mk565(172, 78, 72);
        return mk565(248, 140, 154);
    case AV_PX_EYE_HI:    return mk565(254, 254, 255);
    case AV_PX_EYE_IRIS:
        if (pet) {
            switch (av->hair_style) {
            case AV_PET_HUSKY:    return mk565(64, 206, 255);
            case AV_PET_SIAMESE:  return mk565(56, 152, 248);
            case AV_PET_TUXEDO:   return mk565(62, 224, 118);
            case AV_PET_VOID_CAT: return mk565(255, 206, 52);
            case AV_PET_TABBY:
            case AV_PET_CALICO:
            case AV_PET_PERSIAN:  return mk565(224, 148, 48);
            default:              return mk565(96, 62, 38);
            }
        }
        if (av->demo == AV_DEMO_EUROPEAN) return mk565(58, 148, 232);
        if (av->hair_color == AV_HCOL_BLUE) return mk565(46, 186, 242);
        if (av->hair_color == AV_HCOL_PINK) return mk565(214, 78, 156);
        if (av->gender == AV_GEN_MASC && av->outfit == AV_OUTFIT_BLUE) return mk565(56, 128, 212);
        return mk565(64, 72, 108); /* Deep glossy anime iris */
    case AV_PX_HAIR_HI:   return cart_av_hair_tone_rgb565(av->hair_color, 0);
    case AV_PX_HAIR:      return cart_av_hair_tone_rgb565(av->hair_color, 1);
    case AV_PX_HAIR_DK:   return cart_av_hair_tone_rgb565(av->hair_color, 2);
    case AV_PX_OUTFIT_HI: return cart_av_outfit_tone_rgb565(av->outfit, 0);
    case AV_PX_OUTFIT:    return cart_av_outfit_tone_rgb565(av->outfit, 1);
    case AV_PX_OUTFIT_DK: return cart_av_outfit_tone_rgb565(av->outfit, 2);
    case AV_PX_TRIM:      return pet ? mk565(255, 220, 74)  : mk565(248, 248, 254);
    case AV_PX_TRIM_DK:   return pet ? mk565(196, 138, 26)  : mk565(198, 206, 224);
    case AV_PX_PANTS_HI:  return pet ? mk565(255, 250, 236) : mk565(84, 102, 148);
    case AV_PX_PANTS:     return pet ? mk565(246, 234, 206) : mk565(58, 72, 112);
    case AV_PX_PANTS_DK:  return pet ? mk565(64, 48, 52)    : mk565(36, 44, 72);
    case AV_PX_BOOT_HI:   return pet ? mk565(246, 156, 78)  : mk565(126, 94, 82);
    case AV_PX_BOOT:      return pet ? mk565(222, 114, 46)  : mk565(88, 62, 56);
    case AV_PX_BOOT_DK:   return pet ? mk565(146, 68, 28)   : mk565(52, 36, 36);
    case AV_PX_ACC:
        switch (av->accessory) {
        case AV_ACC_CROWN:   return mk565(255, 214, 62);
        case AV_ACC_BOW:     return mk565(248, 126, 166);
        case AV_ACC_BANDANA: return mk565(234, 58, 68);
        case AV_ACC_CAP:     return cart_av_outfit_tone_rgb565(av->outfit, 1);
        case AV_ACC_GLASSES: return mk565(96, 232, 248);
        case AV_ACC_SHADES:  return mk565(26, 32, 52);
        default:             return mk565(42, 42, 62);
        }
    case AV_PX_ACC2:
        switch (av->accessory) {
        case AV_ACC_PARK_EARS: return mk565(248, 112, 158);
        case AV_ACC_CROWN:     return mk565(72, 232, 248);
        case AV_ACC_BOW:       return mk565(255, 186, 210);
        case AV_ACC_CAP:       return mk565(252, 248, 236);
        default:               return mk565(254, 254, 255);
        }
    case AV_PX_ACC_DK:
        switch (av->accessory) {
        case AV_ACC_CROWN:   return mk565(184, 132, 22);
        case AV_ACC_BOW:     return mk565(188, 66, 108);
        case AV_ACC_BANDANA: return mk565(156, 28, 38);
        case AV_ACC_CAP:     return cart_av_outfit_tone_rgb565(av->outfit, 2);
        default:             return mk565(24, 22, 38);
        }
    default: return 0;
    }
}

/* =========================================================================
 * Crisp 48x60 Pixel-Art Canvas Primitives (Zero Stack Allocation)
 * ========================================================================= */
typedef uint8_t av_grid_t[CART_AVATAR_H][CART_AVATAR_W];

static inline void pset(av_grid_t g, int x, int y, uint8_t tok)
{
    if (x >= 1 && x < CART_AVATAR_W - 1 && y >= 1 && y < CART_AVATAR_H - 1) g[y][x] = tok;
}

static inline void phspan(av_grid_t g, int y, int x0, int x1, uint8_t tok)
{
    if (y < 1 || y >= CART_AVATAR_H - 1) return;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (x0 < 1) x0 = 1;
    if (x1 >= CART_AVATAR_W - 1) x1 = CART_AVATAR_W - 2;
    for (int x = x0; x <= x1; x++) g[y][x] = tok;
}

static void prect(av_grid_t g, int x, int y, int w, int h, uint8_t tok)
{
    for (int ry = y; ry < y + h; ry++) phspan(g, ry, x, x + w - 1, tok);
}

static void poval(av_grid_t g, int cx, int cy, int rx, int ry, uint8_t tok)
{
    if (rx <= 0 || ry <= 0) return;
    int rx2 = rx * rx, ry2 = ry * ry, lim = rx2 * ry2;
    for (int dy = -ry; dy <= ry; dy++) {
        for (int dx = -rx; dx <= rx; dx++) {
            if (dx * dx * ry2 + dy * dy * rx2 <= lim) pset(g, cx + dx, cy + dy, tok);
        }
    }
}

static void ptri(av_grid_t g, int x0, int y0, int x1, int y1, int x2, int y2, uint8_t tok)
{
    int minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    int maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    int maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            int a = (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0);
            int b = (x2 - x1) * (y - y1) - (y2 - y1) * (x - x1);
            int c = (x0 - x2) * (y - y2) - (y0 - y2) * (x - x2);
            if ((a >= 0 && b >= 0 && c >= 0) || (a <= 0 && b <= 0 && c <= 0)) {
                pset(g, x, y, tok);
            }
        }
    }
}

static void pline(av_grid_t g, int x0, int y0, int x1, int y1, uint8_t tok)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        pset(g, x0, y0, tok);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void pthick_line(av_grid_t g, int x0, int y0, int x1, int y1, int rad, uint8_t tok)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        poval(g, x0, y0, rad, rad, tok);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Mirror entire 48x60 canvas horizontally (turns hand-sculpted LEFT profile into exact RIGHT profile!) */
static void pmirror_x(av_grid_t g)
{
    for (int y = 0; y < CART_AVATAR_H; y++) {
        for (int x = 0; x < CART_AVATAR_W / 2; x++) {
            uint8_t tmp = g[y][x];
            g[y][x] = g[y][CART_AVATAR_W - 1 - x];
            g[y][CART_AVATAR_W - 1 - x] = tmp;
        }
    }
}

/* Zero-stack-memory 1px crisp outer anime ink silhouette outline using sentinel bit 0x80 */
static void poutline(av_grid_t g)
{
    for (int y = 0; y < CART_AVATAR_H; y++) {
        for (int x = 0; x < CART_AVATAR_W; x++) {
            if (g[y][x] != AV_PX_NONE) continue;
            bool adj = (x > 0 && g[y][x - 1] != AV_PX_NONE && !(g[y][x - 1] & 0x80u)) ||
                       (x + 1 < CART_AVATAR_W && g[y][x + 1] != AV_PX_NONE && !(g[y][x + 1] & 0x80u)) ||
                       (y > 0 && g[y - 1][x] != AV_PX_NONE && !(g[y - 1][x] & 0x80u)) ||
                       (y + 1 < CART_AVATAR_H && g[y + 1][x] != AV_PX_NONE && !(g[y + 1][x] & 0x80u));
            if (adj) g[y][x] = (uint8_t)(AV_PX_INK | 0x80u);
        }
    }
    for (int y = 0; y < CART_AVATAR_H; y++) {
        for (int x = 0; x < CART_AVATAR_W; x++) {
            if (g[y][x] & 0x80u) g[y][x] = AV_PX_INK;
        }
    }
}

/* =========================================================================
 * 1. STUDIO-GRADE 48x60 ANIME PETS (6 Dogs + 6 Cats)
 * Modeled directly from ref_anime_pets_4dir:
 *   - Front: big glossy 5x5 anime eyes, sculpted ears, bandana/bell collar, sitting front & hind paws!
 *   - Back: tied bandana knot / collar, breed stripes/patches, big curled or tall S-curved wagging tail!
 *   - Left/Right Side: TRUE quadruped anime side profile with projecting muzzle, 2 layered ears,
 *     draped bandana/bell, horizontal torso, 4 animated trotting legs & curling tail!
 * ========================================================================= */
static void draw_pet_ear_front(av_grid_t g, uint8_t breed, int hy, bool back)
{
    switch (breed) {
    case AV_PET_SHIBA:
        /* Sharp upright triangular Shiba ears with warm pink/cream inner */
        ptri(g, 11, hy + 5, 12, hy - 5, 20, hy + 1, AV_PX_HAIR);
        ptri(g, 36, hy + 5, 35, hy - 5, 27, hy + 1, AV_PX_HAIR);
        pline(g, 12, hy - 5, 19, hy, AV_PX_HAIR_HI);
        pline(g, 35, hy - 5, 28, hy, AV_PX_HAIR_HI);
        if (!back) {
            ptri(g, 13, hy + 3, 13, hy - 2, 18, hy + 1, AV_PX_BLUSH);
            ptri(g, 34, hy + 3, 34, hy - 2, 29, hy + 1, AV_PX_BLUSH);
            pset(g, 14, hy + 1, AV_PX_PANTS_HI);
            pset(g, 33, hy + 1, AV_PX_PANTS_HI);
        } else {
            ptri(g, 13, hy + 3, 13, hy - 2, 17, hy + 1, AV_PX_HAIR_DK);
            ptri(g, 34, hy + 3, 34, hy - 2, 30, hy + 1, AV_PX_HAIR_DK);
        }
        break;
    case AV_PET_CORGI:
        /* HUGE adorable upright Corgi bat ears */
        ptri(g, 9,  hy + 6, 8,  hy - 7, 20, hy + 1, AV_PX_HAIR);
        ptri(g, 38, hy + 6, 39, hy - 7, 27, hy + 1, AV_PX_HAIR);
        pline(g, 9, hy - 6, 19, hy, AV_PX_HAIR_HI);
        pline(g, 38, hy - 6, 28, hy, AV_PX_HAIR_HI);
        if (!back) {
            ptri(g, 11, hy + 4, 10, hy - 4, 18, hy + 1, AV_PX_BLUSH);
            ptri(g, 36, hy + 4, 37, hy - 4, 29, hy + 1, AV_PX_BLUSH);
            ptri(g, 12, hy + 3, 12, hy - 1, 16, hy + 1, AV_PX_PANTS_HI);
            ptri(g, 35, hy + 3, 35, hy - 1, 31, hy + 1, AV_PX_PANTS_HI);
        }
        break;
    case AV_PET_GOLDEN:
        /* Soft floppy golden ears framing cheeks */
        poval(g, 10, hy + 10, 4, 8, AV_PX_HAIR_DK);
        poval(g, 11, hy + 9,  3, 6, AV_PX_HAIR);
        poval(g, 37, hy + 10, 4, 8, AV_PX_HAIR_DK);
        poval(g, 36, hy + 9,  3, 6, AV_PX_HAIR);
        break;
    case AV_PET_HUSKY:
        /* Tall wolf ears with charcoal rim & snow-white inner */
        ptri(g, 11, hy + 5, 13, hy - 7, 20, hy + 1, AV_PX_PANTS_DK);
        ptri(g, 36, hy + 5, 34, hy - 7, 27, hy + 1, AV_PX_PANTS_DK);
        if (!back) {
            ptri(g, 13, hy + 3, 14, hy - 4, 18, hy + 1, AV_PX_PANTS_HI);
            ptri(g, 34, hy + 3, 33, hy - 4, 29, hy + 1, AV_PX_PANTS_HI);
        }
        break;
    case AV_PET_POODLE:
        /* Puffy cloud ears + curly pom-pom crown */
        poval(g, 9,  hy + 10, 5, 8, AV_PX_HAIR);
        poval(g, 9,  hy + 8,  3, 4, AV_PX_HAIR_HI);
        poval(g, 38, hy + 10, 5, 8, AV_PX_HAIR);
        poval(g, 38, hy + 8,  3, 4, AV_PX_HAIR_HI);
        poval(g, 24, hy - 1, 10, 5, AV_PX_HAIR);
        poval(g, 20, hy - 2,  4, 3, AV_PX_HAIR_HI);
        poval(g, 27, hy - 2,  4, 3, AV_PX_HAIR_HI);
        break;
    case AV_PET_PUG:
        /* Cute folded velvety charcoal button ears */
        ptri(g, 9,  hy + 9, 10, hy, 18, hy + 2, AV_PX_PANTS_DK);
        ptri(g, 38, hy + 9, 37, hy, 29, hy + 2, AV_PX_PANTS_DK);
        break;
    case AV_PET_PERSIAN:
        /* Tiny plush round ears + extra-fluffy lion cheek ruff */
        poval(g, 14, hy + 1, 4, 4, AV_PX_HAIR);
        poval(g, 33, hy + 1, 4, 4, AV_PX_HAIR);
        if (!back) { poval(g, 14, hy + 1, 2, 2, AV_PX_BLUSH); poval(g, 33, hy + 1, 2, 2, AV_PX_BLUSH); }
        break;
    default: {
        /* Sleek pointed anime Cat ears (Tabby, Tuxedo, Calico, Siamese, Void) */
        uint8_t el = (breed == AV_PET_CALICO) ? AV_PX_BOOT
                   : (breed == AV_PET_SIAMESE ? AV_PX_PANTS_DK : AV_PX_HAIR);
        uint8_t er = (breed == AV_PET_CALICO || breed == AV_PET_SIAMESE) ? AV_PX_PANTS_DK : AV_PX_HAIR;
        uint8_t ei = (breed == AV_PET_SIAMESE) ? AV_PX_HAIR_DK : AV_PX_BLUSH;
        ptri(g, 10, hy + 6, 11, hy - 6, 20, hy + 1, el);
        ptri(g, 37, hy + 6, 36, hy - 6, 27, hy + 1, er);
        if (!back) {
            ptri(g, 12, hy + 4, 12, hy - 3, 18, hy + 1, ei);
            ptri(g, 35, hy + 4, 35, hy - 3, 29, hy + 1, ei);
            pset(g, 13, hy + 1, AV_PX_PANTS_HI);
            pset(g, 34, hy + 1, AV_PX_PANTS_HI);
        }
        break;
    }
    }
}

static void draw_pet_accessory(av_grid_t g, const cart_avatar_t *av, int cx, int hy, bool front, bool side)
{
    switch (av->accessory) {
    case AV_ACC_CROWN:
        prect(g, cx - 7, hy - 4, 14, 5, AV_PX_ACC);
        ptri(g, cx - 7, hy - 4, cx - 6, hy - 8, cx - 3, hy - 4, AV_PX_ACC);
        ptri(g, cx - 2, hy - 4, cx,     hy - 9, cx + 2, hy - 4, AV_PX_ACC);
        ptri(g, cx + 3, hy - 4, cx + 6, hy - 8, cx + 7, hy - 4, AV_PX_ACC);
        phspan(g, hy, cx - 7, cx + 6, AV_PX_ACC_DK);
        prect(g, cx - 1, hy - 3, 2, 2, AV_PX_ACC2);
        break;
    case AV_ACC_BOW:
        poval(g, cx - 5, hy - 2, 4, 3, AV_PX_ACC);
        poval(g, cx + 5, hy - 2, 4, 3, AV_PX_ACC);
        pset(g,  cx - 6, hy - 3, AV_PX_ACC2);
        pset(g,  cx + 5, hy - 3, AV_PX_ACC2);
        poval(g, cx,     hy - 2, 2, 2, AV_PX_ACC_DK);
        pset(g,  cx,     hy - 2, AV_PX_ACC2);
        break;
    case AV_ACC_CAP:
        poval(g, cx, hy - 1, 9, 4, AV_PX_ACC);
        phspan(g, hy - 3, cx - 5, cx + 5, AV_PX_ACC2);
        if (side) phspan(g, hy + 1, cx - 12, cx + 6, AV_PX_ACC_DK);
        else      phspan(g, hy + 1, cx - 9,  cx + 9, AV_PX_ACC_DK);
        break;
    case AV_ACC_GLASSES:
        if (front) {
            prect(g, 13, hy + 7, 8, 6, AV_PX_ACC);
            prect(g, 27, hy + 7, 8, 6, AV_PX_ACC);
            phspan(g, hy + 9, 21, 26, AV_PX_ACC);
            prect(g, 14, hy + 8, 6, 4, AV_PX_INK);
            prect(g, 28, hy + 8, 6, 4, AV_PX_INK);
            pset(g,  15, hy + 9, AV_PX_EYE_HI);
            pset(g,  29, hy + 9, AV_PX_EYE_HI);
        }
        break;
    case AV_ACC_SHADES:
        if (front) {
            prect(g, 13, hy + 8, 9, 5, AV_PX_ACC);
            prect(g, 26, hy + 8, 9, 5, AV_PX_ACC);
            phspan(g, hy + 9, 22, 25, AV_PX_ACC);
            pline(g, 14, hy + 9, 16, hy + 9, AV_PX_ACC2);
            pline(g, 27, hy + 9, 29, hy + 9, AV_PX_ACC2);
        }
        break;
    case AV_ACC_BANDANA:
        prect(g, cx - 9, hy + 1, 18, 3, AV_PX_ACC);
        phspan(g, hy + 1, cx - 8, cx + 7, AV_PX_ACC2);
        break;
    case AV_ACC_PARK_EARS:
        poval(g, cx - 7, hy - 4, 4, 4, AV_PX_ACC);
        poval(g, cx - 7, hy - 4, 2, 2, AV_PX_ACC2);
        poval(g, cx + 7, hy - 4, 4, 4, AV_PX_ACC);
        poval(g, cx + 7, hy - 4, 2, 2, AV_PX_ACC2);
        break;
    default:
        break;
    }
}

static void raster_pet(const cart_avatar_t *av, uint8_t dir, uint8_t walk_phase, av_grid_t g)
{
    uint8_t breed = (uint8_t)(av->hair_style % AV_PET_COUNT);
    bool is_cat   = (breed >= AV_PET_TABBY);
    bool blinking = (walk_phase == 3);
    uint8_t step  = (walk_phase == 1 || walk_phase == 2) ? walk_phase : 0;

    bool front = (dir == AV_DIR_DOWN);
    bool back  = (dir == AV_DIR_UP);
    bool right = (dir == AV_DIR_RIGHT);
    bool side  = (dir == AV_DIR_LEFT || right);

    int y0  = (av->age == AV_AGE_KID) ? 3 : 0;
    int bob = (step != 0) ? -1 : 0;
    int hy  = 14 + y0 + bob;
    int wag = (step == 1) ? -2 : (step == 2 ? 2 : 0);

    uint8_t paw_c = (breed == AV_PET_SHIBA || breed == AV_PET_CORGI || breed == AV_PET_HUSKY ||
                     breed == AV_PET_TUXEDO || breed == AV_PET_TABBY || breed == AV_PET_CALICO)
                  ? AV_PX_PANTS_HI
                  : (breed == AV_PET_SIAMESE ? AV_PX_PANTS_DK : AV_PX_HAIR_HI);

    /* ---------- A. QUADRUPED ANIME SIDE PROFILE (LEFT, mirrored cleanly for RIGHT!) ---------- */
    if (side) {
        int by = hy + 19; /* horizontal body top y=33..46 */
        int leg_y = by + 11;
        int paw_h = (breed == AV_PET_CORGI) ? 6 : 9;
        int s1 = (step == 1) ? -3 : (step == 2 ? 3 : 0);
        int s2 = -s1;

        /* 1. Expressive Tail curving behind rump (x=35..44) */
        if (breed == AV_PET_CORGI) {
            poval(g, 39, by + 3 + (wag / 2), 4, 4, AV_PX_PANTS_HI);
            poval(g, 39, by + 4 + (wag / 2), 3, 2, AV_PX_PANTS);
        } else if (breed == AV_PET_SHIBA || breed == AV_PET_HUSKY) {
            /* Signature curled Shiba/Husky doughnut tail! */
            poval(g, 40, by - 1 + (wag / 2), 5, 5, AV_PX_HAIR);
            poval(g, 40, by - 2 + (wag / 2), 4, 4, AV_PX_PANTS_HI);
            poval(g, 39, by - 1 + (wag / 2), 2, 2, AV_PX_HAIR_DK);
            pset(g,  39, by - 1 + (wag / 2), AV_PX_INK);
        } else if (breed == AV_PET_PUG) {
            poval(g, 39, by + 1 + (wag / 2), 4, 4, AV_PX_HAIR_DK);
            poval(g, 39, by + 1 + (wag / 2), 2, 2, AV_PX_PANTS_DK);
        } else if (breed == AV_PET_POODLE) {
            pthick_line(g, 36, by + 4, 40, by + (wag / 2), 1, AV_PX_HAIR_DK);
            poval(g, 41, by - 1 + (wag / 2), 4, 4, AV_PX_HAIR);
            poval(g, 41, by - 2 + (wag / 2), 2, 2, AV_PX_HAIR_HI);
        } else if (breed == AV_PET_GOLDEN) {
            pthick_line(g, 36, by + 4, 43, by - 2 + (wag / 2), 2, AV_PX_HAIR);
            pline(g, 37, by + 2, 43, by - 3 + (wag / 2), AV_PX_HAIR_HI);
        } else {
            /* Graceful tall S-curved anime Cat tail! */
            uint8_t tc = (breed == AV_PET_SIAMESE) ? AV_PX_PANTS_DK : AV_PX_HAIR;
            uint8_t tt = (breed == AV_PET_TUXEDO || breed == AV_PET_TABBY) ? AV_PX_PANTS_HI
                       : (breed == AV_PET_CALICO ? AV_PX_BOOT : AV_PX_HAIR_HI);
            int tx = 41 + (wag / 2);
            pthick_line(g, 36, by + 4, 40, by + 1, 2, tc);
            pthick_line(g, 40, by + 1, tx, by - 11, 2, tc);
            poval(g, tx + 1, by - 12, 2, 2, tt);
            if (breed == AV_PET_TABBY) {
                phspan(g, by - 3, tx - 2, tx + 1, AV_PX_HAIR_DK);
                phspan(g, by - 7, tx - 2, tx + 1, AV_PX_HAIR_DK);
            }
        }

        /* 2. Far-side legs (darker depth shade, striding opposite to near legs!) */
        pthick_line(g, 20, leg_y, 17 + s2, leg_y + paw_h, 2, AV_PX_HAIR_DK);
        poval(g, 16 + s2, leg_y + paw_h, 3, 2, paw_c);
        pthick_line(g, 33, leg_y, 31 + s1, leg_y + paw_h, 2, AV_PX_HAIR_DK);
        poval(g, 30 + s1, leg_y + paw_h, 3, 2, paw_c);

        /* 3. Horizontal Furry Quadruped Torso (x=16..38, y=by..by+12) */
        poval(g, 27, by + 6, 11, 7, AV_PX_HAIR);
        poval(g, 27, by + 3, 9,  3, AV_PX_HAIR_HI);
        phspan(g, by + 11, 19, 35, AV_PX_HAIR_DK);
        /* Cream chest/belly & breed stripes/patches */
        if (breed == AV_PET_SHIBA || breed == AV_PET_CORGI || breed == AV_PET_HUSKY || breed == AV_PET_TUXEDO) {
            poval(g, 20, by + 7, 5, 4, AV_PX_PANTS_HI);
            phspan(g, by + 10, 20, 33, AV_PX_PANTS);
        } else if (breed == AV_PET_TABBY) {
            for (int sx = 22; sx <= 34; sx += 4) {
                prect(g, sx, by, 2, 6, AV_PX_HAIR_DK);
            }
            phspan(g, by + 10, 20, 33, AV_PX_PANTS);
        } else if (breed == AV_PET_CALICO) {
            poval(g, 25, by + 3, 4, 4, AV_PX_BOOT);
            poval(g, 33, by + 4, 4, 4, AV_PX_PANTS_DK);
        }

        /* 4. Near-side legs (foreground bright tone + crisp white paws!) */
        pthick_line(g, 21, leg_y - 1, 21 + s1, leg_y + paw_h, 2, AV_PX_HAIR);
        pline(g, 20, leg_y, 20 + s1, leg_y + paw_h - 1, AV_PX_HAIR_HI);
        poval(g, 20 + s1, leg_y + paw_h, 3, 2, paw_c);
        pthick_line(g, 34, leg_y - 1, 35 + s2, leg_y + paw_h, 2, AV_PX_HAIR);
        pline(g, 33, leg_y, 34 + s2, leg_y + paw_h - 1, AV_PX_HAIR_HI);
        poval(g, 34 + s2, leg_y + paw_h, 3, 2, paw_c);

        /* 5. Draped Bandana (Dogs) or Collar + Gleaming Gold Bell (Cats) */
        if (is_cat) {
            pthick_line(g, 15, by + 1, 26, by - 2, 1, AV_PX_OUTFIT);
            pline(g, 15, by + 2, 26, by - 1, AV_PX_OUTFIT_DK);
            /* Shiny 3D Gold Bell hanging at throat */
            poval(g, 16, by + 4, 3, 3, AV_PX_TRIM);
            pset(g,  15, by + 3, AV_PX_EYE_HI);
            phspan(g, by + 5, 15, 17, AV_PX_TRIM_DK);
        } else {
            /* Angled neckerchief + fluttering back tie! */
            ptri(g, 14, by, 26, by - 2, 18, by + 8, AV_PX_OUTFIT);
            ptri(g, 15, by + 1, 24, by, 18, by + 6, AV_PX_OUTFIT_HI);
            pline(g, 14, by + 1, 18, by + 8, AV_PX_OUTFIT_DK);
            ptri(g, 26, by - 1, 31, by - 4, 30, by + 2, AV_PX_OUTFIT_DK);
            pset(g, 27, by - 1, AV_PX_OUTFIT_HI);
        }

        /* 6. Far ear (behind head) -> Sculpted Side Profile Head -> Near ear (in front) */
        if (breed == AV_PET_GOLDEN || breed == AV_PET_POODLE) {
            /* Floppy side ear drawn after head */
        } else if (breed == AV_PET_PUG) {
            ptri(g, 15, hy + 1, 17, hy - 3, 22, hy + 2, AV_PX_PANTS_DK);
        } else {
            uint8_t fe = (breed == AV_PET_HUSKY || breed == AV_PET_SIAMESE) ? AV_PX_PANTS_DK : AV_PX_HAIR_DK;
            ptri(g, 14, hy + 4, 15, hy - 5, 22, hy + 1, fe);
            ptri(g, 15, hy + 2, 16, hy - 2, 19, hy + 1, AV_PX_BLUSH);
        }

        /* Profile head cranium (x=11..28, y=hy..hy+18) + projecting cute anime muzzle (x=6..14)! */
        poval(g, 20, hy + 9, 9, 9, AV_PX_HAIR);
        poval(g, 20, hy + 5, 7, 4, AV_PX_HAIR_HI);
        poval(g, 11, hy + 13, 5, 4, AV_PX_HAIR); /* projecting snout! */
        phspan(g, hy + 17, 13, 25, AV_PX_HAIR_DK);

        /* Breed side face markings */
        if (breed == AV_PET_SHIBA || breed == AV_PET_CORGI || breed == AV_PET_HUSKY || breed == AV_PET_TUXEDO) {
            poval(g, 12, hy + 14, 5, 3, AV_PX_PANTS_HI);
            poval(g, 19, hy + 15, 7, 3, AV_PX_PANTS_HI);
            if (breed == AV_PET_HUSKY) poval(g, 21, hy + 4, 8, 4, AV_PX_PANTS_DK);
        } else if (breed == AV_PET_PUG || breed == AV_PET_SIAMESE) {
            poval(g, 11, hy + 13, 5, 4, AV_PX_PANTS_DK);
        } else if (breed == AV_PET_TABBY) {
            pline(g, 14, hy + 3, 18, hy + 5, AV_PX_HAIR_DK);
            pline(g, 22, hy + 11, 26, hy + 11, AV_PX_HAIR_DK);
            pline(g, 22, hy + 14, 26, hy + 13, AV_PX_HAIR_DK);
            poval(g, 11, hy + 14, 4, 3, AV_PX_PANTS_HI);
        } else if (breed == AV_PET_CALICO) {
            poval(g, 22, hy + 4, 5, 4, AV_PX_BOOT);
            poval(g, 12, hy + 14, 5, 3, AV_PX_PANTS_HI);
        } else {
            poval(g, 11, hy + 14, 4, 3, AV_PX_SKIN_HI);
        }

        /* Side-profile nose tip + happy smile line + glossy side anime eye! */
        if (is_cat) {
            prect(g, 6, hy + 11, 2, 2, (breed == AV_PET_SIAMESE || breed == AV_PET_VOID_CAT) ? AV_PX_INK : AV_PX_BLUSH);
            pline(g, 7, hy + 14, 11, hy + 14, AV_PX_INK);
            pset(g, 12, hy + 13, AV_PX_INK);
        } else {
            prect(g, 6, hy + 11, 3, 3, AV_PX_INK);
            pset(g,  7, hy + 11, AV_PX_EYE_HI);
            pline(g, 8, hy + 15, 13, hy + 15, AV_PX_INK);
            pset(g, 14, hy + 14, AV_PX_INK);
        }
        /* Single big glossy anime eye in profile (x=13..16, y=hy+7..hy+11) */
        if (blinking) {
            phspan(g, hy + 10, 13, 17, AV_PX_INK);
        } else {
            poval(g, 15, hy + 9, 2, 2, AV_PX_INK);
            prect(g, 13, hy + 7, 4, 5, AV_PX_INK);
            pset(g,  13, hy + 7, AV_PX_HAIR); /* rounded corner */
            pset(g,  16, hy + 7, AV_PX_HAIR);
            prect(g, 16, hy + 8, 1, 3, AV_PX_EYE_HI); /* back sclera */
            pset(g,  14, hy + 8, AV_PX_EYE_HI);       /* bright anime catchlight */
            prect(g, 14, hy + 10, 2, 1, AV_PX_EYE_IRIS);
        }

        /* Near ear (in front of head!) */
        if (breed == AV_PET_GOLDEN || breed == AV_PET_POODLE) {
            poval(g, 23, hy + 11, 4, 7, AV_PX_HAIR_DK);
            poval(g, 22, hy + 10, 3, 6, AV_PX_HAIR);
            if (breed == AV_PET_POODLE) poval(g, 20, hy, 8, 4, AV_PX_HAIR_HI);
        } else if (breed == AV_PET_PUG) {
            ptri(g, 20, hy + 2, 26, hy + 1, 25, hy + 9, AV_PX_PANTS_DK);
        } else if (breed == AV_PET_PERSIAN) {
            poval(g, 22, hy + 1, 3, 3, AV_PX_HAIR);
            pset(g, 21, hy + 1, AV_PX_BLUSH);
        } else {
            uint8_t ne = (breed == AV_PET_HUSKY || breed == AV_PET_SIAMESE) ? AV_PX_PANTS_DK
                       : (breed == AV_PET_CALICO ? AV_PX_BOOT : AV_PX_HAIR);
            int tip_y = (breed == AV_PET_CORGI || breed == AV_PET_HUSKY) ? (hy - 7) : (hy - 5);
            ptri(g, 19, hy + 4, 24, tip_y, 27, hy + 5, ne);
            ptri(g, 20, hy + 3, 23, tip_y + 3, 25, hy + 4, (breed == AV_PET_HUSKY) ? AV_PX_PANTS_HI : AV_PX_BLUSH);
        }

        draw_pet_accessory(g, av, 20, hy, false, true);
        poutline(g);
        if (right) pmirror_x(g);
        return;
    }

    /* ---------- B. PET FRONT & BACK VIEWS (Sitting/Standing Chibi Anime Pet!) ---------- */
    int by = hy + 20;
    int bw_r = (av->body == AV_BODY_SLIM) ? 9 : (av->body == AV_BODY_AVERAGE ? 10 : 11);
    if (breed == AV_PET_PERSIAN || breed == AV_PET_PUG) bw_r = 11;

    /* 1. Furry Body + Haunches + Paws */
    poval(g, 24, by + 9, bw_r, 9, AV_PX_HAIR);
    poval(g, 24, by + 6, bw_r - 2, 4, AV_PX_HAIR_HI);
    phspan(g, by + 17, 24 - bw_r + 2, 24 + bw_r - 2, AV_PX_HAIR_DK);

    /* Breed body markings */
    if (front && (breed == AV_PET_SHIBA || breed == AV_PET_CORGI || breed == AV_PET_HUSKY || breed == AV_PET_TUXEDO)) {
        poval(g, 24, by + 9, 5, 7, AV_PX_PANTS_HI);
        poval(g, 24, by + 11, 4, 5, AV_PX_PANTS);
    } else if (breed == AV_PET_TABBY) {
        for (int sy = by + 4; sy <= by + 14; sy += 4) {
            phspan(g, sy, 24 - bw_r + 2, 24 + bw_r - 2, AV_PX_HAIR_DK);
        }
        if (front) poval(g, 24, by + 10, 4, 5, AV_PX_PANTS_HI);
    } else if (breed == AV_PET_CALICO) {
        poval(g, 18, by + 7, 4, 5, AV_PX_BOOT);
        poval(g, 30, by + 9, 4, 4, AV_PX_PANTS_DK);
    } else if (front && (breed == AV_PET_GOLDEN || breed == AV_PET_PUG)) {
        poval(g, 24, by + 10, 5, 5, AV_PX_SKIN_HI);
    }

    /* Sitting haunches & neatly separated paws (animated step bob!) */
    int pl_y = by + 16 + (step == 1 ? -2 : 0);
    int pr_y = by + 16 + (step == 2 ? -2 : 0);
    if (front) {
        /* Outer seated hind paws */
        poval(g, 14, by + 14, 3, 4, AV_PX_HAIR_DK);
        poval(g, 14, by + 17, 3, 2, paw_c);
        poval(g, 33, by + 14, 3, 4, AV_PX_HAIR_DK);
        poval(g, 33, by + 17, 3, 2, paw_c);
        /* Crisp inner front legs & white-tipped paws with toe divider lines! */
        prect(g, 18, by + 9, 4, 8 + (step == 1 ? -1 : 0), AV_PX_HAIR);
        prect(g, 17, pl_y, 5, 3, paw_c);
        pset(g,  19, pl_y + 2, AV_PX_INK);
        prect(g, 26, by + 9, 4, 8 + (step == 2 ? -1 : 0), AV_PX_HAIR);
        prect(g, 26, pr_y, 5, 3, paw_c);
        pset(g,  28, pr_y + 2, AV_PX_INK);
        /* Inner leg separator ink */
        pline(g, 22, by + 10, 22, by + 17, AV_PX_HAIR_DK);
        pline(g, 25, by + 10, 25, by + 17, AV_PX_HAIR_DK);
    } else {
        /* Back view: peeking rear paw pads at bottom corners */
        poval(g, 16, pl_y + 1, 3, 2, paw_c);
        poval(g, 31, pr_y + 1, 3, 2, paw_c);
    }

    /* 2. Bandana (Dogs) or Bell Collar (Cats) */
    if (is_cat) {
        prect(g, 15, by - 1, 18, 3, AV_PX_OUTFIT);
        phspan(g, by - 1, 16, 31, AV_PX_OUTFIT_HI);
        phspan(g, by + 1, 16, 31, AV_PX_OUTFIT_DK);
        if (front) {
            poval(g, 24, by + 3, 3, 3, AV_PX_TRIM);
            pset(g,  23, by + 2, AV_PX_EYE_HI);
            phspan(g, by + 4, 23, 25, AV_PX_TRIM_DK);
        }
    } else {
        if (front) {
            ptri(g, 14, by - 1, 33, by - 1, 24, by + 7, AV_PX_OUTFIT);
            ptri(g, 17, by,     30, by,     24, by + 5, AV_PX_OUTFIT_HI);
            pline(g, 14, by, 24, by + 7, AV_PX_OUTFIT_DK);
            pline(g, 33, by, 24, by + 7, AV_PX_OUTFIT_DK);
        } else {
            /* Back view: cute tied bandana knot & two fluttering ribbon ends! */
            prect(g, 15, by - 1, 18, 3, AV_PX_OUTFIT);
            poval(g, 24, by, 3, 2, AV_PX_OUTFIT_HI);
            ptri(g, 22, by + 1, 18, by + 5, 22, by + 4, AV_PX_OUTFIT_DK);
            ptri(g, 26, by + 1, 30, by + 5, 26, by + 4, AV_PX_OUTFIT_DK);
        }
    }

    /* 3. Back View Prominent Foreground Tail! */
    if (back) {
        if (breed == AV_PET_CORGI) {
            poval(g, 24 + wag, by + 11, 5, 4, AV_PX_PANTS_HI);
            poval(g, 24 + wag, by + 12, 4, 2, AV_PX_PANTS);
        } else if (breed == AV_PET_SHIBA || breed == AV_PET_HUSKY) {
            /* Big curled spiral Shiba/Husky tail resting on back (exact match to ref!) */
            poval(g, 24 + wag, by + 10, 6, 6, AV_PX_PANTS_HI);
            poval(g, 24 + wag, by + 11, 5, 5, AV_PX_PANTS);
            poval(g, 23 + wag, by + 10, 3, 3, AV_PX_HAIR);
            pline(g, 22 + wag, by + 9, 25 + wag, by + 9, AV_PX_INK);
            pset(g,  22 + wag, by + 10, AV_PX_INK);
        } else if (breed == AV_PET_PUG) {
            poval(g, 24 + wag, by + 10, 5, 4, AV_PX_HAIR_DK);
            poval(g, 24 + wag, by + 10, 2, 2, AV_PX_PANTS_DK);
        } else if (is_cat) {
            /* Tall waving S-curved cat tail rising behind back! */
            uint8_t tc = (breed == AV_PET_SIAMESE) ? AV_PX_PANTS_DK : AV_PX_HAIR;
            uint8_t tt = (breed == AV_PET_TUXEDO || breed == AV_PET_TABBY) ? AV_PX_PANTS_HI
                       : (breed == AV_PET_CALICO ? AV_PX_BOOT : AV_PX_HAIR_HI);
            pthick_line(g, 24, by + 14, 26 + wag, by + 4, 2, tc);
            pthick_line(g, 26 + wag, by + 4, 27 + wag, by - 3, 2, tc);
            poval(g, 28 + wag, by - 4, 2, 2, tt);
            if (breed == AV_PET_TABBY) {
                phspan(g, by + 9, 23 + wag / 2, 27 + wag / 2, AV_PX_HAIR_DK);
                phspan(g, by + 4, 24 + wag, 28 + wag, AV_PX_HAIR_DK);
                phspan(g, by,     25 + wag, 29 + wag, AV_PX_HAIR_DK);
            }
        } else {
            poval(g, 24 + wag, by + 10, 5, 5, AV_PX_HAIR_HI);
            poval(g, 24 + wag, by + 12, 4, 3, AV_PX_HAIR);
        }
    }

    /* 4. Sculpted Chibi Anime Pet Head (x=11..36, y=hy..hy+19) */
    draw_pet_ear_front(g, breed, hy, back);
    poval(g, 24, hy + 10, 12, 10, AV_PX_HAIR);
    poval(g, 24, hy + 5,  10,  4, AV_PX_HAIR_HI);
    /* Fluffy cheek tufts */
    poval(g, 13, hy + 13, 3, 3, AV_PX_HAIR);
    poval(g, 34, hy + 13, 3, 3, AV_PX_HAIR);
    if (breed == AV_PET_PERSIAN) {
        poval(g, 11, hy + 13, 4, 5, AV_PX_HAIR_HI);
        poval(g, 36, hy + 13, 4, 5, AV_PX_HAIR_HI);
        poval(g, 24, hy + 18, 11, 3, AV_PX_PANTS_HI);
    }
    phspan(g, hy + 19, 17, 30, AV_PX_HAIR_DK);

    /* 5. Front Face Markings, Big Glossy Anime Eyes, Snout & Whiskers */
    if (front) {
        if (breed == AV_PET_SHIBA) {
            poval(g, 24, hy + 15, 11, 5, AV_PX_PANTS_HI);
            poval(g, 24, hy + 13,  6, 3, AV_PX_PANTS_HI);
            poval(g, 18, hy + 6,   2, 1, AV_PX_PANTS_HI); /* cute Shiba eyebrow pips! */
            poval(g, 29, hy + 6,   2, 1, AV_PX_PANTS_HI);
        } else if (breed == AV_PET_CORGI) {
            prect(g, 21, hy + 1, 6, 11, AV_PX_PANTS_HI); /* iconic white blaze */
            poval(g, 24, hy + 15, 11, 5, AV_PX_PANTS_HI);
        } else if (breed == AV_PET_HUSKY) {
            poval(g, 24, hy + 4, 11, 5, AV_PX_PANTS_DK);
            poval(g, 24, hy + 13, 10, 7, AV_PX_PANTS_HI);
            ptri(g, 21, hy + 4, 26, hy + 4, 24, hy + 10, AV_PX_PANTS_DK);
        } else if (breed == AV_PET_PUG) {
            poval(g, 24, hy + 14, 7, 5, AV_PX_PANTS_DK);
            phspan(g, hy + 6, 20, 27, AV_PX_HAIR_DK);
        } else if (breed == AV_PET_TUXEDO) {
            poval(g, 24, hy + 15, 10, 5, AV_PX_PANTS_HI);
            ptri(g, 24, hy + 8, 18, hy + 15, 29, hy + 15, AV_PX_PANTS_HI);
        } else if (breed == AV_PET_CALICO) {
            poval(g, 16, hy + 5, 5, 4, AV_PX_BOOT);
            poval(g, 31, hy + 5, 5, 4, AV_PX_PANTS_DK);
            poval(g, 24, hy + 15, 10, 5, AV_PX_PANTS_HI);
        } else if (breed == AV_PET_SIAMESE) {
            poval(g, 24, hy + 12, 8, 6, AV_PX_PANTS_DK);
        } else if (breed == AV_PET_TABBY) {
            /* Crisp anime Tabby forehead "M" + cheek stripes! */
            pline(g, 20, hy + 2, 20, hy + 6, AV_PX_HAIR_DK);
            pline(g, 23, hy + 2, 23, hy + 6, AV_PX_HAIR_DK);
            pline(g, 24, hy + 2, 24, hy + 6, AV_PX_HAIR_DK);
            pline(g, 27, hy + 2, 27, hy + 6, AV_PX_HAIR_DK);
            pline(g, 12, hy + 12, 15, hy + 12, AV_PX_HAIR_DK);
            pline(g, 32, hy + 12, 35, hy + 12, AV_PX_HAIR_DK);
            poval(g, 24, hy + 15, 8, 4, AV_PX_PANTS_HI);
        } else if (breed == AV_PET_GOLDEN) {
            poval(g, 24, hy + 15, 8, 4, AV_PX_SKIN_HI);
        }

        /* Big Glossy 5x5 Anime Pet Eyes with Dual White Catchlights! */
        if (blinking) {
            phspan(g, hy + 11, 15, 19, AV_PX_INK);
            phspan(g, hy + 11, 28, 32, AV_PX_INK);
        } else {
            /* Left eye (x=15..19, y=hy+8..hy+12) */
            poval(g, 17, hy + 10, 2, 2, AV_PX_INK);
            prect(g, 16, hy + 8, 3, 5, AV_PX_INK);
            prect(g, 15, hy + 9, 5, 3, AV_PX_INK);
            pset(g,  16, hy + 9, AV_PX_EYE_HI);   /* big top-left sparkle */
            pset(g,  17, hy + 9, AV_PX_EYE_HI);
            pset(g,  18, hy + 11, AV_PX_EYE_HI);  /* tiny bottom-right gleam */
            phspan(g, hy + 12, 16, 18, AV_PX_EYE_IRIS);
            /* Right eye (x=28..32, y=hy+8..hy+12) */
            poval(g, 30, hy + 10, 2, 2, AV_PX_INK);
            prect(g, 29, hy + 8, 3, 5, AV_PX_INK);
            prect(g, 28, hy + 9, 5, 3, AV_PX_INK);
            pset(g,  29, hy + 9, AV_PX_EYE_HI);
            pset(g,  30, hy + 9, AV_PX_EYE_HI);
            pset(g,  31, hy + 11, AV_PX_EYE_HI);
            phspan(g, hy + 12, 29, 31, AV_PX_EYE_IRIS);
        }

        /* Cute Nose, ":3" Smile, Happy Dog Tongue & Cat Whiskers */
        if (is_cat) {
            uint8_t nc = (breed == AV_PET_SIAMESE || breed == AV_PET_VOID_CAT) ? AV_PX_INK : AV_PX_BLUSH;
            phspan(g, hy + 13, 22, 25, nc);
            phspan(g, hy + 14, 23, 24, nc);
            /* Cute ":3" kitty smile */
            pset(g, 23, hy + 15, AV_PX_INK); pset(g, 24, hy + 15, AV_PX_INK);
            phspan(g, hy + 16, 20, 22, AV_PX_INK);
            phspan(g, hy + 16, 25, 27, AV_PX_INK);
        } else {
            /* Boopable wet dog nose + shine + sweet smile & peeking tongue! */
            phspan(g, hy + 13, 22, 25, AV_PX_INK);
            phspan(g, hy + 14, 23, 24, AV_PX_INK);
            pset(g, 23, hy + 13, AV_PX_EYE_HI);
            pset(g, 23, hy + 15, AV_PX_INK); pset(g, 24, hy + 15, AV_PX_INK);
            phspan(g, hy + 16, 20, 22, AV_PX_INK);
            phspan(g, hy + 16, 25, 27, AV_PX_INK);
            if (breed == AV_PET_SHIBA || breed == AV_PET_CORGI || breed == AV_PET_GOLDEN || breed == AV_PET_PUG) {
                prect(g, 23, hy + 17, 2, 2, AV_PX_BLUSH);
            }
        }
    } else if (breed == AV_PET_TABBY) {
        /* Back of tabby head stripes */
        pline(g, 20, hy + 2, 20, hy + 7, AV_PX_HAIR_DK);
        pline(g, 24, hy + 2, 24, hy + 8, AV_PX_HAIR_DK);
        pline(g, 28, hy + 2, 28, hy + 7, AV_PX_HAIR_DK);
    } else if (breed == AV_PET_CALICO) {
        poval(g, 18, hy + 6, 5, 4, AV_PX_BOOT);
        poval(g, 30, hy + 8, 5, 4, AV_PX_PANTS_DK);
    }

    draw_pet_accessory(g, av, 24, hy, front, false);
    poutline(g);
    /* Delicate 1px cat whiskers drawn AFTER outline so they stay razor-thin (like ref_anime_pets_4dir!) */
    if (is_cat && front) {
        pline(g, 7,  hy + 12, 10, hy + 13, AV_PX_SKIN_HI);
        pline(g, 8,  hy + 15, 11, hy + 15, AV_PX_SKIN_HI);
        pline(g, 40, hy + 12, 37, hy + 13, AV_PX_SKIN_HI);
        pline(g, 39, hy + 15, 36, hy + 15, AV_PX_SKIN_HI);
    }
}

/* =========================================================================
 * 2. STUDIO-GRADE 48x60 ANIME HUMAN AVATARS (Front, Back, Left/Right Profile + Walk)
 * Modeled directly off ref_anime_human_4dir (KENJI & MEI + all 13 hair styles & 8 accessories!)
 * ========================================================================= */
static void draw_human_hair_back_layer(av_grid_t g, const cart_avatar_t *av, int hy, bool side, bool back, uint8_t step)
{
    int sway = (step == 1) ? -1 : (step == 2 ? 1 : 0);
    switch (av->hair_style) {
    case AV_HAIR_LONG:
        if (side) {
            /* Flowing silky long anime hair cascading continuously behind ear down the back (like MEI side!) */
            poval(g, 28, hy + 12, 9, 10, AV_PX_HAIR_DK);
            poval(g, 29, hy + 13, 8, 10, AV_PX_HAIR);
            prect(g, 23, hy + 16, 12, 12, AV_PX_HAIR);
            prect(g, 24, hy + 16, 3,  12, AV_PX_HAIR_DK);
            ptri(g, 24, hy + 25, 27 + sway, hy + 32, 30, hy + 27, AV_PX_HAIR_DK);
            ptri(g, 27, hy + 24, 33 + sway, hy + 32, 35, hy + 26, AV_PX_HAIR);
            ptri(g, 31, hy + 22, 38 + sway, hy + 30, 35, hy + 23, AV_PX_HAIR_DK);
            phspan(g, hy + 19, 29, 32, AV_PX_HAIR_HI);
            phspan(g, hy + 20, 30, 33, AV_PX_HAIR_HI);
        } else {
            /* Lush flowing waist-length anime hair framing shoulders (like MEI front & back!) */
            poval(g, 24, hy + 14, 13, 13, AV_PX_HAIR_DK);
            poval(g, 24, hy + 14, 12, 12, AV_PX_HAIR);
            prect(g, 12, hy + 14, 24, 15, AV_PX_HAIR);
            pline(g, 12, hy + 15, 12, hy + 27, AV_PX_HAIR_DK);
            pline(g, 35, hy + 15, 35, hy + 27, AV_PX_HAIR_DK);
            /* Soft scalloped anime wave tips at hem! */
            ptri(g, 11, hy + 24, 12 + sway, hy + 31, 17, hy + 27, AV_PX_HAIR_DK);
            ptri(g, 36, hy + 24, 35 + sway, hy + 31, 30, hy + 27, AV_PX_HAIR_DK);
            ptri(g, 15, hy + 26, 19 + sway, hy + 32, 23, hy + 27, AV_PX_HAIR);
            ptri(g, 32, hy + 26, 28 + sway, hy + 32, 24, hy + 27, AV_PX_HAIR);
            if (back) {
                ptri(g, 20, hy + 27, 24 + sway, hy + 33, 27, hy + 27, AV_PX_HAIR);
                phspan(g, hy + 28, 15, 32, AV_PX_HAIR_DK);
            }
        }
        break;
    case AV_HAIR_LOCS:
        if (side) {
            prect(g, 23, hy + 6, 13, 22, AV_PX_HAIR_DK);
            for (int x = 24; x <= 34; x += 3) {
                prect(g, x, hy + 7, 2, 21 + ((x & 1) ? 2 : 0), AV_PX_HAIR);
                pset(g, x, hy + 13, AV_PX_HAIR_HI);
                pset(g, x, hy + 21, AV_PX_HAIR_HI);
            }
        } else {
            prect(g, 11, hy + 5, 26, 23, AV_PX_HAIR_DK);
            for (int x = 11; x <= 35; x += 3) {
                prect(g, x, hy + 6, 2, 22 + ((x & 2) ? 2 : 0), AV_PX_HAIR);
                pset(g, x, hy + 12, AV_PX_HAIR_HI);
                pset(g, x, hy + 20, AV_PX_HAIR_HI);
            }
        }
        break;
    case AV_HAIR_AFRO:
        poval(g, side ? 24 : 24, hy + 5, 16, 13, AV_PX_HAIR_DK);
        poval(g, side ? 24 : 24, hy + 4, 15, 12, AV_PX_HAIR);
        poval(g, 18, hy - 3, 4, 3, AV_PX_HAIR_HI);
        poval(g, 26, hy - 4, 5, 3, AV_PX_HAIR_HI);
        poval(g, 32, hy + 1, 3, 3, AV_PX_HAIR_HI);
        poval(g, 14, hy + 2, 3, 3, AV_PX_HAIR_HI);
        break;
    case AV_HAIR_PIGTAILS: {
        int dy = (step != 0) ? 1 : 0;
        if (side) {
            poval(g, 33 + sway, hy + 14 + dy, 5, 10, AV_PX_HAIR_DK);
            poval(g, 33 + sway, hy + 13 + dy, 4, 9,  AV_PX_HAIR);
            pline(g, 32 + sway, hy + 9 + dy, 33 + sway, hy + 16 + dy, AV_PX_HAIR_HI);
            prect(g, 30, hy + 6 + dy, 4, 3, AV_PX_OUTFIT_HI); /* ribbon */
        } else {
            poval(g, 9,  hy + 15 + dy, 4, 10, AV_PX_HAIR_DK);
            poval(g, 9,  hy + 14 + dy, 3, 9,  AV_PX_HAIR);
            poval(g, 38, hy + 15 + dy, 4, 10, AV_PX_HAIR_DK);
            poval(g, 38, hy + 14 + dy, 3, 9,  AV_PX_HAIR);
            pline(g, 9,  hy + 10 + dy, 9,  hy + 16 + dy, AV_PX_HAIR_HI);
            pline(g, 38, hy + 10 + dy, 38, hy + 16 + dy, AV_PX_HAIR_HI);
            prect(g, 9,  hy + 6 + dy, 4, 2, AV_PX_OUTFIT_HI);
            prect(g, 35, hy + 6 + dy, 4, 2, AV_PX_OUTFIT_HI);
        }
        break;
    }
    case AV_HAIR_PONYTAIL:
        if (side) {
            poval(g, 35 + sway, hy + 13, 5, 10, AV_PX_HAIR_DK);
            poval(g, 35 + sway, hy + 12, 4, 9,  AV_PX_HAIR);
            ptri(g, 33 + sway, hy + 18, 39 + sway, hy + 25, 34 + sway, hy + 24, AV_PX_HAIR);
            pline(g, 34 + sway, hy + 8, 36 + sway, hy + 15, AV_PX_HAIR_HI);
            prect(g, 31, hy + 6, 4, 3, AV_PX_OUTFIT_HI);
        } else if (back) {
            poval(g, 24 + sway, hy + 17, 6, 11, AV_PX_HAIR_DK);
            poval(g, 24 + sway, hy + 16, 5, 10, AV_PX_HAIR);
            phspan(g, hy + 11, 21 + sway, 26 + sway, AV_PX_HAIR_HI);
            prect(g, 21, hy + 7, 6, 3, AV_PX_OUTFIT_HI);
        } else {
            poval(g, 35, hy + 14, 3, 8, AV_PX_HAIR_DK);
            poval(g, 35, hy + 13, 2, 7, AV_PX_HAIR);
        }
        break;
    case AV_HAIR_HIJAB:
        poval(g, 24, hy + 12, 13, 14, AV_PX_OUTFIT);
        poval(g, 24, hy + 22, 12, 6,  AV_PX_OUTFIT_DK);
        break;
    default:
        break;
    }
}

static void draw_human_hair_front_layer(av_grid_t g, const cart_avatar_t *av, int hy, bool front, bool back, bool side)
{
    if (av->hair_style == AV_HAIR_BALD) {
        if (!back) {
            pline(g, side ? 18 : 19, hy + 2, side ? 22 : 24, hy + 2, AV_PX_EYE_HI);
            pset(g, side ? 20 : 21, hy + 3, AV_PX_SKIN_HI);
        }
        return;
    }

    if (av->hair_style == AV_HAIR_HIJAB) {
        poval(g, 24, hy + 6, 12, 9, AV_PX_OUTFIT);
        phspan(g, hy - 1, 18, 29, AV_PX_OUTFIT_HI);
        if (back) {
            poval(g, 24, hy + 12, 12, 12, AV_PX_OUTFIT);
            phspan(g, hy + 4, 17, 30, AV_PX_OUTFIT_HI);
            phspan(g, hy + 20, 15, 32, AV_PX_OUTFIT_DK);
        } else if (side) {
            prect(g, 20, hy + 1, 14, 21, AV_PX_OUTFIT);
            phspan(g, hy + 1, 15, 28, AV_PX_OUTFIT_HI);
            pline(g, 18, hy + 4, 18, hy + 19, AV_PX_TRIM);
        } else {
            prect(g, 12, hy + 3, 4, 17, AV_PX_OUTFIT);
            prect(g, 32, hy + 3, 4, 17, AV_PX_OUTFIT);
            phspan(g, hy + 2, 16, 31, AV_PX_TRIM);
            prect(g, 14, hy + 18, 20, 4, AV_PX_OUTFIT_DK);
        }
        return;
    }

    /* Base anime hair cap & glossy halo shine */
    if (back) {
        poval(g, 24, hy + 9, 13, 12, AV_PX_HAIR);
        poval(g, 24, hy + 4, 11, 5,  AV_PX_HAIR);
        /* Stylish broken glossy anime highlight halo band across back crown! */
        phspan(g, hy + 4, 16, 20, AV_PX_HAIR_HI);
        phspan(g, hy + 5, 17, 21, AV_PX_HAIR_HI);
        phspan(g, hy + 4, 23, 27, AV_PX_HAIR_HI);
        phspan(g, hy + 5, 24, 28, AV_PX_HAIR_HI);
        phspan(g, hy + 4, 30, 32, AV_PX_HAIR_HI);
        /* Lower nape shadow & tapered rear tufts */
        phspan(g, hy + 18, 15, 32, AV_PX_HAIR_DK);
        phspan(g, hy + 19, 17, 30, AV_PX_HAIR_DK);
        ptri(g, 15, hy + 17, 17, hy + 21, 20, hy + 18, AV_PX_HAIR_DK);
        ptri(g, 21, hy + 18, 24, hy + 21, 26, hy + 18, AV_PX_HAIR_DK);
        ptri(g, 27, hy + 18, 30, hy + 21, 32, hy + 17, AV_PX_HAIR_DK);
    } else if (side) {
        /* True anime side-profile hair cap: raised sweeping bangs (clear of eye!), rear volume & ear cutout! */
        poval(g, 25, hy + 4, 11, 7, AV_PX_HAIR);
        poval(g, 30, hy + 11, 6, 8, AV_PX_HAIR);
        phspan(g, hy + 17, 26, 34, AV_PX_HAIR_DK);
        /* Glossy curved anime crown shine */
        phspan(g, hy + 2, 18, 23, AV_PX_HAIR_HI);
        phspan(g, hy + 3, 20, 26, AV_PX_HAIR_HI);
        phspan(g, hy + 4, 28, 31, AV_PX_HAIR_HI);
        /* Sweeping forward anime bangs cleanly ABOVE eye & brow (y=hy+2..hy+8)! */
        ptri(g, 13, hy + 2, 10, hy + 7, 17, hy + 6, AV_PX_HAIR);
        ptri(g, 15, hy + 3, 13, hy + 8, 19, hy + 6, AV_PX_HAIR_DK);
        ptri(g, 18, hy + 4, 17, hy + 9, 21, hy + 7, AV_PX_HAIR);
        /* Cheek sideburn lock framing front of ear */
        ptri(g, 21, hy + 6, 21, hy + 15, 23, hy + 11, AV_PX_HAIR);
        pline(g, 22, hy + 8, 22, hy + 13, AV_PX_HAIR_DK);
        /* Rear neck hair taper */
        ptri(g, 28, hy + 15, 35, hy + 19, 30, hy + 20, AV_PX_HAIR_DK);
        /* Sculpted Side Ear rendered cleanly OVER hair transition (like KENJI & MEI side ref!) */
        if (av->hair_style != AV_HAIR_HIJAB) {
            poval(g, 25, hy + 13, 2, 3, AV_PX_SKIN);
            pset(g,  24, hy + 13, AV_PX_SKIN_HI);
            pset(g,  25, hy + 13, AV_PX_SKIN_DK);
            pset(g,  25, hy + 14, AV_PX_SKIN_DK);
        }
    } else {
        /* FRONT anime hair crown + airy tapered forehead bangs cleanly ABOVE glossy eyes! */
        poval(g, 24, hy + 3, 13, 6, AV_PX_HAIR);
        /* Glossy broken anime hair highlight arc */
        phspan(g, hy + 2, 16, 20, AV_PX_HAIR_HI);
        phspan(g, hy + 3, 17, 21, AV_PX_HAIR_HI);
        phspan(g, hy + 2, 23, 27, AV_PX_HAIR_HI);
        phspan(g, hy + 3, 24, 28, AV_PX_HAIR_HI);
        phspan(g, hy + 2, 30, 32, AV_PX_HAIR_HI);
        /* Side temples framing face (outside eyes!) */
        prect(g, 12, hy + 4, 3, 6, AV_PX_HAIR);
        prect(g, 33, hy + 4, 3, 6, AV_PX_HAIR);
        /* Airy tapered anime bangs framing brow & bridge — eyes stay 100% open & bright! */
        ptri(g, 13, hy + 4, 14, hy + 9,  16, hy + 6, AV_PX_HAIR);
        ptri(g, 16, hy + 4, 19, hy + 8,  21, hy + 6, AV_PX_HAIR_DK);
        ptri(g, 21, hy + 4, 24, hy + 10, 26, hy + 6, AV_PX_HAIR);
        ptri(g, 26, hy + 4, 29, hy + 8,  31, hy + 6, AV_PX_HAIR_DK);
        ptri(g, 31, hy + 4, 33, hy + 9,  35, hy + 6, AV_PX_HAIR);
    }

    /* Style-specific anime sculptural details (all 13 styles in Front, Back, AND Side!) */
    switch (av->hair_style) {
    case AV_HAIR_SPIKY:
        /* Iconic KENJI dynamic spiky anime hair tufts around crown & sides! */
        if (side) {
            ptri(g, 14, hy + 2, 11, hy - 3, 20, hy,     AV_PX_HAIR);
            ptri(g, 19, hy,     17, hy - 6, 26, hy - 1, AV_PX_HAIR);
            ptri(g, 25, hy,     28, hy - 5, 32, hy + 1, AV_PX_HAIR);
            ptri(g, 31, hy + 4, 38, hy + 3, 33, hy + 10, AV_PX_HAIR);
            ptri(g, 31, hy + 9, 37, hy + 12, 31, hy + 15, AV_PX_HAIR_DK);
            pline(g, 18, hy - 4, 24, hy - 1, AV_PX_HAIR_HI);
        } else {
            ptri(g, 12, hy + 4, 8,  hy - 1, 16, hy + 1, AV_PX_HAIR);
            ptri(g, 15, hy + 1, 14, hy - 6, 22, hy - 1, AV_PX_HAIR);
            ptri(g, 21, hy - 1, 25, hy - 7, 29, hy - 1, AV_PX_HAIR);
            ptri(g, 27, hy + 1, 34, hy - 5, 33, hy + 2, AV_PX_HAIR);
            ptri(g, 32, hy + 4, 39, hy - 1, 35, hy + 8, AV_PX_HAIR);
            pline(g, 16, hy - 4, 20, hy - 1, AV_PX_HAIR_HI);
            pline(g, 25, hy - 5, 28, hy - 1, AV_PX_HAIR_HI);
            if (front) {
                /* Extra sharp central bang tip between eyes */
                ptri(g, 22, hy + 6, 23, hy + 10, 25, hy + 7, AV_PX_HAIR_DK);
            }
        }
        break;
    case AV_HAIR_LONG:
        /* Silky framing side-locks in Front (like MEI!) + soft curved back sheen in Back! */
        if (front) {
            ptri(g, 11, hy + 7,  11, hy + 21, 14, hy + 15, AV_PX_HAIR);
            ptri(g, 36, hy + 7,  36, hy + 21, 33, hy + 15, AV_PX_HAIR);
            pline(g, 12, hy + 10, 12, hy + 17, AV_PX_HAIR_HI);
            pline(g, 35, hy + 10, 35, hy + 17, AV_PX_HAIR_HI);
        } else if (back) {
            /* Gentle curved anime specular sheen band across mid-back hair */
            phspan(g, hy + 16, 15, 19, AV_PX_HAIR_HI);
            phspan(g, hy + 17, 22, 26, AV_PX_HAIR_HI);
            phspan(g, hy + 16, 29, 32, AV_PX_HAIR_HI);
        }
        break;
    case AV_HAIR_BOB:
        if (side) {
            poval(g, 27, hy + 13, 8, 9, AV_PX_HAIR);
            ptri(g, 21, hy + 12, 20, hy + 21, 25, hy + 19, AV_PX_HAIR_DK);
        } else {
            poval(g, 12, hy + 13, 3, 8, AV_PX_HAIR);
            poval(g, 35, hy + 13, 3, 8, AV_PX_HAIR);
            pset(g, 14, hy + 19, AV_PX_HAIR_DK);
            pset(g, 33, hy + 19, AV_PX_HAIR_DK);
        }
        break;
    case AV_HAIR_CURLY:
        poval(g, 13, hy + 5, 4, 4, AV_PX_HAIR);
        poval(g, 18, hy - 1, 4, 4, AV_PX_HAIR);
        poval(g, 25, hy - 2, 5, 4, AV_PX_HAIR);
        poval(g, 32, hy + 2, 4, 4, AV_PX_HAIR);
        poval(g, 19, hy - 2, 2, 2, AV_PX_HAIR_HI);
        poval(g, 27, hy - 2, 2, 2, AV_PX_HAIR_HI);
        if (!side) {
            poval(g, 11, hy + 11, 3, 5, AV_PX_HAIR);
            poval(g, 36, hy + 11, 3, 5, AV_PX_HAIR);
        } else {
            poval(g, 34, hy + 10, 4, 5, AV_PX_HAIR);
        }
        break;
    case AV_HAIR_BUN:
        poval(g, side ? 29 : 24, hy - 5, 6, 4, AV_PX_HAIR);
        poval(g, side ? 28 : 23, hy - 6, 3, 2, AV_PX_HAIR_HI);
        phspan(g, hy - 1, (side ? 24 : 19), (side ? 34 : 28), AV_PX_OUTFIT_HI);
        break;
    case AV_HAIR_FADE:
        prect(g, side ? 15 : 13, hy - 5, side ? 18 : 22, 8, AV_PX_HAIR);
        phspan(g, hy - 5, side ? 17 : 15, side ? 30 : 32, AV_PX_HAIR_HI);
        prect(g, side ? 23 : 13, hy + 3, side ? 10 : 22, 4, AV_PX_HAIR_DK);
        break;
    case AV_HAIR_AFRO:
        poval(g, 24, hy + 1, 15, 9, AV_PX_HAIR);
        poval(g, 19, hy - 4, 4, 3, AV_PX_HAIR_HI);
        poval(g, 28, hy - 4, 4, 3, AV_PX_HAIR_HI);
        break;
    case AV_HAIR_LOCS:
        if (!side) {
            prect(g, 10, hy + 5, 4, 18, AV_PX_HAIR);
            prect(g, 34, hy + 5, 4, 18, AV_PX_HAIR);
            pset(g, 11, hy + 9, AV_PX_HAIR_HI); pset(g, 11, hy + 16, AV_PX_HAIR_HI);
            pset(g, 36, hy + 9, AV_PX_HAIR_HI); pset(g, 36, hy + 16, AV_PX_HAIR_HI);
        }
        break;
    default:
        break;
    }
}

static void draw_human_accessory(av_grid_t g, const cart_avatar_t *av, int hy, bool front, bool back, bool side)
{
    int cx = side ? 24 : 24;
    switch (av->accessory) {
    case AV_ACC_PARK_EARS:
        if (side) {
            poval(g, 22, hy - 5, 5, 5, AV_PX_ACC);
            poval(g, 22, hy - 5, 3, 3, AV_PX_ACC2);
            poval(g, 28, hy - 4, 4, 4, AV_PX_ACC);
            poval(g, 28, hy - 4, 2, 2, AV_PX_ACC2);
        } else {
            poval(g, 13, hy - 5, 5, 5, AV_PX_ACC);
            poval(g, 13, hy - 5, 3, 3, AV_PX_ACC2);
            poval(g, 34, hy - 5, 5, 5, AV_PX_ACC);
            poval(g, 34, hy - 5, 3, 3, AV_PX_ACC2);
            phspan(g, hy - 2, 17, 30, AV_PX_ACC);
            if (av->gender == AV_GEN_FEM) {
                poval(g, 24, hy - 3, 4, 2, AV_PX_ACC2);
                pset(g, 24, hy - 3, AV_PX_EYE_HI);
            }
        }
        break;
    case AV_ACC_BOW:
        /* Cute shaded 3-tone anime hair bow (exact match to MEI in ref!) */
        if (side) {
            /* Perched neatly on upper-back crown in profile! */
            poval(g, 28, hy - 4, 4, 3, AV_PX_ACC);
            poval(g, 34, hy - 2, 4, 3, AV_PX_ACC);
            pset(g,  27, hy - 5, AV_PX_ACC2);
            pset(g,  34, hy - 3, AV_PX_ACC2);
            poval(g, 31, hy - 3, 2, 2, AV_PX_ACC_DK);
            pset(g,  31, hy - 3, AV_PX_ACC2);
        } else {
            ptri(g, 23, hy - 3, 15, hy - 7, 16, hy - 1, AV_PX_ACC);
            ptri(g, 24, hy - 3, 32, hy - 7, 31, hy - 1, AV_PX_ACC);
            pline(g, 16, hy - 6, 21, hy - 4, AV_PX_ACC2);
            pline(g, 31, hy - 6, 26, hy - 4, AV_PX_ACC2);
            phspan(g, hy - 1, 16, 21, AV_PX_ACC_DK);
            phspan(g, hy - 1, 26, 31, AV_PX_ACC_DK);
            poval(g, 24, hy - 3, 2, 2, AV_PX_ACC_DK);
            pset(g,  24, hy - 4, AV_PX_ACC2);
        }
        break;
    case AV_ACC_CAP:
        poval(g, cx, hy - 1, 12, 5, AV_PX_ACC);
        phspan(g, hy - 4, cx - 7, cx + 7, AV_PX_ACC2);
        if (side) {
            prect(g, 8, hy + 1, 22, 3, AV_PX_ACC_DK);
            phspan(g, hy + 1, 9, 20, AV_PX_ACC);
        } else {
            prect(g, 11, hy + 1, 26, 3, AV_PX_ACC_DK);
            if (!back) phspan(g, hy + 1, 13, 34, AV_PX_ACC);
        }
        break;
    case AV_ACC_GLASSES:
        if (front) {
            prect(g, 14, hy + 10, 7, 6, AV_PX_ACC);
            prect(g, 27, hy + 10, 7, 6, AV_PX_ACC);
            phspan(g, hy + 12, 21, 26, AV_PX_ACC);
            prect(g, 15, hy + 11, 5, 4, AV_PX_INK);
            prect(g, 28, hy + 11, 5, 4, AV_PX_INK);
            pset(g,  16, hy + 12, AV_PX_EYE_HI);
            pset(g,  29, hy + 12, AV_PX_EYE_HI);
        } else if (side) {
            prect(g, 13, hy + 10, 6, 6, AV_PX_ACC);
            prect(g, 14, hy + 11, 4, 4, AV_PX_INK);
            pset(g,  15, hy + 12, AV_PX_EYE_HI);
            phspan(g, hy + 12, 19, 25, AV_PX_ACC);
        }
        break;
    case AV_ACC_SHADES:
        if (front) {
            prect(g, 13, hy + 10, 9, 5, AV_PX_ACC);
            prect(g, 26, hy + 10, 9, 5, AV_PX_ACC);
            phspan(g, hy + 11, 22, 25, AV_PX_ACC);
            pline(g, 15, hy + 11, 18, hy + 11, AV_PX_ACC2);
            pline(g, 28, hy + 11, 31, hy + 11, AV_PX_ACC2);
        } else if (side) {
            prect(g, 13, hy + 10, 7, 5, AV_PX_ACC);
            phspan(g, hy + 11, 14, 17, AV_PX_ACC2);
            phspan(g, hy + 12, 20, 25, AV_PX_ACC);
        }
        break;
    case AV_ACC_CROWN:
        prect(g, 16, hy - 4, 16, 5, AV_PX_ACC);
        ptri(g, 16, hy - 4, 17, hy - 9, 21, hy - 4, AV_PX_ACC);
        ptri(g, 21, hy - 4, 24, hy - 10, 27, hy - 4, AV_PX_ACC);
        ptri(g, 27, hy - 4, 30, hy - 9, 31, hy - 4, AV_PX_ACC);
        phspan(g, hy, 16, 31, AV_PX_ACC_DK);
        prect(g, 23, hy - 3, 2, 2, AV_PX_ACC2);
        break;
    case AV_ACC_BANDANA:
        prect(g, 13, hy + 3, 22, 3, AV_PX_ACC);
        phspan(g, hy + 3, 15, 32, AV_PX_ACC2);
        ptri(g, 35, hy + 4, 41, hy + 7, 37, hy + 10, AV_PX_ACC);
        ptri(g, 35, hy + 6, 40, hy + 11, 36, hy + 12, AV_PX_ACC_DK);
        break;
    default:
        break;
    }
}

static void raster_human_side(const cart_avatar_t *av, uint8_t step, bool blinking, av_grid_t g)
{
    int y0  = (av->age == AV_AGE_KID) ? 5 : (av->age == AV_AGE_TEEN ? 2 : 0);
    int bob = (step != 0) ? -1 : 0;
    int hy  = 11 + y0 + bob;
    int by  = hy + 20;
    int bh  = (av->age == AV_AGE_KID) ? 11 : 14;
    int ly  = by + bh - 1;
    int leg_h = (av->age == AV_AGE_KID) ? 7 : 10;

    int sbw = (av->body == AV_BODY_SLIM) ? 10
            : (av->body == AV_BODY_AVERAGE) ? 12
            : (av->body == AV_BODY_BROAD) ? 14 : 16;
    int tx = 24 - sbw / 2;

    /* 1. Back Hair Layer behind shoulder */
    draw_human_hair_back_layer(g, av, hy, true, false, step);

    /* 2. Far Arm (behind torso during dynamic walk stride, like LEFT WALK in ref!) */
    if (step != 0) {
        int fa_x = (step == 1) ? (tx - 5) : (tx + sbw + 2);
        int fa_y = by + 9;
        pthick_line(g, tx + 3, by + 4, fa_x, fa_y, 2, AV_PX_OUTFIT_DK);
        poval(g, fa_x + (step == 1 ? -1 : 1), fa_y + 2, 2, 2, AV_PX_SKIN_DK);
    }

    /* 3. Side Legs & Angled Sneakers/Boots (idle vs dynamic stride!) */
    bool is_fem = (av->gender == AV_GEN_FEM);
    if (step == 0) {
        /* Idle: clean stacked profile stance with peeking rear toe */
        prect(g, 21, ly, 6, leg_h, AV_PX_PANTS);
        prect(g, 25, ly, 2, leg_h, AV_PX_PANTS_DK);
        pline(g, 22, ly + 1, 22, ly + leg_h - 2, AV_PX_PANTS_HI);
        /* Rear shoe peeking left */
        prect(g, 16, ly + leg_h - 1, 6, 3, is_fem ? AV_PX_BOOT_DK : AV_PX_OUTFIT_DK);
        phspan(g, ly + leg_h + 1, 16, 21, AV_PX_TRIM_DK);
        /* Near shoe facing left */
        if (is_fem) {
            prect(g, 20, ly + leg_h - 3, 7, 5, AV_PX_BOOT);
            prect(g, 18, ly + leg_h,     9, 3, AV_PX_BOOT);
            phspan(g, ly + leg_h - 3, 20, 26, AV_PX_BOOT_HI);
            phspan(g, ly + leg_h + 2, 18, 26, AV_PX_BOOT_DK);
        } else {
            prect(g, 19, ly + leg_h - 1, 9, 4, AV_PX_OUTFIT);
            prect(g, 18, ly + leg_h,     4, 2, AV_PX_TRIM);   /* white sneaker toe-cap */
            phspan(g, ly + leg_h + 2, 18, 27, AV_PX_TRIM);    /* crisp white sole */
        }
    } else {
        /* Dynamic Stride matching LEFT WALK (column 4) in ref_anime_human_4dir! */
        int f_dx = (step == 1) ? -5 : 5;
        int b_dx = -f_dx;
        /* Back leg (darker shade, pushing off behind!) */
        pthick_line(g, 24, ly + 1, 24 + b_dx, ly + leg_h - 1, 2, AV_PX_PANTS_DK);
        if (is_fem) {
            poval(g, 23 + b_dx, ly + leg_h + 1, 4, 2, AV_PX_BOOT_DK);
        } else {
            poval(g, 23 + b_dx, ly + leg_h + 1, 4, 2, AV_PX_OUTFIT_DK);
            phspan(g, ly + leg_h + 2, 20 + b_dx, 26 + b_dx, AV_PX_TRIM_DK);
        }
        /* Front leg (foreground bright denim/legging + crisp sneaker/boot!) */
        pthick_line(g, 24, ly + 1, 24 + f_dx, ly + leg_h - 1, 2, AV_PX_PANTS);
        pline(g, 23, ly + 2, 23 + f_dx, ly + leg_h - 2, AV_PX_PANTS_HI);
        if (is_fem) {
            prect(g, 20 + f_dx, ly + leg_h - 2, 7, 4, AV_PX_BOOT);
            phspan(g, ly + leg_h - 2, 21 + f_dx, 26 + f_dx, AV_PX_BOOT_HI);
            phspan(g, ly + leg_h + 2, 19 + f_dx, 26 + f_dx, AV_PX_BOOT_DK);
        } else {
            prect(g, 19 + f_dx, ly + leg_h - 1, 9, 3, AV_PX_OUTFIT);
            prect(g, 18 + f_dx, ly + leg_h,     4, 2, AV_PX_TRIM);
            phspan(g, ly + leg_h + 2, 18 + f_dx, 27 + f_dx, AV_PX_TRIM);
        }
    }

    /* 4. Tailored Side Torso (Bomber Jacket / Pleated Tunic & Skirt / Hoodie) */
    prect(g, tx, by, sbw, bh, AV_PX_OUTFIT);
    phspan(g, by,     tx + 1, tx + sbw - 2, AV_PX_OUTFIT_HI);
    phspan(g, by + 1, tx + 1, tx + sbw - 2, AV_PX_OUTFIT_HI);
    phspan(g, by + bh - 2, tx, tx + sbw - 1, AV_PX_OUTFIT_DK);
    phspan(g, by + bh - 1, tx, tx + sbw - 1, AV_PX_OUTFIT_DK);

    if (is_fem) {
        /* Crisp white Peter Pan collar + flared pleated tunic & dark pleated skirt! */
        ptri(g, tx, by, tx + 6, by, tx + 1, by + 4, AV_PX_TRIM);
        pline(g, tx + 1, by + 4, tx + 5, by + 1, AV_PX_TRIM_DK);
        /* Tunic flare */
        prect(g, tx - 1, by + bh - 4, sbw + 2, 4, AV_PX_OUTFIT);
        pline(g, tx + 3, by + 5, tx + 2, by + bh - 1, AV_PX_OUTFIT_DK);
        /* Dark pleated skirt peeking cleanly below tunic! */
        prect(g, tx - 1, by + bh, sbw + 2, 4, AV_PX_PANTS_DK);
        pline(g, tx + 2, by + bh, tx + 1, by + bh + 3, AV_PX_PANTS);
        pline(g, tx + 6, by + bh, tx + 6, by + bh + 3, AV_PX_PANTS);
    } else if (av->gender == AV_GEN_MASC) {
        /* Open bomber jacket front showing crisp shaded white inner tee! */
        prect(g, tx, by + 1, 3, bh - 2, AV_PX_TRIM);
        pline(g, tx + 2, by + 2, tx + 2, by + bh - 2, AV_PX_TRIM_DK);
        pline(g, tx + 3, by + 1, tx + 3, by + bh - 2, AV_PX_OUTFIT_DK);
    } else {
        /* Varsity hoodie side stripe */
        prect(g, tx, by + 4, sbw, 3, AV_PX_TRIM);
        phspan(g, by + 6, tx, tx + sbw - 1, AV_PX_TRIM_DK);
    }

    /* 5. Near Arm (in foreground, swinging cleanly opposite to front leg!) */
    if (step == 0) {
        prect(g, 22, by + 2, 5, 8, AV_PX_OUTFIT);
        pline(g, 22, by + 2, 22, by + 8, AV_PX_OUTFIT_HI);
        pline(g, 26, by + 2, 26, by + 9, AV_PX_OUTFIT_DK);
        pline(g, 21, by + 3, 21, by + 10, AV_PX_INK); /* crisp arm-over-torso outline */
        phspan(g, by + 9, 22, 26, AV_PX_OUTFIT_DK);   /* cuff */
        prect(g, 22, by + 10, 4, 4, AV_PX_SKIN);
        phspan(g, by + 13, 22, 25, AV_PX_SKIN_DK);
    } else {
        int na_x = (step == 1) ? (tx + sbw + 1) : (tx - 4);
        int na_y = by + 9;
        pthick_line(g, 24, by + 3, na_x, na_y, 2, AV_PX_OUTFIT);
        pline(g, 23, by + 3, na_x - 1, na_y - 1, AV_PX_OUTFIT_HI);
        poval(g, na_x + (step == 1 ? 1 : -1), na_y + 2, 2, 2, AV_PX_SKIN);
        pset(g,  na_x + (step == 1 ? 1 : -1), na_y + 3, AV_PX_SKIN_DK);
    }

    /* 6. Slender Neck & TRUE Anime Side-Profile Head (facing LEFT!) */
    prect(g, 21, hy + 18, 6, 4, AV_PX_SKIN_DK);
    prect(g, 21, hy + 20, 5, 2, AV_PX_SKIN);
    /* Cranium & cheek base */
    poval(g, 23, hy + 9, 10, 9, AV_PX_SKIN);
    /* Authentic anime side-profile silhouette (forehead -> recessed bridge -> projecting nose -> lips -> chin!) */
    phspan(g, hy + 6,  14, 29, AV_PX_SKIN_HI);
    phspan(g, hy + 7,  14, 29, AV_PX_SKIN_HI);
    phspan(g, hy + 8,  14, 29, AV_PX_SKIN);
    phspan(g, hy + 9,  14, 29, AV_PX_SKIN);
    phspan(g, hy + 10, 14, 29, AV_PX_SKIN);
    phspan(g, hy + 11, 14, 29, AV_PX_SKIN);
    phspan(g, hy + 12, 14, 29, AV_PX_SKIN);
    phspan(g, hy + 13, 13, 28, AV_PX_SKIN);
    phspan(g, hy + 14, 12, 28, AV_PX_SKIN); /* cute anime nose tip! */
    phspan(g, hy + 15, 13, 27, AV_PX_SKIN);
    phspan(g, hy + 16, 14, 27, AV_PX_SKIN);
    phspan(g, hy + 17, 14, 26, AV_PX_SKIN);
    phspan(g, hy + 18, 15, 25, AV_PX_SKIN);
    phspan(g, hy + 19, 17, 24, AV_PX_SKIN_DK); /* tucked chin shadow */
    /* Gentle side smile pixel & rosy anime cheek */
    pset(g, 15, hy + 17, AV_PX_SKIN_DK);
    if (is_fem || av->age == AV_AGE_KID) {
        phspan(g, hy + 16, 17, 19, AV_PX_BLUSH);
    }

    /* Single Side-Facing Glossy Anime Eye (x=15..18, y=hy+11..hy+15) cleanly below raised bangs! */
    phspan(g, hy + 9, 14, 18, AV_PX_HAIR_DK); /* eyebrow */
    if (blinking) {
        phspan(g, hy + 13, 15, 18, AV_PX_INK);
    } else {
        phspan(g, hy + 11, 14, 18, AV_PX_INK); /* crisp upper lash */
        prect(g, 15, hy + 12, 4, 4, AV_PX_INK);
        prect(g, 18, hy + 12, 1, 4, AV_PX_EYE_HI);   /* back white sclera */
        prect(g, 15, hy + 12, 2, 4, AV_PX_EYE_IRIS); /* vibrant iris */
        prect(g, 16, hy + 13, 2, 2, AV_PX_INK);      /* deep pupil */
        pset(g,  15, hy + 12, AV_PX_EYE_HI);         /* bright top catchlight */
        pset(g,  17, hy + 15, AV_PX_EYE_HI);         /* lower sparkle */
        phspan(g, hy + 16, 15, 17, AV_PX_SKIN_DK);   /* soft lower lid */
    }

    /* 7. Side Hair Crown, Sweeping Bangs, Visible Ear & Accessories */
    draw_human_hair_front_layer(g, av, hy, false, false, true);
    draw_human_accessory(g, av, hy, false, false, true);
    poutline(g);
}

void cart_avatar_raster(const cart_avatar_t *in_av, uint8_t dir, uint8_t walk_phase, av_grid_t g)
{
    memset(g, AV_PX_NONE, CART_AVATAR_H * CART_AVATAR_W);
    cart_avatar_t av;
    if (in_av) { av = *in_av; cart_avatar_sanitize(&av); }
    else       { cart_avatar_default(&av); }

    if (av.gender == AV_GEN_PET) {
        raster_pet(&av, dir, walk_phase, g);
        return;
    }

    bool blinking = (walk_phase == 3);
    uint8_t step  = (walk_phase == 1 || walk_phase == 2) ? walk_phase : 0;

    if (dir == AV_DIR_LEFT || dir == AV_DIR_RIGHT) {
        raster_human_side(&av, step, blinking, g);
        if (dir == AV_DIR_RIGHT) pmirror_x(g);
        return;
    }

    /* ---------- FRONT (AV_DIR_DOWN) & BACK (AV_DIR_UP) VIEWS ---------- */
    bool front  = (dir == AV_DIR_DOWN);
    bool back   = (dir == AV_DIR_UP);
    bool is_fem = (av.gender == AV_GEN_FEM);

    int y0  = (av.age == AV_AGE_KID) ? 5 : (av.age == AV_AGE_TEEN ? 2 : 0);
    int bob = (step != 0) ? -1 : 0;
    int hy  = 11 + y0 + bob;
    int by  = hy + 20;
    int bh  = (av.age == AV_AGE_KID) ? 11 : 14;
    int ly  = by + bh - 1;
    int leg_h = (av.age == AV_AGE_KID) ? 7 : 10;

    int bw = (av.body == AV_BODY_SLIM) ? 16
           : (av.body == AV_BODY_AVERAGE) ? 18
           : (av.body == AV_BODY_BROAD) ? 20 : 22;
    int bx = (CART_AVATAR_W - bw) / 2;

    /* 1. Back Hair Layer (behind shoulders in Front view; in Back view drawn over torso below!) */
    if (!back) {
        draw_human_hair_back_layer(g, &av, hy, false, false, step);
    }

    /* 2. Legs & Detailed Anime Sneakers / Cuffed Boots (with alternating walk lift!) */
    int ly_l = ly + (step == 1 ? -2 : 0);
    int ly_r = ly + (step == 2 ? -2 : 0);
    int lw   = is_fem ? 5 : 6;
    int lx1  = 23 - lw;       /* left leg */
    int lx2  = 25;            /* right leg (clean 2px center gap!) */

    /* Left leg */
    prect(g, lx1, ly_l, lw, leg_h, AV_PX_PANTS);
    pline(g, lx1 + 1, ly_l + 1, lx1 + 1, ly_l + leg_h - 2, AV_PX_PANTS_HI);
    pline(g, lx1 + lw - 1, ly_l, lx1 + lw - 1, ly_l + leg_h - 1, AV_PX_PANTS_DK);
    if (back && !is_fem) {
        /* Rear jean pocket detail! */
        prect(g, lx1 + 1, ly_l + 2, 3, 3, AV_PX_PANTS_DK);
    }
    /* Right leg */
    prect(g, lx2, ly_r, lw, leg_h, AV_PX_PANTS);
    pline(g, lx2 + 1, ly_r + 1, lx2 + 1, ly_r + leg_h - 2, AV_PX_PANTS_HI);
    pline(g, lx2 + lw - 1, ly_r, lx2 + lw - 1, ly_r + leg_h - 1, AV_PX_PANTS_DK);
    if (back && !is_fem) {
        prect(g, lx2 + 2, ly_r + 2, 3, 3, AV_PX_PANTS_DK);
    }

    /* Detailed Footwear */
    if (is_fem) {
        /* Cute laced ankle boots with top cuff & sole */
        prect(g, lx1 - 1, ly_l + leg_h - 3, lw + 1, 5, AV_PX_BOOT);
        phspan(g, ly_l + leg_h - 3, lx1 - 1, lx1 + lw - 1, AV_PX_BOOT_HI);
        phspan(g, ly_l + leg_h + 1, lx1 - 1, lx1 + lw - 1, AV_PX_BOOT_DK);
        prect(g, lx2,     ly_r + leg_h - 3, lw + 1, 5, AV_PX_BOOT);
        phspan(g, ly_r + leg_h - 3, lx2,     lx2 + lw,     AV_PX_BOOT_HI);
        phspan(g, ly_r + leg_h + 1, lx2,     lx2 + lw,     AV_PX_BOOT_DK);
    } else {
        /* Crisp 90s Arcade Sneakers (accent upper + white toe-cap & rubber sole!) */
        prect(g, lx1 - 1, ly_l + leg_h - 1, lw + 1, 3, AV_PX_OUTFIT);
        phspan(g, ly_l + leg_h + 1, lx1 - 1, lx1 + lw - 1, AV_PX_TRIM);
        if (front) prect(g, lx1 - 1, ly_l + leg_h, 4, 2, AV_PX_TRIM);
        prect(g, lx2,     ly_r + leg_h - 1, lw + 1, 3, AV_PX_OUTFIT);
        phspan(g, ly_r + leg_h + 1, lx2,     lx2 + lw,     AV_PX_TRIM);
        if (front) prect(g, lx2 + 3, ly_r + leg_h, 4, 2, AV_PX_TRIM);
    }

    /* 3. Tailored 3-Tone Anime Outfit / Torso */
    prect(g, bx, by, bw, bh, AV_PX_OUTFIT);
    phspan(g, by,     bx + 1, bx + bw - 2, AV_PX_OUTFIT_HI);
    phspan(g, by + 1, bx + 1, bx + bw - 2, AV_PX_OUTFIT_HI);
    phspan(g, by + bh - 2, bx, bx + bw - 1, AV_PX_OUTFIT_DK);
    phspan(g, by + bh - 1, bx, bx + bw - 1, AV_PX_OUTFIT_DK);
    pline(g, bx,          by + 2, bx,          by + bh - 2, AV_PX_OUTFIT_DK);
    pline(g, bx + bw - 1, by + 2, bx + bw - 1, by + bh - 2, AV_PX_OUTFIT_DK);

    if (is_fem) {
        /* MEI-style pleated anime tunic + crisp white collar + flared dark pleated skirt! */
        if (front) {
            ptri(g, 19, by, 24, by + 4, 18, by + 4, AV_PX_TRIM);
            ptri(g, 28, by, 24, by + 4, 29, by + 4, AV_PX_TRIM);
            pline(g, 18, by + 4, 23, by + 3, AV_PX_TRIM_DK);
            pline(g, 29, by + 4, 24, by + 3, AV_PX_TRIM_DK);
            pline(g, 23, by + 4, 23, by + bh - 1, AV_PX_OUTFIT_DK);
            pline(g, 24, by + 4, 24, by + bh - 1, AV_PX_OUTFIT_HI);
            pset(g,  24, by + 6, AV_PX_TRIM);
            pset(g,  24, by + 9, AV_PX_TRIM);
        } else {
            phspan(g, by,     19, 28, AV_PX_TRIM);
            phspan(g, by + 1, 20, 27, AV_PX_TRIM_DK);
        }
        /* Flared tunic lower hem */
        prect(g, bx - 1, by + bh - 3, bw + 2, 3, AV_PX_OUTFIT);
        phspan(g, by + bh - 1, bx - 1, bx + bw, AV_PX_OUTFIT_DK);
        /* Dark pleated anime skirt peeking cleanly underneath! */
        prect(g, bx - 2, by + bh, bw + 4, 4, AV_PX_PANTS_DK);
        for (int sx = bx; sx < bx + bw; sx += 4) {
            pline(g, sx, by + bh, sx, by + bh + 3, AV_PX_PANTS);
        }
    } else if (av.gender == AV_GEN_MASC) {
        /* KENJI-style open bomber jacket over shaded white tee + rear yoke seam! */
        if (front) {
            prect(g, 21, by + 1, 6, bh - 2, AV_PX_TRIM);
            pline(g, 21, by + 1, 21, by + bh - 2, AV_PX_TRIM_DK);
            pline(g, 26, by + 1, 26, by + bh - 2, AV_PX_TRIM_DK);
            phspan(g, by + bh - 2, 21, 26, AV_PX_TRIM_DK);
            /* Crisp jacket lapels & ribbed collar */
            pline(g, 20, by, 20, by + bh - 1, AV_PX_INK);
            pline(g, 27, by, 27, by + bh - 1, AV_PX_INK);
            phspan(g, by + bh - 4, bx + 2, 18, AV_PX_OUTFIT_DK); /* pockets */
            phspan(g, by + bh - 4, 29, bx + bw - 3, AV_PX_OUTFIT_DK);
        } else {
            /* Back bomber jacket yoke seam + ribbed collar & waistband */
            phspan(g, by,     19, 28, AV_PX_OUTFIT_DK);
            phspan(g, by + 4, bx + 1, bx + bw - 2, AV_PX_OUTFIT_DK);
            pline(g, 23, by + 4, 23, by + bh - 3, AV_PX_OUTFIT_DK);
            pline(g, 24, by + 4, 24, by + bh - 3, AV_PX_OUTFIT_HI);
        }
    } else {
        /* Stylish arcade varsity hoodie */
        prect(g, bx, by + 4, bw, 3, AV_PX_TRIM);
        phspan(g, by + 6, bx, bx + bw - 1, AV_PX_TRIM_DK);
        if (front) {
            prect(g, 21, by + 1, 1, 4, AV_PX_TRIM);
            prect(g, 26, by + 1, 1, 4, AV_PX_TRIM);
            prect(g, 19, by + bh - 4, 10, 3, AV_PX_OUTFIT_DK);
        } else {
            prect(g, 19, by, 10, 4, AV_PX_OUTFIT_DK);
            phspan(g, by + 1, 20, 27, AV_PX_OUTFIT);
        }
    }
    if (av.age == AV_AGE_ELDER) {
        phspan(g, by,     bx + 1, bx + bw - 2, AV_PX_TRIM);
        phspan(g, by + 1, bx + 2, bx + bw - 3, AV_PX_TRIM_DK);
    }

    /* 4. Articulated Rounded-Shoulder Sleeves & Anime Hands (swinging naturally with walk!) */
    int ay_l = by + 1 + (step == 2 ? -1 : (step == 1 ? 1 : 0));
    int ay_r = by + 1 + (step == 1 ? -1 : (step == 2 ? 1 : 0));
    int al = bx - 5;
    int ar = bx + bw;
    if (al >= 3) {
        prect(g, al, ay_l + 1, 5, 8, AV_PX_OUTFIT);
        phspan(g, ay_l, al + 1, al + 4, AV_PX_OUTFIT_HI); /* smoothly sloped shoulder! */
        pline(g, al, ay_l + 1, al, ay_l + 7, AV_PX_OUTFIT_HI);
        pline(g, al + 4, ay_l + 2, al + 4, ay_l + 9, AV_PX_INK); /* sleeve/torso crease */
        phspan(g, ay_l + 8, al, al + 4, AV_PX_OUTFIT_DK);        /* cuff */
        prect(g, al + 1, ay_l + 9, 3, 4, AV_PX_SKIN);
        pset(g,  al + 4, ay_l + 10, AV_PX_SKIN);                 /* thumb */
        phspan(g, ay_l + 12, al + 1, al + 3, AV_PX_SKIN_DK);
    }
    if (ar + 5 <= CART_AVATAR_W - 3) {
        prect(g, ar, ay_r + 1, 5, 8, AV_PX_OUTFIT);
        phspan(g, ay_r, ar, ar + 3, AV_PX_OUTFIT_HI);
        pline(g, ar + 4, ay_r + 1, ar + 4, ay_r + 7, AV_PX_OUTFIT_HI);
        pline(g, ar, ay_r + 2, ar, ay_r + 9, AV_PX_INK);
        phspan(g, ay_r + 8, ar, ar + 4, AV_PX_OUTFIT_DK);
        prect(g, ar + 1, ay_r + 9, 3, 4, AV_PX_SKIN);
        pset(g,  ar,     ay_r + 10, AV_PX_SKIN);
        phspan(g, ay_r + 12, ar + 1, ar + 3, AV_PX_SKIN_DK);
    }

    /* 5. Slender Neck & Sculpted Tapered Anime Head (22x20 px!) */
    prect(g, 21, by - 2, 6, 3, AV_PX_SKIN_DK);
    if (front) prect(g, 22, by, 4, 2, AV_PX_SKIN);

    /* Sculpted oval-tapered anime face shape (NOT a flat rectangle!) */
    phspan(g, hy + 0,  17, 30, AV_PX_SKIN_HI);
    phspan(g, hy + 1,  15, 32, AV_PX_SKIN_HI);
    phspan(g, hy + 2,  14, 33, AV_PX_SKIN_HI);
    for (int ry = 3; ry <= 12; ry++) phspan(g, hy + ry, 13, 34, AV_PX_SKIN);
    phspan(g, hy + 13, 14, 33, AV_PX_SKIN);
    phspan(g, hy + 14, 14, 33, AV_PX_SKIN);
    phspan(g, hy + 15, 15, 32, AV_PX_SKIN);
    phspan(g, hy + 16, 16, 31, AV_PX_SKIN);
    phspan(g, hy + 17, 17, 30, AV_PX_SKIN);
    phspan(g, hy + 18, 19, 28, AV_PX_SKIN);
    phspan(g, hy + 19, 21, 26, AV_PX_SKIN_DK); /* soft rounded anime chin! */
    phspan(g, hy + 20, 21, 26, AV_PX_INK);     /* crisp chin/neck separation */
    /* Soft upper forehead bounce & cheekbone contour */
    phspan(g, hy + 5, 16, 31, AV_PX_SKIN_HI);

    /* Peeking Ears */
    if (av.hair_style != AV_HAIR_HIJAB) {
        prect(g, 11, hy + 11, 2, 4, AV_PX_SKIN);
        pset(g,  12, hy + 13, AV_PX_SKIN_DK);
        prect(g, 35, hy + 11, 2, 4, AV_PX_SKIN);
        pset(g,  35, hy + 13, AV_PX_SKIN_DK);
    }

    /* 6. Expressive Anime Face (Front ONLY!) */
    if (front) {
        /* Delicate arched eyebrows cleanly below bangs */
        phspan(g, hy + 9, 15, 19, AV_PX_HAIR_DK);
        phspan(g, hy + 9, 28, 32, AV_PX_HAIR_DK);

        if (blinking) {
            phspan(g, hy + 13, 15, 19, AV_PX_INK);
            pset(g, 14, hy + 12, AV_PX_INK);
            phspan(g, hy + 13, 28, 32, AV_PX_INK);
            pset(g, 33, hy + 12, AV_PX_INK);
        } else {
            /* Left Glossy 5x5 Anime Eye (x=15..19, y=hy+11..hy+15) — 100% open & bright! */
            phspan(g, hy + 11, 15, 19, AV_PX_INK); /* curved upper lash */
            if (is_fem) pset(g, 14, hy + 12, AV_PX_INK);
            prect(g, 15, hy + 12, 5, 4, AV_PX_EYE_IRIS);
            prect(g, 15, hy + 12, 1, 4, AV_PX_EYE_HI);   /* crisp outer white sclera */
            prect(g, 17, hy + 13, 2, 2, AV_PX_INK);      /* deep glossy pupil */
            pset(g,  16, hy + 12, AV_PX_EYE_HI);         /* big upper-left catchlight */
            pset(g,  17, hy + 12, AV_PX_EYE_HI);
            pset(g,  19, hy + 15, AV_PX_EYE_HI);         /* bottom-right sparkle */
            phspan(g, hy + 16, 16, 19, AV_PX_SKIN_DK);

            /* Right Glossy 5x5 Anime Eye (x=28..32, y=hy+11..hy+15) */
            phspan(g, hy + 11, 28, 32, AV_PX_INK);
            if (is_fem) pset(g, 33, hy + 12, AV_PX_INK);
            prect(g, 28, hy + 12, 5, 4, AV_PX_EYE_IRIS);
            prect(g, 32, hy + 12, 1, 4, AV_PX_EYE_HI);   /* crisp outer white sclera */
            prect(g, 29, hy + 13, 2, 2, AV_PX_INK);      /* deep glossy pupil */
            pset(g,  29, hy + 12, AV_PX_EYE_HI);         /* big upper-left catchlight */
            pset(g,  30, hy + 12, AV_PX_EYE_HI);
            pset(g,  31, hy + 15, AV_PX_EYE_HI);         /* bottom-right sparkle */
            phspan(g, hy + 16, 28, 31, AV_PX_SKIN_DK);
        }

        /* Cute rosy anime blush ovals */
        if (is_fem || av.age == AV_AGE_KID) {
            prect(g, 14, hy + 16, 3, 2, AV_PX_BLUSH);
            prect(g, 31, hy + 16, 3, 2, AV_PX_BLUSH);
        } else {
            phspan(g, hy + 16, 15, 16, AV_PX_BLUSH);
            phspan(g, hy + 16, 31, 32, AV_PX_BLUSH);
        }

        /* Subtle anime nose dot & warm curved smile! */
        pset(g, 23, hy + 15, AV_PX_SKIN_DK);
        phspan(g, hy + 18, 22, 25, AV_PX_SKIN_DK);
        pset(g, 21, hy + 17, AV_PX_SKIN_DK);
        pset(g, 26, hy + 17, AV_PX_SKIN_DK);

        if (av.age == AV_AGE_ELDER && av.gender == AV_GEN_MASC) {
            prect(g, 19, hy + 16, 10, 2, AV_PX_HAIR);
            phspan(g, hy + 16, 20, 27, AV_PX_HAIR_HI);
        }
    }

    /* 7. Top/Front/Back Layered Anime Hair + Accessories + Outer Ink Outline */
    if (back) {
        draw_human_hair_back_layer(g, &av, hy, false, true, step);
    }
    draw_human_hair_front_layer(g, &av, hy, front, back, false);
    draw_human_accessory(g, &av, hy, front, back, false);
    poutline(g);
}
