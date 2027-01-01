// NEON STRAY — Main Simulation Loop, Voice Command Dispatch, 3D Tap Picking & Persistence.
#include "game_int.h"
#include "gfx.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

ns_state_t G;

#define EVQ_CAP 32
static game_ev_t    s_evq[EVQ_CAP];
static volatile int s_ev_r, s_ev_w;

static const uint8_t BRIGHT_TBL[5] = {54, 108, 164, 212, 244};

const char *voice_cmd_label(voice_cmd_t cmd)
{
    static const char *const LBL[VCMD_COUNT] = {
        "",
        "GO LEFT!",
        "GO RIGHT!",
        "GO UP!",
        "GO BACK!",
        "RUN FAST!",
        "SNEAK WALK",
        "STOP & STAY",
        "COME HERE!",
        "JUMP UP!",
        "JUMP DOWN!",
        "MEOW!",
        "NAP TIME",
        "BIG STRETCH!",
        "SIT DOWN",
        "GROOM PAW",
        "PLAY POUNCE!",
        "SCRATCH!",
        "GREET FRIEND!",
        "AUTO ROAM",
        "GOOD KITTY!",
    };
    return (cmd >= 0 && cmd < VCMD_COUNT) ? LBL[cmd] : "";
}

void ns_spawn_fx(fx_kind_t kind, float x, float y, float z, uint16_t col)
{
    for (int i = 0; i < MAX_FX; i++) {
        if (!G.fx[i].active) {
            fx_part_t *f = &G.fx[i];
            f->active = true;
            f->kind = kind;
            f->x = x; f->y = y; f->z = z;
            f->t = 0.0f;
            f->col = col;
            switch (kind) {
            case FX_MEOW_RING: f->vx = 0; f->vy = 0; f->vz = 0.1f; f->dur = 0.55f; break;
            case FX_HEART:     f->vx = 0; f->vy = 0; f->vz = 0.55f; f->dur = 1.15f; break;
            case FX_ZZZ:       f->vx = 0.15f; f->vy = -0.15f; f->vz = 0.45f; f->dur = 1.35f; break;
            case FX_NOTE:      f->vx = -0.15f; f->vy = 0.10f; f->vz = 0.50f; f->dur = 1.05f; break;
            case FX_DUST:      f->vx = 0; f->vy = 0; f->vz = 0.25f; f->dur = 0.35f; break;
            case FX_SPARK:     f->vx = 0.25f; f->vy = -0.25f; f->vz = 0.65f; f->dur = 0.40f; break;
            }
            return;
        }
    }
}

void ns_show_banner(const char *main_txt, const char *sub_txt, float secs)
{
    snprintf(G.cmd_text, sizeof(G.cmd_text), "%.19s", main_txt ? main_txt : "");
    G.cmd_banner_t = secs;
    if (sub_txt && sub_txt[0]) {
        snprintf(G.sub_text, sizeof(G.sub_text), "%.23s", sub_txt);
        G.sub_t = secs;
    }
}

static void mark_save_dirty(void)
{
    G.save_dirty = true;
    if (G.save_t <= 0.0f) G.save_t = 3.0f;
}

static void save_now(void)
{
    G.save.magic = NS_SAVE_MAGIC;
    G.save.version = NS_SAVE_VER;
    plat_save(&G.save, sizeof(G.save));
    G.save_dirty = false;
    G.save_t = 0.0f;
}

void game_init(void)
{
    memset(&G, 0, sizeof(G));
    s_ev_r = s_ev_w = 0;
    gfx_init();

    ns_save_t ld = {0};
    if (plat_load(&ld, sizeof(ld)) == sizeof(ld) && ld.magic == NS_SAVE_MAGIC && ld.version == NS_SAVE_VER) {
        G.save = ld;
        if (G.save.brightness < 1 || G.save.brightness > 5) G.save.brightness = 4;
    } else {
        G.save.magic      = NS_SAVE_MAGIC;
        G.save.version    = NS_SAVE_VER;
        G.save.sound_on   = 1;
        G.save.voice_on   = 1;
        G.save.brightness = 4;
        G.save.rain_on    = 1;
    }
    plat_set_sound(G.save.sound_on != 0);

    world_init(&G.world);
    cat_init_all(G.cats, &G.world);

    G.cam_x = G.cats[0].x;
    G.cam_y = G.cats[0].y;
    G.cam_z = G.cats[0].z;
    G.drone_x = G.cats[0].x - 0.5f;
    G.drone_y = G.cats[0].y - 0.5f;
    G.drone_z = G.cats[0].z + 0.9f;
    G.ui = UI_PLAY;
    ns_show_banner("TALK TO RUSTY!", "LEFT JUMP MEOW", 4.0f);
}

void game_post(const game_ev_t *e)
{
    if (!e) return;
    plat_lock();
    int nxt = (s_ev_w + 1) & (EVQ_CAP - 1);
    if (nxt != s_ev_r) {
        s_evq[s_ev_w] = *e;
        s_ev_w = nxt;
    }
    plat_unlock();
}

void game_post_simple(ev_type_t type, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)type, .a = (int16_t)a, .b = (int16_t)b};
    game_post(&e);
}

/* Ray-pick screen tap (sx, sy) against NPC cats, bottles, or highest matching 3D isometric tile! */
static void handle_play_tap(float sx, float sy)
{
    /* 1. Did user tap an NPC cat to go greet/nuzzle it? */
    int hit_cat = -1;
    float best_cd = 18.0f * 18.0f;
    for (int i = 1; i < CAT_COUNT; i++) {
        float cx, cy;
        world_iso_project(G.cats[i].x, G.cats[i].y, G.cats[i].z + 0.30f, G.cam_x, G.cam_y, G.cam_z, &cx, &cy);
        float d2 = (sx - cx) * (sx - cx) + (sy - cy) * (sy - cy);
        if (d2 < best_cd) { best_cd = d2; hit_cat = i; }
    }
    if (hit_cat > 0) {
        cat_command_goto(G.cats, &G.world, G.cats[hit_cat].x, G.cats[hit_cat].y, G.cats[hit_cat].z, hit_cat, -1);
        char msg[20];
        snprintf(msg, sizeof(msg), "GREET %s!", G.cats[hit_cat].name);
        ns_show_banner(msg, NULL, 2.2f);
        G.drone_pulse = 0.8f;
        return;
    }

    /* 2. Did user tap Rusty directly? -> Meow & praise! */
    {
        float rx, ry;
        world_iso_project(G.cats[0].x, G.cats[0].y, G.cats[0].z + 0.30f, G.cam_x, G.cam_y, G.cam_z, &rx, &ry);
        if ((sx - rx) * (sx - rx) + (sy - ry) * (sy - ry) < 16.0f * 16.0f) {
            int m = G.save.meows, j = G.save.jumps;
            cat_apply_voice_cmd(G.cats, &G.world, VCMD_MEOW, &m, &j);
            G.save.meows = (uint16_t)m;
            mark_save_dirty();
            ns_show_banner("MEOW!", NULL, 1.8f);
            G.drone_pulse = 0.8f;
            return;
        }
    }

    /* 3. Did user tap a perched bottle to bat it off its ledge? */
    int hit_bot = -1;
    float best_bd = 15.0f * 15.0f;
    for (int i = 0; i < G.world.nbottles; i++) {
        if (G.world.bottles[i].knocked) continue;
        float bx, by;
        world_iso_project(G.world.bottles[i].x, G.world.bottles[i].y, G.world.bottles[i].z + 0.15f,
                          G.cam_x, G.cam_y, G.cam_z, &bx, &by);
        float d2 = (sx - bx) * (sx - bx) + (sy - by) * (sy - by);
        if (d2 < best_bd) { best_bd = d2; hit_bot = i; }
    }
    if (hit_bot >= 0) {
        cat_command_goto(G.cats, &G.world, G.world.bottles[hit_bot].x, G.world.bottles[hit_bot].y,
                         G.world.bottles[hit_bot].z, -1, hit_bot);
        ns_show_banner("BAT BOTTLE!", NULL, 2.2f);
        G.drone_pulse = 0.8f;
        return;
    }

    /* 4. Pick highest walkable 3D tile whose isometric top diamond contains (sx, sy)! */
    int best_tx = -1, best_ty = -1;
    float best_score = -1e9f;
    for (int ty = 1; ty < WORLD_H - 1; ty++) {
        for (int tx = 1; tx < WORLD_W - 1; tx++) {
            if (!world_is_walkable_tile(&G.world, tx, ty)) continue;
            float tz = G.world.cells[ty][tx].z;
            float cx, cy;
            world_iso_project((float)tx + 0.5f, (float)ty + 0.5f, tz, G.cam_x, G.cam_y, G.cam_z, &cx, &cy);
            float nd = fabsf(sx - cx) / ISO_HALF_W + fabsf(sy - cy) / ISO_HALF_H;
            if (nd <= 1.25f) {
                float sc = tz * 2.0f + (float)(tx + ty) * 0.08f - nd;
                if (sc > best_score) {
                    best_score = sc;
                    best_tx = tx;
                    best_ty = ty;
                }
            }
        }
    }
    if (best_tx >= 0) {
        float wx = (float)best_tx + 0.5f;
        float wy = (float)best_ty + 0.5f;
        float wz = G.world.cells[best_ty][best_tx].z;
        cat_command_goto(G.cats, &G.world, wx, wy, wz, -1, -1);
        G.tap_ring_x = wx; G.tap_ring_y = wy; G.tap_ring_z = wz + 0.04f; G.tap_ring_t = 0.65f;
        ns_show_banner(fabsf(wz - G.cats[0].z) > 0.4f ? "JUMP THERE!" : "GO THERE!", NULL, 1.8f);
        G.drone_pulse = 0.6f;
    }
}

static void handle_menu_tap(float x, float y)
{
    if (x < 50.0f || x > 182.0f || y < 42.0f || y > 190.0f) {
        G.ui = UI_PLAY;
        plat_sfx(SFX_TAP);
        return;
    }
    int row = (int)((y - 63.0f) / 20.0f);
    if (row < 0 || row >= 6) {
        G.ui = UI_PLAY;
        plat_sfx(SFX_TAP);
        return;
    }
    switch (row) {
    case 0:
        G.cats[0].cmd_active = !G.cats[0].cmd_active;
        G.cats[0].cmd_idle_t = 14.0f;
        G.cats[0].walk_dir_hold = false;
        plat_sfx(SFX_TAP);
        break;
    case 1:
        G.save.voice_on ^= 1;
        mark_save_dirty();
        plat_sfx(SFX_TAP);
        break;
    case 2:
        G.save.rain_on ^= 1;
        mark_save_dirty();
        plat_sfx(SFX_TAP);
        break;
    case 3:
        G.save.sound_on ^= 1;
        plat_set_sound(G.save.sound_on != 0);
        mark_save_dirty();
        plat_sfx(SFX_TAP);
        break;
    case 4:
        /* Tap stats row -> quick meow! */
        plat_sfx(SFX_MEOW_RUSTY);
        break;
    case 5:
        save_now();
        plat_return_to_library();
        break;
    }
}

void game_tick(float t, float dt)
{
    if (dt > 0.08f) dt = 0.08f;
    G.t = t;
    G.mic_lv = plat_mic_level();
    if (G.cmd_banner_t > 0.0f) G.cmd_banner_t = fmaxf(0.0f, G.cmd_banner_t - dt);
    if (G.sub_t > 0.0f)        G.sub_t        = fmaxf(0.0f, G.sub_t - dt);
    if (G.tap_ring_t > 0.0f)   G.tap_ring_t   = fmaxf(0.0f, G.tap_ring_t - dt);
    if (G.drone_pulse > 0.0f)  G.drone_pulse  = fmaxf(0.0f, G.drone_pulse - dt);

    /* Drain event queue safely */
    for (;;) {
        plat_lock();
        if (s_ev_r == s_ev_w) { plat_unlock(); break; }
        game_ev_t e = s_evq[s_ev_r];
        s_ev_r = (s_ev_r + 1) & (EVQ_CAP - 1);
        plat_unlock();

        switch ((ev_type_t)e.type) {
        case EV_VOICE_CMD: {
            voice_cmd_t vc = (voice_cmd_t)e.a;
            if (G.ui == UI_PLAY && vc > VCMD_NONE && vc < VCMD_COUNT) {
                G.last_cmd = vc;
                int m = G.save.meows, j = G.save.jumps;
                cat_apply_voice_cmd(G.cats, &G.world, (int)vc, &m, &j);
                G.save.meows = (uint16_t)m;
                G.save.jumps = (uint16_t)j;
                mark_save_dirty();
                ns_show_banner(voice_cmd_label(vc), NULL, 2.4f);
                G.drone_pulse = 1.0f;
            }
            break;
        }
        case EV_LISTEN_START:
            G.listening = true;
            break;
        case EV_LISTEN_END:
            G.listening = false;
            break;
        case EV_TOUCH_DOWN:
            G.touch = true;
            G.tx0 = G.tx = e.x;
            G.ty0 = G.ty = e.y;
            break;
        case EV_TOUCH_MOVE:
            G.tx = e.x; G.ty = e.y;
            break;
        case EV_TOUCH_UP: {
            float dx = e.x - G.tx0, dy = e.y - G.ty0;
            G.touch = false;
            if (G.ui == UI_MENU) {
                handle_menu_tap(e.x, e.y);
            } else if (G.ui == UI_PLAY) {
                if (fabsf(dy) > 36.0f && fabsf(dy) > fabsf(dx) * 1.4f) {
                    /* Quick swipe up -> Jump Up; swipe down -> Jump Down! */
                    voice_cmd_t vc = (dy < 0.0f) ? VCMD_JUMP_UP : VCMD_JUMP_DOWN;
                    int m = G.save.meows, j = G.save.jumps;
                    cat_apply_voice_cmd(G.cats, &G.world, (int)vc, &m, &j);
                    G.save.meows = (uint16_t)m; G.save.jumps = (uint16_t)j;
                    mark_save_dirty();
                    ns_show_banner(voice_cmd_label(vc), NULL, 2.0f);
                    G.drone_pulse = 0.8f;
                } else {
                    handle_play_tap(e.x, e.y);
                }
            }
            break;
        }
        case EV_PWR_TAP:
            if (G.ui == UI_PLAY) { G.ui = UI_MENU; plat_sfx(SFX_TAP); }
            else if (G.ui == UI_MENU) { G.ui = UI_PLAY; plat_sfx(SFX_TAP); }
            break;
        case EV_PWR_HOLD:
            save_now();
            G.ui = UI_DARK;
            plat_power_off();
            break;
        default: break;
        }
    }

    if (G.ui == UI_DARK) return;

    /* Tick 3D world (knocked bottle bouncing physics) */
    bool clatter = false;
    world_tick(&G.world, dt, &clatter);
    if (clatter) plat_sfx(SFX_CLATTER);

    /* Tick all 5 cats (autonomous NPC social ecosystem + Rusty's biomechanical 3D rig!) */
    int meows = G.save.meows, jumps = G.save.jumps, bots = G.save.bottles, fr = G.save.friends;
    cat_ai_tick_all(G.cats, &G.world, dt, &meows, &jumps, &bots, &fr);
    if (meows != G.save.meows || jumps != G.save.jumps || bots != G.save.bottles || fr != G.save.friends) {
        G.save.meows   = (uint16_t)meows;
        G.save.jumps   = (uint16_t)jumps;
        G.save.bottles = (uint16_t)bots;
        G.save.friends = (uint16_t)fr;
        mark_save_dirty();
    }

    /* Smooth 3D isometric camera following Rusty with subtle look-ahead */
    const cat_t *r = &G.cats[0];
    float want_cx = r->x + cosf(r->yaw) * 0.35f;
    float want_cy = r->y + sinf(r->yaw) * 0.35f;
    float want_cz = r->z * 0.85f;
    float cl = fminf(1.0f, dt * 4.5f);
    G.cam_x += (want_cx - G.cam_x) * cl;
    G.cam_y += (want_cy - G.cam_y) * cl;
    G.cam_z += (want_cz - G.cam_z) * fminf(1.0f, dt * 3.5f);

    /* B-12 Micro-Drone gently orbits above Rusty's back shoulder (perks closer when listening!) */
    G.drone_t += dt * (G.listening ? 2.8f : 1.15f);
    float d_rad = G.listening ? 0.55f : 0.78f;
    float tx = r->x + cosf(G.drone_t) * d_rad;
    float ty = r->y + sinf(G.drone_t) * d_rad;
    float tz = r->z + 0.92f + sinf(G.drone_t * 2.2f) * 0.14f;
    G.drone_x += (tx - G.drone_x) * fminf(1.0f, dt * 5.0f);
    G.drone_y += (ty - G.drone_y) * fminf(1.0f, dt * 5.0f);
    G.drone_z += (tz - G.drone_z) * fminf(1.0f, dt * 5.0f);

    /* Update floating particles */
    for (int i = 0; i < MAX_FX; i++) {
        fx_part_t *f = &G.fx[i];
        if (!f->active) continue;
        f->t += dt;
        if (f->t >= f->dur) { f->active = false; continue; }
        f->x += f->vx * dt;
        f->y += f->vy * dt;
        f->z += f->vz * dt;
    }

    if (G.save_dirty) {
        G.save_t -= dt;
        if (G.save_t <= 0.0f) save_now();
    }
}

void    game_frame_begin(void) { iso_draw_prepare(); }
void    game_draw(const band_t *B) { iso_draw_band(B); }
int     game_frame_ms(void) { return G.ui == UI_DARK ? 200 : 33; }
uint8_t game_brightness(void) { return G.ui == UI_DARK ? 0 : BRIGHT_TBL[(G.save.brightness - 1) % 5]; }
bool    game_wants_voice(void) { return G.ui == UI_PLAY && G.save.voice_on != 0; }

void game_status(char *buf, int n)
{
    const cat_t *r = &G.cats[0];
    static const char *const ACTN[] = {
        "IDLE", "MOVE", "JUMP", "SIT", "GROOM", "SLEEP", "STRETCH", "SCRATCH", "POUNCE", "MEOW", "NUZZLE"
    };
    snprintf(buf, (size_t)n,
             "ui=%s rusty=(%.2f,%.2f,z=%.2f) act=%s mode=%s voice=%s cmd='%s' meows=%u jumps=%u bots=%u friends=%u",
             G.ui == UI_MENU ? "MENU" : (G.ui == UI_DARK ? "DARK" : "PLAY"),
             r->x, r->y, r->z,
             (int)r->act < 11 ? ACTN[r->act] : "?",
             r->cmd_active ? "CMD" : "AUTO",
             plat_voice_ready() ? "MN7" : "OFF",
             voice_cmd_label(G.last_cmd),
             G.save.meows, G.save.jumps, G.save.bottles, G.save.friends);
}
