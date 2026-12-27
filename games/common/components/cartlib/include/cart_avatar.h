// Portable HD-2D 16-Bit JRPG Pixel Avatar (24x30), 32-bit DNA codec & 3-tone RGB565 sprite rasterizer.
// Shared across Pixel Park HD-2D Library OS and every ESP32-S3 cartridge game via cartlib.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CART_AVATAR_MAGIC    0x31564143u /* "CAV1" */
#define CART_AVATAR_NAME_MAX 10          /* Up to 9 uppercase ASCII chars + NUL */
#define CART_AVATAR_W        48
#define CART_AVATAR_H        60

typedef enum {
    AV_DEMO_EAST_ASIAN = 0,
    AV_DEMO_SOUTH_ASIAN,
    AV_DEMO_BLACK,
    AV_DEMO_LATINO,
    AV_DEMO_MID_EAST,
    AV_DEMO_EUROPEAN,
    AV_DEMO_INDIGENOUS,
    AV_DEMO_CUSTOM,
    AV_DEMO_COUNT
} cart_av_demo_t;

typedef enum {
    AV_SKIN_PORCELAIN = 0,
    AV_SKIN_PEACH,
    AV_SKIN_GOLDEN,
    AV_SKIN_OLIVE,
    AV_SKIN_CARAMEL,
    AV_SKIN_CHESTNUT,
    AV_SKIN_UMBER,
    AV_SKIN_EBONY,
    AV_SKIN_COUNT
} cart_av_skin_t;

typedef enum {
    AV_HAIR_SHORT = 0,
    AV_HAIR_SPIKY,
    AV_HAIR_LONG,
    AV_HAIR_PONYTAIL,
    AV_HAIR_PIGTAILS,
    AV_HAIR_AFRO,
    AV_HAIR_LOCS,
    AV_HAIR_CURLY,
    AV_HAIR_BOB,
    AV_HAIR_BUN,
    AV_HAIR_FADE,
    AV_HAIR_BALD,
    AV_HAIR_HIJAB,
    AV_HAIR_COUNT
} cart_av_hair_t;

typedef enum {
    AV_HCOL_BLACK = 0,
    AV_HCOL_DK_BROWN,
    AV_HCOL_CHESTNUT,
    AV_HCOL_BLONDE,
    AV_HCOL_AUBURN,
    AV_HCOL_SILVER,
    AV_HCOL_BLUE,
    AV_HCOL_PINK,
    AV_HCOL_COUNT
} cart_av_hcol_t;

typedef enum {
    AV_BODY_SLIM = 0,
    AV_BODY_AVERAGE,
    AV_BODY_BROAD,
    AV_BODY_PLUS,
    AV_BODY_COUNT
} cart_av_body_t;

typedef enum {
    AV_GEN_FEM = 0,
    AV_GEN_MASC,
    AV_GEN_NB,
    AV_GEN_PET,       /* Dogs & Cats avatar species (hair_style encodes breed 0..11!) */
    AV_GEN_COUNT
} cart_av_gender_t;

typedef enum {
    /* 6 Dog Breeds */
    AV_PET_SHIBA = 0,
    AV_PET_CORGI,
    AV_PET_GOLDEN,
    AV_PET_HUSKY,
    AV_PET_POODLE,
    AV_PET_PUG,
    /* 6 Cat Breeds */
    AV_PET_TABBY,
    AV_PET_TUXEDO,
    AV_PET_CALICO,
    AV_PET_SIAMESE,
    AV_PET_PERSIAN,
    AV_PET_VOID_CAT,
    AV_PET_COUNT
} cart_av_pet_breed_t;

typedef enum {
    AV_AGE_KID = 0,
    AV_AGE_TEEN,
    AV_AGE_ADULT,
    AV_AGE_ELDER,
    AV_AGE_COUNT
} cart_av_age_t;

typedef enum {
    AV_OUTFIT_RED = 0,
    AV_OUTFIT_BLUE,
    AV_OUTFIT_GREEN,
    AV_OUTFIT_GOLD,
    AV_OUTFIT_PURPLE,
    AV_OUTFIT_TEAL,
    AV_OUTFIT_ORANGE,
    AV_OUTFIT_PINK,
    AV_OUTFIT_COUNT
} cart_av_outfit_t;

typedef enum {
    AV_ACC_NONE = 0,
    AV_ACC_PARK_EARS,
    AV_ACC_CAP,
    AV_ACC_GLASSES,
    AV_ACC_BOW,
    AV_ACC_CROWN,
    AV_ACC_BANDANA,
    AV_ACC_SHADES,
    AV_ACC_COUNT
} cart_av_acc_t;

typedef enum {
    AV_DIR_DOWN = 0,
    AV_DIR_LEFT = 1,
    AV_DIR_RIGHT = 2,
    AV_DIR_UP = 3,
} cart_av_dir_t;

/* Rich semantic tokens for 3-tone HD-2D JRPG shading */
enum {
    AV_PX_NONE = 0,
    AV_PX_INK,
    AV_PX_SKIN_HI,
    AV_PX_SKIN,
    AV_PX_SKIN_DK,
    AV_PX_BLUSH,
    AV_PX_EYE_HI,
    AV_PX_EYE_IRIS,
    AV_PX_HAIR_HI,
    AV_PX_HAIR,
    AV_PX_HAIR_DK,
    AV_PX_OUTFIT_HI,
    AV_PX_OUTFIT,
    AV_PX_OUTFIT_DK,
    AV_PX_TRIM,
    AV_PX_TRIM_DK,
    AV_PX_PANTS_HI,
    AV_PX_PANTS,
    AV_PX_PANTS_DK,
    AV_PX_BOOT_HI,
    AV_PX_BOOT,
    AV_PX_BOOT_DK,
    AV_PX_ACC,
    AV_PX_ACC2,
    AV_PX_ACC_DK,
    AV_PX_COUNT
};

typedef struct {
    uint32_t magic;
    uint8_t  registered;
    uint8_t  demo;
    uint8_t  skin;
    uint8_t  hair_style;
    uint8_t  hair_color;
    uint8_t  body;
    uint8_t  gender;
    uint8_t  age;
    uint8_t  outfit;
    uint8_t  accessory;
    char     name[CART_AVATAR_NAME_MAX];
} cart_avatar_t;

void cart_avatar_default(cart_avatar_t *av);
void cart_avatar_sanitize(cart_avatar_t *av);
void cart_avatar_apply_demo(cart_avatar_t *av, uint8_t demo);
void cart_avatar_apply_pet(cart_avatar_t *av, uint8_t breed);
void cart_avatar_randomize(cart_avatar_t *av, uint32_t seed);

static inline bool cart_avatar_is_pet(const cart_avatar_t *av) { return av && av->gender == AV_GEN_PET; }
static inline bool cart_avatar_is_dog(const cart_avatar_t *av) { return cart_avatar_is_pet(av) && av->hair_style < AV_PET_TABBY; }
static inline bool cart_avatar_is_cat(const cart_avatar_t *av) { return cart_avatar_is_pet(av) && av->hair_style >= AV_PET_TABBY; }

int         cart_av_preset_count(void);
int         cart_av_preset_index(const cart_avatar_t *av);
void        cart_avatar_apply_preset(cart_avatar_t *av, int idx);
const char *cart_av_preset_label(const cart_avatar_t *av);
const char *cart_av_pet_label(uint8_t breed);
const char *cart_av_pet_preset_label(uint8_t breed);

uint32_t cart_avatar_pack(const cart_avatar_t *av);
void     cart_avatar_unpack(uint32_t dna, cart_avatar_t *av);

const char *cart_av_demo_label(uint8_t v);
const char *cart_av_skin_label(uint8_t v);
const char *cart_av_hair_label(uint8_t v);
const char *cart_av_hcol_label(uint8_t v);
const char *cart_av_body_label(uint8_t v);
const char *cart_av_gender_label(uint8_t v);
const char *cart_av_age_label(uint8_t v);
const char *cart_av_outfit_label(uint8_t v);
const char *cart_av_acc_label(uint8_t v);

/* tone: 0 = highlight, 1 = base, 2 = shade */
uint16_t cart_av_skin_tone_rgb565(uint8_t skin, uint8_t tone);
uint16_t cart_av_hair_tone_rgb565(uint8_t hcol, uint8_t tone);
uint16_t cart_av_outfit_tone_rgb565(uint8_t outfit, uint8_t tone);
uint16_t cart_av_skin_rgb565(uint8_t skin, bool shade);
uint16_t cart_av_hair_rgb565(uint8_t hcol, bool shade);
uint16_t cart_av_outfit_rgb565(uint8_t outfit, bool shade);
uint16_t cart_av_token_rgb565(const cart_avatar_t *av, uint8_t token);

/* Rasterize a crisp 48x60 native anime 16-bit JRPG sprite into semantic tokens (AV_PX_*).
 * walk_phase: 0 = idle, 1 = left step, 2 = right step, 3 = idle blink. */
void cart_avatar_raster(const cart_avatar_t *av, uint8_t dir, uint8_t walk_phase,
                        uint8_t out_grid[CART_AVATAR_H][CART_AVATAR_W]);

#ifdef __cplusplus
}
#endif
