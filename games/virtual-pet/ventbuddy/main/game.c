// VENT BUDDY — Core Character Personality, Smooth Mood Color Morphing,
// Passive Voice Conformity, Empathetic Nodding & 12 Purely Visual Cheer-Up Actions.
#include "game_int.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

vb_state_t V;
uint16_t   vb_palette[256];
uint8_t    vb_xa[LH], vb_xb[LH];

#define QLEN 24
static game_ev_t s_q[QLEN];
static int s_qh, s_qt;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float lerpf(float a, float b, float k) { return a + (b - a) * k; }

static float frand01(void) { return (float)(plat_rand() & 0xFFFFu) / 65535.0f; }
static float frand_range(float lo, float hi) { return lo + (hi - lo) * frand01(); }

static inline uint16_t rgb565(int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static void init_static_palette(void)
{
    memset(vb_palette, 0, sizeof(vb_palette));
    vb_palette[P_BLACK]     = rgb565(0, 0, 0);
    vb_palette[P_WHITE]     = rgb565(255, 255, 255);
    vb_palette[P_INK]       = rgb565(22, 20, 32);
    vb_palette[P_SLATE]     = rgb565(58, 58, 76);
    vb_palette[P_GREY]      = rgb565(132, 134, 150);
    vb_palette[P_LGREY]     = rgb565(198, 202, 216);
    vb_palette[P_RED]       = rgb565(248, 62, 62);
    vb_palette[P_RED_DK]    = rgb565(168, 24, 30);
    vb_palette[P_CORAL]     = rgb565(255, 114, 96);
    vb_palette[P_ORANGE]    = rgb565(255, 154, 36);
    vb_palette[P_GOLD]      = rgb565(255, 206, 36);
    vb_palette[P_YELLOW]    = rgb565(255, 232, 54);
    vb_palette[P_LEMON]     = rgb565(255, 248, 128);
    vb_palette[P_CREAM]     = rgb565(255, 246, 224);
    vb_palette[P_LIME]      = rgb565(150, 232, 64);
    vb_palette[P_GREEN]     = rgb565(64, 208, 108);
    vb_palette[P_GREEN_DK]  = rgb565(28, 128, 62);
    vb_palette[P_MINT]      = rgb565(74, 232, 202);
    vb_palette[P_CYAN]      = rgb565(56, 220, 255);
    vb_palette[P_SKY]       = rgb565(112, 192, 255);
    vb_palette[P_BLUE]      = rgb565(64, 134, 248);
    vb_palette[P_BLUE_DK]   = rgb565(28, 68, 168);
    vb_palette[P_LAVENDER]  = rgb565(184, 136, 255);
    vb_palette[P_PURPLE]    = rgb565(146, 82, 238);
    vb_palette[P_PURPLE_DK] = rgb565(78, 36, 148);
    vb_palette[P_PINK]      = rgb565(255, 146, 204);
    vb_palette[P_PINK_DK]   = rgb565(198, 72, 138);
    vb_palette[P_HEART]     = rgb565(255, 78, 136);
    vb_palette[P_BROWN]     = rgb565(156, 92, 46);
    vb_palette[P_BROWN_DK]  = rgb565(94, 52, 22);
    vb_palette[P_TAN]       = rgb565(232, 184, 124);
    vb_palette[P_PANEL]     = rgb565(18, 20, 38);
    vb_palette[P_PANEL_HI]  = rgb565(34, 38, 68);
    vb_palette[P_PANEL_BDR] = rgb565(84, 96, 152);
    vb_palette[P_PANEL_ACT] = rgb565(64, 184, 176);
}

void vb_init_geometry(void)
{
    for (int y = 0; y < LH; y++) {
        int dy = y - LC;
        int q = VIEW_R * VIEW_R + VIEW_R - dy * dy;
        if (q <= 0) {
            vb_xa[y] = 0;
            vb_xb[y] = 0;
        } else {
            int hw = (int)sqrtf((float)q);
            int xa = LC - hw;
            int xb = LC + hw + 1;
            if (xa < 0) xa = 0;
            if (xb > LW) xb = LW;
            vb_xa[y] = (uint8_t)xa;
            vb_xb[y] = (uint8_t)xb;
        }
    }
}

/* Smoothly blend RGB565 body cel-shading ramp + emotion-tinted AMOLED glow backdrop */
void vb_update_palette(void)
{
    int r = (int)lroundf(V.cur_r);
    int g = (int)lroundf(V.cur_g);
    int b = (int)lroundf(V.cur_b);
    int ar = (int)lroundf(V.aura_r);
    int ag = (int)lroundf(V.aura_g);
    int ab = (int)lroundf(V.aura_b);

    uint16_t next[28];
    /* Deep rich AMOLED backdrop with subtle emotion ambient glow */
    next[P_BG0] = rgb565(6 + ar / 42, 6 + ag / 42, 12 + ab / 34);
    next[P_BG1] = rgb565(10 + ar / 24, 10 + ag / 24, 18 + ab / 20);
    next[P_BG2] = rgb565(14 + ar / 15, 14 + ag / 15, 24 + ab / 14);
    next[P_BG3] = rgb565(18 + ar / 10, 18 + ag / 10, 30 + ab / 10);
    next[P_BG4] = rgb565(22 + ar / 7,  22 + ag / 7,  36 + ab / 7);

    /* Classic Chomp spherical glossy cel-shading ramp around live (r, g, b) */
    next[P_BODY_SPEC]  = rgb565(r + (255 - r) * 82 / 100, g + (255 - g) * 82 / 100, b + (255 - b) * 74 / 100);
    next[P_BODY_HI]    = rgb565(r + (255 - r) * 28 / 100, g + (255 - g) * 26 / 100, b + (255 - b) * 18 / 100);
    next[P_BODY_MAIN]  = rgb565(r, g, b);
    next[P_BODY_MID]   = rgb565(r * 88 / 100, g * 82 / 100, b * 84 / 100);
    /* Shaded lower-right crescent rim (warmer/deeper, iconic Chomp depth!) */
    next[P_BODY_SH]    = rgb565(r * 74 / 100, g * 58 / 100, b * 66 / 100);
    next[P_BODY_OUT]   = rgb565(r * 38 / 100, g * 28 / 100, b * 36 / 100);
    next[P_BODY_ARM]   = rgb565(r * 86 / 100, g * 76 / 100, b * 80 / 100);
    /* Warm rosy blush blended naturally onto whatever mood color buddy is right now */
    int bl = (int)(35 + V.blush * 55.0f);
    next[P_BODY_CHEEK] = rgb565(r + (255 - r) * bl / 100,
                                g + (116 - g) * bl / 100,
                                b + (132 - b) * bl / 100);

    /* Live voice visualizer & bezel aura ring */
    next[P_AURA_HI]     = rgb565(ar + (255 - ar) * 45 / 100, ag + (255 - ag) * 45 / 100, ab + (255 - ab) * 45 / 100);
    next[P_AURA_MID]    = rgb565(ar, ag, ab);
    next[P_AURA_DIM]    = rgb565(ar * 34 / 100, ag * 34 / 100, ab * 38 / 100);
    /* Stress <-> Calm indicator blend */
    float st = clampf(V.emo.stress, 0.0f, 1.0f);
    next[P_RING_STRESS] = rgb565((int)lerpf(74.0f, 255.0f, st),
                                 (int)lerpf(232.0f, 92.0f, st),
                                 (int)lerpf(200.0f, 118.0f, st));

    bool changed = false;
    for (int i = P_BG0; i <= P_BG4; i++) {
        if (vb_palette[i] != next[i]) { vb_palette[i] = next[i]; changed = true; }
    }
    for (int i = P_BODY_SPEC; i <= P_RING_STRESS; i++) {
        if (vb_palette[i] != next[i]) { vb_palette[i] = next[i]; changed = true; }
    }
    if (changed) V.pal_gen++;
}

static void target_rgb_for_emo(emo_state_t e, float calm, float stress, float *r, float *g, float *b,
                               float *ar, float *ag, float *ab)
{
    switch (e) {
    case EMO_CALM:
        /* Soothing seafoam-mint glow (blends warmer toward soft yellow-mint at mild calm) */
        *r = lerpf(154.0f, 68.0f,  clampf(calm, 0.0f, 1.0f));
        *g = lerpf(232.0f, 224.0f, clampf(calm, 0.0f, 1.0f));
        *b = lerpf(138.0f, 198.0f, clampf(calm, 0.0f, 1.0f));
        *ar = 66.0f; *ag = 236.0f; *ab = 204.0f;
        break;
    case EMO_HAPPY:
        /* Radiant joyful Pac-Man sunshine gold! */
        *r = 255.0f; *g = 224.0f; *b = 44.0f;
        *ar = 255.0f; *ag = 206.0f; *ab = 64.0f;
        break;
    case EMO_STRESSED:
        /* Electric comforting lavender-violet */
        *r = lerpf(154.0f, 186.0f, clampf(stress, 0.0f, 1.0f));
        *g = lerpf(126.0f, 108.0f, clampf(stress, 0.0f, 1.0f));
        *b = 255.0f;
        *ar = 192.0f; *ag = 128.0f; *ab = 255.0f;
        break;
    case EMO_ANGRY:
        /* Fiery expressive coral-red that glows with your rant */
        *r = 255.0f;
        *g = lerpf(118.0f, 76.0f, clampf(stress, 0.0f, 1.0f));
        *b = lerpf(78.0f,  60.0f, clampf(stress, 0.0f, 1.0f));
        *ar = 255.0f; *ag = 104.0f; *ab = 58.0f;
        break;
    case EMO_SAD:
        /* Soft comforting pastel sky-blue */
        *r = 100.0f; *g = 184.0f; *b = 255.0f;
        *ar = 112.0f; *ag = 194.0f; *ab = 255.0f;
        break;
    case EMO_QUIET:
    default:
        /* Iconic classic Chomp Pac-Man bright golden yellow! */
        *r = 255.0f; *g = 206.0f; *b = 22.0f;
        *ar = 255.0f; *ag = 194.0f; *ab = 62.0f;
        break;
    }
}

void vb_spawn_part(ptype_t type, uint8_t col, float x, float y, float vx, float vy, float life, float size)
{
    int slot = -1;
    float oldest = -1.0f;
    for (int i = 0; i < MAX_PARTS; i++) {
        if (V.parts[i].type == PT_NONE) { slot = i; break; }
        if (V.parts[i].age > oldest) { oldest = V.parts[i].age; slot = i; }
    }
    if (slot < 0) return;
    V.parts[slot] = (part_t){
        .type = (uint8_t)type,
        .col = col,
        .x = x, .y = y, .vx = vx, .vy = vy,
        .age = 0.0f, .life = life,
        .size = size, .phase = frand_range(0.0f, 6.28f),
    };
}

void vb_trigger_nod(float amp)
{
    V.nod_t = 0.52f;
    V.nod_amp = clampf(amp, 0.45f, 1.35f);
    V.save.nods_given++;
    V.save_dirty = true;
}

static float duration_for_action(act_t a)
{
    switch (a) {
    case ACT_PUNCHBAG:        return 5.4f;
    case ACT_COOL_FAN:        return 5.6f;
    case ACT_WIND_BLAST:      return 3.8f;
    case ACT_BALLOON_POP:     return 5.2f;
    case ACT_BREATHE:         return 9.2f;   /* Full slow calming breath cycle */
    case ACT_JUGGLE:          return 5.8f;
    case ACT_TEA_TIME:        return 5.6f;
    case ACT_SCREEN_HUG:      return 5.0f;
    case ACT_UMBRELLA:        return 6.0f;
    case ACT_FLOWER_POP:      return 5.8f;
    case ACT_DISCO_DANCE:     return 5.6f;
    case ACT_HANDSTAND:       return 5.4f;
    case ACT_TABLE_FLIP:      return 5.2f;
    case ACT_STEAM_WHISTLE:   return 5.0f;
    case ACT_KARATE_CHOP:     return 5.4f;
    case ACT_VOLCANO_POP:     return 5.4f;
    case ACT_SMASH_PILLOW:    return 5.4f;
    case ACT_BUBBLE_WRAP:     return 5.8f;
    case ACT_SPA_CUCUMBERS:   return 6.0f;
    case ACT_CAT_EARS:        return 5.6f;
    case ACT_CLOUD_NAP:       return 6.0f;
    case ACT_MAGIC_HAT:       return 5.6f;
    case ACT_BLANKET_BURRITO: return 5.8f;
    case ACT_HOT_COCOA:       return 5.8f;
    case ACT_TEDDY_HUG:       return 5.6f;
    case ACT_FIREFLIES:       return 6.0f;
    case ACT_PEEKABOO:        return 5.4f;
    case ACT_SKATEBOARD:      return 5.4f;
    case ACT_PIZZA_SLICE:     return 5.4f;
    case ACT_ROCKET_ZOOM:     return 5.8f;
    case ACT_BUBBLE_BLOW:     return 5.6f;
    case ACT_CROWN_BOW:       return 5.4f;
    default:                  return 0.0f;
    }
}

void vb_start_action(act_t a)
{
    if (a <= ACT_NONE || a >= ACT_COUNT) return;
    V.act = a;
    V.last_act = a;
    V.recent_acts[V.recent_head] = a;
    V.recent_head = (V.recent_head + 1) % 6;
    V.queued_act = ACT_NONE;
    V.act_t = 0.0f;
    V.act_dur = duration_for_action(a);
    V.act_delay = 0.0f;
    V.action_p0 = 0.0f;
    V.action_step = 0;
    V.save.tricks_shown++;
    V.save.tricks_mask |= (1u << (int)(a - 1));
    V.save_dirty = true;
}

static bool was_recent(act_t a)
{
    for (int i = 0; i < 6; i++) if (V.recent_acts[i] == a) return true;
    return false;
}

static act_t pick_action_for_emo(emo_state_t e)
{
    /* 8 distinct contextual cheer-up routines per emotion + 6-slot non-repeating memory! */
    static const act_t POOL[EMO_COUNT][8] = {
        [EMO_QUIET]    = {ACT_DISCO_DANCE, ACT_HANDSTAND, ACT_SKATEBOARD, ACT_PIZZA_SLICE,
                          ACT_ROCKET_ZOOM, ACT_BUBBLE_BLOW, ACT_CROWN_BOW, ACT_MAGIC_HAT},
        [EMO_CALM]     = {ACT_TEA_TIME, ACT_BREATHE, ACT_SPA_CUCUMBERS, ACT_CLOUD_NAP,
                          ACT_FIREFLIES, ACT_BUBBLE_BLOW, ACT_CAT_EARS, ACT_HOT_COCOA},
        [EMO_HAPPY]    = {ACT_DISCO_DANCE, ACT_HANDSTAND, ACT_SKATEBOARD, ACT_PIZZA_SLICE,
                          ACT_ROCKET_ZOOM, ACT_CROWN_BOW, ACT_JUGGLE, ACT_MAGIC_HAT},
        [EMO_STRESSED] = {ACT_BREATHE, ACT_BUBBLE_WRAP, ACT_SPA_CUCUMBERS, ACT_CAT_EARS,
                          ACT_CLOUD_NAP, ACT_MAGIC_HAT, ACT_JUGGLE, ACT_TEA_TIME},
        [EMO_ANGRY]    = {ACT_PUNCHBAG, ACT_TABLE_FLIP, ACT_STEAM_WHISTLE, ACT_KARATE_CHOP,
                          ACT_VOLCANO_POP, ACT_SMASH_PILLOW, ACT_COOL_FAN, ACT_BALLOON_POP},
        [EMO_SAD]      = {ACT_SCREEN_HUG, ACT_BLANKET_BURRITO, ACT_HOT_COCOA, ACT_TEDDY_HUG,
                          ACT_FIREFLIES, ACT_PEEKABOO, ACT_UMBRELLA, ACT_FLOWER_POP},
    };
    const act_t *p = POOL[(e >= 0 && e < EMO_COUNT) ? e : EMO_CALM];
    int start = (int)(plat_rand() % 8u);
    for (int i = 0; i < 8; i++) {
        act_t cand = p[(start + i) % 8];
        if (!was_recent(cand)) return cand;
    }
    return p[start];
}

static void apply_algo_cfg(bool do_save)
{
    V.save.mic_sens = (uint8_t)(V.save.algo.mic_gain <= 2 ? 0 : (V.save.algo.mic_gain >= 4 ? 2 : 1));
    plat_set_algo_cfg(&V.save.algo);
    V.save_dirty = true;
    if (do_save) {
        V.save.magic = VB_SAVE_MAGIC;
        V.save.version = VB_SAVE_VER;
        plat_save(&V.save, sizeof(V.save));
        V.save_dirty = false;
    }
}

static void save_now(void)
{
    V.save.magic = VB_SAVE_MAGIC;
    V.save.version = VB_SAVE_VER;
    plat_save(&V.save, sizeof(V.save));
    V.save_dirty = false;
}

void game_init(void)
{
    memset(&V, 0, sizeof(V));
    vb_init_geometry();
    init_static_palette();

    vb_save_t ld;
    memset(&ld, 0, sizeof(ld));
    size_t got = plat_load(&ld, sizeof(ld));
    if (got >= offsetof(vb_save_t, algo) && ld.magic == VB_SAVE_MAGIC && ld.version >= 1 && ld.version <= VB_SAVE_VER) {
        V.save = ld;
        if (V.save.mic_sens > 2) V.save.mic_sens = 1;
        if (ld.version < 2 || got < sizeof(ld) || V.save.algo.mic_gain < 1 || V.save.algo.mic_gain > 5) {
            emo_algo_preset(ALGO_PRESET_BALANCED, &V.save.algo);
            V.save.algo.mic_gain = (uint8_t)(V.save.mic_sens == 0 ? 1 : (V.save.mic_sens == 2 ? 5 : 3));
        }
        if (ld.version < 3) V.save.tricks_mask &= 0xFFFFu;
    } else {
        V.save.magic = VB_SAVE_MAGIC;
        V.save.version = VB_SAVE_VER;
        V.save.mic_sens = 1;
        emo_algo_preset(ALGO_PRESET_BALANCED, &V.save.algo);
    }
    V.save.sessions++;
    V.save_dirty = true;
    apply_algo_cfg(false);

    V.R = 43.0f;
    V.scale = 1.0f;
    V.sq_x = 1.0f;
    V.sq_y = 1.0f;
    V.eye_open = 1.0f;
    V.blink_cd = 2.4f;
    V.gaze_cd = 1.8f;
    V.cur_r = V.tgt_r = 255.0f;
    V.cur_g = V.tgt_g = 206.0f;
    V.cur_b = V.tgt_b = 22.0f;
    V.aura_r = 255.0f; V.aura_g = 194.0f; V.aura_b = 62.0f;
    V.emo.emo = EMO_QUIET;
    V.emo.calmness = 0.75f;
    V.pal_gen = 1;
    vb_update_palette();
    save_now();
}

void game_post(const game_ev_t *e)
{
    if (!e) return;
    plat_lock();
    int nxt = (s_qh + 1) % QLEN;
    if (nxt != s_qt) {
        s_q[s_qh] = *e;
        s_qh = nxt;
    }
    plat_unlock();
}

void game_post_simple(ev_type_t type, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)type, .a = (int16_t)a, .b = (int16_t)b};
    game_post(&e);
}

static bool pop_ev(game_ev_t *out)
{
    plat_lock();
    bool ok = (s_qt != s_qh);
    if (ok) {
        *out = s_q[s_qt];
        s_qt = (s_qt + 1) % QLEN;
    }
    plat_unlock();
    return ok;
}

static void cycle_algo_preset(void)
{
    algo_preset_t nxt = (algo_preset_t)(((int)V.save.algo.preset + 1) % 4);
    emo_algo_preset(nxt, &V.save.algo);
    apply_algo_cfg(true);
}

static void handle_algo_tap(float x, float y)
{
    /* Bottom DONE button (y = 186..210) */
    if (y >= 184.0f) {
        V.ui = UI_BUDDY;
        V.ui_t = 0.0f;
        return;
    }
    /* Preset + Re-Zero row (y = 158..183) */
    if (y >= 158.0f) {
        if (x < 130.0f) {
            cycle_algo_preset();
        } else {
            plat_reset_voice_baseline();
            vb_trigger_nod(0.85f);
        }
        return;
    }
    /* 4 live algorithm stepper rows: GAIN (y=54), STRESS (y=80), PITCH (y=106), SPEED (y=132) */
    if (y >= 50.0f && y < 156.0f) {
        int row = (int)((y - 52.0f) / 26.0f);
        if (row < 0) row = 0;
        if (row > 3) row = 3;
        uint8_t *fields[4] = {
            &V.save.algo.mic_gain,
            &V.save.algo.stress_bias,
            &V.save.algo.pitch_react,
            &V.save.algo.smoothing,
        };
        int cur = (int)(*fields[row]);
        if (x >= 78.0f && x < 114.0f) {
            /* '-' button */
            if (cur > 1) {
                *fields[row] = (uint8_t)(cur - 1);
                V.save.algo.preset = ALGO_PRESET_CUSTOM;
                apply_algo_cfg(true);
            }
        } else if (x >= 160.0f && x <= 198.0f) {
            /* '+' button */
            if (cur < 5) {
                *fields[row] = (uint8_t)(cur + 1);
                V.save.algo.preset = ALGO_PRESET_CUSTOM;
                apply_algo_cfg(true);
            }
        } else if (x >= 114.0f && x < 160.0f) {
            /* Direct tap on one of the 5 level segments! */
            int lv = 1 + (int)((x - 114.0f) * 5.0f / 46.0f);
            if (lv < 1) lv = 1;
            if (lv > 5) lv = 5;
            *fields[row] = (uint8_t)lv;
            V.save.algo.preset = ALGO_PRESET_CUSTOM;
            apply_algo_cfg(true);
        }
    }
}

static void handle_menu_tap(float x, float y)
{
    if (V.ui == UI_ALGO) {
        handle_algo_tap(x, y);
        return;
    }
    if (V.ui == UI_STATS) {
        /* Tap anywhere near bottom BACK pill or outside to return */
        if (y > 168.0f || y < 38.0f) { V.ui = UI_MENU; V.ui_t = 0.0f; }
        return;
    }
    /* 5 compact centered rows inside circular safe zone (x=48..184, y=52..182, step=26) */
    if (x < 40.0f || x > 192.0f || y < 48.0f) {
        V.ui = UI_BUDDY;
        return;
    }
    int row = (int)((y - 50.0f) / 26.0f);
    if (row == 0) {
        /* Open Live Algorithm Tuner */
        V.ui = UI_ALGO;
        V.ui_t = 0.0f;
    } else if (row == 1) {
        /* Instant funny cheer-up trick! */
        V.ui = UI_BUDDY;
        act_t a = pick_action_for_emo(V.emo.emo);
        vb_start_action(a);
    } else if (row == 2) {
        /* Open visual Mood Log stats */
        V.ui = UI_STATS;
        V.ui_t = 0.0f;
    } else if (row == 3) {
        /* Reset speaker voice baseline */
        plat_reset_voice_baseline();
        V.ui = UI_BUDDY;
        vb_trigger_nod(0.9f);
        for (int i = 0; i < 6; i++) {
            float a = i * (PI_F * 2.0f / 6.0f);
            vb_spawn_part(PT_SPARK, P_CYAN, V.x, V.y, cosf(a) * 34.0f, sinf(a) * 34.0f, 0.8f, 2.0f);
        }
    } else if (row == 4) {
        /* Return to Retro Cartridge Library */
        save_now();
        plat_open_library();
    } else {
        V.ui = UI_BUDDY;
    }
}

static void process_events(void)
{
    game_ev_t e;
    while (pop_ev(&e)) {
        switch (e.type) {
        case EV_PWR_HOLD:
            save_now();
            plat_power_off();
            break;

        case EV_PWR_TAP:
            /* 2nd hardware button click -> open/close Live Emotion Algorithm Tuner! */
            if (V.ui == UI_BUDDY) { V.ui = UI_ALGO; V.ui_t = 0.0f; }
            else { V.ui = UI_BUDDY; V.ui_t = 0.0f; }
            break;

        case EV_BOOT_UP:
            if (V.ui == UI_ALGO) {
                /* 1-button quick preset cycle right inside the Algorithm Tuner! */
                cycle_algo_preset();
            } else if (V.ui != UI_BUDDY) {
                V.ui = UI_BUDDY;
            } else {
                /* Fun showcase button: trigger next hilarious cheer-up action! */
                act_t nxt = (act_t)(((int)V.last_act % (ACT_COUNT - 1)) + 1);
                vb_start_action(nxt);
            }
            break;

        case EV_TRICK:
            V.ui = UI_BUDDY;
            if (e.a > ACT_NONE && e.a < ACT_COUNT) vb_start_action((act_t)e.a);
            else vb_start_action(pick_action_for_emo(V.emo.emo));
            break;

        case EV_SIM_EMO:
            if (e.a >= 0 && e.a < EMO_COUNT) {
                V.sim_emo = (emo_state_t)e.a;
                V.sim_timer = e.b > 0 ? (float)e.b * 0.1f : 4.0f;
            }
            break;

        case EV_SET_PRESET:
            if (e.a >= 0 && e.a < 4) {
                emo_algo_preset((algo_preset_t)e.a, &V.save.algo);
                apply_algo_cfg(false);
            }
            break;

        case EV_TOUCH_DOWN:
            V.touch_down = true;
            V.tx0 = V.tx = e.x;
            V.ty0 = V.ty = e.y;
            V.touch_dur = 0.0f;
            V.rub_dist = 0.0f;
            break;

        case EV_TOUCH_MOVE:
            if (V.touch_down) {
                float dx = e.x - V.tx, dy = e.y - V.ty;
                float d = hypotf(dx, dy);
                V.tx = e.x;
                V.ty = e.y;
                if (V.ui == UI_BUDDY) {
                    /* Look toward finger & detect affectionate petting rubs on buddy! */
                    float bx = LC + V.x, by = LC + V.y;
                    if (hypotf(e.x - bx, e.y - by) < V.R * 1.45f) {
                        V.rub_dist += d;
                        V.gaze_tx = clampf((e.x - bx) / 40.0f, -1.0f, 1.0f);
                        V.gaze_ty = clampf((e.y - by) / 40.0f, -1.0f, 1.0f);
                        if (V.rub_dist > 14.0f) {
                            V.purr_t = 0.9f;
                            V.blush = clampf(V.blush + 0.18f, 0.0f, 1.0f);
                            V.rub_dist = 0.0f;
                            V.save.pets_received++;
                            V.save_dirty = true;
                            vb_spawn_part(PT_HEART, P_HEART,
                                          V.x + frand_range(-24.0f, 24.0f),
                                          V.y - V.R * 0.7f,
                                          frand_range(-10.0f, 10.0f), -26.0f, 1.4f, 1.0f);
                        }
                    }
                }
            }
            break;

        case EV_TOUCH_UP:
            if (V.touch_down) {
                float moved = hypotf(e.x - V.tx0, e.y - V.ty0);
                V.touch_down = false;
                if (V.ui != UI_BUDDY) {
                    if (moved < 24.0f) handle_menu_tap(e.x, e.y);
                } else if (moved < 18.0f) {
                    /* Bottom menu pill tap (x=88..144, y=194..222) */
                    if (e.x >= 84.0f && e.x <= 148.0f && e.y >= 190.0f) {
                        V.ui = UI_MENU;
                        V.ui_t = 0.0f;
                    } else if (hypotf(e.x - (LC + V.x), e.y - (LC + V.y)) <= V.R * 1.3f) {
                        /* Cute boop / poke on buddy! Double-tap triggers a cheer-up trick! */
                        if (V.t - V.last_tap_t < 0.45f) {
                            vb_start_action(pick_action_for_emo(V.emo.emo));
                            V.last_tap_t = -10.0f;
                        } else {
                            V.last_tap_t = V.t;
                            V.poke_t = 0.65f;
                            V.hop_t = 0.35f;
                            V.blush = fmaxf(V.blush, 0.65f);
                            vb_spawn_part(PT_STAR, P_GOLD,
                                          V.x + frand_range(-20.0f, 20.0f), V.y - V.R * 0.8f,
                                          frand_range(-18.0f, 18.0f), -32.0f, 0.9f, 1.0f);
                        }
                    }
                }
            }
            break;
        default:
            break;
        }
    }
}

/* Update ongoing funny visual cheer-up actions and spawn their comedic props/particles */
static void tick_action(float dt)
{
    if (V.act == ACT_NONE) return;
    float prev_t = V.act_t;
    V.act_t += dt;
    float p = V.act_t;

    switch (V.act) {
    case ACT_PUNCHBAG:
        /* Step 0 (0.6..3.8s): 5 frantic comic punches on the speed-bag! */
        if (p > 0.7f && p < 3.7f) {
            int hit = (int)((p - 0.7f) / 0.55f) + 1;
            if (hit > V.action_step && hit <= 5) {
                V.action_step = hit;
                V.hop_t = 0.22f;
                /* Comic stars fly off bag! */
                for (int i = 0; i < 3; i++) {
                    vb_spawn_part(PT_STAR, (i & 1) ? P_GOLD : P_WHITE,
                                  18.0f, -44.0f,
                                  frand_range(20.0f, 65.0f), frand_range(-38.0f, 16.0f), 0.7f, 1.0f);
                }
            }
        }
        /* Final knockout punch sends bag flying at 3.75s! */
        if (prev_t <= 3.75f && p > 3.75f) {
            for (int i = 0; i < 8; i++) {
                float a = i * (2.0f * PI_F / 8.0f);
                vb_spawn_part(PT_STAR, (i & 1) ? P_YELLOW : P_CORAL,
                              24.0f, -44.0f, cosf(a) * 58.0f, sinf(a) * 58.0f, 0.95f, 1.3f);
            }
        }
        break;

    case ACT_COOL_FAN:
        /* Cool breezes + fluttering snowflakes + giant ice cube plop at 2.8s! */
        if (p > 0.5f && p < 3.4f && (int)(p * 9.0f) != (int)(prev_t * 9.0f)) {
            vb_spawn_part(PT_SNOW, P_CYAN,
                          V.x + 28.0f, V.y + frand_range(-20.0f, 18.0f),
                          frand_range(-78.0f, -42.0f), frand_range(-18.0f, 16.0f), 1.1f, 1.0f);
        }
        if (prev_t <= 2.9f && p > 2.9f) {
            V.shiver = 1.0f;
            for (int i = 0; i < 6; i++) {
                vb_spawn_part(PT_SNOW, P_WHITE,
                              V.x + frand_range(-28.0f, 28.0f), V.y - V.R - 6.0f,
                              frand_range(-26.0f, 26.0f), frand_range(-25.0f, -8.0f), 1.2f, 1.0f);
            }
        }
        if (p > 2.9f && p < 5.0f) V.shiver = 0.85f;
        break;

    case ACT_WIND_BLAST:
        /* Loud voice blasts buddy backward, peels off glass & gives cheeky salute */
        if (p < 1.5f && (int)(p * 12.0f) != (int)(prev_t * 12.0f)) {
            vb_spawn_part(PT_WAVE, P_WHITE,
                          -95.0f, frand_range(-56.0f, 56.0f),
                          190.0f, frand_range(-12.0f, 12.0f), 0.75f, 1.0f);
        }
        if (prev_t <= 2.7f && p > 2.7f) vb_trigger_nod(0.95f);
        break;

    case ACT_BALLOON_POP:
        /* Inflates anger balloon 0..2.7s -> MEGA POP at 2.75s -> rainbow confetti + ducks! */
        if (prev_t <= 2.75f && p > 2.75f) {
            V.hop_t = 0.35f;
            static const uint8_t CCOLS[6] = {P_RED, P_GOLD, P_MINT, P_CYAN, P_PINK, P_LAVENDER};
            for (int i = 0; i < 18; i++) {
                float a = frand_range(0.0f, 2.0f * PI_F);
                float sp = frand_range(28.0f, 88.0f);
                vb_spawn_part(PT_CONFETTI, CCOLS[i % 6],
                              0.0f, -38.0f, cosf(a) * sp, sinf(a) * sp - 18.0f, 1.8f, 1.0f);
            }
            vb_spawn_part(PT_DUCK, P_YELLOW, -14.0f, -38.0f, -24.0f, -48.0f, 2.1f, 1.0f);
            vb_spawn_part(PT_DUCK, P_YELLOW,  14.0f, -38.0f,  26.0f, -44.0f, 2.1f, 1.0f);
        }
        break;

    case ACT_BREATHE:
        /* Soothing visual breathing bubble: 0..3.6s inhale, 3.6..5.2s hold, 5.2..8.8s exhale */
        if (p > 5.2f && p < 8.6f && (int)(p * 5.0f) != (int)(prev_t * 5.0f)) {
            float a = frand_range(0.0f, 2.0f * PI_F);
            vb_spawn_part(PT_BUBBLE, P_MINT,
                          cosf(a) * 32.0f, sinf(a) * 32.0f,
                          cosf(a) * 18.0f, sinf(a) * 18.0f - 10.0f, 1.5f, 1.0f);
        }
        break;

    case ACT_JUGGLE:
        /* Clumsy 3-object juggling -> BONK on head at 3.25s -> blushing sheepish bow! */
        if (prev_t <= 3.25f && p > 3.25f) {
            V.hop_t = 0.28f;
            V.blush = 1.0f;
            for (int i = 0; i < 5; i++) {
                float a = frand_range(-2.6f, -0.5f);
                vb_spawn_part(PT_STAR, P_GOLD, 0.0f, -V.R - 2.0f, cosf(a) * 46.0f, sinf(a) * 46.0f, 1.1f, 1.0f);
            }
            vb_spawn_part(PT_DUCK, P_YELLOW, 2.0f, -V.R - 12.0f, 34.0f, -52.0f, 1.8f, 1.0f);
        }
        break;

    case ACT_TEA_TIME:
        /* Warm rising steam curls & cozy floating heart */
        if (p > 0.6f && p < 5.0f && (int)(p * 5.5f) != (int)(prev_t * 5.5f)) {
            vb_spawn_part(PT_STEAM, P_CREAM,
                          V.x + 28.0f + frand_range(-5.0f, 5.0f), V.y + 8.0f,
                          frand_range(-4.0f, 4.0f), -22.0f, 1.5f, 1.0f);
        }
        if (prev_t <= 3.0f && p > 3.0f) {
            V.blush = 0.85f;
            vb_spawn_part(PT_HEART, P_HEART, V.x + 26.0f, V.y - 6.0f, 6.0f, -24.0f, 1.8f, 1.2f);
        }
        break;

    case ACT_SCREEN_HUG:
        /* Squishes up against the circular glass with floating pink hearts! */
        if (p > 0.7f && p < 4.1f && (int)(p * 4.5f) != (int)(prev_t * 4.5f)) {
            float sx = (plat_rand() & 1) ? frand_range(-72.0f, -44.0f) : frand_range(44.0f, 72.0f);
            vb_spawn_part(PT_HEART, (plat_rand() & 1) ? P_HEART : P_PINK,
                          sx, frand_range(-34.0f, 34.0f),
                          frand_range(-8.0f, 8.0f), -22.0f, 1.5f, 1.2f);
        }
        V.blush = fmaxf(V.blush, 0.9f);
        break;

    case ACT_UMBRELLA:
        /* Soft rain 0..2.7s -> comic sneeze blows clouds at 2.8s -> vivid rainbow + smiling sun! */
        if (p < 2.6f && (int)(p * 11.0f) != (int)(prev_t * 11.0f)) {
            vb_spawn_part(PT_RAIN, P_SKY,
                          frand_range(-82.0f, 82.0f), -98.0f,
                          -12.0f, 92.0f, 1.8f, 1.0f);
        }
        if (prev_t <= 2.8f && p > 2.8f) {
            V.hop_t = 0.30f;
            for (int i = 0; i < 8; i++) {
                vb_spawn_part(PT_SPARK, (i & 1) ? P_YELLOW : P_WHITE,
                              0.0f, -18.0f, frand_range(-65.0f, 65.0f), frand_range(-75.0f, -20.0f), 1.1f, 1.0f);
            }
        }
        break;

    case ACT_FLOWER_POP:
        /* Tiny mournful violin 0..2.1s -> tosses it -> HUGE bouquet pop at 2.4s! */
        if (p > 0.3f && p < 2.0f && (int)(p * 3.0f) != (int)(prev_t * 3.0f)) {
            vb_spawn_part(PT_NOTE, P_SKY, V.x + 28.0f, V.y - 16.0f, 12.0f, -20.0f, 1.2f, 1.0f);
        }
        if (prev_t <= 2.45f && p > 2.45f) {
            V.hop_t = 0.32f;
            V.blush = 0.85f;
            static const uint8_t PCOLS[4] = {P_PINK, P_YELLOW, P_CORAL, P_LAVENDER};
            for (int i = 0; i < 10; i++) {
                float a = frand_range(-2.8f, -0.3f);
                vb_spawn_part(PT_PETAL, PCOLS[i & 3],
                              0.0f, -8.0f, cosf(a) * 52.0f, sinf(a) * 52.0f, 1.8f, 1.0f);
            }
        }
        break;

    case ACT_DISCO_DANCE:
        /* Funky Pac-Man hip wiggle + floating notes & sparkles! */
        if ((int)(p * 5.0f) != (int)(prev_t * 5.0f)) {
            static const uint8_t NCOLS[4] = {P_YELLOW, P_CYAN, P_PINK, P_MINT};
            vb_spawn_part(PT_NOTE, NCOLS[plat_rand() & 3],
                          V.x + frand_range(-42.0f, 42.0f), V.y - 26.0f,
                          frand_range(-16.0f, 16.0f), -30.0f, 1.4f, 1.0f);
        }
        break;

    case ACT_HANDSTAND:
        /* Flips upside down -> tumbles at 3.2s -> pops upright with proud star burst at 4.1s! */
        if (prev_t <= 4.1f && p > 4.1f) {
            V.hop_t = 0.32f;
            for (int i = 0; i < 8; i++) {
                float a = i * (2.0f * PI_F / 8.0f);
                vb_spawn_part(PT_STAR, (i & 1) ? P_GOLD : P_CYAN,
                              V.x, V.y, cosf(a) * 52.0f, sinf(a) * 52.0f, 1.0f, 1.1f);
            }
        }
        break;

    /* ---- 20 NEW COMEDY ACTION PARTICLE CHOREOGRAPHIES ---- */
    case ACT_TABLE_FLIP:
        if (prev_t <= 1.55f && p > 1.55f) {
            V.hop_t = 0.34f;
            for (int i = 0; i < 8; i++) {
                vb_spawn_part(PT_PAPER, (i & 1) ? P_WHITE : P_CREAM,
                              18.0f, 8.0f, frand_range(22.0f, 75.0f), frand_range(-88.0f, -34.0f), 1.9f, 1.0f);
            }
            for (int i = 0; i < 4; i++) {
                vb_spawn_part(PT_STAR, P_GOLD, 24.0f, 0.0f, frand_range(15.0f, 55.0f), frand_range(-55.0f, -15.0f), 0.9f, 1.0f);
            }
        }
        break;

    case ACT_STEAM_WHISTLE:
        if (p > 0.6f && p < 3.4f) {
            V.shiver = 0.9f;
            if ((int)(p * 14.0f) != (int)(prev_t * 14.0f)) {
                vb_spawn_part(PT_STEAM, P_WHITE, V.x - V.R - 2.0f, V.y - 6.0f, -68.0f, frand_range(-28.0f, -8.0f), 0.9f, 1.0f);
                vb_spawn_part(PT_STEAM, P_WHITE, V.x + V.R + 2.0f, V.y - 6.0f,  68.0f, frand_range(-28.0f, -8.0f), 0.9f, 1.0f);
                vb_spawn_part(PT_STEAM, P_CREAM, V.x, V.y - V.R - 14.0f, frand_range(-12.0f, 12.0f), -58.0f, 0.85f, 1.0f);
            }
        }
        break;

    case ACT_KARATE_CHOP:
        if (prev_t <= 1.75f && p > 1.75f) {
            V.hop_t = 0.30f;
            for (int i = 0; i < 8; i++) {
                float a = i * (2.0f * PI_F / 8.0f);
                vb_spawn_part(PT_STAR, (i & 1) ? P_GOLD : P_ORANGE,
                              24.0f, 4.0f, cosf(a) * 62.0f, sinf(a) * 62.0f, 0.9f, 1.2f);
            }
        }
        if (p > 2.4f && p < 4.2f) V.shiver = 0.5f;
        break;

    case ACT_VOLCANO_POP:
        if (p > 0.7f && p < 1.9f) V.shiver = 0.75f;
        if (p > 1.9f && p < 4.5f && (int)(p * 10.0f) != (int)(prev_t * 10.0f)) {
            static const uint8_t VCOLS[5] = {P_HEART, P_GOLD, P_CYAN, P_PINK, P_LIME};
            uint8_t vc = VCOLS[plat_rand() % 5u];
            vb_spawn_part((plat_rand() & 1) ? PT_HEART : PT_STAR, vc,
                          V.x + frand_range(-6.0f, 6.0f), V.y - V.R - 18.0f,
                          frand_range(-42.0f, 42.0f), frand_range(-78.0f, -44.0f), 1.6f, 1.15f);
        }
        break;

    case ACT_SMASH_PILLOW:
        if (prev_t <= 2.2f && p > 2.2f) {
            V.hop_t = 0.32f;
            for (int i = 0; i < 18; i++) {
                float a = frand_range(0.0f, 2.0f * PI_F);
                float sp = frand_range(24.0f, 76.0f);
                vb_spawn_part(PT_FEATHER, (i & 1) ? P_WHITE : P_CREAM,
                              12.0f, 0.0f, cosf(a) * sp, sinf(a) * sp - 24.0f, 2.3f, 1.0f);
            }
        }
        break;

    case ACT_BUBBLE_WRAP:
        if (p > 0.6f && p < 4.6f) {
            int pop_n = (int)((p - 0.6f) / 0.42f) + 1;
            if (pop_n > V.action_step && pop_n <= 9) {
                V.action_step = pop_n;
                int bi = pop_n - 1;
                float bx = -24.0f + (float)(bi % 3) * 24.0f;
                float by = -62.0f + (float)(bi / 3) * 18.0f;
                for (int i = 0; i < 4; i++) {
                    float a = i * (PI_F * 0.5f) + 0.4f;
                    vb_spawn_part(PT_SPARK, (i & 1) ? P_CYAN : P_WHITE, bx, by, cosf(a) * 32.0f, sinf(a) * 32.0f, 0.55f, 1.0f);
                }
            }
        }
        break;

    case ACT_SPA_CUCUMBERS:
        if ((int)(p * 4.0f) != (int)(prev_t * 4.0f)) {
            vb_spawn_part(PT_STEAM, P_MINT,
                          frand_range(-52.0f, 52.0f), 46.0f,
                          frand_range(-6.0f, 6.0f), -22.0f, 1.8f, 1.0f);
        }
        break;

    case ACT_CAT_EARS:
        if (p > 1.0f && p < 4.5f && (int)(p * 3.0f) != (int)(prev_t * 3.0f)) {
            vb_spawn_part(PT_HEART, P_PINK, V.x + frand_range(-20.0f, 20.0f), V.y - V.R - 4.0f,
                          frand_range(-10.0f, 10.0f), -22.0f, 1.2f, 1.0f);
        }
        break;

    case ACT_CLOUD_NAP:
        if (p > 1.4f && (int)(p * 3.0f) != (int)(prev_t * 3.0f)) {
            vb_spawn_part(PT_STAR, (plat_rand() & 1) ? P_LAVENDER : P_SKY,
                          V.x + frand_range(-24.0f, 24.0f), V.y - V.R,
                          frand_range(-6.0f, 14.0f), -20.0f, 1.8f, 1.0f);
        }
        break;

    case ACT_MAGIC_HAT:
        if (prev_t <= 2.3f && p > 2.3f) {
            V.hop_t = 0.28f;
            for (int i = 0; i < 10; i++) {
                float a = i * (2.0f * PI_F / 10.0f);
                vb_spawn_part(PT_STAR, (i & 1) ? P_GOLD : P_LAVENDER,
                              V.x, V.y - V.R - 22.0f, cosf(a) * 48.0f, sinf(a) * 48.0f - 10.0f, 1.2f, 1.15f);
            }
        }
        break;

    case ACT_BLANKET_BURRITO:
        V.blush = fmaxf(V.blush, 0.85f);
        if ((int)(p * 3.2f) != (int)(prev_t * 3.2f)) {
            vb_spawn_part(PT_HEART, (plat_rand() & 1) ? P_HEART : P_CORAL,
                          V.x + frand_range(-26.0f, 26.0f), V.y - V.R * 0.6f,
                          frand_range(-8.0f, 8.0f), -22.0f, 1.5f, 1.0f);
        }
        break;

    case ACT_HOT_COCOA:
        if (p > 0.6f && (int)(p * 5.0f) != (int)(prev_t * 5.0f)) {
            vb_spawn_part(PT_STEAM, P_CREAM, V.x + 26.0f + frand_range(-6.0f, 6.0f), V.y + 4.0f,
                          frand_range(-5.0f, 5.0f), -24.0f, 1.4f, 1.0f);
        }
        if (prev_t <= 2.6f && p > 2.6f) {
            V.hop_t = 0.24f;
            vb_spawn_part(PT_HEART, P_HEART, V.x + 24.0f, V.y - 8.0f, 4.0f, -22.0f, 1.8f, 1.2f);
        }
        break;

    case ACT_TEDDY_HUG:
        V.blush = fmaxf(V.blush, 0.9f);
        if (p > 0.8f && (int)(p * 4.0f) != (int)(prev_t * 4.0f)) {
            vb_spawn_part(PT_HEART, (plat_rand() & 1) ? P_HEART : P_PINK,
                          V.x + frand_range(-28.0f, 28.0f), V.y - 12.0f,
                          frand_range(-10.0f, 10.0f), -24.0f, 1.5f, 1.15f);
        }
        break;

    case ACT_FIREFLIES:
        if ((int)(p * 6.0f) != (int)(prev_t * 6.0f)) {
            float a = frand_range(0.0f, 2.0f * PI_F);
            float rad = frand_range(46.0f, 82.0f);
            vb_spawn_part(PT_FIREFLY, (plat_rand() & 1) ? P_LEMON : P_GOLD,
                          cosf(a) * rad, sinf(a) * rad,
                          -sinf(a) * 26.0f, cosf(a) * 26.0f, 1.6f, 1.0f);
        }
        if (prev_t <= 3.6f && p > 3.6f) {
            vb_spawn_part(PT_HEART, P_GOLD, V.x, V.y - 16.0f, 0.0f, -24.0f, 1.8f, 1.3f);
        }
        break;

    case ACT_PEEKABOO:
        if ((prev_t <= 1.7f && p > 1.7f) || (prev_t <= 3.9f && p > 3.9f)) {
            V.hop_t = 0.30f;
            V.blush = 0.95f;
            for (int i = 0; i < 6; i++) {
                float a = i * (2.0f * PI_F / 6.0f);
                vb_spawn_part(PT_STAR, (i & 1) ? P_YELLOW : P_PINK,
                              V.x, V.y, cosf(a) * 54.0f, sinf(a) * 54.0f, 0.9f, 1.1f);
            }
        }
        break;

    case ACT_SKATEBOARD:
        if (prev_t <= 2.2f && p > 2.2f) {
            for (int i = 0; i < 6; i++) {
                vb_spawn_part(PT_SPARK, (i & 1) ? P_CYAN : P_GOLD,
                              V.x, V.y + V.R + 6.0f, frand_range(-38.0f, 38.0f), frand_range(-32.0f, 8.0f), 0.9f, 1.0f);
            }
        }
        break;

    case ACT_PIZZA_SLICE:
        if (prev_t <= 2.3f && p > 2.3f) {
            V.hop_t = 0.26f;
            V.blush = 0.9f;
            for (int i = 0; i < 5; i++) {
                vb_spawn_part(PT_STAR, P_YELLOW, V.x + frand_range(-20.0f, 20.0f), V.y - V.R * 0.7f,
                              frand_range(-20.0f, 20.0f), -30.0f, 1.1f, 1.0f);
            }
        }
        break;

    case ACT_ROCKET_ZOOM:
        if (p > 0.7f && p < 3.9f && (int)(p * 16.0f) != (int)(prev_t * 16.0f)) {
            vb_spawn_part(PT_FLAME, (plat_rand() & 1) ? P_ORANGE : P_YELLOW,
                          V.x + frand_range(-6.0f, 6.0f), V.y + V.R * 0.6f,
                          frand_range(-18.0f, 18.0f), 36.0f, 0.65f, 1.0f);
            if (plat_rand() & 1) {
                vb_spawn_part(PT_STAR, P_WHITE, V.x, V.y, frand_range(-20.0f, 20.0f), frand_range(-20.0f, 20.0f), 0.8f, 1.0f);
            }
        }
        break;

    case ACT_BUBBLE_BLOW:
        if (p > 0.7f && p < 3.5f && (int)(p * 6.5f) != (int)(prev_t * 6.5f)) {
            vb_spawn_part(PT_BUBBLE, (plat_rand() & 1) ? P_CYAN : P_PINK,
                          V.x + 28.0f, V.y - 6.0f,
                          frand_range(8.0f, 34.0f), frand_range(-36.0f, -14.0f), 1.8f, 1.0f);
        }
        if (prev_t <= 4.1f && p > 4.1f) {
            V.hop_t = 0.25f;
            for (int i = 0; i < 6; i++) {
                float a = i * (2.0f * PI_F / 6.0f);
                vb_spawn_part(PT_SPARK, (i & 1) ? P_CYAN : P_WHITE, V.x, V.y, cosf(a) * 38.0f, sinf(a) * 38.0f, 0.75f, 1.0f);
            }
        }
        break;

    case ACT_CROWN_BOW:
        if (prev_t <= 3.7f && p > 3.7f) {
            V.hop_t = 0.26f;
            vb_spawn_part(PT_STAR, P_GOLD, V.x - 16.0f, V.y - V.R - 14.0f, -16.0f, -24.0f, 1.0f, 1.1f);
            vb_spawn_part(PT_STAR, P_GOLD, V.x + 16.0f, V.y - V.R - 14.0f,  16.0f, -24.0f, 1.0f, 1.1f);
        }
        break;

    default:
        break;
    }

    if (V.act_t >= V.act_dur) {
        V.act = ACT_NONE;
        V.act_t = 0.0f;
        V.act_cooldown = 2.6f;
    }
}

static void tick_particles(float dt)
{
    for (int i = 0; i < MAX_PARTS; i++) {
        part_t *p = &V.parts[i];
        if (p->type == PT_NONE) continue;
        p->age += dt;
        if (p->age >= p->life) { p->type = PT_NONE; continue; }
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        if (p->type == PT_CONFETTI || p->type == PT_PETAL || p->type == PT_PAPER) {
            p->vy += 42.0f * dt;
            p->vx += sinf(V.t * 8.0f + p->phase) * 28.0f * dt;
        } else if (p->type == PT_FEATHER) {
            p->vy += 12.0f * dt;
            p->vx += sinf(V.t * 5.0f + p->phase) * 34.0f * dt;
        } else if (p->type == PT_DUCK) {
            p->vy += 95.0f * dt;
        } else if (p->type == PT_STEAM || p->type == PT_BUBBLE || p->type == PT_HEART || p->type == PT_NOTE || p->type == PT_FIREFLY) {
            p->x += sinf(V.t * 4.5f + p->phase) * 14.0f * dt;
        } else if (p->type == PT_SWEAT) {
            p->vy += 55.0f * dt;
        }
    }
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    if (dt < 0.001f) dt = 0.001f;
    if (dt > 0.08f)  dt = 0.08f;
    V.t = t;
    V.ui_t += dt;
    if (m) V.motion = *m;

    process_events();

    /* 1. Pull live voice emotion DSP snapshot */
    emo_snapshot_t snap;
    if (plat_get_emotion(&snap)) {
        V.emo = snap;
    }

    /* Optional debug/sim override */
    if (V.sim_timer > 0.0f) {
        V.sim_timer -= dt;
        V.emo.emo = V.sim_emo;
        V.emo.speaking = (V.sim_emo != EMO_QUIET);
        if (V.sim_emo == EMO_ANGRY) {
            V.emo.volume = 0.86f; V.emo.stress = 0.90f; V.emo.calmness = 0.10f; V.emo.arousal = 0.92f;
        } else if (V.sim_emo == EMO_STRESSED) {
            V.emo.volume = 0.60f; V.emo.stress = 0.82f; V.emo.calmness = 0.18f; V.emo.arousal = 0.78f;
        } else if (V.sim_emo == EMO_SAD) {
            V.emo.volume = 0.25f; V.emo.stress = 0.32f; V.emo.calmness = 0.45f; V.emo.valence = -0.68f;
        } else if (V.sim_emo == EMO_HAPPY) {
            V.emo.volume = 0.56f; V.emo.stress = 0.12f; V.emo.calmness = 0.74f; V.emo.valence = 0.82f;
        } else if (V.sim_emo == EMO_CALM) {
            V.emo.volume = 0.34f; V.emo.stress = 0.08f; V.emo.calmness = 0.92f; V.emo.valence = 0.35f;
        } else {
            V.emo.volume = 0.04f; V.emo.stress = 0.05f; V.emo.calmness = 0.85f;
        }
    }

    /* Track lifetime mood breakdown seconds */
    V.emo_sec_frac += dt;
    if (V.emo_sec_frac >= 1.0f) {
        V.emo_sec_frac -= 1.0f;
        if (V.emo.emo < EMO_COUNT) V.save.emo_secs[V.emo.emo]++;
        V.save_acc_s += 1.0f;
        if (V.save_dirty && V.save_acc_s >= 30.0f) {
            V.save_acc_s = 0.0f;
            save_now();
        }
    }

    /* 2. React immediately to real-time voice DSP events! */
    if (V.act_cooldown > 0.0f) V.act_cooldown -= dt;
    if (V.shake_cd > 0.0f)     V.shake_cd -= dt;

    /* Supportive rhythmic head-nod when listening */
    if (V.emo.nod_seq != V.last_nod_seq) {
        V.last_nod_seq = V.emo.nod_seq;
        vb_trigger_nod(0.75f + 0.35f * V.emo.volume);
        if (V.emo.emo == EMO_STRESSED) {
            vb_spawn_part(PT_SWEAT, P_SKY, V.x + V.R * 0.72f, V.y - V.R * 0.55f, 10.0f, -10.0f, 0.9f, 1.0f);
        }
    }

    /* Sudden loud shout blast -> immediate comedic recoil / wind-blast! */
    if (V.emo.shout_seq != V.last_shout_seq) {
        V.last_shout_seq = V.emo.shout_seq;
        V.wind_t = 0.75f;
        for (int i = 0; i < 4; i++) {
            vb_spawn_part(PT_WAVE, P_CORAL, -82.0f, frand_range(-38.0f, 38.0f), 170.0f, 0.0f, 0.55f, 1.0f);
        }
        if (V.act == ACT_NONE && V.act_cooldown <= 0.0f && V.emo.talk_dur_s < 0.7f) {
            vb_start_action(ACT_WIND_BLAST);
        }
    }

    /* Big breathy sigh -> warm immediate empathetic comfort! */
    if (V.emo.sigh_seq != V.last_sigh_seq) {
        V.last_sigh_seq = V.emo.sigh_seq;
        vb_trigger_nod(0.85f);
        vb_spawn_part(PT_HEART, P_SKY, V.x, V.y - V.R * 0.7f, 0.0f, -20.0f, 1.5f, 1.1f);
        if (V.act == ACT_NONE && V.act_cooldown <= 0.0f) {
            V.queued_act = (V.last_act == ACT_SCREEN_HUG) ? ACT_UMBRELLA : ACT_SCREEN_HUG;
            V.act_delay = 0.55f;
        }
    }

    /* Laughter burst -> buddy giggles & dances! */
    if (V.emo.laugh_seq != V.last_laugh_seq) {
        V.last_laugh_seq = V.emo.laugh_seq;
        V.hop_t = 0.38f;
        V.blush = 0.85f;
        for (int i = 0; i < 5; i++) {
            vb_spawn_part(PT_STAR, P_YELLOW,
                          V.x + frand_range(-28.0f, 28.0f), V.y - V.R * 0.6f,
                          frand_range(-22.0f, 22.0f), -35.0f, 1.1f, 1.0f);
        }
        if (V.act == ACT_NONE && V.act_cooldown <= 0.0f) {
            V.queued_act = (V.last_act == ACT_DISCO_DANCE) ? ACT_HANDSTAND : ACT_DISCO_DANCE;
            V.act_delay = 0.40f;
        }
    }

    /* Completed venting phrase -> wait a beat after empathetic nod, then launch tailored cheer-up! */
    if (V.emo.phrase_seq != V.last_phrase_seq) {
        V.last_phrase_seq = V.emo.phrase_seq;
        V.save.vents_heard++;
        V.save_dirty = true;
        if (V.act == ACT_NONE && V.act_cooldown <= 0.0f && V.ui == UI_BUDDY) {
            V.queued_act = pick_action_for_emo(V.emo.phrase_emo);
            V.act_delay = 0.50f;
        }
    }

    /* Graceful interrupt: if user resumes venting mid-trick, return attention to them! */
    if (V.act != ACT_NONE && V.act != ACT_WIND_BLAST && V.act != ACT_BREATHE &&
        V.emo.speaking && V.emo.talk_dur_s > 0.55f && V.act_t > 1.8f) {
        V.act = ACT_NONE;
        V.act_t = 0.0f;
        vb_trigger_nod(0.75f);
    }

    /* Watch shake triggers a playful dizzy cheer-up trick */
    if (V.motion.valid && V.motion.shake > 1.35f && V.shake_cd <= 0.0f && V.ui == UI_BUDDY && V.act == ACT_NONE) {
        V.shake_cd = 3.0f;
        vb_start_action(pick_action_for_emo(V.emo.emo));
    }

    /* Launch queued cheer-up action after brief natural nod pause */
    if (V.queued_act != ACT_NONE && V.act == ACT_NONE) {
        if (V.emo.speaking) {
            V.act_delay = 0.45f;   /* Wait politely until you pause speaking! */
        } else {
            V.act_delay -= dt;
            if (V.act_delay <= 0.0f) vb_start_action(V.queued_act);
        }
    }

    /* 3. Smooth RGB Color Morphing toward current emotion (with soothing action tinting) */
    float tr, tg, tb, ar, ag, ab;
    target_rgb_for_emo(V.emo.emo, V.emo.calmness, V.emo.stress, &tr, &tg, &tb, &ar, &ag, &ab);
    if (V.act == ACT_BREATHE && V.act_t > 2.5f) {
        /* Visually guides buddy toward calm zen seafoam-mint as you exhale! */
        float k = clampf((V.act_t - 2.5f) / 4.0f, 0.0f, 0.85f);
        tr = lerpf(tr, 76.0f, k); tg = lerpf(tg, 230.0f, k); tb = lerpf(tb, 206.0f, k);
        ar = lerpf(ar, 76.0f, k); ag = lerpf(ag, 236.0f, k); ab = lerpf(ab, 212.0f, k);
    } else if (V.act == ACT_SCREEN_HUG || V.purr_t > 0.0f) {
        /* Warm affectionate coral-peach glow during hug/petting */
        tr = lerpf(tr, 255.0f, 0.35f); tg = lerpf(tg, 188.0f, 0.35f); tb = lerpf(tb, 146.0f, 0.35f);
    }
    V.tgt_r = tr; V.tgt_g = tg; V.tgt_b = tb;
    /* Smooth RGB color morph speed also respects smoothing knob (1=snappy .. 5=ultra-chill) */
    static const float COL_RATE[5] = {4.8f, 3.4f, 2.4f, 1.5f, 0.9f};
    int smi = (V.save.algo.smoothing >= 1 && V.save.algo.smoothing <= 5) ? (V.save.algo.smoothing - 1) : 2;
    float ck = 1.0f - expf(-dt * COL_RATE[smi]);
    V.cur_r  += (V.tgt_r - V.cur_r) * ck;
    V.cur_g  += (V.tgt_g - V.cur_g) * ck;
    V.cur_b  += (V.tgt_b - V.cur_b) * ck;
    V.aura_r += (ar - V.aura_r) * ck;
    V.aura_g += (ag - V.aura_g) * ck;
    V.aura_b += (ab - V.aura_b) * ck;

    /* 4. Tick active visual comedy action & particles */
    V.shiver = fmaxf(0.0f, V.shiver - dt * 2.2f);
    if (V.nod_t  > 0.0f) V.nod_t  = fmaxf(0.0f, V.nod_t  - dt);
    if (V.hop_t  > 0.0f) V.hop_t  = fmaxf(0.0f, V.hop_t  - dt);
    if (V.wind_t > 0.0f) V.wind_t = fmaxf(0.0f, V.wind_t - dt);
    if (V.purr_t > 0.0f) V.purr_t = fmaxf(0.0f, V.purr_t - dt);
    if (V.poke_t > 0.0f) V.poke_t = fmaxf(0.0f, V.poke_t - dt);
    tick_action(dt);
    tick_particles(dt);

    /* 5. Live Body Physics, Passive Voice Conformity, Nodding & Expressions */
    float target_x = 0.0f, target_y = 2.0f, target_th = 0.0f, target_scale = 1.0f;
    float target_sqx = 1.0f, target_sqy = 1.0f;

    /* Subtle IMU gravity lean so buddy feels physically alive inside the watch */
    if (V.motion.valid && V.act == ACT_NONE) {
        target_x  += clampf(V.motion.gx * 16.0f, -14.0f, 14.0f);
        target_y  += clampf(V.motion.gy * 10.0f, -10.0f, 10.0f);
        target_th += clampf(V.motion.gx * 0.14f, -0.15f, 0.15f);
    }

    /* Gentle breathing bob */
    float breath_hz = (V.emo.emo == EMO_STRESSED || V.emo.emo == EMO_ANGRY) ? 3.2f : 1.7f;
    target_y += sinf(t * breath_hz) * 2.2f;
    target_sqx += sinf(t * breath_hz) * 0.022f;
    target_sqy -= sinf(t * breath_hz) * 0.022f;

    /* Real-time voice conformity: tilt with pitch, lean in when soft, recoil when loud! */
    float lg_tgt = V.emo.speaking ? clampf(0.35f + V.emo.volume * 0.65f, 0.0f, 1.0f) : 0.0f;
    V.listen_glow += (lg_tgt - V.listen_glow) * (1.0f - expf(-dt * 9.0f));

    if (V.emo.speaking && V.act == ACT_NONE) {
        /* Attentive head tilt following speaker pitch contour */
        target_th += clampf(V.emo.pitch_st * 0.042f, -0.24f, 0.24f);
        if (V.emo.volume < 0.36f && (V.emo.emo == EMO_SAD || V.emo.emo == EMO_CALM)) {
            /* Lean in tenderly when you speak softly */
            target_scale = 1.09f;
            target_y += 3.0f;
        } else if (V.emo.volume > 0.72f) {
            /* Recoil & puff from loud venting volume! */
            float blast = (V.emo.volume - 0.72f) / 0.28f;
            target_x += blast * 11.0f;
            target_sqx -= blast * 0.16f;
            target_sqy += blast * 0.14f;
            V.shiver = fmaxf(V.shiver, blast * 0.75f);
        }
    }

    /* Empathetic head-nod squash & bounce! */
    if (V.nod_t > 0.0f) {
        float ph = (0.52f - V.nod_t) / 0.52f;
        float dip = sinf(ph * PI_F * 2.0f) * expf(-ph * 1.4f) * V.nod_amp;
        if (dip > 0.0f) {
            target_y   += dip * 10.5f;
            target_sqx += dip * 0.14f;
            target_sqy -= dip * 0.14f;
        }
    }
    if (V.hop_t > 0.0f) {
        float ph = (0.38f - V.hop_t) / 0.38f;
        float h = sinf(clampf(ph, 0.0f, 1.0f) * PI_F);
        target_y   -= h * 15.0f;
        target_sqx -= h * 0.09f;
        target_sqy += h * 0.11f;
    }
    if (V.poke_t > 0.0f) {
        float w = sinf(V.poke_t * 28.0f) * V.poke_t;
        target_sqx += w * 0.22f;
        target_sqy -= w * 0.22f;
    }
    if (V.purr_t > 0.0f) {
        target_sqx += 0.08f + sinf(t * 36.0f) * 0.035f;
        target_sqy -= 0.06f + sinf(t * 36.0f) * 0.035f;
    }

    /* Action-specific body choreography */
    float p = V.act_t;
    switch (V.act) {
    case ACT_PUNCHBAG:
        target_x = -12.0f;
        target_y = 14.0f;
        if (p > 0.6f && p < 3.9f) {
            float jab = fmaxf(0.0f, sinf((p - 0.6f) * 11.4f));
            target_x += jab * 15.0f;
            target_th = jab * 0.14f;
            target_sqx = 1.0f + jab * 0.10f;
            target_sqy = 1.0f - jab * 0.08f;
        } else if (p >= 3.9f) {
            target_x = 0.0f;
            target_y = 6.0f - fabsf(sinf(p * 8.0f)) * 7.0f;
        }
        break;
    case ACT_COOL_FAN:
        target_y = 10.0f;
        if (p > 2.9f) { target_sqx = 1.12f; target_sqy = 0.88f; }
        break;
    case ACT_WIND_BLAST:
        if (p < 1.5f) {
            float k = clampf(p / 0.35f, 0.0f, 1.0f);
            target_x = 34.0f * k;
            target_sqx = 1.0f - 0.28f * k;
            target_sqy = 1.0f + 0.22f * k;
            target_th = 0.20f * k;
        } else if (p < 2.6f) {
            float k = (p - 1.5f) / 1.1f;
            target_x = 34.0f * (1.0f - k);
            target_sqx = 0.82f + 0.18f * k;
            target_sqy = 1.14f - 0.14f * k;
        }
        break;
    case ACT_BALLOON_POP:
        target_y = 20.0f;
        if (p < 2.75f) {
            float puff = clampf(p / 2.75f, 0.0f, 1.0f);
            target_sqx = 1.0f + 0.14f * puff;
            target_sqy = 1.0f - 0.08f * puff;
        } else if (p < 3.4f) {
            target_y = 26.0f;
            target_sqx = 1.16f;
            target_sqy = 0.84f;
        }
        break;
    case ACT_BREATHE: {
        float k = 0.0f;
        if (p < 3.6f)      k = 0.5f - 0.5f * cosf((p / 3.6f) * PI_F);
        else if (p < 5.2f) k = 1.0f;
        else if (p < 8.8f) k = 0.5f + 0.5f * cosf(((p - 5.2f) / 3.6f) * PI_F);
        target_scale = 0.94f + 0.28f * k;
        target_y = 10.0f - 18.0f * k;
        target_sqx = 1.0f + 0.05f * k;
        target_sqy = 1.0f + 0.05f * k;
        break;
    }
    case ACT_JUGGLE:
        target_y = 18.0f;
        if (p < 3.25f) {
            target_th = sinf(p * 7.5f) * 0.14f;
        } else if (p < 4.0f) {
            target_y = 26.0f;
            target_sqx = 1.22f;
            target_sqy = 0.78f;
        } else {
            /* Sheepish proud bow */
            target_y = 22.0f;
            target_sqx = 1.08f;
            target_sqy = 0.90f;
        }
        break;
    case ACT_TEA_TIME:
        target_x = -12.0f;
        target_y = 8.0f;
        if (p > 2.2f && p < 3.4f) target_th = 0.12f;
        break;
    case ACT_SCREEN_HUG:
        if (p < 0.7f) {
            float k = p / 0.7f;
            target_scale = 1.0f + 0.48f * k;
            target_sqx = 1.0f + 0.14f * k;
            target_sqy = 1.0f - 0.08f * k;
        } else if (p < 4.1f) {
            float w = sinf(p * 4.5f);
            target_scale = 1.48f + 0.03f * w;
            target_sqx = 1.15f + 0.03f * w;
            target_sqy = 0.91f - 0.02f * w;
            target_th = sinf(p * 2.8f) * 0.07f;
        } else {
            float k = clampf((p - 4.1f) / 0.9f, 0.0f, 1.0f);
            target_scale = 1.48f - 0.48f * k;
            target_sqx = 1.14f - 0.14f * k;
            target_sqy = 0.92f + 0.08f * k;
        }
        break;
    case ACT_UMBRELLA:
        target_y = 16.0f;
        if (p > 2.4f && p < 2.8f) {
            /* Sneeze wind-up! */
            target_sqx = 0.86f; target_sqy = 1.16f; target_th = -0.15f;
        } else if (p >= 2.8f && p < 3.3f) {
            target_sqx = 1.20f; target_sqy = 0.82f; target_th = 0.16f;
        }
        break;
    case ACT_FLOWER_POP:
        target_y = 12.0f;
        if (p < 2.1f) {
            target_x = -8.0f;
            target_th = sinf(p * 5.0f) * 0.14f;
        } else {
            target_x = 0.0f;
            target_y = 14.0f - fabsf(sinf(p * 6.5f)) * 5.0f;
        }
        break;
    case ACT_DISCO_DANCE: {
        float beat = sinf(p * 10.5f);
        target_x = beat * 16.0f;
        target_y = 10.0f - fabsf(beat) * 9.0f;
        target_th = beat * 0.22f;
        target_sqx = 1.0f + fabsf(beat) * 0.10f;
        target_sqy = 1.0f - fabsf(beat) * 0.08f;
        break;
    }
    case ACT_HANDSTAND:
        if (p < 0.7f) {
            target_th = (p / 0.7f) * PI_F;
            target_y = 4.0f;
        } else if (p < 3.2f) {
            /* Wobbly upside-down handstand! */
            float wob = sinf((p - 0.7f) * 7.5f) * (0.14f + 0.08f * (p - 0.7f));
            target_th = PI_F + wob;
            target_x = wob * 28.0f;
            target_y = -6.0f;
            target_sqx = 0.94f;
            target_sqy = 1.07f;
        } else if (p < 4.1f) {
            /* Tumble somersault! */
            float k = (p - 3.2f) / 0.9f;
            target_th = PI_F + k * PI_F;
            target_y = 14.0f - sinf(k * PI_F) * 14.0f;
            target_sqx = 1.16f;
            target_sqy = 0.84f;
        } else {
            target_th = 0.0f;
            target_y = 4.0f;
        }
        break;

    /* ---- 20 NEW COMEDY ACTION BODY CHOREOGRAPHIES ---- */
    case ACT_TABLE_FLIP:
        target_x = -16.0f;
        target_y = 10.0f;
        if (p > 1.1f && p < 1.55f) {
            target_sqx = 1.14f; target_sqy = 0.86f; target_y = 16.0f;
        } else if (p >= 1.55f && p < 2.3f) {
            target_sqx = 0.88f; target_sqy = 1.14f; target_th = -0.18f; target_y = 0.0f;
        }
        break;
    case ACT_STEAM_WHISTLE:
        if (p < 3.4f) {
            float k = clampf(p / 1.4f, 0.0f, 1.0f);
            target_scale = 1.0f + 0.16f * k;
            target_sqx = 1.0f + 0.08f * k;
            target_sqy = 1.0f - 0.05f * k;
        } else {
            float k = clampf((p - 3.4f) / 0.8f, 0.0f, 1.0f);
            target_scale = 1.16f - 0.16f * k;
        }
        break;
    case ACT_KARATE_CHOP:
        target_x = -10.0f;
        target_y = 10.0f;
        if (p > 1.3f && p < 1.75f) {
            target_th = -0.16f; target_y = 2.0f;
        } else if (p >= 1.75f && p < 2.2f) {
            target_x = 4.0f; target_th = 0.20f; target_sqx = 1.12f; target_sqy = 0.88f;
        }
        break;
    case ACT_VOLCANO_POP:
        target_y = 16.0f;
        if (p > 1.8f && p < 2.4f) { target_sqx = 1.18f; target_sqy = 0.84f; }
        break;
    case ACT_SMASH_PILLOW:
        target_x = -10.0f;
        target_y = 10.0f;
        if (p > 0.6f && p < 2.2f) {
            float w = sinf((p - 0.6f) * 14.0f);
            target_x = -10.0f + fabsf(w) * 14.0f;
            target_th = w * 0.18f;
        }
        break;
    case ACT_BUBBLE_WRAP:
        target_y = 22.0f;
        if (p > 0.6f && p < 4.6f) target_y = 22.0f - fabsf(sinf(p * 7.5f)) * 5.0f;
        break;
    case ACT_SPA_CUCUMBERS:
        target_y = 6.0f + sinf(p * 1.8f) * 4.0f;
        target_sqx = 1.07f;
        target_sqy = 0.93f;
        break;
    case ACT_CAT_EARS:
        target_x = sinf(p * 3.2f) * 16.0f;
        target_y = 4.0f - fabsf(sinf(p * 6.4f)) * 7.0f;
        target_th = cosf(p * 3.2f) * 0.14f;
        break;
    case ACT_CLOUD_NAP:
        target_y = -6.0f + sinf(p * 2.4f) * 5.0f;
        if (p < 1.2f) target_y = -28.0f + fabsf(sinf(p * 5.0f)) * 24.0f;
        target_sqx = 1.08f;
        target_sqy = 0.92f;
        break;
    case ACT_MAGIC_HAT:
        target_y = 18.0f;
        if (p > 2.2f && p < 2.7f) { target_sqx = 1.14f; target_sqy = 0.86f; }
        break;
    case ACT_BLANKET_BURRITO:
        target_y = 10.0f;
        target_th = sinf(p * 4.0f) * 0.12f;
        target_sqx = 0.94f;
        target_sqy = 1.06f;
        break;
    case ACT_HOT_COCOA:
        target_x = -10.0f;
        target_y = 10.0f;
        break;
    case ACT_TEDDY_HUG:
        target_y = 8.0f;
        target_th = sinf(p * 3.6f) * 0.10f;
        target_sqx = 1.06f;
        target_sqy = 0.95f;
        break;
    case ACT_FIREFLIES:
        target_y = 4.0f + sinf(p * 2.0f) * 4.0f;
        target_th = sinf(p * 2.2f) * 0.08f;
        break;
    case ACT_PEEKABOO:
        if ((p > 1.7f && p < 2.5f) || (p > 3.9f && p < 4.9f)) {
            target_scale = 1.18f;
            target_sqx = 1.10f;
            target_sqy = 0.92f;
        }
        break;
    case ACT_SKATEBOARD:
        if (p < 1.5f) {
            target_x = -46.0f + (p / 1.5f) * 46.0f;
            target_y = 6.0f;
        } else if (p < 2.5f) {
            /* Mid-air 360 kickflip! */
            float k = (p - 1.5f);
            target_x = k * 14.0f;
            target_y = 6.0f - sinf(k * PI_F) * 34.0f;
            target_th = k * 2.0f * PI_F;
        } else {
            target_x = 14.0f * clampf(1.0f - (p - 2.5f) * 0.5f, 0.0f, 1.0f);
            target_y = 6.0f;
        }
        break;
    case ACT_PIZZA_SLICE:
        target_x = -8.0f;
        target_y = 8.0f;
        if (p > 2.0f && p < 2.8f) { target_sqx = 1.10f; target_sqy = 0.90f; }
        break;
    case ACT_ROCKET_ZOOM:
        if (p < 0.7f) {
            target_y = 14.0f; target_sqx = 1.14f; target_sqy = 0.86f;
        } else if (p < 3.9f) {
            /* Looping figure-8 jetpack orbit around the round watch! */
            float k = (p - 0.7f) * 1.96f;
            target_x = sinf(k) * 42.0f;
            target_y = sinf(k * 2.0f) * 28.0f - 4.0f;
            target_th = cosf(k) * 0.35f;
            target_scale = 0.82f;
        } else {
            /* Gentle parachute drift back to center */
            float k = clampf((p - 3.9f) / 1.8f, 0.0f, 1.0f);
            target_x = sinf(p * 3.0f) * 12.0f * (1.0f - k);
            target_y = -28.0f * (1.0f - k) + 6.0f * k;
            target_th = sinf(p * 3.0f) * 0.14f * (1.0f - k);
            target_scale = 0.82f + 0.18f * k;
        }
        break;
    case ACT_BUBBLE_BLOW:
        target_x = -12.0f;
        target_y = 8.0f;
        if (p > 0.6f && p < 3.4f) { target_sqx = 1.08f; target_sqy = 0.94f; }
        break;
    case ACT_CROWN_BOW:
        target_y = 12.0f;
        if (p > 1.5f && p < 3.6f) {
            /* Bumping blindly left-right with crown over eyes! */
            target_x = sinf((p - 1.5f) * 7.0f) * 18.0f;
            target_th = sinf((p - 1.5f) * 7.0f) * 0.22f;
        }
        break;
    default:
        break;
    }

    float pk = 1.0f - expf(-dt * 11.0f);
    V.x     += (target_x     - V.x)     * pk;
    V.y     += (target_y     - V.y)     * pk;
    V.scale += (target_scale - V.scale) * pk;
    V.sq_x  += (target_sqx   - V.sq_x)  * pk;
    V.sq_y  += (target_sqy   - V.sq_y)  * pk;
    /* Angle interpolation (allow full 360 rotation during handstand & skateboard kickflip!) */
    if (V.act == ACT_HANDSTAND || (V.act == ACT_SKATEBOARD && p >= 1.5f && p < 2.5f)) V.th = target_th;
    else V.th += (target_th - V.th) * pk;

    /* 6. Choose Facial Expression */
    if (V.purr_t > 0.0f) {
        V.face = FACE_HAPPY;
    } else if (V.poke_t > 0.25f) {
        V.face = FACE_GIGGLE;
    } else if (V.wind_t > 0.0f) {
        V.face = FACE_STARTLED;
    } else if (V.act != ACT_NONE) {
        switch (V.act) {
        case ACT_PUNCHBAG:        V.face = (p < 3.8f) ? FACE_SOLIDARITY : FACE_HAPPY; break;
        case ACT_COOL_FAN:        V.face = (p > 2.9f) ? FACE_STARTLED : FACE_HAPPY; break;
        case ACT_WIND_BLAST:      V.face = (p < 1.8f) ? FACE_STARTLED : FACE_HAPPY; break;
        case ACT_BALLOON_POP:     V.face = (p < 2.75f) ? FACE_CONCENTRATE : (p < 3.9f ? FACE_SILLY_DIZZY : FACE_GIGGLE); break;
        case ACT_BREATHE:         V.face = FACE_BREATHE_ZEN; break;
        case ACT_JUGGLE:          V.face = (p < 3.25f) ? FACE_CONCENTRATE : (p < 4.1f ? FACE_SILLY_DIZZY : FACE_HAPPY); break;
        case ACT_TEA_TIME:        V.face = (p > 2.2f && p < 3.6f) ? FACE_BREATHE_ZEN : FACE_CALM; break;
        case ACT_SCREEN_HUG:      V.face = (p > 0.5f && p < 4.3f) ? FACE_HUG_SQUISH : FACE_HAPPY; break;
        case ACT_UMBRELLA:        V.face = (p < 2.4f) ? FACE_SAD_PUPPY : (p < 3.2f ? FACE_STARTLED : FACE_HAPPY); break;
        case ACT_FLOWER_POP:      V.face = (p < 2.2f) ? FACE_SAD_PUPPY : FACE_HAPPY; break;
        case ACT_DISCO_DANCE:     V.face = FACE_GIGGLE; break;
        case ACT_HANDSTAND:       V.face = (p < 3.2f) ? FACE_CONCENTRATE : (p < 4.1f ? FACE_SILLY_DIZZY : FACE_HAPPY); break;
        case ACT_TABLE_FLIP:      V.face = (p < 2.2f) ? FACE_SOLIDARITY : FACE_GIGGLE; break;
        case ACT_STEAM_WHISTLE:   V.face = (p < 3.4f) ? FACE_SOLIDARITY : FACE_HAPPY; break;
        case ACT_KARATE_CHOP:     V.face = (p < 2.2f) ? FACE_SOLIDARITY : (p < 3.8f ? FACE_STARTLED : FACE_GIGGLE); break;
        case ACT_VOLCANO_POP:     V.face = (p < 1.9f) ? FACE_CONCENTRATE : (p < 2.8f ? FACE_STARTLED : FACE_HAPPY); break;
        case ACT_SMASH_PILLOW:    V.face = (p < 2.2f) ? FACE_SOLIDARITY : FACE_GIGGLE; break;
        case ACT_BUBBLE_WRAP:     V.face = (p > 3.6f) ? FACE_GIGGLE : FACE_HAPPY; break;
        case ACT_SPA_CUCUMBERS:   V.face = FACE_BREATHE_ZEN; break;
        case ACT_CAT_EARS:        V.face = FACE_HUG_SQUISH; break;
        case ACT_CLOUD_NAP:       V.face = (p < 1.2f) ? FACE_HAPPY : FACE_BREATHE_ZEN; break;
        case ACT_MAGIC_HAT:       V.face = (p < 2.3f) ? FACE_CONCENTRATE : FACE_GIGGLE; break;
        case ACT_BLANKET_BURRITO: V.face = FACE_HAPPY; break;
        case ACT_HOT_COCOA:       V.face = (p > 2.6f) ? FACE_HAPPY : FACE_CALM; break;
        case ACT_TEDDY_HUG:       V.face = FACE_HUG_SQUISH; break;
        case ACT_FIREFLIES:       V.face = (p > 3.4f) ? FACE_HAPPY : FACE_ATTENTIVE; break;
        case ACT_PEEKABOO:        V.face = ((p > 1.7f && p < 2.6f) || p > 3.9f) ? FACE_GIGGLE : FACE_CALM; break;
        case ACT_SKATEBOARD:      V.face = (p >= 1.5f && p < 2.5f) ? FACE_CONCENTRATE : FACE_GIGGLE; break;
        case ACT_PIZZA_SLICE:     V.face = (p > 2.2f) ? FACE_GIGGLE : FACE_HAPPY; break;
        case ACT_ROCKET_ZOOM:     V.face = (p > 0.7f && p < 3.9f) ? FACE_GIGGLE : FACE_HAPPY; break;
        case ACT_BUBBLE_BLOW:     V.face = (p > 4.0f) ? FACE_STARTLED : FACE_CALM; break;
        case ACT_CROWN_BOW:       V.face = (p > 3.6f) ? FACE_GIGGLE : FACE_HAPPY; break;
        default:                  V.face = FACE_CALM; break;
        }
    } else if (V.emo.speaking) {
        switch (V.emo.emo) {
        case EMO_ANGRY:    V.face = (V.emo.volume > 0.78f) ? FACE_STARTLED : FACE_SOLIDARITY; break;
        case EMO_STRESSED: V.face = FACE_CONCERN; break;
        case EMO_SAD:      V.face = FACE_SAD_PUPPY; break;
        case EMO_HAPPY:    V.face = FACE_HAPPY; break;
        case EMO_CALM:     V.face = FACE_ATTENTIVE; break;
        default:           V.face = FACE_ATTENTIVE; break;
        }
    } else {
        switch (V.emo.emo) {
        case EMO_HAPPY:    V.face = FACE_HAPPY; break;
        case EMO_SAD:      V.face = FACE_SAD_PUPPY; break;
        case EMO_STRESSED: V.face = FACE_CONCERN; break;
        case EMO_ANGRY:    V.face = FACE_CONCERN; break;
        case EMO_CALM:     V.face = FACE_CALM; break;
        default:           V.face = FACE_NEUTRAL; break;
        }
    }

    /* 7. Natural Blinking, Gaze & Cheek Blush */
    V.blink_cd -= dt;
    if (V.blink_cd <= 0.0f) {
        V.blink_cd = frand_range(2.2f, 4.8f);
    }
    float b_tgt = (V.blink_cd < 0.13f || (V.nod_t > 0.26f && V.nod_t < 0.42f)) ? 0.05f : 1.0f;
    V.eye_open += (b_tgt - V.eye_open) * (1.0f - expf(-dt * 28.0f));

    if (!V.touch_down) {
        V.gaze_cd -= dt;
        if (V.emo.speaking) {
            /* Lock attentive eyes right on the user when listening! */
            V.gaze_tx = clampf(V.emo.pitch_st * 0.08f, -0.35f, 0.35f);
            V.gaze_ty = -0.15f;
        } else if (V.gaze_cd <= 0.0f) {
            V.gaze_cd = frand_range(1.6f, 3.8f);
            V.gaze_tx = frand_range(-0.65f, 0.65f);
            V.gaze_ty = frand_range(-0.45f, 0.35f);
        }
    }
    V.gaze_x += (V.gaze_tx - V.gaze_x) * (1.0f - expf(-dt * 7.0f));
    V.gaze_y += (V.gaze_ty - V.gaze_y) * (1.0f - expf(-dt * 7.0f));

    float blush_tgt = (V.face == FACE_HAPPY || V.face == FACE_GIGGLE || V.face == FACE_HUG_SQUISH || V.purr_t > 0.0f)
                      ? 0.90f : (V.emo.emo == EMO_CALM ? 0.45f : 0.25f);
    V.blush += (blush_tgt - V.blush) * (1.0f - expf(-dt * 4.0f));

    /* 8. Live 48-Segment Circular Voice Visualizer Ring */
    float spd = 2.4f + V.emo.arousal * 6.5f + V.emo.syl_rate * 0.8f;
    for (int i = 0; i < NSEG; i++) {
        float ang = (float)i * (2.0f * PI_F / (float)NSEG);
        float w1 = 0.5f + 0.5f * sinf(ang * 3.0f + t * spd);
        float w2 = 0.5f + 0.5f * cosf(ang * 5.0f - t * (spd * 1.3f));
        float tgt = 0.14f + 0.10f * sinf(t * 2.0f + ang);
        if (V.emo.speaking) {
            tgt = clampf(0.22f + V.emo.volume * (0.45f + 0.48f * w1 * w2), 0.15f, 1.0f);
        } else if (V.act == ACT_BREATHE) {
            float k = (V.act_t < 3.6f) ? (V.act_t / 3.6f)
                    : (V.act_t < 5.2f) ? 1.0f
                    : clampf(1.0f - (V.act_t - 5.2f) / 3.6f, 0.0f, 1.0f);
            tgt = 0.22f + 0.72f * k;
        }
        V.voice_ring[i] += (tgt - V.voice_ring[i]) * (1.0f - expf(-dt * 14.0f));
    }

    vb_update_palette();
}

void game_frame_begin(void)
{
    draw_prepare();
}

void game_draw(const band_t *B)
{
    draw_band(B);
}

uint32_t game_palette_gen(void) { return V.pal_gen; }
int      game_frame_ms(void)    { return 16; }   /* Silky 60 FPS target */
uint8_t  game_brightness(void)  { return 235; }

void game_status(char *buf, int n)
{
    snprintf(buf, (size_t)n,
             "emo=%s pemo=%s conf=%.2f probs=[%.2f,%.2f,%.2f,%.2f,%.2f] spk=%d vol=%.2f snr=%.1fdB f0=%.0f(b=%.0f) hnr=%.1f teo=%.2f ham=%.1f syl=%.1f "
             "ar=%.2f st=%.2f ca=%.2f va=%.2f act=%d algo=%s(%u,%u,%u,%u) ui=%d vents=%lu nods=%lu",
             emo_name(V.emo.emo), emo_name(V.emo.phrase_emo), V.emo.confidence,
             V.emo.probs[0], V.emo.probs[1], V.emo.probs[2], V.emo.probs[3], V.emo.probs[4],
             V.emo.speaking ? 1 : 0,
             V.emo.volume, V.emo.snr_db, V.emo.f0_hz, V.emo.base_f0_hz,
             V.emo.hnr_db, V.emo.teo_stress, V.emo.hammarberg_db, V.emo.syl_rate,
             V.emo.arousal, V.emo.stress, V.emo.calmness, V.emo.valence,
             (int)V.act, emo_preset_name((algo_preset_t)V.save.algo.preset),
             V.save.algo.mic_gain, V.save.algo.stress_bias, V.save.algo.pitch_react, V.save.algo.smoothing,
             (int)V.ui, (unsigned long)V.save.vents_heard, (unsigned long)V.save.nods_given);
}
