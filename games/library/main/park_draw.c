// HD-2D True-Color RGB565 (232x232 -> 464x464 2x AMOLED) Pure-Game 90s Neon Arcade Room Renderer:
//   - Zero non-game clutter: ONLY playable Stand-Up Arcade Cabinets on 90s neon arcade carpet!
//   - Big 2x (48x60 logical / 96x120 physical) 3-tone HD-2D JRPG Avatars for player + 9 friends.
//   - Easy-Pick Big-Control Avatar Creator: EVERY touch control is >= 50x50 logical (>= 100x100 physical)!
//   - ArcadeLink 10-Player Hub, Crockford Base32 Room Code Keypad & Arcade Floor Map.
#include "lib_int.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool blink_fast(void) { return ((int)(L.t * 4.0f) & 1) != 0; }
static bool blink_slow(void) { return ((int)(L.t * 2.0f) & 1) != 0; }

/* Deterministic fast tile hash for 90s arcade carpet patterns (zero RAM) */
static inline uint32_t thash(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* --- Cute Outlined Speech Emote Bubble above Big 48x60 Avatar Head --- */
static void draw_emote_bubble(const band_t *B, int cx, int cy, uint8_t emote)
{
    if (emote == PL_EMOTE_NONE || cy + 18 <= B->y0 || cy >= B->y1) return;
    draw_pill565(B, cx - 13, cy, 26, 15, rgb565(252, 250, 244), rgb565(74, 82, 110),
                 rgb565(255, 255, 255), true);
    fill_rect565(B, cx - 2, cy + 14, 4, 2, rgb565(252, 250, 244));
    pset565(B, cx, cy + 16, C(P_INK));
    if (emote == PL_EMOTE_WAVE) {
        draw_tiny_text565(B, "HI!", cx - 5, cy + 5, rgb565(34, 82, 178));
    } else if (emote == PL_EMOTE_HEART) {
        uint16_t hc = rgb565(238, 62, 92);
        fill_rect565(B, cx - 4, cy + 4, 3, 3, hc);
        fill_rect565(B, cx + 1, cy + 4, 3, 3, hc);
        fill_rect565(B, cx - 4, cy + 6, 8, 2, hc);
        fill_rect565(B, cx - 3, cy + 8, 6, 1, hc);
        fill_rect565(B, cx - 2, cy + 9, 4, 1, hc);
        fill_rect565(B, cx - 1, cy + 10, 2, 1, hc);
        pset565(B, cx - 3, cy + 5, C(P_WHITE));
    } else {
        uint16_t sc = rgb565(255, 206, 48);
        fill_rect565(B, cx - 1, cy + 4, 2, 7, sc);
        fill_rect565(B, cx - 4, cy + 6, 8, 2, sc);
        fill_rect565(B, cx - 2, cy + 5, 4, 4, sc);
        pset565(B, cx - 1, cy + 5, C(P_WHITE));
    }
}

/* --- Deluxe 2-Player Stand-Up Retro Arcade Cabinet (CAB_W=76 x CAB_H=66 px — 100% real playable game!) --- */
static void draw_arcade_cabinet(const band_t *B, const park_ride_pad_t *pad, int ox, int oy)
{
    const lib_game_t *g = &L.games[pad->game_idx];
    int sx = pad->tx * PARK_TILE - ox;
    int sy = pad->ty * PARK_TILE - oy;
    const int bw = CAB_W; /* 76 */
    const int bh = CAB_H; /* 66 */
    if (sy + bh + 34 <= B->y0 || sy - 16 >= B->y1 || sx + bw + 14 < 0 || sx - 14 > LW) return;

    bool inst = lib_is_installed(g);
    bool upd  = lib_has_update(g);
    bool near = (L.near_poi.type == POI_RIDE && L.near_poi.id == pad->game_idx);
    bool summoned = (L.park.summon_banner_t > 0.0f && L.park.last_summon_ride == pad->game_idx);

    uint8_t hi_i, dk_i;
    draw_shell_colors(g->shell, &hi_i, &dk_i);
    uint16_t hi = C(hi_i), dk = C(dk_i);
    uint16_t t_mold = lerp565(hi, C(P_WHITE), 92);

    /* 45-degree cast ground shadow onto arcade carpet */
    shade_rect565(B, sx + 7, sy + 12, bw - 2, bh - 4, 126);

    /* Illuminated player floor pad right in front of the arcade cabinet:
     *   - Non-selected: dark recessed pad with colored neon outline only
     *   - Selected/nearby (near): solid full-color glowing gold highlight pad! */
    if (near) {
        uint16_t mat_ed   = blink_fast() ? C(P_WHITE) : lerp565(C(P_GOLD), C(P_WHITE), 148);
        uint16_t mat_spec = lerp565(C(P_GOLD), C(P_WHITE), 220);
        draw_pill565(B, sx + 10, sy + bh + 2, bw - 20, 22, C(P_GOLD), mat_ed, mat_spec, false);
        add_glow565(B, sx + bw / 2, sy + bh + 13, 32, 96, 80, 34);
    } else {
        uint16_t mat_ed = summoned ? C(P_CYAN) : (inst ? C(P_GREEN) : hi);
        draw_pill565(B, sx + 10, sy + bh + 2, bw - 20, 22, rgb565(22, 18, 46), mat_ed,
                     lerp565(mat_ed, C(P_WHITE), 60), false);
        add_glow565(B, sx + bw / 2, sy + bh + 12, 20, 44, 54, 92);
    }

    /* Molded 2-Player Deluxe Stand-Up Cabinet Body (76x66 px) */
    fill_grad_v565(B, sx + 3, sy + 12, bw - 6, bh - 13, rgb565(36, 40, 68), rgb565(18, 20, 38));
    /* Colored side-art cheeks + bright neon T-molding trim */
    fill_grad_v565(B, sx + 3,       sy + 12, 12, bh - 16, hi, dk);
    fill_grad_v565(B, sx + bw - 15, sy + 12, 12, bh - 16, hi, dk);
    fill_rect565(B, sx + 3,       sy + 2, 2, bh - 4, t_mold);
    fill_rect565(B, sx + bw - 5,  sy + 2, 2, bh - 4, t_mold);
    /* Crisp cabinet silhouette ink rim */
    fill_rect565(B, sx + 2,       sy + 1, 1, bh - 2, C(P_INK));
    fill_rect565(B, sx + bw - 3,  sy + 1, 1, bh - 2, C(P_INK));
    hspan565(B, sy,          sx + 3, sx + bw - 3, C(P_INK));
    hspan565(B, sy + bh - 1, sx + 2, sx + bw - 2, C(P_INK));

    /* Backlit Glowing Top Marquee Lightbox (y=1..11) */
    uint16_t mq_top = upd ? (blink_fast() ? C(P_GOLD) : C(P_RED))
                    : summoned ? C(P_CYAN)
                    : inst ? C(P_GREEN) : t_mold;
    fill_grad_v565(B, sx + 6, sy + 1, bw - 12, 10, mq_top, hi);
    hspan565(B, sy + 2, sx + 8, sx + bw - 8, C(P_WHITE));
    hspan565(B, sy + 11, sx + 5, sx + bw - 5, C(P_INK));
    int ph = ((int)(L.t * 5.0f)) & 1;
    fill_rect565(B, sx + 8,       sy + 4, 3, 3, ph ? C(P_WHITE) : C(P_GOLD));
    fill_rect565(B, sx + bw - 11, sy + 4, 3, 3, ph ? C(P_GOLD)  : C(P_WHITE));
    add_glow565(B, sx + bw / 2, sy + 6, 20, 74, 66, 94);

    /* Recessed Dark Curved CRT Bezel + LIVE 2x (32x32 px) Pixel-Art Attract Screen (built-in, server icon16, or procedural)! */
    fill_rect565(B, sx + 17, sy + 13, 42, 36, C(P_INK));
    fill_rect565(B, sx + 19, sy + 15, 38, 32, rgb565(16, 20, 40));
    draw_game_icon_scaled(B, g, sx + 22, sy + 15, 2);
    /* Subtle glass CRT specular glint along top edge */
    fill_rect_alpha565(B, sx + 22, sy + 15, 32, 2, C(P_WHITE), 64);
    /* Real radial additive CRT screen bloom */
    add_glow565(B, sx + bw / 2, sy + 31, 24, 42, 58, 84);

    /* Angled 2-Player Arcade Control Deck (y=50..59) + Lower Coin Door (y=59..65) */
    fill_grad_v565(B, sx + 5, sy + 50, bw - 10, 9, rgb565(66, 72, 112), rgb565(34, 38, 66));
    hspan565(B, sy + 50, sx + 5, sx + bw - 5, rgb565(146, 162, 212));
    /* P1 Joystick (red ball-top) + 3 colored arcade buttons */
    fill_rect565(B, sx + 12, sy + 52, 3, 3, C(P_RED));
    pset565(B,      sx + 12, sy + 52, C(P_WHITE));
    fill_rect565(B, sx + 18, sy + 53, 2, 2, C(P_GOLD));
    fill_rect565(B, sx + 22, sy + 52, 2, 2, C(P_GREEN));
    fill_rect565(B, sx + 26, sy + 53, 2, 2, C(P_CYAN));
    /* P2 Joystick (cyan ball-top) + 3 colored arcade buttons */
    fill_rect565(B, sx + 47, sy + 52, 3, 3, C(P_CYAN));
    pset565(B,      sx + 47, sy + 52, C(P_WHITE));
    fill_rect565(B, sx + 53, sy + 53, 2, 2, C(P_PINK));
    fill_rect565(B, sx + 57, sy + 52, 2, 2, C(P_GOLD));
    fill_rect565(B, sx + 61, sy + 53, 2, 2, C(P_RED));
    /* Coin door + glowing twin 25-cent red LEDs */
    fill_rect565(B, sx + 26, sy + 59, 24, 6, rgb565(22, 24, 40));
    fill_rect565(B, sx + 31, sy + 61, 4, 2, C(P_RED));
    fill_rect565(B, sx + 41, sy + 61, 4, 2, C(P_RED));

    /* Floating dark-glass Cabinet Marquee Nameplate above cabinet (glows gold when standing right in front!) */
    char short_nm[14];
    snprintf(short_nm, sizeof(short_nm), "%.12s", g->name);
    int tw = tiny_text_width(short_nm);
    int nx = sx + bw / 2 - tw / 2;
    uint16_t rim = near ? (blink_fast() ? C(P_WHITE) : C(P_GOLD))
                 : (upd ? C(P_GOLD) : (inst ? C(P_GREEN) : t_mold));
    draw_glass565(B, nx - 4, sy - 12, tw + 8, 10, near ? rgb565(26, 20, 56) : rgb565(12, 14, 34), rim, 224);
    draw_tiny_text565(B, short_nm, nx, sy - 9,
                      near ? C(P_GOLD) : (upd ? C(P_GOLD) : (inst ? C(P_GREEN) : C(P_WHITE))));
}

/* --- 0. Pure, Simple, Full-Screen HD-2D 90s Neon Arcade Room (MODE_PARK — ZERO Top/Bottom HUD!) --- */
void draw_park(const band_t *B)
{
    int ox = (int)floorf(L.cam_x - (float)LC + 0.5f);
    int oy = (int)floorf(L.cam_y - (float)LC + 0.5f);
    int tw_tot = L.world.tw > 0 ? L.world.tw : 14;
    int th_tot = L.world.th > 0 ? L.world.th : 11;
    int mid_x  = L.world.mid_tx;
    int mid_y  = L.world.mid_ty;

    /* 1. Render Textured Indoor 24x24 Arcade Carpet, Center Aisles & Neon Perimeter Walls (Dynamic 1..64 games!) */
    int tx0 = ox / PARK_TILE - 1;
    int tx1 = (ox + LW) / PARK_TILE + 1;
    int ty0 = (oy + B->y0) / PARK_TILE - 1;
    int ty1 = (oy + B->y1) / PARK_TILE + 1;
    if (tx0 < 0) tx0 = 0;
    if (tx1 >= tw_tot) tx1 = tw_tot - 1;
    if (ty0 < 0) ty0 = 0;
    if (ty1 >= th_tot) ty1 = th_tot - 1;

    for (int ty = ty0; ty <= ty1; ty++) {
        int sy = ty * PARK_TILE - oy;
        for (int tx = tx0; tx <= tx1; tx++) {
            int sx = tx * PARK_TILE - ox;
            uint32_t h = thash(tx, ty);
            bool is_wall  = (tx == 0 || tx == tw_tot - 1 || ty <= 1 || ty == th_tot - 1);
            bool is_aisle = (tx == mid_x || tx == mid_x + 1) || (ty == mid_y || ty == mid_y + 1);

            if (is_wall) {
                /* Indoor Dark Brick Arcade Walls + Continuous Glowing Neon Strip Tubes */
                fill_grad_v565(B, sx, sy, PARK_TILE, PARK_TILE, rgb565(22, 18, 42), rgb565(34, 26, 58));
                hspan565(B, sy + 8,  sx, sx + PARK_TILE, rgb565(16, 12, 30));
                hspan565(B, sy + 16, sx, sx + PARK_TILE, rgb565(16, 12, 30));
                uint16_t nt = ((tx + ty) & 2) ? rgb565(252, 82, 184) : rgb565(64, 232, 255);
                if (ty == 1 || ty == th_tot - 1) {
                    fill_rect565(B, sx, sy + 11, PARK_TILE, 2, nt);
                    hspan565(B, sy + 11, sx, sx + PARK_TILE, C(P_WHITE));
                } else {
                    fill_rect565(B, sx + 11, sy, 2, PARK_TILE, nt);
                }
            } else if (is_aisle) {
                /* Glossy Dark Checkered Arcade Main Aisle with Neon Edge Trim */
                bool alt = ((tx + ty) & 1) != 0;
                uint16_t base = alt ? rgb565(34, 38, 64) : rgb565(24, 28, 50);
                fill_rect565(B, sx, sy, PARK_TILE, PARK_TILE, base);
                hspan565(B, sy, sx, sx + PARK_TILE, lerp565(base, C(P_WHITE), 18));
                hspan565(B, sy + PARK_TILE - 1, sx, sx + PARK_TILE, rgb565(16, 18, 34));
                fill_rect565(B, sx + PARK_TILE - 1, sy, 1, PARK_TILE, rgb565(16, 18, 34));
                if (ty == mid_y) hspan565(B, sy, sx, sx + PARK_TILE, (tx <= mid_x) ? rgb565(232, 74, 176) : rgb565(56, 214, 246));
                if (ty == mid_y + 1) hspan565(B, sy + PARK_TILE - 1, sx, sx + PARK_TILE, (tx <= mid_x) ? rgb565(56, 214, 246) : rgb565(232, 74, 176));
            } else if (tx <= mid_x && ty < mid_y) {
                /* NW — QUEST ALLEY: Emerald-Teal RPG Arcade Carpet w/ Golden Stars */
                uint16_t c0 = (h & 1) ? rgb565(20, 46, 52) : rgb565(16, 38, 46);
                fill_rect565(B, sx, sy, PARK_TILE, PARK_TILE, c0);
                int fx = sx + 4 + (int)((h >> 4) & 11);
                int fy = sy + 4 + (int)((h >> 8) & 11);
                if ((h & 3) == 0) {
                    pset565(B, fx, fy - 1, C(P_GOLD)); pset565(B, fx, fy + 1, C(P_GOLD));
                    pset565(B, fx - 1, fy, C(P_GOLD)); pset565(B, fx + 1, fy, C(P_GOLD));
                    pset565(B, fx, fy, C(P_WHITE));
                } else if ((h & 3) == 1) {
                    fill_rect565(B, fx, fy, 3, 2, rgb565(44, 186, 134));
                }
            } else if (tx > mid_x && ty < mid_y) {
                /* NE — TURBO BAY: Racing Pit-Lane Checkered Floor & Cyan Guide Dashes */
                uint16_t fl = ((tx + ty) & 1) ? rgb565(30, 32, 54) : rgb565(24, 26, 46);
                fill_rect565(B, sx, sy, PARK_TILE, PARK_TILE, fl);
                if ((h & 3) == 0) fill_rect565(B, sx + 8, sy + 10, 6, 2, C(P_CYAN));
                else if ((h & 3) == 2) fill_rect565(B, sx + 10, sy + 14, 4, 2, rgb565(246, 86, 108));
            } else if (tx <= mid_x && ty >= mid_y) {
                /* SW — NEON ALLEY: Iconic 90s Cosmic Memphis Arcade Carpet */
                uint16_t c0 = (h & 1) ? rgb565(24, 16, 52) : rgb565(18, 12, 42);
                fill_rect565(B, sx, sy, PARK_TILE, PARK_TILE, c0);
                int px = sx + 3 + (int)((h >> 3) & 11);
                int py = sy + 3 + (int)((h >> 7) & 11);
                switch (h & 3) {
                case 0:
                    pset565(B, px, py, C(P_PINK)); pset565(B, px + 1, py + 1, C(P_PINK));
                    pset565(B, px + 2, py, C(P_PINK)); pset565(B, px + 3, py + 1, C(P_PINK));
                    break;
                case 1:
                    hspan565(B, py + 2, px, px + 4, C(P_CYAN));
                    hspan565(B, py + 1, px + 1, px + 3, C(P_CYAN));
                    pset565(B, px + 2, py, C(P_WHITE));
                    break;
                case 2:
                    pset565(B, px + 1, py, C(P_GOLD)); pset565(B, px + 1, py + 2, C(P_GOLD));
                    pset565(B, px, py + 1, C(P_GOLD)); pset565(B, px + 2, py + 1, C(P_GOLD));
                    break;
                default:
                    pset565(B, px, py, rgb565(188, 102, 255));
                    pset565(B, px + 3, py + 2, C(P_CYAN));
                    break;
                }
            } else {
                /* SE — CYBER LOUNGE: Sleek Synthwave Glowing Grid Floor */
                fill_rect565(B, sx, sy, PARK_TILE, PARK_TILE, rgb565(14, 14, 40));
                hspan565(B, sy + PARK_TILE - 1, sx, sx + PARK_TILE, rgb565(64, 42, 134));
                fill_rect565(B, sx + PARK_TILE - 1, sy, 1, PARK_TILE, rgb565(64, 42, 134));
                if (((tx + ty) & 1) == 0) {
                    fill_rect565(B, sx + PARK_TILE - 2, sy + PARK_TILE - 2, 2, 2,
                                 blink_slow() ? C(P_CYAN) : C(P_PINK));
                }
            }
        }
    }

    /* 2. ONLY Real Playable Game Cabinets — ZERO non-game decorative items! */
    for (int i = 0; i < L.ngames && i < LIB_MAX_GAMES; i++) {
        if (L.rides[i].used) draw_arcade_cabinet(B, &L.rides[i], ox, oy);
    }

    /* 3. Tap-to-walk glowing neon target beacon */
    if (L.has_walk_dst) {
        int dx = (int)L.walk_dx - ox;
        int dy = (int)L.walk_dy - oy;
        int r = blink_fast() ? 8 : 6;
        fill_oval565(B, dx, dy, r + 1, r / 2 + 1, C(P_CYAN));
        fill_oval565(B, dx, dy, r - 1, r / 2, C(P_WHITE));
        add_glow565(B, dx, dy, 14, 42, 92, 118);
    }

    /* 4. Y-Sorted BIG 2x (48x60 px!) 3-Tone HD-2D JRPG Avatars (Local + up to 9 Live Peers = 10P!) */
    typedef struct { float y; int idx; } draw_ent_t;
    draw_ent_t ents[PARK_MAX_PLAYERS];
    int en = 0;
    ents[en++] = (draw_ent_t){L.py, -1};
    for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
        if (L.park.peers[i].active) ents[en++] = (draw_ent_t){L.park.peers[i].y, i};
    }
    for (int i = 0; i < en; i++) {
        for (int j = i + 1; j < en; j++) {
            if (ents[j].y < ents[i].y) {
                draw_ent_t tmp = ents[i]; ents[i] = ents[j]; ents[j] = tmp;
            }
        }
    }

    const int av_w = CART_AVATAR_W * 2; /* 48 */
    const int av_h = CART_AVATAR_H * 2; /* 60 */
    for (int i = 0; i < en; i++) {
        bool is_self = (ents[i].idx < 0);
        const cart_avatar_t *av = is_self ? &L.avatar : &L.park.peers[ents[i].idx].avatar;
        float wx = is_self ? L.px : L.park.peers[ents[i].idx].x;
        float wy = is_self ? L.py : L.park.peers[ents[i].idx].y;
        uint8_t dir = is_self ? L.pdir : L.park.peers[ents[i].idx].dir;
        bool mov = is_self ? L.pmoving : L.park.peers[ents[i].idx].moving;
        uint8_t em = is_self ? L.park.local.emote : L.park.peers[ents[i].idx].emote;
        uint8_t wph = mov ? (uint8_t)((((int)(L.t * 8.0f + (float)i)) & 1) + 1)
                          : ((((int)(L.t * 2.0f + (float)i)) % 13 == 0) ? 3 : 0);

        int sx = (int)wx - ox - (av_w / 2);
        int sy = (int)wy - oy - (av_h - 4);
        if (sy + av_h + 10 <= B->y0 || sy - 28 >= B->y1 || sx + av_w + 14 < 0 || sx - 14 > LW) continue;

        /* Soft elliptical HD-2D contact shadow directly under big boots */
        shade_oval565(B, sx + av_w / 2, sy + av_h - 2, 16, 5, 118);

        /* BIG 2x (48x60) 3-Tone Outlined HD-2D JRPG Avatar! */
        draw_avatar_sprite(B, av, sx, sy, dir, wph, 2);

        /* Crisp floating translucent nameplate above head */
        char tag[16];
        if (is_self) {
            snprintf(tag, sizeof(tag), "%.8s", av->name);
        } else {
            const park_peer_t *p = &L.park.peers[ents[i].idx];
            char tc = (p->transport == PL_LINK_BLE) ? 'B'
                    : (p->transport == PL_LINK_LAN) ? 'L'
                    : (p->transport == PL_LINK_WAN) ? 'W' : 'N';
            snprintf(tag, sizeof(tag), "%c:%.7s", tc, av->name);
        }
        int tw = tiny_text_width(tag);
        int tx = sx + av_w / 2 - tw / 2;
        uint16_t nc = is_self ? C(P_GOLD)
                    : (L.park.peers[ents[i].idx].in_my_party ? C(P_GREEN) : C(P_CYAN));
        fill_rect_alpha565(B, tx - 3, sy - 8, tw + 6, 8, rgb565(10, 12, 26), 204);
        draw_tiny_text565(B, tag, tx, sy - 6, nc);

        if (em != PL_EMOTE_NONE) draw_emote_bubble(B, sx + av_w / 2, sy - 25, em);
    }

    /* 5. Subtle Volumetric Neon Light Haze + Octopath-style Tilt-Shift Soft Focus */
    for (int y = B->y0; y < B->y1; y++) {
        uint16_t *row = B->px + (y - B->y0) * LWP;
        int s1 = 46 + (y * 2) / 3;
        int s2 = 142 + (y * 2) / 3;
        for (int b = 0; b < 2; b++) {
            int cx = (b == 0) ? s1 : s2;
            int x0 = cx - 18 < 0 ? 0 : cx - 18;
            int x1 = cx + 18 > LW ? LW : cx + 18;
            for (int x = x0; x < x1; x++) {
                int w = 18 - abs(x - cx);
                if (b == 0) row[x] = add565(row[x], (w * 16) / 18, (w * 5) / 18,  (w * 18) / 18);
                else        row[x] = add565(row[x], (w * 4) / 18,  (w * 14) / 18, (w * 20) / 18);
            }
        }
    }
    hd2d_tilt_shift_band(B, 22, 210);

    /* 6. Floating Drag Thumbstick Ring (ONLY visible while actively dragging — ZERO top/bottom HUD!) */
    if (L.joy_active && L.touch) {
        int jx = (int)L.joy_x0, jy = (int)L.joy_y0;
        draw_glass565(B, jx - 16, jy - 16, 33, 33, rgb565(14, 16, 38), C(P_CYAN), 165);
        int kx = (int)L.tx, ky = (int)L.ty;
        if (kx < jx - 13) kx = jx - 13;
        if (kx > jx + 13) kx = jx + 13;
        if (ky < jy - 13) ky = jy - 13;
        if (ky > jy + 13) ky = jy + 13;
        fill_circle565(B, kx, ky, 6, C(P_PINK));
        fill_circle565(B, kx - 1, ky - 1, 2, C(P_WHITE));
    }
}

/* --- 1b. Simple Big-Control (>=50x50) Arcade Quick Menu (MODE_MENU) ---
 * Opened by tapping your own big 48x60 Avatar (or pressing BOOT) in the HUD-free Arcade Room:
 *   - AVATAR: 74x52 (x=38..112, y=42..94)   - PARTY: 74x52 (x=120..194, y=42..94)
 *   - MAP:    74x52 (x=38..112, y=100..152) - WIFI:  74x52 (x=120..194, y=100..152)
 *   - BACK:  104x50 (x=64..168, y=158..208)  (all strictly >= 50x50 logical & inside r <= 108!) */
void draw_menu(const band_t *B)
{
    draw_hd2d_backdrop(B);

    /* Non-interactive title + OS version & battery readout in top safe arc */
    draw_label_outline565(B, "MENU", 16, C(P_GOLD), C(P_INK), 1);
    draw_os_footer(B, 27);

    /* 1. Top-Left 74x52 AVATAR Button (x=38..112, y=42..94) */
    draw_pill565(B, 38, 42, 74, 52, rgb565(56, 36, 108), C(P_CYAN), rgb565(156, 134, 224), true);
    draw_pill565(B, 61, 46, 28, 26, rgb565(20, 18, 46), C(P_GOLD), rgb565(94, 98, 152), false);
    draw_avatar_portrait(B, &L.avatar, 63, 49);
    int aw = text_width("AVATAR", 1);
    draw_text_outline565(B, "AVATAR", 75 - aw / 2, 78, C(P_WHITE), C(P_INK), 1);

    /* 2. Top-Right 74x52 PARTY Button (x=120..194, y=42..94) */
    char plbl[14];
    uint16_t pbg = C(P_BLUE_DK), ped = C(P_CYAN), phi = rgb565(92, 168, 242);
    if (L.park.nearby_count > 0 && !L.park.local.in_party) {
        snprintf(plbl, sizeof(plbl), "BLE+%d", L.park.nearby_count & 15);
        pbg = C(P_GREEN_DK);
        ped = blink_fast() ? C(P_GOLD) : C(P_GREEN);
        phi = rgb565(116, 232, 156);
    } else {
        snprintf(plbl, sizeof(plbl), "P%d/10", L.park.party_count & 15);
        if (L.park.party_count > 1) {
            pbg = C(P_GREEN_DK); ped = C(P_GREEN); phi = rgb565(116, 232, 156);
        }
    }
    draw_pill565(B, 120, 42, 74, 52, pbg, ped, phi, true);
    int plw = text_width(plbl, 1);
    draw_text_outline565(B, plbl, 157 - plw / 2, 54, C(P_GOLD), C(P_INK), 1);
    int ptw = text_width("PARTY", 1);
    draw_text_outline565(B, "PARTY", 157 - ptw / 2, 74, C(P_WHITE), C(P_INK), 1);

    /* 3. Mid-Left 74x52 MAP Button (x=38..112, y=100..152) */
    draw_pill565(B, 38, 100, 74, 52, rgb565(22, 68, 86), C(P_CYAN), rgb565(92, 186, 208), true);
    /* Crisp mini 4-quadrant neon arcade floor icon */
    fill_rect565(B, 60, 107, 30, 20, C(P_INK));
    fill_rect565(B, 61, 108, 13, 8,  rgb565(34, 126, 114));
    fill_rect565(B, 76, 108, 13, 8,  rgb565(64, 74, 138));
    fill_rect565(B, 61, 118, 13, 8,  rgb565(122, 46, 146));
    fill_rect565(B, 76, 118, 13, 8,  rgb565(42, 52, 126));
    fill_rect565(B, 74, 108, 2,  18, C(P_GOLD));
    fill_rect565(B, 61, 116, 28, 2,  C(P_GOLD));
    int mw = text_width("MAP", 1);
    draw_text_outline565(B, "MAP", 75 - mw / 2, 134, C(P_WHITE), C(P_INK), 1);

    /* 4. Mid-Right 74x52 WIFI Button (x=120..194, y=100..152) */
    bool w_ok = (L.net.wifi == WIFI_CONNECTED);
    uint16_t wbg = w_ok ? rgb565(24, 96, 62) : rgb565(58, 34, 58);
    uint16_t wed = w_ok ? C(P_GREEN) : (L.net.wifi == WIFI_CONNECTING ? C(P_GOLD) : C(P_RED));
    draw_pill565(B, 120, 100, 74, 52, wbg, wed, lerp565(wbg, C(P_WHITE), 78), true);
    /* Signal bars + glowing status dot */
    uint16_t bar_c = w_ok ? C(P_GREEN) : (L.net.wifi == WIFI_CONNECTING ? C(P_GOLD) : C(P_GREY));
    fill_circle565(B, 146, 118, 4, wed);
    pset565(B, 145, 117, C(P_WHITE));
    fill_rect565(B, 155, 120, 4, 6,  bar_c);
    fill_rect565(B, 161, 115, 4, 11, bar_c);
    fill_rect565(B, 167, 110, 4, 16, w_ok ? C(P_WHITE) : C(P_DGREY));
    int ww = text_width("WIFI", 1);
    draw_text_outline565(B, "WIFI", 157 - ww / 2, 134, C(P_WHITE), C(P_INK), 1);

    /* 5. Bottom-Center 104x50 BACK Button (x=64..168, y=158..208) */
    draw_pill565(B, 64, 158, 104, 50, rgb565(42, 48, 86), C(P_PANEL_EDGE), rgb565(126, 138, 198), true);
    int bw = text_width("BACK", 1);
    draw_text_outline565(B, "BACK", LC - bw / 2, 179, C(P_WHITE), C(P_INK), 1);
}

/* --- 2. Easy-Pick Big-Control Avatar Creator (MODE_AVATAR) ---
 * EVERY interactive touch control is >= 50x50 logical px (>= 100x100 physical AMOLED px!):
 *   - Left  <  arrow:   50 x 60  (x=22..72,   y=64..124)
 *   - Right >  arrow:   50 x 60  (x=160..210, y=64..124)
 *   - Center Avatar:    84 x 80  (x=74..158,  y=14..94)  (tap to rotate)
 *   - Bottom-Left NEXT: 52 x 52  (x=31..83,   y=130..182) (cycles 10 traits)
 *   - Bottom-Mid  SAVE: 54 x 52  (x=89..143,  y=130..182) (saves & enters Arcade)
 *   - Bottom-Right RND: 52 x 52  (x=149..201, y=130..182) (1-tap randomize) */
void draw_avatar(const band_t *B)
{
    /* Midnight-Indigo to Hot-Magenta Synthwave Photo Booth Backdrop */
    fill_grad_v565(B, 0,   0,   LW, 86,  rgb565(14, 14, 44),  rgb565(58, 22, 92));
    fill_grad_v565(B, 0,   86,  LW, 46,  rgb565(58, 22, 92),  rgb565(128, 34, 96));
    fill_grad_v565(B, 0,   132, LW, 100, rgb565(30, 18, 60),  rgb565(14, 12, 34));

    /* Subtle synthwave horizon grid behind pedestal */
    uint16_t grid_c = rgb565(88, 38, 128);
    hspan565(B, 84,  28, 204, grid_c);
    hspan565(B, 96,  22, 210, grid_c);
    hspan565(B, 110, 18, 214, rgb565(118, 46, 146));
    for (int g = -3; g <= 3; g++) {
        draw_line565(B, LC + g * 18, 78, LC + g * 34, 122, grid_c);
    }

    /* Soft bokeh lights + bright Photo Booth spotlight */
    int drift = (int)(sinf(L.t * 0.9f) * 5.0f);
    add_glow565(B, 56 + drift,  56, 26, 118, 36, 98);
    add_glow565(B, 176 - drift, 56, 26, 28,  98, 126);
    add_glow565(B, LC,          62, 48, 86,  74, 52);

    /* Non-interactive top name & flash-save LED readout (y=13..22) */
    char nshort[12];
    snprintf(nshort, sizeof(nshort), "%.9s", L.av_edit.name);
    int nw = tiny_text_width(nshort);
    int nrx = LC - (nw + 10) / 2;
    draw_tiny_text565(B, nshort, nrx, 15, C(P_WHITE));
    fill_circle565(B, nrx + nw + 6, 17, 3, L.av_dirty ? C(P_GOLD) : C(P_GREEN));
    pset565(B, nrx + nw + 5, 16, C(P_WHITE));

    /* Neon-Rimmed Chrome & Velvet Turn-Table Pedestal under Avatar */
    fill_oval565(B, LC, 88, 34, 8, rgb565(18, 14, 42));
    fill_oval565(B, LC, 85, 32, 7, C(P_CYAN));
    fill_oval565(B, LC, 84, 29, 6, rgb565(82, 24, 98));
    fill_oval565(B, LC, 83, 24, 5, rgb565(146, 38, 122));
    shade_oval565(B, LC, 83, 17, 4, 124);

    /* HUGE 2x (48x60 px) 3-Tone Outlined HD-2D JRPG Avatar centered at (LC-24, 24)! */
    uint8_t anim_slot = (uint8_t)(((int)(L.t * 3.0f)) % 10);
    uint8_t wph = (anim_slot == 9) ? 3 : ((anim_slot == 3) ? 1 : ((anim_slot == 4) ? 2 : 0));
    draw_avatar_sprite(B, &L.av_edit, LC - CART_AVATAR_W, 24, L.av_preview_dir, wph, 2);

    /* --- GIANT 50x60 LEFT < BUTTON (x=22..72, y=64..124) --- */
    draw_pill565(B, 22, 64, 50, 60, rgb565(32, 42, 92), C(P_CYAN), rgb565(142, 198, 255), true);
    for (int k = 0; k < 10; k++) {
        fill_rect565(B, 37 + k * 2, 93 - k, 2, 2 + k * 2,
                     (k < 3) ? C(P_WHITE) : (k < 7 ? C(P_GOLD) : C(P_CYAN)));
    }

    /* --- GIANT 50x60 RIGHT > BUTTON (x=160..210, y=64..124) --- */
    draw_pill565(B, 160, 64, 50, 60, rgb565(32, 42, 92), C(P_CYAN), rgb565(142, 198, 255), true);
    for (int k = 0; k < 10; k++) {
        fill_rect565(B, 193 - k * 2, 93 - k, 2, 2 + k * 2,
                     (k < 3) ? C(P_WHITE) : (k < 7 ? C(P_GOLD) : C(P_CYAN)));
    }

    /* --- Center Active Trait Title & Live Color/Value Badge (x=76..156, y=94..124) --- */
    av_trait_t tr = (av_trait_t)(L.av_cat % AV_TR_COUNT);
    const char *cat_lbl = "";
    const char *val_lbl = "";
    bool has_swatch = false;
    uint16_t sw_md = rgb565(24, 24, 56), sw_hi = rgb565(88, 96, 152);

    switch (tr) {
    case AV_TR_DEMO:
        cat_lbl = "PRESET";
        val_lbl = cart_av_demo_label(L.av_edit.demo);
        break;
    case AV_TR_SKIN:
        cat_lbl = "SKIN TONE";
        val_lbl = cart_av_skin_label(L.av_edit.skin);
        has_swatch = true;
        sw_hi = cart_av_skin_tone_rgb565(L.av_edit.skin, 0);
        sw_md = cart_av_skin_tone_rgb565(L.av_edit.skin, 1);
        break;
    case AV_TR_HAIR:
        cat_lbl = "HAIR STYLE";
        val_lbl = cart_av_hair_label(L.av_edit.hair_style);
        break;
    case AV_TR_HCOL:
        cat_lbl = "HAIR COLOR";
        val_lbl = cart_av_hcol_label(L.av_edit.hair_color);
        has_swatch = true;
        sw_hi = cart_av_hair_tone_rgb565(L.av_edit.hair_color, 0);
        sw_md = cart_av_hair_tone_rgb565(L.av_edit.hair_color, 1);
        break;
    case AV_TR_BODY:
        cat_lbl = "BODY";
        val_lbl = cart_av_body_label(L.av_edit.body);
        break;
    case AV_TR_GEN:
        cat_lbl = "GENDER";
        val_lbl = cart_av_gender_label(L.av_edit.gender);
        break;
    case AV_TR_AGE:
        cat_lbl = "AGE";
        val_lbl = cart_av_age_label(L.av_edit.age);
        break;
    case AV_TR_OUTFIT:
        cat_lbl = "OUTFIT";
        val_lbl = cart_av_outfit_label(L.av_edit.outfit);
        has_swatch = true;
        sw_hi = cart_av_outfit_tone_rgb565(L.av_edit.outfit, 0);
        sw_md = cart_av_outfit_tone_rgb565(L.av_edit.outfit, 1);
        break;
    case AV_TR_ACC:
        cat_lbl = "ACCESSORY";
        val_lbl = cart_av_acc_label(L.av_edit.accessory);
        break;
    case AV_TR_NAME:
    default:
        cat_lbl = "NAME";
        val_lbl = "TAP <> EDIT";
        break;
    }

    int cw = tiny_text_width(cat_lbl);
    draw_tiny_text565(B, cat_lbl, LC - cw / 2, 95, C(P_CYAN));
    /* Value pill with live 3-tone color preview whenever editing Skin / Hair Color / Outfit! */
    draw_pill565(B, 76, 104, 80, 20, sw_md, has_swatch ? C(P_WHITE) : C(P_GOLD), sw_hi, false);
    draw_label_outline565(B, val_lbl, 110, C(P_WHITE), C(P_INK), 1);

    /* --- BOTTOM ROW: THREE GIANT >= 50x50 TOUCH BUTTONS (y=130..182, h=52 px!) --- */

    /* 1. Bottom-Left: 52x52 NEXT PART Button (x=31..83, y=130..182) */
    draw_pill565(B, 31, 130, 52, 52, rgb565(56, 44, 114), C(P_GOLD), rgb565(146, 126, 224), true);
    /* Crisp upward/forward part-switch double chevron icon + label */
    draw_text_outline565(B, "NEXT", 45, 145, C(P_GOLD), C(P_INK), 1);
    char step_s[10];
    snprintf(step_s, sizeof(step_s), "%d/%d", (int)tr + 1, (int)AV_TR_COUNT);
    int sw = text_width(step_s, 1);
    draw_text_outline565(B, step_s, 57 - sw / 2, 160, C(P_WHITE), C(P_INK), 1);

    /* 2. Bottom-Center: 54x52 Gleaming Emerald SAVE Button (x=89..143, y=130..182) */
    draw_pill565(B, 89, 130, 54, 52, rgb565(24, 146, 74), C(P_GREEN), rgb565(124, 248, 164), true);
    /* Crisp pixel checkmark above SAVE */
    fill_rect565(B, 109, 146, 3, 3, C(P_WHITE));
    fill_rect565(B, 112, 149, 3, 3, C(P_WHITE));
    fill_rect565(B, 115, 146, 3, 3, C(P_WHITE));
    fill_rect565(B, 118, 143, 3, 3, C(P_WHITE));
    fill_rect565(B, 121, 140, 3, 3, C(P_WHITE));
    draw_text_outline565(B, "SAVE", 104, 161, C(P_WHITE), C(P_INK), 1);

    /* 3. Bottom-Right: 52x52 RND Dice Randomize Button (x=149..201, y=130..182) */
    draw_pill565(B, 149, 130, 52, 52, rgb565(126, 36, 114), C(P_PINK), rgb565(234, 128, 214), true);
    /* Crisp retro pixel die icon above RND */
    draw_pill565(B, 167, 139, 16, 16, rgb565(248, 244, 255), C(P_INK), C(P_WHITE), false);
    fill_rect565(B, 170, 142, 2, 2, C(P_INK));
    fill_rect565(B, 178, 142, 2, 2, C(P_INK));
    fill_rect565(B, 174, 146, 2, 2, C(P_PINK_DK));
    fill_rect565(B, 170, 150, 2, 2, C(P_INK));
    fill_rect565(B, 178, 150, 2, 2, C(P_INK));
    draw_text_outline565(B, "RND", 166, 161, C(P_WHITE), C(P_INK), 1);

    /* 10 Non-Interactive Visual Trait Progress Dots along bottom safe arc (y=191..195) */
    int dw = AV_TR_COUNT * 10 - 4;
    int dx0 = LC - dw / 2;
    for (int i = 0; i < AV_TR_COUNT; i++) {
        bool on = ((int)tr == i);
        fill_rect565(B, dx0 + i * 10, on ? 190 : 191, on ? 7 : 5, on ? 5 : 3,
                     on ? C(P_GOLD) : rgb565(74, 78, 118));
    }
}

/* --- 3. HD-2D ArcadeLink 10-Player Multiplayer Hub (MODE_PARTY) --- */
void draw_party(const band_t *B)
{
    draw_hd2d_backdrop(B);

    char hdr[24];
    snprintf(hdr, sizeof(hdr), "ARCADE %d/10", L.park.party_count);
    draw_label_outline565(B, hdr, 17, C(P_GOLD), C(P_INK), 1);

    draw_btn565(B, 50,  30, 40, 17, L.park.ble_ready ? C(P_GREEN_DK) : C(P_PANEL),
                L.park.ble_ready ? C(P_GREEN) : C(P_DGREY), "BLE", L.park.ble_ready ? C(P_WHITE) : C(P_GREY));
    draw_btn565(B, 96,  30, 40, 17, (L.net.wifi == WIFI_CONNECTED) ? C(P_BLUE_DK) : C(P_PANEL),
                (L.net.wifi == WIFI_CONNECTED) ? C(P_CYAN) : C(P_DGREY), "LAN",
                (L.net.wifi == WIFI_CONNECTED) ? C(P_WHITE) : C(P_GREY));
    draw_btn565(B, 142, 30, 40, 17, (L.park.relay_ready && L.net.wifi == WIFI_CONNECTED) ? C(P_PURPLE_DK) : C(P_PANEL),
                (L.park.relay_ready && L.net.wifi == WIFI_CONNECTED) ? C(P_GOLD) : C(P_DGREY), "NET",
                (L.park.relay_ready && L.net.wifi == WIFI_CONNECTED) ? C(P_WHITE) : C(P_GREY));

    draw_glass565(B, 30, 52, 172, 22, rgb565(14, 18, 40), L.park.local.in_party ? C(P_GREEN) : C(P_GOLD), 218);
    char clbl[24];
    snprintf(clbl, sizeof(clbl), "CODE:%s", L.park.local.room_code);
    draw_text_outline565(B, clbl, 39, 59, C(P_GOLD), C(P_INK), 1);
    const char *src_t = L.park.local.pub_ipv4 ? "WAN" : (L.park.local.lan_ipv4 ? "LAN" : "BLE");
    draw_tiny_text565(B, src_t, 180, 61, C(P_CYAN));

    draw_glass565(B, 24, 79, 184, 57, rgb565(22, 28, 58), rgb565(108, 134, 194), 205);
    if (L.park.nearby_count <= 0) {
        draw_label_outline565(B, "AUTO-SCAN BLE+LAN", 96,  C(P_CYAN), C(P_INK), 1);
        draw_label_outline565(B, "SHARE CODE FOR NET", 112, C(P_GREY), C(P_INK), 1);
    } else {
        int active_idxs[PARK_MAX_PLAYERS - 1];
        int an = 0;
        for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
            if (L.park.peers[i].active) active_idxs[an++] = i;
        }
        int start = L.party_page * 3;
        if (start >= an) start = 0;
        for (int r = 0; r < 3 && (start + r) < an; r++) {
            const park_peer_t *p = &L.park.peers[active_idxs[start + r]];
            int ry = 85 + r * 17;
            uint16_t oc = cart_av_outfit_tone_rgb565(p->avatar.outfit, 1);
            uint16_t oh = cart_av_outfit_tone_rgb565(p->avatar.outfit, 0);
            draw_pill565(B, 31, ry, 10, 12, oc, C(P_WHITE), oh, false);
            char line[24];
            snprintf(line, sizeof(line), "%d.%.9s", p->slot + 1, p->avatar.name);
            draw_text_outline565(B, line, 45, ry + 2, p->in_my_party ? C(P_WHITE) : C(P_CREAM), C(P_INK), 1);

            const char *tstr = park_transport_tag(p->transport);
            uint16_t tcol = (p->transport == PL_LINK_LAN) ? C(P_GREEN)
                          : (p->transport == PL_LINK_BLE) ? C(P_CYAN) : C(P_GOLD);
            draw_tiny_text565(B, tstr, 158, ry + 4, tcol);
            draw_tiny_text565(B, p->in_my_party ? "IN" : "NR", 186, ry + 4, p->in_my_party ? C(P_GREEN) : C(P_GOLD));
        }
    }

    int unjoined = 0;
    for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
        if (L.park.peers[i].active && !L.park.peers[i].in_my_party) unjoined++;
    }
    char lbtn[20];
    uint16_t lbg = C(P_GREEN_DK), led = C(P_GREEN);
    if (unjoined > 0) {
        snprintf(lbtn, sizeof(lbtn), "JOIN +%d", unjoined & 15);
        led = blink_fast() ? C(P_GOLD) : C(P_GREEN);
    } else if (L.park.local.in_party) {
        snprintf(lbtn, sizeof(lbtn), "SUMMON");
        lbg = C(P_PURPLE_DK); led = C(P_GOLD);
    } else {
        snprintf(lbtn, sizeof(lbtn), "HOST 10P");
    }
    draw_btn565(B, 30,  141, 83, 23, lbg, led, lbtn, C(P_WHITE));
    draw_btn565(B, 119, 141, 83, 23, C(P_BLUE_DK), C(P_CYAN), "USE CODE", C(P_WHITE));

    draw_btn565(B, 44,  170, 44, 22, C(P_PANEL), C(P_CYAN), "WIFI", C(P_WHITE));
    draw_btn565(B, 92,  170, 48, 22, L.park.local.in_party ? C(P_RED_DK) : C(P_GREEN_DK),
                L.park.local.in_party ? C(P_GOLD) : C(P_GREEN),
                L.park.local.in_party ? "LEAVE" : "HOST", C(P_WHITE));
    draw_btn565(B, 144, 170, 44, 22, C(P_PANEL), C(P_PANEL_EDGE), "BACK", C(P_WHITE));
}

/* --- 4. HD-2D Single-Screen Crockford Base32 8-Char Room Code Keypad (MODE_CODE_KEYB) --- */
void draw_code_keyb(const band_t *B)
{
    draw_hd2d_backdrop(B);
    draw_label_outline565(B, "ROOM CODE", 17, C(P_GOLD), C(P_INK), 1);

    cart_parkcode_t dec;
    bool valid = (L.code_len == 8) && cart_parkcode_decode(L.code_in, &dec);
    uint16_t ed = valid ? C(P_GREEN) : (L.code_len == 8 ? C(P_RED) : C(P_CYAN));
    draw_glass565(B, 50, 31, 132, 26, rgb565(12, 16, 36), ed, 220);

    char disp[16] = "____-____";
    for (int i = 0; i < L.code_len && i < 8; i++) {
        disp[i < 4 ? i : i + 1] = L.code_in[i];
    }
    draw_label_outline565(B, disp, 35, valid ? C(P_GREEN) : C(P_WHITE), C(P_INK), 1);

    char sub[24];
    if (valid) {
        char ips[16];
        cart_ipv4_format(dec.ipv4, ips);
        snprintf(sub, sizeof(sub), dec.relay_only ? "NET RELAY OK" : "IP %s", ips);
    } else if (L.code_len == 8) {
        snprintf(sub, sizeof(sub), "BAD CHECKSUM!");
    } else {
        snprintf(sub, sizeof(sub), "8 CHARS FROM IP");
    }
    int sw = tiny_text_width(sub);
    draw_tiny_text565(B, sub, LC - sw / 2, 48, valid ? C(P_GREEN) : (L.code_len == 8 ? C(P_RED) : C(P_GREY)));

    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 8; col++) {
            int kx = 25 + col * 23;
            int ky = 63 + row * 24;
            char ch = CART_PARKCODE_ALPHA[row * 8 + col];
            bool is_dig = (row == 0 || (row == 1 && col < 2));
            draw_pill565(B, kx, ky, 21, 22, rgb565(34, 42, 78),
                         is_dig ? rgb565(168, 146, 82) : rgb565(98, 134, 198),
                         rgb565(82, 98, 152), false);
            char s[2] = {ch, '\0'};
            draw_text_outline565(B, s, kx + 8, ky + 7, is_dig ? C(P_GOLD) : C(P_CYAN), C(P_INK), 1);
        }
    }

    draw_btn565(B, 44,  167, 44, 23, C(P_RED_DK), C(P_GOLD), "DEL", C(P_WHITE));
    draw_btn565(B, 92,  167, 48, 23, valid ? C(P_GREEN_DK) : C(P_PANEL),
                valid ? C(P_GREEN) : C(P_DGREY), "JOIN", C(P_WHITE));
    draw_btn565(B, 144, 167, 44, 23, C(P_PANEL), C(P_PANEL_EDGE), "BACK", C(P_WHITE));
}

/* --- 5. Dynamic Auto-Scaling Arcade Room Floor Map & Fast-Travel (MODE_MAP — 1..64 games!) --- */
void draw_map(const band_t *B)
{
    draw_hd2d_backdrop(B);
    char hdr[24];
    snprintf(hdr, sizeof(hdr), "ARCADE (%d)", L.ngames);
    draw_label_outline565(B, hdr, 17, C(P_CYAN), C(P_INK), 1);

    /* Map frame at mx=41..191, my=34..169 (150x135) dynamically fitting L.world.world_w x world_h! */
    const int mx = 41, my = 34, mw = 150, mh = 135;
    draw_pill565(B, mx - 3, my - 3, mw + 6, mh + 6, rgb565(12, 12, 28), C(P_CYAN), rgb565(178, 244, 255), true);

    float ww = (float)(L.world.world_w > 0 ? L.world.world_w : 336);
    float wh = (float)(L.world.world_h > 0 ? L.world.world_h : 264);
    float sx = (float)(mw - 6) / ww;
    float sy = (float)(mh - 6) / wh;
    float sc = (sx < sy) ? sx : sy;
    int rw = (int)(ww * sc + 0.5f);
    int rh = (int)(wh * sc + 0.5f);
    int rx0 = mx + (mw - rw) / 2;
    int ry0 = my + (mh - rh) / 2;

    int spx = rx0 + (int)(L.world.spawn_x * sc + 0.5f);
    int spy = ry0 + (int)(L.world.spawn_y * sc + 0.5f);
    int w_nw = spx - rx0; if (w_nw < 1) w_nw = 1;
    int h_nw = spy - ry0; if (h_nw < 1) h_nw = 1;
    int w_ne = rx0 + rw - spx; if (w_ne < 1) w_ne = 1;
    int h_sw = ry0 + rh - spy; if (h_sw < 1) h_sw = 1;

    /* Four themed arcade wings scaled dynamically to room geometry */
    fill_grad_v565(B, rx0, ry0, w_nw, h_nw, rgb565(22, 62, 64),  rgb565(14, 42, 48));
    fill_grad_v565(B, spx, ry0, w_ne, h_nw, rgb565(42, 44, 72),  rgb565(28, 30, 52));
    fill_grad_v565(B, rx0, spy, w_nw, h_sw, rgb565(46, 22, 74),  rgb565(26, 14, 52));
    fill_grad_v565(B, spx, spy, w_ne, h_sw, rgb565(22, 20, 66),  rgb565(14, 14, 44));

    /* Center aisles */
    fill_rect565(B, spx - 3, ry0 + 2, 6, rh - 4, rgb565(44, 48, 82));
    fill_rect565(B, rx0 + 2, spy - 3, rw - 4, 6, rgb565(44, 48, 82));

    /* Every catalog game cabinet bay dot (works cleanly from 1 up to 64 games!) */
    int cw = (int)((float)CAB_W * sc + 0.5f);
    int ch = (int)((float)CAB_H * sc + 0.5f);
    if (cw < 4) cw = 4;
    if (ch < 4) ch = 4;
    for (int i = 0; i < L.ngames && i < LIB_MAX_GAMES; i++) {
        if (!L.rides[i].used) continue;
        int bx = rx0 + (int)((float)(L.rides[i].tx * PARK_TILE) * sc + 0.5f);
        int by = ry0 + (int)((float)(L.rides[i].ty * PARK_TILE) * sc + 0.5f);
        uint16_t rc = lib_has_update(&L.games[i]) ? C(P_GOLD)
                    : lib_is_installed(&L.games[i]) ? C(P_GREEN) : C(P_CREAM);
        fill_rect565(B, bx, by, cw, ch, C(P_INK));
        if (cw > 2 && ch > 2) fill_rect565(B, bx + 1, by + 1, cw - 2, ch - 2, rc);
    }

    /* Live remote players (up to 9!) */
    for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
        if (!L.park.peers[i].active) continue;
        int px = rx0 + (int)(L.park.peers[i].x * sc + 0.5f);
        int py = ry0 + (int)(L.park.peers[i].y * sc + 0.5f);
        fill_circle565(B, px, py, 2, L.park.peers[i].in_my_party ? C(P_PINK) : C(P_CYAN));
    }

    /* Local player pulsing crosshair */
    int lx = rx0 + (int)(L.px * sc + 0.5f);
    int ly = ry0 + (int)(L.py * sc + 0.5f);
    uint16_t lc = blink_fast() ? C(P_WHITE) : C(P_GOLD);
    fill_rect565(B, lx - 3, ly, 7, 1, lc);
    fill_rect565(B, lx, ly - 3, 1, 7, lc);

    draw_tiny_text565(B, "QUEST", mx + 5,   my + 4,   C(P_GREEN));
    draw_tiny_text565(B, "TURBO", mx + 122, my + 4,   C(P_GOLD));
    draw_tiny_text565(B, "NEON",  mx + 5,   my + 126, C(P_PINK));
    draw_tiny_text565(B, "CYBER", mx + 120, my + 126, C(P_CYAN));

    draw_btn565(B, 46,  174, 45, 22, C(P_GREEN_DK),  C(P_GREEN),      "LOBBY", C(P_WHITE));
    draw_btn565(B, 95,  174, 43, 22, C(P_PURPLE_DK), C(P_PINK),       "GAMES", C(P_WHITE));
    draw_btn565(B, 142, 174, 44, 22, C(P_PANEL),     C(P_PANEL_EDGE), "BACK",  C(P_WHITE));
}
