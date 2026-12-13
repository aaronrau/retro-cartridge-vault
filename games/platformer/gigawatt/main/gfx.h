// GigaWatt 8-bit band drawing primitives & cyber-industrial AI-grid palette (155x155 circular AMOLED).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define LW     155
#define LH     155
#define LWP    160
#define TILE   8
#define LC     77
#define VIEW_R 72
#define NSEG   48

typedef struct {
    uint8_t *px;
    int y0, y1;
} band_t;

enum {
    P_BG = 0,
    /* Sky & Cyber-Industrial Backgrounds */
    P_SKY, P_SKY_HI, P_CLOUD, P_CLOUD_SH, P_TOWER_BG, P_TOWER_DK,
    P_VAULT_BG, P_VAULT_BK, P_VAULT_DK, P_COPPER,
    P_STAR_SKY, P_STAR_GLOW,
    P_HALL_BG, P_RACK_DK, P_RACK_LED,
    /* Girders, Ladders, Concrete, Crates, Turbines, Voltage */
    P_GIRDER, P_GIRDER_HI, P_GIRDER_DK,
    P_LADDER, P_LADDER_DK,
    P_STEEL, P_STEEL_HI, P_STEEL_DK,
    P_PCB, P_PCB_HI, P_PCB_DK,
    P_CRATE, P_CRATE_HI, P_CRATE_DK,
    P_CHIP, P_CHIP_HI, P_CHIP_DK,
    P_USED, P_USED_DK,
    P_TURB, P_TURB_HI, P_TURB_DK,
    P_VOLT, P_VOLT_HI,
    P_WATT, P_WATT_HI, P_WATT_DK,
    P_BREAK, P_BREAK_HI,
    P_CANNON, P_CANNON_HI,
    /* Playable Tycoon Heroes: Jacket (Nvidia-style), Rocket (xAI/SpaceX-style), Prez (Policy-style) */
    P_JACKET, P_JACKET_HI, P_SILVER,
    P_SUIT, P_SUIT_DK, P_TIE_RED, P_HAIR_GOLD,
    P_SKIN, P_SKIN_SH, P_HAIR_DK,
    P_CRYO, P_CRYO_HI, P_CRYO_DK,
    P_DRONE, P_DRONE_HI,
    /* Hazards & Boss */
    P_BARREL, P_BARREL_HI, P_BARREL_DK,
    P_TAPE, P_TAPE_DK,
    P_TARIFF, P_TARIFF_DK,
    P_TITAN, P_TITAN_HI, P_TITAN_DK, P_TITAN_CORE,
    /* UI & HUD */
    P_WHITE, P_CREAM, P_GREY, P_DGREY, P_INK,
    P_PANEL, P_PANEL_HI, P_PANEL_EDGE,
    P_GOLD, P_GOLD_DK, P_GREEN, P_GREEN_DK,
    P_RED, P_RED_DK, P_CYAN, P_CYAN_DK,
    P_PURPLE, P_PURPLE_DK, P_ORANGE, P_MAGENTA,
    P_COUNT
};

extern const uint16_t gfx_palette[P_COUNT];
extern uint8_t gfx_xa[LH], gfx_xb[LH];

static inline int gfx_maxi(int a, int b) { return a > b ? a : b; }
static inline int gfx_mini(int a, int b) { return a < b ? a : b; }
static inline float gfx_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void gfx_init(void);
void gfx_clip(bool on);

static inline uint8_t *gfx_row(const band_t *B, int y) { return B->px + (y - B->y0) * LWP; }
void pset(const band_t *B, int x, int y, uint8_t c);
void hspan(const band_t *B, int y, int xa, int xb, uint8_t c);
void fill_rect(const band_t *B, int x, int y, int w, int h, uint8_t c);
void fill_circle(const band_t *B, int cx, int cy, int r, uint8_t c);
void ring_circle(const band_t *B, int cx, int cy, int r, uint8_t c);
void draw_box(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge);
void draw_btn(const band_t *B, int x, int y, int w, int h, uint8_t fill, uint8_t edge, const char *txt, uint8_t col);
void draw_text(const band_t *B, const char *t, int x, int y, uint8_t c, int scale);
int text_width(const char *t, int scale);
void draw_label(const band_t *B, const char *t, int y, uint8_t c, int scale);
void draw_label_shadow(const band_t *B, const char *t, int y, uint8_t c, uint8_t sh, int scale);
void ring_draw(const band_t *B, const uint8_t *seg_col);
int ring_seg(float ang);
