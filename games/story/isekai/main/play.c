// Isekai Hero! Dragon's Lair QTE engine, episode flow, multi-beat combos, fail gags & scoring.
#include "game_int.h"

#include <stdio.h>

static void enter_phase(phase_t ph, float dur)
{
    G.phase = ph;
    G.ph_t = 0.0f;
    G.ph_dur = dur;
}

static float qte_window_for(int ep)
{
    if (G.save.turbo) return 0.90f;
    float base = 1.48f - (float)(ep / 3) * 0.09f;
    return base < 1.15f ? 1.15f : base;
}

static void set_episode_bgm(int ep)
{
    if (ep >= 9) plat_bgm(BGM_BOSS);
    else if (ep <= 2) plat_bgm(BGM_OPENING);
    else plat_bgm(BGM_COMEDY);
}

static void start_episode(int ep, bool show_card)
{
    if (ep < 0) ep = 0;
    if (ep >= NUM_EPISODES) ep = NUM_EPISODES - 1;
    G.ep = ep;
    G.beat = 0;
    G.wrong_act = ACT_NONE;
    G.peer_saved = false;
    G.gag_preview = false;
    set_episode_bgm(ep);
    if (show_card) {
        enter_phase(PH_CARD, 1.05f);
        plat_sfx(SFX_UI_CLICK);
    } else {
        enter_phase(PH_SETUP, 1.35f);
        plat_sfx((sfx_t)EPISODES[ep].cue_sfx);
    }
}

void play_start_story(int start_ep)
{
    G.mode = MODE_PLAY;
    G.mode_t = 0;
    G.hearts = 3;
    if (start_ep == 0) {
        G.score = 0;
        G.combo = 0;
        G.fails_run = 0;
    }
    start_episode(start_ep, true);
}

void play_start_gag(int ep)
{
    if (ep < 0 || ep >= NUM_EPISODES) return;
    G.mode = MODE_PLAY;
    G.mode_t = 0;
    G.ep = ep;
    G.beat = 0;
    G.gag_preview = true;
    G.flash_t = 0.16f;
    G.shake = 0.22f;
    enter_phase(PH_FAIL, 2.40f);
    plat_sfx((sfx_t)EPISODES[ep].fail_snd);
}

static void finish_story_ending(void)
{
    /* Compute anime hero grade: S (0 fails), A (1-2), B (3-5), C (6+) */
    uint8_t rank = (G.fails_run == 0) ? 4 : (G.fails_run <= 2 ? 3 : (G.fails_run <= 5 ? 2 : 1));
    if (rank > G.save.best_rank) G.save.best_rank = rank;
    if ((uint32_t)G.score > G.save.best_score) G.save.best_score = (uint32_t)G.score;
    G.save.cleared = 1;
    G.save.unlocked = NUM_EPISODES - 1;
    game_save_profile();

    G.mode = MODE_ENDING;
    G.mode_t = 0;
    plat_sfx(SFX_FANFARE);
    plat_bgm(BGM_ENDING);
}

static void trigger_fail(qte_act_t wrong)
{
    const episode_t *e = &EPISODES[G.ep];
    G.wrong_act = (uint8_t)wrong;
    G.combo = 0;
    G.fails_run++;
    G.hearts--;
    G.flash_t = 0.20f;
    G.shake = 0.28f;

    bool new_gag = (G.save.gags_seen & (1u << G.ep)) == 0;
    G.save.gags_seen |= (uint16_t)(1u << G.ep);
    game_save_profile();
    if (new_gag) game_toast("NEW GAG UNLOCKED!", P_PINK, 2.0f);

    enter_phase(PH_FAIL, 2.25f);
    plat_sfx(SFX_NANI);
    plat_sfx((sfx_t)e->fail_snd);
}

static void trigger_success_beat(void)
{
    const episode_t *e = &EPISODES[G.ep];
    G.combo++;
    float remain = G.ph_dur > 0.01f ? (1.0f - G.ph_t / G.ph_dur) : 0.0f;
    if (remain < 0) remain = 0;
    int pts = (500 + (int)(remain * 400.0f) + G.combo * 50) * (G.save.turbo ? 2 : 1);
    if (G.peer_saved) {
        pts += 500;
        game_toast("DUO SYNC +500!", P_CYAN, 1.5f);
    }
    G.score += pts;
    if ((uint32_t)G.score > G.save.best_score) G.save.best_score = (uint32_t)G.score;
    mp_send_hit((uint8_t)G.ep, (uint8_t)G.beat);

    G.flash_t = 0.18f;
    G.shake = 0.16f;

    if (G.beat + 1 < e->nbeats) {
        /* Multi-beat boss climax: flash straight into beat 2! */
        G.beat++;
        G.peer_saved = false;
        plat_sfx(SFX_WHOOSH);
        enter_phase(PH_QTE, qte_window_for(G.ep));
        plat_sfx(SFX_FLASH_CUE);
        return;
    }

    if (G.ep + 1 < NUM_EPISODES && G.save.unlocked < G.ep + 1) {
        G.save.unlocked = (uint8_t)(G.ep + 1);
    }
    game_save_profile();
    enter_phase(PH_SUCCESS, 1.85f);
    plat_sfx((sfx_t)e->win_snd);
}

void play_peer_hit(uint8_t ep, uint8_t beat)
{
    if (G.mode == MODE_PLAY && G.ep == (int)ep && G.beat == (int)beat) {
        G.peer_saved = true;
    }
}

void play_input(qte_act_t act)
{
    if (G.mode != MODE_PLAY || act == ACT_NONE) return;

    if (G.phase == PH_CARD) {
        enter_phase(PH_SETUP, 1.35f);
        plat_sfx((sfx_t)EPISODES[G.ep].cue_sfx);
        return;
    }

    if (G.phase == PH_FAIL && G.ph_t > 0.65f) {
        /* Tap to skip straight to retry or back to Gag Gallery */
        G.ph_t = G.ph_dur;
        return;
    }

    if (G.phase == PH_SUCCESS && G.ph_t > 0.65f) {
        G.ph_t = G.ph_dur;
        return;
    }

    /* Early grace window during final 0.22s of PH_SETUP */
    bool in_grace = (G.phase == PH_SETUP && G.ph_t >= G.ph_dur - 0.22f);
    if (G.phase != PH_QTE && !in_grace) return;

    qte_act_t want = (qte_act_t)EPISODES[G.ep].act[G.beat];
    if (act == want) {
        if (in_grace) enter_phase(PH_QTE, qte_window_for(G.ep));
        trigger_success_beat();
    } else if (G.phase == PH_QTE) {
        trigger_fail(act);
    }
}

void play_tick(float dt)
{
    if (G.flash_t > 0) { G.flash_t -= dt; if (G.flash_t < 0) G.flash_t = 0; }
    if (G.shake > 0)   { G.shake -= dt;   if (G.shake < 0) G.shake = 0; }

    G.ph_t += dt;
    if (G.ph_t < G.ph_dur) return;

    switch (G.phase) {
    case PH_CARD:
        enter_phase(PH_SETUP, 1.35f);
        plat_sfx((sfx_t)EPISODES[G.ep].cue_sfx);
        break;

    case PH_SETUP:
        enter_phase(PH_QTE, qte_window_for(G.ep));
        plat_sfx(SFX_FLASH_CUE);
        break;

    case PH_QTE:
        if (G.peer_saved) {
            /* Co-Op P2 saved the scene! */
            game_toast("P2 SAVED YOU!", P_LUMI, 1.6f);
            trigger_success_beat();
        } else {
            trigger_fail(ACT_NONE);
        }
        break;

    case PH_SUCCESS:
        if (G.ep + 1 >= NUM_EPISODES) {
            finish_story_ending();
        } else {
            start_episode(G.ep + 1, true);
        }
        break;

    case PH_FAIL:
        if (G.gag_preview) {
            G.gag_preview = false;
            G.mode = MODE_GAG_GALLERY;
            G.mode_t = 0;
            plat_bgm(BGM_OPENING);
        } else if (G.hearts <= 0) {
            G.mode = MODE_GAMEOVER;
            G.mode_t = 0;
            plat_bgm(BGM_NONE);
        } else {
            /* Quick snappy retry right at setup! */
            start_episode(G.ep, false);
        }
        break;
    }
}
