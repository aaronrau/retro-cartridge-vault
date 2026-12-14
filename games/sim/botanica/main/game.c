// BOTANICA 3D — Living Botanical Simulation, 6-Axis Gyroscope 3D Camera Fusion & Particle Physics.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "plat.h"

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
static portMUX_TYPE s_q_mux = portMUX_INITIALIZER_UNLOCKED;
#define Q_LOCK()   portENTER_CRITICAL(&s_q_mux)
#define Q_UNLOCK() portEXIT_CRITICAL(&s_q_mux)
#else
#define Q_LOCK()   ((void)0)
#define Q_UNLOCK() ((void)0)
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

botanica_t G;

/* Lock-free/critical-section event ring buffer */
#define EV_Q_CAP 32
static game_ev_t s_evq[EV_Q_CAP];
static volatile int s_q_head, s_q_tail;

/* Persistent flash save record (fits well inside 496-byte store slot) */
typedef struct {
    uint32_t     ver;
    uint8_t      species;
    uint8_t      studio;
    uint8_t      gyro_on;
    uint8_t      sound_mode;
    plant_slot_t slots[SPECIES_COUNT];
} save_rec_t;

#define SAVE_VER 1u

static uint32_t s_rng = 0x5EED1234u;
static inline float randf(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return (float)((s_rng >> 8) & 0xFFFFu) * (1.0f / 65536.0f);
}

static inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline plant_slot_t *cur_slot(void)
{
    return &G.slots[G.species % SPECIES_COUNT];
}

void hud_action_btn_pos(int idx, float *cx, float *cy, float *rad)
{
    /* 4 frosted-glass action buttons hugging the lower circular bezel inside safe radius */
    static const float ANG_DEG[4] = {129.0f, 103.0f, 77.0f, 51.0f};
    float a = ANG_DEG[idx & 3] * (float)(M_PI / 180.0);
    *cx  = (float)VIEW_CX + cosf(a) * 166.0f;
    *cy  = (float)VIEW_CY + sinf(a) * 166.0f;
    *rad = 26.0f;
}

static void show_toast(const char *msg)
{
    snprintf(G.toast, sizeof(G.toast), "%s", msg);
    G.toast_t = 2.4f;
}

static void save_now(void)
{
    save_rec_t r = {
        .ver = SAVE_VER,
        .species = G.species,
        .studio = G.studio,
        .gyro_on = G.gyro_on,
        .sound_mode = G.sound_mode,
    };
    memcpy(r.slots, G.slots, sizeof(r.slots));
    plat_save(&r, sizeof(r));
    G.dirty = false;
    G.save_cd = 6.0f;
}

static void init_default_slot(plant_slot_t *sl, int idx)
{
    sl->growth     = (idx == 0) ? 0.14f : 0.08f;
    sl->water      = 0.52f;
    sl->light      = 0.65f;
    sl->nutrients  = 0.55f;
    sl->humidity   = 0.58f;
    sl->pot        = (uint8_t)(idx % POT_COUNT);
    sl->blooms     = 0;
    sl->wither_idx = -1;
}

/* ---------------- 3D Particle Spawners ---------------- */

static sim_part_t *alloc_part(void)
{
    for (int i = 0; i < MAX_SIM_PARTS; i++) {
        if (!G.parts[i].active) return &G.parts[i];
    }
    /* Recycle oldest */
    int oldest = 0;
    for (int i = 1; i < MAX_SIM_PARTS; i++) {
        if (G.parts[i].age > G.parts[oldest].age) oldest = i;
    }
    return &G.parts[oldest];
}

static void spawn_water_drop(void)
{
    sim_part_t *p = alloc_part();
    float ang = G.cam_yaw + G.gyro_yaw_off + 0.55f;
    float sx = cosf(ang) * 1.15f;
    float sz = sinf(ang) * 1.15f;
    float sy = 2.15f + G.vis_growth * 0.85f;
    p->active = true;
    p->kind   = PART_WATER;
    p->pos    = (vec3_t){sx + (randf() - 0.5f) * 0.10f, sy, sz + (randf() - 0.5f) * 0.10f};
    /* Arc gracefully from upper-right spout right into the soil & center leaves! */
    float tx = (randf() - 0.5f) * 0.62f;
    float tz = (randf() - 0.5f) * 0.62f;
    p->vel    = (vec3_t){(tx - sx) * 1.75f, -0.35f - randf() * 0.45f, (tz - sz) * 1.75f};
    p->age    = 0.0f;
    p->life   = 0.85f + randf() * 0.25f;
    p->rad    = 0.040f + randf() * 0.018f;
    p->r = 120; p->g = 224; p->b = 255; p->alpha = 225;
}

static void spawn_splash_ring(vec3_t pos)
{
    sim_part_t *p = alloc_part();
    p->active = true;
    p->kind   = PART_RING;
    p->pos    = (vec3_t){pos.x, 0.99f, pos.z};
    p->vel    = (vec3_t){0, 0, 0};
    p->age    = 0.0f;
    p->life   = 0.42f;
    p->rad    = 0.04f;
    p->r = 195; p->g = 242; p->b = 255; p->alpha = 185;
}

static void spawn_mist_puff(void)
{
    sim_part_t *p = alloc_part();
    float a = randf() * (float)(2.0 * M_PI);
    float r = 0.25f + randf() * 0.78f;
    p->active = true;
    p->kind   = PART_MIST;
    p->pos    = (vec3_t){cosf(a) * r, 1.10f + randf() * (0.70f + G.vis_growth * 1.10f), sinf(a) * r};
    p->vel    = (vec3_t){cosf(a) * 0.18f, 0.24f + randf() * 0.22f, sinf(a) * 0.18f};
    p->age    = 0.0f;
    p->life   = 0.85f + randf() * 0.45f;
    p->rad    = 0.075f + randf() * 0.055f;
    p->r = 216; p->g = 248; p->b = 255; p->alpha = 135;
}

static void spawn_nutrient_burst(void)
{
    for (int i = 0; i < 16; i++) {
        sim_part_t *p = alloc_part();
        float a = (float)i * (float)(2.0 * M_PI / 16.0) + randf() * 0.2f;
        float r = 0.12f + randf() * 0.42f;
        p->active = true;
        p->kind   = PART_NUTRIENT;
        p->pos    = (vec3_t){cosf(a) * r, 1.04f + randf() * 0.20f, sinf(a) * r};
        p->vel    = (vec3_t){cosf(a) * 0.12f, 0.55f + randf() * 0.65f, sinf(a) * 0.12f};
        p->age    = 0.0f;
        p->life   = 0.95f + randf() * 0.45f;
        p->rad    = 0.045f + randf() * 0.025f;
        if (i & 1) { p->r = 120; p->g = 255; p->b = 165; }
        else       { p->r = 255; p->g = 224; p->b = 110; }
        p->alpha = 230;
    }
}

static void spawn_sun_motes(int count)
{
    for (int i = 0; i < count; i++) {
        sim_part_t *p = alloc_part();
        float a = randf() * (float)(2.0 * M_PI);
        float r = 0.15f + randf() * 1.15f;
        p->active = true;
        p->kind   = PART_POLLEN;
        p->pos    = (vec3_t){cosf(a) * r, 0.95f + randf() * 2.1f, sinf(a) * r};
        p->vel    = (vec3_t){(randf() - 0.5f) * 0.14f, 0.16f + randf() * 0.24f, (randf() - 0.5f) * 0.14f};
        p->age    = 0.0f;
        p->life   = 1.4f + randf() * 1.0f;
        p->rad    = 0.038f + randf() * 0.028f;
        p->r = 255; p->g = 236; p->b = 152; p->alpha = 205;
    }
}

static void spawn_sakura_petal(void)
{
    sim_part_t *p = alloc_part();
    float a = randf() * (float)(2.0 * M_PI);
    float r = 0.20f + randf() * 0.72f;
    p->active = true;
    p->kind   = PART_SAKURA;
    p->pos    = (vec3_t){cosf(a) * r, 2.05f + randf() * 0.65f, sinf(a) * r};
    p->vel    = (vec3_t){0.18f + (randf() - 0.5f) * 0.20f, -0.32f - randf() * 0.16f, (randf() - 0.5f) * 0.22f};
    p->age    = 0.0f;
    p->life   = 2.6f + randf() * 1.0f;
    p->rad    = 0.048f + randf() * 0.018f;
    p->r = 255; p->g = 202; p->b = 218; p->alpha = 225;
}

/* ---------------- Botanical Care Actions ---------------- */

static void apply_growth_impulse(plant_slot_t *sl, float amount)
{
    /* Balanced care synergy boosts growth noticeably so player sees living organic progress! */
    float balance = 0.55f + 0.65f * fminf(sl->water, fminf(sl->light, sl->nutrients));
    int prev_st = botany_stage_index(sl->growth);
    sl->growth = clampf(sl->growth + amount * balance, 0.0f, 1.0f);
    int new_st = botany_stage_index(sl->growth);
    if (new_st > prev_st) {
        plat_sfx(SFX_STAGE_UP);
        spawn_sun_motes(18);
        G.bounce_v += 3.2f;
        if (new_st == 5) {
            sl->blooms++;
            show_toast("FULL BLOOM!");
        } else {
            char msg[40];
            snprintf(msg, sizeof(msg), "%s STAGE!", botany_stage_name(sl->growth));
            show_toast(msg);
        }
    }
    G.dirty = true;
}

static void action_water(void)
{
    plant_slot_t *sl = cur_slot();
    G.btn_flash[0] = 1.0f;
    G.pour_timer = 0.85f;
    G.bounce_v += 2.2f;
    plat_sfx(SFX_WATER);

    if (sl->water >= 0.96f) {
        sl->water = 1.0f;
        show_toast("SOIL HYDRATED");
    } else {
        sl->water = clampf(sl->water + 0.28f, 0.0f, 1.0f);
        sl->humidity = clampf(sl->humidity + 0.08f, 0.0f, 1.0f);
        apply_growth_impulse(sl, 0.055f);
        if (G.toast_t <= 0.1f) show_toast("WATERED +");
    }
    for (int i = 0; i < 6; i++) spawn_water_drop();
    G.dirty = true;
}

static void action_sun(void)
{
    plant_slot_t *sl = cur_slot();
    G.btn_flash[1] = 1.0f;
    G.studio = (uint8_t)((G.studio + 1) % STUDIO_COUNT);
    G.sun_beam = 1.0f;
    plat_sfx(SFX_SUN);
    spawn_sun_motes(14);

    sl->light = clampf(sl->light + 0.30f, 0.0f, 1.0f);
    apply_growth_impulse(sl, 0.048f);

    static const char *const LNAME[STUDIO_COUNT] = {
        "MORNING SUN", "GOLDEN HOUR", "ZEN STUDIO", "GROW LAMP"
    };
    if (G.toast_t <= 0.1f) show_toast(LNAME[G.studio]);
    G.dirty = true;
}

static void action_feed(void)
{
    plant_slot_t *sl = cur_slot();
    G.btn_flash[2] = 1.0f;
    G.feed_timer = 1.0f;
    G.bounce_v += 2.6f;
    plat_sfx(SFX_FEED);
    spawn_nutrient_burst();

    sl->nutrients = clampf(sl->nutrients + 0.34f, 0.0f, 1.0f);
    apply_growth_impulse(sl, 0.070f);
    if (G.toast_t <= 0.1f) show_toast("NUTRIENTS +");
    G.dirty = true;
}

static void action_mist_or_prune(void)
{
    plant_slot_t *sl = cur_slot();
    G.btn_flash[3] = 1.0f;

    if (sl->wither_idx >= 0) {
        /* Prune yellowed leaf for a healthy growth surge! */
        sl->wither_idx = -1;
        plat_sfx(SFX_PRUNE);
        spawn_nutrient_burst();
        G.bounce_v += 3.0f;
        apply_growth_impulse(sl, 0.085f);
        show_toast("PRUNED! +XP");
    } else if (sl->growth >= 0.99f) {
        /* Admire / Pollen Bloom Burst at 100% Full Bloom */
        plat_sfx(SFX_STAGE_UP);
        spawn_sun_motes(20);
        if (G.species == SPECIES_SAKURA) {
            for (int i = 0; i < 10; i++) spawn_sakura_petal();
        }
        sl->humidity = 1.0f;
        G.mist_timer = 0.7f;
        G.bounce_v += 2.8f;
        show_toast("BLOOM MIST!");
    } else {
        /* Refreshing fine morning mist cloud + dew beads */
        G.mist_timer = 0.95f;
        plat_sfx(SFX_MIST);
        for (int i = 0; i < 8; i++) spawn_mist_puff();
        sl->humidity = clampf(sl->humidity + 0.32f, 0.0f, 1.0f);
        sl->water    = clampf(sl->water + 0.08f, 0.0f, 1.0f);
        apply_growth_impulse(sl, 0.042f);
        if (G.toast_t <= 0.1f) show_toast("MIST +DEW");
    }
    G.dirty = true;
}

/* ---------------- Lifecycle & Event Handling ---------------- */

void game_init(void)
{
    e3d_init();
    memset(&G, 0, sizeof(G));
    G.scr        = SCR_TITLE;
    G.species    = SPECIES_MONSTERA;
    G.studio     = STUDIO_MORNING;
    G.gyro_on    = 1;
    G.sound_mode = 2;
    G.cam_yaw    = 0.38f;
    G.cam_pitch  = 0.36f;
    G.save_cd    = 5.0f;

    for (int i = 0; i < SPECIES_COUNT; i++) init_default_slot(&G.slots[i], i);

    save_rec_t rec = {0};
    if (plat_load(&rec, sizeof(rec)) == sizeof(rec) && rec.ver == SAVE_VER) {
        G.species    = rec.species % SPECIES_COUNT;
        G.studio     = rec.studio % STUDIO_COUNT;
        G.gyro_on    = rec.gyro_on ? 1 : 0;
        G.sound_mode = rec.sound_mode <= 2 ? rec.sound_mode : 2;
        memcpy(G.slots, rec.slots, sizeof(G.slots));
        for (int i = 0; i < SPECIES_COUNT; i++) {
            G.slots[i].growth    = clampf(G.slots[i].growth, 0.0f, 1.0f);
            G.slots[i].water     = clampf(G.slots[i].water, 0.0f, 1.0f);
            G.slots[i].light     = clampf(G.slots[i].light, 0.0f, 1.0f);
            G.slots[i].nutrients = clampf(G.slots[i].nutrients, 0.0f, 1.0f);
            G.slots[i].humidity  = clampf(G.slots[i].humidity, 0.0f, 1.0f);
            G.slots[i].pot       = G.slots[i].pot % POT_COUNT;
        }
    }

    G.vis_growth = cur_slot()->growth;
    G.soil_wet   = cur_slot()->water;
    G.last_stage = botany_stage_index(cur_slot()->growth);
    plat_set_sound_mode(G.sound_mode);
}

void game_post(const game_ev_t *ev)
{
    Q_LOCK();
    int nxt = (s_q_head + 1) & (EV_Q_CAP - 1);
    if (nxt != s_q_tail) {
        s_evq[s_q_head] = *ev;
        s_q_head = nxt;
    }
    Q_UNLOCK();
}

void game_post_simple(ev_type_t type, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)type, .a = (int16_t)a, .b = (int16_t)b};
    game_post(&e);
}

static bool pop_ev(game_ev_t *out)
{
    bool ok = false;
    Q_LOCK();
    if (s_q_tail != s_q_head) {
        *out = s_evq[s_q_tail];
        s_q_tail = (s_q_tail + 1) & (EV_Q_CAP - 1);
        ok = true;
    }
    Q_UNLOCK();
    return ok;
}

static void handle_menu_tap(float x, float y)
{
    /* Outside frosted menu card -> resume */
    if (x < 64.0f || x > 400.0f || y < 56.0f || y > 410.0f) {
        plat_sfx(SFX_TAP);
        G.scr = SCR_PLAY;
        return;
    }

    /* 6 big finger-friendly rows inside card (y = 100 .. 340, 40 px per row) + Resume pill (344..400) */
    if (y >= 344.0f) {
        plat_sfx(SFX_TAP);
        G.scr = SCR_PLAY;
        return;
    }
    if (y < 98.0f) return;
    int row = (int)((y - 98.0f) / 40.0f);
    plant_slot_t *sl = cur_slot();
    switch (row) {
    case 0: /* Species */
        G.species = (uint8_t)((G.species + 1) % SPECIES_COUNT);
        G.vis_growth = cur_slot()->growth;
        G.soil_wet   = cur_slot()->water;
        G.bounce_v  += 2.0f;
        plat_sfx(SFX_TAP);
        G.dirty = true;
        break;
    case 1: /* Planter */
        sl->pot = (uint8_t)((sl->pot + 1) % POT_COUNT);
        plat_sfx(SFX_TAP);
        G.dirty = true;
        break;
    case 2: /* Studio Lighting */
        G.studio = (uint8_t)((G.studio + 1) % STUDIO_COUNT);
        G.sun_beam = 0.85f;
        plat_sfx(SFX_SUN);
        G.dirty = true;
        break;
    case 3: /* Gyro Tilt Orbit toggle + recenter */
        G.gyro_on = G.gyro_on ? 0 : 1;
        G.gyro_cal_ok = false;
        G.gyro_yaw_off = 0.0f;
        G.gyro_pitch_off = 0.0f;
        plat_sfx(SFX_TAP);
        G.dirty = true;
        break;
    case 4: /* Replant current species to Seed 0% */
        init_default_slot(sl, G.species);
        sl->growth = 0.03f;
        G.vis_growth = sl->growth;
        G.soil_wet   = sl->water;
        plat_sfx(SFX_PRUNE);
        show_toast("FRESH SEED PLANTED");
        G.dirty = true;
        G.scr = SCR_PLAY;
        break;
    case 5: /* Return to Library OS */
        save_now();
        plat_return_to_library();
        break;
    default:
        break;
    }
}

static void handle_event(const game_ev_t *e)
{
    if (e->type == EV_PWR_HOLD) {
        save_now();
        plat_power_off();
        return;
    }
    if (e->type == EV_PWR_TAP || e->type == EV_BOOT_DOWN) {
        plat_sfx(SFX_TAP);
        if (G.scr == SCR_TITLE) G.scr = SCR_PLAY;
        else if (G.scr == SCR_PLAY) G.scr = SCR_MENU;
        else G.scr = SCR_PLAY;
        return;
    }
    if (e->type == EV_SET) {
        plant_slot_t *sl = cur_slot();
        switch (e->a) {
        case SET_SPECIES: G.species = (uint8_t)(e->b % SPECIES_COUNT); G.vis_growth = cur_slot()->growth; G.soil_wet = cur_slot()->water; break;
        case SET_POT:     sl->pot   = (uint8_t)(e->b % POT_COUNT); break;
        case SET_STUDIO:  G.studio  = (uint8_t)(e->b % STUDIO_COUNT); break;
        case SET_GROWTH:  sl->growth = clampf(e->b / 100.0f, 0.0f, 1.0f); G.vis_growth = sl->growth; break;
        case SET_WATER:   sl->water  = clampf(e->b / 100.0f, 0.0f, 1.0f); G.soil_wet = sl->water; break;
        case SET_YAW:     G.cam_yaw  = e->b * (float)(M_PI / 180.0); break;
        case SET_PITCH:   G.cam_pitch = clampf(e->b * (float)(M_PI / 180.0), 0.18f, 1.12f); break;
        case SET_GYRO:    G.gyro_on = e->b ? 1 : 0; break;
        case SET_SOUND:   G.sound_mode = (uint8_t)(e->b > 2 ? 2 : (e->b < 0 ? 0 : e->b)); plat_set_sound_mode(G.sound_mode); break;
        case SET_ACTION:
            if (e->b == 0) { G.scr = SCR_PLAY; action_water(); }
            else if (e->b == 1) { G.scr = SCR_PLAY; action_sun(); }
            else if (e->b == 2) { G.scr = SCR_PLAY; action_feed(); }
            else if (e->b == 3) { G.scr = SCR_PLAY; action_mist_or_prune(); }
            else if (e->b == 4) G.scr = SCR_MENU;
            else if (e->b == 5) G.scr = SCR_PLAY;
            break;
        default: break;
        }
        return;
    }

    if (e->type == EV_TOUCH_DOWN) {
        G.touching = true;
        G.dragging = false;
        G.t_down_x = G.t_last_x = e->x;
        G.t_down_y = G.t_last_y = e->y;
        G.t_down_time = G.time;
    } else if (e->type == EV_TOUCH_MOVE && G.touching) {
        float dx = e->x - G.t_last_x;
        float dy = e->y - G.t_last_y;
        float dist = hypotf(e->x - G.t_down_x, e->y - G.t_down_y);
        if (dist > 10.0f) G.dragging = true;
        if (G.dragging && G.scr != SCR_MENU) {
            /* Touch drag orbits 3D plant smoothly 360 deg + adjusts elevation pitch */
            G.cam_yaw   -= dx * 0.0115f;
            G.cam_pitch  = clampf(G.cam_pitch + dy * 0.0085f, 0.18f, 1.10f);
            G.sway_vx   += clampf(-dx * 0.08f, -1.8f, 1.8f);
        }
        G.t_last_x = e->x;
        G.t_last_y = e->y;
    } else if (e->type == EV_TOUCH_UP && G.touching) {
        G.touching = false;
        if (G.dragging) { G.dragging = false; return; }
        float x = e->x, y = e->y;

        if (G.scr == SCR_TITLE) {
            plat_sfx(SFX_TAP);
            G.scr = SCR_PLAY;
            G.bounce_v += 2.0f;
            return;
        }
        if (G.scr == SCR_MENU) {
            handle_menu_tap(x, y);
            return;
        }

        /* SCR_PLAY: check top glass badge -> open Botanical Studio menu */
        if (y < 84.0f && x > 88.0f && x < 376.0f) {
            plat_sfx(SFX_TAP);
            G.scr = SCR_MENU;
            return;
        }

        /* Check 4 circular bottom action buttons */
        for (int i = 0; i < 4; i++) {
            float bx, by, br;
            hud_action_btn_pos(i, &bx, &by, &br);
            if (hypotf(x - bx, y - by) <= br + 12.0f) {
                if (i == 0) action_water();
                else if (i == 1) action_sun();
                else if (i == 2) action_feed();
                else action_mist_or_prune();
                return;
            }
        }

        /* Direct tap on the 3D potted plant -> Water directly! */
        action_water();
    }
}

void game_tick(float now_s, float dt, const game_motion_t *m)
{
    (void)now_s;
    if (dt < 0.001f) dt = 0.001f;
    if (dt > 0.08f)  dt = 0.08f;
    G.time += dt;

    game_ev_t ev;
    while (pop_ev(&ev)) handle_event(&ev);

    plant_slot_t *sl = cur_slot();

    /* 1. Gentle continuous organic living simulation */
    if (G.scr == SCR_TITLE) {
        /* Hero slow studio turntable showcase on title screen */
        G.cam_yaw += dt * 0.34f;
    } else if (G.scr == SCR_PLAY) {
        /* Gentle realistic resource evaporation & continuous thriving growth */
        float evap = (G.studio == STUDIO_GOLDEN ? 0.0024f : 0.0018f);
        sl->water     = clampf(sl->water     - evap * dt, 0.0f, 1.0f);
        sl->light     = clampf(sl->light     - 0.0011f * dt, 0.15f, 1.0f);
        sl->nutrients = clampf(sl->nutrients - 0.0010f * dt, 0.08f, 1.0f);
        sl->humidity  = clampf(sl->humidity  - 0.0022f * dt, 0.0f, 1.0f);

        /* Living passive growth whenever hydrated & lit */
        if (sl->water > 0.25f && sl->light > 0.25f && sl->growth < 1.0f) {
            float rate = 0.0028f * (0.4f + 0.6f * sl->water) * (0.5f + 0.5f * sl->nutrients);
            apply_growth_impulse(sl, rate * dt);
        }

        /* Occasional dry leaf tip appears if water dips low, giving a fun Prune opportunity */
        if (sl->water < 0.22f && sl->growth > 0.35f && sl->wither_idx < 0) {
            sl->wither_idx = 2;
        }
    }

    /* Smooth visual easing for organic growth & wet-soil transition */
    G.vis_growth += (sl->growth - G.vis_growth) * fminf(1.0f, dt * 3.2f);
    G.soil_wet   += (sl->water  - G.soil_wet)   * fminf(1.0f, dt * 2.5f);
    if (G.sun_beam > 0.0f)  G.sun_beam  = fmaxf(0.0f, G.sun_beam  - dt * 0.48f);
    if (G.feed_timer > 0.0f) G.feed_timer = fmaxf(0.0f, G.feed_timer - dt);
    if (G.toast_t > 0.0f)   G.toast_t   = fmaxf(0.0f, G.toast_t   - dt);
    for (int i = 0; i < 4; i++) {
        if (G.btn_flash[i] > 0.0f) G.btn_flash[i] = fmaxf(0.0f, G.btn_flash[i] - dt * 2.4f);
    }

    /* 2. Active watering stream & mist emitters */
    if (G.pour_timer > 0.0f) {
        G.pour_timer -= dt;
        G.pour_emit_acc += dt * 32.0f;
        while (G.pour_emit_acc >= 1.0f) {
            G.pour_emit_acc -= 1.0f;
            spawn_water_drop();
        }
    }
    if (G.mist_timer > 0.0f) {
        G.mist_timer -= dt;
        G.mist_emit_acc += dt * 28.0f;
        while (G.mist_emit_acc >= 1.0f) {
            G.mist_emit_acc -= 1.0f;
            spawn_mist_puff();
        }
    }
    /* Gentle ambient sunlit dust motes & drifting Sakura petals in bloom */
    if (randf() < dt * (G.sun_beam > 0.1f ? 5.5f : 1.4f)) {
        spawn_sun_motes(1);
    }
    if (G.species == SPECIES_SAKURA && G.vis_growth > 0.78f && randf() < dt * 2.4f) {
        spawn_sakura_petal();
    }

    /* 3. 6-Axis QMI8658 Gyroscope + Accelerometer 3D Orbit & Tilt Physics! */
    G.gyro_live = (m && m->valid);
    if (G.gyro_on && m && m->valid && G.scr != SCR_MENU) {
        if (!G.gyro_cal_ok) {
            G.gyro_ref_gx = m->gx;
            G.gyro_ref_gy = m->gy;
            G.prev_gx     = m->gx;
            G.prev_gy     = m->gy;
            G.gyro_cal_ok = true;
        }
        /* Very slow drift adaptation toward natural hand posture so tilting feels effortless */
        G.gyro_ref_gx += (m->gx - G.gyro_ref_gx) * fminf(1.0f, dt * 0.12f);
        G.gyro_ref_gy += (m->gy - G.gyro_ref_gy) * fminf(1.0f, dt * 0.12f);

        float dgx = clampf(m->gx - G.gyro_ref_gx, -0.85f, 0.85f);
        float dgy = clampf(m->gy - G.gyro_ref_gy, -0.85f, 0.85f);

        /* Tilt left/right smoothly orbits azimuth up to +-72 deg; tilt fwd/back pitches elevation! */
        float want_yaw_off   = dgx * 1.45f;
        float want_pitch_off = dgy * 0.78f;

        /* Gyro velocity predictive boost makes 3D tilt feel instantaneously crisp with zero lag! */
        G.gyro_yaw_off   += (want_yaw_off   - G.gyro_yaw_off)   * fminf(1.0f, dt * 7.5f) - m->wy * dt * 0.45f;
        G.gyro_pitch_off += (want_pitch_off - G.gyro_pitch_off) * fminf(1.0f, dt * 7.5f) + m->wx * dt * 0.35f;
        G.gyro_yaw_off    = clampf(G.gyro_yaw_off,   -1.35f, 1.35f);
        G.gyro_pitch_off  = clampf(G.gyro_pitch_off, -0.35f, 0.65f);

        /* Twisting wrist smoothly rotates continuous 360-degree turntable azimuth! */
        if (fabsf(m->wz) > 0.18f) {
            G.cam_yaw -= m->wz * dt * 0.95f;
        }

        /* Living foliage spring inertia reacts physically when you tilt or shake the watch! */
        float ax = (m->gx - G.prev_gx) / dt;
        float ay = (m->gy - G.prev_gy) / dt;
        G.sway_vx += clampf(-ax * 0.07f, -2.5f, 2.5f);
        G.sway_vz += clampf( ay * 0.07f, -2.5f, 2.5f);
        G.prev_gx = m->gx;
        G.prev_gy = m->gy;
    } else {
        G.gyro_yaw_off   += (0.0f - G.gyro_yaw_off)   * fminf(1.0f, dt * 4.0f);
        G.gyro_pitch_off += (0.0f - G.gyro_pitch_off) * fminf(1.0f, dt * 4.0f);
    }

    /* 4. Damped harmonic spring physics for stems, leaves & watering pop */
    const float k_spring = 26.0f, k_damp = 4.6f;
    G.sway_vx += (-k_spring * G.sway_x - k_damp * G.sway_vx) * dt;
    G.sway_vz += (-k_spring * G.sway_z - k_damp * G.sway_vz) * dt;
    G.sway_x   = clampf(G.sway_x + G.sway_vx * dt, -0.55f, 0.55f);
    G.sway_z   = clampf(G.sway_z + G.sway_vz * dt, -0.55f, 0.55f);

    G.bounce_v += (-42.0f * G.bounce - 6.8f * G.bounce_v) * dt;
    G.bounce    = clampf(G.bounce + G.bounce_v * dt, -0.30f, 0.45f);

    /* 5. Update 3D particles */
    for (int i = 0; i < MAX_SIM_PARTS; i++) {
        sim_part_t *p = &G.parts[i];
        if (!p->active) continue;
        p->age += dt;
        if (p->age >= p->life) { p->active = false; continue; }

        if (p->kind == PART_WATER) {
            p->vel.y -= 5.4f * dt;
            p->pos.x += p->vel.x * dt;
            p->pos.y += p->vel.y * dt;
            p->pos.z += p->vel.z * dt;
            if (p->pos.y <= 0.98f) {
                float r2 = p->pos.x * p->pos.x + p->pos.z * p->pos.z;
                if (r2 < 0.42f) {
                    spawn_splash_ring(p->pos);
                    G.sway_vx += (randf() - 0.5f) * 0.25f;
                }
                p->active = false;
            }
        } else if (p->kind == PART_RING) {
            p->rad += dt * 0.52f;
        } else if (p->kind == PART_SAKURA) {
            p->pos.x += (p->vel.x + sinf(G.time * 2.5f + i) * 0.22f) * dt;
            p->pos.y += p->vel.y * dt;
            p->pos.z += (p->vel.z + cosf(G.time * 2.1f + i) * 0.18f) * dt;
            if (p->pos.y < 0.04f) p->active = false;
        } else {
            p->pos.x += p->vel.x * dt;
            p->pos.y += p->vel.y * dt;
            p->pos.z += p->vel.z * dt;
            p->vel.x *= (1.0f - dt * 1.4f);
            p->vel.z *= (1.0f - dt * 1.4f);
            if (p->kind == PART_MIST) p->rad += dt * 0.08f;
        }
    }

    /* 6. Periodic auto-save */
    if (G.dirty) {
        G.save_cd -= dt;
        if (G.save_cd <= 0.0f) save_now();
    }
}

void game_frame_begin(void)
{
    const plant_slot_t *sl = cur_slot();
    float yaw   = G.cam_yaw + G.gyro_yaw_off;
    float pitch = clampf(G.cam_pitch + G.gyro_pitch_off, 0.16f, 1.15f);

    /* Dynamic portrait studio framing that adapts gracefully from Seed -> Full Bloom! */
    float g_eased = G.vis_growth;
    float target_y = 0.86f + 0.62f * g_eased;
    float cam_dist = 4.05f + 1.48f * g_eased;
    if (G.species == SPECIES_SUNFLOWER) {
        target_y += 0.10f * g_eased;
        cam_dist += 0.28f * g_eased;
    }

    vec3_t target = {0.0f, target_y, 0.0f};
    vec3_t cam_pos = {
        cosf(pitch) * sinf(yaw) * cam_dist,
        target.y + sinf(pitch) * cam_dist,
        cosf(pitch) * cosf(yaw) * cam_dist,
    };

    /* Configure 3-point studio PBR lighting per theme (sun shifts slightly with gyro tilt!) */
    e3d_env_t env = {0};
    env.soil_wet  = G.soil_wet;
    env.sun_beam  = G.sun_beam;
    env.time      = G.time;
    env.studio    = (e3d_studio_t)(G.studio % STUDIO_COUNT);
    env.cam_yaw   = yaw;
    env.cam_pitch = pitch;

    float sun_ang = 0.62f + G.gyro_yaw_off * 0.18f;
    if (env.studio == STUDIO_MORNING) {
        env.key_dir = (vec3_t){cosf(sun_ang) * 0.68f, 0.78f, sinf(sun_ang) * 0.58f};
        env.key_r = 1.14f; env.key_g = 1.09f; env.key_b = 0.96f;
        env.sky_r = 0.42f; env.sky_g = 0.49f; env.sky_b = 0.54f;
        env.gnd_r = 0.26f; env.gnd_g = 0.21f; env.gnd_b = 0.16f;
        env.rim_r = 0.58f; env.rim_g = 0.64f; env.rim_b = 0.58f;
    } else if (env.studio == STUDIO_GOLDEN) {
        env.key_dir = (vec3_t){cosf(sun_ang + 0.4f) * 0.85f, 0.46f, sinf(sun_ang + 0.4f) * 0.48f};
        env.key_r = 1.28f; env.key_g = 0.92f; env.key_b = 0.64f;
        env.sky_r = 0.34f; env.sky_g = 0.35f; env.sky_b = 0.48f;
        env.gnd_r = 0.28f; env.gnd_g = 0.19f; env.gnd_b = 0.14f;
        env.rim_r = 0.84f; env.rim_g = 0.56f; env.rim_b = 0.36f;
    } else if (env.studio == STUDIO_ZEN) {
        env.key_dir = (vec3_t){0.42f, 0.86f, 0.45f};
        env.key_r = 1.05f; env.key_g = 1.08f; env.key_b = 1.10f;
        env.sky_r = 0.48f; env.sky_g = 0.54f; env.sky_b = 0.60f;
        env.gnd_r = 0.28f; env.gnd_g = 0.28f; env.gnd_b = 0.27f;
        env.rim_r = 0.54f; env.rim_g = 0.62f; env.rim_b = 0.68f;
    } else {
        /* Evening Botanical Grow Lamp */
        env.key_dir = (vec3_t){0.18f, 0.94f, 0.30f};
        env.key_r = 1.22f; env.key_g = 0.96f; env.key_b = 1.14f;
        env.sky_r = 0.22f; env.sky_g = 0.20f; env.sky_b = 0.34f;
        env.gnd_r = 0.14f; env.gnd_g = 0.12f; env.gnd_b = 0.12f;
        env.rim_r = 0.72f; env.rim_g = 0.52f; env.rim_b = 0.80f;
    }
    /* Normalize key_dir */
    float kl = sqrtf(env.key_dir.x * env.key_dir.x + env.key_dir.y * env.key_dir.y + env.key_dir.z * env.key_dir.z) + 1e-6f;
    env.key_dir.x /= kl; env.key_dir.y /= kl; env.key_dir.z /= kl;
    env.pot_radius = 0.66f;

    e3d_begin_frame(cam_pos, target, 452.0f, &env);

    /* Emit 3D designer pot, soil, pebbles, stems, sculpted leaves, blossoms & dew beads */
    botany_state_t bs = {
        .species    = (plant_species_t)(G.species % SPECIES_COUNT),
        .pot        = (plant_pot_t)(sl->pot % POT_COUNT),
        .growth     = G.vis_growth,
        .hydration  = sl->water,
        .vitality   = 0.5f * (sl->light + sl->nutrients),
        .dew        = sl->humidity,
        .sway_x     = G.sway_x,
        .sway_z     = G.sway_z,
        .bounce     = G.bounce,
        .time       = G.time,
        .wither_idx = sl->wither_idx,
    };
    float pot_r = 0.65f;
    botany_emit_scene(&bs, &pot_r, &G.crown_pos);

    /* Submit dynamic 3D particles (water stream, splashes, mist, golden motes, sakura petals) */
    for (int i = 0; i < MAX_SIM_PARTS; i++) {
        const sim_part_t *p = &G.parts[i];
        if (!p->active) continue;
        float fade = 1.0f - (p->age / p->life);
        if (p->kind == PART_MIST || p->kind == PART_POLLEN) {
            float fin = clampf(p->age * 4.0f, 0.0f, 1.0f);
            fade *= fin;
        }
        uint8_t a = (uint8_t)clampf((float)p->alpha * fade, 0.0f, 255.0f);
        if (a < 4) continue;
        e3d_submit_particle(p->pos, p->rad, (e3d_part_kind_t)p->kind,
                            p->r, p->g, p->b, a, 0.0f, 0.0f);
    }

    e3d_finish_scene();
}

void game_draw_z(const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    e3d_render_band(B, zbuf);
    draw_hud_band(B);
}

int game_frame_ms(void) { return 30; }
int game_brightness(void) { return 235; }

void game_sound(game_sound_t *out)
{
    out->active     = (G.scr != SCR_MENU);
    out->paused     = (G.scr == SCR_MENU);
    out->bloom      = (cur_slot()->growth >= 0.88f);
    out->water_pour = G.pour_timer > 0.0f ? 1.0f : 0.0f;
    out->sun_glow   = G.sun_beam;
}

void game_status(char *buf, size_t n)
{
    const plant_slot_t *sl = cur_slot();
    snprintf(buf, n,
             "scr=%d sp=%s pot=%s st=%s g=%d%% w=%d%% l=%d%% n=%d%% h=%d%% yaw=%.0f pitch=%.0f gyro=%d tris=%d",
             (int)G.scr, botany_species_name(G.species), botany_pot_name(sl->pot),
             botany_stage_name(sl->growth), (int)(sl->growth * 100.0f + 0.5f),
             (int)(sl->water * 100.0f + 0.5f), (int)(sl->light * 100.0f + 0.5f),
             (int)(sl->nutrients * 100.0f + 0.5f), (int)(sl->humidity * 100.0f + 0.5f),
             (G.cam_yaw + G.gyro_yaw_off) * 57.2958f,
             (G.cam_pitch + G.gyro_pitch_off) * 57.2958f,
             (int)G.gyro_on, e3d_stat_tris());
}
