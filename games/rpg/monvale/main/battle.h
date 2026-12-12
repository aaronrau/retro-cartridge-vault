// Ultra-clean 3-button, zero-clutter Pokémon battle engine:
// Wild Catching (live % on button), Safe NPC Tamers (0 loss), and Synced 2P Wager PvP!
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "mons.h"

enum { BTYPE_WILD, BTYPE_NPC, BTYPE_PVP };
enum { BACT_NONE, BACT_ATTACK, BACT_SPECIAL, BACT_SWITCH, BACT_CATCH, BACT_RUN };
enum { BST_CMD, BST_SWITCH, BST_WAIT_P2, BST_PLAY, BST_TAME, BST_DONE };

typedef struct {
    uint8_t type;           /* BTYPE_* */
    uint8_t npc_id;         /* valid when BTYPE_NPC */
    uint8_t biome;          /* Z_MEADOW..Z_STAR */
    uint8_t stage;          /* BST_* */
    int8_t result;          /* -1 fighting, 0 won, 1 lost, 2 ran, 3 caught */

    /* player active party (slots 0..PARTY_MAX-1) */
    mon_t my[PARTY_MAX];
    uint8_t my_n, my_cur;
    uint8_t my_cd;

    /* enemy side */
    mon_t foe[PARTY_MAX];
    uint8_t foe_n, foe_cur;
    uint8_t foe_cd;

    /* PvP wager & simultaneous lockstep */
    bool pvp_has_bet;
    int8_t my_bet_slot;
    mon_t foe_bet_mon;
    uint8_t turn_no;
    uint8_t my_act_k, my_act_arg;
    uint8_t foe_act_k, foe_act_arg;
    bool my_locked, foe_locked;
    uint32_t pvp_rng;

    /* 2-step turn playback */
    struct {
        bool valid, is_foe;
        uint8_t kind, arg;
    } seq[2];
    int seq_i, seq_n;
    float play_t;
    bool applied;

    /* Visual FX & brief single-line popup (shown ONLY during hit/catch/done!) */
    float my_hit_t, foe_hit_t;
    float my_act_t, foe_act_t;
    float fx_t;
    uint8_t fx_el;
    bool fx_on_foe;
    float tame_t;
    bool tame_ok;
    char pop[32];           /* short single flash: "SUPER! -22", "+18 HP", "YOU WON!" */
    uint8_t pop_col;
    float pop_t;
    float done_t;
} battle_t;

extern battle_t B;

void battle_start_wild(uint8_t sp, uint8_t lv, uint8_t biome);
void battle_start_npc(int npc_id);
void battle_start_pvp(const mon_t peer_team[PARTY_MAX], int peer_n,
                      int my_bet_slot, const mon_t *foe_bet_mon, bool has_bet, uint32_t seed);
void battle_step(float dt);
void battle_tap(float x, float y);
void battle_boot(void);
void battle_pvp_rx_act(uint8_t turn_no, uint8_t kind, uint8_t arg, uint16_t seed_hi);
void battle_pvp_peer_left(void);

int battle_catch_pct(void);
bool battle_is_healer(uint8_t sp);
