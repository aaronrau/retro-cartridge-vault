// Mini-games (docs/chomp-pet-plan.md section 10): one verb each, 20-60 seconds. A loss is a
// raspberry, never a screen. A win is a prize food.
#include <stdio.h>
#include <string.h>
#include "game_int.h"

enum { V_TILT, V_TAP, V_JIGGLE, V_BOOP, V_LIGHTS, V_FREEZE, V_COUNT };
static const char *const VERB_SAY[V_COUNT] = {"Tilt.", "Tap.", "Jiggle.", "Boop.", "Lights.", "Freeze."};
static const char *const LETTER_SAY[26] = {"Ay.", "Bee.", "See.", "Dee.", "Ee.", "Eff.", "Gee.", "Aitch.", "Eye.",
                                           "Jay.", "Kay.", "Ell.", "Em.", "En.", "Oh.", "Pee.", "Cue.", "Are.",
                                           "Ess.", "Tee.", "You.", "Vee.", "Double you.", "Ex.", "Why.", "Zed."};

/* G.game_state: 0 intro, 1 waiting for input, 2 between rounds, 3 ending */
static bool s_trap, s_tripped;
static float s_base_gx, s_base_gy;
static int s_last_verb = -1, s_rotate;

const char *minigame_name(minigame_t g)
{
    static const char *const N[GAME_COUNT] = {"-", "Chomp says", "Staring contest", "Snack rain", "Burp alphabet",
                                              "Left or right", "Musical statues", "Hide and seek"};
    return g < GAME_COUNT ? N[g] : "?";
}

bool minigame_unlocked(minigame_t g)
{
    switch (g) {
    case GAME_LR: case GAME_RAIN: case GAME_SAYS: return true;
    case GAME_STARE: case GAME_STATUE: case GAME_SEEK: case GAME_ALPHA: return true;
    default: return false;
    }
}

static void next_round(int arg);

void minigame_start(minigame_t g)
{
    if (G.game != GAME_NONE || G.pr == PR_ASLEEP || G.s.stage < STAGE_CHOMPLET) return;
    if (g == GAME_NONE) {   /* rotate cleanly across the 3 classic Tamagotchi games */
        static const minigame_t CORE[3] = {GAME_LR, GAME_RAIN, GAME_SAYS};
        g = CORE[s_rotate++ % 3];
    }
    if (!minigame_unlocked(g)) g = GAME_LR;
    plat_log("game: %s", minigame_name(g));
    G.game = g;
    G.game_t = 0;
    G.game_round = G.game_score = G.game_miss = 0;
    G.game_state = 0;
    G.game_ok = false;
    G.panel = PANEL_CLOSED;
    G.ses.games++;
    s_tripped = false;
    G.c.lean = 0;
    switch (g) {
    case GAME_SAYS:
        say("Chomp says! Tap, tilt, or press boot.");
        show_hint("DO WHAT CHOMP SAYS!", 4);
        G.game_window = 3.2f;
        break;
    case GAME_STARE:
        say("Staring contest. Hold still. Stay quiet.");
        show_hint("HOLD STILL & QUIET!", 5);
        G.game_until = 12;
        break;
    case GAME_RAIN:
        say("Snack catch! Tilt or drag to catch treats.");
        show_hint("CATCH SNACKS! DODGE SOCKS", 5);
        G.game_until = 18;
        break;
    case GAME_ALPHA:
        G.c.swell = 1;
        G.burp_letter = 0;
        G.s.alpha_plays++;
        say("Burp alphabet. Tap me to burp.");
        show_hint("TAP ME TO BURP A-Z!", 6);
        break;
    case GAME_LR:
        say("Guess left or right! Tap a side.");
        show_hint("TAP LEFT OR RIGHT!", 5);
        break;
    case GAME_STATUE:
        say("Tap a beat. I dance. Stop to freeze.");
        show_hint("TAP BEAT, THEN STOP!", 5);
        G.game_until = 35;
        G.game_b = 0;
        break;
    case GAME_SEEK:
        say("Hide and seek. Drag finger. Listen.");
        show_hint("HEAR BEEPS. TAP ME!", 6);
        G.lights_off = true;
        G.c.invisible = 1;
        G.c.x = frand() * 80 - 40;
        G.c.y = frand() * 80 - 40;
        G.game_until = 40;
        break;
    default: break;
    }
    if (g == GAME_SAYS || g == GAME_LR) cue(1.8f, next_round, 0);
    else G.game_state = 1;
}

void minigame_stop(bool won)
{
    if (G.game == GAME_NONE) return;
    minigame_t g = G.game;
    G.game = GAME_NONE;
    G.pict_until = 0;
    G.c.invisible = 0;
    G.c.dance = 0;
    if (g == GAME_SEEK) G.lights_off = false;
    if (g == GAME_ALPHA) G.c.swell = 0;
    plat_log("game over: %s score %d miss %d -> %s", minigame_name(g), G.game_score, G.game_miss, won ? "won" : "lost");
    touched_need(1, won ? 40 : 25);   /* any game fills Happy */
    if (won) {
        for (int k = 0; k < 5; k++)
            prop_add(P_STAR, 0, G.c.x + frand() * 24 - 12, G.c.y - G.c.R, frand() * 24 - 12, -22, PF_FLOAT, 1.4f);
        plat_sfx(SFX_TADA);
        say("You win! Fun game!");
        award_evo(EVO_PLAY, 1, true);
    } else {
        plat_sfx(SFX_RASPBERRY);
        say("Good try! Play again soon.");
        if (G.game_round > 0 || G.game_score > 0) award_evo(EVO_PLAY, 1, false);
    }
    extern void minigame_wish_hook(void);
    minigame_wish_hook();
}

static void next_round(int arg)
{
    (void)arg;
    if (G.game == GAME_NONE) return;
    if (G.game == GAME_SAYS) {
        int rounds = 4;
        if (G.game_round >= rounds || G.game_miss >= 2) {
            minigame_stop(G.game_score >= 2);
            return;
        }
        G.game_round++;
        static const int SIMPLE_V[3] = {V_TAP, V_TILT, V_BOOP};
        int v;
        do v = SIMPLE_V[irand(3)]; while (v == s_last_verb);
        s_last_verb = v;
        s_trap = false;
        G.game_verb = v;
        say(VERB_SAY[v]);
        G.pict = 100 + v;
        G.pict_until = G.t + G.game_window + 0.8f;
        G.game_t = 0;
        G.game_state = 1;
        s_base_gx = G.m.gx;
        s_base_gy = G.m.gy;
    } else if (G.game == GAME_LR) {
        if (G.game_round >= 3) { minigame_stop(G.game_score >= 2); return; }
        G.game_round++;
        G.game_verb = -1;   /* the player's guess: -1 none, 0 left, 1 right */
        G.game_t = 0;
        G.game_state = 1;
        set_mood(MOOD_SHUT, 3);
        say(G.game_round == 1 ? "Left or right?" : "Next guess!");
    }
}

static void says_result(bool ok)
{
    G.game_state = 2;
    G.pict_until = 0;
    if (ok) {
        G.game_score++;
        plat_sfx(SFX_GOOD);
        set_mood(MOOD_HAPPY, 0.6f);
        G.game_window = G.game_window * 0.9f < 1.2f ? 1.2f : G.game_window * 0.9f;
    } else {
        G.game_miss++;
        plat_sfx(SFX_BAD);
        set_mood(MOOD_SAD, 0.6f);
    }
    cue(0.9f, next_round, 0);
}

static void says_answer(int verb)
{
    if (G.game_state != 1) return;
    bool ok;
    if (G.game_verb < 0) ok = true;              /* "Jaggle.": anything goes */
    else if (s_trap) ok = verb != V_TAP;
    else if (G.game_verb == V_FREEZE) ok = false; /* any input during freeze loses the round */
    else ok = verb == G.game_verb;
    says_result(ok);
}

static void lr_guess(int side)
{
    if (G.game_state != 1 || G.game_verb >= 0) return;
    G.game_verb = side;
    int look = irand(2);
    bool cheat = G.s.manners < -20 && irand(2) == 0;
    G.c.mood = MOOD_NEUTRAL;
    G.c.gx_t = look ? 1 : -1;
    G.c.gy_t = 0;
    G.c.gaze_at = G.t + 1.5f;
    if (cheat && look == side) {   /* he cheats where you can see it */
        G.c.gx_t = look ? -1 : 1;
        look = !look;
        say_line(L_LR_CHEAT);
    }
    if (look == side) { G.game_score++; plat_sfx(SFX_GOOD); }
    else { G.game_miss++; plat_sfx(SFX_BAD); }
    G.game_state = 2;
    cue(1.6f, next_round, 0);
}

bool minigame_event(const game_ev_t *e)
{
    if (G.game == GAME_NONE) return false;
    switch (G.game) {
    case GAME_SAYS:
        switch (e->type) {
        case EV_TOUCH_DOWN: says_answer(V_TAP); return true;
        case EV_TOUCH_UP: case EV_TOUCH_MOVE: return true;
        case EV_JIGGLE: case EV_SHAKE_START: says_answer(V_JIGGLE); return true;
        case EV_BOOT_TAP: says_answer(V_BOOP); return true;
        case EV_PWR_TAP: minigame_stop(G.game_score >= 2); return true;
        case EV_SHAKE_END: case EV_FLIP: return true;
        default: return false;
        }
    case GAME_STARE:
        if (e->type == EV_TOUCH_DOWN || e->type == EV_BOOT_TAP || e->type == EV_PWR_TAP || e->type == EV_JIGGLE ||
            e->type == EV_SHAKE_START) {
            if (G.game_state == 1) { G.game_state = 3; say_line(L_STARE_LOSE); minigame_stop(false); }
            return true;
        }
        return e->type == EV_TOUCH_UP || e->type == EV_TOUCH_MOVE || e->type == EV_SHAKE_END;
    case GAME_RAIN:
        if (e->type == EV_TOUCH_DOWN || e->type == EV_TOUCH_MOVE) {
            /* Allow direct touch steering left/right on a desk as well as gyro tilt! */
            float tx = e->x - LC;
            G.c.vx += (tx - G.c.x) * 4.5f;
            return true;
        }
        if (e->type == EV_PWR_TAP) { minigame_stop(G.game_score >= 5); return true; }
        return e->type == EV_TOUCH_UP;
    case GAME_ALPHA:
        return false;   /* burps are fired by tapping him, as with any soda */
    case GAME_LR:
        if (e->type == EV_TOUCH_DOWN) { lr_guess(e->x >= LC); return true; }
        if (e->type == EV_PWR_TAP) { minigame_stop(G.game_score >= 2); return true; }
        return e->type == EV_TOUCH_UP || e->type == EV_TOUCH_MOVE;
    case GAME_STATUE:
        if (e->type == EV_BOOT_TAP || (e->type == EV_TOUCH_DOWN)) {
            G.game_a = G.t;          /* last beat */
            G.c.dance = 1;
            G.game_state = 1;
            plat_sfx(SFX_TICK);
            chomp_hop(0.3f);
            return true;
        }
        return e->type == EV_TOUCH_UP || e->type == EV_TOUCH_MOVE;
    case GAME_SEEK:
        if (e->type == EV_TOUCH_DOWN || e->type == EV_TOUCH_MOVE) {
            float d = hypotf(e->x - LC - G.c.x, e->y - LC - G.c.y);
            if (e->type == EV_TOUCH_DOWN && d < G.c.R + 6) {
                G.game_score++;
                G.c.invisible = 0;
                plat_sfx(SFX_DING);
                say_line(L_SEEK_FOUND);
                G.lights_off = false;
                if (G.game_score >= 3) { minigame_stop(true); return true; }
                G.game_state = 2;
                G.game_b = G.t + 2.5f;
            } else if (G.t - G.game_a > 0.1f + d / 200.0f) {   /* beeps rise as your finger nears */
                G.game_a = G.t;
                plat_sfx(SFX_TICK);
            }
            return true;
        }
        if (e->type == EV_PWR_TAP) return true;
        return e->type == EV_TOUCH_UP;
    default:
        return false;
    }
}

void minigame_tick(float dt)
{
    if (G.game == GAME_NONE) return;
    G.game_t += dt;
    chomp_t *c = &G.c;
    switch (G.game) {
    case GAME_SAYS:
        if (G.game_state == 1) {
            /* tilt: the gravity direction moved by more than about 25 degrees */
            float d = hypotf(G.m.gx - s_base_gx, G.m.gy - s_base_gy);
            if (d > 0.42f) says_answer(V_TILT);   /* during "Freeze." a tilt loses */
            else if (G.game_t > G.game_window) {
                /* time is up: right if the order was to keep still, wrong otherwise */
                says_result(G.game_verb == V_FREEZE || s_trap || G.game_verb < 0);
            }
        }
        break;
    case GAME_STARE: {
        bool moved = fabsf(G.m.lx) > 0.25f || fabsf(G.m.ly) > 0.25f || plat_mic_level() > 0.6f;
        if (G.game_state == 1 && moved && G.game_t > 1.5f) {
            G.game_state = 3;
            say_line(L_STARE_LOSE);
            minigame_stop(false);
            return;
        }
        /* he pulls faces */
        static const mood_t F[] = {MOOD_BULGE, MOOD_ANGRY, MOOD_LAUGH, MOOD_SCARED, MOOD_LOOKUP};
        if ((int)(G.game_t / 1.6f) != (int)((G.game_t - dt) / 1.6f)) {
            set_mood(F[irand(5)], 1.5f);
            set_mouth(irand(2) ? MOUTH_PUCKER : MOUTH_WIDE, 1.2f);
        }
        if (G.game_t > G.game_until) {
            G.game_state = 3;
            set_mood(MOOD_SHUT, 1);
            say_line(L_STARE_WIN);
            minigame_stop(true);
        }
        break;
    }
    case GAME_RAIN: {
        float gi = hypotf(G.m.gx, G.m.gy);
        float ux = gi > 0.3f ? -G.m.gx / gi : 0, uy = gi > 0.3f ? -G.m.gy / gi : -1;
        if (irand(24) == 0) {
            float side = frand() * 92 - 46;
            /* spawn across the "top" (against gravity) */
            float sx = ux * 58 + -uy * side, sy = uy * 58 + ux * side;
            bool sock = irand(5) == 0;
            prop_add(sock ? P_SOCK : P_FOOD, sock ? 0 : (irand(2) ? F_FRUIT : F_DOTS),
                     sx, sy, -ux * 34, -uy * 34, PF_GRAV | PF_SPLAT, 6);
        }
        for (int i = 0; i < MAXP; i++) {
            prop_t *p = &G.p[i];
            if (!p->alive || (p->type != P_FOOD && p->type != P_SOCK) || p->life == 0) continue;
            if (chomp_hit(p->x, p->y, 3)) {
                if (p->type == P_SOCK) { G.game_miss++; plat_sfx(SFX_BAD); set_mood(MOOD_SAD, 0.8f); }
                else { G.game_score++; plat_sfx(SFX_CRUNCH); set_mouth(MOUTH_CHEW, 0.4f); }
                prop_kill(i);
            }
        }
        if (G.game_t > G.game_until) {
            for (int i = 0; i < MAXP; i++) if (G.p[i].alive && G.p[i].life > 0 && (G.p[i].type == P_FOOD || G.p[i].type == P_SOCK)) prop_kill(i);
            minigame_stop(G.game_score >= 5);
        }
        break;
    }
    case GAME_ALPHA: {
        /* every burp (tap on him) is a letter; he stalls at L, except once ever */
        int burps = G.ses.burps;
        static int last;
        if (G.game_t < dt * 1.5f) last = burps;
        if (burps != last) {
            last = burps;
            int stop = (G.s.alpha_plays >= 5 && !(G.s.once & ONCE_ALPHA_Z)) ? 26 : 11;
            if (G.burp_letter < stop) {
                say(LETTER_SAY[G.burp_letter]);
                G.burp_letter++;
                c->swell = 1;   /* he keeps the fizz while the game lasts */
            }
            if (G.burp_letter >= stop) {
                if (stop == 26) { G.s.once |= ONCE_ALPHA_Z; plat_sfx(SFX_TADA); minigame_stop(true); }
                else { say_line(L_ALPHA_STALL); minigame_stop(G.burp_letter >= 11); }
                return;
            }
        }
        if (G.game_t > 40) minigame_stop(G.burp_letter >= 8);
        break;
    }
    case GAME_LR:
        if (G.game_state == 1 && G.game_t > 4 && G.game_verb < 0) {
            G.game_miss++;
            G.game_state = 2;
            plat_sfx(SFX_BAD);
            cue(0.8f, next_round, 0);
        }
        break;
    case GAME_STATUE:
        if (G.game_state == 1 && G.t - G.game_a > 1.2f) {   /* you stopped: he must freeze */
            G.game_state = 2;
            G.c.dance = 0;
            G.game_round++;
            if (irand(3) == 0) {   /* he wobbles late */
                c->shiver = 0.8f;
                say_line(L_STATUE_FAIL);
                G.game_score++;
            } else {
                set_mood(MOOD_SHUT, 1.0f);
                plat_sfx(SFX_GOOD);
            }
            if (G.game_round >= 3) { minigame_stop(G.game_score >= 1); return; }
        }
        if (G.game_t > G.game_until) minigame_stop(G.game_score >= 1);
        break;
    case GAME_SEEK:
        if (G.game_state == 2 && G.t > G.game_b) {   /* hides again */
            G.lights_off = true;
            G.c.invisible = 1;
            G.c.x = frand() * 80 - 40;
            G.c.y = frand() * 80 - 40;
            G.game_state = 1;
        }
        if (G.game_t > G.game_until) { G.c.invisible = 0; minigame_stop(G.game_score >= 1); }
        break;
    default:
        break;
    }
}

void minigame_draw(const band_t *B)
{
    if (G.game == GAME_NONE) return;
    char b[24];
    int y = 14;
    switch (G.game) {
    case GAME_SAYS:
        snprintf(b, sizeof(b), "SAYS %d/4", G.game_score);
        draw_text(B, b, LC - text_width(b) / 2, y, C_GOLD);
        break;
    case GAME_RAIN: {
        int left = (int)(G.game_until - G.game_t + 0.99f);
        if (left < 0) left = 0;
        snprintf(b, sizeof(b), "CATCH %d  %dS", G.game_score, left);
        draw_text(B, b, LC - text_width(b) / 2, y, C_GOLD);
        break;
    }
    case GAME_LR:
        snprintf(b, sizeof(b), "GUESS %d/3", G.game_score);
        draw_text(B, b, LC - text_width(b) / 2, y, C_GOLD);
        if (G.game_state == 1) {
            draw_text(B, "<L", 18, LC - 3, C_CYAN);
            draw_text(B, "R>", LW - 30, LC - 3, C_CYAN);
        }
        break;
    case GAME_SEEK:
        snprintf(b, sizeof(b), "%d", G.game_score);
        draw_text(B, b, LC - text_width(b) / 2, y, C_GOLD);
        break;
    case GAME_ALPHA:
        if (G.burp_letter > 0) {
            char l[2] = {(char)('A' + G.burp_letter - 1), 0};
            draw_text(B, l, LC - 2, y, C_FIZZ);
        }
        break;
    case GAME_STARE: {
        int secs = (int)(G.game_until - G.game_t + 0.99f);
        snprintf(b, sizeof(b), "%d", secs > 0 ? secs : 0);
        draw_text(B, b, LC - text_width(b) / 2, y, C_HEARD);
        break;
    }
    default:
        break;
    }
}

void minigame_wish_hook(void)
{
    extern void game_wish_game(void);
    game_wish_game();
}
