// PAW POUNCE — Top-Down Cat-Play Mouse Chase State Machine, Prey AI & Articulated Tail Physics.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define TWO_PI (2.0f * (float)M_PI)

pp_state_t G;

/* 6 perfectly symmetrical hexagonal rim hidey-holes (60 deg apart, avoiding 12 o'clock badge) */
const float PP_HOLE_ANG[NUM_HOLES] = {
    0.0000000f,  /*   0 deg (3 o'clock)  */
    1.0471976f,  /*  60 deg (5 o'clock)  */
    2.0943951f,  /* 120 deg (7 o'clock)  */
    3.1415927f,  /* 180 deg (9 o'clock)  */
    4.1887902f,  /* 240 deg (11 o'clock) */
    5.2359878f,  /* 300 deg (1 o'clock)  */
};

/* Thread-safe event queue */
#define EVQ_LEN 32
static game_ev_t s_evq[EVQ_LEN];
static int s_ev_h, s_ev_t;

static inline float frand01(void)
{
    return (float)(plat_rand() & 0xFFFFFFu) / 16777216.0f;
}

static inline float frand_range(float lo, float hi)
{
    return lo + (hi - lo) * frand01();
}

static inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static float wrap_ang(float a)
{
    while (a >  (float)M_PI) a -= TWO_PI;
    while (a < -(float)M_PI) a += TWO_PI;
    return a;
}

static float dist2f(float ax, float ay, float bx, float by)
{
    float dx = ax - bx, dy = ay - by;
    return dx * dx + dy * dy;
}

static float base_scurry_speed(void)
{
    static const float S[SPD_COUNT] = { 62.0f, 92.0f, 128.0f };
    return S[G.speed_mode < SPD_COUNT ? G.speed_mode : SPD_NORMAL];
}

static float pick_hide_duration(void)
{
    switch (G.hide_mode) {
    case HIDE_FAST:    return frand_range(1.8f, 2.8f);
    case HIDE_PATIENT: return frand_range(4.5f, 6.8f);
    case HIDE_NORMAL:
    default:           return frand_range(2.8f, 4.8f);
    }
}

static void show_toast(const char *msg, float dur)
{
    snprintf(G.toast, sizeof(G.toast), "%.23s", msg ? msg : "");
    G.toast_t = dur;
}

static void init_tail_behind_mouse(void)
{
    float fx = cosf(G.ang), fy = sinf(G.ang);
    float bx = G.mx - fx * 15.0f;
    float by = G.my - fy * 15.0f;
    for (int i = 0; i < TAIL_SEGS; i++) {
        G.tail[i].x = bx - fx * (float)i * TAIL_LINK;
        G.tail[i].y = by - fy * (float)i * TAIL_LINK;
    }
}

static void update_tail(float dt)
{
    float fx = cosf(G.ang), fy = sinf(G.ang);
    float rx = -fy, ry = fx;

    /* Base attaches cleanly to mouse rump */
    G.tail[0].x = G.mx - fx * 14.5f;
    G.tail[0].y = G.my - fy * 14.5f;

    /* Advance whip/twitch phase: hypnotic slow flick when sniffing/peeking, lively whip when running */
    float rate = (G.mstate == MS_CAUGHT_FLEE) ? 26.0f
               : (G.mstate == MS_DART)        ? 18.0f
               : (G.mstate == MS_SCURRY)      ? 12.5f
               :                                 6.2f;
    G.tail_phase += dt * rate;
    if (G.tail_phase > 1000.0f) G.tail_phase -= 1000.0f;

    /* Gentle rear-spine bias for segment 1 so the tail root flows straight out the rump */
    float want1x = G.tail[0].x - fx * TAIL_LINK;
    float want1y = G.tail[0].y - fy * TAIL_LINK;
    float stiff = clampf(dt * 12.0f, 0.0f, 0.65f);
    G.tail[1].x += (want1x - G.tail[1].x) * stiff;
    G.tail[1].y += (want1y - G.tail[1].y) * stiff;

    for (int i = 1; i < TAIL_SEGS; i++) {
        float px = G.tail[i - 1].x, py = G.tail[i - 1].y;
        float cx = G.tail[i].x,     cy = G.tail[i].y;

        /* Organic tail wave: tip-focused twitch when frozen, trailing S-curve when scurrying */
        float frac = (float)i / (float)(TAIL_SEGS - 1);
        float sway = 0.0f;
        if (G.mstate == MS_SNIFF || G.mstate == MS_PEEK) {
            if (i >= 4) {
                float tip = (float)(i - 3) / (float)(TAIL_SEGS - 4);
                /* Rhythmic twitch-pause-twitch pattern irresistible to cats! */
                float env = 0.5f + 0.5f * sinf(G.tail_phase * 0.35f);
                sway = sinf(G.tail_phase * 1.4f - frac * 2.2f) * (24.0f * tip * env) * dt;
            }
        } else {
            float amp = (G.mstate == MS_CAUGHT_FLEE) ? 46.0f
                      : (G.mstate == MS_DART)        ? 30.0f : 20.0f;
            sway = sinf(G.tail_phase - frac * 3.4f) * (amp * frac) * dt;
        }

        /* Apply sway perpendicular to current link direction */
        float dx = cx - px, dy = cy - py;
        float d  = sqrtf(dx * dx + dy * dy);
        if (d < 0.001f) {
            dx = -fx; dy = -fy; d = 1.0f;
        }
        float nx = dx / d, ny = dy / d;
        float lx = -ny, ly = nx; /* perpendicular to segment */
        /* Blend perpendicular direction with mouse right-vector near root */
        float sx = lx * 0.7f + rx * 0.3f;
        float sy = ly * 0.7f + ry * 0.3f;
        cx += sx * sway;
        cy += sy * sway;

        /* Re-enforce exact segment link length (Verlet follow-the-leader chain) */
        dx = cx - px;
        dy = cy - py;
        d = sqrtf(dx * dx + dy * dy);
        if (d < 0.001f) {
            G.tail[i].x = px - fx * TAIL_LINK;
            G.tail[i].y = py - fy * TAIL_LINK;
        } else {
            float sc = TAIL_LINK / d;
            G.tail[i].x = px + dx * sc;
            G.tail[i].y = py + dy * sc;
        }
    }
}

static void spawn_dust(float x, float y, float vx, float vy, float rad)
{
    for (int i = 0; i < MAX_DUST; i++) {
        if (!G.dust[i].active) {
            G.dust[i] = (dust_t){
                .x = x, .y = y, .vx = vx, .vy = vy,
                .life = 0.0f, .max_life = frand_range(0.24f, 0.42f),
                .rad = rad, .active = true,
            };
            return;
        }
    }
}

static void spawn_paw_stamp(float x, float y, bool is_hit)
{
    int slot = 0;
    float oldest = -1.0f;
    for (int i = 0; i < MAX_PAWS; i++) {
        if (!G.paws[i].active) { slot = i; break; }
        if (G.paws[i].life > oldest) { oldest = G.paws[i].life; slot = i; }
    }
    /* Orient cat paw coming inward from the nearest outer rim */
    float ang = atan2f((float)LC - y, (float)LC - x) + frand_range(-0.35f, 0.35f);
    G.paws[slot] = (paw_stamp_t){
        .x = x, .y = y, .ang = ang,
        .life = 0.0f, .max_life = is_hit ? 1.45f : 0.75f,
        .is_hit = is_hit, .active = true,
    };
}

static void spawn_hit_sparks(float x, float y)
{
    static const uint8_t COLS[4] = { P_GOLD, P_WHITE, P_CYAN, P_CORAL };
    int spawned = 0;
    for (int i = 0; i < MAX_SPARKS && spawned < 18; i++) {
        if (G.sparks[i].active) continue;
        float a = ((float)spawned / 18.0f) * TWO_PI + frand_range(-0.18f, 0.18f);
        float spd = frand_range(42.0f, 118.0f);
        G.sparks[i] = (spark_t){
            .x = x + cosf(a) * 4.0f,
            .y = y + sinf(a) * 4.0f,
            .vx = cosf(a) * spd,
            .vy = sinf(a) * spd,
            .life = 0.0f,
            .max_life = frand_range(0.45f, 0.85f),
            .col = COLS[spawned & 3],
            .size = (uint8_t)((spawned % 3 == 0) ? 3 : 2),
            .active = true,
        };
        spawned++;
    }
}

static void pick_interior_waypoint(bool cross_center)
{
    for (int tries = 0; tries < 8; tries++) {
        float ang = frand_range(0.0f, TWO_PI);
        float r   = cross_center ? frand_range(12.0f, 70.0f) : frand_range(26.0f, 82.0f);
        float tx  = (float)LC + cosf(ang) * r;
        float ty  = (float)LC + sinf(ang) * r;
        if (dist2f(tx, ty, G.mx, G.my) > 48.0f * 48.0f) {
            G.target_x = tx;
            G.target_y = ty;
            return;
        }
    }
    G.target_x = (float)LC;
    G.target_y = (float)LC;
}

static void start_mouse_peek(void)
{
    /* Pick a fresh hidey-hole different from the one it escaped into */
    int h = (int)(plat_rand() % NUM_HOLES);
    if (h == G.escape_hole) h = (h + 1 + (int)(plat_rand() % (NUM_HOLES - 1))) % NUM_HOLES;
    G.entry_hole = h;

    float ha = PP_HOLE_ANG[h];
    /* Start tucked just under the circular bezel rim, facing straight inward */
    float start_r = (float)VIEW_R + 12.0f;
    G.mx = (float)LC + cosf(ha) * start_r;
    G.my = (float)LC + sinf(ha) * start_r;
    G.ang = wrap_ang(ha + (float)M_PI + frand_range(-0.22f, 0.22f));
    G.speed = 0.0f;
    G.hop_z = 0.0f;
    G.hop_vz = 0.0f;

    /* Peek target: nose & ears stick invitingly out of the rim burrow! */
    float peek_r = (float)VIEW_R - 11.0f;
    G.target_x = (float)LC + cosf(ha) * peek_r;
    G.target_y = (float)LC + sinf(ha) * peek_r;

    G.mstate = MS_PEEK;
    G.state_t = 0.0f;
    G.state_dur = frand_range(0.60f, 1.05f);
    init_tail_behind_mouse();

    if (G.fur_mode == FUR_CYCLE) {
        G.cycle_fur_idx = (G.cycle_fur_idx + 1) % 4;
        G.pal_dirty = true;
    }
    plat_sfx(SFX_PEEK);
}

static int nearest_hole(float x, float y)
{
    int best = 0;
    float best_d2 = 1e9f;
    for (int i = 0; i < NUM_HOLES; i++) {
        float hx = (float)LC + cosf(PP_HOLE_ANG[i]) * (float)VIEW_R;
        float hy = (float)LC + sinf(PP_HOLE_ANG[i]) * (float)VIEW_R;
        float d2 = dist2f(x, y, hx, hy);
        if (d2 < best_d2) { best_d2 = d2; best = i; }
    }
    return best;
}

static void trigger_mouse_hit(float hit_x, float hit_y)
{
    G.session_catches++;
    G.total_catches++;
    if (G.session_catches > G.best_session) G.best_session = G.session_catches;
    G.save_dirty = true;
    G.save_cd = 1.5f;

    spawn_paw_stamp(hit_x, hit_y, true);
    spawn_hit_sparks(G.mx, G.my);
    G.hit_ring_t = 0.55f;
    G.hit_ring_x = hit_x;
    G.hit_ring_y = hit_y;
    G.plus1_t = 0.85f;
    G.plus1_x = clampf(G.mx, 44.0f, (float)LW - 44.0f);
    G.plus1_y = clampf(G.my - 14.0f, 40.0f, (float)LH - 40.0f);

    /* Startled comedic hop & rapid escape into the nearest rim burrow! */
    G.hop_z  = 1.0f;
    G.hop_vz = 65.0f;
    G.escape_hole = nearest_hole(G.mx, G.my);
    float ea = PP_HOLE_ANG[G.escape_hole];
    float out_r = (float)VIEW_R + 54.0f;
    G.target_x = (float)LC + cosf(ea) * out_r;
    G.target_y = (float)LC + sinf(ea) * out_r;

    G.mstate = MS_CAUGHT_FLEE;
    G.state_t = 0.0f;
    G.state_dur = 0.48f;
    G.speed = base_scurry_speed() * 2.9f;
    plat_sfx(SFX_SQUEAK_HIT);
    plat_log("PAW HIT! catches=%u (total=%u), fleeing to hole %d",
             (unsigned)G.session_catches, (unsigned)G.total_catches, G.escape_hole);
}

static bool point_hits_mouse(float tx, float ty)
{
    /* Generous paw-pad hitbox: body center + snout head + every segment of the tail! */
    if (dist2f(tx, ty, G.mx, G.my) <= 27.0f * 27.0f) return true;
    float fx = cosf(G.ang), fy = sinf(G.ang);
    if (dist2f(tx, ty, G.mx + fx * 11.0f, G.my + fy * 11.0f) <= 22.0f * 22.0f) return true;
    for (int i = 0; i < TAIL_SEGS; i++) {
        if (dist2f(tx, ty, G.tail[i].x, G.tail[i].y) <= 15.0f * 15.0f) return true;
    }
    return false;
}

static void handle_play_paw(float x, float y, bool is_down)
{
    bool catchable = (G.mstate == MS_PEEK || G.mstate == MS_SCURRY ||
                      G.mstate == MS_SNIFF || G.mstate == MS_DART);
    if (catchable && point_hits_mouse(x, y)) {
        trigger_mouse_hit(x, y);
        return;
    }

    /* Not a direct hit — on initial paw smack, show a subtle paw pad stamp & near-miss spook */
    if (!is_down) return;
    if (G.time - G.last_miss_t > 0.12f) {
        G.last_miss_t = G.time;
        spawn_paw_stamp(x, y, false);
        plat_sfx(SFX_TAP);
    }

    if (catchable && G.spook_cd <= 0.0f && G.mstate != MS_PEEK) {
        float d2 = dist2f(x, y, G.mx, G.my);
        if (d2 <= 54.0f * 54.0f) {
            /* Near-miss spook! Mouse squeaks & curves sideways in an exciting dash! */
            float away = atan2f(G.my - y, G.mx - x) + frand_range(-0.65f, 0.65f);
            float tx = (float)LC + cosf(away) * frand_range(30.0f, 74.0f);
            float ty = (float)LC + sinf(away) * frand_range(30.0f, 74.0f);
            /* Clamp target well inside arena */
            float dx = tx - (float)LC, dy = ty - (float)LC;
            float rr = sqrtf(dx * dx + dy * dy);
            if (rr > 76.0f) { tx = (float)LC + dx * (76.0f / rr); ty = (float)LC + dy * (76.0f / rr); }
            G.target_x = tx;
            G.target_y = ty;
            G.mstate = MS_DART;
            G.state_t = 0.0f;
            G.state_dur = frand_range(0.45f, 0.72f);
            G.spook_cd = 0.75f;
            G.exclamation_t = 0.42f;
            G.hop_z = 0.5f;
            G.hop_vz = 36.0f;
            plat_sfx(SFX_SPOOK);
        }
    }
}

static void handle_settings_tap(float x, float y)
{
    /* Row hitboxes match draw_settings() strictly inside circular safe radius */
    bool changed = false;
    if (y >= 54.0f && y <= 75.0f && x >= 34.0f && x <= 114.0f) {
        G.speed_mode = (uint8_t)((G.speed_mode + 1) % SPD_COUNT);
        changed = true;
    } else if (y >= 54.0f && y <= 75.0f && x >= 118.0f && x <= 198.0f) {
        G.hide_mode = (uint8_t)((G.hide_mode + 1) % HIDE_COUNT);
        changed = true;
    } else if (y >= 78.0f && y <= 99.0f && x >= 34.0f && x <= 198.0f) {
        G.fur_mode = (uint8_t)((G.fur_mode + 1) % FUR_COUNT);
        G.pal_dirty = true;
        changed = true;
    } else if (y >= 102.0f && y <= 123.0f && x >= 34.0f && x <= 198.0f) {
        G.floor_mode = (uint8_t)((G.floor_mode + 1) % FLOOR_COUNT);
        G.pal_dirty = true;
        changed = true;
    } else if (y >= 126.0f && y <= 147.0f && x >= 34.0f && x <= 198.0f) {
        /* BRIGHT row: left [-] dims down, right [+] brightens up, center cycles */
        if (x < 68.0f) {
            if (G.bright_level > 1) G.bright_level--;
        } else if (x > 164.0f) {
            if (G.bright_level < 5) G.bright_level++;
        } else {
            G.bright_level = (uint8_t)((G.bright_level % 5) + 1);
        }
        changed = true;
    } else if (y >= 150.0f && y <= 171.0f && x >= 34.0f && x <= 114.0f) {
        G.sound_mode = (uint8_t)((G.sound_mode + 1) % 3);
        plat_set_sound_mode(G.sound_mode);
        changed = true;
    } else if (y >= 150.0f && y <= 171.0f && x >= 118.0f && x <= 198.0f) {
        G.show_score = (uint8_t)(G.show_score ? 0 : 1);
        changed = true;
    } else if (y >= 176.0f && y <= 200.0f && x >= 44.0f && x <= 113.0f) {
        /* PLAY button */
        G.ui = UI_PLAY;
        pp_save_now();
        plat_sfx(SFX_PEEK);
        return;
    } else if (y >= 176.0f && y <= 200.0f && x >= 119.0f && x <= 188.0f) {
        /* LIBRARY button */
        pp_save_now();
        plat_open_library();
        return;
    }

    if (changed) {
        G.save_dirty = true;
        G.save_cd = 0.5f;
        plat_sfx(SFX_TAP);
    }
}

void pp_save_now(void)
{
    pp_save_t rec = {
        .magic         = PP_SAVE_MAGIC,
        .version       = PP_SAVE_VER,
        .total_catches = G.total_catches,
        .best_session  = G.best_session,
        .speed_mode    = G.speed_mode,
        .hide_mode     = G.hide_mode,
        .fur_mode      = G.fur_mode,
        .floor_mode    = G.floor_mode,
        .sound_mode    = G.sound_mode,
        .show_score    = G.show_score,
        .bright_level  = G.bright_level,
    };
    plat_save(&rec, sizeof(rec));
    G.save_dirty = false;
}

static void load_save(void)
{
    /* Defaults tuned for instant cat fun right out of the box! */
    G.speed_mode   = SPD_NORMAL;
    G.hide_mode    = HIDE_NORMAL;
    G.fur_mode     = FUR_GREY;
    G.floor_mode   = FLOOR_WOOD;
    G.sound_mode   = 2;
    G.show_score   = 1;
    G.bright_level = 5;

    pp_save_t rec;
    memset(&rec, 0, sizeof(rec));
    if (plat_load(&rec, sizeof(rec)) == sizeof(rec) && rec.magic == PP_SAVE_MAGIC) {
        G.total_catches = rec.total_catches;
        G.best_session  = rec.best_session;
        if (rec.speed_mode < SPD_COUNT)   G.speed_mode = rec.speed_mode;
        if (rec.hide_mode  < HIDE_COUNT)  G.hide_mode  = rec.hide_mode;
        if (rec.fur_mode   < FUR_COUNT)   G.fur_mode   = rec.fur_mode;
        if (rec.floor_mode < FLOOR_COUNT) G.floor_mode = rec.floor_mode;
        if (rec.sound_mode <= 2)          G.sound_mode = rec.sound_mode;
        G.show_score = rec.show_score ? 1 : 0;
        if (rec.bright_level >= 1 && rec.bright_level <= 5) G.bright_level = rec.bright_level;
    }
    plat_set_sound_mode(G.sound_mode);
}

void game_init(void)
{
    memset(&G, 0, sizeof(G));
    s_ev_h = s_ev_t = 0;
    load_save();
    draw_init();
    G.ui = UI_PLAY;
    G.escape_hole = -1;
    pp_rebuild_palette();
    start_mouse_peek();
    show_toast("PAW POUNCE!", 1.8f);
}

void game_post(const game_ev_t *ev)
{
    if (!ev) return;
    plat_lock();
    int nxt = (s_ev_h + 1) % EVQ_LEN;
    if (nxt != s_ev_t) {
        s_evq[s_ev_h] = *ev;
        s_ev_h = nxt;
    }
    plat_unlock();
}

void game_post_simple(ev_type_t type, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)type, .a = a, .b = b};
    game_post(&e);
}

static bool pop_ev(game_ev_t *out)
{
    bool ok = false;
    plat_lock();
    if (s_ev_t != s_ev_h) {
        *out = s_evq[s_ev_t];
        s_ev_t = (s_ev_t + 1) % EVQ_LEN;
        ok = true;
    }
    plat_unlock();
    return ok;
}

static void tick_mouse(float dt)
{
    G.state_t += dt;
    G.whisker_ph += dt * ((G.mstate == MS_SNIFF || G.mstate == MS_PEEK) ? 26.0f : 11.0f);
    if (G.whisker_ph > 1000.0f) G.whisker_ph -= 1000.0f;
    G.wiggle_ph += dt * 4.8f;
    if (G.wiggle_ph > 1000.0f) G.wiggle_ph -= 1000.0f;

    /* Startled jump arc */
    if (G.hop_z > 0.0f || G.hop_vz > 0.0f) {
        G.hop_z += G.hop_vz * dt;
        G.hop_vz -= 290.0f * dt;
        if (G.hop_z < 0.0f) { G.hop_z = 0.0f; G.hop_vz = 0.0f; }
    }

    float base_spd = base_scurry_speed();

    switch (G.mstate) {
    case MS_PEEK: {
        /* Slide cautiously from under rim to peek spot, then dart into arena */
        float ease = clampf(dt * 5.5f, 0.0f, 0.45f);
        G.mx += (G.target_x - G.mx) * ease;
        G.my += (G.target_y - G.my) * ease;
        /* Curious head look left-right while peeking */
        float ha = PP_HOLE_ANG[G.entry_hole] + (float)M_PI;
        G.ang = wrap_ang(ha + sinf(G.state_t * 6.5f) * 0.28f);
        G.gait_phase += dt * 8.0f;
        update_tail(dt);
        if (G.state_t >= G.state_dur) {
            pick_interior_waypoint(true);
            G.mstate = MS_SCURRY;
            G.state_t = 0.0f;
            G.state_dur = frand_range(1.1f, 2.3f);
            G.speed = base_spd * 0.85f;
        }
        break;
    }

    case MS_SCURRY:
    case MS_DART: {
        bool dart = (G.mstate == MS_DART);
        float want_spd = dart ? base_spd * 1.62f : base_spd;
        G.speed += (want_spd - G.speed) * clampf(dt * 7.5f, 0.0f, 1.0f);

        float dx = G.target_x - G.mx;
        float dy = G.target_y - G.my;
        float d  = sqrtf(dx * dx + dy * dy);
        float want_ang = atan2f(dy, dx) + sinf(G.wiggle_ph) * (dart ? 0.16f : 0.30f);
        float diff = wrap_ang(want_ang - G.ang);
        float turn_rate = dart ? 8.8f : 6.4f;
        float max_turn = turn_rate * dt;
        G.ang = wrap_ang(G.ang + clampf(diff, -max_turn, max_turn));

        float fx = cosf(G.ang), fy = sinf(G.ang);
        G.mx += fx * G.speed * dt;
        G.my += fy * G.speed * dt;

        /* Soft circular arena containment so mouse stays nicely visible inside the round screen */
        float ox = G.mx - (float)LC, oy = G.my - (float)LC;
        float rr = sqrtf(ox * ox + oy * oy);
        float max_r = (float)VIEW_R - 20.0f;
        if (rr > max_r) {
            float sc = max_r / rr;
            G.mx = (float)LC + ox * sc;
            G.my = (float)LC + oy * sc;
            /* Steer smoothly back toward arena interior */
            float in_ang = atan2f(-oy, -ox) + frand_range(-0.5f, 0.5f);
            G.ang = wrap_ang(G.ang + clampf(wrap_ang(in_ang - G.ang), -12.0f * dt, 12.0f * dt));
            pick_interior_waypoint(true);
        }

        G.gait_phase += dt * (G.speed * 0.34f);
        if (G.gait_phase > 1000.0f) G.gait_phase -= 1000.0f;
        update_tail(dt);

        /* Subtle dust puffs during high-speed darts */
        if (dart && frand01() < dt * 16.0f) {
            spawn_dust(G.mx - fx * 10.0f + frand_range(-3.0f, 3.0f),
                       G.my - fy * 10.0f + frand_range(-3.0f, 3.0f),
                       -fx * 16.0f + frand_range(-8.0f, 8.0f),
                       -fy * 16.0f + frand_range(-8.0f, 8.0f),
                       frand_range(2.2f, 3.8f));
        }

        /* Occasional ultra-soft patter rustle */
        G.scurry_sfx_t -= dt;
        if (G.scurry_sfx_t <= 0.0f) {
            plat_sfx(SFX_SCURRY);
            G.scurry_sfx_t = dart ? frand_range(0.24f, 0.42f) : frand_range(0.55f, 1.10f);
        }

        if (d < 16.0f || G.state_t >= G.state_dur) {
            float r = frand01();
            if (dart) {
                /* After a fast dart, freeze to sniff (irresistible cat trigger!) or scurry */
                if (r < 0.65f) {
                    G.mstate = MS_SNIFF;
                    G.state_t = 0.0f;
                    G.state_dur = frand_range(0.45f, 1.00f);
                } else {
                    pick_interior_waypoint(false);
                    G.mstate = MS_SCURRY;
                    G.state_t = 0.0f;
                    G.state_dur = frand_range(1.0f, 2.0f);
                }
            } else {
                if (r < 0.52f) {
                    G.mstate = MS_SNIFF;
                    G.state_t = 0.0f;
                    G.state_dur = frand_range(0.42f, 0.98f);
                } else if (r < 0.78f) {
                    pick_interior_waypoint(true);
                    G.mstate = MS_DART;
                    G.state_t = 0.0f;
                    G.state_dur = frand_range(0.45f, 0.85f);
                } else {
                    pick_interior_waypoint(false);
                    G.state_t = 0.0f;
                    G.state_dur = frand_range(0.95f, 2.0f);
                }
            }
        }
        break;
    }

    case MS_SNIFF: {
        /* Sudden prey freeze! Decelerate rapidly while nose & tail tip twitch */
        G.speed *= expf(-12.0f * dt);
        G.mx += cosf(G.ang) * G.speed * dt;
        G.my += sinf(G.ang) * G.speed * dt;
        update_tail(dt);
        if (G.state_t >= G.state_dur) {
            pick_interior_waypoint(true);
            bool do_dart = frand01() < 0.60f;
            G.mstate = do_dart ? MS_DART : MS_SCURRY;
            G.state_t = 0.0f;
            G.state_dur = do_dart ? frand_range(0.50f, 0.90f) : frand_range(1.1f, 2.2f);
            G.speed = base_spd * (do_dart ? 1.35f : 0.80f);
        }
        break;
    }

    case MS_CAUGHT_FLEE: {
        /* Zips away off-screen under the circular bezel after being hit! */
        float dx = G.target_x - G.mx;
        float dy = G.target_y - G.my;
        float want_ang = atan2f(dy, dx);
        float diff = wrap_ang(want_ang - G.ang);
        G.ang = wrap_ang(G.ang + clampf(diff, -20.0f * dt, 20.0f * dt));

        float fx = cosf(G.ang), fy = sinf(G.ang);
        G.speed = base_spd * 3.1f;
        G.mx += fx * G.speed * dt;
        G.my += fy * G.speed * dt;
        G.gait_phase += dt * 48.0f;
        update_tail(dt);

        if (frand01() < dt * 28.0f) {
            spawn_dust(G.mx - fx * 10.0f, G.my - fy * 10.0f,
                       -fx * 22.0f + frand_range(-10.0f, 10.0f),
                       -fy * 22.0f + frand_range(-10.0f, 10.0f),
                       frand_range(2.6f, 4.4f));
        }

        float r_body = sqrtf(dist2f(G.mx, G.my, (float)LC, (float)LC));
        float r_tip  = sqrtf(dist2f(G.tail[TAIL_SEGS - 1].x, G.tail[TAIL_SEGS - 1].y, (float)LC, (float)LC));
        if ((r_body > (float)VIEW_R + 24.0f && r_tip > (float)VIEW_R + 6.0f) || G.state_t >= 0.55f) {
            G.mstate = MS_HIDDEN;
            G.state_t = 0.0f;
            G.state_dur = pick_hide_duration();
            plat_log("Mouse hidden for %.2fs", G.state_dur);
        }
        break;
    }

    case MS_HIDDEN: {
        /* Gone away for a few seconds, then peeks back out from a new rim burrow! */
        if (G.state_t >= G.state_dur) {
            start_mouse_peek();
        }
        break;
    }
    }
}

static void tick_fx(float dt)
{
    if (G.spook_cd > 0.0f)      G.spook_cd = fmaxf(0.0f, G.spook_cd - dt);
    if (G.exclamation_t > 0.0f) G.exclamation_t = fmaxf(0.0f, G.exclamation_t - dt);
    if (G.hit_ring_t > 0.0f)    G.hit_ring_t = fmaxf(0.0f, G.hit_ring_t - dt);
    if (G.plus1_t > 0.0f)       G.plus1_t = fmaxf(0.0f, G.plus1_t - dt);
    if (G.toast_t > 0.0f)       G.toast_t = fmaxf(0.0f, G.toast_t - dt);

    for (int i = 0; i < MAX_SPARKS; i++) {
        if (!G.sparks[i].active) continue;
        G.sparks[i].life += dt;
        if (G.sparks[i].life >= G.sparks[i].max_life) {
            G.sparks[i].active = false;
            continue;
        }
        G.sparks[i].x += G.sparks[i].vx * dt;
        G.sparks[i].y += G.sparks[i].vy * dt;
        float drag = expf(-3.8f * dt);
        G.sparks[i].vx *= drag;
        G.sparks[i].vy *= drag;
    }

    for (int i = 0; i < MAX_PAWS; i++) {
        if (!G.paws[i].active) continue;
        G.paws[i].life += dt;
        if (G.paws[i].life >= G.paws[i].max_life) G.paws[i].active = false;
    }

    for (int i = 0; i < MAX_DUST; i++) {
        if (!G.dust[i].active) continue;
        G.dust[i].life += dt;
        if (G.dust[i].life >= G.dust[i].max_life) {
            G.dust[i].active = false;
            continue;
        }
        G.dust[i].x += G.dust[i].vx * dt;
        G.dust[i].y += G.dust[i].vy * dt;
        G.dust[i].rad += dt * 3.0f;
    }
}

void game_tick(float now, float dt, const game_motion_t *m)
{
    (void)now;
    (void)m;
    if (dt < 0.0005f) dt = 0.0005f;
    if (dt > 0.06f)   dt = 0.06f;
    G.time += dt;

    game_ev_t ev;
    while (pop_ev(&ev)) {
        switch (ev.type) {
        case EV_TOUCH_DOWN:
            G.touch_down = true;
            G.touch_x = ev.x;
            G.touch_y = ev.y;
            if (G.ui == UI_SETTINGS) handle_settings_tap(ev.x, ev.y);
            else                     handle_play_paw(ev.x, ev.y, true);
            break;

        case EV_TOUCH_MOVE:
            G.touch_x = ev.x;
            G.touch_y = ev.y;
            if (G.ui == UI_PLAY) handle_play_paw(ev.x, ev.y, false);
            break;

        case EV_TOUCH_UP:
            G.touch_down = false;
            break;

        case EV_BOOT_DOWN:
        case EV_SIM_CALL:
            if (G.ui == UI_SETTINGS) {
                /* Quick hardware dimmer cycle while in settings menu! */
                G.bright_level = (G.bright_level > 1) ? (uint8_t)(G.bright_level - 1) : 5;
                G.save_dirty = true;
                G.save_cd = 0.5f;
                plat_sfx(SFX_TAP);
            } else {
                /* Cat-caller chirp! Playful triple squeak to attract your cat to the screen */
                plat_sfx(SFX_CALL);
                if (G.mstate == MS_HIDDEN && G.state_t > 0.6f) {
                    /* Hurry the mouse out to peek when human manually calls the cat! */
                    start_mouse_peek();
                } else {
                    G.exclamation_t = 0.45f;
                }
            }
            break;

        case EV_PWR_TAP:
            /* Cat-proof 2nd hardware button toggles Human Settings menu */
            if (G.ui == UI_PLAY) {
                G.ui = UI_SETTINGS;
                plat_sfx(SFX_TAP);
            } else {
                G.ui = UI_PLAY;
                pp_save_now();
                plat_sfx(SFX_PEEK);
            }
            break;

        case EV_PWR_HOLD:
            pp_save_now();
            plat_power_off();
            break;

        case EV_SIM_HIT:
            if (G.ui == UI_PLAY &&
                (G.mstate == MS_PEEK || G.mstate == MS_SCURRY ||
                 G.mstate == MS_SNIFF || G.mstate == MS_DART)) {
                trigger_mouse_hit(G.mx, G.my);
            }
            break;

        default:
            break;
        }
    }

    if (G.ui == UI_PLAY) {
        tick_mouse(dt);
    }
    tick_fx(dt);

    if (G.save_dirty) {
        G.save_cd -= dt;
        if (G.save_cd <= 0.0f) pp_save_now();
    }
    if (G.pal_dirty) {
        pp_rebuild_palette();
    }
}

uint32_t game_palette_gen(void) { return G.pal_gen; }
int      game_frame_ms(void)    { return 16; } /* silky 60 FPS for cat motion tracking! */
int      game_brightness(void)
{
    /* 5 smooth AMOLED brightness levels: 1=NIGHT(12%), 2=DIM(28%), 3=MED(51%), 4=HIGH(75%), 5=MAX(97%) */
    static const int LVL[5] = { 30, 72, 130, 192, 248 };
    int idx = (int)G.bright_level - 1;
    if (idx < 0) idx = 0;
    if (idx > 4) idx = 4;
    return LVL[idx];
}

void game_status(char *buf, int cap)
{
    static const char *const MS_NAME[] = {"peek", "scurry", "sniff", "dart", "flee", "hidden"};
    snprintf(buf, (size_t)cap,
             "ui=%d mstate=%s pos=(%.1f,%.1f) ang=%.2f spd=%.1f t=%.2f/%.2f catches=%u total=%u floor=%u fur=%u hide=%u bright=%u(%d)",
             (int)G.ui, MS_NAME[G.mstate], G.mx, G.my, G.ang, G.speed,
             G.state_t, G.state_dur, (unsigned)G.session_catches, (unsigned)G.total_catches,
             (unsigned)G.floor_mode, (unsigned)G.fur_mode, (unsigned)G.hide_mode,
             (unsigned)G.bright_level, game_brightness());
}
