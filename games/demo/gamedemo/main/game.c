// GAME DEMO v2 — Core State Machine, Circular Safe Bounds, 1:1 Native 464p Touch & Persistence.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

uint16_t   gd_xa[LH], gd_xb[LH];
gd_state_t G;

#define EVQ_CAP 32
static game_ev_t s_evq[EVQ_CAP];
static volatile int s_ev_r, s_ev_w;

static const uint8_t BRIGHT_TBL[5] = {46, 98, 152, 208, 250};

const char *game_scene_name(demo_scene_t sc)
{
    static const char *const NAMES[SCENE_COUNT] = {
        "AURELIA 3D", "BLUE MARBLE", "TOURBILLON", "STUDIO ORBS"
    };
    return (sc >= 0 && sc < SCENE_COUNT) ? NAMES[sc] : "DEMO";
}

const char *game_mat_name(int mat_idx)
{
    static const char *const NAMES[R3D_MATCAP_COUNT] = {
        "CHROME", "24K GOLD", "ROSSO", "SAPPHIRE", "CARBON", "JADE"
    };
    return (mat_idx >= 0 && mat_idx < R3D_MATCAP_COUNT) ? NAMES[mat_idx] : "CHROME";
}

static void init_circle_bounds(void)
{
    for (int y = 0; y < LH; y++) {
        float dy = ((float)y + 0.5f) - (float)VIEW_CY;
        float r2 = (float)(VIEW_R * VIEW_R) - dy * dy;
        if (r2 <= 0.0f) {
            gd_xa[y] = LW;
            gd_xb[y] = 0;
        } else {
            float dx = sqrtf(r2);
            int x0 = (int)floorf((float)VIEW_CX - dx);
            int x1 = (int)ceilf((float)VIEW_CX + dx);
            if (x0 < 0) x0 = 0;
            if (x1 > LW) x1 = LW;
            gd_xa[y] = (uint16_t)x0;
            gd_xb[y] = (uint16_t)x1;
        }
    }
}

static void save_prefs(void)
{
    G.save.magic   = GD_SAVE_MAGIC;
    G.save.version = GD_SAVE_VER;
    G.save.scene   = (uint8_t)G.scene;
    plat_save(&G.save, sizeof(G.save));
}

static void switch_scene(demo_scene_t next)
{
    G.scene   = (demo_scene_t)((int)next % SCENE_COUNT);
    G.scene_t = 0.0f;
    G.trans_t = 1.0f;
    G.hint_t  = 4.2f;
    plat_sfx(SFX_SWITCH);
    save_prefs();
}

void game_init(void)
{
    memset(&G, 0, sizeof(G));
    s_ev_r = s_ev_w = 0;
    init_circle_bounds();

    gd_save_t ld;
    memset(&ld, 0, sizeof(ld));
    size_t got = plat_load(&ld, sizeof(ld));
    if (got == sizeof(ld) && ld.magic == GD_SAVE_MAGIC && ld.version == GD_SAVE_VER) {
        G.save = ld;
        if (G.save.scene >= SCENE_COUNT)           G.save.scene = SCENE_AURELIA;
        if (G.save.mat_aurelia >= R3D_MATCAP_COUNT) G.save.mat_aurelia = MC_GOLD;
        if (G.save.mat_car >= R3D_MATCAP_COUNT)     G.save.mat_car = MC_ROSSO;
        if (G.save.brightness < 1 || G.save.brightness > 5) G.save.brightness = 5;
    } else {
        G.save.magic       = GD_SAVE_MAGIC;
        G.save.version     = GD_SAVE_VER;
        G.save.scene       = SCENE_AURELIA;
        G.save.mat_aurelia = MC_GOLD;
        G.save.mat_car     = MC_GOLD;
        G.save.auto_tour   = 0;
        G.save.show_hud    = 1;
        G.save.brightness  = 5;
        G.save.sound_on    = 1;
    }
    G.scene  = (demo_scene_t)G.save.scene;
    G.ui     = UI_DEMO;
    G.hint_t = 4.2f;
    plat_audio_mode(G.save.sound_on ? 1 : 0);
    scenes_init();
}

void game_post(const game_ev_t *e)
{
    if (!e) return;
    int nxt = (s_ev_w + 1) & (EVQ_CAP - 1);
    if (nxt == s_ev_r) return;
    s_evq[s_ev_w] = *e;
    s_ev_w = nxt;
}

void game_post_simple(ev_type_t type, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)type, .a = (int16_t)a, .b = (int16_t)b};
    game_post(&e);
}

static void handle_menu_tap(float x, float y)
{
    if (x < 88.0f || x > 376.0f || y < 108.0f || y > 384.0f) {
        G.ui = UI_DEMO;
        plat_sfx(SFX_TAP);
        return;
    }
    int row = (int)((y - 110.0f) / 39.0f);
    if (row < 0 || row >= 7) {
        G.ui = UI_DEMO;
        plat_sfx(SFX_TAP);
        return;
    }
    switch (row) {
    case 0: switch_scene((demo_scene_t)((G.scene + 1) % SCENE_COUNT)); break;
    case 1: scenes_cycle_material(); save_prefs(); break;
    case 2: G.save.auto_tour ^= 1; save_prefs(); plat_sfx(SFX_TAP); break;
    case 3: G.save.show_hud  ^= 1; save_prefs(); plat_sfx(SFX_TAP); break;
    case 4: G.save.brightness = (uint8_t)((G.save.brightness % 5) + 1); save_prefs(); plat_sfx(SFX_TAP); break;
    case 5: G.save.sound_on  ^= 1; plat_audio_mode(G.save.sound_on); save_prefs(); plat_sfx(SFX_TAP); break;
    case 6: save_prefs(); plat_return_to_library(); break;
    }
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    (void)t;
    G.t       += dt;
    G.scene_t += dt;
    if (G.trans_t > 0.0f) G.trans_t = fmaxf(0.0f, G.trans_t - dt * 3.6f);
    if (G.hint_t  > 0.0f) G.hint_t  = fmaxf(0.0f, G.hint_t  - dt);
    if (m) G.mot = *m;

    while (s_ev_r != s_ev_w) {
        game_ev_t e = s_evq[s_ev_r];
        s_ev_r = (s_ev_r + 1) & (EVQ_CAP - 1);

        switch ((ev_type_t)e.type) {
        case EV_BOOT_DOWN:
            if (G.ui == UI_MENU) {
                G.ui = UI_DEMO;
                plat_sfx(SFX_TAP);
            } else {
                switch_scene((demo_scene_t)((G.scene + 1) % SCENE_COUNT));
            }
            break;
        case EV_PWR_TAP:
            G.ui = (G.ui == UI_DEMO) ? UI_MENU : UI_DEMO;
            plat_sfx(SFX_TAP);
            break;
        case EV_PWR_HOLD:
            save_prefs();
            plat_power_off();
            break;
        case EV_SET_SCENE:
            if (e.a >= 0 && e.a < SCENE_COUNT) switch_scene((demo_scene_t)e.a);
            break;
        case EV_SET_MAT:
            if (e.a >= 0 && e.a < R3D_MATCAP_COUNT) {
                if (G.scene == SCENE_AURELIA)     G.save.mat_aurelia = (uint8_t)e.a;
                else if (G.scene == SCENE_TOURB)  G.save.mat_car     = (uint8_t)e.a;
                save_prefs();
            }
            break;
        case EV_TOUCH_DOWN:
            G.touch_down = true;
            G.tx0 = G.tx = G.last_tx = e.x;
            G.ty0 = G.ty = G.last_ty = e.y;
            G.touch_dist = 0.0f;
            break;
        case EV_TOUCH_MOVE:
            if (G.touch_down) {
                float dx = e.x - G.last_tx;
                float dy = e.y - G.last_ty;
                G.touch_dist += fabsf(dx) + fabsf(dy);
                G.tx = G.last_tx = e.x;
                G.ty = G.last_ty = e.y;
                if (G.ui == UI_DEMO) scenes_on_drag(dx, dy);
            }
            break;
        case EV_TOUCH_UP:
            if (G.touch_down) {
                G.touch_down = false;
                if (G.ui == UI_MENU) {
                    handle_menu_tap(e.x, e.y);
                } else if (G.touch_dist < 26.0f) {
                    /* Bottom 4-world selector pill switches worlds directly on tap */
                    if (e.y >= 376.0f && e.x >= 130.0f && e.x <= 334.0f) {
                        int pick = (int)((e.x - 156.0f) / 38.0f);
                        if (pick < 0) pick = 0;
                        if (pick >= SCENE_COUNT) pick = SCENE_COUNT - 1;
                        if (pick != (int)G.scene) switch_scene((demo_scene_t)pick);
                        else switch_scene((demo_scene_t)((G.scene + 1) % SCENE_COUNT));
                    } else {
                        scenes_on_tap(e.x, e.y);
                        save_prefs();
                    }
                }
            }
            break;
        default:
            break;
        }
    }

    if (G.save.auto_tour && G.ui == UI_DEMO && G.scene_t >= 14.0f) {
        switch_scene((demo_scene_t)((G.scene + 1) % SCENE_COUNT));
    }

    scenes_tick(dt);
}

void game_frame_begin(void)
{
    scenes_frame_begin();
}

void game_draw_z(const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    scenes_draw_band(B, zbuf);
    if (G.ui == UI_MENU) draw_menu_band(B);
    else                 draw_hud_band(B);
}

int game_frame_ms(void)
{
    return 16; /* Uncapped up to 60 FPS native 464p! */
}

uint8_t game_brightness(void)
{
    int idx = (int)G.save.brightness - 1;
    if (idx < 0) idx = 0;
    if (idx > 4) idx = 4;
    return BRIGHT_TBL[idx];
}

void game_set_perf(float fps, float cpu_ms)
{
    G.fps    = fps;
    G.cpu_ms = cpu_ms;
}

void game_status(char *buf, int n)
{
    snprintf(buf, (size_t)n,
             "scene=%d(%s) ui=%d mat=%s/%s fps=%.1f cpu=%.1fms tris=%d hud=%u tour=%u bright=%u",
             (int)G.scene, game_scene_name(G.scene), (int)G.ui,
             game_mat_name(G.save.mat_aurelia), game_mat_name(G.save.mat_car),
             G.fps, G.cpu_ms, r3d_stat_tris(),
             G.save.show_hud, G.save.auto_tour, G.save.brightness);
}
