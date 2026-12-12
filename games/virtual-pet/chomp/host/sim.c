// Chomp simulator: runs a scenario script against the game layer.
//   chomp-sim [-s save.bin] [-o outdir] script.txt     (script "-" = stdin)
// Script commands (one per line, # comments). Coordinates are logical pixels 0..154.
//   wait S                  run S seconds (30 fps)
//   flat | upright | tilt gx gy gz | facedown     gravity direction (screen axes)
//   down X Y | move X Y | up X Y | tap X Y | hold X Y S | swipe X0 Y0 X1 Y1 S
//   tapc | holdc S | strokec N | tickle | flick DX DY      gestures on Chomp himself
//   tapv | tapk             tap the visitor; tap Kevin
//   swipein                 rim swipe that opens the panel
//   boot | pwr | pwrhold    buttons
//   hear INTENT [ms] [prob] speech (LISTEN_START, END, SPEECH); INTENT -1 = not understood
//   ev NAME [a] [b]         any event (JIGGLE, SHAKE_START, SHAKE_END, ROCK, FLIP, SPIN, SPIN_END, ...)
//   set FIELD V             EV_SET (TUMMY FUN ZIP STAGE NAPS PIPS BOND MESS FOOD RESET FORM WISH DUST ...)
//   skip S                  EV_SKIP
//   reboot [cold] [gap S]   re-run game_init after S seconds away
//   cable 0|1, mic V, seed N, sfx 0|1
//   snap LABEL              keep this frame for the contact sheet
//   sheet FILE [cols]       write the kept frames as one PNG and forget them
//   png FILE                write this frame alone
//   status                  print the status line
//   expect FIELD OP V       check a field (tummy fun zip stage naps pips form pr ask game mess plant dust
//                           wish bond hat says x y); prints FAIL and counts failures
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "host.h"
#include "png.h"

void sim_seed(uint32_t s);

#define FPS 30
#define SCALE 2
static game_motion_t s_m = {.gz = 1, .valid = true};
static float s_shake_until, s_shake_power;
static const char *s_outdir = ".";
static int s_fail;

/* ------------------------------------------------------------------ intents */

static const char *const INTENTS[] = {
    "HELLO", "NAME", "HOW_ARE_YOU", "AGE", "FOOD", "HUNGRY", "FEED", "JOKE", "GAME", "YES", "NO", "SCARE", "LOVE",
    "SAD", "THANKS", "HELP", "LOUDER", "QUIETER", "BRIGHTER", "DIMMER", "SLEEP", "WAKE", "BYE", "REPEAT",
    "WELL_DONE", "SORRY", "SPIN", "ROLL", "BOW", "SING", "TIME", "FACE", NULL};

static int intent_lookup(const char *name)
{
    for (int i = 0; INTENTS[i]; i++) if (!strcmp(INTENTS[i], name)) return i;
    return -1;
}

/* ------------------------------------------------------------------ frames */

static uint8_t s_frame[LH][LW];

static void render(void)
{
    static uint8_t px[LWP * TILE];
    for (int y0 = 0; y0 < LH; y0 += TILE) {
        memset(px, C_BG, sizeof(px));
        band_t B = {px, y0, y0 + TILE > LH ? LH : y0 + TILE};
        game_draw(&B);
        for (int y = B.y0; y < B.y1; y++) memcpy(s_frame[y], px + (y - y0) * LWP, LW);
    }
}

static void to_rgb(uint8_t *out, int stride, int ox, int oy)
{
    uint8_t bright = game_brightness();
    for (int y = 0; y < LH; y++)
        for (int x = 0; x < LW; x++) {
            uint16_t c = gfx_palette[s_frame[y][x]];
            int r = ((c >> 11) & 0x1F) * 255 / 31, g = ((c >> 5) & 0x3F) * 255 / 63, b = (c & 0x1F) * 255 / 31;
            r = r * (bright + 25) / 280; g = g * (bright + 25) / 280; b = b * (bright + 25) / 280;
            int dx = x - LC, dy = y - LC;
            int d2 = dx * dx + dy * dy;
            if (d2 > 76 * 76) { r = 40; g = 40; b = 40; }   /* outside the round screen */
            for (int sy = 0; sy < SCALE; sy++)
                for (int sx = 0; sx < SCALE; sx++) {
                    uint8_t *p = out + ((size_t)(oy + y * SCALE + sy) * stride + ox + x * SCALE + sx) * 3;
                    p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b;
                }
        }
}

#define MAXSNAP 24
static uint8_t s_snaps[MAXSNAP][LH][LW];
static uint8_t s_snap_bright[MAXSNAP];
static int s_nsnap;

static void write_png(const char *name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", s_outdir, name);
    int W = LW * SCALE, H = LH * SCALE;
    uint8_t *rgb = calloc((size_t)W * H * 3, 1);
    to_rgb(rgb, W, 0, 0);
    png_write(path, rgb, W, H);
    free(rgb);
    printf("  wrote %s\n", path);
}

static void write_sheet(const char *name, int cols)
{
    if (!s_nsnap) return;
    if (cols <= 0) cols = 4;
    int rows = (s_nsnap + cols - 1) / cols, cw = LW * SCALE + 4, ch = LH * SCALE + 4;
    int W = cols * cw, H = rows * ch;
    uint8_t *rgb = calloc((size_t)W * H * 3, 1);
    memset(rgb, 90, (size_t)W * H * 3);
    uint8_t keep[LH][LW];
    memcpy(keep, s_frame, sizeof(keep));
    for (int i = 0; i < s_nsnap; i++) {
        memcpy(s_frame, s_snaps[i], sizeof(s_frame));
        /* brightness of that moment */
        uint8_t save = G.pr;
        (void)save;
        int ox = (i % cols) * cw + 2, oy = (i / cols) * ch + 2;
        uint8_t bright = s_snap_bright[i];
        for (int y = 0; y < LH; y++)
            for (int x = 0; x < LW; x++) {
                uint16_t c = gfx_palette[s_frame[y][x]];
                int r = ((c >> 11) & 0x1F) * 255 / 31, g = ((c >> 5) & 0x3F) * 255 / 63, b = (c & 0x1F) * 255 / 31;
                r = r * (bright + 25) / 280; g = g * (bright + 25) / 280; b = b * (bright + 25) / 280;
                int dx = x - LC, dy = y - LC;
                if (dx * dx + dy * dy > 76 * 76) { r = 40; g = 40; b = 40; }
                for (int sy = 0; sy < SCALE; sy++)
                    for (int sx = 0; sx < SCALE; sx++) {
                        uint8_t *p = rgb + ((size_t)(oy + y * SCALE + sy) * W + ox + x * SCALE + sx) * 3;
                        p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b;
                    }
            }
    }
    memcpy(s_frame, keep, sizeof(keep));
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", s_outdir, name);
    png_write(path, rgb, W, H);
    free(rgb);
    printf("  wrote %s (%d frames)\n", path, s_nsnap);
    s_nsnap = 0;
}

/* ------------------------------------------------------------------ time */

static void step(void)
{
    float dt = 1.0f / FPS;
    sim_t += dt;
    game_motion_t m = s_m;
    if (sim_t < s_shake_until) {
        m.lx = (float)((plat_rand() % 2001) / 1000.0 - 1.0) * s_shake_power;
        m.ly = (float)((plat_rand() % 2001) / 1000.0 - 1.0) * s_shake_power;
        m.shake = s_shake_power;
    }
    game_tick((float)sim_t, dt, &m);
}

static void run(float secs)
{
    int n = (int)lroundf(secs * FPS);
    for (int i = 0; i < n; i++) step();
}

/* ------------------------------------------------------------------ input helpers */

static void touch(ev_type_t t, float x, float y)
{
    game_ev_t e = {.type = (uint8_t)t, .x = x, .y = y};
    game_post(&e);
    step();
}

static float cx(void) { return LC + G.c.x; }
static float cy(void) { return LC + G.c.y; }

static void gesture_path(float x0, float y0, float x1, float y1, float secs)
{
    int n = (int)fmaxf(2, secs * FPS);
    for (int i = 1; i <= n; i++) {
        float k = (float)i / n;
        touch(EV_TOUCH_MOVE, x0 + (x1 - x0) * k, y0 + (y1 - y0) * k);
    }
}

static const struct { const char *name; ev_type_t t; } EVS[] = {
    {"TOUCH_DOWN", EV_TOUCH_DOWN}, {"TOUCH_MOVE", EV_TOUCH_MOVE}, {"TOUCH_UP", EV_TOUCH_UP},
    {"BOOT_TAP", EV_BOOT_TAP}, {"LISTEN_START", EV_LISTEN_START}, {"LISTEN_END", EV_LISTEN_END},
    {"PWR_TAP", EV_PWR_TAP}, {"PWR_HOLD", EV_PWR_HOLD}, {"HANDLED", EV_HANDLED}, {"JIGGLE", EV_JIGGLE},
    {"SHAKE_START", EV_SHAKE_START}, {"SHAKE_END", EV_SHAKE_END}, {"DROP", EV_DROP}, {"ROCK", EV_ROCK},
    {"FLIP", EV_FLIP}, {"SPIN", EV_SPIN}, {"SPIN_END", EV_SPIN_END}, {"BLOW", EV_BLOW}, {"CABLE", EV_CABLE},
    {NULL, EV_NONE}};

static const char *const SETS[] = {"TUMMY", "FUN", "ZIP", "STAGE", "NAPS", "PIPS", "BOND", "MESS", "FOOD", "RESET",
                                   "FORM", "WISH", "DUST", "PLANT", "GAME", "PRANK", "SAVE", "VISIT", "ANTIC",
                                   "TRINKET", NULL};

static int field(const char *f)
{
    if (!strcmp(f, "tummy")) return G.s.tummy;
    if (!strcmp(f, "fun")) return G.s.fun;
    if (!strcmp(f, "zip")) return G.s.zip;
    if (!strcmp(f, "stage")) return G.s.stage;
    if (!strcmp(f, "naps")) return G.s.naps;
    if (!strcmp(f, "pips")) return G.s.pips;
    if (!strcmp(f, "form")) return G.s.form;
    if (!strcmp(f, "pr")) return G.pr;
    if (!strcmp(f, "ask")) return G.ask;
    if (!strcmp(f, "game")) return G.game;
    if (!strcmp(f, "mess")) return G.s.mess;
    if (!strcmp(f, "plant")) return G.s.plant;
    if (!strcmp(f, "dust")) return G.s.dust;
    if (!strcmp(f, "wish")) return G.s.wish;
    if (!strcmp(f, "bond")) return G.s.bond;
    if (!strcmp(f, "hat")) return G.s.hat;
    if (!strcmp(f, "says")) return sim_says;
    if (!strcmp(f, "x")) return (int)lroundf(G.c.x);
    if (!strcmp(f, "y")) return (int)lroundf(G.c.y);
    if (!strcmp(f, "face")) return G.c.face;
    if (!strcmp(f, "panel")) return G.panel;
    if (!strcmp(f, "volume")) return G.volume_mode;
    if (!strcmp(f, "party")) return G.party;
    if (!strcmp(f, "hatch_hits")) return G.hatch_hits;
    if (!strcmp(f, "pantry0")) return G.s.pantry[0] == F_NONE ? -1 : G.s.pantry[0];
    if (!strcmp(f, "roundness")) return G.s.roundness;
    if (!strcmp(f, "manners")) return G.s.manners;
    if (!strcmp(f, "trial")) return G.trial;
    if (!strcmp(f, "lights")) return !G.lights_off;
    if (!strcmp(f, "foods")) return G.s.foods_found;
    if (!strcmp(f, "score")) return G.game_score;
    if (!strcmp(f, "visitor")) return G.vis.kind;
    if (!strcmp(f, "vstate")) return G.vis.state;
    if (!strcmp(f, "hoard")) return hoard_count();
    if (!strcmp(f, "notes")) return G.s.notes;
    if (!strcmp(f, "complaint")) return G.s.complaint;
    if (!strcmp(f, "visits")) return G.s.visits;
    if (!strcmp(f, "melt")) return G.c.melt > 0;
    if (!strcmp(f, "peekaboo")) return G.peekaboo;
    if (!strcmp(f, "kevinhat")) return G.kevin_hat;
    if (!strcmp(f, "mood")) return G.c.mood;
    if (!strcmp(f, "book")) return G.book_page;
    if (!strcmp(f, "kevin")) return G.kevin_mode;
    if (!strcmp(f, "kevins")) return G.s.kevins;
    if (!strcmp(f, "laws")) return G.s.laws;
    if (!strcmp(f, "combo")) return G.combo;
    if (!strcmp(f, "wet")) return G.c.wet > 0;
    if (!strcmp(f, "visits_all")) return visitors_seen_count();
    if (!strcmp(f, "tricks")) return G.s.tricks_done;
    if (!strcmp(f, "glow")) return G.glow_t > 0;
    if (!strcmp(f, "fire")) return G.c.fire > 0;
    if (!strcmp(f, "freeze")) return G.c.freeze > 0;
    if (!strcmp(f, "pucker")) return G.c.pucker > 0;
    if (!strcmp(f, "cliff")) return G.cliff_on;
    if (!strcmp(f, "broccoli")) {
        int n = 0;
        for (int i = 0; i < MAXP; i++) n += G.p[i].alive && G.p[i].type == P_FOOD && G.p[i].sub == F_BROCCOLI;
        return n;
    }
    if (!strcmp(f, "props")) { int n = 0; for (int i = 0; i < MAXP; i++) n += G.p[i].alive; return n; }
    printf("  ?? unknown field %s\n", f);
    return -9999;
}

/* ------------------------------------------------------------------ script */

static void command(char *line, int lineno)
{
    char *argv[12];
    int argc = 0;
    for (char *p = strtok(line, " \t\r\n"); p && argc < 12; p = strtok(NULL, " \t\r\n")) argv[argc++] = p;
    if (!argc || argv[0][0] == '#') return;
#define A(i) (argc > (i) ? (float)atof(argv[i]) : 0.0f)
#define IS(s) (!strcmp(argv[0], s))
    printf("> %s", argv[0]);
    for (int i = 1; i < argc; i++) printf(" %s", argv[i]);
    printf("\n");
    if (IS("wait")) run(A(1));
    else if (IS("flat")) { s_m.gx = 0; s_m.gy = 0; s_m.gz = 1; }
    else if (IS("upright")) { s_m.gx = 0; s_m.gy = 1; s_m.gz = 0.05f; }
    else if (IS("facedown")) { s_m.gx = 0; s_m.gy = 0; s_m.gz = -1; }
    else if (IS("tilt")) {
        float n = sqrtf(A(1) * A(1) + A(2) * A(2) + A(3) * A(3));
        if (n < 1e-3f) n = 1;
        s_m.gx = A(1) / n; s_m.gy = A(2) / n; s_m.gz = A(3) / n;
    } else if (IS("shake")) { s_shake_until = (float)sim_t + A(1); s_shake_power = argc > 2 ? A(2) : 1.2f; run(A(1)); }
    else if (IS("down")) touch(EV_TOUCH_DOWN, A(1), A(2));
    else if (IS("move")) touch(EV_TOUCH_MOVE, A(1), A(2));
    else if (IS("up")) touch(EV_TOUCH_UP, A(1), A(2));
    else if (IS("tap")) { touch(EV_TOUCH_DOWN, A(1), A(2)); run(0.08f); touch(EV_TOUCH_UP, A(1), A(2)); }
    else if (IS("tapc")) { float x = cx(), y = cy(); touch(EV_TOUCH_DOWN, x, y); run(0.08f); touch(EV_TOUCH_UP, x, y); }
    else if (IS("tapv") || IS("tapk")) {
        float x = G.vis.x, y = G.vis.y;
        if (IS("tapk") && !kevin_xy(&x, &y)) printf("  ?? Kevin is not there\n");
        x += LC, y += LC;
        touch(EV_TOUCH_DOWN, x, y); run(0.08f); touch(EV_TOUCH_UP, x, y);
    } else if (IS("tapw")) {
        float x = 0, y = 0;
        if (!wish_bubble_pos(&x, &y)) printf("  ?? no wish bubble\n");
        x += LC, y += LC;
        touch(EV_TOUCH_DOWN, x, y); run(0.08f); touch(EV_TOUCH_UP, x, y);
    } else if (IS("swirlc")) {
        float x = cx(), y = cy(), r = G.c.R * 0.7f;
        touch(EV_TOUCH_DOWN, x + r, y);
        for (int i = 1; i <= 24; i++) {
            float a = (float)i / 24.0f * 2.0f * PI_F * 1.15f;
            touch(EV_TOUCH_MOVE, x + cosf(a) * r, y + sinf(a) * r);
        }
        touch(EV_TOUCH_UP, x + r, y);
    }
    else if (IS("hold")) { touch(EV_TOUCH_DOWN, A(1), A(2)); run(A(3)); touch(EV_TOUCH_UP, A(1), A(2)); }
    else if (IS("holdc")) { float x = cx(), y = cy(); touch(EV_TOUCH_DOWN, x, y); run(A(1)); touch(EV_TOUCH_UP, x, y); }
    else if (IS("swipe")) {
        touch(EV_TOUCH_DOWN, A(1), A(2));
        gesture_path(A(1), A(2), A(3), A(4), argc > 5 ? A(5) : 0.2f);
        touch(EV_TOUCH_UP, A(3), A(4));
    } else if (IS("swipein")) {
        touch(EV_TOUCH_DOWN, LC, LC + 68);
        gesture_path(LC, LC + 68, LC, LC + 40, 0.15f);
        touch(EV_TOUCH_UP, LC, LC + 40);
    } else if (IS("strokec")) {
        int n = argc > 1 ? atoi(argv[1]) : 3;
        float x = cx(), y = cy() - G.c.R * 0.3f;
        touch(EV_TOUCH_DOWN, x - 12, y);
        for (int i = 0; i < n; i++) {
            gesture_path(x - 12, y, x + 12, y, 0.4f);
            gesture_path(x + 12, y, x - 12, y, 0.4f);
        }
        touch(EV_TOUCH_UP, x - 12, y);
    } else if (IS("tickle")) {
        float x = cx(), y = cy();
        touch(EV_TOUCH_DOWN, x, y);
        for (int i = 0; i < 8; i++) touch(EV_TOUCH_MOVE, x + ((i & 1) ? 7 : -7), y);
        touch(EV_TOUCH_UP, x, y);
    } else if (IS("wipep")) {   /* scribble on the first plop */
        int k = -1;
        for (int i = 0; i < MAXP; i++) if (G.p[i].alive && G.p[i].type == P_PLOP) { k = i; break; }
        if (k < 0) { printf("  (no plop)\n"); return; }
        float x = LC + G.p[k].x, y = LC + G.p[k].y - 2;
        printf("  plop at %.0f,%.0f\n", x, y);
        touch(EV_TOUCH_DOWN, x - 6, y);
        for (int i = 0; i < 8; i++) touch(EV_TOUCH_MOVE, x + ((i & 1) ? 6 : -6), y);
        touch(EV_TOUCH_UP, x, y);
    } else if (IS("flick")) {
        float x = cx(), y = cy();
        touch(EV_TOUCH_DOWN, x, y);
        gesture_path(x, y, x + A(1), y + A(2), 0.1f);
        touch(EV_TOUCH_UP, x + A(1), y + A(2));
    } else if (IS("answer")) {   /* play a round of Chomp says correctly (or wrongly with "answer wrong") */
        bool wrong = argc > 1 && !strcmp(argv[1], "wrong");
        if (G.game != GAME_SAYS || G.game_state != 1) { printf("  (no round waiting)\n"); return; }
        int v = G.game_verb;
        if (wrong) v = (v + 1) % 6;
        printf("  answering verb %d\n", v);
        switch (v) {
        case 0: { game_motion_t keep = s_m; s_m.gx = 0.7f; s_m.gy = 0.7f; run(0.3f); s_m = keep; break; }
        case 1: touch(EV_TOUCH_DOWN, 40, 70); run(0.05f); touch(EV_TOUCH_UP, 40, 70); break;
        case 2: game_post_simple(EV_JIGGLE, 0, 0); step(); break;
        case 3: game_post_simple(EV_BOOT_TAP, 0, 0); step(); break;
        case 4: game_post_simple(EV_PWR_TAP, 0, 0); step(); break;
        default: break;   /* freeze, "do not tap", jaggle: keep still */
        }
    } else if (IS("boot")) { game_post_simple(EV_BOOT_TAP, 0, 0); step(); }
    else if (IS("pwr")) { game_post_simple(EV_PWR_TAP, 0, 0); step(); }
    else if (IS("pwrhold")) { game_post_simple(EV_PWR_HOLD, 0, 0); step(); }
    else if (IS("hear")) {
        int intent = argc > 1 ? (isdigit((unsigned char)argv[1][0]) || argv[1][0] == '-' ? atoi(argv[1]) : intent_lookup(argv[1])) : -1;
        int ms = argc > 2 ? atoi(argv[2]) : 900;
        float prob = argc > 3 ? A(3) : 0.9f;
        game_post_simple(EV_LISTEN_START, 0, 0);
        run(ms / 1000.0f + 0.3f);
        game_post_simple(EV_LISTEN_END, 1, 0);
        run(0.4f);
        game_speech(intent, prob, argc > 1 ? argv[1] : "?", "(dialog reply)", ms, -20);
        step();
    } else if (IS("ev")) {
        ev_type_t t = EV_NONE;
        for (int i = 0; EVS[i].name; i++) if (!strcmp(EVS[i].name, argv[1])) t = EVS[i].t;
        if (t == EV_NONE) { printf("  ?? unknown event %s (line %d)\n", argv[1], lineno); s_fail++; return; }
        game_post_simple(t, (int)A(2), (int)A(3));
        step();
    } else if (IS("set")) {
        int f = -1;
        for (int i = 0; SETS[i]; i++) if (!strcasecmp(SETS[i], argv[1])) f = i;
        if (f < 0) { printf("  ?? unknown field %s (line %d)\n", argv[1], lineno); s_fail++; return; }
        game_post_simple(EV_SET, f, (int)A(2));
        step();
    } else if (IS("skip")) { game_post_simple(EV_SKIP, (int)A(1), 0); step(); }
    else if (IS("reboot")) {
        bool cold = false;
        float gap = 5;
        for (int i = 1; i < argc; i++) {
            if (!strcmp(argv[i], "cold")) cold = true;
            if (!strcmp(argv[i], "gap") && i + 1 < argc) gap = (float)atof(argv[++i]);
        }
        sim_cold = cold;
        sim_clock_base = cold ? -sim_t : sim_clock_base + gap;
        game_init();
        game_set_intent_lookup(intent_lookup);
    } else if (IS("cable")) sim_cable = A(1) != 0;
    else if (IS("mic")) sim_mic = A(1);
    else if (IS("seed")) sim_seed((uint32_t)A(1));
    else if (IS("sfx")) sim_quiet_sfx = A(1) == 0;
    else if (IS("snap")) {
        render();
        if (s_nsnap < MAXSNAP) {
            memcpy(s_snaps[s_nsnap], s_frame, sizeof(s_frame));
            s_snap_bright[s_nsnap] = game_brightness();
            printf("  snap %d: %s\n", s_nsnap, argc > 1 ? argv[1] : "");
            s_nsnap++;
        }
    } else if (IS("sheet")) write_sheet(argv[1], argc > 2 ? atoi(argv[2]) : 4);
    else if (IS("png")) { render(); write_png(argv[1]); }
    else if (IS("status")) { char b[400]; game_status(b, sizeof(b)); printf("  %s\n", b); }
    else if (IS("expect")) {
        int v = field(argv[1]), w = (int)A(3);
        const char *op = argv[2];
        bool ok = !strcmp(op, "==") ? v == w : !strcmp(op, "!=") ? v != w : !strcmp(op, "<") ? v < w :
                  !strcmp(op, "<=") ? v <= w : !strcmp(op, ">") ? v > w : !strcmp(op, ">=") ? v >= w : false;
        if (!ok) { printf("  FAIL line %d: %s = %d, expected %s %d\n", lineno, argv[1], v, op, w); s_fail++; }
        else printf("  ok: %s = %d\n", argv[1], v);
    } else {
        printf("  ?? unknown command (line %d)\n", lineno);
        s_fail++;
    }
}

int main(int argc, char **argv)
{
    const char *script = NULL;
    bool fresh = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-s") && i + 1 < argc) sim_save_path = argv[++i];
        else if (!strcmp(argv[i], "-n")) fresh = true;
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) s_outdir = argv[++i];
        else script = argv[i];
    }
    if (!script) { fprintf(stderr, "usage: chomp-sim [-s save.bin] [-o outdir] script\n"); return 2; }
    if (fresh) remove(sim_save_path);
    FILE *f = !strcmp(script, "-") ? stdin : fopen(script, "r");
    if (!f) { perror(script); return 2; }
    setvbuf(stdout, NULL, _IOLBF, 0);
    gfx_init();
    game_init();
    game_set_intent_lookup(intent_lookup);
    char line[512];
    int n = 0;
    while (fgets(line, sizeof(line), f)) command(line, ++n);
    if (s_nsnap) write_sheet("leftover.png", 4);
    printf("%s: %d failure%s\n", s_fail ? "FAILED" : "PASSED", s_fail, s_fail == 1 ? "" : "s");
    return s_fail ? 1 : 0;
}
