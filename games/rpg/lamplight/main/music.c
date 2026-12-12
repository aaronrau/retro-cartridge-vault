// Lamplight's songs, sequencer and synthesiser (see music.h). Every tune here is original.
//
// MML as read here, per channel:
//   c d e f g a b   a note; then + or # (sharp) or - (flat), a length (4 = quarter), '.' (dotted)
//   r               a rest, with a length
//   o N  > <        octave N (o4 holds middle C; A4 = 440 Hz), one up, one down
//   l N             the default length       v N   volume 0..15      @ N   pulse duty 0..2 (12, 25, 50%)
//   q N             the note sounds for N/8 of its length              t N   tempo (beats a minute)
//   [ ... ]N        repeat N times (two deep)                           L     where the song loops back to
// Channel 0 and 1 are pulse waves, 2 a triangle (bass), 3 noise drums: c kick, d snare, e hat.
#include "music.h"

#include <stddef.h>
#include <string.h>
#include "plat.h"

#define WHOLE 192   /* ticks in a whole note: a quarter is 48 */

static bool s_counting;   /* music_channel_ticks: run each channel once, without looping */

typedef struct {
    const char *ch[4];
    bool loop;
} song_t;

const char *const SONG_NAMES[SONG_COUNT] = {"none", "title", "field", "town", "dungeon", "battle", "boss",
                                            "victory", "inn", "fade", "dawn"};

static const song_t SONGS[SONG_COUNT] = {
    [SONG_NONE] = {{"", "", "", ""}, false},

    /* Lamplight: D minor, slow; the lamps remembered */
    [SONG_TITLE] = {{
        "t84 @2 v11 q7 o5 l4 d2 a g8 f8 | e2. c | d f a >c< | b-2 a2 | g b- a g | f2 e c | d1 | r1",
        "@1 v5 q4 l8 o4 d f a >d c< a f a | o4 c e g >c< g e g e | o4 d f a >d c< a f a | o3 b- >d f b- f d f d |"
        " o3 g b- >d g d< b- >d< b- | o4 c e g >c< g e g e | o4 d f a >d c< a f a | o3 a >c+ e a e c+ e c+",
        "v10 q7 l2 o3 d d | c c | d d | <b- b-> | <g g> | c c | d d | <a a>",
        ""}, true},

    /* The open road: G major march */
    [SONG_FIELD] = {{
        "t126 @2 v11 q6 o5 l4 g b8 >d8< b g | e g >c.< b8 | a f+ d a | g2 r d | e g8 b8 >e d8 c8< | b g e g |"
        " a >c< b a | f+2 d2 | e. f+8 g e | f+. g8 a f+ | g f+ e d | e2 b a | g e c e | f+ a >d< c | b >d< g b |"
        " g2 r2",
        "@1 v5 q5 l8 o4 g b >d< b g b >d< b | o4 c e g e c e g e | o4 d f+ a f+ d f+ a f+ | o4 g b >d< b g b >d< b |"
        " o4 e g b g e g b g | o4 c e g e c e g e | o4 d f+ a f+ d f+ a f+ | o4 d f+ a f+ d f+ a f+ |"
        " o4 a >c e c< a >c e c< | o4 d f+ a f+ d f+ a f+ | o4 g b >d< b g b >d< b | o4 e g b g e g b g |"
        " o4 c e g e c e g e | o4 d f+ a f+ d f+ a f+ | o4 g b >d< b g b >d< b | o4 g b >d< b g4 r4",
        "v10 q6 o3 l4 g d g d | c g c g | d a d a | g d g b | e b e b | c g c g | d a d a | d a d f+ |"
        " a e a e | d a d f+ | g d g d | e b e b | c g c g | d a d f+ | g d g d | g d g r",
        "v9 l8 [c e d e c e d e]16"}, true},

    /* Hearthsong: a waltz in F */
    [SONG_TOWN] = {{
        "t108 @2 v10 q6 o5 l4 c f a | g2 f | e g >c< | a2. | b- a g | a f d | e g e | f2.",
        "@1 v5 q4 o4 l4 r a >c< | r g >c< | r g >c< | r a >c< | r b- >d< | r a >d< | r g >c< | r a >c<",
        "v10 q7 o3 l2. f | c | c | f | <b-> | d | c | f",
        ""}, true},

    /* Lantern dark: A minor, an ostinato with long gaps */
    [SONG_DUNGEON] = {{
        "t92 @0 v8 q8 o5 l2 e r | c. r4 | <a> r | r1 | f2 e4 d4 | c2. r4 | <b1> | r1",
        "@1 v4 q8 l1 r | r | r | o6 e | r | r | r | o5 b",
        "v10 q5 o3 l8 [a r e r a r >c< r]2 [f r c r f r a r]2 [d r a r d r f r]2 [e r <b> r e r g+ r]2",
        "v7 [c4 r4 r2]8"}, true},

    /* Steel and ember: E minor, fast */
    [SONG_BATTLE] = {{
        "t160 @2 v12 q6 o4 l8 e e r e r e g a | b4. a8 b4 >e4< L o5 e4 b4 a8 g8 f+8 g8 | e4 d8 e8 <b4> r4 |"
        " c4 e4 g8 f+8 e8 g8 | f+4 d4 <a4> d4 | e4 b4 >e8 d8< b8 a8 | g4 a8 b8 a4 g8 f+8 | g4 f+4 e4 d+4 |"
        " e2 <b4> e4",
        "@1 v6 q5 l8 r1 | r1 L o4 e g b g e g b g | o4 e g b g e g b g | o4 c e g e c e g e | o4 d f+ a f+ d f+ a f+ |"
        " o4 e g b g e g b g | o4 a >c e c< a >c e c< | o4 <b >d+ f+ d+ <b >d+ f+ d+ | o4 e g b g e g b g",
        "v11 q5 o3 l8 [e >e<]4 [e >e<]4 L [e >e<]4 [e >e<]4 [c >c<]4 [d >d<]4 [e >e<]4 [a >a<]4 [<b >b]4 [e >e<]4",
        "v9 l8 [c e]4 d d d d d4 d4 L [c e d e c c d e]8"}, true},

    /* The hollow court: C minor, a grinding ostinato */
    [SONG_BOSS] = {{
        "t144 @2 v12 q7 o5 l4 c2 g e- | f+2 g2 | a-2 >c< b- | a-2. g | f2 a- >c< | d2. e- | d e- f g | b1",
        "@0 v7 q7 o4 l2 g e- | c d | e- c | e- c | f c | a- f | b g | d f",
        "v11 q5 l8 o3 [c c >c< c]2 o3 [c c >c< c]2 o2 [a- a- >a-< a-]2 o2 [a- a- >a-< a-]2 o2 [f f >f< f]2"
        " o2 [f f >f< f]2 o2 [g g >g< g]2 o2 [g >g< b >d<]2",
        "v9 l8 [c e d e c c d d]8"}, true},

    /* Victory: a fanfare, then a looping tail */
    [SONG_VICTORY] = {{
        "t132 @2 v12 q6 o5 l8 <g >c e g >c4< g e | f a >c f e4. c8< L g4 e8 g8 >c4< g4 | a4 f8 a8 >c4< a4 |"
        " g4 b8 >d8 f4 d4< | >c2< r2",
        "@1 v6 q5 l8 o4 e c e g >c< g e c | o4 f a >c< a f a >c< a L o4 c e g e c e g e | o4 f a >c< a f a >c< a |"
        " o4 g b >d< b g b >d< b | o4 c e g e c4 r4",
        "v10 q7 o3 l2 c c | f f L c g | f a | g <g> | c r",
        "v8 l8 [c e]4 [c e]4 L [c4 d4 c4 d4]4"}, true},

    /* The inn: a short lullaby, once */
    [SONG_INN] = {{
        "t96 @2 v10 q7 o5 l4 c f a >c< | b-2 a g | f1",
        "@1 v6 q7 o4 l4 a >c f a< | g2 f e | a1",
        "v10 q7 o3 l2 f f | c c | f1",
        ""}, false},

    /* The light fades: defeat, once */
    [SONG_FADE] = {{
        "t72 @2 v10 q7 o5 l4 a g f e | d2 c+2 | d1",
        "@1 v5 q7 o4 l2 f e | f e | f1",
        "v10 q7 o3 l2 d c | <b- a> | d1",
        ""}, false},

    /* Dawn: the title's tune, in D major, for the ending */
    [SONG_DAWN] = {{
        "t76 @2 v11 q7 o5 l4 d2 a g8 f+8 | e2. c+ | d f+ a >c+< | b2 a2 | g b a g | f+2 e c+ | d1 | r1",
        "@1 v5 q4 l8 o4 d f+ a >d c+< a f+ a | o4 c+ e a >c+< a e a e | o4 d f+ a >d c+< a f+ a |"
        " o3 g b >d g d< b >d< b | o3 e g b >e< b g b g | o4 c+ e a >c+< a e a e | o4 d f+ a >d c+< a f+ a |"
        " o4 d f+ a >d c+< a f+ a",
        "v10 q7 l2 o3 d d | <a a> | d d | <g g> | e e | <a a> | d d | d d",
        "v6 l4 [c r d r]8"}, true},
};

/* semitone frequencies of octave 4 (C4 .. B4), Hz x 1000 */
static const uint32_t FREQ4[12] = {261626, 277183, 293665, 311127, 329628, 349228, 369994, 391995, 415305, 440000,
                                   466164, 493883};


/* ------------------------------------------------------------------ sound effects */

enum { W_SQ, W_TRI, W_NOISE, W_REST };
typedef struct { uint16_t f0, f1, ms; uint8_t wave, vol; } seg_t;
#define S(f0, f1, ms, w, v) {f0, f1, ms, w, v}
#define END {0, 0, 0, 0, 0}
static const seg_t FX[SFX_COUNT][6] = {
    [SFX_TICK] = {S(1400, 1400, 18, W_SQ, 70), END},
    [SFX_OK] = {S(880, 1320, 50, W_TRI, 170), END},
    [SFX_BACK] = {S(660, 440, 60, W_TRI, 160), END},
    [SFX_BUMP] = {S(0, 0, 25, W_NOISE, 80), S(110, 70, 60, W_TRI, 170), END},
    [SFX_HIT] = {S(0, 0, 40, W_NOISE, 200), S(180, 90, 60, W_TRI, 220), END},
    [SFX_CRIT] = {S(0, 0, 30, W_NOISE, 230), S(1200, 600, 40, W_SQ, 140), S(0, 0, 80, W_NOISE, 200), END},
    [SFX_MISS] = {S(500, 900, 70, W_TRI, 110), END},
    [SFX_HURT] = {S(0, 0, 30, W_NOISE, 160), S(300, 150, 90, W_SQ, 130), END},
    [SFX_FIRE] = {S(0, 0, 90, W_NOISE, 220), S(220, 90, 140, W_TRI, 200), S(0, 0, 160, W_NOISE, 110), END},
    [SFX_ICE] = {S(2000, 2600, 40, W_TRI, 170), S(2600, 1800, 60, W_TRI, 160), S(3000, 3000, 50, W_TRI, 130), END},
    [SFX_BOLT] = {S(0, 0, 30, W_NOISE, 230), S(1800, 200, 120, W_SQ, 140), S(0, 0, 90, W_NOISE, 140), END},
    [SFX_HOLY] = {S(1047, 1047, 80, W_TRI, 170), S(1319, 1319, 80, W_TRI, 170), S(1568, 1568, 180, W_TRI, 180), END},
    [SFX_HEAL] = {S(784, 784, 60, W_TRI, 160), S(988, 988, 60, W_TRI, 160), S(1175, 1175, 60, W_TRI, 160),
                  S(1568, 1568, 140, W_TRI, 170), END},
    [SFX_DIE] = {S(0, 0, 40, W_NOISE, 150), S(400, 60, 280, W_SQ, 120), END},
    [SFX_LEVEL] = {S(523, 523, 70, W_SQ, 110), S(659, 659, 70, W_SQ, 110), S(784, 784, 70, W_SQ, 110),
                   S(1047, 1047, 220, W_SQ, 120), END},
    [SFX_CHEST] = {S(659, 659, 60, W_TRI, 180), S(880, 880, 60, W_TRI, 180), S(1319, 1319, 180, W_TRI, 190), END},
    [SFX_STAIRS] = {S(300, 300, 40, W_TRI, 180), S(0, 0, 30, W_REST, 0), S(250, 250, 40, W_TRI, 180),
                    S(0, 0, 30, W_REST, 0), S(200, 200, 70, W_TRI, 180), END},
    [SFX_RUN] = {S(0, 0, 40, W_NOISE, 140), S(300, 900, 160, W_TRI, 170), END},
    [SFX_ENCOUNTER] = {S(220, 220, 60, W_SQ, 120), S(330, 330, 60, W_SQ, 120), S(440, 440, 60, W_SQ, 120),
                       S(660, 660, 60, W_SQ, 120), S(880, 440, 180, W_SQ, 120), END},
    [SFX_BUY] = {S(1319, 1319, 50, W_SQ, 110), S(1760, 1760, 130, W_SQ, 110), END},
    [SFX_LAMP] = {S(523, 523, 120, W_TRI, 190), S(784, 784, 120, W_TRI, 190), S(1047, 1047, 120, W_TRI, 190),
                  S(1568, 1568, 420, W_TRI, 200), END},
    [SFX_POISON] = {S(200, 240, 80, W_SQ, 110), S(220, 180, 90, W_SQ, 110), END},
    [SFX_GUARD] = {S(400, 400, 40, W_TRI, 170), S(600, 600, 90, W_TRI, 170), END},
};

void music_sfx(music_t *m, int s)
{
    if (s < 0 || s >= SFX_COUNT || !FX[s][0].ms) return;
    int k = 0;   /* a free voice, or the one furthest through its effect */
    for (int i = 0; i < 4; i++) {
        if (!m->fx[i].seg) { k = i; break; }
        if (m->fx[i].si > m->fx[k].si) k = i;
    }
    m->fx[k] = (mfx_t){.seg = FX[s], .si = 0, .n = 0, .len = FX[s][0].ms * (m->sr / 1000)};
}

void music_duck(music_t *m, int gain_q8) { m->gain_want = gain_q8; }

static int32_t fx_sample(music_t *m, mfx_t *f)
{
    const seg_t *seg = f->seg;
    while (seg && f->n >= f->len) {
        f->si++;
        f->n = 0;
        if (f->si >= 6 || seg[f->si].ms == 0) { f->seg = NULL; return 0; }
        f->len = seg[f->si].ms * (m->sr / 1000);
    }
    if (!seg) return 0;
    const seg_t *s = &seg[f->si];
    int n = f->n++;
    if (s->wave == W_REST) return 0;
    int32_t env = 256;
    if (n < 32) env = n * 8;
    int rel = f->len / 3;
    if (n > f->len - rel) env = env * (f->len - n) / (rel ? rel : 1);
    int32_t v;
    if (s->wave == W_NOISE) {
        m->fx_lfsr = (m->fx_lfsr >> 1) ^ (-(m->fx_lfsr & 1u) & 0xB400u);
        v = ((int32_t)(m->fx_lfsr & 0xFF) - 128) << 8;
    } else {
        uint32_t freq = (uint32_t)(s->f0 + (int32_t)(s->f1 - s->f0) * n / (f->len ? f->len : 1));
        f->phase += (uint32_t)(((uint64_t)freq << 32) / (uint32_t)m->sr);
        if (s->wave == W_SQ) {
            v = (f->phase & 0x80000000u) ? 32767 : -32767;
        } else {
            uint32_t ph = f->phase >> 16;
            v = ph < 32768 ? (int32_t)ph * 2 - 32768 : 32767 - ((int32_t)ph - 32768) * 2;
        }
    }
    return (v * (int32_t)s->vol >> 8) * env >> 8 >> (s->wave == W_SQ ? 2 : 1);
}

/* ------------------------------------------------------------------ the sequencer */

static int num(const char **p, int dflt)
{
    const char *s = *p;
    if (*s < '0' || *s > '9') return dflt;
    int v = 0;
    while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
    *p = s;
    return v;
}

static void set_tempo(music_t *m, int bpm)
{
    if (bpm < 30) bpm = 30;
    m->spt = (uint32_t)(((uint64_t)m->sr * 60u << 16) / ((uint32_t)bpm * 48u));
}

/* Read commands until a note or rest starts (or the channel ends). */
static void next_event(music_t *m, mch_t *c, int ci)
{
    for (int guard = 0; guard < 400; guard++) {
        char k = *c->p;
        if (!k) {
            if (SONGS[m->id].loop && c->loop && !s_counting) {
                c->p = c->loop;
                c->rep_d = 0;
                continue;
            }
            c->done = true;
            c->on = false;
            c->left = 1 << 30;
            return;
        }
        c->p++;
        if (k == ' ' || k == '|' || k == '\n') continue;
        if (k == 'L') { c->loop = c->p; continue; }
        if (k == 'o') { c->oct = (int8_t)num(&c->p, 4); continue; }
        if (k == '>') { c->oct++; continue; }
        if (k == '<') { c->oct--; continue; }
        if (k == 'l') {
            int n = num(&c->p, 4);
            c->len = (int16_t)(WHOLE / (n ? n : 4));
            if (*c->p == '.') { c->len += c->len / 2; c->p++; }
            continue;
        }
        if (k == 'v') { c->vol = (int8_t)num(&c->p, 10); continue; }
        if (k == '@') { c->duty = (int8_t)num(&c->p, 2); continue; }
        if (k == 'q') { c->gate = (int8_t)num(&c->p, 7); continue; }
        if (k == 't') { set_tempo(m, num(&c->p, 120)); continue; }
        if (k == '[') {
            if (c->rep_d < 2) { c->rep_at[c->rep_d] = c->p; c->rep_n[c->rep_d] = 0; c->rep_d++; }
            continue;
        }
        if (k == ']') {
            int n = num(&c->p, 2);
            if (c->rep_d > 0) {
                int d = c->rep_d - 1;
                if (++c->rep_n[d] < n) c->p = c->rep_at[d];
                else c->rep_d--;
            }
            continue;
        }
        int semi = -1;
        switch (k) {
        case 'c': semi = 0; break;
        case 'd': semi = 2; break;
        case 'e': semi = 4; break;
        case 'f': semi = 5; break;
        case 'g': semi = 7; break;
        case 'a': semi = 9; break;
        case 'b': semi = 11; break;
        case 'r': semi = -2; break;
        default: continue;   /* anything else is ignored */
        }
        if (*c->p == '+' || *c->p == '#') { semi++; c->p++; }
        else if (*c->p == '-' && semi >= 0) { semi--; c->p++; }
        int len = c->len;
        int n = num(&c->p, 0);
        if (n) len = WHOLE / n;
        if (*c->p == '.') { len += len / 2; c->p++; }
        c->left = len;
        if (semi == -2) {   /* rest */
            c->on = false;
            return;
        }
        int oct = c->oct;
        while (semi < 0) { semi += 12; oct--; }
        while (semi > 11) { semi -= 12; oct++; }
        c->on = true;
        c->gate_left = len * c->gate / 8;
        if (c->gate_left < 1) c->gate_left = 1;
        c->peak = c->vol * (ci == 2 ? 760 : ci == 3 ? 520 : 460);   /* the mix peaks near 20000 */
        c->amp = c->peak;
        if (ci == 3) {
            c->drum = semi == 0 ? 1 : semi == 2 ? 2 : 3;
            c->drum_n = 0;
            c->phase = 0;
        } else {
            uint64_t f = FREQ4[semi];   /* mHz at octave 4 */
            if (oct > 4) f <<= (oct - 4);
            if (oct < 4) f >>= (4 - oct);
            c->inc = (uint32_t)((f << 32) / 1000u / (uint32_t)m->sr);
        }
        return;
    }
}

static void start_song(music_t *m, int id)
{
    m->id = (uint8_t)id;
    set_tempo(m, 120);
    m->acc = 0;
    for (int i = 0; i < 4; i++) {
        mch_t *c = &m->ch[i];
        memset(c, 0, sizeof(*c));
        c->start = c->p = SONGS[id].ch[i];
        c->loop = c->start;
        c->oct = 4, c->vol = 10, c->duty = 2, c->gate = 7, c->len = WHOLE / 4;
        next_event(m, c, i);
    }
}

void music_init(music_t *m, int sample_rate)
{
    memset(m, 0, sizeof(*m));
    m->sr = sample_rate;
    m->lfsr = 0x1234u;
    m->fx_lfsr = 0xACE1u;
    m->gain_q8 = m->gain_want = 256;
    start_song(m, SONG_NONE);
}

void music_play(music_t *m, int song)
{
    if (song < 0 || song >= SONG_COUNT || song == m->want) return;
    m->want = (uint8_t)song;
    m->fade = m->sr / 16;   /* 60 ms */
}

bool music_active(const music_t *m)
{
    if (m->fade > 0) return true;
    for (int i = 0; i < 4; i++)
        if (m->fx[i].seg) return true;
    for (int i = 0; i < 4; i++)
        if (!m->ch[i].done || m->ch[i].amp > 0) return true;
    return false;
}

static void tick(music_t *m)
{
    for (int i = 0; i < 4; i++) {
        mch_t *c = &m->ch[i];
        if (c->done) continue;
        if (c->on && --c->gate_left <= 0) c->on = false;
        if (--c->left <= 0) next_event(m, c, i);
    }
}

void music_render(music_t *m, int32_t *out, int n)
{
    for (int j = 0; j < n; j++) {
        int32_t fade = 256;
        if (m->fade > 0) {
            fade = m->fade * 256 / (m->sr / 16);
            if (--m->fade == 0) start_song(m, m->want);
        }
        m->acc += 1u << 16;
        while (m->acc >= m->spt) {
            m->acc -= m->spt;
            tick(m);
        }
        int32_t acc = 0;
        for (int i = 0; i < 4; i++) {
            mch_t *c = &m->ch[i];
            /* the envelope: a slow decay while held, a quick release after */
            if (c->on) c->amp -= c->amp >> 13;
            else c->amp -= (c->amp >> 7) + (c->amp > 0);
            if (c->amp <= 0) { c->amp = 0; continue; }
            int32_t v;
            if (i < 2) {
                c->phase += c->inc;
                static const uint32_t DUTY[3] = {0x20000000u, 0x40000000u, 0x80000000u};
                v = c->phase < DUTY[c->duty > 2 ? 2 : c->duty < 0 ? 0 : c->duty] ? c->amp : -c->amp;
            } else if (i == 2) {
                c->phase += c->inc;
                int s = (int)(c->phase >> 27);                /* a stepped triangle, like the old chips */
                int t = s < 16 ? s : 31 - s;
                v = (t * 2 - 15) * c->amp / 15;
            } else {
                int k = c->drum_n++;
                if (c->drum == 1) {   /* kick: a falling triangle */
                    uint32_t f = 150 - (k * 100 / (m->sr / 10) > 100 ? 100 : k * 100 / (m->sr / 10));
                    c->phase += f * (uint32_t)(4294967296.0 / m->sr);
                    int s = (int)(c->phase >> 27), t = s < 16 ? s : 31 - s;
                    int32_t env = c->amp * 2 - (int32_t)((int64_t)c->amp * 2 * k / (m->sr / 8));
                    v = env > 0 ? (t * 2 - 15) * env / 15 : 0;
                    if (k > m->sr / 8) c->amp = 0;
                } else {
                    int dur = c->drum == 2 ? m->sr / 9 : m->sr / 30;
                    if (k >= dur) { c->amp = 0; continue; }
                    if (c->drum == 2 || (k & 1) == 0) m->lfsr = (m->lfsr >> 1) ^ (-(m->lfsr & 1u) & 0xB400u);
                    int32_t env = c->amp - (int32_t)((int64_t)c->amp * k / dur);
                    v = (m->lfsr & 1) ? env : -env;
                }
            }
            acc += v;
        }
        if ((j & 63) == 0 && m->gain_q8 != m->gain_want) {
            int32_t d = m->gain_want - m->gain_q8;
            m->gain_q8 += d > 4 ? 4 : d < -4 ? -4 : d;
        }
        int32_t fxs = 0;
        for (int k = 0; k < 4; k++)
            if (m->fx[k].seg) fxs += fx_sample(m, &m->fx[k]);
        out[j] += ((acc * fade >> 8) * m->gain_q8 >> 8) + fxs;
    }
}

int music_channel_ticks(int song, int ch)
{
    static music_t m;
    memset(&m, 0, sizeof(m));
    m.sr = 16000;
    m.id = (uint8_t)song;
    mch_t *c = &m.ch[ch];
    c->start = c->p = SONGS[song].ch[ch];
    c->oct = 4, c->vol = 10, c->duty = 2, c->gate = 7, c->len = WHOLE / 4;
    /* one pass from the start to the end, without looping; note where 'L' was */
    s_counting = true;
    int total = 0, before_loop = -1;
    for (int guard = 0; guard < 100000; guard++) {
        const char *was = c->loop;
        next_event(&m, c, ch);
        if (c->loop != was && before_loop < 0) before_loop = total;
        if (c->done) break;
        total += c->left;
    }
    s_counting = false;
    return total * 1000 + (before_loop < 0 ? 0 : before_loop);   /* ticks*1000 + ticks before 'L' */
}
