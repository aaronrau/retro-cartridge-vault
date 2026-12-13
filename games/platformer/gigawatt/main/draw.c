// GigaWatt robot-styled AI-Chip pixel-art renderer (band-based 155x155 circular AMOLED).
// Features: Trump, Elon, secret 3P Jensen (3 outfits each!), Princess Alice, shipping containers,
// cardboard boxes, gold-pinned AI chips, Donkey Kong girders/ladders/barrels & Giga-Hammer!
#include "game_int.h"

#include <stdio.h>
#include "help.h"

#define WORLD_Y0 8

static uint8_t s_ring[NSEG];
static int s_cam_x, s_shx, s_shy;
static uint8_t s_pulse;

static int bump_dy(int tx, int ty)
{
    for (int i = 0; i < MAX_BUMPS; i++) {
        if (W.bumps[i].used && W.bumps[i].tx == tx && W.bumps[i].ty == ty) {
            float u = W.bumps[i].t / 0.16f;
            return -(int)(sinf(u * PI_F) * 4.5f);
        }
    }
    return 0;
}

void draw_prepare(void)
{
    s_pulse = (uint8_t)((int)(W.t * 6.0f) & 3);
    s_shx = s_shy = 0;
    if (W.shake_t > 0.0f) {
        int amp = W.shake_t > 0.25f ? 2 : 1;
        s_shx = (((int)(W.t * 90.0f) & 1) ? amp : -amp);
        s_shy = (((int)(W.t * 70.0f) & 1) ? amp : -amp);
    }
    s_cam_x = (int)W.cam_x + s_shx;

    memset(s_ring, P_DGREY, sizeof(s_ring));
    if (W.mode == MODE_PLAY) {
        if (W.p[0].reactor_t > 0.0f) {
            static const uint8_t RC[4] = {P_GOLD, P_CYAN, P_GREEN, P_MAGENTA};
            int shift = (int)(W.t * 24.0f);
            for (int i = 0; i < NSEG; i++) s_ring[i] = RC[(i + shift) & 3];
        } else if (W.stage == STAGE_ARENA) {
            int p1 = clampi((W.p[0].cores * 24) / VS_WIN_CORES, 0, 24);
            int p2 = clampi((W.p[1].cores * 24) / VS_WIN_CORES, 0, 24);
            for (int i = 0; i < p1; i++) s_ring[i] = P_GREEN;
            for (int i = 0; i < p2; i++) s_ring[NSEG - 1 - i] = P_CYAN;
        } else {
            float prog = clampf(W.p[0].x / fmaxf(1.0f, (float)level_goal_x()), 0.0f, 1.0f);
            int fill = clampi((int)(prog * NSEG), 0, NSEG);
            for (int i = 0; i < fill; i++) s_ring[i] = (i == fill - 1) ? P_GOLD : P_GREEN;
            if (W.is_mp_run && W.p[1].used) {
                float p2 = clampf(W.p[1].x / fmaxf(1.0f, (float)level_goal_x()), 0.0f, 1.0f);
                int seg = clampi((int)(p2 * (NSEG - 1)), 0, NSEG - 1);
                s_ring[seg] = P_CYAN;
            }
        }
    } else if (W.mode == MODE_TITLE) {
        int spin = (int)(W.t * 14.0f) % NSEG;
        for (int i = 0; i < NSEG; i++) {
            int d = (i - spin + NSEG) % NSEG;
            s_ring[i] = (d < 6) ? P_GOLD : (d < 12) ? P_MAGENTA : (d < 18) ? P_CYAN : P_PANEL_HI;
        }
    } else {
        for (int i = 0; i < NSEG; i++) s_ring[i] = (i & 1) ? P_PANEL_EDGE : P_PANEL_HI;
    }
}

/* ------------------------------------------------------------------ Princess ALICE Sprite */

static void draw_heart(const band_t *B, int cx, int cy, uint8_t col)
{
    pset(B, cx - 1, cy - 1, col);
    pset(B, cx + 1, cy - 1, col);
    hspan(B, cy, cx - 2, cx + 3, col);
    hspan(B, cy + 1, cx - 1, cx + 2, col);
    pset(B, cx, cy + 2, col);
}

static void draw_alice(const band_t *B, int sx, int sy, bool saved)
{
    if (sy - 18 >= B->y1 || sy + 2 < B->y0) return;
    int wave = ((int)(W.t * 6.0f) & 1);
    int head_y = sy - 13;

    /* Golden Royal Tiara + Cyan Jewel */
    hspan(B, head_y - 2, sx - 2, sx + 3, P_GOLD);
    pset(B, sx - 2, head_y - 3, P_GOLD);
    pset(B, sx, head_y - 3, P_WATT_HI);
    pset(B, sx + 2, head_y - 3, P_GOLD);
    pset(B, sx, head_y - 2, P_CYAN);

    /* Flowing Blonde/Cream Princess Hair & Face */
    fill_rect(B, sx - 3, head_y - 1, 7, 2, P_HAIR_GOLD);
    fill_rect(B, sx - 4, head_y + 1, 1, 4, P_HAIR_GOLD);
    fill_rect(B, sx + 4, head_y + 1, 1, 4, P_HAIR_GOLD);
    fill_rect(B, sx - 3, head_y + 1, 7, 4, P_SKIN);
    pset(B, sx - 1, head_y + 2, P_INK);
    pset(B, sx + 1, head_y + 2, P_INK);

    /* Royal Magenta-Pink Cyber Gown with White Collar & AI Heart Brooch */
    fill_rect(B, sx - 3, sy - 8, 7, 3, P_MAGENTA);
    hspan(B, sy - 8, sx - 2, sx + 3, P_WHITE);
    pset(B, sx, sy - 7, P_CYAN);
    fill_rect(B, sx - 4, sy - 5, 9, 4, P_MAGENTA);
    hspan(B, sy - 2, sx - 4, sx + 5, P_CREAM);
    /* Waving arms */
    fill_rect(B, sx - 5, sy - 8 - wave, 2, 2, P_SKIN);
    fill_rect(B, sx + 4, sy - 8 - (1 - wave), 2, 2, P_SKIN);
    /* Slippers */
    fill_rect(B, sx - 3, sy - 1, 2, 1, P_GOLD);
    fill_rect(B, sx + 2, sy - 1, 2, 1, P_GOLD);

    if (saved) {
        draw_heart(B, sx, sy - 19 - wave, P_MAGENTA);
    }
}

/* ------------------------------------------------------------------ Robot-Styled Tycoon Heroes (3 Outfits Each!) */

static void draw_hero(const band_t *B, int sx, int sy, uint8_t hero_id, uint8_t outfit,
                      uint8_t power, int8_t dir, bool climbing, bool grounded,
                      float anim, bool reactor, bool pod)
{
    if (pod) {
        /* 2P Co-Op Rescue Robot Drone Pod */
        fill_circle(B, sx, sy - 8, 8, P_DRONE);
        ring_circle(B, sx, sy - 8, 8, P_DRONE_HI);
        fill_rect(B, sx - 9, sy - 17, 6, 2, P_STEEL_HI);
        fill_rect(B, sx + 4, sy - 17, 6, 2, P_STEEL_HI);
        fill_rect(B, sx - 2, sy - 11, 5, 5, P_SKIN);
        pset(B, sx + dir, sy - 9, P_INK);
        return;
    }

    bool big = (power >= POW_OVER);
    int h = big ? 15 : 11;
    if (sy - h - 4 >= B->y1 || sy + 2 < B->y0) return;

    bool is_bot = (outfit == OUTFIT_BOT);
    bool is_vip = (outfit == OUTFIT_VIP);

    uint8_t coat = P_SUIT, coat_hi = P_STEEL_HI, hair = P_HAIR_GOLD, accent = P_TIE_RED;
    uint8_t face = is_bot ? P_STEEL_HI : P_SKIN;

    if (hero_id == HERO_TRUMP) {
        hair = P_HAIR_GOLD;
        if (is_bot) {
            coat = P_STEEL; coat_hi = P_CYAN; accent = P_TIE_RED;
        } else if (is_vip) {
            coat = P_GOLD; coat_hi = P_WATT_HI; accent = P_TIE_RED;
        } else {
            coat = P_SUIT; coat_hi = P_SUIT_DK; accent = P_TIE_RED;
        }
    } else if (hero_id == HERO_VANCE) {
        /* JD VANCE: dark hair + signature full beard + VP Suit / Cyber-Bot / Tech Vest! */
        hair = P_HAIR_DK;
        if (is_bot) {
            coat = P_STEEL; coat_hi = P_BREAK_HI; accent = P_BREAK;
        } else if (is_vip) {
            coat = P_TURB_DK; coat_hi = P_WHITE; accent = P_TURB_HI;
        } else {
            coat = P_SUIT_DK; coat_hi = P_SUIT; accent = P_BREAK;
        }
    } else if (hero_id == HERO_ELON) {
        hair = P_HAIR_DK;
        if (is_bot) {
            coat = P_WHITE; coat_hi = P_STEEL_HI; accent = P_CYAN;
        } else if (is_vip) {
            coat = P_ORANGE; coat_hi = P_WHITE; accent = P_GOLD;
        } else {
            coat = P_JACKET; coat_hi = P_STEEL_HI; accent = P_WHITE;
        }
    } else {
        /* JENSEN HUANG */
        hair = P_SILVER;
        if (is_bot) {
            coat = P_INK; coat_hi = P_PCB_HI; accent = P_PCB_HI;
        } else if (is_vip) {
            coat = P_PCB_DK; coat_hi = P_GOLD; accent = P_GOLD;
        } else {
            coat = P_JACKET; coat_hi = P_JACKET_HI; accent = P_PCB_HI;
        }
    }

    if (power == POW_CRYO) {
        coat_hi = P_CRYO_HI;
        accent = P_CRYO;
    }
    if (reactor) {
        static const uint8_t RCOL[4] = {P_GOLD, P_CYAN, P_GREEN, P_MAGENTA};
        coat = RCOL[s_pulse];
        coat_hi = P_WHITE;
    }

    int step = climbing ? ((int)anim & 1) : (grounded ? ((int)anim % 3) : 1);
    int head_y = sy - h;
    int torso_y = head_y + 5;
    int torso_h = big ? 6 : 4;

    /* ELON's Stainless-Steel Starship Jetpack Thrusters! */
    if (hero_id == HERO_ELON) {
        int px = (dir > 0) ? (sx - 6) : (sx + 4);
        fill_rect(B, px, torso_y, 3, torso_h + 1, is_vip ? P_WHITE : P_STEEL_HI);
        pset(B, px + 1, torso_y + 1, P_CYAN);
        if (!grounded && !climbing) {
            uint8_t fl = is_bot ? P_CYAN : ((s_pulse & 1) ? P_GOLD : P_ORANGE);
            fill_rect(B, px, torso_y + torso_h + 1, 3, 3, fl);
        }
    }

    /* Cyber-Bot Antenna when wearing CYBER-BOT Robot Outfit! */
    if (is_bot) {
        pset(B, sx, head_y - 2, P_STEEL_HI);
        pset(B, sx, head_y - 3, (s_pulse & 1) ? P_CYAN : P_GREEN);
    }

    /* Hair + Head */
    fill_rect(B, sx - 3, head_y, 7, 2, hair);
    if (hero_id == HERO_TRUMP) {
        /* Signature swept golden hair wave */
        hspan(B, head_y - 1, sx - 3, sx + 4, P_HAIR_GOLD);
        pset(B, sx + (dir > 0 ? 3 : -3), head_y, P_WATT_HI);
    } else if (hero_id == HERO_JENSEN) {
        /* Swept silver hair */
        hspan(B, head_y - 1, sx - 2, sx + 3, P_WHITE);
    }
    fill_rect(B, sx - 3, head_y + 2, 7, 3, face);

    if (!climbing) {
        if (is_bot || power == POW_CRYO) {
            /* Sleek Glowing Robot LED Visor! */
            hspan(B, head_y + 3, sx - 2, sx + 3, (hero_id == HERO_JENSEN && is_bot) ? P_PCB_HI : P_CYAN);
            pset(B, sx + (dir > 0 ? 2 : -2), head_y + 3, P_WHITE);
        } else {
            pset(B, sx + (dir > 0 ? 2 : -2), head_y + 3, P_INK);
        }
        /* JD VANCE's unmistakable full dark beard! */
        if (hero_id == HERO_VANCE) {
            uint8_t bc = is_bot ? P_STEEL_DK : P_HAIR_DK;
            hspan(B, head_y + 4, sx - 3, sx + 4, bc);
            pset(B, sx - 3, head_y + 3, bc);
            pset(B, sx + 3, head_y + 3, bc);
        }
    } else {
        fill_rect(B, sx - 3, head_y + 1, 7, 3, hair);
    }

    /* Distinct Outfits per Hero! */
    fill_rect(B, sx - 3, torso_y, 7, torso_h, coat);
    pset(B, sx - 2, torso_y, coat_hi);
    pset(B, sx + 2, torso_y, coat_hi);

    if ((hero_id == HERO_TRUMP || hero_id == HERO_VANCE) && !climbing) {
        if (hero_id == HERO_VANCE && is_vip) {
            /* Tech Vest over white shirt sleeves */
            hspan(B, torso_y, sx - 2, sx + 3, P_WHITE);
            fill_rect(B, sx - 2, torso_y + 1, 5, torso_h - 1, coat);
            fill_rect(B, sx, torso_y + 1, 1, torso_h - 1, P_STEEL_HI);
        } else {
            /* Crisp white collar + power tie (Red for Trump, Cobalt Blue for JD Vance!) */
            hspan(B, torso_y, sx - 1, sx + 2, P_WHITE);
            fill_rect(B, sx, torso_y + 1, 1, torso_h, accent);
        }
    } else if (hero_id == HERO_ELON && !climbing) {
        /* Crisp X-Tech emblem (or white harness on Mars Suit) */
        pset(B, sx - 1, torso_y + 1, accent);
        pset(B, sx + 1, torso_y + 1, accent);
        pset(B, sx, torso_y + 2, accent);
        pset(B, sx - 1, torso_y + 3, accent);
        pset(B, sx + 1, torso_y + 3, accent);
    } else if (hero_id == HERO_JENSEN && !climbing) {
        /* Signature Leather Jacket zipper + glowing AI-Chip GPU lapel core! */
        fill_rect(B, sx, torso_y + 1, 1, torso_h - 1, coat_hi);
        fill_rect(B, sx + (dir > 0 ? 1 : -2), torso_y + 1, 2, 2, accent);
    }

    /* Arms */
    if (climbing) {
        fill_rect(B, sx - 5, torso_y - (step ? 2 : 0), 2, 3, coat);
        fill_rect(B, sx + 4, torso_y - (step ? 0 : 2), 2, 3, coat);
    } else {
        fill_rect(B, sx - 4, torso_y + 1, 1, 3, is_bot ? P_STEEL_HI : P_SKIN);
        fill_rect(B, sx + 4, torso_y + 1, 1, 3, is_bot ? P_STEEL_HI : P_SKIN);
    }

    /* Boots / Legs */
    int ly = torso_y + torso_h;
    int lh = sy - ly;
    if (lh < 2) lh = 2;
    uint8_t boot = is_bot ? P_STEEL_DK : P_INK;
    if (step == 0) {
        fill_rect(B, sx - 3, ly, 2, lh, boot);
        fill_rect(B, sx + 1, ly, 2, lh, boot);
    } else if (step == 1) {
        fill_rect(B, sx - 4, ly, 2, lh, boot);
        fill_rect(B, sx + 2, ly, 2, lh - 1, boot);
    } else {
        fill_rect(B, sx - 2, ly, 2, lh - 1, boot);
        fill_rect(B, sx + 2, ly, 2, lh, boot);
    }
}

/* ------------------------------------------------------------------ Backgrounds */

static void draw_bg(const band_t *B, uint8_t theme, int cam_x)
{
    uint8_t sky = P_SKY;
    if (theme == THEME_VAULT) sky = P_VAULT_BG;
    else if (theme == THEME_STARBASE) sky = P_STAR_SKY;
    else if (theme == THEME_CLUSTER) sky = P_HALL_BG;
    else if (theme == THEME_ARENA) sky = P_VAULT_DK;

    for (int y = B->y0; y < B->y1; y++) {
        uint8_t c = sky;
        if (theme == THEME_YARD && y > 88) c = P_SKY_HI;
        else if (theme == THEME_STARBASE && y > 96) c = P_STAR_GLOW;
        hspan(B, y, 0, LW, c);
    }

    if (theme == THEME_YARD) {
        /* Neon Cyberpunk City Skyline: glowing towers, neon signs & smog-lit skyline! */
        for (int i = 0; i < 12; i++) {
            int sx = ((i * 41 - cam_x / 6) % LW + LW) % LW;
            int sy = 16 + (i * 17) % 42;
            pset(B, sx, sy, (i + s_pulse) % 3 == 0 ? P_MAGENTA : P_CYAN);
        }
        int px = -(cam_x / 4) % 72;
        for (int bx = px - 72; bx < LW + 72; bx += 72) {
            /* Skyscraper 1 (tall neon cyan tower) */
            fill_rect(B, bx + 4, 62, 20, 68, P_TOWER_BG);
            fill_rect(B, bx + 13, 52, 2, 10, P_STEEL_HI);
            pset(B, bx + 13, 51, (s_pulse & 1) ? P_RED : P_MAGENTA);
            for (int wy = 68; wy < 118; wy += 8) {
                hspan(B, wy, bx + 7, bx + 11, P_CYAN);
                hspan(B, wy, bx + 15, bx + 20, (wy & 8) ? P_GOLD : P_MAGENTA);
            }
            /* Skyscraper 2 (cyberpunk holo-billboard tower) */
            fill_rect(B, bx + 32, 74, 28, 56, P_TOWER_DK);
            draw_box(B, bx + 35, 78, 22, 9, P_INK, (s_pulse & 1) ? P_MAGENTA : P_CYAN);
            hspan(B, 82, bx + 38, bx + 54, P_GOLD);
            for (int wy = 92; wy < 120; wy += 7) {
                pset(B, bx + 37, wy, P_RACK_LED);
                pset(B, bx + 44, wy, P_CYAN);
                pset(B, bx + 52, wy, P_GOLD);
            }
        }
    } else if (theme == THEME_VAULT) {
        /* Underground AI Cyberpunk Lab: glowing neon fiber conduits & copper coolant pipes */
        int px = -(cam_x / 3) % 44;
        for (int bx = px - 44; bx < LW + 44; bx += 44) {
            fill_rect(B, bx + 8, 22, 8, 110, P_VAULT_BK);
            fill_rect(B, bx + 11, 22, 2, 110, P_COPPER);
            fill_rect(B, bx + 28, 22, 2, 110, P_CYAN_DK);
            if (((bx / 44) + s_pulse) & 1) {
                pset(B, bx + 12, 46, P_RACK_LED);
                pset(B, bx + 28, 64, P_CYAN);
                pset(B, bx + 28, 86, P_MAGENTA);
            }
        }
    } else if (theme == THEME_STARBASE) {
        /* Strait of Hormuz Cyberpunk Twilight Harbor: stuck oil tanker + gantry crane! */
        for (int i = 0; i < 14; i++) {
            int sx = ((i * 37 - cam_x / 6) % LW + LW) % LW;
            int sy = 20 + (i * 19) % 52;
            pset(B, sx, sy, (i + s_pulse) % 3 == 0 ? P_GOLD : P_WHITE);
        }
        int rx = (W.mode == MODE_TITLE) ? 73 : (104 - (cam_x / 8) % 140);
        if (W.mode == MODE_TITLE) {
            /* Sleek Starship silhouette on Title */
            fill_rect(B, rx, 52, 8, 46, P_STEEL_HI);
            fill_rect(B, rx + 2, 46, 4, 6, P_WHITE);
        } else {
            /* Stuck Oil Tanker on Strait Horizon + Smoking Funnel! */
            fill_rect(B, rx - 14, 88, 34, 8, P_TAPE_DK);
            hspan(B, 88, rx - 14, rx + 20, P_TAPE);
            fill_rect(B, rx + 8, 76, 8, 12, P_STEEL_HI);
            fill_rect(B, rx - 8, 82, 12, 6, P_TURB);
            fill_circle(B, rx + 12, 72 - (s_pulse & 1), 3, P_GREY);
        }
    } else if (theme == THEME_CLUSTER || theme == THEME_ARENA) {
        int px = -(cam_x / 3) % 34;
        for (int bx = px - 34; bx < LW + 34; bx += 34) {
            fill_rect(B, bx + 4, 24, 18, 108, P_RACK_DK);
            for (int ry = 32; ry < 118; ry += 10) {
                uint8_t led = ((ry + bx + s_pulse * 7) & 8) ? P_RACK_LED : P_CYAN;
                pset(B, bx + 7, ry, led);
                pset(B, bx + 10, ry, P_GOLD);
                pset(B, bx + 16, ry, P_RACK_LED);
            }
        }
    }
}

/* ------------------------------------------------------------------ Tiles (Cardboard Boxes, Shipping Containers & AI Chips!) */

static void draw_tile(const band_t *B, int tx, int ty, uint8_t t, int sx, int sy)
{
    if (sy + TILE_SZ <= B->y0 || sy >= B->y1) return;

    switch (t) {
    case T_FLOOR:
        /* Silicon PCB Circuit Deck */
        fill_rect(B, sx, sy, TILE_SZ, TILE_SZ, P_STEEL_DK);
        fill_rect(B, sx, sy, TILE_SZ, 2, P_PCB);
        hspan(B, sy, sx, sx + TILE_SZ, P_PCB_HI);
        pset(B, sx + 2, sy + 5, P_GOLD);
        pset(B, sx + 7, sy + 5, P_CYAN);
        break;

    case T_GIRDER:
        /* Iconic Donkey Kong Riveted Crimson Steel I-Beam! */
        fill_rect(B, sx, sy, TILE_SZ, 2, P_GIRDER_HI);
        fill_rect(B, sx, sy + 2, TILE_SZ, 2, P_GIRDER);
        fill_rect(B, sx, sy + 4, TILE_SZ, 2, P_GIRDER_DK);
        pset(B, sx + 1, sy + 2, P_INK);
        pset(B, sx + 4, sy + 3, P_INK);
        pset(B, sx + 8, sy + 2, P_INK);
        pset(B, sx + 2, sy + 1, P_WHITE);
        pset(B, sx + 7, sy + 1, P_WHITE);
        break;

    case T_LADDER:
        fill_rect(B, sx + 1, sy, 2, TILE_SZ, P_LADDER);
        fill_rect(B, sx + 7, sy, 2, TILE_SZ, P_LADDER);
        hspan(B, sy + 2, sx + 2, sx + 8, P_LADDER_DK);
        hspan(B, sy + 3, sx + 2, sx + 8, P_LADDER);
        hspan(B, sy + 7, sx + 2, sx + 8, P_LADDER_DK);
        hspan(B, sy + 8, sx + 2, sx + 8, P_LADDER);
        break;

    case T_CRATE:
    case T_MULTI_CRATE:
        /* Corrugated Kraft CARDBOARD BOX with packing tape & shipping label! */
        draw_box(B, sx, sy, TILE_SZ, TILE_SZ, P_CRATE, P_CRATE_DK);
        hspan(B, sy + 1, sx + 1, sx + 9, P_CRATE_HI);
        /* Top box flap seam + cream packing tape strip */
        hspan(B, sy + 3, sx + 1, sx + 9, P_CRATE_DK);
        fill_rect(B, sx + 3, sy + 1, 4, 3, P_CREAM);
        /* Tiny white parcel shipping label + barcode lines */
        fill_rect(B, sx + 2, sy + 5, 4, 3, P_WHITE);
        pset(B, sx + 3, sy + 6, P_INK);
        pset(B, sx + 5, sy + 6, P_INK);
        break;

    case T_CHIP_WATTS:
    case T_CHIP_POWER:
    case T_CHIP_REACTOR:
    case T_CHIP_1UP: {
        /* Blinking Golden '?' AI-CHIP CARGO CRATE! */
        uint8_t fill = (s_pulse & 1) ? P_CHIP : P_CHIP_HI;
        draw_box(B, sx, sy, TILE_SZ, TILE_SZ, fill, P_CHIP_DK);
        /* Gold IC chip contact pins on top & bottom */
        pset(B, sx + 2, sy, P_WHITE);
        pset(B, sx + 5, sy, P_WHITE);
        pset(B, sx + 7, sy, P_WHITE);
        pset(B, sx + 2, sy + 9, P_GOLD);
        pset(B, sx + 7, sy + 9, P_GOLD);
        draw_text(B, "?", sx + 3, sy + 2, (t == T_CHIP_POWER) ? P_PCB_DK : P_INK, 1);
        break;
    }

    case T_USED:
        /* Empty taped cardboard/metal shell */
        draw_box(B, sx, sy, TILE_SZ, TILE_SZ, P_USED, P_USED_DK);
        hspan(B, sy + 4, sx + 1, sx + 9, P_USED_DK);
        pset(B, sx + 2, sy + 2, P_STEEL_HI);
        pset(B, sx + 7, sy + 7, P_STEEL_HI);
        break;

    case T_HARD: {
        /* Corrugated Steel CARGO SHIPPING CONTAINER (port stack look!) */
        bool red_c = ((tx + ty) & 1) != 0;
        uint8_t main_c = red_c ? P_TAPE : P_TURB;
        uint8_t hi_c   = red_c ? P_GIRDER_HI : P_TURB_HI;
        uint8_t dk_c   = red_c ? P_TAPE_DK : P_TURB_DK;
        draw_box(B, sx, sy, TILE_SZ, TILE_SZ, main_c, dk_c);
        /* Vertical shipping container corrugation ribs! */
        fill_rect(B, sx + 2, sy + 1, 1, 8, hi_c);
        fill_rect(B, sx + 4, sy + 1, 1, 8, dk_c);
        fill_rect(B, sx + 6, sy + 1, 1, 8, hi_c);
        fill_rect(B, sx + 8, sy + 1, 1, 8, dk_c);
        /* Heavy steel corner twist-lock castings */
        pset(B, sx, sy, P_STEEL_HI);
        pset(B, sx + 9, sy, P_STEEL_HI);
        pset(B, sx, sy + 9, P_STEEL_DK);
        pset(B, sx + 9, sy + 9, P_STEEL_DK);
        break;
    }

    case T_TURB_TL:
    case T_TURB_TR:
        fill_rect(B, sx, sy, TILE_SZ, TILE_SZ, P_TURB);
        fill_rect(B, sx, sy, TILE_SZ, 2, P_TURB_HI);
        fill_rect(B, sx + (t == T_TURB_TL ? 0 : 8), sy, 2, TILE_SZ, P_TURB_DK);
        break;

    case T_TURB_BL:
    case T_TURB_BR:
        fill_rect(B, sx + 1, sy, TILE_SZ - 2, TILE_SZ, P_TURB);
        fill_rect(B, sx + 2, sy, 2, TILE_SZ, P_TURB_HI);
        hspan(B, sy + 5, sx + 1, sx + 9, P_TURB_DK);
        break;

    case T_BRIDGE:
        fill_rect(B, sx, sy, TILE_SZ, 4, P_COPPER);
        hspan(B, sy, sx, sx + TILE_SZ, P_GOLD);
        hspan(B, sy + 4, sx, sx + TILE_SZ, P_GIRDER_DK);
        break;

    case T_VOLT:
        fill_rect(B, sx, sy, TILE_SZ, TILE_SZ, P_VOLT);
        for (int i = 0; i < TILE_SZ; i += 2) {
            int wy = sy + ((i + s_pulse) & 2 ? 1 : 3);
            pset(B, sx + i, wy, P_VOLT_HI);
            pset(B, sx + i + 1, wy + 1, P_CYAN);
        }
        break;

    case T_COIL:
        fill_rect(B, sx + 1, sy + 7, 8, 3, P_STEEL_DK);
        fill_rect(B, sx + 3, sy + 3, 4, 4, P_COPPER);
        fill_rect(B, sx + 1, sy + 1, 8, 2, (s_pulse & 1) ? P_CYAN : P_WHITE);
        break;

    case T_CANNON:
        draw_box(B, sx + 1, sy + 1, 8, 8, P_CANNON, P_STEEL_DK);
        fill_rect(B, sx + 5, sy, 5, 4, P_CANNON_HI);
        pset(B, sx + 3, sy + 5, P_INK);
        pset(B, sx + 5, sy + 3, P_GOLD);
        pset(B, sx + 7, sy + 1, P_WHITE);
        break;

    case T_WATT: {
        /* Collectible Gold-Pinned AI CHIP! */
        int pulse = (s_pulse & 1);
        /* Gold IC contact pins around silicon die */
        pset(B, sx + 3, sy + 1, P_GOLD); pset(B, sx + 6, sy + 1, P_GOLD);
        pset(B, sx + 3, sy + 8, P_GOLD); pset(B, sx + 6, sy + 8, P_GOLD);
        pset(B, sx + 1, sy + 3, P_GOLD); pset(B, sx + 1, sy + 6, P_GOLD);
        pset(B, sx + 8, sy + 3, P_GOLD); pset(B, sx + 8, sy + 6, P_GOLD);
        /* Dark silicon die + glowing emerald/cyan AI core */
        fill_rect(B, sx + 2, sy + 2, 6, 6, P_INK);
        fill_rect(B, sx + 3, sy + 3, 4, 4, pulse ? P_PCB_HI : P_CYAN);
        pset(B, sx + 4, sy + 4, P_WHITE);
        break;
    }

    case T_LET_G:
    case T_LET_P:
    case T_LET_U:
    case T_LET_S: {
        static const char L[4] = {'G', 'P', 'U', 'S'};
        char s[2] = {L[t - T_LET_G], 0};
        draw_box(B, sx + 1, sy + 1, 8, 8, (s_pulse & 1) ? P_GOLD : P_ORANGE, P_GOLD_DK);
        draw_text(B, s, sx + 3, sy + 2, P_INK, 1);
        break;
    }

    case T_TOWER_POLE:
        fill_rect(B, sx + 4, sy, 2, TILE_SZ, P_STEEL_HI);
        pset(B, sx + 3, sy + 4, P_CYAN);
        break;

    case T_TOWER_TOP:
        fill_circle(B, sx + 5, sy + 5, 4, (s_pulse & 1) ? P_CYAN : P_GREEN);
        ring_circle(B, sx + 5, sy + 5, 4, P_WHITE);
        break;

    case T_SWITCH:
        fill_rect(B, sx + 2, sy + 5, 6, 5, P_STEEL_DK);
        fill_rect(B, sx + 4, sy + 1, 2, 5, P_RED);
        fill_circle(B, sx + 5, sy + 2, 2, (s_pulse & 1) ? P_GOLD : P_RED);
        break;

    case T_BREAKER:
        draw_box(B, sx, sy, TILE_SZ, TILE_SZ, (s_pulse & 1) ? P_BREAK : P_CYAN_DK, P_BREAK_HI);
        draw_text(B, "B", sx + 3, sy + 2, P_WHITE, 1);
        break;

    case T_HAMMER:
        /* Classic Donkey Kong Giga-Hammer Pickup! */
        fill_rect(B, sx + 4, sy + 4, 2, 6, P_CRATE_HI);
        draw_box(B, sx + 1, sy + 1, 8, 4, (s_pulse & 1) ? P_GOLD : P_RED, P_INK);
        hspan(B, sy + 2, sx + 2, sx + 8, P_WATT_HI);
        break;

    default:
        break;
    }
}

/* ------------------------------------------------------------------ Robot Enemies & Grid Titan Mecha-Bot */

static void draw_enemies(const band_t *B)
{
    for (int i = 0; i < W.nenemies; i++) {
        const enemy_t *e = &W.enemies[i];
        if (!e->used) continue;
        int sx = (int)e->x - s_cam_x;
        int sy = (int)e->y + WORLD_Y0 + s_shy;
        if (sx < -22 || sx > LW + 22) continue;

        if (e->type == EN_BARREL) {
            /* Rolling Hot OIL / Overheating GPU Barrel! */
            int cy = sy - 5;
            fill_circle(B, sx, cy, 5, P_INK);
            ring_circle(B, sx, cy, 5, P_BARREL);
            /* Glowing orange-gold hot oil hazard core */
            fill_rect(B, sx - 2, cy - 2, 5, 5, P_BARREL);
            fill_rect(B, sx - 1, cy - 1, 3, 3, (s_pulse & 1) ? P_GOLD : P_VOLT_HI);
            int sp = (int)(e->anim * 12.0f) & 3;
            int dx = (sp == 0) ? 3 : (sp == 2 ? -3 : 0);
            int dy = (sp == 1) ? 3 : (sp == 3 ? -3 : 0);
            pset(B, sx + dx, cy + dy, P_WHITE);
            pset(B, sx - dx, cy - dy, P_ORANGE);
        } else if (e->type == EN_TAPE) {
            /* Chrome-Skull ROBOT TERMINATOR (T-8000) with iconic glowing red scanner eye! */
            if (e->state == EST_SQUISHED) {
                fill_rect(B, sx - 5, sy - 3, 10, 3, P_STEEL_HI);
                pset(B, sx, sy - 2, P_RED);
                pset(B, sx - 3, sy - 5, P_GOLD); /* Dizzy slapstick star! */
            } else {
                /* Chrome robot skull + jaw teeth + glowing RED Terminator eye! */
                fill_rect(B, sx - 3, sy - 11, 7, 5, P_STEEL_HI);
                hspan(B, sy - 11, sx - 2, sx + 3, P_WHITE);
                hspan(B, sy - 9, sx - 2, sx + 3, P_INK);
                pset(B, sx + (e->dir > 0 ? 1 : -1), sy - 9, P_RED);   /* Glowing red eye! */
                pset(B, sx + (e->dir > 0 ? -1 : 1), sy - 9, P_GOLD);
                /* Metallic robot torso + green AI wire core */
                fill_rect(B, sx - 4, sy - 6, 9, 4, P_STEEL);
                pset(B, sx, sy - 5, (s_pulse & 1) ? P_PCB_HI : P_RED);
                /* Marching chrome legs */
                int leg = ((int)(e->anim * 8.0f) & 1);
                fill_rect(B, sx - 3 + leg, sy - 2, 2, 2, P_STEEL_DK);
                fill_rect(B, sx + 2 - leg, sy - 2, 2, 2, P_STEEL_DK);
            }
        } else if (e->type == EN_TARIFF || e->type == EN_RED_TARIFF) {
            /* Runaway ROBO-TAXI! Gold Cybercab (EN_TARIFF) or White-Red LiDAR Cab (EN_RED_TARIFF) */
            bool lidar = (e->type == EN_RED_TARIFF);
            uint8_t body = lidar ? P_WHITE : P_GOLD;
            uint8_t trim = lidar ? P_TAPE : P_ORANGE;
            if (e->state == EST_CRATE_IDLE || e->state == EST_CRATE_SLIDE) {
                /* CONED Robo-Taxi! (Bright orange traffic cone stuck right on the hood!) */
                fill_rect(B, sx - 6, sy - 6, 12, 4, body);
                fill_rect(B, sx - 4, sy - 9, 8, 3, P_CYAN_DK);
                /* Slapstick Traffic Cone on hood! */
                fill_rect(B, sx - 1, sy - 12, 3, 3, P_ORANGE);
                pset(B, sx, sy - 11, P_WHITE);
                fill_rect(B, sx - 5, sy - 2, 3, 2, P_INK);
                fill_rect(B, sx + 2, sy - 2, 3, 2, P_INK);
            } else {
                /* Active Autonomous Robo-Taxi cruising with spinning Cyan LiDAR Dome! */
                fill_rect(B, sx - 1, sy - 11, 3, 2, (s_pulse & 1) ? P_CYAN : P_RED); /* Roof LiDAR */
                fill_rect(B, sx - 4, sy - 9, 8, 3, P_CYAN_DK);                       /* Tinted glass */
                hspan(B, sy - 8, sx - 3, sx + 3, P_CYAN);
                fill_rect(B, sx - 6, sy - 6, 12, 4, body);                           /* Sleek cab body */
                hspan(B, sy - 4, sx - 6, sx + 6, trim);                              /* Checker/taxi stripe */
                pset(B, sx + (e->dir > 0 ? 5 : -6), sy - 5, P_WATT_HI);              /* Headlight */
                /* Rolling wheels */
                fill_rect(B, sx - 5, sy - 2, 3, 2, P_INK);
                fill_rect(B, sx + 2, sy - 2, 3, 2, P_INK);
                pset(B, sx - 4, sy - 2, P_STEEL_HI);
                pset(B, sx + 3, sy - 2, P_STEEL_HI);
            }
        } else if (e->type == EN_PLUME) {
            if (e->home_y - e->y > 2.0f) {
                fill_circle(B, sx, sy - 5, 5, (s_pulse & 1) ? P_ORANGE : P_VOLT);
                fill_circle(B, sx, sy - 8, 3, P_WATT_HI);
            }
        } else if (e->type == EN_ARC) {
            float ca = cosf(e->anim), sa = sinf(e->anim);
            for (int seg = 0; seg <= 3; seg++) {
                int ax = (int)(e->home_x + ca * (seg * 6.5f)) - s_cam_x;
                int ay = (int)(e->home_y + sa * (seg * 6.5f)) + WORLD_Y0 + s_shy;
                fill_circle(B, ax, ay, 2, (seg + s_pulse) & 1 ? P_CYAN : P_GOLD);
            }
        } else if (e->type == EN_SURGE) {
            fill_circle(B, sx, sy - 4, 4, (s_pulse & 1) ? P_VOLT_HI : P_CYAN);
            pset(B, sx, sy - 4, P_WHITE);
        } else if (e->type == EN_TITAN) {
            /* The GRID TITAN AI-Mecha Robot Boss! */
            /* Twin blinking robot antennas */
            fill_rect(B, sx - 6, sy - 22, 1, 3, P_STEEL_HI);
            fill_rect(B, sx + 5, sy - 22, 1, 3, P_STEEL_HI);
            pset(B, sx - 6, sy - 23, (s_pulse & 1) ? P_CYAN : P_RED);
            pset(B, sx + 5, sy - 23, (s_pulse & 1) ? P_RED : P_CYAN);

            draw_box(B, sx - 9, sy - 19, 18, 15, P_TITAN, P_TITAN_DK);
            fill_rect(B, sx - 7, sy - 17, 14, 4, P_TITAN_HI);
            /* Copper shoulder coils */
            fill_rect(B, sx - 11, sy - 16, 3, 7, P_COPPER);
            fill_rect(B, sx + 9, sy - 16, 3, 7, P_COPPER);
            /* Glowing Crimson LED Robot Visor */
            hspan(B, sy - 14, sx - 6, sx + 7, P_INK);
            fill_rect(B, sx - 5, sy - 14, 4, 2, P_TITAN_CORE);
            fill_rect(B, sx + 2, sy - 14, 4, 2, P_TITAN_CORE);
            /* Pulsing Gold-Pinned AI-Chip Reactor Core in chest! */
            draw_box(B, sx - 3, sy - 11, 7, 6, P_INK, P_GOLD);
            fill_rect(B, sx - 1, sy - 9, 3, 2, (s_pulse & 1) ? P_PCB_HI : P_TITAN_CORE);
            /* Heavy Mecha Robot Legs */
            fill_rect(B, sx - 7, sy - 4, 4, 4, P_TITAN_DK);
            fill_rect(B, sx + 3, sy - 4, 4, 4, P_TITAN_DK);
            /* 5-Pip Boss HP Bar */
            for (int hp = 0; hp < 5; hp++) {
                fill_rect(B, sx - 10 + hp * 4, sy - 26, 3, 2, hp < e->hp ? P_RED : P_DGREY);
            }
        }
    }
}

static void draw_items_orbs_fx(const band_t *B)
{
    for (int i = 0; i < W.nplats; i++) {
        const mplat_t *m = &W.plats[i];
        if (!m->used) continue;
        int sx = (int)(m->x - m->w * 0.5f) - s_cam_x;
        int sy = (int)m->y + WORLD_Y0 + s_shy;
        draw_box(B, sx, sy, (int)m->w, 5, P_COPPER, P_GOLD);
    }

    for (int i = 0; i < MAX_ITEMS; i++) {
        const item_t *it = &W.items[i];
        if (!it->used) continue;
        int sx = (int)it->x - s_cam_x;
        int sy = (int)it->y + WORLD_Y0 + s_shy;
        if (sx < -12 || sx > LW + 12) continue;

        if (it->type == IT_WAFER) {
            /* Collectible RTX-9090 Dual-Fan AI GPU Power-Up Card! */
            draw_box(B, sx - 5, sy - 8, 10, 7, P_INK, P_PCB_HI);
            /* Twin spinning GPU cooling fans! */
            fill_circle(B, sx - 2, sy - 5, 2, (s_pulse & 1) ? P_PCB : P_CYAN);
            fill_circle(B, sx + 2, sy - 5, 2, (s_pulse & 1) ? P_CYAN : P_PCB);
            pset(B, sx - 2, sy - 5, P_WHITE);
            pset(B, sx + 2, sy - 5, P_WHITE);
            /* Gold PCIe connector pins along bottom */
            hspan(B, sy - 1, sx - 4, sx + 4, P_GOLD);
        } else if (it->type == IT_COOLANT) {
            /* Cryo-GPU Liquid Cooler Power-Up! */
            draw_box(B, sx - 5, sy - 8, 10, 7, P_CRYO_DK, P_CRYO_HI);
            fill_rect(B, sx - 3, sy - 6, 6, 3, P_CRYO);
            pset(B, sx, sy - 5, P_WHITE);
            hspan(B, sy - 1, sx - 3, sx + 3, P_GOLD);
        } else if (it->type == IT_REACTOR) {
            fill_circle(B, sx, sy - 5, 5, (s_pulse & 1) ? P_GOLD : P_GREEN);
            fill_circle(B, sx, sy - 5, 2, P_WHITE);
        } else if (it->type == IT_1UP) {
            draw_box(B, sx - 4, sy - 8, 8, 8, P_GREEN, P_WHITE);
            draw_text(B, "+", sx - 2, sy - 7, P_INK, 1);
        } else if (it->type == IT_VS_CORE) {
            /* Glowing Golden AI-Chip Core */
            draw_box(B, sx - 4, sy - 9, 9, 9, (s_pulse & 1) ? P_GOLD : P_WATT_HI, P_ORANGE);
            fill_rect(B, sx - 2, sy - 7, 5, 5, P_INK);
            fill_rect(B, sx - 1, sy - 6, 3, 3, P_CYAN);
        } else if (it->type == IT_LOOSE_WATT) {
            fill_rect(B, sx - 2, sy - 5, 4, 5, P_WATT);
        }
    }

    for (int i = 0; i < MAX_ORBS; i++) {
        const orb_t *o = &W.orbs[i];
        if (!o->used) continue;
        int sx = (int)o->x - s_cam_x;
        int sy = (int)o->y + WORLD_Y0 + s_shy;
        uint8_t c = (o->owner == 2) ? P_TITAN_CORE : P_CRYO;
        fill_circle(B, sx, sy, 3, c);
        pset(B, sx, sy, P_WHITE);
    }

    for (int i = 0; i < MAX_FX; i++) {
        const fx_t *f = &W.fx[i];
        if (!f->used) continue;
        int sx = (int)f->x - s_cam_x;
        int sy = (int)f->y + WORLD_Y0 + s_shy;
        if (f->kind == FX_SCORE && f->text[0]) {
            int tw = text_width(f->text, 1);
            draw_text(B, f->text, sx - tw / 2 + 1, sy + 1, P_INK, 1);
            draw_text(B, f->text, sx - tw / 2, sy, f->col, 1);
        } else if (f->kind == FX_WATT_POP) {
            fill_rect(B, sx - 2, sy - 3, 4, 6, P_WATT);
        } else {
            fill_rect(B, sx - 1, sy - 1, 3, 3, f->col);
        }
    }
}

/* ------------------------------------------------------------------ Play View & HUD */

static void draw_play(const band_t *B)
{
    draw_bg(B, W.lvl_theme, s_cam_x);

    int tx0 = clampi(s_cam_x / TILE_SZ - 1, 0, W.lvl_w - 1);
    int tx1 = clampi((s_cam_x + LW) / TILE_SZ + 1, 0, W.lvl_w - 1);
    for (int ty = 0; ty < LEVEL_H; ty++) {
        int base_y = WORLD_Y0 + ty * TILE_SZ + s_shy;
        if (base_y + TILE_SZ + 4 < B->y0 || base_y - 6 > B->y1) continue;
        for (int tx = tx0; tx <= tx1; tx++) {
            uint8_t t = W.tiles[ty][tx];
            if (t == T_EMPTY) continue;
            int dy = bump_dy(tx, ty);
            draw_tile(B, tx, ty, t, tx * TILE_SZ - s_cam_x, base_y + dy);
        }
    }

    /* Princess ALICE waiting in 1-4 GIGA-CLUSTER Royal Rescue Chamber! */
    if (W.stage == STAGE_CLUSTER) {
        int ax = 122 * TILE_SZ + 5 - s_cam_x;
        int ay = 12 * TILE_SZ + WORLD_Y0 + s_shy;
        if (ax >= -16 && ax <= LW + 16) {
            draw_alice(B, ax, ay, W.pphase == PLAY_BREAKER_DROP || W.alice_saved);
            draw_text(B, W.pphase == PLAY_BREAKER_DROP ? "YAY!" : "ALICE!", ax - 14, ay - 24, P_MAGENTA, 1);
        }
    }

    draw_enemies(B);
    draw_items_orbs_fx(B);

    /* Partner P2 */
    if (W.is_mp_run && W.p[1].used && !W.p[1].dead) {
        const player_t *p1 = &W.p[1];
        int sx = (int)p1->x - s_cam_x;
        int sy = (int)p1->y + WORLD_Y0 + s_shy;
        if (sx >= -12 && sx <= LW + 12) {
            draw_hero(B, sx, sy, p1->hero_id, p1->outfit, p1->power, p1->dir, p1->climbing,
                      p1->grounded, p1->anim_t, p1->reactor_t > 0, p1->pod);
            draw_text(B, "2P", sx - 5, sy - 22, P_CYAN, 1);
        }
    }

    /* Local Player P1 */
    const player_t *p0 = &W.p[0];
    if (p0->invuln_t <= 0.0f || (((int)(W.t * 20.0f)) & 1) == 0) {
        int sx = (int)p0->x - s_cam_x;
        int sy = (int)p0->y + WORLD_Y0 + s_shy;
        draw_hero(B, sx, sy, p0->hero_id, p0->outfit, p0->power, p0->dir, p0->climbing,
                  p0->grounded, p0->anim_t, p0->reactor_t > 0, p0->pod);
        if (p0->hammer_t > 0.0f && !p0->climbing && !p0->dead && !p0->pod) {
            bool up = (((int)(W.t * 14.0f)) & 1) == 0;
            if (up) {
                fill_rect(B, sx - 1, sy - 22, 2, 7, P_CRATE_HI);
                draw_box(B, sx - 5, sy - 26, 10, 5, P_GOLD, P_RED_DK);
                hspan(B, sy - 24, sx - 4, sx + 4, P_WHITE);
            } else {
                int hx = sx + p0->dir * 9;
                fill_rect(B, p0->dir > 0 ? sx + 3 : hx + 2, sy - 10, 6, 2, P_CRATE_HI);
                draw_box(B, hx - 3, sy - 15, 6, 10, P_GOLD, P_RED_DK);
                fill_rect(B, hx - 1, sy - 13, 2, 6, P_WHITE);
            }
        }
    }

    /* Circular-Safe Top HUD Strip */
    char hud[24];
    if (W.stage == STAGE_ARENA) {
        snprintf(hud, sizeof(hud), "*%u-%u %dS", (unsigned)p0->cores, (unsigned)W.p[1].cores, (int)W.time_left);
    } else {
        snprintf(hud, sizeof(hud), "%s G%u L%u", STAGES[W.stage].code, (unsigned)p0->watts, (unsigned)p0->lives);
    }
    draw_box(B, 38, 12, 79, 11, P_PANEL, P_PANEL_EDGE);
    draw_label(B, hud, 14, P_CREAM, 1);

    if (W.stage != STAGE_ARENA) {
        static const char GL[4] = {'G', 'P', 'U', 'S'};
        for (int i = 0; i < 4; i++) {
            char ch[2] = {GL[i], 0};
            bool got = (p0->gpus_mask & (1u << i)) != 0;
            draw_text(B, ch, 63 + i * 8, 25, got ? P_GOLD : P_DGREY, 1);
        }
    }

    if (p0->power == POW_CRYO) {
        draw_btn(B, 54, 33, 47, 11, P_CRYO_DK, P_CRYO_HI, "CRYO!", P_WHITE);
    }

    if (W.hint_t > 0.0f && W.banner_t <= 0.0f) {
        int hy = (p0->power == POW_CRYO) ? 46 : 36;
        draw_label(B, W.ctrl == CTRL_TILT ? "TILT RUN / TAP" : "UP/BOOT: JUMP", hy, P_GOLD, 1);
    }

    if (W.ctrl == CTRL_TOUCH) {
        draw_box(B, 42, 132, 71, 11, P_PANEL, P_PANEL_EDGE);
        draw_text(B, "<", 49, 134, W.move_in < -0.2f ? P_GOLD : P_GREY, 1);
        draw_text(B, "UP", 72, 134, W.jump_held ? P_CYAN : P_CREAM, 1);
        draw_text(B, ">", 101, 134, W.move_in > 0.2f ? P_GOLD : P_GREY, 1);
    }
}

/* ------------------------------------------------------------------ Title & Menus */

static void draw_title(const band_t *B)
{
    draw_bg(B, THEME_YARD, (int)(W.t * 14.0f));

    /* Cyberpunk City x Donkey Kong Diorama: Girder, Ladder, '?' GPU Crate, Cardboard Box,
       Giga-Hammer, cruising Gold Robo-Taxi, Hero (live outfit!), Partner & Princess ALICE! */
    for (int tx = 2; tx <= 12; tx++) {
        draw_tile(B, tx, 0, T_GIRDER, tx * 10 + 2, 70);
    }
    draw_tile(B, 10, 0, T_GIRDER, 102, 56);
    draw_tile(B, 11, 0, T_GIRDER, 112, 56);
    draw_tile(B, 10, 0, T_LADDER, 102, 60);
    draw_tile(B, 3,  0, T_CHIP_WATTS, 24, 48);  /* Blinking '?' GPU crate */
    draw_tile(B, 4,  0, T_CRATE, 34, 48);       /* Corrugated Cardboard Box! */
    draw_tile(B, 8,  0, T_HAMMER, 86, 50);      /* Giga-Hammer pickup! */

    /* Princess ALICE waving on the upper girder balcony with floating heart! */
    draw_alice(B, 118, 56, true);

    /* Cruising Gold Robo-Taxi (with spinning Cyan LiDAR!) on the girder! */
    int bx = 112 - ((int)(W.t * 32.0f) % 86);
    fill_rect(B, bx - 1, 59, 3, 2, (s_pulse & 1) ? P_CYAN : P_RED);
    fill_rect(B, bx - 4, 61, 8, 3, P_CYAN_DK);
    fill_rect(B, bx - 6, 64, 12, 4, P_GOLD);
    hspan(B, 66, bx - 6, bx + 6, P_ORANGE);
    fill_rect(B, bx - 5, 68, 3, 2, P_INK);
    fill_rect(B, bx + 2, 68, 3, 2, P_INK);

    /* Selected Hero (with live outfit!) hopping over Robo-Taxi + Iconic Partner (Trump<->Vance, Elon<->Jensen!) */
    int hy = 70 - (bx > 36 && bx < 60 ? 12 : 0);
    draw_hero(B, 48, hy, W.my_hero, W.my_outfit, POW_OVER, 1, false, hy == 70, W.t * 7.0f, false, false);
    uint8_t partner = (uint8_t)(W.my_hero ^ 1u);
    draw_hero(B, 92, 70, partner, OUTFIT_CLASSIC, POW_BASE, -1, false, true, W.t * 4.0f, false, false);

    /* Title Logo */
    draw_label_shadow(B, "GIGAWATT", 18, P_GOLD, P_RED_DK, 2);
    draw_label(B, "CYBER AI BOT!", 35, P_CYAN, 1);

    /* Primary Buttons */
    draw_btn(B, 22, 82, 54, 19, P_GREEN_DK, P_GREEN, "1P PLAY", P_WHITE);
    draw_btn(B, 79, 82, 54, 19, W.mp.linked ? P_CYAN_DK : P_PANEL_HI,
             W.mp.linked ? P_CYAN : P_PANEL_EDGE, W.mp.linked ? "2P GO!" : "2P BLE", P_WHITE);

    /* Hero Selector (cycles all 4: TRUMP / VANCE / ELON / JENSEN!) & Menu */
    static const uint8_t HCOL[HERO_COUNT] = {P_GOLD, P_BREAK_HI, P_ORANGE, P_PCB_HI};
    uint8_t hc = HCOL[W.my_hero < HERO_COUNT ? W.my_hero : 0];
    draw_btn(B, 24, 105, 62, 16, P_PANEL, hc, HERO_NAMES[W.my_hero], hc);
    draw_btn(B, 90, 105, 42, 16, P_PANEL, P_PANEL_EDGE, "MENU", P_CREAM);

    /* Bottom Outfit / Link Status */
    char foot[26];
    if (W.mp.linked) snprintf(foot, sizeof(foot), "2P LINKED (%s)", W.mp.is_host ? "HOST" : "JOIN");
    else snprintf(foot, sizeof(foot), "SUIT:%s", OUTFIT_NAMES[W.my_hero][W.my_outfit]);
    draw_label(B, foot, 127, W.mp.linked ? P_CYAN : P_CREAM, 1);
}

static void draw_stages(const band_t *B)
{
    draw_bg(B, THEME_CLUSTER, 0);
    draw_label(B, "SAVE ALICE!", 15, P_MAGENTA, 1);
    for (int i = 0; i < 4; i++) {
        char lbl[24];
        snprintf(lbl, sizeof(lbl), "%s %s", STAGES[i].code, STAGES[i].name);
        bool clr = W.save.clears[i] != 0;
        draw_btn(B, 20, BIG_Y0 + i * BIG_DY, LW - 40, 16,
                 clr ? P_PCB_DK : P_PANEL_HI, clr ? P_GREEN : P_PANEL_EDGE, lbl, P_WHITE);
    }
    draw_btn(B, 52, 124, 51, 15, P_PANEL, P_PANEL_EDGE, "BACK", P_CREAM);
}

static void draw_results(const band_t *B)
{
    draw_bg(B, THEME_STARBASE, 0);
    bool win = (W.pphase == PLAY_CLEAR || W.winner == 1);
    draw_label_shadow(B, W.alice_saved ? "SAVED!" : (win ? "ONLINE!" : "BLACKOUT"),
                      24, win ? P_GREEN : P_RED, P_INK, 2);
    if (W.result_sub[0]) draw_label(B, W.result_sub, 43, W.alice_saved ? P_MAGENTA : P_GOLD, 1);

    draw_box(B, 24, 54, LW - 48, 42, P_PANEL, P_PANEL_EDGE);
    char l1[24], l2[36];
    snprintf(l1, sizeof(l1), "SCORE %lu", (unsigned long)W.p[0].score);
    draw_label(B, l1, 59, P_WHITE, 1);
    if (W.is_mp_run && W.mp_mode == MPMODE_VS) {
        snprintf(l2, sizeof(l2), "CORES %u - %u", (unsigned)W.p[0].cores, (unsigned)W.p[1].cores);
    } else {
        snprintf(l2, sizeof(l2), "CHIPS %u  GPUS %u/4",
                 (unsigned)W.p[0].watts,
                 (unsigned)(((W.p[0].gpus_mask >> 0) & 1) + ((W.p[0].gpus_mask >> 1) & 1) +
                            ((W.p[0].gpus_mask >> 2) & 1) + ((W.p[0].gpus_mask >> 3) & 1)));
    }
    draw_label(B, l2, 71, P_CYAN, 1);

    if (W.alice_saved) {
        /* Hero & Princess ALICE celebrating side-by-side! */
        draw_hero(B, 64, 94, W.my_hero, W.my_outfit, POW_BASE, 1, false, true, W.t * 4.0f, false, false);
        draw_alice(B, 90, 94, true);
    } else {
        char hl[24];
        snprintf(hl, sizeof(hl), "%s (%s)", HERO_NAMES[W.my_hero], OUTFIT_NAMES[W.my_hero][W.my_outfit]);
        draw_label(B, hl, 84, P_GOLD, 1);
    }

    draw_btn(B, 22, 102, 54, 18, P_GREEN_DK, P_GREEN, win ? "NEXT" : "RETRY", P_WHITE);
    draw_btn(B, 79, 102, 54, 18, P_PANEL_HI, P_PANEL_EDGE, "TITLE", P_CREAM);
}

static void draw_menu(const band_t *B)
{
    draw_bg(B, THEME_VAULT, 0);
    if (W.menu == MENU_MAIN) {
        draw_label(B, "GIGAWATT", 15, P_GOLD, 1);
        draw_btn(B, 22, BIG_Y0 + 0 * BIG_DY, LW - 44, 16, P_GREEN_DK, P_GREEN,
                 W.menu_from == MODE_PLAY ? "RESUME" : "PLAY GRID", P_WHITE);
        draw_btn(B, 22, BIG_Y0 + 1 * BIG_DY, LW - 44, 16, P_PANEL_HI, P_CYAN, "2P BLUETOOTH", P_WHITE);
        draw_btn(B, 22, BIG_Y0 + 2 * BIG_DY, LW - 44, 16, P_PANEL_HI, P_PANEL_EDGE, "SETTINGS", P_WHITE);
        draw_btn(B, 22, BIG_Y0 + 3 * BIG_DY, LW - 44, 16, P_PANEL_HI, P_PANEL_EDGE, "HOW TO PLAY", P_WHITE);
        draw_btn(B, 52, 124, 51, 15, P_PANEL, P_PANEL_EDGE, "BACK", P_CREAM);
    } else if (W.menu == MENU_MP) {
        draw_label(B, W.mp.linked ? "2P LINKED!" : "2P BLE LOBBY", 15, W.mp.linked ? P_GREEN : P_CYAN, 1);
        if (W.mp.linked) {
            char b1[24], b2[24];
            snprintf(b1, sizeof(b1), "MODE: %s", MPMODE_NAMES[W.mp_mode]);
            if (W.mp_mode == MPMODE_VS) snprintf(b2, sizeof(b2), "HERO: %s", HERO_NAMES[W.my_hero]);
            else snprintf(b2, sizeof(b2), "GRID: %s", STAGES[W.stage % 4].code);
            draw_btn(B, 22, BIG_Y0 + 0 * BIG_DY, LW - 44, 16, P_GREEN_DK, P_GREEN, "START 2P!", P_WHITE);
            draw_btn(B, 22, BIG_Y0 + 1 * BIG_DY, LW - 44, 16, P_PANEL_HI, P_GOLD, b1, P_GOLD);
            draw_btn(B, 22, BIG_Y0 + 2 * BIG_DY, LW - 44, 16, P_PANEL_HI, P_PANEL_EDGE, b2, P_WHITE);
            draw_btn(B, 22, BIG_Y0 + 3 * BIG_DY, LW - 44, 16, P_RED_DK, P_RED, "DISCONNECT", P_WHITE);
        } else {
            char mstr[24];
            snprintf(mstr, sizeof(mstr), "MODE: %s", MPMODE_NAMES[W.mp_mode]);
            draw_btn(B, 22, BIG_Y0 + 0 * BIG_DY, LW - 44, 16, P_CYAN_DK, P_CYAN, "AUTO LINK", P_WHITE);
            draw_btn(B, 22, BIG_Y0 + 1 * BIG_DY, LW - 44, 16, P_PANEL_HI, P_PANEL_EDGE, "HOST 2P", P_WHITE);
            draw_btn(B, 22, BIG_Y0 + 2 * BIG_DY, LW - 44, 16, P_PANEL_HI, P_PANEL_EDGE, "JOIN 2P", P_WHITE);
            draw_btn(B, 22, BIG_Y0 + 3 * BIG_DY, LW - 44, 16, P_PANEL, P_GOLD, mstr, P_GOLD);
        }
        draw_btn(B, 52, 124, 51, 15, P_PANEL, P_PANEL_EDGE, "BACK", P_CREAM);
    } else if (W.menu == MENU_SET) {
        static const char *const CN[CTRL_COUNT] = {"TOUCH", "TILT", "AUTO"};
        static const char *const SN[3] = {"MUTE", "SFX", "FULL"};
        char s0[24], s1[24], s2[24];
        snprintf(s0, sizeof(s0), "CTRL: %s", CN[W.ctrl]);
        snprintf(s1, sizeof(s1), "AUDIO: %s", SN[W.sound]);
        snprintf(s2, sizeof(s2), "SUIT: %s", OUTFIT_NAMES[W.my_hero][W.my_outfit]);
        draw_label(B, "SETTINGS", 15, P_GOLD, 1);
        draw_btn(B, 22, BIG_Y0 + 0 * BIG_DY, LW - 44, 16, P_PANEL_HI, P_PANEL_EDGE, s0, P_WHITE);
        draw_btn(B, 22, BIG_Y0 + 1 * BIG_DY, LW - 44, 16, P_PANEL_HI, P_PANEL_EDGE, s1, P_WHITE);
        draw_btn(B, 22, BIG_Y0 + 2 * BIG_DY, LW - 44, 16, P_PANEL_HI, P_GOLD, s2, P_GOLD);
        draw_btn(B, 22, BIG_Y0 + 3 * BIG_DY, LW - 44, 16, P_PURPLE_DK, P_PURPLE, "VAULT OS", P_WHITE);
        draw_btn(B, 52, 124, 51, 15, P_PANEL, P_PANEL_EDGE, "BACK", P_CREAM);
    } else if (W.menu == MENU_HELP) {
        const help_page_t *hp = &HELP[W.help_page % HELP_PAGES];
        char hdr[24];
        snprintf(hdr, sizeof(hdr), "%s %u/%u", hp->title, (unsigned)(W.help_page + 1), (unsigned)HELP_PAGES);
        draw_label(B, hdr, 15, P_GOLD, 1);
        draw_box(B, 16, 28, LW - 32, 86, P_PANEL, P_PANEL_EDGE);
        for (int i = 0; i < HELP_LINES; i++) {
            if (hp->line[i]) draw_label(B, hp->line[i], 34 + i * 13, i % 2 == 0 ? P_CREAM : P_CYAN, 1);
        }
        draw_btn(B, 52, 124, 51, 15, P_PANEL, P_PANEL_EDGE, "BACK", P_CREAM);
    }
}

/* ------------------------------------------------------------------ Band Entry */

void draw_band(const band_t *B)
{
    if (W.mode == MODE_DARK) return;

    gfx_clip(true);
    if (W.mode == MODE_TITLE) draw_title(B);
    else if (W.mode == MODE_STAGES) draw_stages(B);
    else if (W.mode == MODE_PLAY) draw_play(B);
    else if (W.mode == MODE_RESULTS) draw_results(B);
    else if (W.mode == MODE_MENU) draw_menu(B);

    if (W.banner_t > 0.0f) {
        draw_box(B, 18, 56, LW - 36, 28, P_PANEL, P_GOLD);
        draw_label(B, W.banner_a, 60, P_GOLD, 1);
        if (W.banner_b[0]) draw_label(B, W.banner_b, 72, P_CYAN, 1);
    }

    gfx_clip(false);
    ring_draw(B, s_ring);
    gfx_clip(true);
}
