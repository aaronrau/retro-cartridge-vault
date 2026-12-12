// Monster Vale ultra-clean 3-button, zero-clutter Pokémon battle engine:
// Wild Catching (live % on button), Safe NPC Tamers (0 loss), and Synced 2P Wager PvP!
#include "battle.h"
#include "game_int.h"
#include <stdio.h>
#include <string.h>

battle_t B;

static uint32_t prng_next(uint32_t *s)
{
    uint32_t x = *s;
    if (!x) x = 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

static int count_alive(const mon_t *arr, int n)
{
    int c = 0;
    for (int i = 0; i < n; i++)
        if (arr[i].used && arr[i].hp > 0) c++;
    return c;
}

static int first_alive(const mon_t *arr, int n)
{
    for (int i = 0; i < n; i++)
        if (arr[i].used && arr[i].hp > 0) return i;
    return -1;
}

static void show_pop(const char *txt, uint8_t col, float secs)
{
    snprintf(B.pop, sizeof(B.pop), "%s", txt ? txt : "");
    B.pop_col = col;
    B.pop_t = secs;
}

bool battle_is_healer(uint8_t sp)
{
    if (sp >= MON_SPECIES) return false;
    uint8_t el = mon_sp_elem(sp);
    return el == EL_WATER || el == EL_LEAF;
}

int battle_catch_pct(void)
{
    if (B.type != BTYPE_WILD) return 0;
    const mon_t *f = &B.foe[0];
    int mhp = mon_max_hp(f->sp, f->lv);
    float hp_frac = (float)f->hp / (float)(mhp > 0 ? mhp : 1);
    float p = 35.0f + (1.0f - hp_frac) * 58.0f - (float)mon_sp_rarity(f->sp) * 7.0f;
    return clampi((int)(p + 0.5f), 18, 95);
}

static void copy_active_party(bool full_heal)
{
    B.my_n = 0;
    int n = W.nmon < PARTY_MAX ? W.nmon : PARTY_MAX;
    for (int i = 0; i < n; i++) {
        B.my[i] = W.box[i];
        if (full_heal) B.my[i].hp = (int16_t)mon_max_hp(B.my[i].sp, B.my[i].lv);
        B.my_n++;
    }
    int fa = first_alive(B.my, B.my_n);
    if (fa < 0 && B.my_n > 0) {
        B.my[0].hp = (int16_t)mon_max_hp(B.my[0].sp, B.my[0].lv);
        fa = 0;
    }
    B.my_cur = (uint8_t)(fa >= 0 ? fa : 0);
}

static void battle_common_init(uint8_t type, uint8_t biome)
{
    memset(&B, 0, sizeof(B));
    B.type = type;
    B.biome = biome;
    B.stage = BST_CMD;
    B.result = -1;
    B.my_bet_slot = -1;
    B.turn_no = 1;
    W.mode = MODE_BATTLE;
    W.mode_t = 0;
    W.banner_t = 0;
    game_sfx(SFX_ENCOUNTER);
}

void battle_start_wild(uint8_t sp, uint8_t lv, uint8_t biome)
{
    battle_common_init(BTYPE_WILD, biome);
    copy_active_party(false);
    B.foe_n = 1;
    B.foe_cur = 0;
    mon_make(&B.foe[0], sp, lv, false);
    dex_mark_seen(sp);
    plat_log("battle wild sp=%u lv=%u", (unsigned)sp, (unsigned)lv);
}

void battle_start_npc(int npc_id)
{
    if (npc_id < 0 || npc_id >= NPC_CNT) npc_id = 0;
    const npc_tamer_t *npc = &NPCS[npc_id];
    battle_common_init(BTYPE_NPC, npc->zone);
    B.npc_id = (uint8_t)npc_id;
    copy_active_party(false);
    B.foe_n = npc->nmon;
    if (B.foe_n > PARTY_MAX) B.foe_n = PARTY_MAX;
    for (int i = 0; i < B.foe_n; i++) {
        mon_make(&B.foe[i], npc->mon_sp[i], npc->mon_lv[i], false);
        dex_mark_seen(npc->mon_sp[i]);
    }
    B.foe_cur = 0;
    plat_log("battle npc=%d %s", npc_id, npc->name);
}

void battle_start_pvp(const mon_t peer_team[PARTY_MAX], int peer_n,
                      int my_bet_slot, const mon_t *foe_bet_mon, bool has_bet, uint32_t seed)
{
    battle_common_init(BTYPE_PVP, Z_STAR);
    copy_active_party(true);
    B.foe_n = (uint8_t)(peer_n > PARTY_MAX ? PARTY_MAX : (peer_n < 1 ? 1 : peer_n));
    for (int i = 0; i < B.foe_n; i++) {
        B.foe[i] = peer_team[i];
        B.foe[i].used = true;
        B.foe[i].hp = (int16_t)mon_max_hp(B.foe[i].sp, B.foe[i].lv);
        dex_mark_seen(B.foe[i].sp);
    }
    B.foe_cur = 0;
    B.my_bet_slot = (int8_t)my_bet_slot;
    if (foe_bet_mon && foe_bet_mon->used) B.foe_bet_mon = *foe_bet_mon;
    else memset(&B.foe_bet_mon, 0, sizeof(B.foe_bet_mon));
    B.pvp_has_bet = has_bet || (my_bet_slot >= 0) || B.foe_bet_mon.used;
    B.pvp_rng = seed ? seed : 0xCAFEBABEu;
    B.turn_no = 1;
    plat_log("battle pvp seed=%08lx bet=%d my_slot=%d foe_bet=%d",
             (unsigned long)B.pvp_rng, (int)B.pvp_has_bet, my_bet_slot, (int)B.foe_bet_mon.used);
}

static void choose_ai_act(uint8_t *out_k, uint8_t *out_arg)
{
    const mon_t *fm = &B.foe[B.foe_cur];
    *out_arg = 0;
    if (battle_is_healer(fm->sp)) {
        int mhp = mon_max_hp(fm->sp, fm->lv);
        if (fm->hp * 2 < mhp && wrandi(100) < 45) { *out_k = BACT_SPECIAL; return; }
    } else if (B.foe_cd == 0 && wrandi(100) < (B.type == BTYPE_NPC ? 45 : 28)) {
        *out_k = BACT_SPECIAL;
        return;
    }
    *out_k = BACT_ATTACK;
}

static int calc_damage(const mon_t *atk, const mon_t *def, bool power_blast, int var_pct, float *out_eff)
{
    int base_pow = (atk->lv >= 8) ? 66 : ((atk->lv >= 4) ? 50 : 38);
    if (power_blast) base_pow = (base_pow * 145) / 100;
    float a = (float)mon_atk(atk->sp, atk->lv);
    float d = (float)mon_def(def->sp, def->lv);
    float eff = elem_eff(mon_sp_elem(atk->sp), mon_sp_elem(def->sp));
    if (out_eff) *out_eff = eff;
    float raw = ((float)base_pow * 0.45f) * (a / (d * 0.72f + 4.0f)) * eff * ((float)var_pct / 100.0f);
    int dmg = (int)(raw + 0.5f);
    if (dmg < 4) dmg = 4;
    return dmg;
}

static uint8_t s_host_var = 95, s_join_var = 95;

static void start_round_play(void)
{
    bool my_pri = (B.my_act_k == BACT_SWITCH || B.my_act_k == BACT_CATCH || B.my_act_k == BACT_RUN);
    bool foe_pri = (B.foe_act_k == BACT_SWITCH);

    bool my_first = true;
    if (B.type == BTYPE_PVP) {
        uint32_t r0 = prng_next(&B.pvp_rng);
        s_host_var = (uint8_t)(88 + (prng_next(&B.pvp_rng) % 15));
        s_join_var = (uint8_t)(88 + (prng_next(&B.pvp_rng) % 15));
        if (my_pri != foe_pri) {
            my_first = my_pri;
        } else {
            int ms = mon_spd(B.my[B.my_cur].sp, B.my[B.my_cur].lv);
            int fs = mon_spd(B.foe[B.foe_cur].sp, B.foe[B.foe_cur].lv);
            if (ms != fs) my_first = (ms > fs);
            else {
                bool host_first = ((r0 & 1u) == 0);
                my_first = W.mp.is_host ? host_first : !host_first;
            }
        }
        B.turn_no++;
        B.my_locked = false;
        B.foe_locked = false;
    } else {
        if (my_pri != foe_pri) my_first = my_pri;
        else {
            int ms = mon_spd(B.my[B.my_cur].sp, B.my[B.my_cur].lv);
            int fs = mon_spd(B.foe[B.foe_cur].sp, B.foe[B.foe_cur].lv);
            my_first = (ms >= fs);
        }
    }

    B.seq_n = 2;
    B.seq_i = 0;
    if (my_first) {
        B.seq[0].valid = true; B.seq[0].is_foe = false; B.seq[0].kind = B.my_act_k;  B.seq[0].arg = B.my_act_arg;
        B.seq[1].valid = true; B.seq[1].is_foe = true;  B.seq[1].kind = B.foe_act_k; B.seq[1].arg = B.foe_act_arg;
    } else {
        B.seq[0].valid = true; B.seq[0].is_foe = true;  B.seq[0].kind = B.foe_act_k; B.seq[0].arg = B.foe_act_arg;
        B.seq[1].valid = true; B.seq[1].is_foe = false; B.seq[1].kind = B.my_act_k;  B.seq[1].arg = B.my_act_arg;
    }
    B.stage = BST_PLAY;
    B.play_t = 0;
    B.applied = false;
}

static void finish_battle(int res)
{
    B.result = (int8_t)res;
    B.stage = BST_DONE;
    B.done_t = 0;
    char msg[24];

    if (B.type == BTYPE_WILD) {
        if (res == 0) {
            uint16_t xp = (uint16_t)(28 + B.foe[0].lv * 16 + mon_sp_rarity(B.foe[0].sp) * 15);
            int ups = mon_give_xp(&B.my[B.my_cur], xp);
            for (int i = 0; i < B.my_n; i++)
                if (i != B.my_cur && B.my[i].hp > 0) mon_give_xp(&B.my[i], xp / 2);
            game_sync_party_from_battle();
            if (ups > 0) {
                snprintf(msg, sizeof(msg), "LV %d!", B.my[B.my_cur].lv);
                show_pop(msg, P_GOLD, 99.0f);
                game_sfx(SFX_LEVEL);
            } else {
                show_pop("WIN!", P_HP, 99.0f);
                game_sfx(SFX_WIN);
            }
            game_save_now();
        } else if (res == 3) {
            mon_t caught = B.foe[0];
            caught.hp = (int16_t)mon_max_hp(caught.sp, caught.lv);
            caught.won_pvp = 0;
            game_add_mon(&caught);
            dex_mark_caught(caught.sp);
            mon_give_xp(&B.my[B.my_cur], (uint16_t)(16 + caught.lv * 8));
            game_sync_party_from_battle();
            snprintf(msg, sizeof(msg), "CAUGHT %.8s!", mon_sp_name(caught.sp));
            show_pop(msg, P_GOLD, 99.0f);
            game_sfx(SFX_TAME_OK);
            game_save_now();
        } else if (res == 1) {
            show_pop("NO LOSS!", P_AQUA_HI, 99.0f);
            game_sfx(SFX_FAINT);
        } else {
            game_sync_party_from_battle();
            game_on_battle_done(); /* Escaping wild returns straight to map! */
            game_sfx(SFX_BACK);
            return;
        }
    } else if (B.type == BTYPE_NPC) {
        if (res == 0) {
            const npc_tamer_t *npc = &NPCS[B.npc_id];
            uint16_t xp = (uint16_t)(46 + npc->mon_lv[0] * 20);
            W.npc_wins++;
            int ups = mon_give_xp(&B.my[B.my_cur], xp);
            for (int i = 0; i < B.my_n; i++)
                if (i != B.my_cur && B.my[i].hp > 0) mon_give_xp(&B.my[i], xp / 2);
            game_sync_party_from_battle();
            if (ups > 0) {
                snprintf(msg, sizeof(msg), "LV %d!", B.my[B.my_cur].lv);
                show_pop(msg, P_GOLD, 99.0f);
                game_sfx(SFX_LEVEL);
            } else {
                show_pop("WIN!", P_HP, 99.0f);
                game_sfx(SFX_WIN);
            }
            game_save_now();
        } else if (res == 2) {
            game_sync_party_from_battle();
            game_on_battle_done(); /* Safe NPC run returns straight to map! */
            game_sfx(SFX_BACK);
            return;
        } else {
            show_pop("NO LOSS!", P_AQUA_HI, 99.0f);
            game_sfx(SFX_FAINT);
        }
    } else { /* BTYPE_PVP */
        if (res == 0) {
            W.mp.pvp_wins++;
            mon_give_xp(&B.my[0], (uint16_t)(30 + B.foe[0].lv * 12));
            if (W.nmon > 0) {
                W.box[0].lv = B.my[0].lv;
                W.box[0].xp = B.my[0].xp;
                W.box[0].hp = (int16_t)mon_max_hp(W.box[0].sp, W.box[0].lv);
            }
            if (B.foe_bet_mon.used) {
                mon_t prize = B.foe_bet_mon;
                prize.hp = (int16_t)mon_max_hp(prize.sp, prize.lv);
                prize.won_pvp = 1;
                game_add_mon(&prize);
                dex_mark_caught(prize.sp);
                W.mp.mons_won++;
                snprintf(msg, sizeof(msg), "GOT %.8s L%u!", mon_sp_name(prize.sp), (unsigned)prize.lv);
                show_pop(msg, P_GOLD, 99.0f);
                game_sfx(SFX_TRADE);
                plat_log("pvp WIN claimed sp=%u lv=%u nmon=%u",
                         (unsigned)prize.sp, (unsigned)prize.lv, (unsigned)W.nmon);
            } else {
                show_pop("YOU WON!", P_GOLD, 99.0f);
                game_sfx(SFX_WIN);
            }
            game_save_now();
        } else if (res == 1) {
            W.mp.pvp_losses++;
            if (B.my_bet_slot >= 0 && B.my_bet_slot < W.nmon) {
                uint8_t lost_sp = W.box[B.my_bet_slot].sp;
                uint8_t lost_lv = W.box[B.my_bet_slot].lv;
                game_remove_mon(B.my_bet_slot);
                W.mp.mons_lost++;
                snprintf(msg, sizeof(msg), "GAVE %.8s", mon_sp_name(lost_sp));
                show_pop(msg, P_FIRE_HI, 99.0f);
                plat_log("pvp LOSS gave sp=%u lv=%u nmon=%u",
                         (unsigned)lost_sp, (unsigned)lost_lv, (unsigned)W.nmon);
            } else {
                show_pop("YOU LOST", P_CREAM, 99.0f);
            }
            game_sfx(SFX_FAINT);
            game_save_now();
        } else {
            show_pop("P2 LEFT", P_CREAM, 99.0f);
            game_sfx(SFX_BACK);
        }
    }
}

static void apply_step(void)
{
    bool is_foe = B.seq[B.seq_i].is_foe;
    uint8_t kind = B.seq[B.seq_i].kind;
    uint8_t arg = B.seq[B.seq_i].arg;

    mon_t *actor = is_foe ? &B.foe[B.foe_cur] : &B.my[B.my_cur];
    mon_t *target = is_foe ? &B.my[B.my_cur] : &B.foe[B.foe_cur];
    uint8_t *acd = is_foe ? &B.foe_cd : &B.my_cd;

    if (!actor->used || actor->hp <= 0) { B.play_t = 0.65f; return; }
    if (kind == BACT_RUN) { finish_battle(2); return; }

    if (kind == BACT_SWITCH) {
        int slot = arg;
        if (is_foe) {
            if (slot < B.foe_n && B.foe[slot].used && B.foe[slot].hp > 0) { B.foe_cur = (uint8_t)slot; B.foe_cd = 0; }
        } else {
            if (slot < B.my_n && B.my[slot].used && B.my[slot].hp > 0) { B.my_cur = (uint8_t)slot; B.my_cd = 0; }
        }
        show_pop("SWAP!", P_TEAL_HI, 0.55f);
        game_sfx(SFX_OK);
        return;
    }

    if (kind == BACT_CATCH && !is_foe && B.type == BTYPE_WILD) {
        int pct = battle_catch_pct();
        B.tame_ok = (wrandi(100) < pct);
        B.stage = BST_TAME;
        B.tame_t = 0;
        B.pop_t = 0;
        game_sfx(SFX_TAME_THROW);
        return;
    }

    if (kind == BACT_SPECIAL && battle_is_healer(actor->sp)) {
        int maxhp = mon_max_hp(actor->sp, actor->lv);
        int heal = (maxhp * 42) / 100;
        if (heal < 10) heal = 10;
        actor->hp = (int16_t)(actor->hp + heal);
        if (actor->hp > maxhp) actor->hp = (int16_t)maxhp;
        B.fx_t = 0.42f; B.fx_el = mon_sp_elem(actor->sp); B.fx_on_foe = is_foe;
        char msg[16];
        snprintf(msg, sizeof(msg), "+%d HP!", heal);
        show_pop(msg, P_HP, 0.60f);
        game_sfx(SFX_HEAL);
        return;
    }

    bool power = (kind == BACT_SPECIAL);
    if (power) *acd = 2;
    else if (*acd > 0) (*acd)--;

    if (is_foe) B.foe_act_t = 0.30f; else B.my_act_t = 0.30f;
    int var_pct = 92 + wrandi(15);
    if (B.type == BTYPE_PVP) {
        bool actor_is_host = is_foe ? !W.mp.is_host : W.mp.is_host;
        var_pct = actor_is_host ? s_host_var : s_join_var;
    }
    float eff = 1.0f;
    int dmg = calc_damage(actor, target, power, var_pct, &eff);
    target->hp = (int16_t)(target->hp - dmg);
    if (target->hp < 0) target->hp = 0;
    if (is_foe) B.my_hit_t = 0.35f; else B.foe_hit_t = 0.35f;
    B.fx_t = 0.42f; B.fx_el = mon_sp_elem(actor->sp); B.fx_on_foe = !is_foe;

    char msg[24];
    if (eff > 1.2f) {
        snprintf(msg, sizeof(msg), "SUPER -%d", dmg);
        show_pop(msg, P_GOLD, 0.58f);
        game_sfx(SFX_SUPER);
    } else if (eff < 0.8f) {
        snprintf(msg, sizeof(msg), "-%d", dmg);
        show_pop(msg, P_GREY, 0.58f);
        game_sfx(SFX_RESIST);
    } else {
        snprintf(msg, sizeof(msg), "-%d", dmg);
        show_pop(msg, P_WHITE, 0.58f);
        game_sfx(SFX_HIT);
    }
}

static void submit_my_action(uint8_t kind, uint8_t arg)
{
    B.my_act_k = kind;
    B.my_act_arg = arg;
    B.pop_t = 0;
    if (B.type == BTYPE_PVP) {
        B.my_locked = true;
        mp_send_pvp_act(B.turn_no, kind, arg, 0);
        if (B.foe_locked) start_round_play();
        else B.stage = BST_WAIT_P2;
    } else {
        choose_ai_act(&B.foe_act_k, &B.foe_act_arg);
        start_round_play();
    }
}

void battle_pvp_rx_act(uint8_t turn_no, uint8_t kind, uint8_t arg, uint16_t seed_hi)
{
    (void)seed_hi;
    if (W.mode != MODE_BATTLE || B.type != BTYPE_PVP || B.stage == BST_DONE) return;
    if (turn_no != B.turn_no) return;
    B.foe_act_k = kind;
    B.foe_act_arg = arg;
    B.foe_locked = true;
    if (B.stage == BST_WAIT_P2 && B.my_locked) start_round_play();
}

void battle_pvp_peer_left(void)
{
    if (W.mode != MODE_BATTLE || B.type != BTYPE_PVP || B.stage == BST_DONE) return;
    finish_battle(2);
}

void battle_step(float dt)
{
    if (B.my_hit_t > 0) B.my_hit_t = fmaxf(0, B.my_hit_t - dt);
    if (B.foe_hit_t > 0) B.foe_hit_t = fmaxf(0, B.foe_hit_t - dt);
    if (B.my_act_t > 0) B.my_act_t = fmaxf(0, B.my_act_t - dt);
    if (B.foe_act_t > 0) B.foe_act_t = fmaxf(0, B.foe_act_t - dt);
    if (B.fx_t > 0) B.fx_t = fmaxf(0, B.fx_t - dt);
    if (B.pop_t > 0 && B.stage != BST_DONE) B.pop_t = fmaxf(0, B.pop_t - dt);

    if (B.stage == BST_DONE) { B.done_t += dt; return; }
    if (B.type == BTYPE_PVP && !W.mp.linked) { battle_pvp_peer_left(); return; }

    if (B.stage == BST_TAME) {
        B.tame_t += dt;
        if (B.tame_t >= 0.95f) {
            if (B.tame_ok) finish_battle(3);
            else {
                show_pop("MISSED!", P_FIRE_HI, 0.55f);
                game_sfx(SFX_TAME_FAIL);
                B.stage = BST_PLAY; B.seq_i = 1; B.play_t = 0; B.applied = false;
            }
        }
        return;
    }

    if (B.stage == BST_WAIT_P2) {
        if (!W.mp.linked) battle_pvp_peer_left();
        else if (B.my_locked && B.foe_locked) start_round_play();
        return;
    }

    if (B.stage == BST_PLAY) {
        if (!B.applied) {
            B.applied = true;
            apply_step();
            if (B.stage != BST_PLAY) return;
        }
        B.play_t += dt;
        if (B.play_t >= 0.65f) {
            if (count_alive(B.foe, B.foe_n) == 0) { finish_battle(0); return; }
            if (count_alive(B.my, B.my_n) == 0)   { finish_battle(1); return; }

            B.seq_i++; B.play_t = 0; B.applied = false;
            if (B.seq_i >= B.seq_n) {
                if (B.my_cd > 0) B.my_cd--;
                if (B.foe_cd > 0) B.foe_cd--;
                if (B.foe[B.foe_cur].hp <= 0) {
                    int nf = first_alive(B.foe, B.foe_n);
                    if (nf < 0) { finish_battle(0); return; }
                    B.foe_cur = (uint8_t)nf; B.foe_cd = 0;
                }
                if (B.my[B.my_cur].hp <= 0) {
                    int nm = first_alive(B.my, B.my_n);
                    if (nm < 0) { finish_battle(1); return; }
                    B.my_cur = (uint8_t)nm; B.my_cd = 0;
                }
                /* Clean turn prompt: NO nagging text messages! */
                B.stage = BST_CMD;
                B.pop_t = 0;
            }
        }
    }
}

/* Single row of 3 big buttons at bottom (y in [96..134]) */
static int row3_hit(float x, float y)
{
    if (y < 96 || y > 134) return -1;
    if (x >= 14 && x < 58) return 0;
    if (x >= 58 && x <= 97) return 1;
    if (x > 97 && x <= 141) return 2;
    return -1;
}

void battle_tap(float x, float y)
{
    if (B.stage == BST_DONE) {
        if (B.done_t > 0.25f) game_on_battle_done();
        return;
    }
    if (B.stage == BST_PLAY || B.stage == BST_TAME || B.stage == BST_WAIT_P2) return;

    if (B.stage == BST_CMD) {
        int b = row3_hit(x, y);
        if (b == 0) {
            submit_my_action(BACT_ATTACK, 0);
        } else if (b == 1) {
            if (B.type == BTYPE_WILD) {
                if (W.nmon >= MAX_OWNED) {
                    show_pop("TEAM FULL!", P_FIRE_HI, 0.9f);
                    game_sfx(SFX_BACK);
                } else {
                    submit_my_action(BACT_CATCH, 0);
                }
            } else {
                if (!battle_is_healer(B.my[B.my_cur].sp) && B.my_cd > 0) {
                    game_sfx(SFX_BACK);
                } else {
                    submit_my_action(BACT_SPECIAL, 0);
                }
            }
        } else if (b == 2) {
            if (B.type == BTYPE_WILD || B.type == BTYPE_NPC) {
                submit_my_action(BACT_RUN, 0);
            } else {
                if (count_alive(B.my, B.my_n) <= 1) {
                    game_sfx(SFX_BACK);
                } else {
                    B.stage = BST_SWITCH;
                    game_sfx(SFX_OK);
                }
            }
        }
        return;
    }

    if (B.stage == BST_SWITCH) {
        int b = row3_hit(x, y);
        if (b >= 0 && b < B.my_n) {
            if (b == B.my_cur || B.my[b].hp <= 0) game_sfx(SFX_BACK);
            else submit_my_action(BACT_SWITCH, (uint8_t)b);
            return;
        }
        if (y < 96) { B.stage = BST_CMD; game_sfx(SFX_BACK); }
    }
}

void battle_boot(void)
{
    if (B.stage == BST_DONE && B.done_t > 0.25f) game_on_battle_done();
    else if (B.stage == BST_SWITCH) { B.stage = BST_CMD; game_sfx(SFX_BACK); }
}
