// Chomp, v5: the jar gets busier (docs/chomp-pet-plan.md, section 19).
//
//   Visitors   now and then something wanders into the jar: a snail, a moth (only with the big light
//              on), a rain cloud, soap bubbles, a bottle with a note, a ball, a spotted bug, and once
//              in a while a saucer that beams Kevin up. Each can be played with; none needs you.
//   The hoard  some visitors leave a trinket; he keeps it (the book's second page). Twelve to find.
//   Antics     held but left with nothing to do, he finds something: wrong facts, Jar Laws, a
//              complaint that drags on across naps, a sneeze, a bow rehearsal, a crumb balanced on
//              his nose, a stare.
//   Payoffs    the big light off and straight back on is a new morning (breakfast!); six quick boops
//              bonk him on the lid; ten strokes in a row melt him; a slow finger on the glass is a
//              bug he stalks; Kevin sometimes hides, and you can find him.
//
// Rules taken from the research: most of this is silent, every event has its own cool-down,
// nothing is lost by missing it, he only talks while you are playing with him, and Kevin is
// rationed.
#include <stdio.h>
#include <string.h>
#include "game_int.h"
#include "gfx.h"

#define HS(B, y, a, b, c) hspan(B, y, a, (b) + 1, c)   /* inclusive end */

static void rect(const band_t *B, int x, int y, int w, int h, uint8_t c)
{
    for (int r = y; r < y + h; r++) hspan(B, r, x, x + w, c);
}
static void frame(const band_t *B, int x, int y, int w, int h, uint8_t c)
{
    rect(B, x, y, w, 1, c);
    rect(B, x, y + h - 1, w, 1, c);
    rect(B, x, y, 1, h, c);
    rect(B, x + w - 1, y, 1, h, c);
}

#define VISIT_FIRST_S  70.0f    /* awake seconds before the first visitor */
#define VISIT_GAP_S    100.0f   /* ... and between visitors, plus up to VISIT_RAND_S */
#define VISIT_RAND_S   110.0f
#define ANTIC_IDLE_S   15.0f    /* no input for this long before he amuses himself */
#define ANTIC_GAP_S    35.0f    /* ... and at least this long between antics, plus up to 25 s */

static bool playing(void) { return G.pr == PR_PLAYING; }
static void vsfx(sfx_t s) { if (playing()) plat_sfx(s); }   /* silent unless you are here (pillar 4) */
static void vsay(line_t l) { if (playing() && !plat_talking()) say_line(l); }

/* nothing else is going on: no game, menu, prank, hat trial, ask or wake-up in progress */
static bool calm(void)
{
    return G.game == GAME_NONE && G.panel == PANEL_CLOSED && G.prank_until < G.t && !G.trial && !G.wake_beat &&
           G.ask == ASK_NONE && !G.c.hidden && G.timeout_until < G.t && G.s.stage >= STAGE_CHOMPLET && !G.script &&
           !G.listening && G.c.bitten <= 0 && G.teen_back <= 0;
}

static float rim_r(void) { return JAR_R - 5; }
static float clampv(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static const char *const NUMW[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine",
                                   "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen",
                                   "seventeen", "eighteen", "nineteen", "twenty"};
static const char *numw(int n) { return n >= 0 && n <= 20 ? NUMW[n] : "many"; }

/* ------------------------------------------------------------------ Kevin (where he is, for taps and the saucer) */

/* Kevin's place in the jar (relative to the centre); false when he is not there to be seen (as draw_kevin) */
bool kevin_xy(float *x, float *y)
{
    if (G.s.stage < STAGE_KID || G.c.hidden) return false;
    switch (G.kevin_mode) {
    case 1: *x = G.c.x; *y = G.c.y - G.c.R - 2; return true;   /* on his head */
    case 2: return false;                                      /* missing */
    case 4: *x = 50; *y = -50; return true;                    /* on the rim */
    case 5: case 6: *x = G.kevin_x; *y = G.kevin_y; return true;   /* hiding; in the saucer's beam */
    default: {
        float a = G.t * 0.15f;
        *x = cosf(a) * 40;
        *y = JAR_R * 0.75f - fabsf(sinf(a * 3)) * 2;
        return true;
    }
    }
}

/* ------------------------------------------------------------------ the hoard */

static const char *const TRINKETS[T_COUNT] = {"BUTTON", "MARBLE", "KEY",   "COIN",  "PEBBLE", "THIMBLE",
                                              "BOTTLE CAP", "SPOON", "DIE", "SPACE ROCK", "BELL", "TINY BOOT"};
const char *trinket_name(int t) { return t >= 0 && t < T_COUNT ? TRINKETS[t] : "?"; }

int hoard_count(void)
{
    int n = 0;
    for (int t = 0; t < T_COUNT; t++) n += (G.s.hoard >> t) & 1;
    return n;
}

static bool vis_seen(int k)
{
    if (k >= 1 && k <= 8) return ((G.s.visits >> (k - 1)) & 1) != 0;
    if (k >= 9 && k < VIS_COUNT) return ((G.s.visits_ex >> (k - 9)) & 1) != 0;
    return false;
}

static void vis_mark(int k)
{
    if (k >= 1 && k <= 8) G.s.visits |= (uint8_t)(1u << (k - 1));
    else if (k >= 9 && k < VIS_COUNT) G.s.visits_ex |= (uint8_t)(1u << (k - 9));
}

int visitors_seen_count(void)
{
    int n = 0;
    for (int k = 1; k < VIS_COUNT; k++) n += vis_seen(k);
    return n;
}

static void gift_at(int t, float x, float y, float vx, float vy)
{
    if (t < 0 || t >= T_COUNT) return;
    int k = prop_add(P_TRINKET, t, x, y, vx, vy, PF_GRAV | PF_STICK | PF_BOUNCE, 0);
    if (k >= 0) G.p[k].a = 0;
}

/* a trinket drops in through the lid (console, simulator, and the "lid drop" event) */
void extras_gift(int t)
{
    if (t < 0) t = irand(T_COUNT);
    float ux = -G.m.gx, uy = -G.m.gy, g = hypotf(ux, uy);
    if (g < 0.3f) { ux = 0; uy = -1; } else { ux /= g; uy /= g; }   /* in from the top (the jar's opening) */
    gift_at(t, ux * (JAR_R - 10), uy * (JAR_R - 10), -ux * 80, -uy * 80);
    vsfx(SFX_TICK);
}

/* he picks up trinkets he touches: new ones go in the hoard, spares get eaten */
static void hoard_tick(void)
{
    chomp_t *c = &G.c;
    for (int i = 0; i < MAXP; i++) {
        prop_t *p = &G.p[i];
        if (!p->alive || p->type != P_TRINKET || (p->flags & PF_HELD) || p->age < 0.6f) continue;
        if (!awake() || c->hidden || dist2d(p->x, p->y, c->x, c->y) > c->R + 3) {
            /* flat on a desk he goes and gets it */
            if (awake() && hypotf(G.m.gx, G.m.gy) < 0.22f && !c->hidden) {
                c->look_x = p->x;
                c->look_y = p->y;
                c->look_t = G.t + 1;
            }
            continue;
        }
        int t = p->sub;
        prop_kill(i);
        for (int k = 0; k < 6; k++)
            prop_add(P_SPARK, 0, p->x + frand() * 10 - 5, p->y + frand() * 10 - 5, 0, 0, 0, 0.8f);
        if (!((G.s.hoard >> t) & 1)) {
            G.s.hoard |= (uint16_t)(1u << t);
            vsfx(SFX_DING);
            set_mood(MOOD_HAPPY, 2);
            vsay(L_HOARD_NEW);
        } else {
            set_mouth(MOUTH_CHEW, 0.8f);
            vsfx(SFX_CRUNCH);
            vsay(L_HOARD_DUP);
        }
    }
}

/* ------------------------------------------------------------------ visitors */

static void vis_leave(void)
{
    G.vis.kind = VIS_NONE;
    G.vis.state = 0;
    G.vis.next = VISIT_GAP_S + frand() * VISIT_RAND_S;
    for (int i = 0; i < MAXP; i++)
        if (G.p[i].alive && (G.p[i].type == P_BUBBLE || G.p[i].type == P_BALL)) prop_kill(i);
}

static void vis_state(int st) { G.vis.state = (uint8_t)st; G.vis.st = 0; G.vis.talked = false; }

/* a point on the rim at angle a */
static void rim_at(float a, float *x, float *y) { *x = cosf(a) * rim_r(); *y = sinf(a) * rim_r(); }

/* which way is down, as a unit vector (straight down the screen when flat) */
static void down_dir(float *dx, float *dy)
{
    float g = hypotf(G.m.gx, G.m.gy);
    if (g < 0.3f) { *dx = 0; *dy = 1; } else { *dx = G.m.gx / g; *dy = G.m.gy / g; }
}

void extras_visit(int kind)
{
    chomp_t *c = &G.c;
    if (G.vis.kind) vis_leave();
    if (kind <= VIS_NONE || kind >= VIS_COUNT) {   /* choose: one not met yet first, never the same twice running */
        static int last;
        int pool[32], n = 0;
        for (int k = VIS_SNAIL; k < VIS_COUNT; k++) {
            if (k == last) continue;
            if (k == VIS_MOTH && G.lights_off) continue;
            if (k == VIS_SAUCER && (G.s.stage < STAGE_KID || G.kevin_mode == 2 || G.kevin_hat || irand(3))) continue;
            pool[n++] = k;
            if (!vis_seen(k)) pool[n++] = k;   /* new ones twice as likely */
        }
        kind = n ? pool[irand(n)] : VIS_SNAIL;
        last = kind;
    }
    memset(&G.vis, 0, sizeof(G.vis));
    G.vis.kind = (uint8_t)kind;
    vis_mark(kind);
    float dx, dy;
    down_dir(&dx, &dy);
    switch (kind) {
    case VIS_SNAIL:
        G.vis.a = atan2f(dy, dx) + (frand() - 0.5f) * 2.4f;   /* somewhere low */
        G.vis.vx = irand(2) ? 0.035f : -0.035f;               /* radians a second: slow */
        rim_at(G.vis.a, &G.vis.x, &G.vis.y);
        break;
    case VIS_MOTH:
        G.vis.x = (frand() - 0.5f) * 60;
        G.vis.y = -JAR_R;
        break;
    case VIS_CLOUD: {
        float side = irand(2) ? 1 : -1;
        G.vis.x = -dx * 38 - dy * side * (JAR_R + 10);
        G.vis.y = -dy * 38 + dx * side * (JAR_R + 10);
        break;
    }
    case VIS_BOTTLE:
        G.vis.x = clampv(c->x + (irand(2) ? -30 : 30), -40, 40);
        G.vis.y = JAR_R + 8;
        break;
    case VIS_BALL: {
        float ux = -dx, uy = -dy;
        int k = prop_add(P_BALL, 0, ux * (JAR_R - 8), uy * (JAR_R - 8), -ux * 90 + (frand() - 0.5f) * 80,
                         -uy * 90 + (frand() - 0.5f) * 80, PF_GRAV | PF_BOUNCE | PF_RIM, 70);
        G.vis.a = (float)k;
        vsfx(SFX_BOING);
        break;
    }
    case VIS_BUG: {
        rim_at(frand() * 2 * PI_F, &G.vis.x, &G.vis.y);
        break;
    }
    case VIS_SAUCER:
        G.vis.x = -dx * (JAR_R + 12);
        G.vis.y = -dy * (JAR_R + 12);
        vsfx(SFX_SAUCER);
        break;
    case VIS_DUCK:
        G.vis.x = clampv(c->x + (c->x > 0 ? -32 : 32), -38, 38);
        G.vis.y = -JAR_R - 6;
        G.vis.vy = 70;
        G.duck_taps = 0;
        vsfx(SFX_QUACK);
        break;
    case VIS_GHOST:
        G.vis.x = irand(2) ? -JAR_R - 8 : JAR_R + 8;
        G.vis.y = -18;
        G.vis.vx = G.vis.x < 0 ? 18 : -18;
        vsfx(SFX_SPOOK);
        break;
    case VIS_FIREFLY:
        G.vis.x = (frand() - 0.5f) * 70;
        G.vis.y = -JAR_R + 6;
        vsfx(SFX_BLIP);
        break;
    case VIS_PLANE:
        G.vis.x = -JAR_R - 8;
        G.vis.y = -24;
        G.vis.vx = 55;
        G.vis.vy = 10;
        vsfx(SFX_WHOOSH);
        break;
    case VIS_SPIDER:
        G.vis.x = clampv(c->x + (frand() - 0.5f) * 24, -32, 32);
        G.vis.y = -JAR_R + 2;
        break;
    default:
        break;
    }
    plat_log("visitor %d", kind);
}

/* the bottle: open it and read the note (a tap, or he bumps into it) */
static void bottle_open(void)
{
    chomp_t *c = &G.c;
    vis_state(3);
    vsfx(SFX_CORK);
    G.note_until = G.t + 7;
    int n = G.s.notes++;
    G.note_blank = n == 3 || (n > 6 && irand(8) == 0);   /* Kevin's: the paper is blank */
    if (playing()) {
        say_line(L_PICKUP_NOTE);
        say_after(1.4f, G.note_blank ? L_NOTE_BLANK : L_NOTE);   /* the blank one: he reads it anyway */
    }
    if (irand(3) == 0) gift_at(T_CAP, G.vis.x, G.vis.y - 6, 0, -20);
    set_mood(MOOD_LOOKUP, 3);
    (void)c;
}

/* the saucer drops what it took (a tap) */
static void saucer_drop(void)
{
    if (G.kevin_mode == 6) G.kevin_mode = 0;
    G.vis.took = 0;
    vis_state(3);
    vsfx(SFX_GOOD);
    vsay(L_SAUCER_SAVED);
    gift_at(T_STAR_ROCK, G.vis.x, G.vis.y + 10, 0, 40);
}

static void moth_off(void)
{
    if (G.vis.kind == VIS_MOTH && G.vis.state < 2) vis_state(2);
}

static void vis_tick(float dt)
{
    chomp_t *c = &G.c;
    __typeof__(G.vis) *V = &G.vis;
    bool flat = hypotf(G.m.gx, G.m.gy) < 0.22f;
    if (V->back_at > 0 && G.t > V->back_at && G.kevin_mode == 2) {   /* Kevin is back, in a hat */
        V->back_at = 0;
        G.kevin_mode = 0;
        G.kevin_hat = 1;
        float kx, ky;
        if (kevin_xy(&kx, &ky))
            for (int k = 0; k < 6; k++) prop_add(P_SPARK, 0, kx, ky - k * 6, 0, 0, 0, 0.8f);
        vsay(L_SAUCER_BACK);
    }
    if (!V->kind) {
        if (!awake() || !calm() || G.party) return;
        V->next -= dt;
        if (V->next > 0) return;
        if (irand(6) == 0) {   /* not a visitor: something drops in through the lid */
            static const uint8_t LID[] = {T_KEY, T_SPOON, T_DIE, T_BELL, T_BOOT};
            extras_gift(LID[irand(5)]);
            V->next = VISIT_GAP_S + frand() * VISIT_RAND_S;
            return;
        }
        extras_visit(-1);
        return;
    }
    V->t += dt;
    V->st += dt;
    /* he keeps an eye on it */
    if (awake() && V->kind != VIS_BALL && V->kind != VIS_BUBBLES && G.t > c->gaze_at - 1.4f) {
        c->gx_t = clampv((V->x - c->x) / 30, -1, 1);
        c->gy_t = clampv((V->y - c->y) / 30, -1, 1);
        c->gaze_at = G.t + 1.5f;
    }
    float d = dist2d(V->x, V->y, c->x, c->y);
    switch (V->kind) {
    case VIS_SNAIL:
        if (V->state == 0) {   /* creeping round the rim */
            V->a += V->vx * dt;
            rim_at(V->a, &V->x, &V->y);
            if (V->t > 3 && !V->talked) {
                V->talked = true;
                vsay(L_VISIT_SNAIL);
                if (playing()) show_hint("TAP SNAIL!", 4);
            }
            if (d < c->R + 10) { vis_state(1); vsfx(SFX_TICK); if (irand(2)) vsay(L_SNAIL_HIDE); }
            if (V->t > 50) vis_state(2);
            if (flat && awake()) { c->look_x = V->x; c->look_y = V->y; c->look_t = G.t + 1; }
        } else if (V->state == 1) {   /* in its shell */
            if (V->st > 4 && d > c->R + 8) vis_state(0);
            if (V->t > 60) vis_state(2);
        } else {   /* over the rim and away; sometimes it leaves something */
            float r = hypotf(V->x, V->y) + 0.01f;
            V->x += V->x / r * 6 * dt;
            V->y += V->y / r * 6 * dt;
            if (r > JAR_R + 6) {
                if (irand(5) < 2) gift_at(irand(2) ? T_BUTTON : T_THIMBLE, V->x / r * (JAR_R - 10), V->y / r * (JAR_R - 10), 0, 0);
                vis_leave();
            }
        }
        break;
    case VIS_MOTH: {
        float tx = c->x + sinf(V->t * 2.3f) * 14, ty = c->y - c->R - 10 + cosf(V->t * 3.1f) * 6;
        if (V->state == 0) {   /* flutters round his head */
            V->x += (tx - V->x) * fminf(1, dt * 2.5f) + sinf(V->t * 17) * 0.8f;
            V->y += (ty - V->y) * fminf(1, dt * 2.5f) + cosf(V->t * 13) * 0.8f;
            if (V->t > 2 && !V->talked) {
                V->talked = true;
                vsay(L_VISIT_MOTH);
                if (playing()) show_hint("TAP MOTH OR PWR LIGHTS", 5);
            }
            if (V->t > 7) vis_state(1);
        } else if (V->state == 1) {   /* lands on his nose; he looks at it; it tickles */
            V->x = c->x;
            V->y = c->y - c->R * 0.15f;
            c->gx_t = 0;
            c->gy_t = -0.2f;
            c->gaze_at = G.t + 0.5f;
            if (c->mood != MOOD_BULGE) set_mood(MOOD_BULGE, 3);
            if (V->st > 3) {   /* a-a-choo */
                vsfx(SFX_SNEEZE);
                chomp_hop(1.2f);
                c->sq_v -= 6;
                if (playing() && c->face == FACE_NORMAL && irand(2)) face_pop();
                else vsay(L_SNEEZE);
                vis_state(2);
            }
        } else {   /* off it goes, out of the top of the jar */
            V->y -= 70 * dt;
            V->x += sinf(V->t * 9) * 40 * dt;
            if (V->y < -JAR_R - 8) vis_leave();
        }
        break;
    }
    case VIS_CLOUD: {
        float dx, dy;
        down_dir(&dx, &dy);
        if (V->state == 0) {   /* drifts over his head (whichever way up the jar is) and rains on him */
            float tx = c->x - dx * (c->R + 22), ty = c->y - dy * (c->R + 22), tr = hypotf(tx, ty);
            if (tr > JAR_R - 16) { tx *= (JAR_R - 16) / tr; ty *= (JAR_R - 16) / tr; }
            V->x += (tx - V->x) * fminf(1, dt * 1.2f);
            V->y += (ty - V->y) * fminf(1, dt * 1.2f);
            bool over = dist2d(V->x, V->y, tx, ty) < 14;
            if (V->t > 1.5f && fmodf(V->t, 0.12f) < dt) {
                float sx = V->x + frand() * 16 - 8, sy = V->y + frand() * 4;
                float ex = c->x - sx, ey = c->y - sy, ed = hypotf(ex, ey) + 0.01f;
                prop_add(P_DROP, 0, sx, sy, ex / ed * 75, ey / ed * 75, PF_SPLAT, 1.3f);
            }
            if (over) {
                if (c->mouth == MOUTH_AUTO) set_mouth(MOUTH_O, 0.5f);
                c->wet = 6;
            }
            if (V->t > 3 && !V->talked) {
                V->talked = true;
                vsay(L_VISIT_CLOUD);
                if (playing()) show_hint("BLOW OR JIGGLE CLOUD!", 5);
            }
            if (V->t > 14) vis_state(2);
        } else if (V->state == 2 || V->state == 3) {   /* drifts (or is blown) away, sideways */
            float sp = V->state == 3 ? 160 : 30, side = V->vx >= 0 ? 1 : -1;
            if (V->st < dt * 1.5f) V->vx = V->x * -dy + V->y * dx >= 0 ? 1 : -1;   /* the nearer side */
            V->x += -dy * side * sp * dt;
            V->y += dx * side * sp * dt;
            if (hypotf(V->x, V->y) > JAR_R + 30) {
                if (V->state == 2 && c->wet > 0) vsay(L_WET);
                vis_leave();
            }
        } else if (V->state == 4) {   /* jiggled into a rainbow */
            if (V->st > 4.5f) vis_leave();
        }
        break;
    }
    case VIS_BUBBLES: {
        if (V->state == 0 && fmodf(V->t, 0.9f) < dt && V->t < 4.5f) {
            float dx, dy;
            down_dir(&dx, &dy);
            float side = (frand() - 0.5f) * 80;
            prop_add(P_BUBBLE, 2 + irand(3), dx * (JAR_R - 12) - dy * side, dy * (JAR_R - 12) + dx * side,
                     (frand() - 0.5f) * 10, 0, PF_FLOAT | PF_SPLAT, 10);
        }
        int left = 0;
        for (int i = 0; i < MAXP; i++) {
            prop_t *p = &G.p[i];
            if (!p->alive || p->type != P_BUBBLE) continue;
            left++;
            p->vx += sinf(p->age * 3 + i) * 12 * dt;
            float bd = dist2d(p->x, p->y, c->x, c->y);
            if (bd < c->R + p->sub) {   /* pops on his face */
                prop_kill(i);
                vsfx(SFX_POP);
                set_mood(MOOD_SHUT, 0.3f);
                if (!V->talked) { V->talked = true; vsay(L_BUBBLE); if (playing()) show_hint("TAP BUBBLES TO POP!", 4); }
            } else if (bd < c->R + 14) {
                set_mouth(MOUTH_HUGE, 0.25f);   /* tries to bite it */
            }
        }
        if (V->t > 5 && !left) vis_leave();
        break;
    }
    case VIS_BOTTLE:
        if (V->state == 0) {   /* bobs up from the bottom */
            V->y += (34 - V->y) * fminf(1, dt * 1.5f);
            if (V->t > 2.5f) { vis_state(1); vsay(L_BOTTLE); if (playing()) show_hint("TAP BOTTLE TO READ!", 5); }
        } else if (V->state == 1) {   /* waits to be opened (a tap, or he bumps into it) */
            V->y = 34 + sinf(V->t * 2) * 2;
            V->a = sinf(V->t * 1.5f) * 0.3f;
            if (flat && awake()) { c->look_x = V->x; c->look_y = V->y - 6; c->look_t = G.t + 1; }
            if (d < c->R + 6 && playing()) bottle_open();
            else if (V->st > 30) vis_state(2);   /* unread: it sinks again (no loss) */
        } else if (V->state == 2) {
            V->y += 20 * dt;
            if (V->y > JAR_R + 10) vis_leave();
        } else if (G.t > G.note_until) {
            vis_leave();
        }
        break;
    case VIS_BALL: {
        int k = (int)V->a;
        if (k < 0 || k >= MAXP || !G.p[k].alive || G.p[k].type != P_BALL) {   /* gone over the rim, or tired out */
            if (irand(10) < 3) gift_at(T_MARBLE, 0, 0, 0, 0);
            vis_leave();
            break;
        }
        prop_t *p = &G.p[k];
        V->x = p->x;
        V->y = p->y;
        if (V->t > 1 && !V->talked) { V->talked = true; vsay(L_VISIT_BALL); if (playing()) show_hint("DRAG OR FLICK BALL!", 4); G.ball_talk = G.t + 6; }
        if (flat && awake() && !(p->flags & PF_HELD)) { c->look_x = p->x; c->look_y = p->y; c->look_t = G.t + 1; }
        float bd = dist2d(p->x, p->y, c->x, c->y);
        if (bd < c->R + 6 && V->st > 1.5f) {
            float rvx = p->vx - c->vx, rvy = p->vy - c->vy, sp = hypotf(rvx, rvy);
            float nx = (p->x - c->x) / (bd + 0.01f), ny = (p->y - c->y) / (bd + 0.01f);
            if (sp > 110) {   /* bonk */
                c->vx -= nx * sp * 0.6f;
                c->vy -= ny * sp * 0.6f;
                chomp_hop(0.8f);
                set_mood(MOOD_SCARED, 1);
                vsfx(SFX_BOING);
                if (G.t > G.ball_talk) { vsay(L_BALL_BONK); G.ball_talk = G.t + 6; }
            } else {   /* he tries to eat it */
                set_mouth(MOUTH_HUGE, 0.4f);
                vsfx(SFX_SQUEAK);
                if (G.t > G.ball_talk && irand(2)) { vsay(L_BALL_BITE); G.ball_talk = G.t + 6; }
            }
            p->vx = nx * 120;
            p->vy = ny * 120;
            V->st = 0;   /* cool-down */
        }
        break;
    }
    case VIS_BUG:
        if (V->state == 0) {   /* flies in, in loops, and lands on top of him */
            float tx = c->x, ty = c->y - c->R + 2;
            V->x += (tx - V->x) * fminf(1, dt * 1.6f) + cosf(V->t * 7) * 30 * dt;
            V->y += (ty - V->y) * fminf(1, dt * 1.6f) + sinf(V->t * 7) * 30 * dt;
            if ((V->t > 4 && dist2d(V->x, V->y, tx, ty) < 7) || V->t > 7) {
                vis_state(1);
                vsay(L_VISIT_BUG);
                if (playing()) show_hint("TAP BUG FOR LUCK!", 5);
            }
        } else if (V->state == 1) {   /* sits on him; he stays very still and looks up */
            float ux = sinf(c->th), uy = -cosf(c->th);
            V->x = c->x + ux * (c->R - 1);
            V->y = c->y + uy * (c->R - 1);
            c->gx_t = ux * 0.3f;
            c->gy_t = -1;
            c->gaze_at = G.t + 0.5f;
            if (flat) { c->look_x = c->x; c->look_y = c->y; c->look_t = G.t + 1; }
            if (hypotf(c->vx, c->vy) > 140 || c->zoom > 0 || V->st > 15) vis_state(2);
        } else {   /* away */
            V->y -= 60 * dt;
            V->x += cosf(V->t * 6) * 30 * dt;
            if (V->y < -JAR_R - 8) vis_leave();
        }
        break;
    case VIS_SAUCER: {
        float dx, dy, kx = c->x, ky = c->y;
        down_dir(&dx, &dy);
        if (V->took == 1) kx = G.kevin_x, ky = G.kevin_y;
        else if (!V->took) kevin_xy(&kx, &ky);
        float hx = kx - dx * 34, hy = ky - dy * 34, hr = hypotf(hx, hy);   /* hover point */
        if (hr > JAR_R - 14) { hx *= (JAR_R - 14) / hr; hy *= (JAR_R - 14) / hr; }
        if (V->state == 0) {   /* comes down */
            V->x += (hx - V->x) * fminf(1, dt * 1.5f);
            V->y += (hy - V->y) * fminf(1, dt * 1.5f);
            if (V->t > 2.5f) {
                vis_state(1);
                vsay(L_VISIT_SAUCER);
                if (playing()) show_hint("TAP SAUCER TO SAVE!", 5);
                set_mouth(MOUTH_O, 2);
                float kx, ky;
                if (kevin_xy(&kx, &ky)) {
                    V->took = 1;
                    G.kevin_x = kx, G.kevin_y = ky;
                    G.kevin_mode = 6;
                } else {
                    V->took = 2;
                }
            }
        } else if (V->state == 1) {   /* the beam: Kevin floats up into it */
            if (V->took == 1) {
                G.kevin_x += (V->x - G.kevin_x) * fminf(1, dt * 0.5f);
                G.kevin_y += (V->y - G.kevin_y) * fminf(1, dt * 0.5f);
            }
            if (V->st > 5) {
                if (V->took == 1) { G.kevin_mode = 2; V->back_at = G.t + 25; }
                vsay(L_SAUCER_TOOK);
                vis_state(2);
            }
        } else {   /* up and away */
            V->x -= dx * 50 * dt;
            V->y -= dy * 50 * dt;
            if (hypotf(V->x, V->y) > JAR_R + 20) {
                float back = V->back_at;
                vis_leave();
                G.vis.back_at = back;
            }
        }
        break;
    }
    case VIS_DUCK: {
        if (V->state == 0) {   /* drops in and bobs beside him */
            float floor_y = clampv(c->y + 4, -10, 38);
            V->vy += 220 * dt;
            V->y += V->vy * dt;
            if (V->y > floor_y) {
                V->y = floor_y;
                V->vy = fabsf(V->vy) > 35 ? -V->vy * 0.45f : 0;
            }
            V->x = clampv(V->x + sinf(V->t * 2.2f) * 6 * dt, -42, 42);
            if (V->t > 1.2f && !V->talked) {
                V->talked = true;
                vsay(L_VISIT_DUCK);
                if (playing()) show_hint("TAP DUCK TO SQUEAK!", 5);
            }
            if (V->t > 32) vis_state(2);
        } else {   /* bounces up and out */
            V->y -= 95 * dt;
            V->x += sinf(V->t * 10) * 18 * dt;
            if (V->y < -JAR_R - 12) vis_leave();
        }
        break;
    }
    case VIS_GHOST: {
        if (V->state == 0) {   /* drifts in eerie waves */
            float tx = clampv(-c->x * 0.6f, -32, 32) + sinf(V->t * 1.4f) * 20;
            float ty = -18 + sinf(V->t * 2.8f) * 12;
            V->x += (tx - V->x) * fminf(1, dt * 1.6f);
            V->y += (ty - V->y) * fminf(1, dt * 1.6f);
            if (V->t > 1.0f && !V->talked) {
                V->talked = true;
                set_mood(MOOD_SCARED, 3);
                c->shiver = 0.5f;
                vsay(L_VISIT_GHOST);
                if (playing()) show_hint("TAP OR BLOW GHOST!", 5);
            }
            if (V->t > 18) vis_state(2);
        } else {   /* banished: floats away upward */
            V->y -= 85 * dt;
            V->x += cosf(V->t * 11) * 24 * dt;
            if (V->y < -JAR_R - 12) vis_leave();
        }
        break;
    }
    case VIS_FIREFLY: {
        if (V->state == 0) {   /* zips around in bright figure-8s */
            float tx = sinf(V->t * 1.8f) * 42;
            float ty = cosf(V->t * 2.7f) * 28 - 10;
            V->x += (tx - V->x) * fminf(1, dt * 3.5f);
            V->y += (ty - V->y) * fminf(1, dt * 3.5f);
            if (fmodf(V->t, 0.35f) < dt) prop_add(P_SPARK, 0, V->x, V->y, 0, 0, 0, 0.45f);
            if (V->t > 1.2f && !V->talked) {
                V->talked = true;
                vsay(L_VISIT_FIREFLY);
                if (playing()) show_hint("TAP THE FIREFLY!", 5);
            }
            if (V->t > 20) vis_state(2);
        } else {
            V->y -= 90 * dt;
            if (V->y < -JAR_R - 10) vis_leave();
        }
        break;
    }
    case VIS_PLANE: {
        if (V->state == 0) {   /* swoops in loops across the jar */
            float ang = V->t * 1.9f;
            float tx = cosf(ang) * 46;
            float ty = sinf(ang * 2.0f) * 22 - 12;
            V->vx = (tx - V->x) * 3.2f;
            V->vy = (ty - V->y) * 3.2f;
            V->x += V->vx * dt;
            V->y += V->vy * dt;
            if (V->t > 0.8f && !V->talked) {
                V->talked = true;
                c->sq_v += 4;
                vsay(L_VISIT_PLANE);
                if (playing()) show_hint("TAP OR JIGGLE PLANE!", 5);
            }
            if (V->t > 20) vis_state(2);
        } else {
            V->x += 120 * dt;
            V->y -= 45 * dt;
            if (hypotf(V->x, V->y) > JAR_R + 18) vis_leave();
        }
        break;
    }
    case VIS_SPIDER: {
        if (V->state == 0) {   /* rappels down on a silk thread above Chomp */
            float target_y = clampv(c->y - c->R - 16, -42, 6);
            V->y += (target_y - V->y) * fminf(1, dt * 1.5f) + sinf(V->t * 4) * 3 * dt;
            if (V->t > 1.8f && !V->talked) {
                V->talked = true;
                set_mood(MOOD_LOOKUP, 3);
                vsay(L_VISIT_SPIDER);
                if (playing()) show_hint("TAP OR JIGGLE SPIDER!", 5);
            }
            if (V->t > 18) vis_state(2);
        } else {   /* zips straight back up its thread */
            V->y -= 115 * dt;
            if (V->y < -JAR_R - 6) vis_leave();
        }
        break;
    }
    default:
        vis_leave();
        break;
    }
}

/* the drops of rain: gone when they hit him (and he drinks the ones that reach his mouth) */
static void rain_tick(void)
{
    chomp_t *c = &G.c;
    float mx, my;
    mouth_xy(&mx, &my);
    for (int i = 0; i < MAXP; i++) {
        prop_t *p = &G.p[i];
        if (!p->alive || p->type != P_DROP || p->sub != 0) continue;
        if (dist2d(p->x, p->y, c->x, c->y) < c->R) {
            prop_kill(i);
            if (dist2d(p->x, p->y, mx, my) < 6 && irand(4) == 0) vsfx(SFX_GULP);
        }
    }
}

/* a tap on Kevin: found him (when hiding), or he hops */
static bool kevin_tap(float x, float y)
{
    float kx, ky;
    if (G.kevin_mode != 6 && kevin_xy(&kx, &ky) && dist2d(x, y, kx, ky) < 7 && !chomp_hit(x, y, 0)) {
        if (G.kevin_mode == 5) {   /* found him */
            G.kevin_mode = 0;
            if (G.s.kevins < 255) G.s.kevins++;
            vsfx(SFX_GOOD);
            vsay(L_KEVIN_FOUND);
        } else {
            vsfx(SFX_BLIP);
        }
        G.kevin_hop = G.t + 1.2f;
        return true;
    }
    return false;
}

/* a tap on a visitor (jar coordinates) */
bool extras_touch_down(float x, float y)
{
    chomp_t *c = &G.c;
    if (!awake()) return false;
    /* bubbles pop */
    for (int i = 0; i < MAXP; i++) {
        prop_t *p = &G.p[i];
        if (p->alive && p->type == P_BUBBLE && dist2d(x, y, p->x, p->y) < p->sub + 5) {
            prop_kill(i);
            vsfx(SFX_POP);
            for (int k = 0; k < 3; k++) prop_add(P_SPARK, 0, p->x + frand() * 6 - 3, p->y + frand() * 6 - 3, 0, 0, 0, 0.5f);
            return true;
        }
    }
    __typeof__(G.vis) *V = &G.vis;
    float hitr = (V->kind == VIS_CLOUD || V->kind == VIS_SAUCER || V->kind == VIS_GHOST || V->kind == VIS_PLANE) ? 18 : 13;
    if (!V->kind || dist2d(x, y, V->x, V->y) > hitr)
        return kevin_tap(x, y);
    switch (V->kind) {
    case VIS_SNAIL:
        if (V->state == 0) { vis_state(1); vsfx(SFX_TICK); }
        return true;
    case VIS_MOTH:
    case VIS_BUG:
        if (V->state >= 2) return kevin_tap(x, y);
        if (V->kind == VIS_BUG) {
            G.s.bond = (uint8_t)gfx_mini(G.s.bond + 3, 100);
            for (int k = 0; k < 5; k++) prop_add(P_SPARK, 0, V->x + frand() * 8 - 4, V->y + frand() * 8 - 4, 0, 0, 0, 0.8f);
            vsay(L_BUG_GONE);
            if (irand(2)) gift_at(irand(2) ? T_PEBBLE : T_COIN, V->x, V->y, 0, 30);
        }
        vis_state(2);
        vsfx(SFX_WHOOSH);
        return true;
    case VIS_CLOUD:
        if (V->state == 0) { vis_state(3); vsfx(SFX_WHOOSH); vsay(L_CLOUD_BLOWN); }
        return true;
    case VIS_BOTTLE:
        if (V->state == 1 || V->state == 0) bottle_open();
        return true;
    case VIS_SAUCER:
        if (V->state <= 1) saucer_drop();
        return true;
    case VIS_DUCK:
        if (V->state != 0) return true;
        G.duck_taps++;
        V->vy = -75;
        vsfx(SFX_QUACK);
        prop_add(P_SPARK, 0, V->x, V->y - 4, 0, -10, 0, 0.6f);
        if (G.duck_taps >= 3) {
            vis_state(2);
            vsfx(SFX_TADA);
            touched_need(1, 10);
            vsay(L_DUCK_WIN);
            if (irand(2)) gift_at(irand(2) ? T_BUTTON : T_MARBLE, V->x, V->y, 0, 20);
        } else {
            vsay(L_DUCK_SQUEAK);
            if (playing()) show_hint("TAP DUCK AGAIN!", 3);
        }
        return true;
    case VIS_GHOST:
        if (V->state != 0) return true;
        vis_state(2);
        vsfx(SFX_POP);
        for (int k = 0; k < 6; k++)
            prop_add(P_STAR, 0, V->x + frand() * 14 - 7, V->y + frand() * 14 - 7, 0, -10, 0, 0.9f);
        touched_need(1, 8);
        set_mood(MOOD_HAPPY, 2);
        vsay(L_GHOST_GONE);
        return true;
    case VIS_FIREFLY:
        if (V->state != 0) return true;
        vis_state(2);
        vsfx(SFX_DING);
        G.glow_t = 12.0f;
        set_mouth(MOUTH_CHEW, 0.8f);
        for (int k = 0; k < 6; k++)
            prop_add(P_SPARK, 0, V->x + frand() * 10 - 5, V->y + frand() * 10 - 5, 0, -8, 0, 0.8f);
        touched_need(1, 10);
        vsay(L_FIREFLY_EAT);
        return true;
    case VIS_PLANE:
        if (V->state != 0) return true;
        vis_state(2);
        vsfx(SFX_GOOD);
        G.note_until = G.t + 5;
        G.note_blank = false;
        touched_need(1, 8);
        vsay(L_PLANE_CAUGHT);
        if (irand(5) < 2) gift_at(irand(2) ? T_COIN : T_BELL, V->x, V->y, 0, 25);
        return true;
    case VIS_SPIDER:
        if (V->state != 0) return true;
        vis_state(2);
        vsfx(SFX_ZOOM);
        touched_need(1, 6);
        vsay(L_SPIDER_GONE);
        if (irand(5) < 2) gift_at(irand(2) ? T_PEBBLE : T_BELL, V->x, V->y, 0, 30);
        return true;
    default:
        return kevin_tap(x, y);
    }
    (void)c;
}

/* blow, jiggle, shake: the cloud, ghost, plane, spider */
bool extras_event(const game_ev_t *e)
{
    __typeof__(G.vis) *V = &G.vis;
    if (V->state != 0) return false;
    if (V->kind == VIS_CLOUD) {
        if (e->type == EV_BLOW) {
            vis_state(3);
            vsfx(SFX_WHOOSH);
            vsay(L_CLOUD_BLOWN);
            touched_need(1, 3);
            return true;
        }
        if (e->type == EV_JIGGLE || e->type == EV_SHAKE_END) {
            vis_state(4);
            vsfx(SFX_TADA);
            set_mood(MOOD_HAPPY, 3);
            vsay(L_RAINBOW);
            touched_need(1, 8);
            return true;
        }
        return false;
    }
    if (V->kind == VIS_GHOST && e->type == EV_BLOW) {
        vis_state(2);
        vsfx(SFX_POP);
        for (int k = 0; k < 6; k++)
            prop_add(P_STAR, 0, V->x + frand() * 14 - 7, V->y + frand() * 14 - 7, 0, -10, 0, 0.9f);
        touched_need(1, 8);
        set_mood(MOOD_HAPPY, 2);
        vsay(L_GHOST_GONE);
        return true;
    }
    if (V->kind == VIS_PLANE && (e->type == EV_JIGGLE || e->type == EV_SHAKE_END)) {
        vis_state(2);
        vsfx(SFX_GOOD);
        G.note_until = G.t + 5;
        G.note_blank = false;
        touched_need(1, 8);
        vsay(L_PLANE_CAUGHT);
        return true;
    }
    if (V->kind == VIS_SPIDER && (e->type == EV_JIGGLE || e->type == EV_BLOW || e->type == EV_SHAKE_END)) {
        vis_state(2);
        vsfx(SFX_ZOOM);
        touched_need(1, 6);
        vsay(L_SPIDER_GONE);
        return true;
    }
    return false;
}

/* ------------------------------------------------------------------ payoffs for keeping going */

static float s_last_morning;

bool extras_lights(bool off)
{
    chomp_t *c = &G.c;
    if (off) {
        if (G.vis.kind == VIS_MOTH && G.vis.state < 2) { moth_off(); vsay(L_MOTH_GONE); }
        if (G.vis.kind == VIS_GHOST && G.vis.state == 0) { vis_state(2); vsfx(SFX_POP); vsay(L_GHOST_GONE); }
        return false;
    }
    /* back on after under two seconds of dark: a new morning (and so: breakfast) */
    if (!playing() || G.peekaboo_t > 2.0f || G.game != GAME_NONE || G.prank_until > G.t) return false;
    G.peekaboo = G.t - s_last_morning < 8 ? G.peekaboo + 1 : 1;
    s_last_morning = G.t;
    set_mood(MOOD_BULGE, 0.6f);
    chomp_hop(0.7f);
    vsfx(SFX_BLIP);
    if (G.peekaboo == 1) say_line(L_PEEKABOO1);
    else if (G.peekaboo == 2) say_line(L_PEEKABOO2);
    else {
        c->laugh = 2;
        set_mood(MOOD_LAUGH, 2);
        if (G.peekaboo == 3 || G.peekaboo == 6) say_line(L_PEEKABOO3);
        if (G.peekaboo == 5) hiccups_start(3);
    }
    return true;
}

bool extras_boop(void)
{
    chomp_t *c = &G.c;
    G.combo = G.t - G.combo_t < 0.7f ? G.combo + 1 : 1;
    G.combo_t = G.t;
    if (G.combo < 6 || !awake()) return false;
    G.combo = 0;   /* the sixth: he hits the top of the jar */
    float ux = sinf(c->th), uy = -cosf(c->th);
    c->vx += ux * 520;
    c->vy += uy * 520;
    c->pinball = 0.5f;
    c->dizzy = 1;
    set_mood(MOOD_SCARED, 1.5f);
    vsfx(SFX_BOING);
    G.bonk_t = 1.2f;   /* the stars and the "ow" when he gets there (extras_tick) */
    return true;
}

void extras_stroke(void)
{
    chomp_t *c = &G.c;
    G.stroke_run = G.t - G.stroke_run_t < 2.5f ? G.stroke_run + 1 : 1;
    G.stroke_run_t = G.t;
    if (c->melt > 0) { c->melt = fmaxf(c->melt, 2.0f); return; }   /* stays a puddle while you keep going */
    if (G.stroke_run < 10) return;
    G.stroke_run = 0;
    c->melt = 4.5f;   /* a puddle of contentment */
    vsfx(SFX_PURR);
    vsay(L_MELT);
}

/* a slow finger across the glass is a bug: he crouches, wiggles, pounces */
static void pounce_cb(int a)
{
    chomp_t *c = &G.c;
    (void)a;
    if (!G.touch.down || !awake()) return;
    float tx = G.touch.x - LC, ty = G.touch.y - LC, dx = tx - c->x, dy = ty - c->y, d = hypotf(dx, dy) + 0.01f;
    c->vx = dx / d * 380;
    c->vy = dy / d * 380;
    c->pinball = 0.4f;
    set_mouth(MOUTH_HUGE, 0.6f);
    vsfx(SFX_BITE);
    vsay(L_STALK);
}

void extras_stalk(float x, float y, float speed, float path)
{
    chomp_t *c = &G.c;
    if (G.stalked || !playing() || !calm() || speed < 12 || speed > 150 || path < 35) return;
    if (dist2d(x, y, c->x, c->y) < c->R + 10) return;
    G.stalked = true;
    c->sq_v += 5;           /* crouch */
    c->shiver = 0.5f;       /* the bottom wiggle */
    c->gx_t = clampv((x - c->x) / 30, -1, 1);
    c->gy_t = clampv((y - c->y) / 30, -1, 1);
    c->gaze_at = G.t + 1;
    cue(0.7f, pounce_cb, 0);
}

/* lifetime counts, announced once each (he counts kind things aloud, never mean ones) */
void extras_milestones(void)
{
    if (!playing() || plat_talking() || G.party) return;
    /* the counters are in the packed save record: read them by value, never through a pointer (alignment) */
    static const struct { uint8_t bit, which; uint16_t at; const char *say; } M[] = {
        {0x01, 0, 100, "Boop one hundred. Fine."},
        {0x02, 0, 500, "Boop five hundred. Wow."},
        {0x04, 1, 100, "Stroke one hundred. Fine."},
        {0x08, 1, 500, "Stroke five hundred. Melted."},
        {0x10, 2, 50, "Burp fifty. Proud."},
        {0x20, 2, 200, "Burp two hundred. Legend."},
        {0x40, 3, 50, "Meal fifty. Still hungry."},
        {0x80, 3, 200, "Meal two hundred. Warmed up."},
    };
    uint32_t n[4] = {G.s.boops, G.s.strokes, G.s.burps, G.s.meals};
    for (unsigned i = 0; i < sizeof(M) / sizeof(M[0]); i++) {
        if ((G.s.milestones & M[i].bit) || n[M[i].which] < M[i].at) continue;
        G.s.milestones |= M[i].bit;
        for (int k = 0; k < 6; k++) prop_add(P_STAR, 0, G.c.x + frand() * 30 - 15, G.c.y - G.c.R, 0, -10, 0, 1.2f);
        plat_sfx(SFX_TADA);
        say(M[i].say);
        return;
    }
}

/* ------------------------------------------------------------------ antics */

enum { A_FACT, A_LAW, A_COMPLAIN, A_SPEECH, A_PRACTICE, A_EXERCISE, A_SNEEZE, A_WHISTLE, A_STARE, A_LICK, A_HUM,
       A_KEVIN, A_BALANCE, A_HIDE_KEVIN,
       /* v6: interactive antics & helpful tips */
       A_MAGIC, A_FAINT, A_HIGHFIVE, A_WEATHER, A_MIRROR, A_FORTUNE, A_TIP,
       A_COUNT };
/* which can happen while he potters on his own: silent ones only */
static const bool SILENT_OK[A_COUNT] = {[A_STARE] = true, [A_LICK] = true, [A_EXERCISE] = true, [A_BALANCE] = true,
                                        [A_MIRROR] = true};

static const char *const LAWS[] = {
    "Giant brings snack", "Kevin pays rent", "No broccoli. Ever", "Hats are food", "Socks belong to me",
    "Round is the law", "Boops cost a crumb", "Kevin stays small", "No square things", "Naps are compulsory",
    "Every crumb is mine", "Giant says hello", "Snails go slower", "Second helpings. Always", "The glass stays shut",
    "Mornings need breakfast",
};
static const char *const COMPLAINTS[] = {
    "I wish to complain. Sock.", "My complaint. Still waiting.", "Complaint sent. To Kevin.",
    "Kevin ate my complaint.", "Complaint rejected. By me.", "New complaint. Same sock.",
};

static void balance_cb(int step)
{
    chomp_t *c = &G.c;
    if (step == 0) {   /* the crumb goes up... */
        float ux = sinf(c->th), uy = -cosf(c->th);
        int k = prop_add(P_CRUMB, 2, c->x + ux * (c->R + 3), c->y + uy * (c->R + 3), 0, 0, 0, 2.2f);
        (void)k;
        c->gx_t = 0;
        c->gy_t = -1;
        c->gaze_at = G.t + 2;
        cue(2.0f, balance_cb, 1);
    } else {   /* ...and down the hatch */
        set_mouth(MOUTH_HUGE, 0.3f);
        vsfx(SFX_GULP);
        if (irand(2)) say("Watch. Balance. Gulp.");
    }
}

static void exercise_cb(int n)
{
    chomp_t *c = &G.c;
    chomp_hop(0.9f);
    c->sq_v -= 3;
    if (n < 2) cue(0.45f, exercise_cb, n + 1);
    else if (playing() && irand(2)) say_line(L_EXERCISE);
}

static void antic_do(int a)
{
    chomp_t *c = &G.c;
    plat_log("antic %d", a);
    switch (a) {
    case A_FACT: say_line(L_FACT); break;
    case A_LAW: {
        char b[64];
        int n = ++G.s.laws;
        if (n % 5 == 0 && n > 3) {   /* every fifth: an old law goes */
            snprintf(b, sizeof(b), "Law %s. Cancelled. Too hard.", numw(n - 3));
        } else {
            const char *l = LAWS[(n - 1) % (int)(sizeof(LAWS) / sizeof(LAWS[0]))];
            snprintf(b, sizeof(b), "Law %s. %s.", numw(n), l);
        }
        set_mood(MOOD_HAPPY, 2);
        chomp_hop(0.5f);
        say(b);
        break;
    }
    case A_COMPLAIN: {
        if (G.s.complaint_nap != G.s.naps || G.s.complaint == 0) {   /* it moves on once a nap */
            G.s.complaint_nap = G.s.naps;
            G.s.complaint = (uint8_t)(G.s.complaint >= 6 ? 1 : G.s.complaint + 1);
        }
        set_mood(MOOD_ANGRY, 2);
        say(COMPLAINTS[(G.s.complaint - 1) % 6]);
        break;
    }
    case A_SPEECH: say_line(L_SPEECH); c->bow = 1.4f; break;
    case A_PRACTICE: c->bow = 2.0f; vsfx(SFX_THUD); if (irand(2)) say_after(0.6f, L_PRACTICE); break;
    case A_EXERCISE: exercise_cb(0); break;
    case A_SNEEZE:
        c->sq_v += 3;
        vsfx(SFX_SNEEZE);
        if (c->face == FACE_NORMAL && irand(2)) { face_pop(); }
        else { chomp_hop(1); say_after(0.4f, L_SNEEZE); }
        break;
    case A_WHISTLE:
        set_mouth(MOUTH_PUCKER, 1.5f);
        vsfx(SFX_WHISTLE);
        prop_add(P_NOTE, 0, c->x + 6, c->y, 6, -10, 0, 1.2f);
        if (irand(2)) say_after(1.0f, L_WHISTLE);
        break;
    case A_STARE:   /* straight at you, a slow blink */
        c->gx_t = 0;
        c->gy_t = 0;
        c->gaze_at = G.t + 3;
        c->blink_at = G.t + 2.2f;
        if (playing() && irand(2)) say_after(2.8f, L_STARE);
        break;
    case A_LICK: {   /* a lunge at the glass, mouth open */
        float r = hypotf(c->x, c->y);
        float nx = r > 4 ? c->x / r : 0, ny = r > 4 ? c->y / r : 1;
        c->vx += nx * 160;
        c->vy += ny * 160;
        set_mouth(MOUTH_WIDE, 2);
        if (playing() && irand(2)) say_after(1.2f, L_LICK);
        break;
    }
    case A_HUM:
        plat_sfx(SFX_TUNE);
        c->dance = 2;
        for (int i = 0; i < 3; i++) prop_add(P_NOTE, i, c->x + (i - 1) * 7, c->y - c->R, (i - 1) * 5, -10, 0, 1.6f);
        if (irand(2)) say_after(1.0f, L_HUM);
        break;
    case A_KEVIN: {
        float kx, ky;
        if (!kevin_xy(&kx, &ky)) { say_line(L_FACT); break; }
        c->gx_t = clampv((kx - c->x) / 30, -1, 1);
        c->gy_t = clampv((ky - c->y) / 30, -1, 1);
        c->gaze_at = G.t + 2.5f;
        G.kevin_hop = G.t + 2;
        if (irand(2)) say_after(1.2f, L_KEVIN_WATCH);
        break;
    }
    case A_BALANCE: balance_cb(0); break;
    case A_HIDE_KEVIN: {   /* Kevin goes and hides; tap him to find him */
        float a = frand() * 2 * PI_F, r = 20 + frand() * 40;
        G.kevin_x = cosf(a) * r;
        G.kevin_y = sinf(a) * r;
        G.kevin_mode = 5;
        G.kevin_hide_until = G.t + 75;
        if (playing()) {
            say("Kevin is hiding. Tap that dot.");
            show_hint("FIND & TAP KEVIN!", 6);
        }
        break;
    }
    case A_MAGIC:
        G.antic_wait = 1;
        G.antic_wait_until = G.t + 8.0f;
        c->shiver = 0.4f;
        say_line(L_MAGIC_ASK);
        if (playing()) show_hint("TAP ME FOR MAGIC!", 6);
        break;
    case A_FAINT:
        G.antic_wait = 2;
        G.antic_wait_until = G.t + 6.5f;
        c->bow = 5.0f;
        set_mood(MOOD_SAD, 5.0f);
        say_line(L_FAINT_ASK);
        if (playing()) show_hint("BOOP OR STROKE REVIVE!", 6);
        break;
    case A_HIGHFIVE:
        G.antic_wait = 3;
        G.antic_wait_until = G.t + 7.0f;
        set_mood(MOOD_HAPPY, 4.0f);
        say_line(L_HIGHFIVE_ASK);
        if (playing()) show_hint("TAP GLASS FOR HIGH 5!", 6);
        break;
    case A_WEATHER:
        G.antic_wait = 4;
        G.antic_wait_until = G.t + 6.0f;
        set_mood(MOOD_LOOKUP, 3.0f);
        say_line(L_WEATHER);
        break;
    case A_MIRROR:
        c->glass = 3.0f;
        set_mood(MOOD_HAPPY, 3.0f);
        if (playing()) say_line(L_MIRROR);
        break;
    case A_FORTUNE:
        set_mood(MOOD_LOOKUP, 3.0f);
        vsfx(SFX_MAGIC);
        for (int k = 0; k < 4; k++)
            prop_add(P_SPARK, 0, c->x + frand() * 20 - 10, c->y - c->R, 0, -10, 0, 0.9f);
        say_line(L_FORTUNE);
        break;
    case A_TIP:
        set_mood(MOOD_HAPPY, 2.5f);
        chomp_hop(0.4f);
        say_line(L_TIP);
        break;
    }
}

/* Player responds to an interactive antic: kind 0=tap chomp/boot, 1=stroke, 2=tap glass, 3=blow */
bool extras_antic_react(int kind, float x, float y)
{
    chomp_t *c = &G.c;
    if (!G.antic_wait || G.t > G.antic_wait_until) { G.antic_wait = 0; return false; }
    if (G.antic_wait == 1 && kind == 0) {   /* magic trick! */
        G.antic_wait = 0;
        vsfx(SFX_MAGIC);
        for (int k = 0; k < 8; k++)
            prop_add(k & 1 ? P_STAR : P_SPARK, 0, c->x + frand() * 24 - 12, c->y + frand() * 24 - 12, 0, -12, 0, 1.0f);
        spawn_crumbs(2, c->x, c->y - c->R * 0.5f);
        touched_need(1, 10);
        if (G.s.tricks_done < 255) G.s.tricks_done++;
        set_mood(MOOD_HAPPY, 2.5f);
        say_line(L_MAGIC_DO);
        return true;
    }
    if (G.antic_wait == 2 && (kind == 0 || kind == 1)) {   /* dramatic faint revived! */
        G.antic_wait = 0;
        c->bow = 0;
        chomp_hop(1.1f);
        vsfx(SFX_BOING);
        set_mood(MOOD_HAPPY, 2.5f);
        touched_need(1, 8);
        if (G.s.tricks_done < 255) G.s.tricks_done++;
        say_line(L_FAINT_UP);
        return true;
    }
    if (G.antic_wait == 3 && kind == 2) {   /* high five! */
        G.antic_wait = 0;
        c->vx = clampv((x - c->x) * 6, -320, 320);
        c->vy = clampv((y - c->y) * 6, -320, 320);
        vsfx(SFX_SPLAT);
        vsfx(SFX_GOOD);
        for (int k = 0; k < 5; k++)
            prop_add(P_STAR, 0, x + frand() * 14 - 7, y + frand() * 14 - 7, 0, -10, 0, 0.9f);
        touched_need(1, 8);
        if (G.s.tricks_done < 255) G.s.tricks_done++;
        set_mood(MOOD_HAPPY, 2.5f);
        say_line(L_HIGHFIVE_HIT);
        return true;
    }
    if (G.antic_wait == 4 && kind == 3) {   /* blew after weather forecast! */
        G.antic_wait = 0;
        vsfx(SFX_GOOD);
        for (int k = 0; k < 4; k++)
            prop_add(P_STAR, 0, c->x + frand() * 16 - 8, c->y - c->R, 0, -10, 0, 0.8f);
        touched_need(1, 6);
        say("Wind confirmed. Good forecast.");
        return true;
    }
    return false;
}

void extras_antic(int which)
{
    G.antic_next = G.t + ANTIC_GAP_S;
    if (which >= 0 && which < A_COUNT) { antic_do(which); return; }
    /* a shuffled deck, so the same one does not come twice in a row */
    int pool[A_COUNT], n = 0;
    for (int a = 0; a < A_COUNT; a++) {
        if ((G.antic_deck >> a) & 1) continue;
        if (!playing() && !SILENT_OK[a]) continue;
        if (G.s.stage < STAGE_KID && (a == A_FACT || a == A_LAW || a == A_COMPLAIN || a == A_SPEECH)) continue;
        if (a == A_COMPLAIN && G.s.complaint_nap == G.s.naps && G.s.complaint) continue;   /* once a nap */
        if ((a == A_KEVIN || a == A_HIDE_KEVIN) && (G.s.stage < STAGE_KID || G.kevin_mode == 2 || G.kevin_mode >= 5))
            continue;
        if (a == A_SNEEZE && G.c.face != FACE_NORMAL) continue;
        pool[n++] = a;
    }
    if (!n) {
        G.antic_deck = 0;
        if (which != -2) extras_antic(-2);   /* deck used up: shuffle once and try again */
        return;
    }
    int a = pool[irand(n)];
    G.antic_deck |= 1 << a;
    antic_do(a);
}

static void antic_tick(void)
{
    if (!awake() || !calm() || G.vis.kind || G.lights_off || G.party) return;
    if (G.t < G.antic_next || G.t - G.last_input < ANTIC_IDLE_S || plat_talking()) return;
    if (G.c.melt > 0 || G.c.zoom > 0 || G.c.laugh > 0 || G.c.floaty > 0 || G.c.fire > 0 || G.c.swell > 0.05f) return;
    extras_antic(-1);
    G.antic_next += frand() * 25 + (playing() ? 0 : 60);   /* rarer, and silent, when pottering */
}

/* ------------------------------------------------------------------ the loop */

void extras_init(void)
{
    memset(&G.vis, 0, sizeof(G.vis));
    G.vis.next = VISIT_FIRST_S;
    G.antic_next = 20;
    s_last_morning = -100;
}

void extras_nap(void)
{
    if (G.vis.kind) vis_leave();
    G.note_until = 0;
    G.antic_wait = 0;
    G.glow_t = 0;
    G.c.melt = 0;
    if (G.kevin_mode == 5 || G.kevin_mode == 6) G.kevin_mode = 0;
    if (G.vis.back_at > 0) { G.vis.back_at = 0; G.kevin_mode = 0; G.kevin_hat = 1; }   /* back while he slept */
}

void extras_tick(float dt)
{
    chomp_t *c = &G.c;
    if (G.pr == PR_EGG) return;
    vis_tick(dt);
    rain_tick();
    hoard_tick();
    antic_tick();
    if (G.glow_t > 0) {
        G.glow_t -= dt;
        if (fmodf(G.t, 0.45f) < dt)
            prop_add(P_SPARK, 0, c->x + (frand() - 0.5f) * c->R, c->y + (frand() - 0.5f) * c->R, 0, -8, 0, 0.5f);
    }
    if (G.antic_wait && (G.game != GAME_NONE || G.panel != PANEL_CLOSED || !awake())) {
        G.antic_wait = 0;
    } else if (G.antic_wait && G.t > G.antic_wait_until) {
        int w = G.antic_wait;
        G.antic_wait = 0;
        if (w == 1) vsay(L_MAGIC_MISS);
        else if (w == 2) { c->bow = 0; vsay(L_FAINT_SELF); }
        else if (w == 3) vsay(L_HIGHFIVE_MISS);
    }
    if (c->wet > 0) c->wet -= dt;
    if (G.kevin_mode == 5 && G.t > G.kevin_hide_until) G.kevin_mode = 0;   /* he gives up and comes out */
    if (G.bonk_t > 0) {   /* flying at the lid: stars where he hits it */
        G.bonk_t -= dt;
        float r = hypotf(c->x, c->y);
        if (r > JAR_R - c->R - 6 || G.bonk_t <= 0) {
            float nx = r > 1 ? c->x / r : 0, ny = r > 1 ? c->y / r : -1;
            for (int k = 0; k < 5; k++)
                prop_add(P_STAR, 0, c->x + nx * c->R + frand() * 14 - 7, c->y + ny * c->R + frand() * 14 - 7,
                         -nx * 20, -ny * 20, 0, 1.2f);
            vsfx(SFX_THUD);
            c->sq_v += 8;
            c->sq_nx = nx;
            c->sq_ny = ny;
            say_after(0.3f, L_BONK);
            G.bonk_t = 0;
        }
    }
    if (c->melt > 0) {   /* a puddle: flat, still, purring */
        c->melt -= dt;
        c->vx *= 0.8f;
        c->vy *= 0.8f;
        if (c->mood != MOOD_LOVE) set_mood(MOOD_LOVE, 1);
        if (c->melt <= 0) {
            c->melt = 0;
            c->sq_v -= 7;
            vsfx(SFX_BOING);
            if (irand(2)) vsay(L_REFORM);
        }
    }
    if (c->dance > 0 && G.game == GAME_NONE) {   /* singing: a sway and a bounce */
        c->dance -= dt;
        c->th_v += sinf(G.t * 9) * 25 * dt;
        if (fmodf(G.t, 0.5f) < dt) chomp_hop(0.35f);
        if (c->dance < 0) c->dance = 0;
    }
    static float ms;
    if ((ms += dt) > 1) { ms = 0; extras_milestones(); }
}

/* ------------------------------------------------------------------ pictures */

void draw_trinket(const band_t *B, int t, int x, int y)
{
    switch (t) {
    case T_BUTTON:
        fill_circle(B, x, y, 2, C_RED);
        HS(B, y, x - 1, x - 1, C_RED_SH);
        HS(B, y, x + 1, x + 1, C_RED_SH);
        break;
    case T_MARBLE: fill_circle(B, x, y, 2, C_CYAN); HS(B, y - 1, x - 1, x - 1, C_WHITE); break;
    case T_KEY:
        ring_circle(B, x - 2, y, 1, C_GOLD);
        HS(B, y, x - 1, x + 3, C_GOLD);
        HS(B, y + 1, x + 2, x + 2, C_GOLD);
        HS(B, y + 1, x + 3, x + 3, C_GOLD_DK);
        break;
    case T_COIN: fill_circle(B, x, y, 2, C_GOLD); HS(B, y, x, x, C_GOLD_DK); break;
    case T_PEBBLE: fill_ellipse(B, x, y, 3, 2, C_GRY); HS(B, y - 1, x - 1, x, C_WHITE); break;
    case T_THIMBLE:
        for (int j = -2; j <= 2; j++) HS(B, y + j, x - 1 - (j + 2) / 2, x + 1 + (j + 2) / 2, C_GRY);
        HS(B, y, x - 1, x - 1, C_GRY_SH);
        HS(B, y, x + 1, x + 1, C_GRY_SH);
        break;
    case T_CAP: fill_ellipse(B, x, y, 3, 1, C_RED); HS(B, y + 1, x - 3, x + 3, C_RED_SH); break;
    case T_SPOON:
        fill_ellipse(B, x - 2, y, 2, 1, C_GRY);
        HS(B, y, x, x + 3, C_GRY_SH);
        break;
    case T_DIE:
        for (int j = -2; j <= 2; j++) HS(B, y + j, x - 2, x + 2, C_WHITE);
        HS(B, y - 1, x - 1, x - 1, C_BG);
        HS(B, y + 1, x + 1, x + 1, C_BG);
        break;
    case T_STAR_ROCK:
        HS(B, y - 2, x, x, C_LIME);
        HS(B, y - 1, x - 1, x + 1, C_LIME);
        HS(B, y, x - 2, x + 2, C_PUR);
        HS(B, y + 1, x - 1, x + 1, C_LIME);
        HS(B, y + 2, x - 1, x - 1, C_LIME);
        HS(B, y + 2, x + 1, x + 1, C_LIME);
        break;
    case T_BELL:
        for (int j = -2; j <= 1; j++) HS(B, y + j, x - 1 - (j + 2) / 2, x + 1 + (j + 2) / 2, C_GOLD);
        HS(B, y + 2, x, x, C_GOLD_DK);
        break;
    case T_BOOT:
        for (int j = -2; j <= 0; j++) HS(B, y + j, x - 1, x, C_BROWN);
        HS(B, y + 1, x - 1, x + 2, C_BROWN);
        HS(B, y + 2, x - 1, x + 2, C_BROWN_DK);
        break;
    default: break;
    }
}

static void draw_note_card(const band_t *B)
{
    int w = 40, h = 24, x0 = LC + (int)G.c.x - w / 2, y0 = LC + (int)(G.c.y + G.c.R * 0.15f);
    rect(B, x0, y0, w, h, C_CREAM);
    frame(B, x0, y0, w, h, C_TAN);
    if (!G.note_blank)   /* scribbles: the words are in the caption */
        for (int j = 0; j < 3; j++) {
            int len = j == 2 ? 16 : 28 - j * 4;
            for (int i = 0; i < len; i += 5) HS(B, y0 + 5 + j * 6, x0 + 5 + i, x0 + 7 + i + (i * 7 + j) % 3, C_GRY_SH);
        }
}

/* behind him: the snail's trail, the rainbow, the bottle coming up from the bottom */
void extras_draw_back(const band_t *B)
{
    __typeof__(G.vis) *V = &G.vis;
    if (V->kind == VIS_SNAIL) {
        for (int i = 1; i < 14; i++) {
            float a = V->a - V->vx * i * 2.5f;
            int x = LC + (int)lroundf(cosf(a) * rim_r()), y = LC + (int)lroundf(sinf(a) * rim_r());
            if ((i + (int)(G.t * 4)) % 3) HS(B, y, x, x, C_SHINE);
        }
    }
    if (V->kind == VIS_CLOUD && V->state == 4) {   /* the rainbow, over him */
        static const uint8_t RB[] = {C_RED, C_ORANGE, C_LEMON, C_LIME, C_CYAN, C_PUR};
        int cx = LC + (int)G.c.x, cy = LC + (int)(G.c.y + G.c.R * 0.3f);
        for (int k = 0; k < 6; k++) {
            int r = (int)(G.c.R * 1.9f) - k * 2;
            for (int i = 0; i <= 40; i++) {
                float a = PI_F + PI_F * i / 40.0f;
                int x = cx + (int)lroundf(cosf(a) * r), y = cy + (int)lroundf(sinf(a) * r);
                HS(B, y, x, x + 1, RB[k]);
            }
        }
    }
    if (V->kind == VIS_BOTTLE && V->state != 3) {
        int x = LC + (int)lroundf(V->x), y = LC + (int)lroundf(V->y);
        float s = sinf(V->a), co = cosf(V->a);
        for (int j = -6; j <= 5; j++) {   /* a tilted bottle: body, neck, cork */
            int half = j < -3 ? 1 : 3;
            int ox = (int)lroundf(-s * j);
            uint8_t col = j < -5 ? C_BROWN : (j < -3 ? C_CYAN_DK : C_CYAN_DK);
            HS(B, y + (int)lroundf(co * j), x + ox - half, x + ox + half, col);
        }
        HS(B, y, x - 1, x + 1, C_CREAM);   /* the note inside */
        HS(B, y + 1, x - 1, x + 1, C_CREAM);
    }
}

/* in front of him: the creatures, the saucer and its beam, the note being read, rain on him */
void extras_draw_front(const band_t *B)
{
    chomp_t *c = &G.c;
    __typeof__(G.vis) *V = &G.vis;
    int x = LC + (int)lroundf(V->x), y = LC + (int)lroundf(V->y);
    switch (V->kind) {
    case VIS_SNAIL: {
        fill_circle(B, x, y - 1, 3, C_BROWN);                 /* shell */
        ring_circle(B, x, y - 1, 1, C_BROWN_DK);
        if (V->state != 1) {                                  /* body and stalks */
            int dir = V->vx > 0 ? 1 : -1;
            HS(B, y + 2, x - 4, x + 4, C_TAN);
            HS(B, y + 1, x + dir * 4, x + dir * 5, C_TAN);
            HS(B, y - 1, x + dir * 5, x + dir * 5, C_TAN);
            HS(B, y - 2, x + dir * 6, x + dir * 6, C_EYE);
        }
        break;
    }
    case VIS_MOTH: {
        bool up = ((int)(G.t * 18)) & 1;
        fill_ellipse(B, x, y, 1, 2, C_BROWN_DK);
        if (V->state == 1) { fill_ellipse(B, x - 3, y, 2, 2, C_TAN); fill_ellipse(B, x + 3, y, 2, 2, C_TAN); }
        else if (up) { fill_ellipse(B, x - 3, y - 2, 3, 1, C_TAN); fill_ellipse(B, x + 3, y - 2, 3, 1, C_TAN); }
        else { fill_ellipse(B, x - 3, y + 1, 3, 2, C_TAN); fill_ellipse(B, x + 3, y + 1, 3, 2, C_TAN); }
        break;
    }
    case VIS_CLOUD:
        if (V->state == 4) break;
        fill_ellipse(B, x - 7, y + 1, 7, 5, C_GRY_SH);
        fill_ellipse(B, x + 6, y + 1, 8, 5, C_GRY_SH);
        fill_ellipse(B, x, y - 3, 8, 6, C_GRY);
        fill_ellipse(B, x - 3, y - 4, 3, 2, C_WHITE);
        break;
    case VIS_BUG: {
        fill_ellipse(B, x, y, 3, 2, C_RED);
        HS(B, y - 2, x - 1, x + 1, C_BG);                  /* head */
        HS(B, y, x - 2, x - 2, C_BG);
        HS(B, y + 1, x + 1, x + 1, C_BG);
        HS(B, y - 1, x, x, C_BG);
        if (V->state != 1 && (((int)(G.t * 20)) & 1)) { HS(B, y - 3, x - 4, x - 2, C_WHITE); HS(B, y - 3, x + 2, x + 4, C_WHITE); }
        break;
    }
    case VIS_SAUCER: {
        if (V->state == 1) {   /* the beam: a widening cone */
            float tx = V->took == 1 ? G.kevin_x : V->x, ty = V->took == 1 ? G.kevin_y : V->y + 30;
            float bx = tx - V->x, by = ty - V->y, bl = hypotf(bx, by) + 0.01f;
            for (int k = 2; k < (int)bl + 4; k += 3) {   /* rings along the beam, moving down it */
                float f = (k + fmodf(G.t * 20, 3.0f)) / bl;
                int rx = x + (int)(bx * f), ry = y + (int)(by * f), half = 2 + k / 4;
                HS(B, ry, rx - half, rx + half, C_CYAN);
            }
        }
        fill_ellipse(B, x, y, 11, 3, C_GRY);
        fill_ellipse(B, x, y - 3, 5, 3, C_CYAN);
        HS(B, y + 1, x - 9, x + 9, C_GRY_SH);
        for (int i = -2; i <= 2; i++)
            if ((i + (int)(G.t * 6)) & 1) HS(B, y, x + i * 4, x + i * 4, C_GOLD);
        break;
    }
    case VIS_DUCK: {
        fill_ellipse(B, x, y + 2, 5, 3, C_LEMON);             /* body */
        fill_circle(B, x + 3, y - 2, 3, C_LEMON);             /* head */
        HS(B, y - 2, x + 6, x + 8, C_ORANGE);                 /* beak */
        HS(B, y - 1, x + 6, x + 7, C_ORANGE);
        HS(B, y - 3, x + 4, x + 4, C_EYE);                    /* eye */
        HS(B, y + 2, x - 2, x + 1, C_GOLD);                   /* wing */
        break;
    }
    case VIS_GHOST: {
        int bob = (int)(sinf(G.t * 5) * 1.5f);
        fill_circle(B, x, y - 2 + bob, 6, C_WHITE);
        rect(B, x - 6, y - 2 + bob, 13, 6, C_WHITE);
        for (int i = -4; i <= 4; i += 4) fill_circle(B, x + i, y + 4 + bob, 2, C_WHITE);
        fill_ellipse(B, x - 2, y - 2 + bob, 1, 2, C_BG);      /* eyes */
        fill_ellipse(B, x + 2, y - 2 + bob, 1, 2, C_BG);
        if (((int)(G.t * 6)) & 1) HS(B, y - 8 + bob, x, x, C_CYAN);
        break;
    }
    case VIS_FIREFLY: {
        uint8_t core = ((int)(G.t * 10)) & 1 ? C_LEMON : C_LIME;
        fill_circle(B, x, y, 2, core);
        HS(B, y, x, x, C_WHITE);
        int wy = ((int)(G.t * 22)) & 1 ? -2 : 1;
        HS(B, y + wy, x - 4, x - 2, C_WHITE);
        HS(B, y + wy, x + 2, x + 4, C_WHITE);
        break;
    }
    case VIS_PLANE: {
        if (V->vx >= 0) {
            HS(B, y, x - 6, x + 6, C_WHITE);
            HS(B, y - 1, x - 5, x + 3, C_WHITE);
            HS(B, y - 2, x - 4, x, C_WHITE);
            HS(B, y + 1, x - 4, x + 2, C_GRY);
            HS(B, y + 2, x - 3, x - 1, C_GRY);
        } else {
            HS(B, y, x - 6, x + 6, C_WHITE);
            HS(B, y - 1, x - 3, x + 5, C_WHITE);
            HS(B, y - 2, x, x + 4, C_WHITE);
            HS(B, y + 1, x - 2, x + 4, C_GRY);
            HS(B, y + 2, x + 1, x + 3, C_GRY);
        }
        break;
    }
    case VIS_SPIDER: {
        for (int r = LC - JAR_R; r < y - 2; r++) HS(B, r, x, x, C_GRY);   /* silk thread */
        fill_circle(B, x, y, 3, C_EYE);                                    /* body */
        HS(B, y + 1, x - 1, x - 1, C_WHITE);                               /* eyes */
        HS(B, y + 1, x + 1, x + 1, C_WHITE);
        int wag = ((int)(G.t * 8)) & 1;
        for (int k = -1; k <= 1; k++) {
            HS(B, y + k * 2 + wag, x - 6, x - 3, C_EYE);
            HS(B, y + k * 2 - wag, x + 3, x + 6, C_EYE);
        }
        break;
    }
    default: break;
    }
    if (c->wet > 0 && awake()) {   /* drips off him */
        for (int k = 0; k < 3; k++) {
            float ph = fmodf(G.t * 1.5f + k * 0.37f, 1.0f);
            int dx = LC + (int)(c->x + (k - 1) * c->R * 0.6f), dy = LC + (int)(c->y + c->R * 0.6f + ph * 8);
            fill_circle(B, dx, dy, 1, C_WATER);
        }
    }
    if (G.note_until > G.t) draw_note_card(B);
}
