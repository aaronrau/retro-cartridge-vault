// Chomp the pet: game logic. See docs/chomp-pet-plan.md; section numbers below refer to it.
// Everything runs in one loop (game_tick), on the device inside the UI task, so there is no
// locking except the event queue and the captions.
#include "game_int.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

game_t G;

/* ------------------------------------------------------------------ tunables */

#define PLAYING_S        120.0f        /* handled in the last 2 minutes */
#define POTTER_S         (15 * 60.0f)  /* then dozes off */
#define TUMMY_PER_S      (100.0f / (60 * 60))
#define FUN_PER_S        (100.0f / (45 * 60))
#define ZIP_PER_S        (100.0f / (8 * 60))
#define ASK_BELOW        33.0f
#define MIN_NAP_S        60.0f
#define DIM_SLEEP_S      60.0f
#define PEEK_FIRST_S     (90 * 60.0f)
#define PEEK_LATER_S     (8 * 3600.0f)
#define PEEK_LEN_S       40.0f
#define LONG_GAP_S       (2 * 3600)
#define DUST_GAP_S       (24 * 3600)
#define GRAV_PX          900.0f        /* px/s^2 per g in the screen plane */
#define SLOSH_PX         500.0f

enum { TGT_NONE, TGT_PANEL, TGT_PROP, TGT_CHOMP, TGT_GLASS, TGT_PLANT, TGT_SOUND };

/* intents, looked up by name from the dialog script */
enum { I_HELLO, I_NAME, I_HOW_ARE_YOU, I_AGE, I_FOOD, I_HUNGRY, I_FEED, I_JOKE, I_GAME, I_YES, I_NO, I_SCARE,
       I_LOVE, I_SAD, I_THANKS, I_HELP, I_LOUDER, I_QUIETER, I_BRIGHTER, I_DIMMER, I_SLEEP, I_WAKE, I_BYE,
       I_REPEAT, I_WELL_DONE, I_SORRY, I_SPIN, I_ROLL, I_BOW, I_SING, I_TIME, I_FACE, I_COUNT_ };
static const char *const INTENT_NAMES[I_COUNT_] = {
    "HELLO", "NAME", "HOW_ARE_YOU", "AGE", "FOOD", "HUNGRY", "FEED", "JOKE", "GAME", "YES", "NO", "SCARE", "LOVE",
    "SAD", "THANKS", "HELP", "LOUDER", "QUIETER", "BRIGHTER", "DIMMER", "SLEEP", "WAKE", "BYE", "REPEAT",
    "WELL_DONE", "SORRY", "SPIN", "ROLL", "BOW", "SING", "TIME", "FACE",
};
static int s_intent[I_COUNT_];
static float s_bright_pref = 1.0f;   /* "brighter" / "dimmer" */
static int (*s_lookup)(const char *);

/* ------------------------------------------------------------------ event queue */

#define EVQ 64
static game_ev_t s_evq[EVQ];
static volatile int s_ev_head, s_ev_tail;
static struct { int intent; float prob; char heard[64]; char reply[200]; int ms; float peak; } s_speech;

void game_post(const game_ev_t *e)
{
    plat_lock();
    int n = (s_ev_head + 1) % EVQ;
    if (n != s_ev_tail) {
        s_evq[s_ev_head] = *e;
        s_ev_head = n;
    }
    plat_unlock();
}

void game_post_simple(ev_type_t t, int a, int b)
{
    game_ev_t e = {.type = (uint8_t)t, .a = (int16_t)a, .b = (int16_t)b};
    game_post(&e);
}

void game_speech(int intent, float prob, const char *heard, const char *reply, int ms, float peak_db)
{
    plat_lock();
    s_speech.intent = intent;
    s_speech.prob = prob;
    snprintf(s_speech.heard, sizeof(s_speech.heard), "%s", heard ? heard : "");
    snprintf(s_speech.reply, sizeof(s_speech.reply), "%s", reply ? reply : "");
    s_speech.ms = ms;
    s_speech.peak = peak_db;
    plat_unlock();
    game_ev_t e = {.type = EV_SPEECH, .a = (int16_t)intent, .b = (int16_t)(ms > 32000 ? 32000 : ms), .x = peak_db};
    game_post(&e);
}

static bool ev_pop(game_ev_t *e)
{
    bool got = false;
    plat_lock();
    if (s_ev_tail != s_ev_head) {
        *e = s_evq[s_ev_tail];
        s_ev_tail = (s_ev_tail + 1) % EVQ;
        got = true;
    }
    plat_unlock();
    return got;
}

void game_set_intent_lookup(int (*lookup)(const char *))
{
    s_lookup = lookup;
    for (int i = 0; i < I_COUNT_; i++) s_intent[i] = lookup ? lookup(INTENT_NAMES[i]) : -1;
}

static int intent_id(int dialog_intent)
{
    if (dialog_intent < 0) return -1;
    for (int i = 0; i < I_COUNT_; i++) if (s_intent[i] == dialog_intent) return i;
    return -2;   /* a dialog intent the game does not own */
}

/* ------------------------------------------------------------------ helpers */

float frand(void) { return (plat_rand() & 0xFFFF) / 65535.0f; }
int irand(int n) { return n > 0 ? (int)(plat_rand() % (uint32_t)n) : 0; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float dist(float ax, float ay, float bx, float by) { return hypotf(ax - bx, ay - by); }

float clock_now(void) { return (float)(plat_clock_s() - G.clock_base) + G.clock_skip + (float)G.clock_base; }

bool awake(void) { return G.pr == PR_PLAYING || G.pr == PR_POTTERING; }

static const char *const NUMS[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine",
                                   "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen",
                                   "seventeen", "eighteen", "nineteen", "twenty"};
static const char *num_word(int n) { return n >= 0 && n <= 20 ? NUMS[n] : "lots of"; }

static voice_t voice_now(void)
{
    chomp_t *c = &G.c;
    if (c->freeze > 0) return VOICE_SLOW;
    if (c->candy > 0) return VOICE_FAST;
    if (G.s.stage == STAGE_CHOMPLET) return VOICE_BABY;
    if (G.s.stage == STAGE_TEEN) return irand(2) ? VOICE_HIGH : VOICE_LOW;   /* the pitch jumps */
    switch (G.s.form) {
    case FORM_SIR: return VOICE_SLOW;
    case FORM_GREMLIN: return VOICE_FAST;
    case FORM_CHONK: return VOICE_LOW;
    case FORM_WOBBLER: return VOICE_WARBLE;
    case FORM_SOFTIE: return VOICE_QUIET;
    case FORM_DUST: return VOICE_CREAKY;
    default: return VOICE_NORMAL;
    }
}

static bool s_cap_said;
static float s_cap_clear;

/* He only talks while you are playing with him (pillar 4), and never over you: while the
 * button is held the mic is listening, and his own voice next to it would drown you out. */
bool say(const char *text)
{
    if (!text || !*text || G.pr != PR_PLAYING || G.listening) return false;
    if (G.panel == PANEL_HELP) return false;   /* he is reading you the help: nothing else talks over it */
    G.last_line_t = G.t;
    plat_log("chomp says \"%s\"", text);
    if (!plat_say(text, voice_now())) return false;
    if (G.t - G.last_speech > 3.5f) captions_set(0, "");
    captions_set(1, text);
    s_cap_said = true;
    s_cap_clear = G.t + 2.5f;
    return true;
}

bool say_line(line_t set) { return say(line_pick(set)); }

/* Frequent triggers speak one time in three; the physical reaction is always instant. */
bool say_hot(line_t set)
{
    if (irand(3)) return false;
    if (plat_talking()) return false;
    return say_line(set);
}

void cue(float delay, void (*fn)(int), int arg)
{
    for (int i = 0; i < MAXCUE; i++) {
        if (!G.cue[i].fn) {
            G.cue[i] = (cue_t){G.t + delay, fn, arg};
            return;
        }
    }
}

static void cue_cancel(void (*fn)(int))
{
    for (int i = 0; i < MAXCUE; i++) if (G.cue[i].fn == fn) G.cue[i].fn = NULL;
}

static void cue_run(void)
{
    for (int i = 0; i < MAXCUE; i++) {
        if (G.cue[i].fn && G.t >= G.cue[i].at) {
            void (*fn)(int) = G.cue[i].fn;
            int arg = G.cue[i].arg;
            G.cue[i].fn = NULL;
            fn(arg);
        }
    }
}

static void say_cb(int set) { say_line((line_t)set); }
void say_after(float delay, line_t set) { cue(delay, say_cb, (int)set); }
float dist2d(float ax, float ay, float bx, float by) { return dist(ax, ay, bx, by); }
static void face_front_cb(int a) { (void)a; if (G.c.face == FACE_BOTTOM) G.c.face = FACE_NORMAL; }
static void chew_cb(int a) { (void)a; set_mouth(MOUTH_CHEW, 0.8f); }
static void sock_cb(int a)
{
    (void)a;
    prop_add(P_SOCK, 0, G.c.x, G.c.y, 0, 0, PF_GRAV | PF_RIM, 0);
    say_line(L_ON_HEAD_SOCK);
}

void set_mood(mood_t m, float secs)
{
    G.c.mood = m;
    G.c.mood_until = G.t + secs;
}

void set_mouth(mouthmode_t m, float secs)
{
    G.c.mouth = m;
    G.c.mouth_until = G.t + secs;
}

static void hint(const char *text, float secs)
{
    snprintf(G.hint, sizeof(G.hint), "%s", text);
    G.hint_until = G.t + secs;
}

void show_hint(const char *text, float secs) { hint(text, secs); }

static bool has_broccoli(void)
{
    for (int i = 0; i < MAXP; i++)
        if (G.p[i].alive && G.p[i].type == P_FOOD && G.p[i].sub == F_BROCCOLI) return true;
    return false;
}

static void face_up(float *ux, float *uy);

static void toss_pancake(int pi)
{
    prop_t *p = &G.p[pi];
    float ux, uy;
    face_up(&ux, &uy);
    /* up it goes, drifting sideways: tilt to get under it */
    float side = (frand() - 0.5f) * 140;
    p->vx = ux * 170 - uy * side;
    p->vy = uy * 170 + ux * side;
    p->flags = PF_GRAV;
    p->a = 1;
    p->age = 0;
    G.pancake_air = 4;
    plat_sfx(SFX_WHOOSH);
}

static void pop_kernels(void)
{
    bool any = false;
    for (int i = 0; i < MAXP; i++) {
        prop_t *p = &G.p[i];
        if (p->alive && p->type == P_KERNEL && p->a == 0 && irand(2)) {
            p->a = 1;
            p->vx = frand() * 80 - 40;
            p->vy = -60 - frand() * 40;
            p->flags = PF_GRAV | PF_EAT | PF_BOUNCE;
            plat_sfx(SFX_POP);
            any = true;
        }
    }
    if (!any) {   /* guarantee at least one pops so a jiggle/tap never feels stuck */
        for (int i = 0; i < MAXP; i++) {
            prop_t *p = &G.p[i];
            if (p->alive && p->type == P_KERNEL && p->a == 0) {
                p->a = 1;
                p->vx = frand() * 80 - 40;
                p->vy = -60 - frand() * 40;
                p->flags = PF_GRAV | PF_EAT | PF_BOUNCE;
                plat_sfx(SFX_POP);
                break;
            }
        }
    }
}

int prop_add(ptype_t type, int sub, float x, float y, float vx, float vy, uint8_t flags, float life)
{
    int k = -1;
    for (int i = 0; i < MAXP; i++) if (!G.p[i].alive) { k = i; break; }
    if (k < 0) {   /* full: recycle the oldest short-lived prop */
        float oldest = -1;
        for (int i = 0; i < MAXP; i++) {
            if (G.p[i].life > 0 && G.p[i].age > oldest) { oldest = G.p[i].age; k = i; }
        }
        if (k < 0) return -1;
    }
    G.p[k] = (prop_t){.type = (uint8_t)type, .sub = (uint8_t)sub, .flags = flags, .alive = 1,
                      .x = x, .y = y, .vx = vx, .vy = vy, .life = life};
    return k;
}

void prop_kill(int i)
{
    if (i >= 0 && i < MAXP) G.p[i].alive = 0;
    if (G.touch.target == TGT_PROP && G.touch.prop == i) G.touch.target = TGT_NONE;
    if (G.pending_food == i) G.pending_food = -1;
}

int props_of(ptype_t t);
static int prop_count(ptype_t t)
{
    int n = 0;
    for (int i = 0; i < MAXP; i++) n += G.p[i].alive && G.p[i].type == t;
    return n;
}

int props_of(ptype_t t) { return prop_count(t); }

static void prop_kill_type(ptype_t t)
{
    for (int i = 0; i < MAXP; i++) if (G.p[i].alive && G.p[i].type == t) prop_kill(i);
}

float stage_radius(void)
{
    static const float R[] = {6, 13, 19, 23, 26};
    float r = R[G.s.stage < 5 ? G.s.stage : 4] + fminf(G.s.roundness, 8) * 0.5f;
    if (G.s.form == FORM_CHONK) r += 6;
    return r;
}

bool chomp_hit(float x, float y, float extra)
{
    return !G.c.hidden && dist(x, y, G.c.x, G.c.y) < G.c.R * (1 + 0.25f * G.c.swell) + extra;
}

void chomp_hop(float strength)
{
    chomp_t *c = &G.c;
    c->hop = 0.35f;
    float gi = hypotf(G.m.gx, G.m.gy);
    if (gi > 0.3f) {
        c->vx -= G.m.gx / gi * 160 * strength;
        c->vy -= G.m.gy / gi * 160 * strength;
    }
    c->sq_v -= 4 * strength;
}

void spawn_crumbs(int n, float x, float y)
{
    for (int i = 0; i < n; i++)
        prop_add(P_CRUMB, irand(3), x + frand() * 8 - 4, y + frand() * 6, frand() * 60 - 30, frand() * -40,
                 PF_GRAV | PF_RIM, 0);
}

/* face directions (rad): his up vector in screen space is (sin th, -cos th) */
static void face_up(float *ux, float *uy) { *ux = sinf(G.c.th); *uy = -cosf(G.c.th); }
static void mouth_pos(float *x, float *y)
{
    float ux, uy;
    face_up(&ux, &uy);
    *x = G.c.x - ux * G.c.R * 0.2f;
    *y = G.c.y - uy * G.c.R * 0.2f;
}

void mouth_xy(float *x, float *y) { mouth_pos(x, y); }

const char *food_name(food_t f)
{
    static const char *const N[F_COUNT] = {"dots", "soda", "chili", "broccoli", "pancake", "bubblegum", "ice cream",
                                           "lemon", "candy", "popcorn", "fruit"};
    return f < F_COUNT ? N[f] : "?";
}


/* ------------------------------------------------------------------ saving */

static uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}

static void save_record(pet_save_t *s, const char *why)
{
    s->magic = PET_MAGIC;
    s->version = PET_VERSION;
    s->size = sizeof(*s);
    s->seq++;
    s->crc = crc32((const uint8_t *)s, sizeof(*s) - 4);
    bool ok = plat_save(s, sizeof(*s));
    plat_log("save #%lu (%s): %s", (unsigned long)s->seq, why, ok ? "ok" : "FAILED");
}

static void save_now(const char *why)
{
    if (G.party) return;   /* party mode records nothing */
    pet_save_t *s = &G.s;
    s->clock = (uint32_t)clock_now();
    s->flags = (uint8_t)((s->flags & ~(FLAG_ASLEEP | FLAG_LIGHTS_OFF)) | (G.pr == PR_ASLEEP ? FLAG_ASLEEP : 0) |
                         (G.lights_off ? FLAG_LIGHTS_OFF : 0));
    s->volume_mode = (uint8_t)G.volume_mode;
    uint16_t decks[L_HOT_END_];
    line_decks_save(decks, L_HOT_END_);
    memcpy(s->decks, decks, sizeof(decks));
    save_record(s, why);
}

static void set_volume_mode(int mode)
{
    if (mode == G.volume_mode) return;
    G.volume_mode = mode;
    plat_set_volume_mode(mode);   /* mute the whole mix before dropping any queued speech */
    if (!mode) plat_hush();
    G.s.volume_mode = (uint8_t)mode;
    if (G.party) {
        /* Keep the preference without saving the temporary party pet. */
        G.party_backup.volume_mode = (uint8_t)mode;
        save_record(&G.party_backup, "sound");
    } else {
        save_now("sound");
    }
    plat_log("sound %s", mode == 0 ? "off" : mode == 1 ? "quiet" : "loud");
}

static void new_pet(void)
{
    memset(&G.s, 0, sizeof(G.s));
    G.s.stage = STAGE_EGG;
    G.s.tummy = 35;
    G.s.fun = 60;
    G.s.zip = 88;
    G.s.bond = 30;
    memset(G.s.pantry, F_NONE, sizeof(G.s.pantry));
    G.s.volume_mode = 2;
    G.s.name_idx = (uint8_t)irand(word_name_count());
}

/* ------------------------------------------------------------------ needs and asks (section 8) */

static void need_add(uint8_t *n, float v)
{
    float x = *n + v;
    *n = (uint8_t)clampf(x, 0, 100);
}

static void clear_ask(ask_t a)
{
    if (G.ask == a || (a == ASK_TUMMY && G.ask == ASK_SUPPER)) {
        G.ask = ASK_NONE;
        G.pict_until = 0;
        G.ask_cooldown = G.t + 60;
        G.ses.answered++;
    }
}

/* Topping up a need (asked or not) lights a pip in the growth ring. which: 0 tummy, 1 fun, 2 mess */
void touched_need(int which, float amount)
{
    if (G.party) return;
    if (which == 0) need_add(&G.s.tummy, amount);
    if (which == 1) need_add(&G.s.fun, amount);
    if (amount > 0 && G.s.pips < 5) G.s.pips++;
    clear_ask(which == 0 ? ASK_TUMMY : which == 1 ? ASK_FUN : ASK_MESS);
}

/* Fractional needs: kept as floats here, written to the saved bytes. */
static float s_tummy_f, s_fun_f, s_zip_f;
static void needs_sync_in(void) { s_tummy_f = G.s.tummy; s_fun_f = G.s.fun; s_zip_f = G.s.zip; }
static void needs_sync_out(void)
{
    G.s.tummy = (uint8_t)clampf(s_tummy_f + 0.5f, 0, 100);
    G.s.fun = (uint8_t)clampf(s_fun_f + 0.5f, 0, 100);
    G.s.zip = (uint8_t)clampf(s_zip_f + 0.5f, 0, 100);
}

static void drain(float dt)
{
    if (G.party || G.s.stage == STAGE_EGG || G.game != GAME_NONE) {
        if (G.game != GAME_NONE && G.pr == PR_PLAYING && !G.party && G.s.stage != STAGE_EGG) {
            s_zip_f = fmaxf(0, s_zip_f - ZIP_PER_S * dt);   /* games still tire him */
            needs_sync_out();
        }
        return;
    }
    if (!awake()) return;
    /* external changes to the bytes (feeding etc.) win over the float copies */
    if (fabsf(s_tummy_f - G.s.tummy) > 1) s_tummy_f = G.s.tummy;
    if (fabsf(s_fun_f - G.s.fun) > 1) s_fun_f = G.s.fun;
    if (fabsf(s_zip_f - G.s.zip) > 1) s_zip_f = G.s.zip;
    s_tummy_f = fmaxf(0, s_tummy_f - TUMMY_PER_S * dt);
    s_fun_f = fmaxf(0, s_fun_f - FUN_PER_S * dt);
    if (G.pr == PR_PLAYING) s_zip_f = fmaxf(0, s_zip_f - ZIP_PER_S * dt);
    needs_sync_out();
    G.awake_acc += dt;
    while (G.awake_acc >= 1) { G.awake_acc -= 1; G.s.age_s++; }
}

static void ask_tick(void)
{
    if (G.ask != ASK_NONE && G.pr != PR_PLAYING) { G.ask_at += G.dt; return; }   /* paused while he potters */
    if (G.pr != PR_PLAYING || G.game != GAME_NONE || G.s.stage < STAGE_CHOMPLET || G.party || G.prank_until > G.t ||
        G.trial || G.c.hidden || G.wake_beat)
        return;
    if (G.ask == ASK_NONE) {
        if (G.t < G.ask_cooldown) return;
        bool plops = prop_count(P_PLOP) > 0;
        if (G.s.tummy < ASK_BELOW) G.ask = ASK_TUMMY;
        else if (plops) G.ask = ASK_MESS;
        else if (G.s.zip == 0 && G.s.pips == 0) G.ask = ASK_SUPPER;
        else if (G.s.fun < ASK_BELOW) G.ask = ASK_FUN;
        else if (G.s.zip == 0) G.ask = ASK_ZIP;
        else return;
        G.ask_step = 0;
        G.ask_at = G.t;
        plat_log("ask: %d", G.ask);
    }
    /* drop asks that sorted themselves out */
    if ((G.ask == ASK_TUMMY && G.s.tummy >= ASK_BELOW + 10) || (G.ask == ASK_FUN && G.s.fun >= ASK_BELOW + 10) ||
        (G.ask == ASK_MESS && prop_count(P_PLOP) == 0) || (G.ask == ASK_ZIP && G.s.zip > 0) ||
        (G.ask == ASK_SUPPER && G.s.pips > 0)) {
        G.ask = ASK_NONE;
        G.pict_until = 0;
        return;
    }
    float e = G.t - G.ask_at;
    static const float STEP_AT[] = {0, 5, 13, 35};
    while (G.ask_step < 4 && e >= STEP_AT[G.ask_step]) {
        int st = G.ask_step++;
        switch (st) {
        case 0:   /* mime */
            if (G.ask == ASK_TUMMY || G.ask == ASK_SUPPER) set_mood(MOOD_SAD, 4), G.c.gy_t = 1, G.c.shiver = 0.4f;
            if (G.ask == ASK_FUN) set_mood(MOOD_SAD, 4);
            if (G.ask == ASK_ZIP) G.c.yawn = 2.0f, plat_sfx(SFX_YAWN);
            if (G.ask == ASK_MESS) set_mood(MOOD_SAD, 4), G.c.queasy = fmaxf(G.c.queasy, 4);
            break;
        case 1:   /* pictogram at the rim showing the input */
            G.pict = G.ask;
            G.pict_until = G.t + 30;
            if (G.ask == ASK_TUMMY || G.ask == ASK_SUPPER) hint("SWIPE EDGE FOR FOOD", 5);
            else if (G.ask == ASK_FUN) hint("SWIPE EDGE FOR GAME", 5);
            else if (G.ask == ASK_MESS) hint("RUB MESS OR TIP OUT", 5);
            else if (G.ask == ASK_ZIP) hint("PWR OR ROCK FOR BED", 5);
            break;
        case 2:   /* words */
            say_line(G.ask == ASK_TUMMY ? L_ASK_TUMMY : G.ask == ASK_FUN ? L_ASK_FUN : G.ask == ASK_MESS ? L_ASK_MESS :
                     G.ask == ASK_SUPPER ? L_SUPPER : L_YAWN);
            if (G.ask == ASK_SUPPER) G.supper_said = G.t;
            break;
        case 3:   /* he solves it himself, badly */
            G.pict_until = 0;
            if (G.ask == ASK_TUMMY || G.ask == ASK_SUPPER) {
                set_mouth(MOUTH_HUGE, 0.6f);
                plat_sfx(SFX_CRUNCH);
                need_add(&G.s.tummy, 15);
                s_tummy_f = G.s.tummy;
                say_line(L_SOLVE_TUMMY);
                G.ring_until = G.t + 3;   /* shows the bite out of the ring */
            } else if (G.ask == ASK_FUN) {
                G.c.face = FACE_BOTTOM;
                say_line(L_SOLVE_FUN);
                cue(6, face_front_cb, 0);
            } else if (G.ask == ASK_MESS) {
                for (int i = 0; i < MAXP; i++) {
                    prop_t *p = &G.p[i];
                    if (!p->alive || (p->type != P_PLOP && p->type != P_FLY)) continue;
                    float r = hypotf(p->x, p->y) + 0.01f;
                    p->x = p->x / r * (JAR_R - 5);
                    p->y = p->y / r * (JAR_R - 5);
                    p->flags |= PF_STICK;
                }
                say_line(L_SOLVE_MESS);
            } else if (G.ask == ASK_ZIP) {
                G.c.glass = 6;
            }
            G.ask = ASK_NONE;
            G.ask_cooldown = G.t + 120;
            break;
        }
    }
}

/* ------------------------------------------------------------------ presence and sleep (section 8) */

static void go_asleep(bool tucked, const char *why);
static void wake_up(bool gentle, bool force, const char *why);
static void pickup(void);

void handled(void)
{
    G.last_input = G.t;
    if (G.pr == PR_PLAYING || G.pr == PR_EGG) {
        G.handled_at = G.t;
        return;
    }
    if (G.pr == PR_POTTERING || G.pr == PR_DOZING) {
        G.handled_at = G.t;
        G.c.glass = 0;
        pickup();
    }
}

static void enter(presence_t p)
{
    if (G.pr == p) return;
    plat_log("presence %d -> %d", G.pr, p);
    G.pr = p;
    G.pr_since = G.t;
}

/* Back from pottering: hello, sometimes a prank (section 8, manners). */
static void start_prank(int which);
static void pickup(void)
{
    float gap = G.t - G.handled_at;
    enter(PR_PLAYING);
    G.pickups++;
    if (G.s.stage >= STAGE_KID && G.game == GAME_NONE && (irand(3) == 0 || (G.s.manners < -20 && irand(2) == 0))) {
        start_prank(-1);
        return;
    }
    if (gap > 600) say_hot(L_HELLO_SHORT);
}

static void plant_crumb(void)
{
    if (G.s.plant || G.party) return;
    G.s.plant = 1;
    G.s.plant_at = (uint32_t)clock_now();
}

static void go_asleep(bool tucked, const char *why)
{
    if (G.pr == PR_ASLEEP) return;
    plat_log("asleep: %s (zip %d)", why, G.s.zip);
    extras_nap();
    G.early_wakes = 0;
    G.sleep_began_empty = G.s.zip == 0 || G.first_nap;
    G.sleep_first = G.first_nap;
    G.sleep_tucked = tucked;
    G.asleep_since = G.t;
    G.peeks = 0;
    G.next_peek = PEEK_FIRST_S;
    G.ask = ASK_NONE;
    G.pict_until = 0;
    G.panel = PANEL_CLOSED;
    if (G.game != GAME_NONE) minigame_stop(false);
    if (G.party) {   /* party mode ends at the next doze */
        G.party = false;
        G.s = G.party_backup;
    }
    if (tucked) {
        G.s.flags |= FLAG_TUCKED;
        plant_crumb();
        /* the dream comes from what happened today */
        struct { uint16_t n; const char *w; } k[] = {{G.ses.burps, "burps"}, {G.ses.boops, "boops"},
                                                    {G.ses.strokes, "strokes"}, {G.ses.tickles, "tickles"},
                                                    {G.ses.flicks, "flicks"}, {G.ses.meals, "snacks"}};
        int best = 0;
        for (int i = 1; i < 6; i++) if (k[i].n > k[best].n) best = i;
        G.dream_n = k[best].n >= 2 ? k[best].n : irand(9) + 2;   /* the nouns are plural */
        G.dream_noun = k[best].n && irand(3) ? k[best].w : word_dream(irand(word_dream_count()));
    } else {
        G.s.flags &= ~FLAG_TUCKED;
    }
    set_mood(MOOD_SLEEPY, 1e9f);
    G.c.mouth = MOUTH_AUTO;
    enter(PR_ASLEEP);
    plat_hush();
    save_now("asleep");
}

static void set_stage(stage_t st);
static void tuck_cb(int a) { (void)a; go_asleep(true, "told good night"); }
static void game_cb(int g) { minigame_start((minigame_t)g); }
static void wish_new(void);
static void wake_beats(int beat);

/* force: wake him even inside the first minute (talking to him, the scripted first nap) */
static void wake_up(bool gentle, bool force, const char *why)
{
    if (G.pr != PR_ASLEEP && G.pr != PR_DOZING) return;
    float slept = G.t - G.asleep_since;
    float min_nap = G.first_nap ? 20 : MIN_NAP_S;
    bool early = slept < min_nap && G.pr_since > 0;
    if (early && !force && G.early_wakes++ == 0) {
        /* "I was not asleep." He drops straight off again, once: the next try wakes him (the nap
         * then does not count). Every try saying it again felt like he was stuck asleep. */
        plat_log("woken by %s after %.0f s: \"not asleep\"", why, slept);
        G.peek_until = 0;
        say_line(L_NOT_ASLEEP);
        hint("TAP AGAIN TO WAKE", 4);
        return;
    }
    plat_log("awake: %s, after %.0f s%s", why, slept, early ? " (too short to count)" : "");
    enter(PR_PLAYING);
    G.handled_at = G.t;
    G.c.glass = 0;
    G.peek_until = 0;
    if (G.c.mood == MOOD_SLEEPY) G.c.mood_until = G.t;
    G.c.yawn = 1.6f;
    plat_sfx(SFX_YAWN);
    /* the first nap always counts */
    bool counted = !early && G.sleep_began_empty && (G.s.pips > 0 || G.sleep_first);
    G.lights_off = false;   /* morning: the big light comes back on */
    if (G.sleep_began_empty) G.s.zip = 100, s_zip_f = 100;
    G.wake_counted = counted;
    if (counted) {
        G.s.naps++;
        G.s.pips = 0;
        G.first_nap = false;
        G.s.flags |= FLAG_FIRST_DONE;
        /* one vote per nap, for the signature beaten by the most (section 11) */
        session_t *ss = &G.ses;
        float r[FORM_COUNT] = {0};
        r[FORM_SIR] = (ss->timeouts + ss->praise) / 1.0f;
        r[FORM_GREMLIN] = ss->laughed / 1.0f;
        r[FORM_CHONK] = ss->helpings / 2.0f;
        r[FORM_WOBBLER] = ss->windups / 3.0f;
        r[FORM_SOFTIE] = ss->strokes / 15.0f;
        int best = FORM_NONE;
        float bv = 1.0f;
        for (int f = FORM_SIR; f <= FORM_SOFTIE; f++) if (r[f] >= bv) { bv = r[f]; best = f; }
        G.s.votes[0] = G.s.votes[1];
        G.s.votes[1] = G.s.votes[2];
        G.s.votes[2] = (uint8_t)best;
        G.s.naps_since_form++;
        plat_log("nap counted: naps %d, vote %d", G.s.naps, best);
        stage_t st = G.s.stage;
        if (G.s.naps >= 7) st = STAGE_GROWN;
        else if (G.s.naps >= 4) st = STAGE_TEEN;
        else if (G.s.naps >= 1) st = STAGE_KID;
        if (st != G.s.stage) set_stage(st);
    }
    memset(&G.ses, 0, sizeof(G.ses));
    G.ring_until = G.t + 4;
    G.wake_beat = 1;
    G.wake_t = G.t;
    cue(gentle ? 2.5f : 2.0f, wake_beats, 2);
    G.kevin_mode = irand(5);
    save_now("woke");
}

static int form_winner(void)
{
    int n[FORM_COUNT] = {0};
    for (int i = 0; i < 3; i++) if (G.s.votes[i] < FORM_COUNT) n[G.s.votes[i]]++;
    int best = FORM_NONE, bn = 0;
    for (int i = 2; i >= 0; i--) {   /* a tie goes to the latest vote */
        int f = G.s.votes[i];
        if (f > FORM_NONE && f < FORM_COUNT && n[f] > bn) { bn = n[f]; best = f; }
    }
    return best;
}

hat_t form_hat_of(int f)
{
    static const hat_t H[FORM_COUNT] = {HAT_NONE, HAT_TOP, HAT_HORNS, HAT_CROWN, HAT_PROP, HAT_BOW, HAT_FUZZ};
    return f < FORM_COUNT ? H[f] : HAT_NONE;
}

static void wake_beats(int beat)
{
    if (G.pr != PR_PLAYING) return;
    if (beat == 2) {
        /* exactly one of: a hat on trial, a dream report, a wrong-name greeting */
        int win = G.s.stage == STAGE_GROWN ? form_winner() : FORM_NONE;
        bool due = G.s.stage == STAGE_GROWN && (G.s.form == FORM_NONE || G.s.naps_since_form >= 3);
        if (G.s.dust && G.s.form != FORM_DUST) {
            G.trial = true;
            G.dust_trial = true;
            G.trial_form = FORM_DUST;
            G.trial_until = G.t + 20;
            say_line(L_DUSTY);
            hint("WIPE=OFF STROKE=KEEP", 8);
        } else if (due && win != FORM_NONE && win != G.s.form && win != G.s.passed_over) {
            G.trial = true;
            G.dust_trial = false;
            G.trial_form = win;
            G.trial_until = G.t + 20;
            say_line(L_HAT_TRIAL);
            hint("STROKE=YES FLICK=NO", 8);
        } else if (due) {
            G.s.naps_since_form = 0;
            G.s.passed_over = FORM_NONE;
            goto plain;
        } else {
        plain:
            if ((G.s.flags & FLAG_TUCKED) && G.s.stage >= STAGE_KID) {
                char b[64];
                static const char *const END[] = {"A sock.", "Then Kevin.", "One was Kevin.", "A sock. Again."};
                if (G.dream_n < 2 || !G.dream_noun) {   /* not remembered across a reset: make one up */
                    G.dream_n = irand(9) + 2;
                    G.dream_noun = word_dream(irand(word_dream_count()));
                }
                snprintf(b, sizeof(b), "I dreamed %s %s. %s", num_word(G.dream_n), G.dream_noun,
                         END[irand(4)]);
                say(b);
                G.s.flags &= ~FLAG_TUCKED;
            } else if (G.s.stage >= STAGE_KID) {
                char b[48];
                G.s.name_idx = (uint8_t)irand(word_name_count());
                snprintf(b, sizeof(b), "Hello %s.", word_name(G.s.name_idx));
                say(b);
                G.name_until = G.t + 12;
            } else {
                say_line(L_WAKE);
            }
        }
        cue(3.5f, wake_beats, 3);
    } else if (beat == 3) {
        if (G.s.wish == WISH_NONE || G.wake_counted) wish_new();
        G.wake_beat = 0;
        /* teen: moving out (section 11) */
        if (G.s.stage == STAGE_TEEN && G.wake_counted && !G.trial) {
            say_line(L_TEEN_OUT);
            G.teen_back = 7;
        }
        /* plant news */
        if (G.s.plant == 3) { cue(2, say_cb, L_PLANT_RIPE); hint("TAP THE FRUIT!", 6); }
        else if (G.s.plant == 2 && irand(2)) cue(2, say_cb, L_PLANT_SPROUT);
    }
}

static void set_stage(stage_t st)
{
    plat_log("stage %d -> %d", G.s.stage, st);
    G.s.stage = st;
    G.c.R_target = stage_radius();
    if (st == STAGE_KID) G.s.once |= ONCE_KID;
    if (st == STAGE_TEEN) G.s.once |= ONCE_TEEN;
    if (st == STAGE_GROWN) {
        G.s.once |= ONCE_GROWN;
        G.s.naps_since_form = 3;   /* a form is chosen at once */
    }
    if (st > STAGE_CHOMPLET) cue(1.0f, say_cb, L_GROWN);
}

/* Peeks, dim Z's, dozing off by himself. */
static void presence_tick(float dt)
{
    float since = G.t - G.handled_at;
    switch (G.pr) {
    case PR_PLAYING:
        if (since > PLAYING_S && G.game == GAME_NONE && !G.listening && G.panel != PANEL_HELP) enter(PR_POTTERING);
        break;
    case PR_POTTERING:
        if (since > POTTER_S - 5 && G.c.glass <= 0) G.c.glass = 5;   /* face on the glass before dozing */
        if (since > POTTER_S) go_asleep(false, "left alone, dozed off");
        break;
    case PR_ASLEEP: {
        float slept = G.t - G.asleep_since;
        if (G.sleep_first && slept > 20.5f) { wake_up(true, true, "first nap over"); break; }   /* the scripted first nap */
        if (!G.lights_off && G.face_down_t < 2 && slept > G.next_peek && G.peek_until < G.t) {
            G.peek_until = G.t + PEEK_LEN_S;
            G.peeks++;
            G.next_peek = slept + (G.peeks < 4 ? PEEK_FIRST_S : PEEK_LATER_S);
            plat_log("peek %d", G.peeks);
        }
        break;
    }
    default:
        break;
    }
    (void)dt;
}

/* ------------------------------------------------------------------ wishes, plant, dust (section 8) */

bool wish_bubble_pos(float *bx, float *by)
{
    if (!G.s.wish || G.game != GAME_NONE || G.panel != PANEL_CLOSED || G.pict_until > G.t || G.c.hidden ||
        G.pr == PR_EGG || (G.pr == PR_ASLEEP && G.peek_until < G.t) || G.lights_off || G.wake_beat == 1)
        return false;
    chomp_t *c = &G.c;
    float side = c->x > 0 ? -1 : 1;
    float hx = c->x + side * c->R * 0.7f, hy = c->y - c->R * 0.9f;
    float x = hx + side * 12, y = hy - 14;
    if (LC + y < 22) y = hy + 20;
    *bx = x;
    *by = y;
    return true;
}

void wish_clue(bool speak)
{
    static const struct { const char *hint; const char *say; } W[WISH_COUNT] = {
        [WISH_ROLL] = {"WISH: ROLL ME FAST", "Wish. Tilt and roll me fast."},
        [WISH_SNACK] = {"WISH: FEED ME DOTS", "Wish. Swipe edge. Feed me dots."},
        [WISH_DARK] = {"WISH: PWR LIGHTS OFF", "Wish. Tap power. Lights off."},
        [WISH_TICKLE] = {"WISH: SCRIBBLE TICKLE", "Wish. Scribble on me. Tickle."},
        [WISH_ON_HEAD] = {"WISH: UPSIDE DOWN", "Wish. Turn me upside down."},
        [WISH_FIZZ] = {"WISH: FEED ME SODA", "Wish. Open food tray. Soda."},
        [WISH_WIND] = {"WISH: SPIN ME FLAT", "Wish. Put flat. Spin me round."},
        [WISH_GAME] = {"WISH: PLAY A GAME", "Wish. Swipe edge. Play a game."},
        [WISH_FACE] = {"WISH: JIGGLE FACE OFF", "Wish. Jiggle me. Loose face."},
        [WISH_HOT] = {"WISH: FEED ME CHILI", "Wish. Open food tray. Chili."},
        [WISH_SHH] = {"WISH: BE STILL 10 SEC", "Wish. Stay still. Ten seconds. Shh."},
        [WISH_WRONG_SIDE] = {"WISH: FLIP JAR OVER", "Wish. Flip jar over and back."},
        [WISH_STROKE] = {"WISH: STROKE SLOWLY", "Wish. Stroke me. Very slowly."},
        [WISH_FLICK] = {"WISH: FLICK ME FAST", "Wish. Flick me across the jar."},
    };
    if (G.s.wish <= WISH_NONE || G.s.wish >= WISH_COUNT) return;
    hint(W[G.s.wish].hint, 5);
    if (speak) {
        set_mood(MOOD_LOOKUP, 1.5f);
        say(W[G.s.wish].say);
    }
}

static void wish_new(void)
{
    static const wish_t ORDER[] = {WISH_ROLL, WISH_SNACK, WISH_DARK, WISH_TICKLE, WISH_ON_HEAD, WISH_FIZZ, WISH_WIND,
                                   WISH_GAME, WISH_FACE, WISH_HOT, WISH_SHH, WISH_WRONG_SIDE};
    wish_t w;
    if (G.s.wish_idx < sizeof(ORDER) / sizeof(ORDER[0])) w = ORDER[G.s.wish_idx++];
    else w = (wish_t)(1 + irand(WISH_COUNT - 1));
    G.s.wish = (uint8_t)w;
    /* a food wish arrives carrying that food */
    if (w == WISH_FIZZ) give_prize(F_SODA);
    if (w == WISH_HOT) give_prize(F_CHILI);
    wish_clue(false);
    plat_log("wish %d", w);
}

static void wish_check(wish_t w)
{
    if (G.s.wish != w || G.party || G.pr != PR_PLAYING) return;
    G.s.wish = WISH_NONE;
    if (G.s.pips < 5) G.s.pips++;
    static const food_t PRIZES[] = {F_SODA, F_CHILI, F_BROCCOLI, F_PANCAKE, F_GUM, F_ICE, F_LEMON, F_CANDY, F_POPCORN};
    give_prize(PRIZES[irand(9)]);
    prop_add(P_STAR, 0, G.c.x, G.c.y - G.c.R, 0, -20, PF_FLOAT, 1.5f);
    plat_sfx(SFX_TADA);
    say_line(L_WISH_GRANTED);
}

void game_wish_game(void) { wish_check(WISH_GAME); }

void give_prize(food_t f)
{
    if (f >= F_COUNT) return;
    G.s.foods_found |= (uint16_t)(1u << f);
    for (int i = 0; i < 3; i++) {
        if (G.s.pantry[i] == F_NONE) { G.s.pantry[i] = (uint8_t)f; return; }
    }
    /* a fourth prize: he eats the oldest on the spot */
    G.s.pantry[0] = G.s.pantry[1];
    G.s.pantry[1] = G.s.pantry[2];
    G.s.pantry[2] = (uint8_t)f;
    set_mouth(MOUTH_CHEW, 1.0f);
    plat_sfx(SFX_GULP);
}

static void plant_tick(void)
{
    if (!G.s.plant) return;
    float age = clock_now() - (float)G.s.plant_at;
    uint8_t want = age >= 8 * 3600 ? 3 : age >= 2 * 3600 ? 2 : 1;
    if (want > G.s.plant) G.s.plant = want;
}

static void plant_pos(float *x, float *y)
{
    *x = -JAR_R * 0.62f;
    *y = JAR_R * 0.62f;
}

static void pick_plant(void)
{
    if (G.s.plant < 3) {
        plat_sfx(SFX_BLIP);
        return;
    }
    G.s.plant = 0;
    if (irand(10) == 0) {   /* he ate it himself */
        say_line(L_PLANT_EATEN);
        set_mouth(MOUTH_CHEW, 1.2f);
        return;
    }
    give_prize(F_FRUIT);
    plat_sfx(SFX_DING);
    say_line(L_PLANT_RIPE);
}

/* ------------------------------------------------------------------ pranks and manners */

static void prank_end(int arg)
{
    (void)arg;
    if (G.c.face == FACE_BOTTOM && G.prank == 1) G.c.face = FACE_NORMAL;
    G.prank = -1;
    G.c.hidden = false;
}

static void prank_ask(int arg)
{
    (void)arg;
    say_line(L_PRANK_ASK);
    hint("TICKLE=YES  PWR=NO", 7);
    G.prank_until = G.t + 10;
    cue(10.5f, prank_end, 0);
}

static void start_prank(int which)
{
    G.prank = which >= 0 ? which : irand(5);
    plat_log("prank %d", G.prank);
    switch (G.prank) {
    case 0:   /* hides behind the rim with one eye peeking */
        G.c.vx = G.c.vy = 0;
        break;
    case 1: G.c.face = FACE_BOTTOM; break;
    case 2: break;   /* sign: BACK IN 5 SNACKS */
    case 3: break;   /* back in his eggshell */
    case 4:
        plat_sfx(SFX_BIG_BURP);
        prop_add(P_PUFF, 0, G.c.x, G.c.y + G.c.R * 0.3f, 0, 0, 0, 1.2f);
        cue(1.0f, say_cb, L_KEVIN);
        break;
    }
    cue(G.prank == 4 ? 2.6f : 2.0f, prank_ask, 0);
}

static void prank_laugh(void)
{
    if (G.prank_until < G.t) return;
    G.prank_until = 0;
    cue_cancel(prank_end);
    G.s.manners = (int8_t)clampf(G.s.manners - 5, -100, 100);
    G.ses.laughed++;
    touched_need(1, 15);
    set_mood(MOOD_LAUGH, 2);
    say_line(L_LAUGH_ALONG);
    prank_end(0);
}

static void timeout_end(int arg)
{
    (void)arg;
    say_line(L_TIMEOUT);
}

static void prank_timeout(void)
{
    if (G.prank_until < G.t) return;
    G.prank_until = 0;
    cue_cancel(prank_end);
    G.timeout_until = G.t + 5;
    G.s.manners = (int8_t)clampf(G.s.manners + 5, -100, 100);
    G.ses.timeouts++;
    set_mood(MOOD_ANGRY, 5);
    prank_end(0);
    cue(5.2f, timeout_end, 0);
}

static void praise(void)
{
    if (G.praise_until < G.t) return;
    G.praise_until = 0;
    G.s.manners = (int8_t)clampf(G.s.manners + 3, -100, 100);
    G.ses.praise++;
    set_mood(MOOD_HAPPY, 2);
    say_line(L_PRAISE);
}

/* ------------------------------------------------------------------ hat on trial (section 11) */

static void transform_to(int form)
{
    G.s.form = (uint8_t)form;
    G.s.hat = form_hat_of(form);
    G.s.forms_met |= (uint8_t)(1u << form);
    G.s.hats_met |= (uint8_t)(1u << G.s.hat);
    G.s.naps_since_form = 0;
    G.s.passed_over = FORM_NONE;
    G.c.R_target = stage_radius();
    G.c.transform = 1.5f;
    plat_sfx(SFX_TADA);
    say_line(L_TRANSFORM);
    static const line_t DL[FORM_COUNT] = {L_TRANSFORM, L_SIR, L_GREMLIN, L_CHONK, L_WOBBLER, L_SOFTIE, L_DUSTBUNNY};
    say_line(DL[form]);
}

static void trial_answer(bool yes)
{
    if (!G.trial) return;
    G.trial = false;
    if (G.dust_trial) {
        if (yes) {
            transform_to(FORM_DUST);
        } else {
            G.s.dust = 0;
            say_line(L_DUST_GONE);
        }
        return;
    }
    if (yes) {
        say_line(L_HAT_YES);
        transform_to(G.trial_form);
    } else {
        G.s.passed_over = (uint8_t)G.trial_form;
        G.s.naps_since_form = 0;
        say_line(L_HAT_NO);
    }
}

/* ------------------------------------------------------------------ eating (section 8, feeding) */

static void hiccup(int n) { G.c.hiccups = n; G.c.hic_at = G.t + 1.5f; }
void hiccups_start(int n) { hiccup(n); }

static void eat_food(food_t f, bool from_prop)
{
    chomp_t *c = &G.c;
    bool broc_open = G.mouth_open_until >= G.t || c->laugh > 0 || c->yawn > 0 || c->mouth == MOUTH_HUGE ||
                     c->mouth == MOUTH_WIDE;
    if (f == F_BROCCOLI && !broc_open) {
        if (G.t >= G.broc_cool) {
            G.broc_cool = G.t + 4.5f;
            say_line(L_BROC_NO);
            hint("SCRIBBLE ME TO TICKLE", 6);
        }
        set_mouth(MOUTH_CLAMP, 2);
        return;
    }
    set_mouth(MOUTH_HUGE, 0.25f);
    cue(0.25f, chew_cb, 0);
    plat_sfx(SFX_CRUNCH);
    float mx, my;
    mouth_pos(&mx, &my);
    spawn_crumbs(2 + irand(2), mx, my);
    G.s.meals++;
    G.ses.meals++;
    if (G.next_uhoh_play <= 0) G.next_uhoh_play = 240 + frand() * 240;
    bool full = G.s.tummy > 90;
    if (c->clamp > 0) return;
    G.s.foods_found |= (uint16_t)(1u << f);
    switch (f) {
    case F_DOTS:
        if (full) {
            G.refusals++;
            if (G.refusals == 1) { say_line(L_FULL1); set_mouth(MOUTH_CLAMP, 1.5f); return; }
            if (G.refusals == 2) { say_line(L_FULL2); set_mouth(MOUTH_CLAMP, 1.5f); return; }
            say_line(L_ONE_MORE);
            G.refusals = 0;
            G.s.roundness = (uint8_t)gfx_mini(G.s.roundness + 1, 12);
            G.ses.helpings++;
            c->R_target = stage_radius();
            return;
        }
        G.refusals = 0;
        touched_need(0, 50);
        say_hot(L_FEED);
        wish_check(WISH_SNACK);
        break;
    case F_BROCCOLI:
        touched_need(0, 60);
        G.s.manners = (int8_t)clampf(G.s.manners + 5, -100, 100);
        G.broc_refusals = 0;
        G.mouth_open_until = 0;
        G.hint_until = 0;
        say_line(L_BROC_YES);
        G.praise_until = G.t + 8;
        break;
    case F_POPCORN:
        if (from_prop) touched_need(0, 8);
        break;
    case F_FRUIT:
        touched_need(0, 30);
        touched_need(1, 20);
        say_hot(L_FEED);
        break;
    default:
        if (!full) touched_need(1, 35);   /* full: just a taste, the whole gag but no fun */
        break;
    }
    switch (f) {
    case F_SODA:
        c->swell = 1;
        plat_sfx(SFX_FIZZ);
        if (c->candy > 0) {   /* combo: soda + candy = rocket fizz overload */
            c->zoom = 4.5f;
            plat_sfx(SFX_BIG_BURP);
            plat_sfx(SFX_ZOOM);
            for (int k = 0; k < 6; k++) prop_add(P_SPARK, 0, c->x + frand() * 20 - 10, c->y + frand() * 20 - 10, 0, -10, 0, 1.0f);
            say_line(L_FIZZ_CANDY);
            hint("ROCKET FIZZ COMBO!", 5);
        } else {
            say_line(L_SWELL);
            hint("TAP ME TO BURP!", 6);
        }
        wish_check(WISH_FIZZ);
        break;
    case F_CHILI:
        if (c->freeze > 0) {   /* combo: chili + ice cream = lukewarm steam soup */
            c->freeze = 0;
            c->fire = 0;
            for (int k = 0; k < 5; k++)
                prop_add(P_PUFF, 0, c->x + frand() * 18 - 9, c->y + frand() * 12 - 6, frand() * 30 - 15, -20 - frand() * 20, 0, 1.3f);
            plat_sfx(SFX_FIZZ);
            plat_sfx(SFX_POP);
            touched_need(1, 20);
            say_line(L_STEAM_COMBO);
            hint("STEAM SOUP COMBO!", 5);
        } else {
            c->fire = 20;
            c->cool = 0;
            say_line(L_CHILI);
            hint("BLOW OR JIGGLE COOL!", 6);
        }
        wish_check(WISH_HOT);
        break;
    case F_PANCAKE:
        say_line(L_PANCAKE_CATCH);
        break;
    case F_GUM:
        c->gum = 0.25f;
        say_line(L_GUM_SERVED);
        hint("TAP BOOT TO PUMP!", 6);
        break;
    case F_ICE:
        if (c->fire > 0) {   /* combo: ice cream + chili = steam cloud */
            c->fire = 0;
            c->freeze = 0;
            for (int k = 0; k < 5; k++)
                prop_add(P_PUFF, 0, c->x + frand() * 18 - 9, c->y + frand() * 12 - 6, frand() * 30 - 15, -20 - frand() * 20, 0, 1.3f);
            plat_sfx(SFX_FIZZ);
            plat_sfx(SFX_POP);
            touched_need(1, 20);
            say_line(L_STEAM_COMBO);
            hint("STEAM SOUP COMBO!", 5);
        } else {
            c->freeze = 60;
            say_line(L_ICE);
            hint("STROKE ME WARM!", 7);
        }
        break;
    case F_LEMON:
        c->pucker = 4;
        say_line(L_LEMON);
        hint("SOUR! TICKLE ME?", 4);
        break;
    case F_CANDY:
        c->candy = 60;
        if (c->swell > 0.25f) {   /* combo: candy + soda */
            c->zoom = 4.5f;
            plat_sfx(SFX_BIG_BURP);
            plat_sfx(SFX_ZOOM);
            say_line(L_FIZZ_CANDY);
            hint("ROCKET FIZZ COMBO!", 5);
        } else {
            say_line(L_CANDY);
            hint("SUGAR RUSH!", 4);
        }
        break;
    default:
        break;
    }
}

/* Serve a food from the pantry (index) or dots (-1): it drops into the jar. */
static void serve(int pantry_idx)
{
    food_t f = F_DOTS;
    if (pantry_idx >= 0) {
        f = (food_t)G.s.pantry[pantry_idx];
        if (f >= F_COUNT) return;
        if (!G.party) {
            for (int i = pantry_idx; i < 2; i++) G.s.pantry[i] = G.s.pantry[i + 1];
            G.s.pantry[2] = F_NONE;
        }
    }
    G.panel = PANEL_CLOSED;
    if (f == F_POPCORN) {
        for (int i = 0; i < 6; i++)
            prop_add(P_KERNEL, 0, frand() * 60 - 30, frand() * 40 - 20, 0, 0, PF_GRAV | PF_STICK, 30);
        G.popcorn_until = G.t + 30;
        say_line(L_POPCORN);
        hint("JIGGLE OR BOOT TO POP", 6);
        return;
    }
    if (f == F_PANCAKE) {
        float ux, uy;
        face_up(&ux, &uy);
        int k = prop_add(P_FOOD, F_PANCAKE, G.c.x + ux * (G.c.R + 8), G.c.y + uy * (G.c.R + 8), 0, 0, PF_STICK, 0);
        G.pending_food = k;
        say_line(L_PANCAKE_SERVED);
        hint("JIGGLE OR FLICK TOSS", 7);
        return;
    }
    /* drop in from the top of the jar (against gravity), or right beside him when flat */
    float gi = hypotf(G.m.gx, G.m.gy);
    float sx = gi > 0.3f ? -G.m.gx / gi * 40 : G.c.x + 24, sy = gi > 0.3f ? -G.m.gy / gi * 40 : G.c.y - 24;
    uint8_t flags = PF_GRAV | PF_EAT | (f == F_BROCCOLI ? PF_RIM : 0);
    int k = prop_add(P_FOOD, f, sx, sy, 0, 0, flags, 0);
    G.pending_food = k;
    if (f == F_BROCCOLI) {
        G.broc_refusals = 0;
        G.broc_cool = G.t + 3.0f;   /* let the served line finish before bouncing speaks */
        if (!plat_talking()) say_line(L_BROC_SERVED);
        hint("TICKLE ME! OR TIP OUT", 7);
    }
    plat_sfx(SFX_BLIP);
}

/* Spoken "have a snack": dots straight in. */
static void feed_dots_now(void)
{
    eat_food(F_DOTS, false);
}

/* ------------------------------------------------------------------ the uh-oh face (section 8, mess) */

static void uhoh_start(void)
{
    if (G.c.uhoh > 0 || G.pr != PR_PLAYING || G.c.hidden) return;
    G.c.uhoh = 15;
    /* the trip needs a deliberate roll: to the rim, and 45 degrees along it if he started there */
    float Rj = JAR_R - G.c.R - 1;
    G.uhoh_ang = atan2f(G.c.y, G.c.x);
    G.uhoh_from_rim = hypotf(G.c.x, G.c.y) > Rj - 4;
    if (!plat_talking()) say_line(L_UHOH);
    hint("TILT ME TO THE RIM!", 8);
    plat_log("uh-oh");
}

static void rim_return(int arg)
{
    (void)arg;
    G.c.hidden = false;
    float r = hypotf(G.c.x, G.c.y) + 0.01f, Rj = JAR_R - G.c.R - 1;
    G.c.x = G.c.x / r * Rj;
    G.c.y = G.c.y / r * Rj;
    G.c.vx = G.c.vy = 0;
    set_mood(MOOD_HAPPY, 2);
    say_line(L_RIM_DONE);
    G.praise_until = G.t + 8;
}

static void rim_splash(int arg) { (void)arg; plat_sfx(SFX_SPLASH); }

static void uhoh_success(void)
{
    G.c.uhoh = 0;
    G.c.hidden = true;
    G.s.rim_trips++;
    if (G.s.rim_trips == 5) G.s.once |= ONCE_RIM_SELF;
    plat_sfx(SFX_WHISTLE);
    touched_need(2, 1);
    cue(0.9f, rim_splash, 0);
    cue(2.4f, rim_return, 0);
}

static void uhoh_fail(void)
{
    G.c.uhoh = 0;
    plat_sfx(SFX_PLOP);
    prop_add(P_PLOP, 0, G.c.x + frand() * 10 - 5, G.c.y + G.c.R * 0.6f, 0, 0, PF_GRAV | PF_RIM, 0);
    G.mess_since = G.t;
    G.s.mess = (uint8_t)prop_count(P_PLOP);
    float a = frand() * 2 * PI_F;   /* he scoots away from it, embarrassed */
    G.c.vx += cosf(a) * 90;
    G.c.vy += sinf(a) * 90;
    G.c.look_t = 0;
    if (irand(3) == 0) {
        cue(1.0f, say_cb, L_KEVIN);
        G.kevin_blame = true;
    }
}

static void mess_tick(float dt)
{
    chomp_t *c = &G.c;
    if (G.pr == PR_PLAYING && G.s.stage >= STAGE_CHOMPLET && !G.party && G.game == GAME_NONE && G.next_uhoh_play > 0) {
        G.next_uhoh_play -= dt;
        if (G.next_uhoh_play <= 0) uhoh_start();
    }
    if (c->uhoh > 0) {
        c->uhoh -= dt;
        c->shiver = 0.6f;
        if (G.s.rim_trips >= 5) {   /* he does it himself */
            float r = hypotf(c->x, c->y) + 0.01f;
            c->vx += c->x / r * 300 * dt;
            c->vy += c->y / r * 300 * dt;
        }
        float r = hypotf(c->x, c->y), Rj = JAR_R - c->R - 1;
        float da = fabsf(remainderf(atan2f(c->y, c->x) - G.uhoh_ang, 2 * PI_F));
        bool moved = !G.uhoh_from_rim || da > 0.8f || G.s.rim_trips >= 5;
        static float at_rim;
        at_rim = (r > Rj - 2 && moved) ? at_rim + dt : 0;
        if (at_rim > 0.7f) { at_rim = 0; uhoh_success(); }
        else if (c->uhoh <= 0) uhoh_fail();
    }
    int plops = prop_count(P_PLOP);
    G.s.mess = (uint8_t)plops;
    if (plops) {
        if (G.t - G.mess_since > 120 && prop_count(P_FLY) < plops * 2)
            prop_add(P_FLY, 0, 0, 0, 0, 0, 0, 0);
        if (G.t - G.mess_since > 300 && c->queasy <= 0 && G.pr == PR_PLAYING) {
            c->queasy = 30;
            say_line(L_TUMMYACHE);
            hint("RUB MESS OR TIP OUT", 6);
        }
    } else {
        prop_kill_type(P_FLY);
        G.mess_since = G.t;
    }
}

/* ------------------------------------------------------------------ loose face */

static void face_all_back(int arg);

static void face_loosen(void)
{
    chomp_t *c = &G.c;
    if (c->face != FACE_NORMAL || c->hidden || G.s.stage < STAGE_CHOMPLET) return;
    c->face = FACE_LOOSE;
    c->custom_face = false;
    float a0 = frand() * 2 * PI_F;
    for (int i = 0; i < 3; i++) {
        float a = a0 + i * 2.1f, sp = 140 + frand() * 60;
        int k = prop_add(i < 2 ? P_EYE : P_MOUTH, i, c->x, c->y, cosf(a) * sp, sinf(a) * sp, PF_GRAV | PF_BOUNCE, 0);
        if (k >= 0) G.p[k].a = 0;
    }
    plat_sfx(SFX_POP);
    cue_cancel(face_all_back);
    cue(30, face_all_back, 0);   /* left alone, the pieces hop back by themselves (anywhere) */
    G.c.custom_until = 0;
    wish_check(WISH_FACE);
    hint("DRAG OR TAP FACE BACK", 6);
    if (G.pr == PR_PLAYING && !plat_talking()) cue(0.6f, say_cb, L_LOOSE);
}

void face_pop(void) { face_loosen(); }

/* A piece goes back on him, at offset (dx, dy) from his centre. */
static void face_attach(int pi, float dx, float dy)
{
    chomp_t *c = &G.c;
    prop_t *p = &G.p[pi];
    int slot = p->type == P_MOUTH ? 2 : p->sub;
    float R = c->R > 1 ? c->R : 1;
    /* store unrotated, as a fraction of R */
    float ct = cosf(-c->th), st = sinf(-c->th);
    c->face_off[slot][0] = clampf((dx * ct - dy * st) / R, -0.8f, 0.8f);
    c->face_off[slot][1] = clampf((dx * st + dy * ct) / R, -0.8f, 0.8f);
    prop_kill(pi);
    plat_sfx(SFX_BLIP);
    if (prop_count(P_EYE) == 0 && prop_count(P_MOUTH) == 0) {
        c->face = FACE_NORMAL;
        c->custom_face = true;
        c->custom_until = G.t + 20;
        say_line(L_FACE_BACK);
    }
}

/* hop back somewhere near where it belongs, but wrong */
static void face_attach_random(int pi)
{
    static const float HOME[3][2] = {{-0.36f, -0.38f}, {0.36f, -0.38f}, {0, 0.2f}};
    prop_t *p = &G.p[pi];
    int slot = p->type == P_MOUTH ? 2 : p->sub;
    float R = G.c.R, dx = (HOME[slot][0] + (frand() - 0.5f) * 0.45f) * R, dy = (HOME[slot][1] + (frand() - 0.5f) * 0.45f) * R;
    float ct = cosf(G.c.th), st = sinf(G.c.th);   /* face_attach takes screen offsets */
    face_attach(pi, dx * ct - dy * st, dx * st + dy * ct);
}

static void face_all_back(int arg)
{
    (void)arg;
    if (G.c.face != FACE_LOOSE) return;
    for (int i = 0; i < MAXP; i++) {
        prop_t *p = &G.p[i];
        if (p->alive && (p->type == P_EYE || p->type == P_MOUTH) && !(p->flags & PF_HELD))
            face_attach_random(i);
    }
}

/* ------------------------------------------------------------------ physics */

static void chomp_physics(float dt)
{
    chomp_t *c = &G.c;
    game_motion_t *m = &G.m;
    float gi = hypotf(m->gx, m->gy);
    bool flat = gi < 0.22f;
    float ax = 0, ay = 0;
    c->R += (c->R_target - c->R) * fminf(1, dt * 2);
    float R = c->R * (1 + 0.25f * c->swell);
    float Rj = JAR_R - R - 1;

    if (c->hidden) {   /* over the rim: drift outward, out of sight */
        float r = hypotf(c->x, c->y) + 0.01f;
        if (r < JAR_R + R + 4) { c->x += c->x / r * 60 * dt; c->y += c->y / r * 60 * dt; }
        return;
    }
    if (G.prank == 0 && G.prank_until >= 0 && (G.t < G.prank_until || G.prank_until == 0) && G.prank >= 0) {
        /* hiding behind the rim, one eye over the edge */
        float r = hypotf(c->x, c->y) + 0.01f, want = JAR_R + R * 0.35f;
        c->x += (c->x / r * want - c->x) * fminf(1, dt * 3);
        c->y += (c->y / r * want - c->y) * fminf(1, dt * 3);
        return;
    }
    if (G.teen_back > 0) {   /* moving out: roll to the rim, look over */
        float r = hypotf(c->x, c->y) + 0.01f, want = JAR_R - R * 0.4f;
        c->x += (c->x / r * want - c->x) * fminf(1, dt * 2);
        c->y += (c->y / r * want - c->y) * fminf(1, dt * 2);
        return;
    }
    if (c->splat > 0) {   /* pressed on the glass */
        c->splat -= dt;
        c->vx = c->vy = 0;
        if (c->splat <= 0) plat_sfx(SFX_SQUEAK);
        return;
    }
    if (c->bitten > 0 && G.touch.down) {   /* hanging on your finger */
        float tx = G.touch.x - LC, ty = G.touch.y - LC;
        c->vx = (tx - c->x) * 12;
        c->vy = (ty - c->y) * 12;
    } else if (c->zoom > 0) {   /* zoomies: laps of the jar */
        c->zoom -= dt;
        float r = hypotf(c->x, c->y) + 0.01f, tx = -c->y / r, ty = c->x / r;
        c->vx = tx * 220 + c->x / r * 40;
        c->vy = ty * 220 + c->y / r * 40;
        if (c->zoom <= 0) { c->dizzy = 0.8f; }
    } else if (c->clamp > 0) {   /* the dull response: holds the rim */
        c->clamp -= dt;
        c->vx *= 0.8f;
        c->vy *= 0.8f;
    } else {
        if (!flat) {
            float gx = m->gx, gy = m->gy;
            if (c->floaty > 0) { gx = -gx; gy = -gy; }
            ax += gx * GRAV_PX;
            ay += gy * GRAV_PX;
        } else if (c->floaty > 0) {
            ay -= 300;
        }
        ax -= m->lx * SLOSH_PX;
        ay -= m->ly * SLOSH_PX;
        if (c->fire > 0 && c->cool < 1 && c->fire < 0.1f) c->zoom = 4;
        /* flat on a desk there is no downhill, so he wanders (toward food if there is any) */
        if (flat && G.pr != PR_ASLEEP && G.pr != PR_PAUSE && c->freeze <= 0 && G.game == GAME_NONE) {
            float tx = c->look_x, ty = c->look_y;
            int food = -1;
            float best = 1e9f;
            for (int i = 0; i < MAXP; i++) {
                prop_t *p = &G.p[i];
                if (!p->alive || !(p->flags & PF_EAT) || (p->flags & PF_HELD)) continue;
                /* do not keep running into refused broccoli when flat on the desk */
                if (p->type == P_FOOD && p->sub == F_BROCCOLI && G.mouth_open_until < G.t && c->laugh <= 0 &&
                    c->yawn <= 0)
                    continue;
                float d = dist(p->x, p->y, c->x, c->y);
                if (d < best) { best = d; food = i; }
            }
            if (food >= 0 && awake()) {
                tx = G.p[food].x;
                ty = G.p[food].y;
            } else if (G.t > c->look_t) {
                float a = frand() * 2 * PI_F, r = frand() * Rj * 0.7f;
                c->look_x = cosf(a) * r;
                c->look_y = sinf(a) * r;
                c->look_t = G.t + 3 + frand() * 4;
                tx = c->look_x;
                ty = c->look_y;
            }
            if (c->lean > 0) { tx = c->lean_x; ty = c->lean_y; }
            float dx = tx - c->x, dy = ty - c->y, d = hypotf(dx, dy);
            float sp = G.pr == PR_POTTERING ? 25 : 45;
            if (c->candy > 0) sp *= 2.5f;
            if (d > 3) {
                ax += dx / d * sp * 3 - c->vx * 3;
                ay += dy / d * sp * 3 - c->vy * 3;
                if (c->hop <= 0 && irand(40) == 0) c->hop = 0.3f;
            }
        } else if (c->lean > 0) {
            ax += (c->lean_x - c->x) * 8;
            ay += (c->lean_y - c->y) * 8;
        }
        if (c->freeze > 0) { ax *= 0.15f; ay *= 0.15f; }
        c->vx += ax * dt;
        c->vy += ay * dt;
        float damp = c->pinball > 0 ? 0.2f : (flat ? 3.0f : 1.4f);
        c->vx *= expf(-damp * dt);
        c->vy *= expf(-damp * dt);
    }
    if (c->pinball > 0) c->pinball -= dt;
    c->x += c->vx * dt;
    c->y += c->vy * dt;
    /* the glass */
    float r = hypotf(c->x, c->y);
    if (r > Rj && r > 0.01f) {
        float nx = c->x / r, ny = c->y / r, vn = c->vx * nx + c->vy * ny;
        c->x = nx * Rj;
        c->y = ny * Rj;
        if (vn > 0) {
            float e = c->pinball > 0 ? 0.8f : 0.25f;
            c->vx -= (1 + e) * vn * nx;
            c->vy -= (1 + e) * vn * ny;
            if (vn > 340 && c->bitten <= 0 && c->zoom <= 0) {   /* splat: face pressed to the glass */
                c->splat = 0.8f;
                c->splat_nx = nx;
                c->splat_ny = ny;
                plat_sfx(SFX_SPLAT);
                say_hot(L_SPLAT);
                c->pinball = 0;
            } else if (vn > 70) {
                c->sq_nx = nx;
                c->sq_ny = ny;
                c->sq_v += vn * 0.012f;
                if (vn > 160 && c->zoom <= 0) plat_sfx(SFX_THUD);
                if (c->pinball > 0 && vn > 110 && c->bitten <= 0 && c->zoom <= 0) {
                    G.pinball_hits++;
                    if (G.pinball_hits == 3) {
                        for (int k = 0; k < 6; k++)
                            prop_add(P_STAR, 0, c->x + frand() * 14 - 7, c->y + frand() * 14 - 7, 0, -10, 0, 1.0f);
                        plat_sfx(SFX_TADA);
                        touched_need(1, 10);
                        say_line(L_PINBALL_COMBO);
                        hint("3-WALL PINBALL COMBO!", 4);
                    }
                }
            }
        }
    }
    /* squash spring */
    c->sq_v += (-260 * c->sq - 9 * c->sq_v) * dt;
    c->sq += c->sq_v * dt;
    c->sq = clampf(c->sq, -0.35f, 0.4f);
    if (c->hop > 0) c->hop -= dt;

    /* face angle: tries to stay level, lags and overshoots like a roly-poly toy */
    float target = 0;
    if (gi > 0.35f && !c->on_head) {
        float phi = atan2f(-m->gx, m->gy);
        if (fabsf(phi) <= 1.75f) target = clampf(phi, -1.05f, 1.05f);
    }
    c->th_v += (60 * (target - c->th) - 5 * c->th_v) * dt;
    c->th += c->th_v * dt;
}

static void props_physics(float dt)
{
    game_motion_t *m = &G.m;
    float gi = hypotf(m->gx, m->gy);
    bool flat = gi < 0.22f;
    float upx = flat ? 0 : -m->gx / gi, upy = flat ? -1 : -m->gy / gi;
    chomp_t *c = &G.c;
    for (int i = 0; i < MAXP; i++) {
        prop_t *p = &G.p[i];
        if (!p->alive) continue;
        p->age += dt;
        if (p->life > 0 && p->age > p->life) { prop_kill(i); continue; }
        if (p->flags & PF_HELD) continue;
        switch (p->type) {
        case P_HEART:
            /* floats up, then he eats it */
            if (p->age > 1.0f) {
                float mx, my;
                mouth_pos(&mx, &my);
                p->x += (mx - p->x) * fminf(1, dt * 6);
                p->y += (my - p->y) * fminf(1, dt * 6);
                if (dist(p->x, p->y, mx, my) < 3) {
                    prop_kill(i);
                    set_mouth(MOUTH_CHEW, 0.5f);
                    plat_sfx(SFX_GULP);
                }
            } else {
                p->x += upx * 18 * dt + sinf(p->age * 6) * 6 * dt;
                p->y += upy * 18 * dt;
            }
            continue;
        case P_FLY: {
            int plop = -1;
            for (int k = 0; k < MAXP; k++) if (G.p[k].alive && G.p[k].type == P_PLOP) { plop = k; break; }
            if (plop < 0) { prop_kill(i); continue; }
            float a = p->age * (3 + (i % 3)) + i;
            p->x = G.p[plop].x + cosf(a) * 7;
            p->y = G.p[plop].y + sinf(a * 1.3f) * 5 - 4;
            continue;
        }
        case P_SPARK:
        case P_STAR:
        case P_Z:
        case P_NOTE:
            p->x += (p->vx + upx * 10) * dt;
            p->y += (p->vy + upy * 10) * dt;
            continue;
        case P_LETTER:
            if (p->a > 0 && (p->a -= dt) <= 0) {
                p->flags = PF_GRAV | PF_EAT | PF_BOUNCE;
                p->vx = frand() * 20 - 10;
                plat_sfx(SFX_BLIP);
            }
            if (p->a > 0) continue;
            break;
        case P_PUFF:
            p->x += p->vx * dt;
            p->y += p->vy * dt;
            p->vx *= expf(-3 * dt);
            p->vy *= expf(-3 * dt);
            continue;
        default:
            break;
        }
        if (p->flags & PF_FLOAT) {
            p->x += (p->vx + upx * 15) * dt;
            p->y += (p->vy + upy * 15) * dt;
        }
        if (p->flags & PF_GRAV) {
            if (!flat) { p->vx += m->gx * GRAV_PX * 0.7f * dt; p->vy += m->gy * GRAV_PX * 0.7f * dt; }
            p->vx -= m->lx * SLOSH_PX * dt;
            p->vy -= m->ly * SLOSH_PX * dt;
            /* tipping strongly upside down frees mess that Chomp swept to the rim */
            if (p->type == P_PLOP && (p->flags & PF_STICK) && gi > 0.55f && m->gy < -0.55f) p->flags &= ~PF_STICK;
            float d = flat ? 4.0f : 1.2f;
            if (p->flags & PF_STICK) d = 6.0f;
            p->vx *= expf(-d * dt);
            p->vy *= expf(-d * dt);
        } else if (p->flags & PF_STICK) {
            p->vx *= expf(-5 * dt);
            p->vy *= expf(-5 * dt);
            p->vx -= m->lx * SLOSH_PX * 0.3f * dt;
            p->vy -= m->ly * SLOSH_PX * 0.3f * dt;
        }
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        /* the glass; small things fall out over the rim when tilted */
        float r = hypotf(p->x, p->y), lim = JAR_R - 3;
        if (r > lim && (p->flags & PF_SPLAT) && p->age > 0.3f) {
            prop_kill(i);
            continue;
        }
        if (r > lim) {
            float nx = p->x / r, ny = p->y / r, vn = p->vx * nx + p->vy * ny;
            /* the jar's opening is the top of the screen: turn it over to tip things out */
            bool broc_fresh = p->type == P_FOOD && p->sub == F_BROCCOLI && p->age < 1.5f;
            if ((p->flags & PF_RIM) && !broc_fresh && gi > 0.45f && ny < -0.35f && (m->gx * nx + m->gy * ny) > 0.3f) {
                if (p->type == P_PLOP || p->type == P_SOCK || p->type == P_FOOD) plat_sfx(SFX_WHISTLE);
                if (p->type == P_PLOP) {
                    prop_kill(i);
                    if (prop_count(P_PLOP) == 0) { clear_ask(ASK_MESS); c->queasy = 0; touched_need(2, 1); }
                    continue;
                }
                if (p->type == P_FOOD && p->sub == F_BROCCOLI) {
                    prop_kill(i);
                    G.broc_refusals = 0;
                    say_line(L_BROC_DUMP);
                    hint("BYE BROCCOLI!", 3);
                    continue;
                }
                prop_kill(i);
                continue;
            }
            p->x = nx * lim;
            p->y = ny * lim;
            if (vn > 0) {
                float e = (p->flags & PF_BOUNCE) ? 0.5f : 0.1f;
                p->vx -= (1 + e) * vn * nx;
                p->vy -= (1 + e) * vn * ny;
            }
        }
        /* solid things do not sit inside him */
        if ((p->type == P_PLOP || p->type == P_SOCK || p->type == P_SHELL || p->type == P_EYE || p->type == P_MOUTH ||
             p->type == P_BALL ||
             (p->type == P_KERNEL && p->a == 0)) && !c->hidden && c->invisible < 0.5f) {
            float dx = p->x - c->x, dy = p->y - c->y, d = hypotf(dx, dy), minr = c->R * (1 + 0.25f * c->swell) + 2;
            if (d < minr) {
                if (d < 0.01f) { dx = 0; dy = -1; d = 1; }
                p->x = c->x + dx / d * minr;
                p->y = c->y + dy / d * minr;
                float vn = p->vx * dx / d + p->vy * dy / d;
                if (vn < 0) { p->vx -= vn * dx / d; p->vy -= vn * dy / d; }
            }
        }
        /* he eats what touches him */
        if ((p->flags & PF_EAT) && awake() && !c->hidden && c->bitten <= 0 && chomp_hit(p->x, p->y, 2)) {
            if (p->type == P_FOOD) {
                food_t f = (food_t)p->sub;
                bool broc_open = G.mouth_open_until >= G.t || c->laugh > 0 || c->yawn > 0 || c->mouth == MOUTH_HUGE ||
                                 c->mouth == MOUTH_WIDE;
                if (f == F_BROCCOLI && !broc_open) {
                    /* bounces off the clamped mouth, nudged sideways so it does not trap on his nose */
                    float dx = p->x - c->x, dy = p->y - c->y, d = hypotf(dx, dy) + 0.01f;
                    float side = (G.broc_refusals & 1) ? 0.28f : -0.28f;
                    p->vx = (dx / d - dy / d * side) * 100;
                    p->vy = (dy / d + dx / d * side) * 100;
                    set_mouth(MOUTH_CLAMP, 1.5f);
                    G.broc_refusals++;
                    if (G.t >= G.broc_cool) {
                        G.broc_cool = G.t + 4.5f;
                        if (!plat_talking()) say_line(L_BROC_NO);
                        hint(G.broc_refusals >= 3 ? "SCRIBBLE ME OR TIP OUT" : "TICKLE ME TO OPEN!", 6);
                    }
                    continue;
                }
                prop_kill(i);
                eat_food(f, true);
            } else if (p->type == P_CRUMB && G.s.tummy < 95) {
                prop_kill(i);
                set_mouth(MOUTH_CHEW, 0.3f);
            } else if (p->type == P_LETTER) {
                prop_kill(i);
                set_mouth(MOUTH_HUGE, 0.2f);
                plat_sfx(SFX_BITE);
            } else if (p->type == P_KERNEL && p->a > 0) {
                prop_kill(i);
                eat_food(F_POPCORN, true);
            }
        }
        /* the loose mouth keeps chomping: it eats crumbs */
        if (p->type == P_MOUTH) {
            for (int k = 0; k < MAXP; k++) {
                prop_t *q = &G.p[k];
                if (q->alive && q->type == P_CRUMB && dist(q->x, q->y, p->x, p->y) < 5) {
                    prop_kill(k);
                    plat_sfx(SFX_BITE);
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ motion: poses (section 7) */

static void wrong_side_toggle(void)
{
    chomp_t *c = &G.c;
    if (c->face == FACE_LOOSE) return;
    if (c->face == FACE_BOTTOM) {
        c->face = FACE_NORMAL;
        say_line(L_RIGHT_SIDE);
    } else {
        c->face = FACE_BOTTOM;
        say_line(L_WRONG_SIDE);
        hint("FLIP JAR OR TAP TWICE", 6);
        wish_check(WISH_WRONG_SIDE);
    }
    if (G.prank == 1) prank_end(0);
}

static void on_head_start(void)
{
    chomp_t *c = &G.c;
    c->on_head = true;
    if (G.s.stage < STAGE_CHOMPLET) return;
    say_line(L_ON_HEAD);
    hint("TURN RIGHT WAY UP!", 5);
    /* his last three foods fall out of his mouth, then a sock */
    float mx, my;
    mouth_pos(&mx, &my);
    for (int i = 0; i < 3; i++)
        prop_add(P_FOOD, i == 0 ? F_DOTS : (irand(2) ? F_DOTS : F_POPCORN), mx, my, frand() * 30 - 15, frand() * 20,
                 PF_GRAV | PF_RIM, 8);
    cue(1.2f, sock_cb, 0);
    if (c->hiccups) { c->hiccups = 0; say_line(L_HICCUP_CURED); }
    wish_check(WISH_ON_HEAD);
}

static void motion_tick(float dt)
{
    game_motion_t *m = &G.m;
    chomp_t *c = &G.c;
    if (!m->valid) return;
    float gi = hypotf(m->gx, m->gy);
    /* on his head: in-plane gravity reversed relative to his face for a second */
    float phi = atan2f(-m->gx, m->gy);
    if (gi > 0.5f && fabsf(phi) > 2.35f && G.s.stage >= STAGE_CHOMPLET && awake()) {
        c->head_t += dt;
        if (c->head_t > 1.0f && !c->on_head) on_head_start();
    } else {
        c->head_t = 0;
        c->on_head = false;
    }
    /* face down: pause */
    if (m->gz < -0.8f) {
        G.face_down_t += dt;
        if (G.face_down_t > 2 && G.pr != PR_PAUSE && G.pr != PR_ASLEEP && G.pr != PR_EGG) {
            plat_hush();
            enter(PR_PAUSE);
        }
    } else {
        if (G.pr == PR_PAUSE && m->gz > 0.2f) {
            enter(PR_PLAYING);
            G.handled_at = G.t;
            set_mood(MOOD_SHUT, 0.8f);
            say_line(L_PAUSE_LIFT);
        }
        G.face_down_t = 0;
    }
    /* flat on his back: "Big sky. No snacks." */
    bool flat_up = m->gz > 0.93f;
    if (flat_up && awake()) {
        G.flat_up_t += dt;
        if (G.flat_up_t > 4 && !G.on_back && G.t - G.sky_said > 300 && G.pr == PR_PLAYING && irand(3) == 0) {
            G.on_back = true;
            G.sky_said = G.t;
            set_mood(MOOD_LOOKUP, 4);
            say_line(L_SKY);
        }
    } else {
        G.flat_up_t = 0;
        G.on_back = false;
    }
    /* rolling fast along the glass grants the "roll me" wish */
    if (!flat_up && hypotf(c->x, c->y) > JAR_R - c->R - 3) {
        float r = hypotf(c->x, c->y) + 0.01f, vt = fabsf(c->vx * -c->y / r + c->vy * c->x / r);
        if (vt > 120) wish_check(WISH_ROLL);
    }
    /* steep sideways tilt: cliffhanger comedy and rescue */
    if (G.pr == PR_PLAYING && G.game == GAME_NONE && G.panel == PANEL_CLOSED && G.s.stage >= STAGE_CHOMPLET &&
        !c->on_head && !c->hidden) {
        bool steep = fabsf(m->gx) > 0.84f && fabsf(m->gy) < 0.45f && fabsf(m->gz) < 0.45f;
        if (steep) {
            G.cliff_t += dt;
            if (G.cliff_t > 2.2f && !G.cliff_on && G.t > G.cliff_cool) {
                G.cliff_on = true;
                G.cliff_cool = G.t + 25.0f;
                c->shiver = 0.6f;
                set_mood(MOOD_SCARED, 2.5f);
                say_line(L_CLIFF);
                hint("TILT FLAT TO RESCUE!", 5);
            }
        } else {
            if (G.cliff_on && fabsf(m->gx) < 0.45f) {
                G.cliff_on = false;
                set_mood(MOOD_HAPPY, 2.0f);
                plat_sfx(SFX_GOOD);
                say_line(L_CLIFF_SAFE);
            }
            G.cliff_t = 0;
        }
    }
}

/* ------------------------------------------------------------------ touch (sections 7 and 9) */

static bool panel_hit(float x, float y, int *item);
static void panel_choose(int item);

static bool egg_sound_hit(float x, float y)
{
    return x >= EGG_SOUND_X && x < EGG_SOUND_X + EGG_SOUND_W &&
           y >= EGG_SOUND_Y && y < EGG_SOUND_Y + EGG_SOUND_H;
}

static void party_end(void)
{
    G.party = false;
    G.s = G.party_backup;
    G.panel = PANEL_CLOSED;
    G.c.R_target = stage_radius();
    say_line(L_PARTY_OFF);
}

static int prop_at(float x, float y, float r)
{
    int best = -1;
    float bd = r;
    for (int i = 0; i < MAXP; i++) {
        prop_t *p = &G.p[i];
        if (!p->alive) continue;
        if (p->type != P_EYE && p->type != P_MOUTH && p->type != P_FOOD && p->type != P_HAT && p->type != P_SOCK &&
            p->type != P_KERNEL && p->type != P_BALL && p->type != P_TRINKET)
            continue;
        float d = dist(x, y, p->x, p->y);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static float seg_dist(float px, float py, float ax, float ay, float bx, float by)
{
    float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    if (l2 < 1e-4f) return dist(px, py, ax, ay);
    float t = clampf(((px - ax) * dx + (py - ay) * dy) / l2, 0, 1);
    return dist(px, py, ax + t * dx, ay + t * dy);
}

static void tap_chomp(void)
{
    chomp_t *c = &G.c;
    if (extras_antic_react(0, c->x, c->y)) return;
    if (c->face == FACE_BOTTOM && G.game == GAME_NONE) {
        G.bottom_taps = (G.t - G.bottom_tap_t < 2.5f) ? G.bottom_taps + 1 : 1;
        G.bottom_tap_t = G.t;
        chomp_hop(0.8f);
        plat_sfx(SFX_SQUEAK);
        if (G.bottom_taps >= 2) {
            G.bottom_taps = 0;
            c->face = FACE_NORMAL;
            set_mood(MOOD_ANGRY, 1.8f);
            say_line(L_BOTTOM_FLIP);
        } else {
            say_line(L_BOTTOM_TAP);
            hint("FLIP JAR OR TAP AGAIN", 4);
        }
        return;
    }
    if (c->swell > 0.05f) {   /* soda: each tap fires a burp that jets him across the jar */
        float power = clampf((G.t - G.last_burp) / 3.0f, 0.35f, 1.0f);
        G.last_burp = G.t;
        float ux, uy;
        face_up(&ux, &uy);
        c->vx += ux * (220 + 260 * power);
        c->vy += uy * (220 + 260 * power);
        c->pinball = 0.8f;
        c->swell = fmaxf(0, c->swell - 0.25f);
        plat_sfx(power > 0.8f ? SFX_BIG_BURP : SFX_BURP);
        float mx, my;
        mouth_pos(&mx, &my);
        prop_add(P_PUFF, 0, mx, my, -ux * 40, -uy * 40, 0, 0.9f);
        set_mood(MOOD_SCARED, 1.0f);
        G.s.burps++;
        G.ses.burps++;
        if (G.game == GAME_ALPHA) return;
        if (irand(150) == 0) {   /* one in a hundred and fifty: golden */
            for (int i = 0; i < 8; i++) prop_add(P_SPARK, 0, mx + frand() * 16 - 8, my + frand() * 16 - 8, 0, 0, 0, 1.0f);
            say_line(L_GOLD_BURP);
            return;
        }
        say_hot(L_BURP);
        extras_milestones();
        return;
    }
    if (c->floaty > 0 || c->gum > 0.95f) {   /* pop the bubble */
        c->gum = 0;
        c->floaty = 0;
        plat_sfx(SFX_POP);
        say_line(L_GUM_POP);
        return;
    }
    if (G.ask == ASK_TUMMY || G.ask == ASK_SUPPER) {   /* tap him while he is asking: the tray */
        G.panel = PANEL_FOOD;
        G.panel_until = G.t + 8;
        return;
    }
    if (G.t - G.touch.tap_ladder_t > 2.0f) G.touch.ladder = 0;
    G.touch.ladder++;
    G.touch.tap_ladder_t = G.t;
    G.s.boops++;
    G.ses.boops++;
    extras_milestones();
    chomp_hop(0.6f);
    plat_sfx(SFX_BOOP);
    if (G.touch.ladder == 1) {
        say_hot(L_TAP1);
    } else if (G.touch.ladder == 2) {
        set_mood(MOOD_ANGRY, 1.5f);
        say_line(L_TAP2);
    } else {
        set_mood(MOOD_ANGRY, 2.0f);
        say_line(L_TAP3);
    }
}

static void stroke_chomp(void)
{
    chomp_t *c = &G.c;
    if (G.trial) { trial_answer(true); return; }
    if (extras_antic_react(1, c->x, c->y)) return;
    if (c->freeze > 0) {
        c->freeze -= 12;
        if (c->freeze <= 0) { c->freeze = 0; say_line(L_WARM); }
        return;
    }
    if (G.startle_until > G.t) {
        G.startle_until = 0;
        G.s.bond = (uint8_t)gfx_mini(G.s.bond + 2, 100);
        set_mood(MOOD_LOVE, 2.5f);
        say_line(L_CLAP_CALM);
        return;
    }
    G.ses.strokes++;
    G.s.strokes++;
    G.s.bond = (uint8_t)gfx_mini(G.s.bond + 1, 100);
    set_mood(MOOD_LOVE, 2.0f);
    if (G.ses.strokes % 2 == 1) prop_add(P_HEART, 0, c->x + frand() * 8 - 4, c->y - c->R, 0, 0, 0, 2.5f);
    say_hot(L_STROKE);
    praise();
    wish_check(WISH_STROKE);
    extras_stroke();
}

static void tickle_chomp(void)
{
    chomp_t *c = &G.c;
    if (G.prank_until > G.t) { prank_laugh(); return; }
    G.ses.tickles++;
    c->laugh = 2.5f;
    set_mood(MOOD_LAUGH, 2.5f);
    G.mouth_open_until = G.t + 6.5f;   /* generous window for broccoli to go in */
    if (c->pucker > 0) {   /* combo: tickling while lemon-puckered pops the pucker */
        c->pucker = 0;
        plat_sfx(SFX_POP);
        hiccup(3);
        say_line(L_LEMON_TICKLE);
    } else if (has_broccoli()) {
        hint("FEED BROCCOLI NOW!", 5);
        if (!plat_talking()) say_hot(L_TICKLE);
    } else if (!plat_talking()) {
        say_hot(L_TICKLE);
    }
    if (G.ses.tickles % 5 == 0) hiccup(4 + irand(3));
    wish_check(WISH_TICKLE);
}

static void wipe_at(float x, float y)
{
    for (int i = 0; i < MAXP; i++) {
        prop_t *p = &G.p[i];
        if (p->alive && (p->type == P_PLOP || p->type == P_CRUMB || p->type == P_FLY) && dist(p->x, p->y, x, y) < 18) {
            prop_kill(i);
            if (p->type == P_PLOP && prop_count(P_PLOP) == 0) { G.c.queasy = 0; touched_need(2, 1); }
        }
    }
    if (G.s.dust && chomp_hit(x, y, 6)) {
        if (G.trial && G.dust_trial) trial_answer(false);
        else if (G.s.form != FORM_DUST) { G.s.dust = 0; say_line(L_DUST_GONE); }
    }
}

static void touch_event(const game_ev_t *e)
{
    float x = e->x - LC, y = e->y - LC;
    __typeof__(G.touch) *T = &G.touch;
    chomp_t *c = &G.c;
    if (e->type == EV_TOUCH_DOWN) {
        bool was_asleep = G.pr == PR_ASLEEP || G.pr == PR_DOZING;
        handled();
        if (was_asleep) {
            wake_up(chomp_hit(x, y, 4), false, "touch");
            T->down = true;
            T->target = TGT_NONE;
            return;
        }
        T->down = true;
        T->x0 = T->x = e->x;
        T->y0 = T->y = e->y;
        T->t0 = T->last_t = G.t;
        T->vx = T->vy = T->path = T->still_t = T->stroke_acc = 0;
        T->rev = 0;
        T->dirx = T->diry = 0;
        T->held = T->moved = T->panel_swipe = T->wiping = false;
        T->prop = -1;
        G.stalked = false;
        G.swirl_ang = 0;
        G.swirl_has_prev = false;
        G.peeked_lid = false;
        int item;
        if (G.pr == PR_EGG && G.panel == PANEL_CLOSED && egg_sound_hit(e->x, e->y)) {
            T->target = TGT_SOUND;
            return;
        }
        if (G.wake_beat && G.t - G.wake_t < 2) { T->target = TGT_NONE; return; }   /* just woke: touch only wakes */
        if (G.party && G.panel == PANEL_CLOSED) {   /* tap the party hat to end the party */
            float R = G.c.R * (1 + 0.25f * G.c.swell), hx = c->x + sinf(c->th) * R * 1.3f, hy = c->y - cosf(c->th) * R * 1.3f;
            if (dist(x, y, hx, hy) < 9) { party_end(); T->target = TGT_NONE; return; }
        }
        if (G.panel != PANEL_CLOSED) {
            T->target = panel_hit(x, y, &item) ? TGT_PANEL : TGT_NONE;
            if (T->target == TGT_NONE) G.panel = PANEL_CLOSED;
            return;
        }
        if (extras_touch_down(x, y)) { T->target = TGT_NONE; return; }   /* a visitor under the finger */
        /* tap the wish thought bubble: Chomp explains his wish clearly */
        float wbx, wby;
        if (wish_bubble_pos(&wbx, &wby) && dist(x, y, wbx, wby) < 13 && !chomp_hit(x, y, 0)) {
            plat_sfx(SFX_BLIP);
            wish_clue(true);
            T->target = TGT_NONE;
            return;
        }
        /* tap the USB charging straw (below his mouth down to the bottom USB socket): slurp tug-of-war */
        if (G.cable && !c->hidden && G.game == GAME_NONE) {
            float mx, my;
            mouth_pos(&mx, &my);
            if (y > my + 6 && seg_dist(x, y, 0, JAR_R, mx, my) < 7) {
                G.straw_tugs = (G.t - G.straw_t < 4.0f) ? G.straw_tugs + 1 : 1;
                G.straw_t = G.t;
                plat_sfx(SFX_SLURP);
                plat_sfx(SFX_BOING);
                c->sq_v += 4;
                set_mood(MOOD_BULGE, 1.0f);
                if (G.straw_tugs >= 3) {
                    G.straw_tugs = 0;
                    hiccup(3);
                    c->swell = fmaxf(c->swell, 0.5f);
                    say_line(L_STRAW_TUG);
                    hint("SLURP FIZZ! TAP BURP", 4);
                } else {
                    say_line(L_STRAW_TUG);
                    hint("MY STRAW! TAP TO TUG", 3);
                }
                T->target = TGT_NONE;
                return;
            }
        }
        int pi = prop_at(x, y, 10);
        /* do not let broccoli resting against Chomp steal a tickle/tap intended for Chomp's center */
        if (pi >= 0 && G.p[pi].type == P_FOOD && G.p[pi].sub == F_BROCCOLI && chomp_hit(x, y, -3) &&
            dist(x, y, G.p[pi].x, G.p[pi].y) > 5)
            pi = -1;
        float px, py;
        plant_pos(&px, &py);
        if (pi >= 0) {
            T->target = TGT_PROP;
            T->prop = pi;
            G.p[pi].flags |= PF_HELD;
            if (G.p[pi].type == P_EYE || G.p[pi].type == P_MOUTH) cue_cancel(face_all_back);
        } else if (chomp_hit(x, y, 5)) {
            T->target = TGT_CHOMP;
            /* the fourth quick tap: he bites your finger and hangs on */
            if (T->ladder >= 3 && G.t - T->tap_ladder_t < 2.0f && c->swell <= 0.05f && G.game == GAME_NONE) {
                c->bitten = 1;
                T->ladder = 0;
                set_mouth(MOUTH_BITE, 1e9f);
                plat_sfx(SFX_BITE);
                say_line(L_BITE);
                hint("LIFT FINGER OR JIGGLE", 4);
            }
        } else if (G.s.plant && dist(x, y, px, py) < 9) {
            T->target = TGT_PLANT;
        } else {
            T->target = TGT_GLASS;
        }
        return;
    }
    if (!T->down) return;
    float dtt = fmaxf(0.005f, G.t - T->last_t);
    float dx = e->x - T->x, dy = e->y - T->y;
    if (e->type == EV_TOUCH_MOVE) {
        float ivx = dx / dtt, ivy = dy / dtt;
        T->vx = T->vx * 0.5f + ivx * 0.5f;
        T->vy = T->vy * 0.5f + ivy * 0.5f;
        float step = hypotf(dx, dy);
        T->path += step;
        if (dist(e->x, e->y, T->x0, T->y0) > 5) T->moved = true;
        /* direction reversals (scribble, rub) */
        int sx = dx > 1.5f ? 1 : dx < -1.5f ? -1 : 0, sy = dy > 1.5f ? 1 : dy < -1.5f ? -1 : 0;
        if ((sx && T->dirx && sx != T->dirx) || (sy && T->diry && sy != T->diry)) {
            /* quick reversals are a scribble (tickle, wipe); slow ones are strokes */
            T->rev = G.t - T->rev_t < 0.3f ? T->rev + 1 : 1;
            T->rev_t = G.t;
            if (T->rev >= 2) T->stroke_acc = 0;
        }
        if (sx) T->dirx = sx;
        if (sy) T->diry = sy;
        T->x = e->x;
        T->y = e->y;
        T->last_t = G.t;
        float speed = hypotf(T->vx, T->vy);
        /* a swipe in from the rim opens the panel, whatever it started on */
        if (!T->panel_swipe && T->target != TGT_PANEL && T->target != TGT_PROP && T->target != TGT_SOUND &&
            G.game == GAME_NONE &&
            G.t - T->t0 < 0.8f && c->bitten <= 0) {
            float r0 = dist(T->x0, T->y0, LC, LC);
            if (r0 > 56) {
                float nx = (T->x0 - LC) / r0, ny = (T->y0 - LC) / r0;
                float mx = e->x - T->x0, my = e->y - T->y0;
                float inward = -(mx * nx + my * ny), side = fabsf(mx * ny - my * nx);
                if (inward > 14 && inward > 2 * side) {
                    T->panel_swipe = true;
                    T->target = TGT_NONE;
                    c->stretch = 0;
                    G.panel = PANEL_MAIN;
                    G.panel_until = G.t + 6;
                    plat_sfx(SFX_BLIP);
                    return;
                }
            }
        }
        switch (T->target) {
        case TGT_PROP:
            if (T->prop >= 0 && G.p[T->prop].alive) {
                G.p[T->prop].x = x;
                G.p[T->prop].y = y;
                G.p[T->prop].vx = T->vx * 0.6f;
                G.p[T->prop].vy = T->vy * 0.6f;
            }
            break;
        case TGT_CHOMP:
            if (c->bitten > 0) break;
            if (T->held && T->moved) {   /* stretch like rubber; pull up near lid to peek outside */
                c->stretch = clampf(dist(x, y, c->x, c->y) / (c->R * 1.6f), 0, 0.5f);
                c->stretch_x = x - c->x;
                c->stretch_y = y - c->y;
                if (!G.peeked_lid && y < -42 && G.t - T->t0 > 0.6f && G.game == GAME_NONE) {
                    G.peeked_lid = true;
                    set_mood(MOOD_BULGE, 2.0f);
                    plat_sfx(SFX_BOING);
                    say_line(L_PEEK_OUT);
                    hint("LET GO TO SNAP BACK!", 3);
                }
                break;
            }
            /* swirl in a circle around Chomp: washing machine bath! (monotonic angular direction only) */
            if (dist(x, y, c->x, c->y) > 5) {
                float ang = atan2f(y - c->y, x - c->x);
                if (G.swirl_has_prev) {
                    float da = remainderf(ang - G.swirl_prev, 2 * PI_F);
                    if (fabsf(da) > 0.02f && fabsf(da) < 1.1f) {
                        if (G.swirl_ang * da < 0) G.swirl_ang = 0;
                        G.swirl_ang += da;
                    }
                }
                G.swirl_prev = ang;
                G.swirl_has_prev = true;
                if (fabsf(G.swirl_ang) > 1.8f) T->rev = 0;   /* clearly circling, not scribbling */
                if (fabsf(G.swirl_ang) >= 5.2f) {
                    float dir = G.swirl_ang > 0 ? 1.0f : -1.0f;
                    G.swirl_ang = 0;
                    T->stroke_acc = 0;
                    T->rev = 0;
                    c->dizzy = 0.7f;
                    c->th_v += dir * 18;
                    for (int k = 0; k < 4; k++)
                        prop_add(P_SPARK, 0, c->x + frand() * 20 - 10, c->y + frand() * 20 - 10, 0, -12, 0, 0.9f);
                    plat_sfx(SFX_WHOOSH);
                    wipe_at(c->x, c->y);
                    touched_need(1, 8);
                    say_line(L_SWIRL);
                    hint("SPIN CYCLE CLEAN!", 4);
                    break;
                }
            }
            if (T->rev >= 3 && G.t - T->rev_t < 0.3f) {   /* tickle (and wipe whatever is beside him) */
                T->rev = 0;
                G.swirl_ang = 0;
                wipe_at(x, y);
                tickle_chomp();
            } else if (speed < 260 && T->rev < 2) {
                T->stroke_acc += step;
                if (T->stroke_acc > 26) { T->stroke_acc = 0; stroke_chomp(); }
            }
            break;
        case TGT_GLASS: {
            if (T->rev >= 3) {
                T->wiping = true;
                wipe_at(x, y);
                /* scribbling across Chomp even when starting on empty glass still tickles him */
                if (chomp_hit(x, y, 8) && prop_count(P_PLOP) == 0) {
                    T->rev = 0;
                    tickle_chomp();
                }
            }
            if (!T->wiping && !T->held) extras_stalk(x, y, speed, T->path);
            if (c->lean > 0) { c->lean_x = x; c->lean_y = y; }
            break;
        }
        default:
            break;
        }
        return;
    }
    /* touch up */
    T->down = false;
    float dur = G.t - T->t0, speed = hypotf(T->vx, T->vy);
    bool quick = dur < 0.3f && !T->moved;
    bool fling = speed > 200 && dur < 0.7f && T->moved;
    c->lean = 0;
    if (c->stretch > 0) { c->sq_v -= c->stretch * 12; c->stretch = 0; plat_sfx(SFX_BOOP); }
    switch (T->target) {
    case TGT_SOUND:
        if (quick && egg_sound_hit(e->x, e->y)) {
            G.panel = PANEL_SOUND;
            G.panel_until = G.t + 10;
        }
        break;
    case TGT_PANEL: {
        int item;
        if (quick && panel_hit(x, y, &item)) panel_choose(item);
        break;
    }
    case TGT_PROP: {
        int pi = T->prop;
        if (pi < 0 || !G.p[pi].alive) break;
        prop_t *p = &G.p[pi];
        p->flags &= ~PF_HELD;
        if (p->type == P_HAT && G.trial && fling) { prop_kill(pi); trial_answer(false); break; }
        if ((p->type == P_EYE || p->type == P_MOUTH)) {
            if (quick) {   /* a tapped piece hops back onto him somewhere random */
                face_attach_random(pi);
            } else if (chomp_hit(p->x, p->y, 0)) {
                face_attach(pi, p->x - c->x, p->y - c->y);
            } else {
                p->vx = fling ? T->vx * 0.5f : 0;
                p->vy = fling ? T->vy * 0.5f : 0;
                cue_cancel(face_all_back);
                cue(30, face_all_back, 0);
            }
            break;
        }
        if (p->type == P_FOOD && p->sub == F_PANCAKE && (p->flags & PF_STICK) && fling) {
            toss_pancake(pi);
            break;
        }
        if (fling) { p->vx = T->vx * 0.5f; p->vy = T->vy * 0.5f; }
        else { p->vx = p->vy = 0; }
        break;
    }
    case TGT_CHOMP:
        if (c->bitten > 0) {   /* lift your finger and he drops */
            c->bitten = 0;
            c->mouth = MOUTH_AUTO;
            if (irand(2) == 0) say_line(L_BITE_DROP);
            break;
        }
        if (G.trial && fling && G.s.hat != HAT_NONE) { trial_answer(false); break; }
        if (fling && G.game == GAME_NONE) {   /* flick: pinball, splat, slide */
            c->vx = clampf(T->vx * 1.1f, -560, 560);
            c->vy = clampf(T->vy * 1.1f, -560, 560);
            c->pinball = 2.0f;
            G.pinball_hits = 0;
            plat_sfx(SFX_WHOOSH);
            G.ses.flicks++;
            say_hot(L_FLICK);
            wish_check(WISH_FLICK);
            break;
        }
        if (quick) {
            if (minigame_event(&(game_ev_t){.type = EV_TOUCH_UP, .a = 1, .x = e->x, .y = e->y})) break;
            tap_chomp();
        }
        break;
    case TGT_GLASS:
        if (quick) {
            if (minigame_event(&(game_ev_t){.type = EV_TOUCH_UP, .a = 0, .x = e->x, .y = e->y})) break;
            if (extras_antic_react(2, x, y)) break;
            if (G.t - T->last_tap_t < 0.4f && dist(e->x, e->y, T->last_tap_x, T->last_tap_y) < 14) {
                plat_sfx(SFX_KNOCK);
                G.knock_run = (G.t - G.knock_run_t < 6.0f) ? G.knock_run + 1 : 1;
                G.knock_run_t = G.t;
                if (G.knock_run == 1) {
                    say_hot(L_KNOCK);
                    set_mood(MOOD_SCARED, 0.8f);
                } else if (G.knock_run == 2) {
                    c->glass = 3.0f;
                    set_mood(MOOD_ANGRY, 2.0f);
                    say_line(L_KNOCK2);
                    hint("KNOCK ONE MORE TIME?", 3);
                } else {
                    G.knock_run = 0;
                    spawn_crumbs(2, x, y);
                    set_mouth(MOUTH_HUGE, 0.5f);
                    say_line(L_KNOCK3);
                }
                T->last_tap_t = 0;
            } else {
                /* rhythmic glass drumbeat: 3+ taps 0.2..0.85s apart */
                if (G.t - G.drum_t > 0.18f && G.t - G.drum_t < 0.85f) {
                    G.drum_taps++;
                    if (G.drum_taps >= 3) {
                        plat_sfx(SFX_DRUM);
                        chomp_hop(0.45f);
                        c->dance = 1.5f;
                        prop_add(P_NOTE, G.drum_taps % 3, c->x + frand() * 14 - 7, c->y - c->R, frand() * 10 - 5, -12, 0,
                                 1.4f);
                        if (G.drum_taps == 3 || G.drum_taps % 4 == 0) {
                            touched_need(1, 5);
                            say_line(L_DRUM);
                            hint("KEEP TAPPING A BEAT!", 3);
                        }
                    }
                } else {
                    G.drum_taps = 1;
                }
                G.drum_t = G.t;
                c->look_x = x;
                c->look_y = y;
                c->gx_t = clampf((x - c->x) / 30, -1, 1);
                c->gy_t = clampf((y - c->y) / 30, -1, 1);
                c->gaze_at = G.t + 2;
                T->last_tap_t = G.t;
                T->last_tap_x = e->x;
                T->last_tap_y = e->y;
            }
        }
        break;
    case TGT_PLANT:
        if (quick) pick_plant();
        break;
    default:
        break;
    }
    T->target = TGT_NONE;
}

/* holds are detected over time, not from a single event */
static void touch_tick(float dt)
{
    __typeof__(G.touch) *T = &G.touch;
    chomp_t *c = &G.c;
    if (!T->down) return;
    G.last_input = G.t;
    G.handled_at = G.t;
    if (T->moved || T->held || G.t - T->t0 < 0.4f) return;
    T->held = true;
    if (T->target == TGT_CHOMP && c->bitten <= 0) {   /* squeaky toy */
        plat_sfx(SFX_SQUEAK);
        set_mood(MOOD_BULGE, 0.8f);
        if (irand(4) == 0) say_line(L_SQUEAK);
    } else if (T->target == TGT_GLASS) {   /* he comes over, sniffs, leans on your finger */
        c->lean = 1;
        c->lean_x = T->x - LC;
        c->lean_y = T->y - LC;
        plat_sfx(SFX_SNIFF);
        G.s.bond = (uint8_t)gfx_mini(G.s.bond + 1, 100);
        say_hot(L_SNIFF);
    }
    (void)dt;
}

/* ------------------------------------------------------------------ the panel (section 9) */

/* layout: a strip across the top or bottom half, opposite Chomp */
static float panel_y(void) { return G.c.y > 0 ? -36 : 30; }

/* the help: a card of pages; a tap turns the page, Chomp reads each one */
static void help_say(void)
{
    plat_hush();
    if (G.pr != PR_PLAYING || G.listening) return;
    plat_log("help page %d/%d", G.help_page + 1, help_count());
    G.last_line_t = G.t;
    plat_say(help_page(G.help_page)->say, voice_now());
}

static void help_open(void)
{
    G.panel = PANEL_HELP;
    G.help_page = 0;
    G.panel_until = G.t + 120;
    G.lights_off = false;   /* the card is not drawn in the dark */
    captions_set(0, "");
    captions_set(1, "");
    help_say();
}

static void help_close(void)
{
    if (G.panel != PANEL_HELP) return;
    G.panel = PANEL_CLOSED;
    G.help_page = 0;
}

static void help_next(void)
{
    if (++G.help_page >= help_count()) { help_close(); return; }   /* he finishes his last line */
    G.panel_until = G.t + 120;
    help_say();
}

static bool panel_hit(float x, float y, int *item)
{
    float py = panel_y();
    if (G.panel == PANEL_BOOK || G.panel == PANEL_HELP) { *item = 99; return true; }
    if (G.panel == PANEL_SOUND) {
        float ly = py < LC ? py + 15.0f : py - 34.0f;
        if (fabsf(x) <= 38.0f && y >= ly - 2.0f && y <= ly + 16.0f) { *item = 3; return true; }
    }
    if (fabsf(y - py) > 12 || fabsf(x) > 62) return false;
    int n = G.panel == PANEL_SOUND ? 3 : G.panel == PANEL_FOOD ? 4 : 6;
    float w = 124.0f / n;
    int k = (int)((x + 62) / w);
    *item = k < 0 ? 0 : k >= n ? n - 1 : k;
    return true;
}

static void panel_choose(int item)
{
    G.panel_until = G.t + 6;
    if (G.panel == PANEL_SOUND) {
        if (item == 3) {
            save_now("library");
            plat_sfx(SFX_BLIP);
            plat_open_library();
            return;
        }
        set_volume_mode(item);
        if (item) plat_sfx(SFX_BLIP);
        return;
    }
    plat_sfx(SFX_BLIP);
    switch (G.panel) {
    case PANEL_MAIN:
        switch (item) {
        case 0: G.panel = PANEL_FOOD; break;
        case 1: G.panel = PANEL_CLOSED; minigame_start(GAME_NONE); break;
        case 2: G.panel = PANEL_SOUND; break;
        case 3: G.panel = PANEL_BOOK; G.book_page = 0; G.panel_until = G.t + 15; break;
        case 4:
            if (!G.party) {
                G.party_backup = G.s;
                G.party = true;
                G.panel = PANEL_CLOSED;
                say_line(L_PARTY_ON);
                hint("TAP PARTY HAT TO END", 6);
                plat_sfx(SFX_TADA);
            } else {
                party_end();
            }
            break;
        case 5: help_open(); break;
        }
        break;
    case PANEL_FOOD:
        if (item == 0) serve(-1);
        else if (G.party) {
            /* party pantry: one of each food already discovered, cycling */
            int pick = -1, seen = 0;
            for (int f = F_SODA; f < F_COUNT; f++) {
                if ((G.s.foods_found >> f) & 1) { if (++seen == item) { pick = f; break; } }
            }
            if (pick < 0) pick = F_SODA + irand(F_COUNT - 2);
            G.s.pantry[0] = (uint8_t)pick;
            serve(0);
        } else if (G.s.pantry[item - 1] != F_NONE) {
            serve(item - 1);
        }
        break;
    case PANEL_BOOK:   /* a tap turns to the hoard, a second one closes it */
        if (G.book_page == 0) { G.book_page = 1; G.panel_until = G.t + 15; }
        else G.panel = PANEL_CLOSED;
        break;
    case PANEL_HELP:
        help_next();
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------ speech (section 7, voice) */

static void parrot(void)
{
    plat_parrot();
    G.parrot_pending = false;
}

static void speech_event(const game_ev_t *e)
{
    int intent;
    char heard[64], reply[200];
    int ms;
    float peak, prob;
    plat_lock();
    intent = s_speech.intent;
    prob = s_speech.prob;
    snprintf(heard, sizeof(heard), "%s", s_speech.heard);
    snprintf(reply, sizeof(reply), "%s", s_speech.reply);
    ms = s_speech.ms;
    peak = s_speech.peak;
    plat_unlock();
    G.thinking = false;
    G.last_speech = G.t;
    handled();
    if (G.pr == PR_EGG) {   /* any input cracks the egg */
        game_post_simple(EV_BOOT_TAP, 0, 0);
        return;
    }
    if (G.pr == PR_ASLEEP) return;
    if (G.oracle) {   /* hold BOOT, ask anything, shake while holding */
        G.oracle = false;
        captions_set(0, "?");
        say_line(L_ORACLE);
        return;
    }
    if (peak > -4.0f && intent < 0) {   /* shouting: wide mouth, then "Loud." */
        set_mouth(MOUTH_WIDE, 1.0f);
        say_line(L_LOUD);
        return;
    }
    if (ms > 2600 && intent < 0) {
        parrot();
        captions_set(0, "...");
        cue(ms / 2000.0f + 0.4f, say_cb, L_TOO_MANY);
        return;
    }
    if (minigame_event(e)) return;
    int id = intent_id(intent);
    if (intent >= 0) {
        char h[72];
        snprintf(h, sizeof(h), "HEARD: %s?", heard);
        captions_set(0, h);
    }
    if (id == -1) {   /* not understood: your own voice comes back an octave up */
        captions_set(0, "?");
        parrot();
        if (G.s.stage >= STAGE_KID) cue(ms / 2000.0f + 0.3f, say_cb, L_NOT_FOOD);
        return;
    }
    bool ctrl_cmd = (id == I_QUIETER || id == I_LOUDER || id == I_BRIGHTER || id == I_DIMMER || id == I_HELP);
    if (G.s.stage == STAGE_CHOMPLET && !ctrl_cmd && irand(2) == 0) {   /* the baby mostly parrots */
        parrot();
        return;
    }
    switch (id) {
    case I_FEED: feed_dots_now(); return;
    case I_HUNGRY: say_line(G.s.tummy < 50 ? L_HUNGRY_YES : L_HUNGRY_NO); return;
    case I_HOW_ARE_YOU:
        if (G.c.fire > 0) { say_line(L_CHILI); hint("BLOW OR JIGGLE COOL!", 6); }
        else if (G.c.freeze > 0) { say_line(L_ICE); hint("STROKE ME WARM!", 6); }
        else if (G.c.queasy > 0 || prop_count(P_PLOP) > 0) { say_line(L_TUMMYACHE); hint("RUB MESS OR TIP OUT", 6); }
        else if (has_broccoli()) { say_line(L_BROC_NO); hint("TICKLE ME! OR TIP OUT", 6); }
        else {
            say_line(G.s.tummy < ASK_BELOW ? L_HOW_HUNGRY : G.s.zip < 15 ? L_HOW_TIRED :
                     G.s.fun < ASK_BELOW ? L_HOW_BORED : L_HOW_FINE);
            if (G.s.wish) wish_clue(false);
        }
        return;
    case I_AGE: {
        char b[48];
        snprintf(b, sizeof(b), "%s naps old. Very old.", num_word(G.s.naps));
        b[0] = (char)(b[0] - (b[0] >= 'a' && b[0] <= 'z' ? 32 : 0));
        if (G.s.naps == 0) snprintf(b, sizeof(b), "Zero naps. Brand new.");
        if (G.s.naps == 1) snprintf(b, sizeof(b), "One nap old. Very old.");
        say(b);
        return;
    }
    case I_TIME: say_line(L_TIME); return;
    case I_SLEEP:
        say_line(G.s.zip < ASK_BELOW ? L_GOODNIGHT : L_NOT_SLEEPY);   /* "Not sleepy." Out like a light anyway */
        cue(1.8f, tuck_cb, 1);
        return;
    case I_WAKE: say_line(L_WAKE); return;
    case I_GAME: minigame_start(GAME_NONE); return;
    case I_YES:
        if (G.trial) { trial_answer(true); return; }
        if (G.prank_until > G.t) { prank_laugh(); return; }
        say_line(L_YES_ANSWER);
        return;
    case I_NO:
        if (G.trial) { trial_answer(false); return; }
        if (G.prank_until > G.t) { prank_timeout(); return; }
        if (G.name_until > G.t) {
            char b[48];
            G.s.name_idx = (uint8_t)((G.s.name_idx + 1 + irand(word_name_count() - 1)) % word_name_count());
            snprintf(b, sizeof(b), "No. You are %s.", word_name(G.s.name_idx));
            say(b);
            G.name_until = 0;
            return;
        }
        say_line(L_NO_ANSWER);
        return;
    case I_THANKS:
    case I_WELL_DONE:
        if (G.praise_until > G.t) { praise(); return; }
        say_line(id == I_THANKS ? L_THANKS : L_PRAISE);
        return;
    case I_SORRY: set_mood(MOOD_HAPPY, 2); say(irand(2) ? "Forgiven. Snack?" : "Fine. Forgiven."); return;
    case I_LOVE:
        G.s.bond = (uint8_t)gfx_mini(G.s.bond + 2, 100);
        set_mood(MOOD_LOVE, 3);
        prop_add(P_HEART, 0, G.c.x, G.c.y - G.c.R, 0, 0, 0, 2.5f);
        say_line(L_LOVE);
        return;
    case I_JOKE:
        G.mouth_open_until = G.t + 5.0f;   /* laughing at a joke opens his mouth for broccoli too */
        G.c.laugh = 1.6f;
        break;
    case I_SCARE:
        set_mood(MOOD_SCARED, 2);
        chomp_hop(1.2f);
        G.c.shiver = 1;
        if (G.vis.kind == VIS_GHOST) extras_event(&(game_ev_t){.type = EV_BLOW});
        else say_line(L_SCARED);
        return;
    case I_SAD: set_mood(MOOD_SAD, 3); spawn_crumbs(1, G.c.x + 10, G.c.y); say_line(L_CHEER_UP); return;
    case I_HELLO: {
        char b[48];
        snprintf(b, sizeof(b), "Hello %s.", word_name(G.s.name_idx));
        say(G.s.stage >= STAGE_KID ? b : line_pick(L_HELLO));
        G.name_until = G.t + 12;
        return;
    }
    case I_BYE: G.c.glass = 3; say_line(L_BYE); return;
    case I_QUIETER: set_volume_mode(1); say_line(L_HUSH); return;
    case I_LOUDER: set_volume_mode(2); say_line(L_LOUDER); return;
    case I_HELP:   /* "help": the help pages (in a game, a quick hint instead) */
        if (G.game == GAME_NONE && G.pr == PR_PLAYING) { help_open(); return; }
        say_line(L_HELP);
        hint("SNACK. GAME. GOOD NIGHT.", 6);
        return;
    case I_BRIGHTER: s_bright_pref = fminf(1.1f, s_bright_pref + 0.3f); G.lights_off = false; break;
    case I_DIMMER: s_bright_pref = fmaxf(0.3f, s_bright_pref - 0.3f); break;
    case I_REPEAT: say_line(L_REPEAT); return;
    /* tricks: an unsure recognition does a different trick, on purpose */
    case I_SPIN: case I_ROLL: case I_BOW: case I_SING: case I_FACE: {
        int trick = id;
        if (prob < 0.5f) trick = I_SPIN + irand(5);
        switch (trick) {
        case I_SPIN: G.c.zoom = 1.6f; say_line(L_TRICK_SPIN); break;
        case I_ROLL: G.c.face = FACE_BOTTOM; cue(1.2f, face_front_cb, 0); say_line(L_TRICK_ROLL); break;
        case I_BOW: G.c.bow = 2.0f; plat_sfx(SFX_THUD); say_line(L_TRICK_BOW); break;
        case I_SING:
            plat_sfx(SFX_TUNE);
            G.c.dance = 2.5f;
            for (int i = 0; i < 4; i++)
                prop_add(P_NOTE, i, G.c.x + (i - 1.5f) * 8, G.c.y - G.c.R, (i - 1.5f) * 6, -12, 0, 1.6f + i * 0.2f);
            say_after(0.9f, L_TRICK_SING);
            break;
        case I_FACE: face_loosen(); break;
        }
        return;
    }
    default: break;
    }
    /* everything else: the dialog script's reply (jokes, quiz, ...) */
    if (reply[0]) say(reply);
    (void)heard;
}

/* ------------------------------------------------------------------ the first session (section 6) */

static void egg_hit(void)
{
    if (G.s.stage != STAGE_EGG) return;
    G.hatch_hits++;
    G.egg_wobble = 0.6f;
    plat_sfx(SFX_CRACK);
    if (G.hatch_hits < 3) return;
    /* hatch */
    G.s.stage = STAGE_CHOMPLET;
    G.c.R = 6;
    G.c.R_target = stage_radius();
    plat_sfx(SFX_HATCH);
    for (int i = 0; i < 2; i++)
        prop_add(P_SHELL, i, G.c.x + (i ? 4 : -4), G.c.y, i ? 70 : -70, -60, PF_GRAV | PF_RIM | PF_BOUNCE, 6);
    /* the caption letters drop into the jar one by one: breakfast */
    int k = 0;
    for (int i = 0; i < MAXP; i++) {
        prop_t *p = &G.p[i];
        if (!p->alive || p->type != P_LETTER) continue;
        p->a = 0.8f + 0.45f * k++;
        p->age = 0;
    }
    enter(PR_PLAYING);
    G.handled_at = G.t;
    G.script = 1;
    G.script_t = G.t;
    G.first_nap = true;
    needs_sync_in();
    save_now("hatched");
}

/* eat the caption letter by letter, then later the hints */
static void script_tick(void)
{
    if (G.script <= 0) return;
    float e = G.t - G.script_t;
    if (G.script == 1) {
        /* he eats the fallen letters (props_physics); any left after 8 s blow away */
        if (prop_count(P_LETTER) && e < 10) return;
        prop_kill_type(P_LETTER);
        say_line(L_HATCH);
        G.script = 2;
        G.script_t = G.t;
        return;
    }
    if (G.script == 2 && e > 12) {
        hint("HOLD BOOT. TALK.", 10);
        G.script = 3;
    }
    if (G.script == 3 && e > 165 && G.game == GAME_NONE && G.pr == PR_PLAYING) {
        say("Game.");
        cue(1.2f, game_cb, GAME_SAYS);
        G.script = 4;
    }
    if (G.script == 4 && (G.s.flags & FLAG_FIRST_DONE)) G.script = 0;
}

/* ------------------------------------------------------------------ events */

static void button_tap(void)
{
    chomp_t *c = &G.c;
    if (G.pr == PR_EGG) { egg_hit(); return; }
    if (G.pr == PR_ASLEEP || G.pr == PR_DOZING) { handled(); wake_up(false, false, "BOOT"); return; }
    handled();
    if (G.panel == PANEL_HELP) { plat_sfx(SFX_BLIP); help_next(); return; }   /* BOOT turns the page too */
    if (minigame_event(&(game_ev_t){.type = EV_BOOT_TAP})) return;
    if (extras_antic_react(0, c->x, c->y)) return;
    if (G.popcorn_until > G.t) { pop_kernels(); return; }
    if (G.pending_food >= 0 && G.p[G.pending_food].alive && G.p[G.pending_food].sub == F_PANCAKE &&
        (G.p[G.pending_food].flags & PF_STICK)) {
        toss_pancake(G.pending_food);
        return;
    }
    if (c->gum > 0 && c->floaty <= 0) {   /* pump the bubble */
        c->gum = fminf(1, c->gum + 0.2f);
        plat_sfx(SFX_PUMP);
        if (c->gum >= 1) { c->floaty = 8; say_line(L_GUM); hint("TAP ME TO POP!", 6); }
        return;
    }
    if (G.dnp) {   /* "Do not press the button." */
        G.dnp_count++;
        plat_sfx(SFX_BOOP);
        if (G.dnp_count == 3) say_line(L_DNP_STOP);
        if (G.dnp_count == 6) c->swell = 0.5f, set_mood(MOOD_ANGRY, 3);
        if (G.dnp_count == 9) c->shiver = 1.2f;
        if (G.dnp_count >= 10) {
            G.dnp = false;
            c->swell = 0;
            c->shiver = 0;
            c->zoom = 2.5f;
            plat_sfx(SFX_POP);
            cue(2.2f, say_cb, L_DNP_TOLD);
        }
        return;
    }
    /* a boop from below; quick ones in a row go higher, and the sixth hits the top of the jar */
    G.s.boops++;
    G.ses.boops++;
    if (extras_boop()) return;
    chomp_hop(1.0f + 0.15f * (float)(G.combo > 1 ? G.combo - 1 : 0));
    plat_sfx(SFX_BOOP);
    extras_milestones();
}

static void lights_toggle(void)
{
    G.lights_off = !G.lights_off;
    if (!G.lights_off) G.peekaboo_t = G.t - G.lights_off_t;   /* how long it was dark */
    G.lights_off_t = G.t;
    if (G.lights_off) {
        if (G.prank_until > G.t) { prank_timeout(); return; }
        wish_check(WISH_DARK);
        extras_lights(true);
        say_hot(L_LIGHT_OFF);
    } else {
        set_mood(MOOD_SHUT, 0.7f);
        if (extras_lights(false)) return;
        say_hot(L_LIGHT_ON);
    }
}

static void handle_event(const game_ev_t *e)
{
    chomp_t *c = &G.c;
    switch (e->type) {
    case EV_TOUCH_DOWN:
        if (G.pr == PR_EGG && G.panel == PANEL_CLOSED && !egg_sound_hit(e->x, e->y)) { egg_hit(); return; }
        if (minigame_event(e)) { handled(); G.touch.down = false; return; }
        touch_event(e);
        return;
    case EV_TOUCH_MOVE:
    case EV_TOUCH_UP:
        if (G.game != GAME_NONE && e->type == EV_TOUCH_MOVE && minigame_event(e)) return;
        touch_event(e);
        return;
    case EV_BOOT_TAP: button_tap(); return;
    case EV_LISTEN_START:
        if (G.pr == PR_EGG) { egg_hit(); return; }
        handled();
        if (G.pr == PR_ASLEEP) wake_up(false, true, "talk");   /* you want an answer: always wakes */
        help_close();   /* trying a phrase from the help: he answers it */
        G.listening = true;
        G.listen_t = G.t;
        G.listen_shakes = 0;
        G.oracle = false;
        captions_set(0, "");
        captions_set(1, "");
        return;
    case EV_LISTEN_END:
        G.listening = false;
        G.thinking = e->a != 0;
        G.think_until = G.t + 2.5f;
        if (!e->a) {   /* held in silence: rotate helpful things you could say or do */
            static const char *const V_TIPS[] = {
                "SAY: HAVE A SNACK", "SAY: TELL ME A JOKE", "SAY: PLAY A GAME",
                "SAY: SING A SONG", "SAY: GOOD NIGHT", "SAY: HELP",
            };
            hint(V_TIPS[G.tip_idx++ % 6], 5);
        }
        return;
    case EV_SPEECH: speech_event(e); return;
    case EV_PWR_TAP:
        if (G.pr == PR_EGG) { egg_hit(); return; }
        if (G.pr == PR_ASLEEP) { handled(); wake_up(false, false, "PWR"); return; }
        handled();
        if (G.panel == PANEL_HELP) { help_close(); plat_hush(); return; }   /* PWR leaves the help */
        if (minigame_event(e)) return;
        lights_toggle();
        return;
    case EV_PWR_HOLD:
        if (G.pr == PR_PLAYING) say_line(L_GOING_DARK);
        save_now("power button");
        plat_open_library();
        return;
    case EV_HANDLED:
        if (G.pr == PR_EGG) { egg_hit(); return; }
        if (G.pr == PR_ASLEEP) {
            if (G.t - G.asleep_since > 60 && G.peek_until < G.t) { handled(); wake_up(false, false, "picked up"); }
            return;
        }
        handled();
        return;
    case EV_JIGGLE:
        if (G.pr == PR_EGG) { egg_hit(); return; }
        if (!awake()) return;
        handled();
        if (minigame_event(e)) return;
        if (extras_event(e)) return;
        if (c->bitten > 0) { c->bitten = 0; c->mouth = MOUTH_AUTO; return; }
        if (c->swell > 0.05f) { tap_chomp(); return; }
        if (G.popcorn_until > G.t) { pop_kernels(); return; }
        if (c->fire > 0) { c->cool += 0.35f; if (c->cool >= 1) { c->fire = 0; say_line(L_COOLED); } return; }
        if (G.pending_food >= 0 && G.p[G.pending_food].alive && G.p[G.pending_food].sub == F_PANCAKE) {
            toss_pancake(G.pending_food);
            return;
        }
        if (G.dust_trial || G.s.dust) { wipe_at(c->x, c->y); return; }
        face_loosen();
        return;
    case EV_SHAKE_START:
        if (G.pr == PR_EGG) { egg_hit(); return; }
        if (G.listening) { G.listen_shakes++; G.oracle = true; return; }
        if (G.pr == PR_ASLEEP) { G.shook_asleep = true; return; }
        if (!awake()) return;
        handled();
        if (minigame_event(e)) return;
        /* snow globe: everything loose flies */
        for (int i = 0; i < MAXP; i++) {
            prop_t *p = &G.p[i];
            if (p->alive && (p->flags & (PF_GRAV | PF_STICK)) && !(p->flags & PF_HELD)) {
                p->vx += frand() * 160 - 80;
                p->vy += frand() * 160 - 80;
            }
        }
        return;
    case EV_SHAKE_END:
        if (!awake() || G.pr == PR_EGG) return;
        if (minigame_event(e)) return;
        if (e->a < 2) extras_event(e);
        G.ses.shakes++;
        if (e->a >= 2 || G.c.mouth == MOUTH_CHEW) {   /* too hard: the dullest response in the game */
            c->clamp = 3;
            set_mood(MOOD_SHUT, 3);
            G.s.bond = (uint8_t)gfx_maxi(0, G.s.bond - 2);
            return;
        }
        c->dizzy = 1;
        if (G.pr == PR_PLAYING && !plat_talking()) {
            static const char *const C[] = {"One. Two. Five. Lots.", "One. Seven. Many.", "Two. Nine. A lot."};
            say(C[irand(3)]);
        }
        return;
    case EV_DROP:
        if (!awake()) return;
        c->clamp = 3;
        set_mood(MOOD_SHUT, 3);
        return;
    case EV_ROCK:
        if (G.pr == PR_EGG) return;
        if (!awake() || G.game != GAME_NONE) return;   /* a mini-game is never rocked away */
        handled();
        if ((G.s.zip < ASK_BELOW && e->a >= 4) || e->a >= 8) {
            if (G.s.zip == 0 && G.s.pips == 0 && !G.first_nap && !G.party && G.t - G.supper_said > 60) {
                G.supper_said = G.t;   /* supper first (rock again to insist) */
                say_line(L_SUPPER);
                return;
            }
            go_asleep(true, "rocked");
        } else if (e->a >= 2) {   /* his lids sink with each even sway */
            if (e->a >= 3) c->eye_open = fmaxf(0.3f, 1 - (e->a - 2) * 0.15f);
            hint("KEEP ROCKING FOR BED", 4);
            if (e->a == 3 && !plat_talking()) say_line(L_ROCK_SNUG);
        }
        return;
    case EV_FLIP:
        if (!awake() || G.s.stage < STAGE_CHOMPLET) return;
        handled();
        if (minigame_event(e)) return;
        wrong_side_toggle();
        return;
    case EV_SPIN:
        if (!awake() || G.s.stage < STAGE_CHOMPLET) return;
        handled();
        G.windup_segs = e->a;
        return;
    case EV_SPIN_END:
        if (!awake() || G.s.stage < STAGE_CHOMPLET) return;
        G.windup_segs = 0;
        if (e->a >= 2) {
            c->zoom = fminf(10, e->a * 0.8f);
            G.ses.windups++;
            plat_sfx(SFX_ZOOM);
            say_hot(L_ZOOMIES);
            wish_check(WISH_WIND);
            if (e->a > 14) face_loosen();   /* spun too fast: his face slid out to the rim */
        }
        return;
    case EV_BLOW:
        if (!awake()) return;
        if (extras_event(e)) return;
        if (extras_antic_react(3, 0, 0)) return;
        if (c->fire > 0) { c->cool += 0.5f; if (c->cool >= 1) { c->fire = 0; say_line(L_COOLED); } return; }
        if (G.s.dust) { wipe_at(c->x, c->y); return; }
        /* pinned to the far rim, face flattened, hat gone */
        c->vy -= 300;
        c->sq_v += 3;
        if (G.s.hat && G.s.hat != form_hat_of(G.s.form)) G.s.hat = HAT_NONE;
        return;
    case EV_CABLE:
        G.cable = e->a != 0;
        if (G.pr == PR_PLAYING) say_line(G.cable ? L_CABLE_IN : L_CABLE_OUT);
        return;
    case EV_SET: {
        int v = e->b;
        switch (e->a) {
        case SET_TUMMY: G.s.tummy = (uint8_t)clampf(v, 0, 100); s_tummy_f = G.s.tummy; break;
        case SET_FUN: G.s.fun = (uint8_t)clampf(v, 0, 100); s_fun_f = G.s.fun; break;
        case SET_ZIP: G.s.zip = (uint8_t)clampf(v, 0, 100); s_zip_f = G.s.zip; break;
        case SET_STAGE:
            if (G.pr == PR_EGG && v > 0) { G.hatch_hits = 2; egg_hit(); G.script = 0; prop_kill_type(P_LETTER); }
            if (v >= STAGE_KID) { G.first_nap = false; G.s.flags |= FLAG_FIRST_DONE; }   /* past the first session */
            set_stage((stage_t)clampf(v, 0, 4));
            break;
        case SET_NAPS: G.s.naps = (uint8_t)v; break;
        case SET_PIPS: G.s.pips = (uint8_t)v; break;
        case SET_BOND: G.s.bond = (uint8_t)v; break;
        case SET_MESS: if (v == 2) uhoh_start(); else uhoh_fail(); break;
        case SET_FOOD: give_prize((food_t)v); break;
        case SET_RESET: new_pet(); G.pr = PR_EGG; G.c.R = 6; G.c.R_target = 6; memset(G.p, 0, sizeof(G.p)); break;
        case SET_FORM: transform_to(v); break;
        case SET_WISH: G.s.wish = (uint8_t)v; break;
        case SET_DUST: G.s.dust = (uint8_t)v; break;
        case SET_PLANT: G.s.plant = (uint8_t)v; if (v) G.s.plant_at = (uint32_t)clock_now(); break;
        case SET_GAME: minigame_start((minigame_t)v); break;
        case SET_PRANK: start_prank(v); break;
        case SET_SAVE: save_now("console"); break;
        case SET_VISIT: extras_visit(v); break;
        case SET_ANTIC: extras_antic(v); break;
        case SET_TRINKET: extras_gift(v); break;
        }
        return;
    }
    case EV_SKIP: {
        float s = e->a;
        G.clock_skip += s;
        if (G.pr == PR_ASLEEP) { G.asleep_since -= s; G.next_peek -= 0; }
        else if (awake()) {
            /* fast-forward the needs as if that much time passed while playing */
            int n = (int)s;
            for (int i = 0; i < n; i++) drain(1.0f);
            G.handled_at -= s;
        }
        return;
    }
    default:
        return;
    }
}

/* ------------------------------------------------------------------ the frame */

uint8_t body_colour(void)
{
    chomp_t *c = &G.c;
    if (c->fire > 0 || c->on_head) return BODY_RED;
    if (c->freeze > 0) return BODY_BLUE;
    if (c->uhoh > 0) return BODY_PURPLE;
    if (c->queasy > 0) return BODY_GREEN;
    switch (G.s.form) {
    case FORM_GREMLIN: return BODY_LIME;
    case FORM_SOFTIE: return BODY_PINK;
    case FORM_DUST: return BODY_GREY;
    default: return BODY_YELLOW;
    }
}

static void timers_tick(float dt)
{
    chomp_t *c = &G.c;
    /* captions stay up while he talks, then 2.5 s more */
    if (s_cap_said) {
        if (plat_talking()) s_cap_clear = G.t + 2.5f;
        else if (G.t > s_cap_clear) { captions_set(1, ""); captions_set(0, ""); s_cap_said = false; }
    }
    if (c->mood_until < G.t && c->mood != MOOD_NEUTRAL && G.pr != PR_ASLEEP) c->mood = MOOD_NEUTRAL;
    if (G.pr != PR_ASLEEP && c->mood == MOOD_SLEEPY && c->mood_until > 1e8f) c->mood = MOOD_NEUTRAL;
    if (c->mouth_until < G.t && c->mouth != MOUTH_AUTO && c->bitten <= 0) c->mouth = MOUTH_AUTO;
    if (c->shiver > 0 && c->uhoh <= 0) c->shiver = fmaxf(0, c->shiver - dt * 1.5f);
    if (c->dizzy > 0) c->dizzy = fmaxf(0, c->dizzy - dt * 0.4f);
    if (G.m.shake > 0.5f) c->dizzy = fmaxf(c->dizzy, clampf((G.m.shake - 0.5f) / 0.6f, 0, 1));
    if (c->laugh > 0) { c->laugh -= dt; if (irand(8) == 0) chomp_hop(0.2f); }
    if (c->yawn > 0) c->yawn -= dt;
    if (c->bow > 0) c->bow -= dt;
    if (c->transform > 0) {
        c->transform -= dt;
        if (irand(3) == 0) prop_add(P_SPARK, 0, c->x + frand() * 2 * c->R - c->R, c->y + frand() * 2 * c->R - c->R,
                                    0, 0, 0, 0.5f);
    }
    if (c->freeze > 0) c->freeze -= dt;
    if (c->candy > 0) { c->candy -= dt; if (c->candy <= 0) { s_zip_f = fmaxf(0, s_zip_f - 30); needs_sync_out(); say_line(L_CANDY_CRASH); } }
    if (c->pucker > 0) c->pucker -= dt;
    if (c->queasy > 0 && prop_count(P_PLOP) == 0) c->queasy -= dt;
    if (c->floaty > 0) { c->floaty -= dt; if (c->floaty <= 0) { c->gum = 0; plat_sfx(SFX_POP); } }
    if (c->fire > 0) {
        c->fire -= dt;
        if (c->fire <= 0 && c->cool < 1) {   /* too slow: he runs laps, which slims him */
            c->zoom = 5;
            if (G.s.roundness) G.s.roundness--;
            say_line(L_LAPS);
        }
    }
    if (c->glass > 0) c->glass -= dt;
    if (c->hiccups > 0 && G.t > c->hic_at) {
        c->hiccups--;
        c->hic_at = G.t + 1.2f + frand();
        plat_sfx(SFX_HIC);
        chomp_hop(0.5f);
    }
    if (c->custom_face && c->custom_until > 0 && G.t > c->custom_until && G.ses.strokes == 0) c->custom_face = false;
    if (G.teen_back > 0) {
        G.teen_back -= dt;
        if (G.teen_back <= 0) say_line(L_TEEN_BACK);
    }
    if (G.pancake_air > 0 && G.pending_food >= 0 && G.p[G.pending_food].alive) {
        /* the pancake comes down: in his mouth (caught), on his head (a hat), or beside him (floor pancake) */
        prop_t *p = &G.p[G.pending_food];
        G.pancake_air -= dt;
        float ux, uy;
        face_up(&ux, &uy);
        float dx = p->x - c->x, dy = p->y - c->y, h = dx * ux + dy * uy, off = dx * -uy + dy * ux;
        float vup = p->vx * ux + p->vy * uy;
        bool flat = hypotf(G.m.gx, G.m.gy) < 0.3f;
        if (flat ? p->age > 0.6f : (p->age > 0.2f && vup < 0 && h < c->R + 4 && h > c->R * 0.2f && fabsf(off) < c->R)) {
            G.pancake_air = 0;
            G.hint_until = 0;
            prop_kill(G.pending_food);
            if (flat || fabsf(off) < c->R * 0.45f) {
                eat_food(F_PANCAKE, true);
            } else {
                G.s.hat = HAT_PANCAKE;
                touched_need(1, 35);
                plat_sfx(SFX_SPLAT);
                say_line(L_PANCAKE_MISS);
            }
        } else if (G.pancake_air <= 0 || (p->age > 0.2f && vup < 0 && h < c->R * 0.2f)) {
            G.pancake_air = 0;   /* missed him: a floor pancake, still good */
            p->flags = PF_GRAV | PF_EAT;
            p->a = 0;
            G.pending_food = -1;
        }
    }
    if (G.trial && G.t > G.trial_until) G.trial = false;   /* undecided: nothing changes */
    if (G.panel != PANEL_CLOSED && G.t > G.panel_until && !G.touch.down) G.panel = PANEL_CLOSED;
    if (G.thinking && G.t > G.think_until) G.thinking = false;
    /* lights off and still for ten seconds: tucked in */
    if (G.lights_off && G.pr == PR_PLAYING && G.t - G.lights_off_t > 10 && G.t - G.last_input > 10 &&
        G.timeout_until < G.t && G.game == GAME_NONE)
        go_asleep(true, "lights off, left still");
    /* "Do not press the button": now and then, once a session */
    if (G.pr == PR_PLAYING && !G.dnp && G.s.stage >= STAGE_KID && G.game == GAME_NONE && G.dnp_until == 0 &&
        G.t - G.pr_since > 60 && irand(20000) == 0) {
        G.dnp = true;
        G.dnp_count = 0;
        G.dnp_until = G.t + 60;
        say_line(L_DNP);
        hint("DO NOT TAP BOOT!", 6);
    }
    if (G.dnp && G.t > G.dnp_until) G.dnp = false;
    /* clap / sudden loud noise startle reflex (outside listening & staring contest) */
    {
        static float s_prev_mic;
        float lv = plat_mic_level();
        if (G.pr == PR_PLAYING && !G.listening && G.game == GAME_NONE && !G.party && G.panel == PANEL_CLOSED &&
            G.s.stage >= STAGE_CHOMPLET && G.t > G.startle_cool && !plat_talking() && lv > 0.76f && s_prev_mic < 0.40f) {
            G.startle_cool = G.t + 8.0f;
            G.startle_until = G.t + 6.0f;
            chomp_hop(1.2f);
            c->shiver = 0.8f;
            set_mood(MOOD_SCARED, 2.5f);
            plat_sfx(SFX_SQUEAK);
            say_line(L_CLAP_SCARE);
            hint("STROKE ME TO CALM!", 5);
        }
        s_prev_mic = lv;
    }
    /* the Shh wish: ten seconds of nobody touching anything while he is awake */
    if (G.s.wish == WISH_SHH && G.pr == PR_PLAYING && G.t - G.last_input > 10 && G.t - G.handled_at < PLAYING_S)
        wish_check(WISH_SHH);
    /* game proposal when bored is part of the ask (section 10) */
    if (G.cable_check < G.t) {
        G.cable_check = G.t + 2;
        bool cab = plat_on_cable();
        if (cab != G.cable) game_post_simple(EV_CABLE, cab, 0);
    }
}

void game_tick(float t, float dt, const game_motion_t *m)
{
    G.t = t;
    G.dt = dt = fminf(dt, 0.05f);
    if (m) G.m = *m;
    game_ev_t e;
    while (ev_pop(&e)) handle_event(&e);
    cue_run();
    touch_tick(dt);
    if (G.pr == PR_EGG) {
        if (G.egg_wobble > 0) G.egg_wobble -= dt;
        if (G.panel != PANEL_CLOSED && G.t > G.panel_until && !G.touch.down) G.panel = PANEL_CLOSED;
        return;
    }
    presence_tick(dt);
    motion_tick(dt);
    drain(dt);
    if (G.pr != PR_PAUSE) {
        chomp_physics(dt);
        props_physics(dt);
    }
    timers_tick(dt);
    if (G.pr != PR_PAUSE) extras_tick(dt);
    if (awake()) {
        ask_tick();
        mess_tick(dt);
        script_tick();
        minigame_tick(dt);
    }
    plant_tick();
    G.save_acc += dt;
    if (G.save_acc > 300 && awake()) { G.save_acc = 0; save_now("periodic"); }
    /* the gaze: googly while moving, otherwise looking around */
    chomp_t *c = &G.c;
    float sp = hypotf(c->vx, c->vy);
    if (sp > 50) {
        c->gx_t = clampf(c->vx / 150, -1, 1);
        c->gy_t = clampf(c->vy / 150, -1, 1);
    } else if (G.touch.down && G.touch.target == TGT_GLASS) {
        c->gx_t = clampf((G.touch.x - LC - c->x) / 30, -1, 1);
        c->gy_t = clampf((G.touch.y - LC - c->y) / 30, -1, 1);
    } else if (G.t > c->gaze_at) {
        c->gx_t = frand() * 2 - 1;
        c->gy_t = frand() * 1.4f - 0.7f;
        c->gaze_at = G.t + 1.5f + frand() * 2.5f;
    }
    float kg = 1 - powf(0.8f, dt * 30);
    c->gaze_x += (c->gx_t - c->gaze_x) * kg;
    c->gaze_y += (c->gy_t - c->gaze_y) * kg;
    /* blink */
    if (G.t > c->blink_at) {
        float p = (G.t - c->blink_at) / 0.16f;
        c->eye_open = p < 0.5f ? 1 - p * 1.8f : 0.1f + (p - 0.5f) * 1.8f;
        if (p >= 1) { c->eye_open = 1; c->blink_at = G.t + 2.5f + frand() * 3.5f; }
    }
}

int game_frame_ms(void)
{
    if (G.pr == PR_ASLEEP && G.peek_until < G.t && G.t - G.asleep_since > DIM_SLEEP_S) return 200;
    if (G.pr == PR_PAUSE) return 200;
    return 16;
}

static uint8_t brightness_raw(void)
{
    if (G.pr == PR_PAUSE) return 0;
    if (G.pr == PR_ASLEEP) {
        if (G.peek_until > G.t) return 50;
        return G.t - G.asleep_since > DIM_SLEEP_S ? 0 : 70;
    }
    if (G.pr == PR_POTTERING) return 140;
    return 230;
}

uint8_t game_brightness(void) { return (uint8_t)fminf(255, brightness_raw() * s_bright_pref); }

bool game_wants_listen(void) { return G.pr != PR_PAUSE; }

void game_status(char *buf, int n)
{
    static const char *const PR[] = {"egg", "playing", "pottering", "dozing", "asleep", "pause"};
    snprintf(buf, n,
             "%s stage %d form %d naps %d pips %d | tummy %d fun %d zip %d mess %d | bond %d manners %d round %d | "
             "wish %d plant %d dust %d pantry %d,%d,%d | game %d ask %d | sound %s | chomp (%.0f,%.0f) R %.0f face %d%s%s",
             PR[G.pr], G.s.stage, G.s.form, G.s.naps, G.s.pips, G.s.tummy, G.s.fun, G.s.zip, G.s.mess, G.s.bond,
             G.s.manners, G.s.roundness, G.s.wish, G.s.plant, G.s.dust, G.s.pantry[0] == F_NONE ? -1 : G.s.pantry[0],
             G.s.pantry[1] == F_NONE ? -1 : G.s.pantry[1], G.s.pantry[2] == F_NONE ? -1 : G.s.pantry[2], G.game, G.ask,
             G.volume_mode == 0 ? "off" : G.volume_mode == 1 ? "quiet" : "loud",
             G.c.x, G.c.y, G.c.R, G.c.face, G.lights_off ? " dark" : "", G.party ? " party" : "");
}

void game_init(void)
{
    memset(&G, 0, sizeof(G));
    G.pending_food = -1;
    G.prank = -1;
    G.touch.target = TGT_NONE;
    pet_save_t rec;
    size_t n = plat_load(&rec, sizeof(rec));
    bool ok = n == sizeof(rec) && rec.magic == PET_MAGIC && rec.version == PET_VERSION &&
              rec.crc == crc32((const uint8_t *)&rec, sizeof(rec) - 4);
    G.clock_base = plat_clock_s();
    if (ok) {
        G.s = rec;
        uint16_t decks[L_HOT_END_];
        memcpy(decks, G.s.decks, sizeof(decks));
        line_decks_load(decks, L_HOT_END_);
        /* how long was he alone? A power-off loses the stopwatch: treat it as a long gap. */
        uint32_t now = plat_clock_s(), gap;
        if (plat_cold_boot()) {
            gap = DUST_GAP_S + 1;
        } else if (now >= rec.clock) {
            gap = now - rec.clock;
        } else {   /* the saved clock is ahead (test skips): carry the difference on */
            gap = 0;
            G.clock_skip = (float)(rec.clock - now);
        }
        plat_log("restored pet #%lu: stage %d naps %d, away %lu s", (unsigned long)rec.seq, rec.stage, rec.naps,
                 (unsigned long)gap);
        if (plat_cold_boot()) {
            /* the clock restarted at zero: plants ripen, dust settles */
            if (G.s.plant) G.s.plant = 3;
            G.s.plant_at = 0;
        }
        if (gap > DUST_GAP_S && G.s.stage >= STAGE_KID) G.s.dust = 1;
        G.volume_mode = G.s.volume_mode;
        G.lights_off = (G.s.flags & FLAG_LIGHTS_OFF) != 0;
    } else {
        plat_log("no saved pet (%u bytes): a new egg", (unsigned)n);
        new_pet();
        G.volume_mode = 2;
    }
    needs_sync_in();
    plat_set_volume_mode(G.volume_mode);
    G.c.eye_open = 1;
    G.c.sq_nx = 0;
    G.c.sq_ny = 1;
    G.c.R = G.c.R_target = stage_radius();
    G.c.y = 20;
    G.handled_at = 0;
    G.ask_cooldown = 30;
    if (G.s.stage == STAGE_EGG) {
        G.pr = PR_EGG;
        G.c.x = 0;
        G.c.y = 8;
        const char *cap = "POKE ME";
        int len = (int)strlen(cap);
        for (int i = 0; i < len; i++) {
            if (cap[i] == ' ') continue;
            prop_add(P_LETTER, cap[i], (i - (len - 1) / 2.0f) * 8, -22, 0, 0, 0, 0);
        }
    } else if (ok && (G.s.flags & FLAG_ASLEEP)) {
        /* he was asleep: restore silently, still asleep */
        G.pr = PR_ASLEEP;
        G.asleep_since = -DIM_SLEEP_S - 1;
        G.sleep_began_empty = G.s.zip == 0;
        G.next_peek = PEEK_FIRST_S;
        set_mood(MOOD_SLEEPY, 1e9f);
    } else {
        G.pr = PR_PLAYING;
        G.first_nap = !(G.s.flags & FLAG_FIRST_DONE);
    }
    G.kevin_mode = irand(5);
    G.next_uhoh_play = 300;
    extras_init();
}
