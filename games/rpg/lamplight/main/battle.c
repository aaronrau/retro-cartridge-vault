// Lamplight's battles: active time. Every fighter has a gauge that fills at (SPD + 30) / 60 a
// second; a hero whose gauge is full picks a move (in Wait mode the gauges stop while you choose),
// a monster acts on its own. Moves play one at a time: step forward, the effect, the numbers.
// See DESIGN.md for the formulas.
#include <stdio.h>
#include <stdlib.h>
#include "game_int.h"

#define NF (NHERO + MAXFOE)
#define ALL 255

enum { CH_NONE, CH_CMD, CH_SPELL, CH_ITEM, CH_TARGET };
enum { C_FIGHT, C_MAGIC, C_ITEM, C_GUARD, C_RUN, C_AUTO };
enum { A_FIGHT, A_SPELL, A_ITEM, A_RUN, A_FOE };
enum { FX_NONE, FX_SLASH, FX_FIRE, FX_ICE, FX_BOLT, FX_HOLY, FX_HEAL, FX_DARK, FX_POISON, FX_BUFF, FX_BITE };

typedef struct {
    uint8_t kind, actor, what, target;   /* what: spell, item or foe skill; target: a fighter or ALL */
} action_t;

typedef struct {
    bool used, foe;
    uint8_t id;            /* hero index, or enemy id */
    int16_t hp, hpmax;
    float gauge;
    bool queued;           /* has its turn: choosing, or its move is waiting to play */
    bool guard;
    uint8_t rally, aegis;  /* turns left */
    float x, y;            /* centre on screen */
    float fx_t;
    uint8_t fx;
    float hit_t, act_t, die_t;
    float pop_t;
    int16_t pop;
    uint8_t pop_col;
    bool pop_miss;
    int size;
    uint8_t img[BOSS_W * BOSS_W];
} fighter_t;

static struct {
    fighter_t f[NF];
    int nfoe;
    bool boss;
    int result;            /* -1 still fighting; 0 won, 1 lost, 2 fled */
    float end_t;
    bool reported;
    int8_t chooser;
    uint8_t stage, cmd, what, tgt;
    int8_t cursor;
    int8_t rq[NHERO];
    int nrq;
    action_t q[8];
    int nq;
    action_t cur;
    float cur_t, cur_len;
    bool busy, applied;
    char line[32];
    float line_t;
    char coop_line[20];
    float coop_t;
    uint8_t coop_col;
    float t;
    uint32_t exp, gold;
    int drop;
    uint8_t zone;
} S;


/* ------------------------------------------------------------------ fighters */

static fighter_t *hero_f(int h) { return &S.f[h]; }
static bool alive(int i) { return S.f[i].used && S.f[i].hp > 0; }
static int foes_alive(void)
{
    int n = 0;
    for (int i = NHERO; i < NF; i++) n += alive(i);
    return n;
}
static int heroes_alive(void)
{
    int n = 0;
    for (int i = 0; i < NHERO; i++) n += alive(i);
    return n;
}

static int f_stat(int i, int st)
{
    const fighter_t *f = &S.f[i];
    if (!f->foe) {
        int v = hero_stat(f->id, st);
        if (st == ST_ATK && f->rally) v = v * 7 / 5;
        if (st == ST_DEF && f->aegis) v = v * 3 / 2;
        return v;
    }
    const enemy_t *e = &ENEMIES[f->id];
    switch (st) {
    case ST_ATK: return e->atk;
    case ST_DEF: return e->def;
    case ST_MAG: return e->mag;
    case ST_SPD: return e->spd;
    default: return 0;
    }
}

static const char *f_name(int i)
{
    return S.f[i].foe ? ENEMIES[S.f[i].id].name : CLASSES[S.f[i].id].name;
}

static void set_hp(int i, int hp)
{
    fighter_t *f = &S.f[i];
    if (!f->foe && W.god && hp < f->hp) hp = gfx_maxi(hp, 1);
    f->hp = (int16_t)clampi(hp, 0, f->hpmax);
    if (!f->foe) W.hero[f->id].hp = f->hp;
    if (f->hp == 0) {
        f->gauge = 0;
        f->guard = false, f->rally = f->aegis = 0;
        if (f->foe) f->die_t = 0.5f;
        else W.hero[f->id].poison = 0;
        sfx(f->foe ? SFX_DIE : SFX_HURT);
    }
}

static void popup(int i, int v, uint8_t col, bool miss)
{
    fighter_t *f = &S.f[i];
    f->pop_t = 0.9f, f->pop = (int16_t)v, f->pop_col = col, f->pop_miss = miss;
}

static void say_line(const char *t)
{
    snprintf(S.line, sizeof(S.line), "%.*s", (int)sizeof(S.line) - 1, t);
    S.line_t = 1.4f;
}

static void coop_say(const char *t, uint8_t col)
{
    snprintf(S.coop_line, sizeof(S.coop_line), "%.*s", (int)sizeof(S.coop_line) - 1, t);
    S.coop_col = col;
    S.coop_t = 2.0f;
}

static float var(void) { return 0.875f + rndf() * 0.25f; }

static float elem_mult(int foe, int el)
{
    if (el == EL_NONE || !S.f[foe].foe) return 1.0f;
    const enemy_t *e = &ENEMIES[S.f[foe].id];
    if (e->weak & ELB(el)) return 1.5f;
    if (e->resist & ELB(el)) return 0.5f;
    return 1.0f;
}

/* ------------------------------------------------------------------ the moves */

static void hurt(int t, int dmg, uint8_t fx)
{
    fighter_t *f = &S.f[t];
    if (f->guard) dmg = (dmg + 1) / 2;
    if (dmg < 1) dmg = 1;
    set_hp(t, f->hp - dmg);
    popup(t, dmg, P_DMG, false);
    f->hit_t = 0.3f;
    if (fx) f->fx = fx, f->fx_t = 0.45f;
}

/* a blow: mult percent of an attack; pierce ignores defence */
static int strike(int a, int t, int mult, bool pierce, uint8_t fx, bool broadcast)
{
    if (!alive(t)) return 0;
    fighter_t *ft = &S.f[t];
    int evade = ft->foe ? ENEMIES[ft->id].evade : 3;
    if (rndi(100) >= 96 - evade) {
        popup(t, 0, P_LGREY, true);
        sfx(SFX_MISS);
        return 0;
    }
    int atk = f_stat(a, ST_ATK), def = f_stat(t, ST_DEF);
    int crit = S.f[a].foe ? 2 : CLASSES[S.f[a].id].crit;
    float d;
    bool is_crit = rndi(100) < crit;
    if (is_crit) d = atk * 1.5f * var();
    else d = (pierce ? atk : fmaxf(1, atk - def / 2.0f)) * var();
    d = d * mult / 100.0f;
    int dmg = (int)lroundf(d);
    hurt(t, dmg, fx);
    if (broadcast && !S.f[a].foe && S.f[t].foe) mp_on_battle_hit(EL_NONE, dmg, S.f[a].id, false);
    sfx(is_crit ? SFX_CRIT : S.f[t].foe ? SFX_HIT : SFX_HURT);
    if (is_crit) say_line("A CRITICAL HIT!");
    return dmg;
}

static int magic_hit(int a, int t, int power, int el, bool all, uint8_t fx, bool broadcast)
{
    if (!alive(t)) return 0;
    float d = (power + f_stat(a, ST_MAG)) * var();
    if (S.f[t].foe) {
        d *= elem_mult(t, el);
    } else {   /* a hero shrugs some of it off */
        d -= (f_stat(t, ST_DEF) + f_stat(t, ST_MAG)) / 4.0f;
        if (S.f[t].aegis) d *= 0.75f;
    }
    if (all) d *= 0.75f;
    int dmg = (int)lroundf(fmaxf(1, d));
    hurt(t, dmg, fx);
    if (broadcast && !S.f[a].foe && S.f[t].foe) mp_on_battle_hit(el, dmg, S.f[a].id, all);
    return dmg;
}

static int heal_power(int a, int power) { return (int)lroundf((power + f_stat(a, ST_MAG) * 1.5f) * (0.95f + rndf() * 0.1f)); }

static void heal(int t, int v)
{
    if (!alive(t)) return;
    set_hp(t, S.f[t].hp + v);
    popup(t, v, P_HEAL, false);
    S.f[t].fx = FX_HEAL, S.f[t].fx_t = 0.5f;
}

static uint8_t elem_fx(int el)
{
    switch (el) {
    case EL_FIRE: return FX_FIRE;
    case EL_ICE: return FX_ICE;
    case EL_BOLT: return FX_BOLT;
    case EL_HOLY: return FX_HOLY;
    default: return FX_DARK;
    }
}

static int any_foe(void)
{
    int n = foes_alive();
    if (!n) return -1;
    int k = rndi(n);
    for (int i = NHERO; i < NF; i++)
        if (alive(i) && k-- == 0) return i;
    return -1;
}

static int any_hero(void)
{
    int n = heroes_alive();
    if (!n) return -1;
    int k = rndi(n);
    for (int i = 0; i < NHERO; i++)
        if (alive(i) && k-- == 0) return i;
    return -1;
}

static void cast(int a, int sp, int t)
{
    const spell_t *s = &SPELLS[sp];
    int h = S.f[a].id;
    if (W.hero[h].mp < s->mp) { say_line("NOT ENOUGH MP!"); sfx(SFX_BACK); return; }
    W.hero[h].mp = (int16_t)(W.hero[h].mp - s->mp);
    switch (s->kind) {
    case SK_PHYS:
        if (s->target == TG_FOES) {
            int sum = 0, hits = 0;
            for (int i = NHERO; i < NF; i++) {
                int d = strike(a, i, s->power, false, FX_SLASH, false);
                if (d > 0) { sum += d; hits++; }
            }
            if (hits > 0) mp_on_battle_hit(EL_NONE, sum / hits, S.f[a].id, true);
        } else {
            if (!alive(t)) t = any_foe();
            if (t >= 0) strike(a, t, s->power, sp == SP_SUNDER, FX_SLASH, true);
        }
        break;
    case SK_MAGIC:
        sfx(s->element == EL_FIRE ? SFX_FIRE : s->element == EL_ICE ? SFX_ICE : s->element == EL_BOLT ? SFX_BOLT : SFX_HOLY);
        if (s->target == TG_FOES) {
            int sum = 0, hits = 0;
            for (int i = NHERO; i < NF; i++) {
                int d = magic_hit(a, i, s->power, s->element, true, elem_fx(s->element), false);
                if (d > 0) { sum += d; hits++; }
            }
            if (hits > 0) mp_on_battle_hit(s->element, sum / hits, S.f[a].id, true);
        } else {
            if (!alive(t)) t = any_foe();
            if (t >= 0) magic_hit(a, t, s->power, s->element, false, elem_fx(s->element), true);
        }
        break;
    case SK_HEAL:
        sfx(SFX_HEAL);
        if (s->target == TG_ALLIES) {
            int v = heal_power(a, s->power);
            for (int i = 0; i < NHERO; i++) heal(i, v);
            mp_on_battle_heal(v, S.f[a].id);
        } else {
            int v = heal_power(a, s->power);
            heal(t, v);
            mp_on_battle_heal(v, S.f[a].id);
        }
        break;
    case SK_REVIVE:
        if (t >= 0 && t < NHERO && S.f[t].hp <= 0) {
            set_hp(t, gfx_maxi(1, S.f[t].hpmax * s->power / 100));
            popup(t, S.f[t].hp, P_HEAL, false);
            S.f[t].fx = FX_HOLY, S.f[t].fx_t = 0.6f;
            sfx(SFX_HOLY);
        } else {
            say_line("NO EFFECT");
        }
        break;
    case SK_CURE:
        if (t >= 0 && t < NHERO) {
            W.hero[S.f[t].id].poison = 0;
            S.f[t].fx = FX_HEAL, S.f[t].fx_t = 0.5f;
            sfx(SFX_HEAL);
        }
        break;
    case SK_RALLY:
    case SK_AEGIS:
        for (int i = 0; i < NHERO; i++) {
            if (!alive(i)) continue;
            if (s->kind == SK_RALLY) S.f[i].rally = 4;
            else S.f[i].aegis = 4;
            S.f[i].fx = FX_BUFF, S.f[i].fx_t = 0.6f;
        }
        say_line(s->kind == SK_RALLY ? "ATTACK UP!" : "DEFENCE UP!");
        sfx(SFX_LEVEL);
        break;
    }
}

static void use_item(int it, int t)
{
    const item_t *x = &ITEMS[it];
    if (t < 0 || t >= NHERO) return;
    fighter_t *f = &S.f[t];
    hero_t *h = &W.hero[f->id];
    switch (it) {
    case IT_TONIC:
        heal(t, x->power);
        mp_on_battle_heal(x->power, S.f[S.cur.actor].id);
        sfx(SFX_HEAL);
        break;
    case IT_DEW:
        if (f->hp > 0) {
            h->mp = (int16_t)clampi(h->mp + x->power, 0, hero_max(f->id, ST_MP));
            popup(t, x->power, P_MP, false);
            f->fx = FX_HEAL, f->fx_t = 0.5f;
            sfx(SFX_HEAL);
        }
        break;
    case IT_FEATHER:
        if (f->hp <= 0) {
            set_hp(t, gfx_maxi(1, f->hpmax * x->power / 100));
            popup(t, f->hp, P_HEAL, false);
            f->fx = FX_HOLY, f->fx_t = 0.6f;
            sfx(SFX_HOLY);
        } else {
            W.items[it]++;   /* not used up */
            say_line("NO EFFECT");
        }
        break;
    case IT_ANTIDOTE:
        h->poison = 0;
        f->fx = FX_HEAL, f->fx_t = 0.5f;
        sfx(SFX_HEAL);
        break;
    }
}

static void foe_move(int a, int skill, int t)
{
    const enemy_t *e = &ENEMIES[S.f[a].id];
    char tx[32];
    if (skill) {
        snprintf(tx, sizeof(tx), "%s!", FOE_SKILL_NAMES[skill]);
        say_line(tx);
    }
    if (!alive(t)) t = any_hero();
    if (t < 0) return;
    switch (skill) {
    case FS_NONE: strike(a, t, 100, false, FX_BITE, false); break;
    case FS_TONGUE: strike(a, t, 150, false, FX_BITE, false); break;
    case FS_CRUSH: strike(a, t, 170, false, FX_BITE, false); break;
    case FS_SPORES:
        magic_hit(a, t, 4, EL_NONE, false, FX_POISON, false);
        if (alive(t) && rndi(100) < 70) W.hero[S.f[t].id].poison = 1;
        sfx(SFX_POISON);
        break;
    case FS_BELCH:
        for (int i = 0; i < NHERO; i++) {
            magic_hit(a, i, 6, EL_NONE, true, FX_POISON, false);
            if (alive(i) && rndi(100) < 50) W.hero[S.f[i].id].poison = 1;
        }
        sfx(SFX_POISON);
        break;
    case FS_CHILL: magic_hit(a, t, 8, EL_ICE, false, FX_ICE, false); sfx(SFX_ICE); break;
    case FS_EMBER: magic_hit(a, t, 18, EL_FIRE, false, FX_FIRE, false); sfx(SFX_FIRE); break;
    case FS_DARK: magic_hit(a, t, 26, EL_NONE, false, FX_DARK, false); sfx(SFX_HOLY); break;
    case FS_WAVE:
    case FS_RIPTIDE:
    case FS_BREATH:
    case FS_SNUFF: {
        int pw = skill == FS_WAVE ? 10 : skill == FS_RIPTIDE ? 30 : skill == FS_BREATH ? 40 : 60;
        uint8_t fx = skill == FS_BREATH ? FX_FIRE : skill == FS_SNUFF ? FX_DARK : FX_ICE;
        for (int i = 0; i < NHERO; i++) magic_hit(a, i, pw, EL_NONE, true, fx, false);
        sfx(skill == FS_BREATH ? SFX_FIRE : SFX_ICE);
        break;
    }
    case FS_ROAR:
        for (int i = 0; i < NHERO; i++)
            if (alive(i) && !S.f[i].queued) S.f[i].gauge = 0, S.f[i].fx = FX_BUFF, S.f[i].fx_t = 0.4f;
        sfx(SFX_ENCOUNTER);
        break;
    case FS_SHELL: S.f[a].guard = true; break;
    }
    (void)e;
}

/* ------------------------------------------------------------------ playing a move */

static void start_move(void)
{
    S.cur = S.q[0];
    memmove(S.q, S.q + 1, sizeof(S.q[0]) * (size_t)(S.nq - 1));
    S.nq--;
    fighter_t *a = &S.f[S.cur.actor];
    if (!alive(S.cur.actor)) {   /* fell before its turn came */
        if (S.cur.kind == A_ITEM) W.items[S.cur.what]++;
        a->queued = false;
        return;
    }
    S.busy = true, S.applied = false, S.cur_t = 0;
    S.cur_len = S.cur.kind == A_SPELL ? 0.85f : 0.7f;
    a->act_t = 0.45f;
    a->guard = false;
    char t[40];
    if (!a->foe) {
        hero_t *h = &W.hero[a->id];
        if (a->rally) a->rally--;
        if (a->aegis) a->aegis--;
        if (h->poison) {   /* poison bites at the start of each turn, but never fells */
            int d = gfx_maxi(1, a->hpmax / 16);
            if (a->hp > d) {
                set_hp(S.cur.actor, a->hp - d);
                popup(S.cur.actor, d, P_PURP_HI, false);
            }
        }
    }
    switch (S.cur.kind) {
    case A_FIGHT: snprintf(t, sizeof(t), "%s ATTACKS", f_name(S.cur.actor)); break;
    case A_SPELL: snprintf(t, sizeof(t), "%s: %s", f_name(S.cur.actor), SPELLS[S.cur.what].name); break;
    case A_ITEM: snprintf(t, sizeof(t), "%s: %s", f_name(S.cur.actor), ITEMS[S.cur.what].tag); break;
    case A_RUN: snprintf(t, sizeof(t), "%s TRIES TO RUN", f_name(S.cur.actor)); break;
    default:
        if (S.cur.what) snprintf(t, sizeof(t), "%s: %s", f_name(S.cur.actor), FOE_SKILL_NAMES[S.cur.what]);
        else snprintf(t, sizeof(t), "%s ATTACKS", f_name(S.cur.actor));
        break;
    }
    say_line(t);
}

static void apply_move(void)
{
    int a = S.cur.actor, t = S.cur.target;
    switch (S.cur.kind) {
    case A_FIGHT:
        if (!alive(t)) t = any_foe();
        if (t >= 0) strike(a, t, 100, false, FX_SLASH, true);
        break;
    case A_SPELL: cast(a, S.cur.what, t); break;
    case A_ITEM: use_item(S.cur.what, t); break;
    case A_RUN: {
        if (S.boss) { say_line("NO ESCAPE!"); sfx(SFX_BACK); break; }
        float hs = 0, fs = 0;
        int nh = 0, nf = 0;
        for (int i = 0; i < NF; i++) {
            if (!alive(i)) continue;
            if (S.f[i].foe) fs += f_stat(i, ST_SPD), nf++;
            else hs += f_stat(i, ST_SPD), nh++;
        }
        int chance = clampi(55 + (int)((hs / gfx_maxi(nh, 1) - fs / gfx_maxi(nf, 1)) * 2), 25, 90);
        if (rndi(100) < chance) {
            S.result = 2, S.end_t = 0;
            say_line("GOT AWAY!");
            sfx(SFX_RUN);
        } else {
            say_line("COULDN'T ESCAPE!");
            sfx(SFX_BACK);
        }
        break;
    }
    case A_FOE: foe_move(a, S.cur.what, t); break;
    }
}

static void check_end(void)
{
    if (S.result >= 0) return;
    if (!foes_alive()) {
        S.result = 0, S.end_t = 0;
        S.exp = S.gold = 0, S.drop = -1;
        for (int i = NHERO; i < NF; i++) {
            if (!S.f[i].used) continue;
            const enemy_t *e = &ENEMIES[S.f[i].id];
            S.exp += e->exp, S.gold += e->gold;
            if (S.drop < 0 && e->drop < IT_COUNT && rndi(100) < e->drop_pct) S.drop = e->drop;
        }
        say_line("VICTORY!");
        S.chooser = -1, S.stage = CH_NONE;
    } else if (!heroes_alive()) {
        S.result = 1, S.end_t = 0;
        S.chooser = -1, S.stage = CH_NONE;
    }
}

static void end_move(void)
{
    S.busy = false;
    fighter_t *a = &S.f[S.cur.actor];
    a->queued = false;
    a->gauge = 0;
    check_end();
}

static void enqueue(action_t act)
{
    if (S.nq < 8) S.q[S.nq++] = act;
}

/* ------------------------------------------------------------------ choosing */

static bool has_spells(int h)
{
    for (int i = 0; i < 8 && CLASSES[h].spells[i]; i++)
        if (hero_knows(h, CLASSES[h].spells[i])) return true;
    return false;
}

static int known_spells(int h, uint8_t *out)
{
    int n = 0;
    for (int i = 0; i < 8 && CLASSES[h].spells[i]; i++)
        if (hero_knows(h, CLASSES[h].spells[i])) out[n++] = CLASSES[h].spells[i];
    return n;
}

static bool any_items(void)
{
    for (int i = 0; i < IT_COUNT; i++)
        if (W.items[i]) return true;
    return false;
}

static void done_choosing(void)
{
    S.chooser = -1;
    S.stage = CH_NONE;
}

static void choose(uint8_t kind, uint8_t what, uint8_t target)
{
    int h = S.chooser;
    if (h < 0) return;
    if (kind == A_ITEM) W.items[what]--;   /* set aside now so two heroes can't use the same one */
    enqueue((action_t){kind, (uint8_t)h, what, target});
    done_choosing();
    sfx(SFX_OK);
}

static int first_target(int tg)
{
    if (tg == TG_FOE) {
        for (int i = NHERO; i < NF; i++)
            if (alive(i)) return i;
        return -1;
    }
    for (int i = 0; i < NHERO; i++)
        if (tg == TG_DEAD ? (S.f[i].hp <= 0) : alive(i)) return i;
    return -1;
}

static int count_targets(int tg)
{
    int n = 0;
    if (tg == TG_FOE) return foes_alive();
    for (int i = 0; i < NHERO; i++) n += tg == TG_DEAD ? (S.f[i].hp <= 0) : alive(i);
    return n;
}

/* after picking a move: a target, or straight on */
static void want_target(uint8_t kind, uint8_t what, int tg)
{
    if (tg == TG_FOES || tg == TG_ALLIES || tg == TG_SELF) { choose(kind, what, ALL); return; }
    int n = count_targets(tg);
    if (!n) { sfx(SFX_BACK); say_line(tg == TG_DEAD ? "NOBODY HAS FALLEN" : "NO TARGET"); return; }
    if (n == 1 && tg == TG_FOE) { choose(kind, what, (uint8_t)first_target(tg)); return; }
    S.stage = CH_TARGET;
    S.cmd = kind, S.what = what, S.tgt = (uint8_t)tg;
    S.cursor = (int8_t)first_target(tg);
    sfx(SFX_TICK);
}

static bool valid_target(int i)
{
    if (i < 0 || i >= NF || !S.f[i].used) return false;
    if (S.tgt == TG_FOE) return S.f[i].foe && alive(i);
    if (S.f[i].foe) return false;
    return S.tgt == TG_DEAD ? S.f[i].hp <= 0 : alive(i);
}

/* ------------------------------------------------------------------ auto */

static float hp_ratio(int i) { return S.f[i].hpmax ? (float)S.f[i].hp / S.f[i].hpmax : 0; }

static int expected(int a, int sp)
{
    const spell_t *s = &SPELLS[sp];
    float sum = 0;
    for (int i = NHERO; i < NF; i++) {
        if (!alive(i)) continue;
        float d = (s->power + f_stat(a, ST_MAG)) * elem_mult(i, s->element);
        if (s->target == TG_FOES) sum += fminf(d * 0.75f, S.f[i].hp);
        else sum = fmaxf(sum, fminf(d, S.f[i].hp));
    }
    return (int)sum;
}

static void auto_choose(void)
{
    int a = S.chooser, h = S.f[a].id;
    hero_t *x = &W.hero[h];
    int mpmax = hero_max(h, ST_MP);
    int low = -1, dead = -1, poisoned = -1, hurt2 = 0;
    for (int i = 0; i < NHERO; i++) {
        if (S.f[i].hp <= 0) { if (dead < 0) dead = i; continue; }
        if (low < 0 || hp_ratio(i) < hp_ratio(low)) low = i;
        if (hp_ratio(i) < 0.6f) hurt2++;
        if (W.hero[S.f[i].id].poison && poisoned < 0) poisoned = i;
    }
#define CAN(sp) (hero_knows(h, sp) && x->mp >= SPELLS[sp].mp)
    if (dead >= 0) {
        if (h == HERO_WREN && CAN(SP_REKINDLE)) { choose(A_SPELL, SP_REKINDLE, (uint8_t)dead); return; }
        if (W.items[IT_FEATHER] && (S.boss || heroes_alive() == 1 || foes_alive() > 1)) {
            choose(A_ITEM, IT_FEATHER, (uint8_t)dead);
            return;
        }
    }
    if (h == HERO_WREN) {
        if (hurt2 >= 2 && CAN(SP_HYMN)) { choose(A_SPELL, SP_HYMN, ALL); return; }
        if (low >= 0 && hp_ratio(low) < 0.5f && CAN(SP_MEND)) { choose(A_SPELL, SP_MEND, (uint8_t)low); return; }
        if (poisoned >= 0 && CAN(SP_CLEANSE)) { choose(A_SPELL, SP_CLEANSE, (uint8_t)poisoned); return; }
        if (S.boss && CAN(SP_AEGIS) && !S.f[a].aegis) { choose(A_SPELL, SP_AEGIS, ALL); return; }
    }
    bool wren_can = alive(HERO_WREN) && W.hero[HERO_WREN].mp >= SPELLS[SP_MEND].mp;
    if (low >= 0 && hp_ratio(low) < 0.3f && W.items[IT_TONIC] && (!wren_can || h == HERO_WREN)) {
        choose(A_ITEM, IT_TONIC, (uint8_t)low);
        return;
    }
    bool spend = S.boss || x->mp >= mpmax / 3;
    if (h == HERO_SABLE) {
        if (S.boss && x->mp < mpmax / 6 && W.items[IT_DEW]) { choose(A_ITEM, IT_DEW, (uint8_t)a); return; }
        int best = 0, bd = 0;
        uint8_t sp[8];
        int n = known_spells(h, sp);
        for (int i = 0; i < n; i++) {
            if (!CAN(sp[i]) || !spend) continue;
            int d = expected(a, sp[i]);
            if (d > bd) bd = d, best = sp[i];
        }
        if (best) {
            int t = -1;
            if (SPELLS[best].target == TG_FOE) {   /* the foe it hurts most */
                int bt = 0;
                for (int i = NHERO; i < NF; i++)
                    if (alive(i)) {
                        int d = (int)(elem_mult(i, SPELLS[best].element) * 100) * 1000 + 999 - gfx_mini(S.f[i].hp, 999);
                        if (t < 0 || d > bt) bt = d, t = i;
                    }
            }
            choose(A_SPELL, (uint8_t)best, t < 0 ? ALL : (uint8_t)t);
            return;
        }
    }
    if (h == HERO_BRAM) {
        if (S.boss && CAN(SP_RALLY) && !S.f[a].rally) { choose(A_SPELL, SP_RALLY, ALL); return; }
        if (foes_alive() >= 2 && CAN(SP_CLEAVE) && spend) { choose(A_SPELL, SP_CLEAVE, ALL); return; }
        if (S.boss && CAN(SP_SUNDER)) { choose(A_SPELL, SP_SUNDER, (uint8_t)first_target(TG_FOE)); return; }
    }
    if (h == HERO_WREN && CAN(SP_LIGHT) && spend)
        for (int i = NHERO; i < NF; i++)
            if (alive(i) && (ENEMIES[S.f[i].id].weak & ELB(EL_HOLY))) { choose(A_SPELL, SP_LIGHT, (uint8_t)i); return; }
#undef CAN
    int t = -1;   /* the weakest foe */
    for (int i = NHERO; i < NF; i++)
        if (alive(i) && (t < 0 || S.f[i].hp < S.f[t].hp)) t = i;
    choose(A_FIGHT, 0, (uint8_t)(t < 0 ? NHERO : t));
}

/* ------------------------------------------------------------------ the foes' turns */

static void foe_ready(int i)
{
    const enemy_t *e = &ENEMIES[S.f[i].id];
    int r = rndi(100), skill = FS_NONE;
    if (e->skill && r < e->skill_pct) skill = e->skill;
    else if (e->skill2 && r < e->skill_pct + 20) skill = e->skill2;
    int t = any_hero();
    enqueue((action_t){A_FOE, (uint8_t)i, (uint8_t)skill, (uint8_t)(t < 0 ? 0 : t)});
}

/* ------------------------------------------------------------------ the public part */

void battle_start(const uint8_t *foes, int n, bool boss)
{
    memset(&S, 0, sizeof(S));
    S.result = -1;
    S.chooser = -1;
    S.boss = boss;
    S.zone = (uint8_t)zone_here();
    S.drop = -1;
    for (int h = 0; h < NHERO; h++) {
        fighter_t *f = hero_f(h);
        f->used = true, f->foe = false, f->id = (uint8_t)h;
        f->hpmax = (int16_t)hero_max(h, ST_HP);
        f->hp = W.hero[h].hp;
        f->gauge = rndf() * 0.5f;
        f->x = hero_col_x(h), f->y = STRIP_Y + 11;
    }
    S.nfoe = n > MAXFOE ? MAXFOE : n;
    for (int k = 0; k < S.nfoe; k++) {
        fighter_t *f = &S.f[NHERO + k];
        f->used = true, f->foe = true, f->id = foes[k];
        f->hpmax = f->hp = (int16_t)ENEMIES[foes[k]].hp;
        f->gauge = rndf() * 0.4f;
        f->size = art_foe(foes[k], f->img);
        f->x = LC + (k - (S.nfoe - 1) / 2.0f) * 46;
        f->y = FOE_Y + (f->size > FOE_W ? 2 : 0);
    }
    char t[40];
    if (boss) snprintf(t, sizeof(t), "%s!", ENEMIES[foes[0]].name);
    else if (S.nfoe == 1) snprintf(t, sizeof(t), "A %s APPEARS!", ENEMIES[foes[0]].name);
    else snprintf(t, sizeof(t), "MONSTERS APPEAR!");
    say_line(t);
}

void battle_step(float dt)
{
    S.t += dt;
    for (int i = 0; i < NF; i++) {
        fighter_t *f = &S.f[i];
        if (f->fx_t > 0) f->fx_t -= dt;
        if (f->hit_t > 0) f->hit_t -= dt;
        if (f->act_t > 0) f->act_t -= dt;
        if (f->die_t > 0) f->die_t -= dt;
        if (f->pop_t > 0) f->pop_t -= dt;
    }
    if (S.line_t > 0) S.line_t -= dt;
    if (S.coop_t > 0) S.coop_t -= dt;
    if (S.result < 0 && (!foes_alive() || !heroes_alive())) check_end();
    if (S.result >= 0) {
        S.end_t += dt;
        float wait = S.result == 0 ? 1.0f : S.result == 1 ? 1.4f : 0.6f;
        if (!S.reported && S.end_t > wait && !S.busy) {
            S.reported = true;
            game_battle_over(S.result, S.exp, S.gold, S.drop);
        }
        if (S.busy && (S.cur_t += dt) > S.cur_len) S.busy = false;
        return;
    }
    /* the move playing now */
    if (S.busy) {
        S.cur_t += dt;
        if (!S.applied && S.cur_t > 0.3f) { S.applied = true; apply_move(); }
        if (S.cur_t > S.cur_len) end_move();
    } else if (S.nq) {
        start_move();
    }
    if (S.result >= 0) return;
    /* the chooser fell (Active mode): give up the choice */
    if (S.chooser >= 0 && !alive(S.chooser)) {
        S.f[S.chooser].queued = false;
        done_choosing();
    }
    /* next hero to choose */
    if (S.chooser < 0) {
        while (S.nrq) {
            int h = S.rq[0];
            memmove(S.rq, S.rq + 1, sizeof(S.rq[0]) * (size_t)(S.nrq - 1));
            S.nrq--;
            if (!alive(h)) { S.f[h].queued = false; continue; }
            S.chooser = (int8_t)h;
            S.stage = CH_CMD;
            S.f[h].guard = false;
            if (!W.autob) sfx(SFX_TICK);
            break;
        }
    }
    /* AUTO picks for whoever is waiting, however it was switched on */
    if (S.chooser >= 0 && S.stage == CH_CMD && W.autob) auto_choose();
    /* time: in Wait mode it stands still while you choose */
    if (S.chooser >= 0 && !W.battle_active) return;
    for (int i = 0; i < NF; i++) {
        fighter_t *f = &S.f[i];
        if (!alive(i) || f->queued) continue;
        float rate = (f_stat(i, ST_SPD) + 30) / 60.0f;
        if (f->foe && S.boss) rate *= 1.25f;
        f->gauge += rate * dt;
        if (f->gauge < 1) continue;
        f->gauge = 1;
        f->queued = true;
        if (f->foe) foe_ready(i);
        else if (S.nrq < NHERO) S.rq[S.nrq++] = (int8_t)i;
    }
}

static int foe_at(float x, float y)
{
    for (int i = NHERO; i < NF; i++) {
        const fighter_t *f = &S.f[i];
        if (!alive(i)) continue;
        int r = f->size;   /* drawn at twice its size: half-width = size */
        if (fabsf(x - f->x) < r * 0.8f + 4 && fabsf(y - f->y) < r * 0.9f + 4) return i;
    }
    return -1;
}

static int hero_at(float x, float y)
{
    if (y < STRIP_Y - 8) return -1;
    for (int h = 0; h < NHERO; h++)
        if (fabsf(x - hero_col_x(h)) < 17) return h;
    return -1;
}

void battle_tap(float x, float y)
{
    if (S.result >= 0) return;
    if (S.chooser < 0) {
        if (W.autob) { W.autob = false; banner("AUTO OFF", 1.0f); sfx(SFX_BACK); }
        return;
    }
    int h = S.f[S.chooser].id;
    switch (S.stage) {
    case CH_CMD: {
        int c = cmd_cell(x, y);
        switch (c) {
        case C_FIGHT: want_target(A_FIGHT, 0, TG_FOE); break;
        case C_MAGIC:
            if (has_spells(h)) { S.stage = CH_SPELL; sfx(SFX_OK); }
            else sfx(SFX_BACK);
            break;
        case C_ITEM:
            if (any_items()) { S.stage = CH_ITEM; sfx(SFX_OK); }
            else sfx(SFX_BACK);
            break;
        case C_GUARD:
            S.f[S.chooser].guard = true;
            S.f[S.chooser].queued = false;
            S.f[S.chooser].gauge = 0;
            S.f[S.chooser].fx = FX_BUFF, S.f[S.chooser].fx_t = 0.4f;
            done_choosing();
            sfx(SFX_GUARD);
            break;
        case C_RUN:
            if (S.boss) { say_line("NO ESCAPE!"); sfx(SFX_BACK); break; }
            choose(A_RUN, 0, 0);
            break;
        case C_AUTO:
            W.autob = true;
            banner("AUTO ON", 1.0f);
            auto_choose();
            break;
        default:
            break;
        }
        break;
    }
    case CH_SPELL: {
        uint8_t sp[8];
        int n = known_spells(h, sp);
        int c = grid_cell(x, y, n + 1);
        if (c < 0 || c == n) { S.stage = CH_CMD; sfx(SFX_BACK); break; }
        const spell_t *s = &SPELLS[sp[c]];
        if (W.hero[h].mp < s->mp) { sfx(SFX_BACK); say_line("NOT ENOUGH MP"); break; }
        want_target(A_SPELL, sp[c], s->target);
        break;
    }
    case CH_ITEM: {
        int c = grid_cell(x, y, IT_COUNT + 1);
        if (c < 0 || c == IT_COUNT) { S.stage = CH_CMD; sfx(SFX_BACK); break; }
        if (!W.items[c]) { sfx(SFX_BACK); break; }
        want_target(A_ITEM, (uint8_t)c, ITEMS[c].target);
        break;
    }
    case CH_TARGET: {
        int t = S.tgt == TG_FOE ? foe_at(x, y) : hero_at(x, y);
        if (valid_target(t)) choose(S.cmd, S.what, (uint8_t)t);
        else { S.stage = S.cmd == A_SPELL ? CH_SPELL : S.cmd == A_ITEM ? CH_ITEM : CH_CMD; sfx(SFX_BACK); }
        break;
    }
    }
}

void battle_boot(bool hold)
{
    if (S.result >= 0) return;
    if (hold) {
        W.autob = !W.autob;
        banner(W.autob ? "AUTO ON" : "AUTO OFF", 1.0f);
        sfx(W.autob ? SFX_OK : SFX_BACK);
        if (W.autob && S.chooser >= 0) auto_choose();
        return;
    }
    if (S.chooser < 0) return;
    if (S.stage == CH_TARGET) {   /* the one it points at (or, if that one is gone, the first there is) */
        if (!valid_target(S.cursor)) S.cursor = (int8_t)first_target(S.tgt);
        if (valid_target(S.cursor)) choose(S.cmd, S.what, (uint8_t)S.cursor);
        else S.stage = S.cmd == A_SPELL ? CH_SPELL : S.cmd == A_ITEM ? CH_ITEM : CH_CMD, sfx(SFX_BACK);
        return;
    }
    if (S.stage != CH_CMD) { S.stage = CH_CMD; sfx(SFX_BACK); return; }
    int t = first_target(TG_FOE);   /* a quick attack on the first foe */
    if (t >= 0) choose(A_FIGHT, 0, (uint8_t)t);
}

bool battle_busy(void) { return S.result < 0; }
int battle_ready_hero(void) { return S.chooser >= 0 ? S.f[S.chooser].id : -1; }
bool battle_choosing(void) { return S.chooser >= 0; }

int battle_frame_ms(void)
{
    if (S.busy || S.result >= 0 || S.coop_t > 0) return 16;
    for (int i = 0; i < NF; i++)
        if (S.f[i].fx_t > 0 || S.f[i].pop_t > 0 || S.f[i].die_t > 0 || S.f[i].hit_t > 0) return 16;
    return S.chooser >= 0 && !W.battle_active ? 50 : 33;
}

float battle_foe_hp_frac(void)
{
    float a = 0, b = 0;
    for (int i = NHERO; i < NF; i++)
        if (S.f[i].used) a += S.f[i].hp > 0 ? S.f[i].hp : 0, b += S.f[i].hpmax;
    return b > 0 ? a / b : 0;
}

void battle_status(char *buf, int n)
{
    static const char *const ST[] = {"none", "cmd", "spell", "item", "target"};
    int k = snprintf(buf, n, "result=%d chooser=%d stage=%s q=%d foes=", S.result, S.chooser, ST[S.stage % 5], S.nq);
    for (int i = NHERO; i < NF && k < n; i++)
        if (S.f[i].used) k += snprintf(buf + k, n - k, "%s%d/%d", i > NHERO ? "," : "", S.f[i].hp, S.f[i].hpmax);
}

/* ------------------------------------------------------------------ 2.5D HD-2D Final Fantasy Battle Stage */

typedef struct { uint8_t sky0, sky1, horizon, ground, ground2, accent; bool cave; } scene_t;
static const scene_t SCENES[Z_COUNT] = {
    [Z_MEADOW] = {P_BLUE,       P_WATER_HI, P_LEAF,       P_GRASS,    P_GRASS_DK,   P_GOLD_HI,  false},
    [Z_VALE]   = {P_BLUE,       P_ICE_HI,   P_LEAF_DK,    P_GRASS,    P_LEAF,       P_GOLD_HI,  false},
    [Z_MOSS]   = {P_SHADOW,     P_STONE_DEEP,P_LEAF_DK,   P_STONE_DK, P_STONE_DEEP, P_GRASS_HI, true},
    [Z_COAST]  = {P_BLUE,       P_WATER_HI, P_WATER,      P_SAND,     P_SAND_DK,    P_ICE_HI,   false},
    [Z_TIDE]   = {P_NIGHT,      P_DEEP,     P_TEAL_DK,    P_BLUE_DK,  P_DEEP,       P_TEAL_HI,  true},
    [Z_ASH]    = {P_NIGHT,      P_RED_DK,   P_FIRE_DK,    P_DGREY,    P_STONE_DEEP, P_FIRE_HI,  false},
    [Z_CINDER] = {P_INK,        P_SHADOW,   P_RED_DK,     P_WOOD_DK,  P_STONE_DEEP, P_LAVA_HI,  true},
    [Z_SPIRE]  = {P_NIGHT,      P_PURP_DK,  P_FOG_DK,     P_FOG_DK,   P_NIGHT_HI,   P_PURP_HI,  true},
};

static void draw_scene(const band_t *B)
{
    const scene_t *s = &SCENES[S.zone % Z_COUNT];
    const int hz = 52;
    const int stage_bot = STRIP_Y + 19;   /* 3D perspective floor extends right beneath heroes' boots! */
    int sun_shift = (int)(S.t * 8.0f);

    for (int y = B->y0; y < B->y1 && y < stage_bot; y++) {
        uint8_t *row = gfx_row(B, y);
        int xa = gfx_xa[y], xb = gfx_xb[y];
        if (y < hz) {
            /* 1. Multi-layer 2.5D Parallax Horizon Vista (sky, mountains, pillars, stalactites, spire) */
            int k = y * 4 / hz;
            for (int x = xa; x < xb; x++) {
                int d = ((x & 1) << 1) | ((x ^ y) & 1);
                uint8_t c = d < k ? s->sky1 : s->sky0;
                if (!s->cave) {
                    /* Layered distant mountain peaks & tree line on horizon */
                    int m1 = hz - 8 - (int)(sinf(x * 0.06f + S.zone * 1.4f) * 9.0f + cosf(x * 0.13f) * 4.0f);
                    int m2 = hz - 3 - (int)(sinf(x * 0.11f + 2.0f) * 4.0f);
                    if (y >= m2) c = px_shade(s->horizon);
                    else if (y >= m1) c = (y - m1 < 2 && S.zone <= Z_VALE) ? P_ICE_HI : s->horizon;
                    else if (S.zone == Z_COAST && y >= hz - 12) {
                        /* Sparkling coastal ocean strip along horizon */
                        c = (((x + sun_shift) & 7) == 0 && (y & 1)) ? P_ICE_HI : P_WATER;
                    } else if (S.zone <= Z_VALE && (((x * 2 + y + sun_shift) & 63) < 9) && ((x ^ y) & 1)) {
                        c = px_warm(c);   /* diagonal golden sunbeams */
                    }
                } else {
                    /* Cavern stalactites / dungeon vaulted stone pillars / Final Boss Spire colonnade */
                    int stal = 6 + (int)(sinf(x * 0.21f + S.zone) * 5.0f + cosf(x * 0.43f) * 3.0f);
                    bool pillar = (x >= 18 && x <= 29) || (x >= LW - 30 && x <= LW - 19);
                    if (pillar && y > 10) {
                        int edge = (x <= 29) ? (x - 18) : (x - (LW - 30));
                        c = (edge <= 2) ? s->ground : (edge >= 9 ? P_INK : s->ground2);
                        if ((y & 7) == 0) c = P_INK;
                        if (S.zone == Z_SPIRE && edge == 5 && (y & 7) == 3) c = P_PURP_HI;
                    } else if (y < stal) {
                        c = px_shade(s->ground2);
                    } else if (S.zone == Z_SPIRE) {
                        /* Swirling astral beams behind Hollow King */
                        int dx = x - LC, dy = hz - y + 4;
                        if ((((abs(dx) * 3 / (dy + 4)) + (int)(S.t * 2)) & 3) == 0 && ((x + y) & 1))
                            c = P_PURP_DK;
                        else if (((x * 17 + y * 31) & 63) == 0) c = P_PURP_HI;
                    } else if (S.zone == Z_CINDER && y > hz - 12 && ((x + y) & 7) == 0) {
                        c = P_LAVA;
                    } else if (S.zone == Z_TIDE && ((x + y * 2 + sun_shift) & 31) < 3) {
                        c = P_TEAL_HI;
                    }
                }
                row[x] = c;
            }
        } else {
            /* 2. True 3D Mode-7 Perspective Foreshortened Battle Ground (horizon -> heroes' boots!) */
            int dy = y - hz + 1;
            int pz = 380 / (dy + 11);
            int row_z = pz >> 3;
            for (int x = xa; x < xb; x++) {
                int px_w = ((x - LC) * pz) >> 5;
                bool hline = (dy == 0) || ((pz & 7) == 0);
                bool vline = ((px_w + (row_z & 1) * 4) & 7) == 0;
                uint8_t c;
                if (s->cave || S.zone == Z_ASH) {
                    /* 3D Perspective Dungeon Flagstones / Volcanic Basalt / Spire Runic Marble */
                    bool checker = ((px_w >> 3) ^ row_z) & 1;
                    c = (hline || vline) ? s->ground2 : (checker ? s->ground : px_shade(s->ground));
                    if (S.zone == Z_CINDER && hline && ((px_w + row_z) & 3) == 0) c = P_LAVA;
                    if (S.zone == Z_SPIRE && (hline || vline) && (dy > 10 && dy < 38) && abs(x - LC) < 42)
                        c = P_PURP;
                } else {
                    /* 3D Perspective Outdoor Terrain (sunlit grass tufts / sandy ripples / cobble path) */
                    bool patch = (((px_w >> 2) ^ (row_z >> 1)) & 3) == 0;
                    c = (dy == 0) ? s->ground2 : (patch ? s->ground2 : s->ground);
                    if (S.zone <= Z_VALE && abs(px_w) < 7 && !hline) c = (dy & 2) ? P_DIRT : P_DIRT_HI;
                    if (S.zone == Z_COAST && dy < 7 && ((px_w + sun_shift) & 5) == 0) c = P_WATER_HI;
                    /* Sweeping sunlit golden highlight on outdoor battleground */
                    if (S.zone <= Z_VALE && (((x * 2 + y + sun_shift) & 63) < 10) && ((x ^ y) & 1))
                        c = px_warm(c);
                }
                /* Subtle perspective horizon depth fog */
                if (dy < 6 && (dy < 3 || ((x + y) & 1))) c = px_shade(c);
                row[x] = c;
            }
        }
    }
    /* Ambient floating battle particles (golden motes, embers, spores, void wisps) */
    for (int i = 0; i < 6; i++) {
        int mx = 18 + (int)fmodf((float)(i * 29) + S.t * (7.0f + (i & 3) * 2.0f), 118.0f);
        int my = 12 + (int)fmodf((float)(i * 19) - S.t * (5.0f + (i & 1) * 3.0f) + 600.0f, 82.0f);
        if (my >= B->y0 && my < B->y1) pset(B, mx, my, (i & 1) ? s->accent : P_WHITE);
    }
}

static void draw_fx(const band_t *B, const fighter_t *f)
{
    if (f->fx_t <= 0) return;
    float p = 1 - f->fx_t / 0.5f;   /* 0 -> 1 */
    int cx = (int)f->x, cy = (int)f->y, r = f->foe ? f->size : 11;
    switch (f->fx) {
    case FX_SLASH:
    case FX_BITE: {
        /* Classic sweeping Final Fantasy diagonal sword crescent + impact burst */
        int n = (int)(p * 2.6f * r);
        for (int k = 0; k < n; k++) {
            int x = cx - r + k, y = cy - r + k;
            pset(B, x, y, P_WHITE);
            pset(B, x + 1, y, f->fx == FX_BITE ? P_RED_HI : P_ICE_HI);
            pset(B, x, y + 1, f->fx == FX_BITE ? P_RED : P_GOLD_HI);
            if (f->fx == FX_BITE) pset(B, x + 6, y - 6, P_WHITE);
        }
        if (p > 0.35f) ring_circle(B, cx, cy, (int)((p - 0.35f) * r * 1.4f), P_WHITE);
        break;
    }
    case FX_FIRE:
        warm_glow(B, cx, cy + 4, (int)(r * 1.3f), true);
        for (int k = 0; k < 12; k++) {
            int x = cx - r + (k * 37 % (2 * r + 1)), y = cy + r / 2 - (int)(p * r * 1.6f) - (k * 13 % 11);
            fill_rect(B, x - 1, y, 4, 4, k & 1 ? P_FIRE : P_FIRE_HI);
            pset(B, x, y + 1, P_WHITE);
        }
        ring_circle(B, cx, cy + 6, (int)(p * r * 1.1f), P_FIRE_HI);
        break;
    case FX_ICE:
        for (int k = 0; k < 8; k++) {
            float a = k * 0.785f + p * 2.2f;
            int x = cx + (int)(cosf(a) * r * (1.2f - p * 0.7f)), y = cy + (int)(sinf(a) * r * (1.1f - p * 0.6f));
            fill_rect(B, x - 1, y - 3, 3, 7, P_ICE);
            fill_rect(B, x - 3, y - 1, 7, 3, P_ICE_HI);
            pset(B, x, y, P_WHITE);
        }
        break;
    case FX_BOLT: {
        warm_glow(B, cx, cy, r, true);
        int x = cx, y = cy - r - 32;
        for (int k = 0; k < 9 && y < cy + r * p + 4; k++) {
            int nx = x + ((k & 1) ? 7 : -7), ny = y + 7;
            for (int j = 0; j < 7; j++) {
                int px = x + (nx - x) * j / 7, py = y + j;
                fill_rect(B, px - 2, py, 5, 1, P_GOLD);
                fill_rect(B, px - 1, py, 3, 1, P_GOLD_HI);
                pset(B, px, py, P_WHITE);
            }
            x = nx, y = ny;
        }
        break;
    }
    case FX_HOLY:
        /* Descending cathedral pillar of golden-white light + radiant shockwave */
        warm_glow(B, cx, cy, (int)(r * 1.5f), true);
        fill_rect(B, cx - 4, 6, 9, cy + r / 2, P_GOLD_HI);
        fill_rect(B, cx - 2, 6, 5, cy + r / 2, P_WHITE);
        for (int k = 0; k < 8; k++) {
            float a = k * 0.785f + p * 1.5f;
            int len = (int)(p * r * 1.4f);
            for (int j = len / 3; j < len; j++) pset(B, cx + (int)(cosf(a) * j), cy + (int)(sinf(a) * j), P_WHITE);
        }
        ring_circle(B, cx, cy, (int)(p * r * 1.2f), P_GOLD_HI);
        break;
    case FX_HEAL:
        warm_glow(B, cx, cy, 13, true);
        for (int k = 0; k < 8; k++) {
            int x = cx - 10 + k * 3, y = cy + 8 - (int)(p * 20) - (k * 5 % 7);
            fill_rect(B, x, y - 1, 1, 3, P_HEAL);
            fill_rect(B, x - 1, y, 3, 1, P_HEAL);
            pset(B, x, y, P_WHITE);
        }
        break;
    case FX_DARK:
        ring_circle(B, cx, cy, (int)((1 - p) * r * 1.3f) + 2, P_PURP_HI);
        ring_circle(B, cx, cy, (int)((1 - p) * r * 0.85f) + 1, P_PURP);
        ring_circle(B, cx, cy, (int)(p * r * 0.9f) + 1, P_RED_HI);
        break;
    case FX_POISON:
        for (int k = 0; k < 6; k++) {
            int x = cx - 8 + k * 3, y = cy + 4 - (int)(p * 15) - (k * 3 % 5);
            fill_circle(B, x, y, 1 + (k & 1), P_PURP_HI);
        }
        break;
    case FX_BUFF:
        warm_glow(B, cx, cy, 12, true);
        ring_circle(B, cx, cy, (int)(p * r * 1.4f) + 3, P_GOLD_HI);
        break;
    }
}

/* a foe dissolving: fewer of its pixels each frame */
static void blit_dissolve(const band_t *B, const fighter_t *f, int x0, int y0, float keep)
{
    int s = f->size, thr = (int)(keep * 16);
    for (int y = 0; y < s * 2; y++) {
        int py = y0 + y;
        if (py < B->y0 || py >= B->y1) continue;
        for (int x = 0; x < s * 2; x++) {
            uint8_t c = f->img[(y / 2) * s + x / 2];
            if (!c || (((x * 7 + y * 13) ^ (x >> 1) * 3) & 15) >= thr) continue;
            pset(B, x0 + x, py, (x + y) & 1 ? c : P_RED_HI);
        }
    }
}

static void draw_foes(const band_t *B)
{
    for (int i = NHERO; i < NF; i++) {
        const fighter_t *f = &S.f[i];
        if (!f->used) continue;
        int s = f->size;
        int bob = (f->hp > 0) ? (int)lroundf(sinf(S.t * 2.8f + i * 1.3f)) : 0;
        int x0 = (int)f->x - s, y0 = (int)f->y - s + bob;
        int foot_y = (int)f->y + s - 2;
        if (y0 - 8 >= B->y1 || foot_y + 10 <= B->y0) continue;
        if (f->hp <= 0) {
            if (f->die_t > 0) blit_dissolve(B, f, x0, y0, f->die_t / 0.5f);
            continue;
        }
        /* Grounded 2.5D translucent cast shadow + dramatic boss aura on the 3D battle floor */
        shade_ellipse(B, (int)f->x + 1, foot_y, s - 3, gfx_maxi(3, s / 5));
        if (S.boss) {
            if (S.zone == Z_SPIRE) ring_circle(B, (int)f->x, foot_y - 1, s - 2 + (int)(sinf(S.t * 4) * 2), P_PURP_HI);
            else warm_glow(B, (int)f->x, foot_y - 2, s, true);
        }
        if (f->act_t > 0) y0 += 5;
        if (f->hit_t > 0) x0 += ((int)(f->hit_t * 40) & 1) ? 2 : -2;
        if (f->hit_t > 0.15f) blit_img_tint(B, f->img, s, s, x0, y0, 2, false, P_WHITE);
        else blit_img(B, f->img, s, s, x0, y0, 2, false);
    }
}

static void draw_pops(const band_t *B)
{
    for (int i = 0; i < NF; i++) {
        const fighter_t *f = &S.f[i];
        if (f->pop_t <= 0) continue;
        char t[12];
        if (f->pop_miss) snprintf(t, sizeof(t), "MISS");
        else snprintf(t, sizeof(t), "%d", f->pop);
        int rise = (int)((0.9f - f->pop_t) * 14);
        int w = text_width(t, 1), x = (int)f->x - w / 2;
        /* a hero's rises over their sprite, staying below the message line */
        int y = f->foe ? (int)f->y - 6 - rise : STRIP_Y + 6 - rise * 2 / 3;
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++)
                if (dx || dy) draw_text(B, t, x + dx, y + dy, P_INK, 1);
        draw_text(B, t, x, y, f->pop_col, 1);
    }
}

static void draw_strip(const band_t *B)
{
    const int win_y = STRIP_Y + 19;   /* Final Fantasy ATB status window sits neatly below heroes' boots! */
    if (B->y1 <= STRIP_Y - 10) return;

    /* 1. Classic Final Fantasy Royal-Blue Beveled Status Bar beneath the 3D battle stage */
    if (B->y1 > win_y) {
        static const uint8_t GRAD[4] = {P_WIN_TOP, P_PANEL_HI, P_PANEL, P_WIN_BOT};
        for (int y = gfx_maxi(B->y0, win_y); y < B->y1; y++) {
            if (y == win_y) { hspan(B, y, gfx_xa[y], gfx_xb[y], P_INK); continue; }
            if (y == win_y + 1) { hspan(B, y, gfx_xa[y], gfx_xb[y], P_PANEL_EDGE); continue; }
            int r = y - (win_y + 2);
            int t = clampi(r * 12 / 42, 0, 11);
            int band = t >> 2, frac = t & 3;
            uint8_t c0 = GRAD[band], c1 = GRAD[band + 1];
            uint8_t *row = gfx_row(B, y);
            for (int x = gfx_xa[y]; x < gfx_xb[y]; x++) {
                int d = ((x & 1) << 1) | ((x ^ y) & 1);
                row[x] = d < frac ? c1 : c0;
            }
        }
    }

    /* 2. Grounded Heroes standing ON the 3D Mode-7 battle stage + FF ATB stats below */
    for (int h = 0; h < NHERO; h++) {
        const fighter_t *f = &S.f[h];
        int x = hero_col_x(h), y = STRIP_Y + 2;
        bool down = f->hp <= 0, me = S.chooser == h;
        /* Step forward onto the 3D battle floor when ready or attacking! */
        if (f->act_t > 0 || me) y -= 4;
        int frame = f->act_t > 0 ? 1 : 0;
        if (f->hit_t > 0) x += ((int)(f->hit_t * 40) & 1) ? 1 : -1;

        /* Real translucent Bank-1 ground shadow on the 3D stage beneath each hero */
        shade_ellipse(B, x + 1, y + 15, 7, 2);
        if (me && !down) warm_glow(B, x, y + 10, 11, true);

        if (down) blit_img_tint(B, art_hero[h][0], 16, 16, x - 8, y + 3, 1, false, P_DGREY);
        else if (f->hit_t > 0.15f) blit_img_tint(B, art_hero[h][frame], 16, 16, x - 8, y, 1, false, P_WHITE);
        else blit_img(B, art_hero[h][frame], 16, 16, x - 8, y, 1, false);

        if (me) {   /* Active turn: pulsing golden indicator above hero */
            int ay = y - 6 + (((int)(S.t * 6) & 1) ? 1 : 0);
            for (int k = 0; k < 4; k++) hspan(B, ay + k, x - 3 + k, x + 4 - k, P_SEL);
        }
        if ((f->guard || f->aegis) && !down) ring_circle(B, x, y + 8, 9, P_BLUE_HI);
        if (f->rally && !down) pset(B, x + ((int)(S.t * 16 + h) & 7) - 3, y + 2, P_GOLD_HI);
        if (W.hero[h].poison && !down) fill_rect(B, x - 10, y + 2, 3, 3, P_PURP_HI);

        /* Crisp shadowed HP / HP-bar / ATB-gauge / MP inside the FF blue window */
        char t[8];
        snprintf(t, sizeof(t), "%d", f->hp);
        float r = f->hpmax ? (float)f->hp / f->hpmax : 0;
        uint8_t col = down ? P_GREY : r < 0.25f ? P_HP_LOW : P_TEXT;
        int tx = x - text_width(t, 1) / 2;
        draw_text(B, t, tx + 1, STRIP_Y + 23, P_INK, 1);
        draw_text(B, t, tx, STRIP_Y + 22, col, 1);
        draw_bar(B, x - 13, STRIP_Y + 31, 26, 2, r, r < 0.25f ? P_HP_LOW : P_HP, P_WIN_BOT);
        draw_bar(B, x - 13, STRIP_Y + 34, 26, 2, f->gauge, f->gauge >= 1 ? P_ATB_FULL : P_ATB, P_WIN_BOT);
        snprintf(t, sizeof(t), "%d", W.hero[h].mp);
        tx = x - text_width(t, 1) / 2;
        draw_text(B, t, tx + 1, STRIP_Y + 39, P_INK, 1);
        draw_text(B, t, tx, STRIP_Y + 38, P_ICE_HI, 1);
    }
}

static void draw_commands(const band_t *B)
{
    int h = S.f[S.chooser].id;
    char t[24];
    if (S.stage == CH_CMD) {
        if (B->y1 <= CMD_Y0 - 12 || B->y0 >= CMD_Y0 + 2 * CMD_DY + 2) return;
        /* Classic Final Fantasy beveled royal-blue tabs & command window */
        int nw = text_width(CLASSES[h].name, 1) + 10;
        snprintf(t, sizeof(t), "MP %d", W.hero[h].mp);
        int mw = text_width(t, 1) + 10, right = CMD_X0 + 3 * CMD_BW + 7;
        draw_ff_window(B, CMD_X0 + 3, CMD_Y0 - 12, nw, 12, P_GOLD);
        draw_ff_window(B, right - 3 - mw, CMD_Y0 - 12, mw, 12, 0);
        draw_ff_window(B, CMD_X0 - 3, CMD_Y0 - 3, 3 * CMD_BW + 10, 2 * CMD_DY + 4, 0);
        draw_text(B, CLASSES[h].name, CMD_X0 + 8, CMD_Y0 - 9, P_GOLD_HI, 1);
        draw_text(B, t, right - mw + 2, CMD_Y0 - 9, P_ICE_HI, 1);
        static const char *const CMDS[6] = {"FIGHT", "MAGIC", "ITEM", "GUARD", "RUN", "AUTO"};
        for (int c = 0; c < 6; c++) {
            const char *name = c == C_MAGIC && h == HERO_BRAM ? "SKILL" : CMDS[c];
            bool off = (c == C_MAGIC && !has_spells(h)) || (c == C_ITEM && !any_items()) || (c == C_RUN && S.boss);
            int x = CMD_X0 + (c % 3) * (CMD_BW + 2), y = CMD_Y0 + (c / 3) * CMD_DY;
            draw_ff_window(B, x, y, CMD_BW, CMD_BH, c == C_FIGHT ? P_SEL : 0);
            int tx = x + CMD_BW / 2 - text_width(name, 1) / 2;
            if (c == C_FIGHT) draw_ff_cursor(B, x - 3, y + 4);
            draw_text(B, name, tx + 1, y + 5, P_INK, 1);
            draw_text(B, name, tx, y + 4, off ? P_TEXT_DIM : P_TEXT, 1);
        }
        return;
    }
    if (S.stage == CH_SPELL || S.stage == CH_ITEM) {
        uint8_t spx[8];
        int cells = S.stage == CH_SPELL ? gfx_mini(known_spells(h, spx) + 1, 8) : IT_COUNT + 1;
        int rows = (cells + 1) / 2;
        if (B->y1 <= GRID_Y0 - 14 || B->y0 >= GRID_Y0 + rows * GRID_DY + 2) return;
        draw_ff_window(B, GRID_X0 - 4, GRID_Y0 - 14, 2 * GRID_BW + 10, rows * GRID_DY + 13, 0);
        snprintf(t, sizeof(t), "%s  MP %d", CLASSES[h].name, W.hero[h].mp);
        draw_text(B, t, LC - text_width(t, 1) / 2, GRID_Y0 - 11, P_GOLD_HI, 1);
        if (S.stage == CH_SPELL) {
            uint8_t sp[8];
            int n = known_spells(h, sp);
            for (int i = 0; i < n; i++) {
                bool ok = W.hero[h].mp >= SPELLS[sp[i]].mp;
                snprintf(t, sizeof(t), "%d MP", SPELLS[sp[i]].mp);
                draw_grid(B, i, SPELLS[sp[i]].name, ok ? P_TEXT : P_TEXT_DIM, false);
                int x = GRID_X0 + (i & 1) * (GRID_BW + 2), y = GRID_Y0 + (i / 2) * GRID_DY;
                draw_text(B, t, x + GRID_BW / 2 - text_width(t, 1) / 2 + 1, y + 12, P_INK, 1);
                draw_text(B, t, x + GRID_BW / 2 - text_width(t, 1) / 2, y + 11, ok ? P_ICE_HI : P_TEXT_DIM, 1);
            }
            if (n < 8) draw_grid(B, n, "BACK", P_SEL, false);
        } else {
            for (int i = 0; i < IT_COUNT; i++) {
                draw_grid(B, i, ITEMS[i].tag, W.items[i] ? P_TEXT : P_TEXT_DIM, false);
                int x = GRID_X0 + (i & 1) * (GRID_BW + 2), y = GRID_Y0 + (i / 2) * GRID_DY;
                snprintf(t, sizeof(t), "x%d", W.items[i]);
                draw_text(B, t, x + GRID_BW / 2 - text_width(t, 1) / 2, y + 11, W.items[i] ? P_GOLD : P_TEXT_DIM, 1);
            }
            draw_grid(B, IT_COUNT, "BACK", P_SEL, false);
        }
        return;
    }
    if (S.stage == CH_TARGET && ((int)(S.t * 4) & 1) == 0 && S.cursor >= 0) {
        const fighter_t *f = &S.f[S.cursor];
        int x = (int)f->x, y = f->foe ? (int)f->y - f->size - 7 : STRIP_Y - 9;
        for (int k = 0; k < 5; k++) hspan(B, y + k, x - 4 + k, x + 5 - k, P_SEL);
    }
}

void battle_draw(const band_t *B)
{
    draw_scene(B);
    draw_foes(B);
    for (int i = 0; i < NF; i++)
        if (S.f[i].used) draw_fx(B, &S.f[i]);
    /* the line between foes and heroes */
    const char *line = NULL;
    char t[40];
    if (S.line_t > 0) line = S.line;
    else if (S.stage == CH_TARGET) line = S.tgt == TG_FOE ? "TAP A FOE" : S.tgt == TG_DEAD ? "WHO? (FALLEN)" : "TAP A HERO";
    else if (W.autob && S.result < 0) line = "AUTO  (TAP: STOP)";
    else if (S.chooser >= 0 && S.stage == CH_CMD) {
        snprintf(t, sizeof(t), "%s'S TURN", CLASSES[S.f[S.chooser].id].name);
        line = t;
    }
    if (line) draw_label(B, line, LINE_Y, P_WHITE, 1);
    draw_strip(B);
    draw_pops(B);
    if (S.chooser >= 0 && S.result < 0) draw_commands(B);
    /* Top co-op HUD & assist toast: always in clear sky above foes, never hidden by command box */
    if (S.coop_t > 0 && B->y0 < 22 && B->y1 > 9) {
        int w = text_width(S.coop_line, 1) + 8;
        draw_box(B, LC - w / 2, 10, w, 11, P_INK, S.coop_col);
        draw_text(B, S.coop_line, LC - text_width(S.coop_line, 1) / 2, 12, S.coop_col, 1);
    } else if (W.mp.linked && S.result < 0 && B->y0 < 21) {
        bool raid = W.mp.peer_valid && W.mp.in_battle;
        draw_label(B, raid ? "2P RAID!" : "2P CO-OP", 12, raid ? P_GOLD_HI : P_TEAL_HI, 1);
    }
}

void battle_get_foes(uint8_t foes[MAXFOE], bool *boss)
{
    *boss = S.boss;
    for (int i = 0; i < MAXFOE; i++) {
        const fighter_t *f = &S.f[NHERO + i];
        foes[i] = (f->used && f->hp > 0) ? f->id : 255;
    }
}

bool battle_coop_strike(int element, int dmg, int hero_id, bool all_foes)
{
    if (S.result >= 0 || foes_alive() == 0 || heroes_alive() == 0 || dmg <= 0) return false;
    uint8_t fx = element == EL_NONE ? FX_SLASH : elem_fx(element);
    bool hit_any = false;
    if (all_foes) {
        for (int i = NHERO; i < NF; i++) {
            if (!alive(i)) continue;
            int d = (int)lroundf(fmaxf(1, dmg * elem_mult(i, element)));
            hurt(i, d, fx);
            hit_any = true;
        }
    } else {
        int t = any_foe();
        if (t >= 0) {
            int d = (int)lroundf(fmaxf(1, dmg * elem_mult(t, element)));
            hurt(t, d, fx);
            hit_any = true;
        }
    }
    if (!hit_any) return false;
    sfx(element == EL_FIRE ? SFX_FIRE : element == EL_ICE ? SFX_ICE : element == EL_BOLT ? SFX_BOLT :
        element == EL_HOLY ? SFX_HOLY : SFX_HIT);
    const char *hn = CLASSES[(hero_id >= 0 && hero_id < NHERO) ? hero_id : 0].name;
    char tx[32];
    snprintf(tx, sizeof(tx), "P2 %s ASSISTS!", hn);
    say_line(tx);
    coop_say("P2 ASSIST!", P_GOLD_HI);
    /* Ensure a killing blow by P2 immediately wins the battle & never leaves an invalid target */
    check_end();
    if (S.result < 0 && S.stage == CH_TARGET && S.tgt == TG_FOE && !valid_target(S.cursor)) {
        int nt = first_target(TG_FOE);
        if (nt >= 0) S.cursor = (int8_t)nt;
        else S.stage = CH_CMD;
    }
    return true;
}

bool battle_coop_heal(int amount, int hero_id)
{
    if (S.result >= 0 || heroes_alive() == 0 || amount <= 0) return false;
    int best = -1;
    float low = 2.0f;
    for (int i = 0; i < NHERO; i++) {
        if (!alive(i) || S.f[i].hp >= S.f[i].hpmax) continue;
        float r = (float)S.f[i].hp / gfx_maxi(1, S.f[i].hpmax);
        if (r < low) low = r, best = i;
    }
    if (best < 0) best = any_hero();
    if (best < 0) return false;
    heal(best, amount);
    sfx(SFX_HEAL);
    const char *hn = CLASSES[(hero_id >= 0 && hero_id < NHERO) ? hero_id : HERO_WREN].name;
    char tx[32];
    snprintf(tx, sizeof(tx), "P2 %s HEALS!", hn);
    say_line(tx);
    coop_say("P2 HEAL!", P_HEAL);
    return true;
}
