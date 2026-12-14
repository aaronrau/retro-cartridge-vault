// Night Heist stealth gameplay loop: iso wall-slide, lockpick search, lasers, CCTV, guards, EMP, escape.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F 3.14159265f

static float wrap_ang(float a)
{
    while (a > PI_F) a -= 2.0f * PI_F;
    while (a < -PI_F) a += 2.0f * PI_F;
    return a;
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void play_spawn_fx(uint8_t kind, float x, float y, uint8_t col, const char *txt, float dur)
{
    int slot = -1;
    for (int i = 0; i < MAX_FX; i++) {
        if (!G.fx[i].active) { slot = i; break; }
    }
    if (slot < 0) slot = 0;
    fx_t *f = &G.fx[slot];
    f->active = 1;
    f->kind = kind;
    f->x = x;
    f->y = y;
    f->t = 0;
    f->dur = dur;
    f->col = col;
    if (txt) snprintf(f->text, sizeof(f->text), "%s", txt);
    else f->text[0] = '\0';
}

static void reveal_around(float gx, float gy)
{
    int cx = (int)floorf(gx), cy = (int)floorf(gy);
    for (int dy = -3; dy <= 3; dy++)
        for (int dx = -3; dx <= 3; dx++) {
            int nx = cx + dx, ny = cy + dy;
            if (nx >= 0 && ny >= 0 && nx < G.mw && ny < G.mh) {
                if (dx * dx + dy * dy <= 11) G.seen[ny][nx] = 1;
            }
        }
}

void play_start_level(int lvl)
{
    levels_load(lvl);
    G.has_key_y = false;
    G.has_key_b = false;
    G.has_target = false;
    G.run_cash = 0;
    G.alerts_triggered = 0;
    G.alert_meter = 0;
    G.alarm_t = 0;
    G.busted_t = 0;
    G.emp_cd = 0;
    G.emp_ring_t = 0;
    G.heist_time = 0;
    G.pick_prop = -1;
    G.pick_prog = 0;
    G.near_prop = -1;
    G.vx = G.vy = 0;
    G.hidden = false;
    memset(G.fx, 0, sizeof(G.fx));

    float sx, sy;
    level_grid_to_iso(G.px, G.py, &sx, &sy);
    G.cam_x = sx;
    G.cam_y = sy;
    reveal_around(G.px, G.py);

    G.mode = MODE_PLAY;
    G.mode_t = 0;
    plat_bgm(BGM_SNEAK);
    char msg[26];
    snprintf(msg, sizeof(msg), "STEAL: %s", LEVEL_META[G.level].target_name);
    game_toast(msg, P_GOLD, 2.8f);
}

static bool point_blocked(float x, float y, float r)
{
    const float ox[4] = {-r, r, -r, r};
    const float oy[4] = {-r, -r, r, r};
    for (int i = 0; i < 4; i++) {
        int gx = (int)floorf(x + ox[i]);
        int gy = (int)floorf(y + oy[i]);
        if (level_tile_solid(gx, gy)) return true;
    }
    return false;
}

static void check_door_unlock(float nx, float ny)
{
    int gx = (int)floorf(nx), gy = (int)floorf(ny);
    if (gx < 0 || gy < 0 || gx >= G.mw || gy >= G.mh) return;
    uint8_t t = G.tiles[gy][gx];
    if (t == T_DOOR_Y) {
        if (G.has_key_y) {
            G.tiles[gy][gx] = T_TILE;
            plat_sfx(SFX_DOOR);
            play_spawn_fx(3, gx + 0.5f, gy + 0.5f, P_GOLD, "UNLOCKED!", 1.2f);
            game_toast("BRASS DOOR OPEN", P_GOLD, 1.8f);
        } else if (G.toast_t <= 0.1f) {
            plat_sfx(SFX_EMPTY);
            game_toast("NEED BRASS KEY", P_GOLD, 1.4f);
        }
    } else if (t == T_DOOR_B) {
        if (G.has_key_b) {
            G.tiles[gy][gx] = T_TILE;
            plat_sfx(SFX_DOOR);
            play_spawn_fx(3, gx + 0.5f, gy + 0.5f, P_CYAN, "ACCESS OK!", 1.2f);
            game_toast("KEYCARD DOOR OPEN", P_CYAN, 1.8f);
        } else if (G.toast_t <= 0.1f) {
            plat_sfx(SFX_EMPTY);
            game_toast("NEED KEYCARD", P_CYAN, 1.4f);
        }
    }
}

static bool prop_actionable(const prop_t *p)
{
    if (p->searched) return false;
    return p->kind == PR_DRESSER || p->kind == PR_DESK || p->kind == PR_BOOKSHELF ||
           p->kind == PR_SAFE || p->kind == PR_PEDESTAL || p->kind == PR_SWITCH;
}

static int find_nearest_prop(float max_d)
{
    int best = -1;
    float bd2 = max_d * max_d;
    for (int i = 0; i < G.nprops; i++) {
        const prop_t *p = &G.props[i];
        if (!prop_actionable(p)) continue;
        float dx = (p->gx + 0.5f) - G.px;
        float dy = (p->gy + 0.5f) - G.py;
        float d2 = dx * dx + dy * dy;
        if (d2 < bd2) { bd2 = d2; best = i; }
    }
    return best;
}

static void complete_prop(int idx, bool from_peer)
{
    if (idx < 0 || idx >= G.nprops) return;
    prop_t *p = &G.props[idx];
    if (p->searched) return;
    p->searched = 1;
    if (!from_peer) mp_send_interact(idx);

    float fx = p->gx + 0.5f, fy = p->gy + 0.5f;
    if (p->kind == PR_SWITCH) {
        if (p->group >= 1 && p->group <= 3) G.switch_off[p->group] = 1;
        for (int i = 0; i < G.ncams; i++)
            if (G.cams[i].group == p->group) G.cams[i].disabled = 1;
        for (int i = 0; i < G.nlasers; i++)
            if (G.lasers[i].group == p->group) G.lasers[i].disabled = 1;
        plat_sfx(SFX_SWITCH);
        play_spawn_fx(0, fx, fy, P_CYAN, NULL, 0.5f);
        play_spawn_fx(3, fx, fy, P_CYAN, p->label ? p->label : "SEC OFF!", 1.5f);
        game_toast(p->label ? p->label : "SECURITY DISABLED", P_CYAN, 2.0f);
        return;
    }

    switch (p->loot) {
    case LK_TARGET:
        G.has_target = true;
        G.run_cash += p->value;
        plat_sfx(SFX_TARGET);
        play_spawn_fx(0, fx, fy, P_GOLD, NULL, 0.8f);
        play_spawn_fx(3, fx, fy, P_GOLD_HI, "TARGET STOLEN!", 1.8f);
        game_toast("ESCAPE TO EXIT!", P_EMERALD, 3.0f);
        break;
    case LK_KEY_Y:
        G.has_key_y = true;
        plat_sfx(SFX_KEY);
        play_spawn_fx(0, fx, fy, P_GOLD, NULL, 0.6f);
        play_spawn_fx(3, fx, fy, P_GOLD, "BRASS KEY!", 1.5f);
        game_toast("FOUND BRASS KEY!", P_GOLD, 2.2f);
        break;
    case LK_KEY_B:
        G.has_key_b = true;
        plat_sfx(SFX_KEY);
        play_spawn_fx(0, fx, fy, P_CYAN, NULL, 0.6f);
        play_spawn_fx(3, fx, fy, P_CYAN, "KEYCARD!", 1.5f);
        game_toast("FOUND KEYCARD!", P_CYAN, 2.2f);
        break;
    case LK_CASH: {
        G.loot_count++;
        G.run_cash += p->value;
        plat_sfx(SFX_LOOT);
        char b[20];
        snprintf(b, sizeof(b), "+$%u", (unsigned)p->value);
        play_spawn_fx(0, fx, fy, P_GOLD, NULL, 0.5f);
        play_spawn_fx(3, fx, fy, P_GOLD, b, 1.3f);
        snprintf(b, sizeof(b), "%s +$%u", p->label ? p->label : "LOOT", (unsigned)p->value);
        game_toast(b, P_GOLD, 1.8f);
        break;
    }
    default:
        plat_sfx(SFX_EMPTY);
        play_spawn_fx(3, fx, fy, P_GREY, "EMPTY", 0.9f);
        break;
    }
}

void play_peer_interact(int idx)
{
    complete_prop(idx, true);
}

static void trigger_emp(void)
{
    if (G.save.up_emp == 0) {
        game_toast("BUY EMP AT SHOP", P_CYAN, 1.5f);
        return;
    }
    if (G.emp_cd > 0.0f) return;
    float rad = 3.2f + 0.85f * (float)G.save.up_emp;
    float stun = 3.5f + 1.5f * (float)G.save.up_emp;
    G.emp_cd = 9.0f;
    G.emp_ring_t = 0.55f;
    G.shake = 0.18f;
    plat_sfx(SFX_EMP);
    play_spawn_fx(1, G.px, G.py, P_CYAN, NULL, 0.55f);

    int hits = 0;
    for (int i = 0; i < G.nguards; i++) {
        float dx = G.guards[i].x - G.px, dy = G.guards[i].y - G.py;
        if (dx * dx + dy * dy <= rad * rad) {
            G.guards[i].stun_t = stun;
            G.guards[i].alert_t = 0;
            hits++;
        }
    }
    for (int i = 0; i < G.ncams; i++) {
        float dx = G.cams[i].x - G.px, dy = G.cams[i].y - G.py;
        if (dx * dx + dy * dy <= rad * rad) { G.cams[i].emp_t = stun + 1.5f; hits++; }
    }
    for (int i = 0; i < G.nlasers; i++) {
        float mx = 0.5f * (G.lasers[i].x0 + G.lasers[i].x1);
        float my = 0.5f * (G.lasers[i].y0 + G.lasers[i].y1);
        float dx = mx - G.px, dy = my - G.py;
        if (dx * dx + dy * dy <= rad * rad) { G.lasers[i].emp_t = stun + 1.5f; hits++; }
    }
    game_toast(hits > 0 ? "EMP JAMMED!" : "EMP PULSE!", P_CYAN, 1.6f);
}

void play_action(void)
{
    if (G.mode != MODE_PLAY || G.busted_t > 0.0f) return;
    int np = find_nearest_prop(1.38f);
    if (np >= 0) {
        if (G.pick_prop != np) {
            G.pick_prop = np;
            G.pick_prog = 0.0f;
            G.pick_tick_t = 0.0f;
            plat_sfx(SFX_PICK_TICK);
        }
        return;
    }
    trigger_emp();
}

static void raise_alarm(float ix, float iy, const char *reason)
{
    if (G.alarm_t <= 0.1f) {
        G.alerts_triggered++;
        plat_sfx(SFX_ALARM);
        plat_bgm(BGM_ALERT);
        game_toast(reason, P_RED, 2.2f);
        play_spawn_fx(2, G.px, G.py, P_RED, "!", 1.2f);
    }
    G.alert_meter = 1.0f;
    G.alarm_t = 6.5f;
    G.shake = 0.16f;
    /* Alert guards within earshot */
    for (int i = 0; i < G.nguards; i++) {
        guard_t *g = &G.guards[i];
        if (g->stun_t > 0) continue;
        float dx = g->x - ix, dy = g->y - iy;
        if (dx * dx + dy * dy < 7.5f * 7.5f) {
            g->alert_t = 6.5f;
            g->inv_x = ix;
            g->inv_y = iy;
        }
    }
}

static float seg_dist(float px, float py, float x0, float y0, float x1, float y1)
{
    float vx = x1 - x0, vy = y1 - y0;
    float l2 = vx * vx + vy * vy;
    float t = l2 > 1e-5f ? clampf(((px - x0) * vx + (py - y0) * vy) / l2, 0.0f, 1.0f) : 0.0f;
    float dx = px - (x0 + t * vx), dy = py - (y0 + t * vy);
    return sqrtf(dx * dx + dy * dy);
}

static void finish_heist(void)
{
    int stars = 1;
    int bonus = 0;
    if (G.alerts_triggered == 0) { stars++; bonus += 150 + G.level * 50; }
    if (G.loot_total == 0 || G.loot_count >= G.loot_total) { stars++; bonus += 200 + G.level * 75; }
    int total = G.run_cash + bonus;

    G.last_stars = stars;
    G.last_payout = total;
    G.last_new_unlock = false;
    G.save.cash += (uint32_t)total;
    if (stars > G.save.stars[G.level]) G.save.stars[G.level] = (uint8_t)stars;
    if (G.level + 1 < NUM_LEVELS && G.save.unlocked < G.level + 1) {
        G.save.unlocked = (uint8_t)(G.level + 1);
        G.last_new_unlock = true;
    }
    game_save_profile();

    G.mode = MODE_COMPLETE;
    G.mode_t = 0;
    plat_sfx(SFX_ESCAPE);
    plat_bgm(BGM_VICTORY);
}

void play_tick(float dt)
{
    G.heist_time += dt;
    if (G.emp_cd > 0) { G.emp_cd -= dt; if (G.emp_cd < 0) G.emp_cd = 0; }
    if (G.emp_ring_t > 0) { G.emp_ring_t -= dt; if (G.emp_ring_t < 0) G.emp_ring_t = 0; }
    if (G.shake > 0) { G.shake -= dt; if (G.shake < 0) G.shake = 0; }

    /* Update FX */
    for (int i = 0; i < MAX_FX; i++) {
        if (!G.fx[i].active) continue;
        G.fx[i].t += dt;
        if (G.fx[i].t >= G.fx[i].dur) G.fx[i].active = 0;
    }

    if (G.busted_t > 0) {
        G.busted_t -= dt;
        if (G.busted_t <= 0) {
            G.mode = MODE_BUSTED;
            G.mode_t = 0;
            plat_bgm(BGM_NONE);
        }
        return;
    }

    /* 1. Player isometric movement from floating virtual thumbstick */
    float move_spd = 2.65f + 0.42f * (float)G.save.up_boots;
    float mx = 0, my = 0;
    if (G.touch_down && G.touch_moved) {
        float dx = G.tx - G.tx0, dy = G.ty - G.ty0;
        float mag = sqrtf(dx * dx + dy * dy);
        if (mag > 6.0f) {
            float k = clampf((mag - 6.0f) / 24.0f, 0.25f, 1.0f);
            float sx = dx / mag, sy = dy / mag;
            /* Screen vector -> Isometric grid vector (inverse of 2:1 diamond projection!) */
            float gx_v = sx * 0.5f + sy;
            float gy_v = sy - sx * 0.5f;
            float gn = sqrtf(gx_v * gx_v + gy_v * gy_v);
            if (gn > 1e-4f) {
                mx = (gx_v / gn) * move_spd * k;
                my = (gy_v / gn) * move_spd * k;
                G.pdir = atan2f(my, mx);
            }
        }
    }

    G.vx = mx;
    G.vy = my;
    if (fabsf(mx) > 0.05f || fabsf(my) > 0.05f) {
        float r = 0.24f;
        float nx = G.px + mx * dt;
        if (!point_blocked(nx, G.py, r)) G.px = nx;
        else check_door_unlock(G.px + (mx > 0 ? 0.48f : -0.48f), G.py);

        float ny = G.py + my * dt;
        if (!point_blocked(G.px, ny, r)) G.py = ny;
        else check_door_unlock(G.px, G.py + (my > 0 ? 0.48f : -0.48f));

        G.step_ph += sqrtf(mx * mx + my * my) * dt * 3.8f;
        G.pick_prop = -1;
        G.pick_prog = 0;
        reveal_around(G.px, G.py);
    }

    /* 2. Shadow hiding alcove & pressure plate tile check */
    int pgx = (int)floorf(G.px), pgy = (int)floorf(G.py);
    uint8_t cur_tile = (pgx >= 0 && pgy >= 0 && pgx < G.mw && pgy < G.mh) ? G.tiles[pgy][pgx] : T_VOID;
    G.hidden = (cur_tile == T_SHADOW);

    if (cur_tile == T_PLATE && !G.switch_off[1]) {
        raise_alarm(G.px, G.py, "FLOOR ALARM!");
    }

    /* 3. Escape check once Mission Target stolen */
    if (G.has_target) {
        float dx = G.px - G.exit_x, dy = G.py - G.exit_y;
        if (cur_tile == T_EXIT || dx * dx + dy * dy < 0.62f * 0.62f) {
            finish_heist();
            return;
        }
    }

    /* 4. Nearest searchable prop & lockpick progress */
    G.near_prop = find_nearest_prop(1.38f);
    if (G.pick_prop >= 0) {
        if (G.pick_prop >= G.nprops || !prop_actionable(&G.props[G.pick_prop])) {
            G.pick_prop = -1;
            G.pick_prog = 0;
        } else {
            const prop_t *p = &G.props[G.pick_prop];
            float base_dur = (p->kind == PR_SWITCH) ? 0.22f :
                             (p->kind == PR_SAFE)   ? 0.85f :
                             (p->kind == PR_PEDESTAL) ? 0.65f : 0.48f;
            float speed_mult = 1.0f + 0.40f * (float)G.save.up_picks;
            G.pick_prog += (dt * speed_mult) / base_dur;
            G.pick_tick_t += dt;
            if (G.pick_tick_t >= 0.16f) {
                G.pick_tick_t = 0;
                plat_sfx(SFX_PICK_TICK);
            }
            if (G.pick_prog >= 1.0f) {
                int done = G.pick_prop;
                G.pick_prop = -1;
                G.pick_prog = 0;
                complete_prop(done, false);
            }
        }
    }

    /* 5. Security Lasers */
    for (int i = 0; i < G.nlasers; i++) {
        laser_t *l = &G.lasers[i];
        if (l->emp_t > 0) { l->emp_t -= dt; if (l->emp_t < 0) l->emp_t = 0; }
        if (l->disabled || l->emp_t > 0) { l->active = 0; continue; }
        if (l->period > 0.0f) {
            float cyc = fmodf(G.heist_time + l->phase, l->period);
            l->active = (cyc < l->period * 0.52f) ? 1 : 0;
        } else {
            l->active = 1;
        }
        if (l->active && seg_dist(G.px, G.py, l->x0, l->y0, l->x1, l->y1) < 0.23f) {
            raise_alarm(G.px, G.py, "LASER TRIPPED!");
        }
    }

    /* 6. Sweeping CCTV Cameras */
    bool spotted_now = false;
    for (int i = 0; i < G.ncams; i++) {
        cam_t *c = &G.cams[i];
        if (c->emp_t > 0) { c->emp_t -= dt; if (c->emp_t < 0) c->emp_t = 0; }
        if (c->disabled || c->emp_t > 0) continue;
        c->cur_a = c->base_a + sinf(G.heist_time * c->spd + (float)i * 1.1f) * c->sweep_a;

        float dx = G.px - c->x, dy = G.py - c->y;
        float dist = sqrtf(dx * dx + dy * dy);
        float eff_r = c->range * (G.hidden ? 0.45f : 1.0f);
        if (dist < eff_r) {
            float da = fabsf(wrap_ang(atan2f(dy, dx) - c->cur_a));
            if (da < 0.38f && level_los(c->x, c->y, G.px, G.py)) {
                spotted_now = true;
            }
        }
    }

    /* 7. Patrolling Guards / Homeowners */
    for (int i = 0; i < G.nguards; i++) {
        guard_t *g = &G.guards[i];
        if (g->stun_t > 0) { g->stun_t -= dt; if (g->stun_t < 0) g->stun_t = 0; continue; }

        /* Vision check */
        float dxp = G.px - g->x, dyp = G.py - g->y;
        float dp = sqrtf(dxp * dxp + dyp * dyp);
        float eff_r = g->range * (G.hidden ? 0.46f : 1.0f);
        bool sees = false;
        if (dp < eff_r) {
            float da = fabsf(wrap_ang(atan2f(dyp, dxp) - g->dir));
            if ((da < g->half_ang || dp < 0.55f) && level_los(g->x, g->y, G.px, G.py)) {
                sees = true;
                spotted_now = true;
                g->inv_x = G.px;
                g->inv_y = G.py;
                if (G.alert_meter > 0.5f) g->alert_t = 5.5f;
            }
        }

        /* Catch / Busted check */
        if (dp < 0.54f && (g->alert_t > 0 || G.alert_meter > 0.45f || sees)) {
            G.busted_t = 0.75f;
            G.shake = 0.30f;
            plat_sfx(SFX_BUSTED);
            play_spawn_fx(2, G.px, G.py, P_RED, "BUSTED!", 0.9f);
            return;
        }

        /* Movement: chase/investigate or patrol waypoints */
        float tx, ty, spd;
        if (g->alert_t > 0) {
            g->alert_t -= dt;
            if (g->alert_t < 0) g->alert_t = 0;
            tx = g->inv_x;
            ty = g->inv_y;
            spd = g->spd * 1.38f;
        } else {
            if (g->wait_t > 0) {
                g->wait_t -= dt;
                g->dir = wrap_ang(g->dir + sinf(G.heist_time * 2.2f + (float)i) * dt * 0.9f);
                continue;
            }
            tx = g->wx[g->wp_i];
            ty = g->wy[g->wp_i];
            spd = g->spd;
        }

        float vx = tx - g->x, vy = ty - g->y;
        float d = sqrtf(vx * vx + vy * vy);
        if (d < 0.14f) {
            if (g->alert_t <= 0) {
                g->wp_i = (uint8_t)((g->wp_i + 1) % g->nwp);
                g->wait_t = 0.55f;
            } else {
                g->alert_t = 0;
                g->wait_t = 0.7f;
            }
        } else {
            float want_a = atan2f(vy, vx);
            g->dir = wrap_ang(g->dir + wrap_ang(want_a - g->dir) * clampf(dt * 8.0f, 0.0f, 1.0f));
            float nx = g->x + (vx / d) * spd * dt;
            float ny = g->y + (vy / d) * spd * dt;
            if (!point_blocked(nx, g->y, 0.22f)) g->x = nx;
            if (!point_blocked(g->x, ny, 0.22f)) g->y = ny;
            g->step_ph += spd * dt * 3.5f;
        }
    }

    /* 8. Alert meter & alarm decay */
    if (spotted_now) {
        if (G.alert_meter < 0.05f) plat_sfx(SFX_SPOTTED);
        float fill = 1.25f - 0.20f * (float)G.save.up_cloak;
        G.alert_meter += fill * dt;
        if (G.alert_meter >= 1.0f) raise_alarm(G.px, G.py, "SPOTTED!");
    } else if (G.alarm_t > 0) {
        G.alarm_t -= dt;
        if (G.alarm_t <= 0) {
            G.alarm_t = 0;
            G.alert_meter = 0.25f;
            plat_bgm(BGM_SNEAK);
            game_toast("CLEAR! SNEAK ON", P_EMERALD, 1.5f);
        }
    } else if (G.alert_meter > 0) {
        G.alert_meter -= 0.42f * dt;
        if (G.alert_meter < 0) G.alert_meter = 0;
    }

    /* 9. Smooth isometric camera follow */
    float isx, isy;
    level_grid_to_iso(G.px, G.py, &isx, &isy);
    float k = clampf(dt * 8.5f, 0.0f, 1.0f);
    G.cam_x += (isx - G.cam_x) * k;
    G.cam_y += (isy - G.cam_y) * k;
}
