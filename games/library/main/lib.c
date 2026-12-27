// Retro Amusement Park Game Library OS — portable state machine, JRPG park, Avatar Studio & ParkLink 10P.
#include "lib_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

lib_state_t L;

/* Full 95-character printable ASCII (32..126) circular touch keyboard (Wi-Fi pass & Avatar name) */
const char LIB_KB_KEYS[LIB_KB_PAGES][28] = {
    { 'a','b','c','d','e','f','g',
      'h','i','j','k','l','m','n',
      'o','p','q','r','s','t','u',
      'v','w','x','y','z','_','\b' },
    { 'A','B','C','D','E','F','G',
      'H','I','J','K','L','M','N',
      'O','P','Q','R','S','T','U',
      'V','W','X','Y','Z','-','\b' },
    { '1','2','3','4','5','6','7',
      '8','9','0','!','@','#','$',
      '%','^','&','*','(',')','+',
      '.',',','?','/',':','=','\b' },
    { '~','`','\'','"',';','<','>',
      '[',']','{','}','\\','|','/',
      '-','_','!','@','#','$','%',
      '^','&','*','.',',',' ','\b' },
};

#define QLEN 32
static lib_ev_t s_q[QLEN];
static int s_qh, s_qt;

static void parse_semver(const char *s, int v[3])
{
    v[0] = v[1] = v[2] = 0;
    if (!s) return;
    while (*s == 'v' || *s == 'V' || *s == ' ') s++;
    int idx = 0;
    while (*s && idx < 3) {
        if (*s >= '0' && *s <= '9') v[idx] = v[idx] * 10 + (*s - '0');
        else if (*s == '.') idx++;
        else break;
        s++;
    }
}

int lib_cmp_ver(const char *a, const char *b)
{
    int va[3], vb[3];
    parse_semver(a, va);
    parse_semver(b, vb);
    for (int i = 0; i < 3; i++) {
        if (va[i] < vb[i]) return -1;
        if (va[i] > vb[i]) return 1;
    }
    return 0;
}

bool lib_is_installed(const lib_game_t *g)
{
    return g && L.slot.valid && !strcmp(g->id, L.slot.id);
}

bool lib_has_update(const lib_game_t *g)
{
    return lib_is_installed(g) && lib_cmp_ver(g->ver, L.slot.ver) > 0;
}

bool lib_has_os_update(void)
{
    return L.os_upd.available && L.os_upd.ver[0] &&
           lib_cmp_ver(L.os_upd.ver, plat_os_version()) > 0;
}

bool lib_has_save(int idx)
{
    if (idx < 0 || idx >= L.ngames || idx >= LIB_MAX_GAMES) return false;
    return (L.save_mask & (1ULL << idx)) != 0;
}

static void refresh_save_mask(void)
{
    uint64_t mask = 0;
    if (!L.games) { L.save_mask = 0; return; }
    for (int i = 0; i < L.ngames && i < LIB_MAX_GAMES; i++) {
        if (plat_has_save(L.games[i].id)) mask |= (1ULL << i);
    }
    L.save_mask = mask;
}

void lib_banner(const char *a, const char *b, float secs)
{
    snprintf(L.banner_a, sizeof(L.banner_a), "%.23s", a ? a : "");
    snprintf(L.banner_b, sizeof(L.banner_b), "%.23s", b ? b : "");
    L.banner_t = secs;
}

static void sfx(sfx_t s)
{
    if (L.sound > 0) plat_sfx(s);
}

static void push_park_state(void)
{
    uint8_t ridx = (L.near_poi.type == POI_RIDE && L.near_poi.id >= 0 && L.near_poi.id < 31)
                 ? (uint8_t)L.near_poi.id : PARK_RIDE_NONE;
    /* Transmit spawn-relative coordinates centered at PARK_COORD_ORIGIN so watches with different
     * catalog/room sizes (e.g. 19 games online vs 0 games offline BLE) always appear side-by-side! */
    float rel_x = PARK_COORD_ORIGIN + (L.px - L.world.spawn_x);
    float rel_y = PARK_COORD_ORIGIN + (L.py - L.world.spawn_y);
    park_link_set_local_pos(&L.park, rel_x, rel_y, L.pdir, L.pmoving, ridx);
    plat_park_notify(&L.park);
}

static float player_head_off_y(void);

static void place_player_at_lobby_spawn(void)
{
    /* Deterministic spread along the wide lobby crossroads so nearby watches spawn side-by-side instead of overlapping! */
    static const float OFF_X[8] = {-28.0f, 28.0f, -14.0f, 14.0f, -40.0f, 40.0f, -20.0f, 20.0f};
    static const float OFF_Y[8] = {  0.0f,  0.0f,  10.0f, -10.0f,  6.0f, -6.0f, -12.0f, 12.0f};
    uint16_t nid = L.park.local.node_id ? L.park.local.node_id : plat_node_id();
    uint32_t h = (uint32_t)nid * 2654435761u;
    int slot = (int)((h >> 29) & 7u);
    float sx = L.world.spawn_x + OFF_X[slot];
    float sy = L.world.spawn_y + OFF_Y[slot];
    park_world_clamp_walkable(&sx, &sy, &L.world, L.rides, L.ngames);
    L.px = L.cam_x = sx;
    L.py = sy;
    L.cam_y = sy - player_head_off_y();
}

static void persist_avatar_edit(bool announce)
{
    L.av_edit.registered = 1;
    cart_avatar_sanitize(&L.av_edit);
    L.avatar = L.av_edit;
    L.avatar_registered = true;
    L.av_dirty = false;
    L.av_autosave_t = 0.0f;
    plat_avatar_save(&L.avatar);
    park_link_set_local_avatar(&L.park, &L.avatar);
    push_park_state();
    if (announce) {
        lib_banner("AVATAR SAVED!", "STORED ON WATCH", 1.5f);
    }
}

static void mark_avatar_dirty(void)
{
    cart_avatar_sanitize(&L.av_edit);
    L.avatar = L.av_edit;
    L.av_dirty = true;
    L.av_autosave_t = 0.75f; /* Auto-commit to flash NVS after 0.75s idle so edits never get lost */
}

static void open_avatar_studio(void)
{
    L.av_edit = L.avatar;
    /* New players start on PRESET to pick a quick base; returning players start on HAIR so arrows never nuke skin/hair */
    L.av_cat = L.avatar_registered ? AV_TR_HAIR : AV_TR_DEMO;
    L.av_sub = 0;
    L.av_preview_dir = AV_DIR_DOWN;
    L.av_dirty = false;
    L.av_autosave_t = 0.0f;
    L.prev_mode = L.mode;
    L.mode = MODE_AVATAR;
    L.mode_t = 0;
    L.has_walk_dst = false;
    L.joy_active = false;
    sfx(SFX_OK);
}

static uint8_t avatar_cat_parts_page(uint8_t cat)
{
    switch ((av_trait_t)(cat % AV_TR_COUNT)) {
    case AV_TR_BODY:
    case AV_TR_GEN:
    case AV_TR_AGE:
    case AV_TR_NAME:
        return 2;
    default:
        /* Open Page 1 (SKIN, HAIR, H.COL, HAT, OUTFIT) by default, including from PRESET */
        return 1;
    }
}

static void open_avatar_name_keyb(void)
{
    snprintf(L.kb_pass, sizeof(L.kb_pass), "%s", L.av_edit.name);
    L.kb_len = (int)strlen(L.kb_pass);
    L.kb_page = 1;
    L.av_sub = 0;
    L.mode = MODE_NAME_KEYB;
    L.mode_t = 0;
    sfx(SFX_OK);
}

static void open_poi(const park_poi_t *poi)
{
    if (!poi || poi->type == POI_NONE) return;
    L.has_walk_dst = false;
    L.target_poi.type = POI_NONE;
    switch (poi->type) {
    case POI_RIDE:
        if (poi->id >= 0 && poi->id < L.ngames) {
            L.cur = poi->id;
            L.scroll = (float)L.cur;
            refresh_save_mask();
            L.prev_mode = MODE_PARK;
            L.mode = MODE_CONFIRM;
            L.mode_t = 0;
            L.note_page = 0;
            sfx(SFX_OK);
        }
        break;
    case POI_AVATAR_BOOTH:
        open_avatar_studio();
        break;
    case POI_PARTY_GATE:
        L.prev_mode = MODE_PARK;
        L.mode = MODE_PARTY;
        L.mode_t = 0;
        L.party_page = 0;
        sfx(SFX_OK);
        break;
    case POI_WIFI_BOOTH:
        L.prev_mode = MODE_PARK;
        L.mode = MODE_WIFI;
        L.mode_t = 0;
        sfx(SFX_OK);
        break;
    case POI_PARK_MAP:
        L.prev_mode = MODE_PARK;
        L.mode = MODE_MAP;
        L.mode_t = 0;
        sfx(SFX_OK);
        break;
    default:
        break;
    }
}

static float player_head_off_y(void)
{
    if (L.avatar.age == AV_AGE_KID)  return 28.0f;
    if (L.avatar.age == AV_AGE_TEEN) return 32.0f;
    return 34.0f;
}

static void warp_to_ride(int idx)
{
    float rx = L.world.spawn_x, ry = L.world.spawn_y;
    if (park_world_ride_entrance(idx, L.rides, L.ngames, &rx, &ry)) {
        L.px = rx;
        L.py = ry;
        L.cam_x = rx;
        L.cam_y = ry - player_head_off_y();
        L.player_moved = true;
        L.pdir = AV_DIR_UP;
        L.has_walk_dst = false;
        L.target_poi.type = POI_NONE;
        L.near_poi = park_world_near_poi(L.px, L.py, L.rides, L.games, L.ngames);
        push_park_state();
    }
    L.mode = MODE_PARK;
    L.mode_t = 0;
}

static void seed_offline_slot_entry(void)
{
    if (L.ngames > 0 || !L.slot.valid || !L.games || !L.rides) return;
    lib_game_t *g = &L.games[0];
    memset(g, 0, sizeof(*g));
    snprintf(g->id, sizeof(g->id), "%.23s", L.slot.id);
    snprintf(g->name, sizeof(g->name), "%.23s", L.slot.id);
    for (int i = 0; g->name[i]; i++) {
        if (g->name[i] >= 'a' && g->name[i] <= 'z') g->name[i] = (char)(g->name[i] - 32);
    }
    snprintf(g->genre, sizeof(g->genre), "IN SLOT");
    snprintf(g->ver, sizeof(g->ver), "%.15s", L.slot.ver);
    if (!strcmp(g->id, "monvale"))         { g->shell = 0; g->icon = 0; }
    else if (!strcmp(g->id, "minigp"))     { g->shell = 1; g->icon = 1; }
    else if (!strcmp(g->id, "ringroad"))   { g->shell = 2; g->icon = 2; }
    else if (!strcmp(g->id, "lamplight"))  { g->shell = 3; g->icon = 3; }
    else if (!strcmp(g->id, "chomp"))      { g->shell = 4; g->icon = 4; }
    else if (!strcmp(g->id, "gigawatt"))   { g->shell = 5; g->icon = 5; }
    else if (!strcmp(g->id, "cryptrush"))  { g->shell = 6; g->icon = 6; }
    else if (!strcmp(g->id, "warpdrift"))  { g->shell = 7; g->icon = 7; }
    else if (!strcmp(g->id, "nightheist")) { g->shell = 5; g->icon = 8; }
    else if (!strcmp(g->id, "isekai"))     { g->shell = 1; g->icon = 9; }
    else if (!strcmp(g->id, "novawing"))   { g->shell = 2; g->icon = 10; }
    else if (!strcmp(g->id, "botanica"))   { g->shell = 3; g->icon = 11; }
    else if (!strcmp(g->id, "discodrop"))  { g->shell = 5; g->icon = 12; }
    else if (!strcmp(g->id, "pingpong"))   { g->shell = 6; g->icon = 13; }
    else if (!strcmp(g->id, "hamstersky")) { g->shell = 4; g->icon = 14; }
    else if (!strcmp(g->id, "ventbuddy"))  { g->shell = 7; g->icon = 15; }
    else if (!strcmp(g->id, "pawpounce"))  { g->shell = 4; g->icon = 16; }
    else if (!strcmp(g->id, "gamedemo"))   { g->shell = 2; g->icon = 17; }
    else if (!strcmp(g->id, "pocketwatch")){ g->shell = 1; g->icon = 18; }
    else if (!strcmp(g->id, "bombblitz"))  { g->shell = 0; g->icon = 19; }
    else if (!strcmp(g->id, "acecourt"))   { g->shell = 3; g->icon = 20; }
    else                                   { g->shell = (uint8_t)(park_hash_str(g->id) & 7u); g->icon = LIB_ICON_AUTO; }
    snprintf(g->notes[0], sizeof(g->notes[0]), "OFFLINE CABINET");
    snprintf(g->notes[1], sizeof(g->notes[1]), "JOIN WIFI FOR MORE");
    g->note_n = 2;
    L.ngames = 1;
    L.cur = 0;
    park_world_layout_rides(L.games, L.ngames, L.rides, &L.world);
    if (!L.player_moved) {
        L.px = L.cam_x = L.world.spawn_x;
        L.py = L.world.spawn_y;
        L.cam_y = L.py - player_head_off_y();
    } else {
        park_world_clamp_walkable(&L.px, &L.py, &L.world, L.rides, L.ngames);
    }
}

static void step_cart(int dir)
{
    if (L.ngames <= 1) return;
    int nxt = L.cur + dir;
    if (nxt < 0) nxt = 0;
    if (nxt >= L.ngames) nxt = L.ngames - 1;
    if (nxt != L.cur) {
        L.cur = nxt;
        L.note_page = 0;
        sfx(SFX_TICK);
    }
}

static void trigger_primary_action(void)
{
    if (L.ngames <= 0) {
        if (L.slot.valid) {
            plat_party_handoff_save(&L.park, L.slot.id);
            sfx(SFX_INSERT);
            plat_net_play_slot();
        } else {
            L.prev_mode = L.mode;
            L.mode = MODE_WIFI;
            L.mode_t = 0;
            sfx(SFX_OK);
        }
        return;
    }
    const lib_game_t *g = &L.games[L.cur];
    bool inst = lib_is_installed(g);
    bool upd  = lib_has_update(g);

    if (inst && !upd) {
        plat_party_handoff_save(&L.park, g->id);
        sfx(SFX_INSERT);
        lib_banner("PLAYING", g->name, 2.0f);
        plat_net_play_slot();
        return;
    }

    if (L.net.wifi != WIFI_CONNECTED || !L.net.synced) {
        lib_banner("NEED WIFI", "OPEN WIFI DESK", 1.8f);
        sfx(SFX_ERR);
        return;
    }

    if (L.sto.valid && g->size > 0 && g->size > L.sto.slot_total) {
        char sub[24];
        snprintf(sub, sizeof(sub), "NEED %u.%uMB SLOT",
                 (unsigned)(g->size / (1024u * 1024u)),
                 (unsigned)(((g->size % (1024u * 1024u)) * 10u + 524288u) / (1024u * 1024u)));
        lib_banner("GAME TOO LARGE", sub, 2.2f);
        sfx(SFX_ERR);
        return;
    }

    plat_party_handoff_save(&L.park, g->id);
    L.installing_os = false;
    L.mode = MODE_INSTALL;
    L.mode_t = 0;
    L.net.inst_st = INST_DOWNLOAD;
    L.net.inst_done = 0;
    L.net.inst_total = g->size;
    snprintf(L.net.inst_msg, sizeof(L.net.inst_msg), "STARTING...");
    sfx(SFX_INSERT);
    plat_net_install(g);
}

static void trigger_os_update(bool force)
{
    if (L.net.wifi != WIFI_CONNECTED) {
        lib_banner("NEED WIFI", "OPEN WIFI DESK", 1.8f);
        sfx(SFX_ERR);
        return;
    }
    if (!force && !lib_has_os_update()) {
        lib_banner("UP TO DATE", plat_os_version(), 1.6f);
        sfx(SFX_OK);
        return;
    }
    if (L.sto.valid && L.os_upd.size > 0 && L.sto.factory_total > 0 &&
        L.os_upd.size > L.sto.factory_total) {
        lib_banner("OS TOO LARGE", "NEEDS USB FLASH", 2.2f);
        sfx(SFX_ERR);
        return;
    }
    if (!L.os_upd.bin_path[0]) {
        snprintf(L.os_upd.bin_path, sizeof(L.os_upd.bin_path), "/api/games/library.bin");
    }
    L.installing_os = true;
    L.mode = MODE_INSTALL;
    L.mode_t = 0;
    L.net.inst_st = INST_DOWNLOAD;
    L.net.inst_done = 0;
    L.net.inst_total = L.os_upd.size;
    snprintf(L.net.inst_msg, sizeof(L.net.inst_msg), "STARTING OS...");
    sfx(SFX_INSERT);
    plat_net_install_os(&L.os_upd);
}

static void start_wifi_join(const char *ssid, const char *pass, const char *title)
{
    sfx(SFX_OK);
    plat_lock();
    L.joining_wifi = true;
    L.net.wifi = WIFI_CONNECTING;
    L.net.ip[0] = '\0';
    L.net.err[0] = '\0';
    snprintf(L.net.ssid, sizeof(L.net.ssid), "%.32s", ssid ? ssid : "");
    lib_banner(title ? title : "JOINING...", L.net.ssid, 2.2f);
    L.mode = (L.prev_mode == MODE_SHELF) ? MODE_SHELF : MODE_PARK;
    L.mode_t = 0;
    plat_unlock();
    plat_net_connect_wifi(ssid, pass);
}

static void step_avatar_trait(int delta)
{
    cart_avatar_t *a = &L.av_edit;
    switch ((av_trait_t)(L.av_cat % AV_TR_COUNT)) {
    case AV_TR_DEMO: {
        /* Cycle through all 19 presets: 7 Human Demographics + 6 Dogs + 6 Cats! */
        const int n_presets = cart_av_preset_count();
        int cur = cart_av_preset_index(a);
        if (cur < 0) cur = (delta > 0 ? n_presets - 1 : 0);
        int nxt = (cur + n_presets + delta) % n_presets;
        cart_avatar_apply_preset(a, nxt);
        break;
    }
    case AV_TR_SKIN:
        a->skin = (uint8_t)((a->skin + AV_SKIN_COUNT + delta) % AV_SKIN_COUNT);
        if (!cart_avatar_is_pet(a)) a->demo = AV_DEMO_CUSTOM;
        break;
    case AV_TR_HAIR:
        if (cart_avatar_is_pet(a)) {
            uint8_t nxt = (uint8_t)((a->hair_style + AV_PET_COUNT + delta) % AV_PET_COUNT);
            cart_avatar_apply_pet(a, nxt);
        } else {
            a->hair_style = (uint8_t)((a->hair_style + AV_HAIR_COUNT + delta) % AV_HAIR_COUNT);
            a->demo = AV_DEMO_CUSTOM;
        }
        break;
    case AV_TR_HCOL:
        a->hair_color = (uint8_t)((a->hair_color + AV_HCOL_COUNT + delta) % AV_HCOL_COUNT);
        if (!cart_avatar_is_pet(a)) a->demo = AV_DEMO_CUSTOM;
        break;
    case AV_TR_BODY:
        a->body = (uint8_t)((a->body + AV_BODY_COUNT + delta) % AV_BODY_COUNT);
        break;
    case AV_TR_GEN: {
        bool was_pet = cart_avatar_is_pet(a);
        uint8_t nxt = (uint8_t)((a->gender + AV_GEN_COUNT + delta) % AV_GEN_COUNT);
        if (nxt == AV_GEN_PET) {
            cart_avatar_apply_pet(a, AV_PET_SHIBA);
        } else {
            a->gender = nxt;
            if (was_pet) cart_avatar_apply_demo(a, AV_DEMO_EAST_ASIAN);
        }
        break;
    }
    case AV_TR_AGE:
        a->age = (uint8_t)((a->age + AV_AGE_COUNT + delta) % AV_AGE_COUNT);
        break;
    case AV_TR_OUTFIT:
        a->outfit = (uint8_t)((a->outfit + AV_OUTFIT_COUNT + delta) % AV_OUTFIT_COUNT);
        break;
    case AV_TR_ACC:
        a->accessory = (uint8_t)((a->accessory + AV_ACC_COUNT + delta) % AV_ACC_COUNT);
        break;
    case AV_TR_NAME:
        open_avatar_name_keyb();
        return;
    default:
        break;
    }
    mark_avatar_dirty();
    sfx(SFX_TICK);
}

static int count_nearby_unjoined(void)
{
    int n = 0;
    for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
        if (L.park.peers[i].active && !L.park.peers[i].in_my_party) n++;
    }
    return n;
}

static void handle_tap(float x, float y)
{
    if (L.mode == MODE_DARK) {
        L.mode = MODE_PARK;
        L.mode_t = 0;
        plat_net_sync();
        return;
    }

    /* --- 1. Pure, Simple, Full-Screen Arcade Room (MODE_PARK — ZERO Top/Bottom Controls!) --- */
    if (L.mode == MODE_PARK) {
        /* Full-screen world tap: tap own avatar -> Quick Menu, tap peer -> join, tap cabinet -> play, else walk! */
        float wx = L.cam_x - (float)LC + x;
        float wy = L.cam_y - (float)LC + y;

        /* Tap Replay Button floating above receiving avatar's head -> open REPLAY / DELETE menu! */
        if (L.voice_has_saved && !L.ptt_active &&
            fabsf(wx - L.px) <= 28.0f && wy >= L.py - 96.0f && wy <= L.py - 56.0f) {
            L.has_walk_dst = false;
            L.joy_active = false;
            L.target_poi.type = POI_NONE;
            L.prev_mode = MODE_PARK;
            L.mode = MODE_VOICE_MENU;
            L.mode_t = 0;
            sfx(SFX_OK);
            return;
        }

        /* Tap own big 48x60 avatar -> open clean >=50x50 Quick Menu (Avatar / Party / Map / Wi-Fi) */
        if (fabsf(wx - L.px) < 26.0f && wy >= L.py - 60.0f && wy <= L.py + 10.0f) {
            L.has_walk_dst = false;
            L.joy_active = false;
            L.target_poi.type = POI_NONE;
            L.prev_mode = MODE_PARK;
            L.mode = MODE_MENU;
            L.mode_t = 0;
            sfx(SFX_OK);
            return;
        }

        /* Tap a playable Arcade Cabinet -> open immediately if close, else walk right up to it!
         * Checked BEFORE remote peers so friends standing near a cabinet can never block launching a game. */
        park_poi_t hit = park_world_hit_poi(wx, wy, L.rides, L.games, L.ngames);
        if (hit.type != POI_NONE) {
            float dx = hit.x - L.px, dy = hit.y - L.py;
            if (dx * dx + dy * dy <= 76.0f * 76.0f) {
                open_poi(&hit);
            } else {
                L.walk_dx = hit.x;
                L.walk_dy = hit.y;
                L.has_walk_dst = true;
                L.target_poi = hit;
                sfx(SFX_TICK);
            }
            return;
        }

        /* Tap another player's big 48x60 avatar -> greet & join their party! */
        for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
            const park_peer_t *p = &L.park.peers[i];
            if (!p->active) continue;
            float px = lib_peer_world_x(p);
            float py = lib_peer_world_y(p);
            if (fabsf(wx - px) < 26.0f && wy >= py - 60.0f && wy <= py + 10.0f) {
                if (!p->in_my_party) {
                    park_link_join_nearby(&L.park);
                    push_park_state();
                    plat_park_request_relay();
                    lib_banner("JOINED PARTY", p->avatar.name, 1.8f);
                    sfx(SFX_WIN);
                } else {
                    char sub[24];
                    snprintf(sub, sizeof(sub), "%s SLOT %d", park_transport_tag(p->transport), p->slot + 1);
                    lib_banner(p->avatar.name, sub, 1.6f);
                    sfx(SFX_OK);
                }
                return;
            }
        }

        /* Tap anywhere on the open arcade floor -> walk smoothly so player's head lands on tapped spot! */
        float dst_x = wx;
        float dst_y = wy + player_head_off_y();
        float max_x = (float)(L.world.world_w > 72 ? L.world.world_w - 36 : 100);
        float max_y = (float)(L.world.world_h > 90 ? L.world.world_h - 34 : 100);
        if (dst_x < 36.0f) dst_x = 36.0f;
        if (dst_x > max_x) dst_x = max_x;
        if (dst_y < 54.0f) dst_y = 54.0f;
        if (dst_y > max_y) dst_y = max_y;
        L.walk_dx = dst_x;
        L.walk_dy = dst_y;
        L.has_walk_dst = true;
        L.target_poi.type = POI_NONE;
        return;
    }

    /* --- 1b. Simple Big-Control (>=50x50) Arcade Quick Menu (MODE_MENU) --- */
    if (L.mode == MODE_MENU) {
        if (y >= 40 && y < 97) {
            if (x < 116) {
                open_avatar_studio();
            } else {
                L.prev_mode = MODE_PARK;
                L.mode = MODE_PARTY;
                L.mode_t = 0;
                L.party_page = 0;
                sfx(SFX_OK);
            }
            return;
        }
        if (y >= 97 && y < 155) {
            if (x < 116) {
                L.prev_mode = MODE_PARK;
                L.mode = MODE_MAP;
                L.mode_t = 0;
                sfx(SFX_OK);
            } else {
                L.prev_mode = MODE_PARK;
                L.mode = MODE_WIFI;
                L.mode_t = 0;
                sfx(SFX_OK);
            }
            return;
        }
        if (y >= 155) {
            L.mode = MODE_PARK;
            L.mode_t = 0;
            sfx(SFX_BACK);
        }
        return;
    }

    /* --- 1c. Receiving Avatar Head Voice Message Replay / Delete Menu (MODE_VOICE_MENU) --- */
    if (L.mode == MODE_VOICE_MENU) {
        if (y >= 72 && y < 142) {
            if (x < 116) {
                /* REPLAY saved incoming voice message (with 90s codec & live speech bubble!) */
                plat_voice_replay();
                if (L.voice_has_saved) {
                    float hold = L.voice_saved_dur + 0.8f;
                    if (hold < 2.0f) hold = 2.0f;
                    if (hold > 6.2f) hold = 6.2f;
                    snprintf(L.voice_rx_name, sizeof(L.voice_rx_name), "%.9s",
                             L.voice_saved_name[0] ? L.voice_saved_name : "FRIEND");
                    L.voice_rx_t = hold;
                }
                L.mode = MODE_PARK;
                L.mode_t = 0;
                sfx(SFX_OK);
            } else {
                /* DELETE saved voice message & remove Replay button from avatar's head */
                plat_voice_delete();
                L.voice_has_saved = false;
                L.voice_saved_sid = 0;
                L.voice_saved_name[0] = '\0';
                L.voice_saved_dur = 0.0f;
                L.voice_rx_t = 0.0f;
                for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
                    L.park.peers[i].voice_t = 0.0f;
                }
                L.mode = MODE_PARK;
                L.mode_t = 0;
                lib_banner("VOICE DELETED", "", 1.1f);
                sfx(SFX_BACK);
            }
            return;
        }
        if (y >= 142) {
            L.mode = MODE_PARK;
            L.mode_t = 0;
            sfx(SFX_BACK);
        }
        return;
    }

    /* --- 2. Classic Retro Cartridge Library Shelf (MODE_SHELF — PWR single-press!) ---
     * Top bar (y < 38):      [ROOM] | [● LIB N/M]
     * Middle (y = 38..165):  Swipeable Retro Cartridges (tap center -> Launch/Install, < / > step)
     * Bottom (y >= 166):     [AVATAR] (x < 90) | [VOL] (90..142) | [WIFI] (x >= 142) */
    if (L.mode == MODE_SHELF) {
        if (y < 38) {
            if (x < 96) {
                L.mode = MODE_PARK;
                L.mode_t = 0;
                sfx(SFX_BACK);
            } else if (lib_has_os_update()) {
                L.prev_mode = MODE_SHELF;
                L.mode = MODE_OS_UPDATE;
                L.mode_t = 0;
                sfx(SFX_OK);
            } else {
                L.prev_mode = MODE_SHELF;
                L.mode = MODE_WIFI;
                L.mode_t = 0;
                sfx(SFX_OK);
            }
            return;
        }
        if (y >= 166) {
            if (x < 90) {
                open_avatar_studio();
            } else if (x < 142) {
                /* Cycle Master Volume: MAX(4) -> HI(3) -> MED(2) -> LOW(1) -> MUTE(0) -> MAX(4)! */
                L.sound = (L.sound == 0) ? 4 : (uint8_t)(L.sound - 1);
                plat_set_volume_mode(L.sound);
                sfx(SFX_OK);
            } else {
                L.prev_mode = MODE_SHELF;
                L.mode = MODE_WIFI;
                L.mode_t = 0;
                sfx(SFX_OK);
            }
            return;
        }
        if (L.ngames <= 0) {
            L.prev_mode = MODE_SHELF;
            L.mode = MODE_WIFI;
            L.mode_t = 0;
            sfx(SFX_OK);
            return;
        }
        if (x < 56 && L.cur > 0) { step_cart(-1); return; }
        if (x > 176 && L.cur + 1 < L.ngames) { step_cart(1); return; }
        refresh_save_mask();
        L.prev_mode = MODE_SHELF;
        L.mode = MODE_CONFIRM;
        L.mode_t = 0;
        L.note_page = 0;
        sfx(SFX_OK);
        return;
    }

    /* --- 3. Clear Big-Control (>=50x50) Avatar Studio (MODE_AVATAR) --- */
    if (L.mode == MODE_AVATAR) {
        /* Sub-View 1 & 2: Visual Parts Picker (EVERY button >= 62x50, direct 1-tap category select!) */
        if (L.av_sub == 1 || L.av_sub == 2) {
            bool p1 = (L.av_sub == 1);
            if (y >= 36 && y < 92) {
                if (x < 116) L.av_cat = p1 ? AV_TR_SKIN : AV_TR_BODY;
                else         L.av_cat = p1 ? AV_TR_HAIR : AV_TR_GEN;
                L.av_sub = 0;
                sfx(SFX_OK);
            } else if (y >= 92 && y < 146) {
                if (x < 83) {
                    L.av_cat = p1 ? AV_TR_HCOL : AV_TR_AGE;
                    L.av_sub = 0;
                    sfx(SFX_OK);
                } else if (x < 150) {
                    L.av_cat = p1 ? AV_TR_ACC : AV_TR_DEMO;
                    L.av_sub = 0;
                    sfx(SFX_OK);
                } else if (p1) {
                    L.av_cat = AV_TR_OUTFIT;
                    L.av_sub = 0;
                    sfx(SFX_OK);
                } else {
                    /* NAME tile opens the touch keyboard directly! */
                    open_avatar_name_keyb();
                }
            } else if (y >= 146) {
                if (x < 116) {
                    L.av_sub = p1 ? 2 : 1;
                    sfx(SFX_TICK);
                } else {
                    L.av_sub = 0;
                    sfx(SFX_BACK);
                }
            }
            return;
        }

        /* Sub-View 0: Live Big Avatar + Horizontally Aligned Value Stepper + PARTS / SAVE / RND */
        if (y < 83) {
            /* Tap Avatar stage (92x62 center) -> smooth full 360-deg clockwise spin: DOWN->RIGHT->UP->LEFT->DOWN */
            if (x >= 68 && x <= 164) {
                static const uint8_t ROT[4] = {
                    [AV_DIR_DOWN]  = AV_DIR_RIGHT,
                    [AV_DIR_RIGHT] = AV_DIR_UP,
                    [AV_DIR_UP]    = AV_DIR_LEFT,
                    [AV_DIR_LEFT]  = AV_DIR_DOWN,
                };
                L.av_preview_dir = ROT[L.av_preview_dir & 3u];
                sfx(SFX_TICK);
            }
            return;
        }
        /* Row 1 (y=83..135): [ < 52x50 ]  [ CATEGORY / VALUE 90x50 ]  [ > 52x50 ] */
        if (y < 136) {
            if (x < 70) {
                step_avatar_trait(-1);
            } else if (x > 162) {
                step_avatar_trait(1);
            } else {
                /* Tapping the center trait box opens the Parts Picker to switch category! */
                L.av_sub = avatar_cat_parts_page(L.av_cat);
                sfx(SFX_OK);
            }
            return;
        }
        /* Row 2 (y=136..190): [ PARTS 52x50 ]  [ SAVE 52x50 ]  [ RND 52x50 ] */
        if (x < 89) {
            L.av_sub = avatar_cat_parts_page(L.av_cat);
            sfx(SFX_OK);
        } else if (x <= 143) {
            persist_avatar_edit(true);
            L.av_sub = 0;
            L.mode = MODE_PARK;
            L.mode_t = 0;
            sfx(SFX_WIN);
        } else {
            /* Randomize appearance while preserving the player's current name! */
            char keep_name[CART_AVATAR_NAME_MAX];
            snprintf(keep_name, sizeof(keep_name), "%s", L.av_edit.name);
            uint32_t seed = (uint32_t)(L.t * 1000.0f) ^ ((uint32_t)L.park.local.node_id << 16) ^
                            cart_avatar_pack(&L.av_edit) ^ 0x55AA1337u;
            cart_avatar_randomize(&L.av_edit, seed + 17u);
            snprintf(L.av_edit.name, sizeof(L.av_edit.name), "%s", keep_name);
            mark_avatar_dirty();
            sfx(SFX_OK);
        }
        return;
    }

    /* --- 3b. Avatar Name Touch Keyboard (MODE_NAME_KEYB) --- */
    if (L.mode == MODE_NAME_KEYB) {
        if (y >= 48 && y < 71) {
            if (x < 89)       L.kb_page = 0;
            else if (x < 143) L.kb_page = 1;
            else              L.kb_page = 2;
            sfx(SFX_TICK);
            return;
        }
        if (y >= 71 && y < 166 && x >= 22 && x < 210) {
            int col = (int)((x - 26.0f) / 26.0f);
            int row = (int)((y - 73.0f) / 23.0f);
            if (col < 0) col = 0;
            if (col > 6) col = 6;
            if (row < 0) row = 0;
            if (row > 3) row = 3;
            char ch = LIB_KB_KEYS[L.kb_page % 3][row * 7 + col];
            if (ch == '\b') {
                if (L.kb_len > 0) { L.kb_pass[--L.kb_len] = '\0'; sfx(SFX_BACK); }
            } else if (L.kb_len < CART_AVATAR_NAME_MAX - 1) {
                if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
                L.kb_pass[L.kb_len++] = ch;
                L.kb_pass[L.kb_len] = '\0';
                sfx(SFX_TICK);
            }
            return;
        }
        if (y >= 166) {
            if (x < 125) {
                if (L.kb_len > 0) snprintf(L.av_edit.name, sizeof(L.av_edit.name), "%.9s", L.kb_pass);
                persist_avatar_edit(false);
                L.mode = MODE_AVATAR;
                L.mode_t = 0;
                sfx(SFX_OK);
            } else {
                L.mode = MODE_AVATAR;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
        }
        return;
    }

    /* --- 4. ParkLink 10-Player Multiplayer Hub (MODE_PARTY) --- */
    if (L.mode == MODE_PARTY) {
        /* Tap roster area to page through 10 players */
        if (y >= 79 && y < 138 && L.park.nearby_count > 3) {
            int pages = (L.park.nearby_count + 2) / 3;
            L.party_page = (L.party_page + 1) % (pages > 0 ? pages : 1);
            sfx(SFX_TICK);
            return;
        }
        /* Action Row 1 (y=138..166): Left = JOIN NEAR / SUMMON / HOST 10P | Right = USE CODE */
        if (y >= 138 && y < 167) {
            if (x < 116) {
                int unj = count_nearby_unjoined();
                if (unj > 0) {
                    park_link_join_nearby(&L.park);
                    push_park_state();
                    plat_park_request_relay();
                    lib_banner("JOINED NEARBY!", L.park.local.room_code, 1.8f);
                    sfx(SFX_WIN);
                } else if (L.park.local.in_party && L.ngames > 0) {
                    park_link_summon_ride(&L.park, (uint8_t)L.cur);
                    push_park_state();
                    plat_park_request_relay();
                    lib_banner("SUMMONED ALL!", L.games[L.cur].name, 1.8f);
                    sfx(SFX_WIN);
                } else {
                    park_link_host_party(&L.park);
                    push_park_state();
                    plat_park_request_relay();
                    lib_banner("ROOM CODE:", L.park.local.room_code, 2.0f);
                    sfx(SFX_WIN);
                }
            } else {
                L.code_in[0] = '\0';
                L.code_len = 0;
                L.mode = MODE_CODE_KEYB;
                L.mode_t = 0;
                sfx(SFX_OK);
            }
            return;
        }
        /* Action Row 2 (y >= 167): WIFI | HOST/LEAVE | BACK */
        if (y >= 167) {
            if (x < 90) {
                L.prev_mode = MODE_PARTY;
                L.mode = MODE_WIFI;
                L.mode_t = 0;
                sfx(SFX_OK);
            } else if (x < 142) {
                if (L.park.local.in_party) {
                    park_link_leave_party(&L.park);
                    push_park_state();
                    lib_banner("LEFT PARTY", "OPEN ROAM", 1.3f);
                    sfx(SFX_BACK);
                } else {
                    park_link_host_party(&L.park);
                    push_park_state();
                    plat_park_request_relay();
                    lib_banner("HOSTING 10P", L.park.local.room_code, 1.8f);
                    sfx(SFX_WIN);
                }
            } else {
                L.mode = MODE_PARK;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
        }
        return;
    }

    /* --- 4b. Single-Screen Crockford Base32 8-Char Park Code Keypad (MODE_CODE_KEYB) --- */
    if (L.mode == MODE_CODE_KEYB) {
        if (y >= 62 && y < 162 && x >= 23 && x < 209) {
            int col = (int)((x - 25.0f) / 23.0f);
            int row = (int)((y - 63.0f) / 24.0f);
            if (col >= 0 && col < 8 && row >= 0 && row < 4) {
                int idx = row * 8 + col;
                if (idx < 32 && L.code_len < 8) {
                    L.code_in[L.code_len++] = CART_PARKCODE_ALPHA[idx];
                    L.code_in[L.code_len] = '\0';
                    sfx(SFX_TICK);
                }
            }
            return;
        }
        if (y >= 164) {
            if (x < 90) {
                if (L.code_len > 0) {
                    L.code_in[--L.code_len] = '\0';
                    sfx(SFX_BACK);
                }
            } else if (x < 142) {
                if (park_link_join_code(&L.park, L.code_in)) {
                    push_park_state();
                    plat_park_request_relay();
                    lib_banner("JOINING CODE", L.park.local.room_code, 1.8f);
                    L.mode = MODE_PARTY;
                    L.mode_t = 0;
                    sfx(SFX_WIN);
                } else {
                    lib_banner("BAD CODE!", "CHECK 8 CHARS", 1.6f);
                    sfx(SFX_ERR);
                }
            } else {
                L.mode = MODE_PARTY;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
        }
        return;
    }

    /* --- 5. Dynamic Auto-Scaling Arcade Room Floor Map & Fast-Travel (MODE_MAP) --- */
    if (L.mode == MODE_MAP) {
        if (x >= 41 && x <= 191 && y >= 34 && y <= 169) {
            float ww = (float)(L.world.world_w > 0 ? L.world.world_w : 336);
            float wh = (float)(L.world.world_h > 0 ? L.world.world_h : 264);
            float sx = 144.0f / ww;
            float sy = 129.0f / wh;
            float sc = (sx < sy) ? sx : sy;
            float rw = ww * sc;
            float rh = wh * sc;
            float rx0 = 41.0f + (150.0f - rw) * 0.5f;
            float ry0 = 34.0f + (135.0f - rh) * 0.5f;
            float wx = (x - rx0) / sc;
            float wy = (y - ry0) / sc;

            /* Snap to closest game cabinet standing mat if tapped near a cabinet dot */
            int snap_r = -1;
            float best_d2 = 76.0f * 76.0f;
            for (int i = 0; i < L.ngames; i++) {
                if (!L.rides[i].used) continue;
                float cx = (float)(L.rides[i].tx * PARK_TILE + CAB_W / 2);
                float cy = (float)(L.rides[i].ty * PARK_TILE + CAB_H / 2);
                float dx = wx - cx;
                float dy = wy - cy;
                float d2 = dx * dx + dy * dy;
                if (d2 < best_d2) { best_d2 = d2; snap_r = i; }
            }
            if (snap_r >= 0) {
                L.cur = snap_r;
                warp_to_ride(snap_r);
                lib_banner("WARPED TO", L.games[snap_r].name, 1.4f);
                sfx(SFX_WIN);
            } else {
                park_world_clamp_walkable(&wx, &wy, &L.world, L.rides, L.ngames);
                L.px = L.cam_x = wx;
                L.py = wy;
                L.cam_y = L.py - player_head_off_y();
                L.player_moved = true;
                L.has_walk_dst = false;
                push_park_state();
                L.mode = MODE_PARK;
                L.mode_t = 0;
                sfx(SFX_OK);
            }
            return;
        }
        if (y >= 170) {
            if (x < 93) {
                L.px = L.cam_x = L.world.spawn_x;
                L.py = L.world.spawn_y;
                L.cam_y = L.py - player_head_off_y();
                L.has_walk_dst = false;
                push_park_state();
                L.mode = MODE_PARK;
                L.mode_t = 0;
                sfx(SFX_OK);
            } else if (x < 140) {
                L.mode = MODE_SHELF;
                L.mode_t = 0;
                sfx(SFX_OK);
            } else {
                L.mode = MODE_PARK;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
        }
        return;
    }

    /* --- 6. Ride Boarding / Install / Save Data Prompt (MODE_CONFIRM) --- */
    if (L.mode == MODE_CONFIRM) {
        if (L.ngames <= 0) { L.mode = MODE_PARK; return; }
        const lib_game_t *g = &L.games[L.cur];
        bool saved = lib_has_save(L.cur);
        if (saved) {
            if (y >= 62 && y < 92) {
                trigger_primary_action();
            } else if (y >= 92 && y < 123) {
                plat_wipe_save(g->id);
                L.save_mask &= ~(1ULL << L.cur);
                trigger_primary_action();
            } else if (y >= 123 && y < 155) {
                L.mode = MODE_INFO;
                L.mode_t = 0;
                L.note_page = 0;
                sfx(SFX_OK);
            } else if (y >= 155) {
                L.mode = (L.prev_mode == MODE_SHELF) ? MODE_SHELF : MODE_PARK;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
        } else {
            if (y >= 68 && y < 102) {
                trigger_primary_action();
            } else if (y >= 102 && y < 139) {
                L.mode = MODE_INFO;
                L.mode_t = 0;
                L.note_page = 0;
                sfx(SFX_OK);
            } else if (y >= 139) {
                L.mode = (L.prev_mode == MODE_SHELF) ? MODE_SHELF : MODE_PARK;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
        }
        return;
    }

    /* --- 7. Ride Details & What's New (MODE_INFO) --- */
    if (L.mode == MODE_INFO) {
        if (y >= 166 && y <= 204) {
            if (x < 125) {
                if (lib_has_save(L.cur)) {
                    L.mode = MODE_CONFIRM;
                    L.mode_t = 0;
                    sfx(SFX_OK);
                } else {
                    trigger_primary_action();
                }
            } else {
                L.mode = MODE_CONFIRM;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
            return;
        }
        if (L.ngames > 0 && L.games[L.cur].note_n > 4 && y >= 58 && y <= 162) {
            L.note_page ^= 1;
            sfx(SFX_TICK);
        }
        return;
    }

    /* --- 8. Live Wi-Fi OTA Download & Flash (MODE_INSTALL) --- */
    if (L.mode == MODE_INSTALL) {
        if (L.net.inst_st == INST_ERROR && y >= 168) {
            if (x < 116) {
                if (L.installing_os) trigger_os_update(true);
                else if (L.ngames > 0) trigger_primary_action();
            } else {
                L.installing_os = false;
                L.mode = MODE_PARK;
                L.mode_t = 0;
                L.net.inst_st = INST_IDLE;
                sfx(SFX_BACK);
            }
        }
        return;
    }

    /* --- 8b. Arcade / Library OS Wi-Fi Self-Update Confirmation (MODE_OS_UPDATE) --- */
    if (L.mode == MODE_OS_UPDATE) {
        if (y >= 84 && y < 126) {
            trigger_os_update(false);
        } else if (y >= 126) {
            L.mode = (L.prev_mode == MODE_SHELF || L.prev_mode == MODE_WIFI) ? L.prev_mode : MODE_PARK;
            L.mode_t = 0;
            sfx(SFX_BACK);
        }
        return;
    }

    /* --- 9. Wi-Fi & Server Controls (MODE_WIFI) --- */
    if (L.mode == MODE_WIFI) {
        if (y >= 56 && y < 86) {
            L.mode = MODE_WIFI_SCAN;
            L.mode_t = 0;
            L.scan_page = 0;
            L.scanning = true;
            sfx(SFX_OK);
            plat_net_scan();
        } else if (y >= 86 && y < 116) {
            L.mode = MODE_AP_SETUP;
            L.mode_t = 0;
            L.banner_t = 0;
            sfx(SFX_OK);
            plat_net_ap_start();
        } else if (y >= 116 && y < 146) {
            if (x < 116) {
                lib_banner("SYNCING...", "WAIT", 1.5f);
                sfx(SFX_OK);
                plat_net_sync();
            } else if (plat_net_is_default_server(L.net.server_url)) {
                lib_banner("FIND LAN IP", "SCANNING...", 1.6f);
                sfx(SFX_OK);
                plat_net_find_lan();
            } else {
                lib_banner("VERCEL CLOUD", "DEFAULT SET", 1.6f);
                sfx(SFX_OK);
                plat_net_use_default_server();
            }
        } else if (y >= 146 && y <= 188) {
            if (lib_has_os_update() && x < 138) {
                L.prev_mode = MODE_WIFI;
                L.mode = MODE_OS_UPDATE;
                L.mode_t = 0;
                sfx(SFX_OK);
            } else {
                L.mode = (L.prev_mode == MODE_SHELF || L.prev_mode == MODE_PARTY) ? L.prev_mode : MODE_PARK;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
        }
        return;
    }

    /* --- 10. Nearby 2.4 GHz Wi-Fi Scanner (MODE_WIFI_SCAN) --- */
    if (L.mode == MODE_WIFI_SCAN) {
        if (y >= 50 && y < 160 && !L.scanning && L.scan_n > 0) {
            int row = (int)((y - 50.0f) / 27.0f);
            int idx = L.scan_page * 4 + row;
            if (row >= 0 && row < 4 && idx < L.scan_n) {
                const lib_wifi_ap_t *ap = &L.scan_aps[idx];
                bool failed_this = (L.net.wifi == WIFI_ERROR && !strcmp(L.net.ssid, ap->ssid));
                if (!ap->locked) {
                    start_wifi_join(ap->ssid, "", "JOINING...");
                    return;
                }
                if (ap->saved && !failed_this) {
                    char saved_pass[65] = {0};
                    if (plat_wifi_lookup(ap->ssid, saved_pass, (int)sizeof(saved_pass))) {
                        start_wifi_join(ap->ssid, saved_pass, "JOIN SAVED");
                        return;
                    }
                }
                snprintf(L.kb_ssid, sizeof(L.kb_ssid), "%.32s", ap->ssid);
                L.kb_pass[0] = '\0';
                L.kb_len = 0;
                L.kb_page = 0;
                L.mode = MODE_KEYB;
                L.mode_t = 0;
                sfx(SFX_OK);
            }
            return;
        }
        if (y >= 164) {
            if (x < 90) {
                int pages = (L.scan_n + 3) / 4;
                if (pages > 1) {
                    L.scan_page = (L.scan_page + 1) % pages;
                    sfx(SFX_TICK);
                } else {
                    L.scanning = true;
                    sfx(SFX_OK);
                    plat_net_scan();
                }
            } else if (x < 142) {
                L.scanning = true;
                L.scan_page = 0;
                sfx(SFX_OK);
                plat_net_scan();
            } else {
                L.mode = MODE_WIFI;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
        }
        return;
    }

    /* --- 11. Wi-Fi Password Touch Keyboard (MODE_KEYB — direct 1-tap LOW/CAP/123/SYM tabs!) --- */
    if (L.mode == MODE_KEYB) {
        if (y >= 48 && y < 71) {
            if (x < 70)       L.kb_page = 0; /* LOW */
            else if (x < 115) L.kb_page = 1; /* CAP */
            else if (x < 160) L.kb_page = 2; /* 123 */
            else              L.kb_page = 3; /* SYM */
            sfx(SFX_TICK);
            return;
        }
        if (y >= 71 && y < 166 && x >= 22 && x < 210) {
            int col = (int)((x - 26.0f) / 26.0f);
            int row = (int)((y - 73.0f) / 23.0f);
            if (col < 0) col = 0;
            if (col > 6) col = 6;
            if (row < 0) row = 0;
            if (row > 3) row = 3;
            char ch = LIB_KB_KEYS[L.kb_page % LIB_KB_PAGES][row * 7 + col];
            if (ch == '\b') {
                if (L.kb_len > 0) { L.kb_pass[--L.kb_len] = '\0'; sfx(SFX_BACK); }
            } else if (L.kb_len < 63) {
                L.kb_pass[L.kb_len++] = ch;
                L.kb_pass[L.kb_len] = '\0';
                sfx(SFX_TICK);
            }
            return;
        }
        if (y >= 166) {
            if (x < 125) {
                start_wifi_join(L.kb_ssid, L.kb_pass, "JOINING...");
            } else {
                L.mode = MODE_WIFI_SCAN;
                L.mode_t = 0;
                sfx(SFX_BACK);
            }
        }
        return;
    }

    /* --- 12. SoftAP Setup Portal (MODE_AP_SETUP) --- */
    if (L.mode == MODE_AP_SETUP) {
        if (y >= 158) {
            plat_net_ap_stop();
            L.mode = MODE_WIFI;
            L.mode_t = 0;
            sfx(SFX_BACK);
        }
    }
}

void lib_init(void)
{
    lib_game_t      *prev_games = L.games;
    park_ride_pad_t *prev_rides = L.rides;
    memset(&L, 0, sizeof(L));
    L.games = prev_games ? prev_games : (lib_game_t *)plat_psram_calloc(LIB_MAX_GAMES, sizeof(lib_game_t));
    L.rides = prev_rides ? prev_rides : (park_ride_pad_t *)plat_psram_calloc(LIB_MAX_GAMES, sizeof(park_ride_pad_t));
    if (prev_games) memset(L.games, 0, sizeof(lib_game_t) * LIB_MAX_GAMES);
    if (prev_rides) memset(L.rides, 0, sizeof(park_ride_pad_t) * LIB_MAX_GAMES);

    gfx_init();

    bool loaded = plat_avatar_load(&L.avatar);
    L.avatar_registered = loaded && (L.avatar.registered != 0);
    L.av_edit = L.avatar;
    L.av_preview_dir = AV_DIR_DOWN;

    park_world_init_default(&L.world);
    park_link_init(&L.park, plat_node_id(), &L.avatar);
    place_player_at_lobby_spawn();
    L.pdir = AV_DIR_DOWN;
    push_park_state();
    L.mode = L.avatar_registered ? MODE_PARK : MODE_AVATAR;
    L.prev_mode = MODE_PARK;
    L.last_tick_mode = MODE_DARK;
    L.gyro_on = true; /* Gyro/tilt character movement enabled by default! */
    L.sound = 4; /* Default MAX volume (loud +7.5 dB walkie-talkie + full speaker); adjustable in PWR Library! */
    plat_set_volume_mode(L.sound);
    plat_battery_read(&L.bat);
    plat_storage_read(&L.sto);
    L.bat_poll_t = 0.25f;
    push_park_state();
}

void lib_post(const lib_ev_t *e)
{
    plat_lock();
    int nxt = (s_qt + 1) % QLEN;
    if (nxt != s_qh) {
        s_q[s_qt] = *e;
        s_qt = nxt;
    }
    plat_unlock();
}

void lib_post_simple(ev_type_t type, int a, int b)
{
    lib_ev_t e = {.type = (uint8_t)type, .a = (int16_t)a, .b = (int16_t)b};
    lib_post(&e);
}

void lib_gyro_level(void)
{
    plat_lock();
    if (L.mot.valid) {
        L.gx0 = L.mot.gx;
        L.gy0 = L.mot.gy;
        L.gz0 = L.mot.gz;
        L.gyro_leveled = true;
    } else {
        L.gyro_leveled = false;
    }
    L.gyro_relevel_pending = false;
    L.gyro_settle_t = 0.15f;
    plat_unlock();
}

void lib_gyro_get_neutral(float *gx0, float *gy0, float *gz0)
{
    plat_lock();
    if (gx0) *gx0 = L.gx0;
    if (gy0) *gy0 = L.gy0;
    if (gz0) *gz0 = L.gz0;
    plat_unlock();
}

/* Snapshot current wrist angle immediately AND schedule a clean re-capture right after
 * finger-tap glass recoil finishes (~0.22 s), so forward/back pitch stays dead-center! */
static void schedule_tap_gyro_reset(void)
{
    if (L.mot.valid) {
        L.gx0 = L.mot.gx;
        L.gy0 = L.mot.gy;
        L.gz0 = L.mot.gz;
        L.gyro_leveled = true;
    }
    L.gyro_relevel_pending = true;
    L.gyro_settle_t = 0.22f;
}

void lib_gyro_set_enabled(bool en)
{
    plat_lock();
    L.gyro_on = en;
    if (en && L.mot.valid) {
        L.gx0 = L.mot.gx;
        L.gy0 = L.mot.gy;
        L.gz0 = L.mot.gz;
        L.gyro_leveled = true;
    }
    plat_unlock();
}

bool lib_gyro_is_enabled(void)
{
    return L.gyro_on;
}

static void wake_from_low_power(bool relevel_gyro)
{
    L.idle_t = 0.0f;
    if (L.low_power) {
        L.low_power = false;
        if (relevel_gyro) schedule_tap_gyro_reset();
    }
}

bool lib_is_low_power(void)
{
    return L.low_power && L.mode == MODE_PARK;
}

void lib_set_low_power(bool en)
{
    plat_lock();
    if (en && L.mode == MODE_PARK) {
        L.idle_t = LIB_IDLE_DIM_S;
        L.low_power = true;
        L.has_walk_dst = false;
        L.joy_active = false;
        L.target_poi.type = POI_NONE;
    } else {
        wake_from_low_power(true);
    }
    plat_unlock();
}

void lib_on_motion(const lib_motion_t *m)
{
    if (!m || !m->valid) return;
    plat_lock();
    L.mot = *m;
    if (!L.gyro_leveled) {
        L.gx0 = m->gx;
        L.gy0 = m->gy;
        L.gz0 = m->gz;
        L.gyro_leveled = true;
    }
    /* Deliberate wrist raise / flick wakes out of Arcade Low Power Mode and auto-levels gyro! */
    if (L.low_power && L.mode == MODE_PARK) {
        float wmag = fabsf(m->wx) + fabsf(m->wy) + fabsf(m->wz);
        if (wmag > 130.0f) {
            wake_from_low_power(true);
        }
    }
    plat_unlock();
}

void lib_on_catalog(const lib_game_t *games, int count)
{
    plat_lock();
    if (!L.games || !L.rides) { plat_unlock(); return; }
    if (count > LIB_MAX_GAMES) count = LIB_MAX_GAMES;
    if (count < 0) count = 0;

    char prev_id[24] = {0};
    if (L.ngames > 0 && L.cur < L.ngames) snprintf(prev_id, sizeof(prev_id), "%s", L.games[L.cur].id);

    bool had_sync = L.initial_synced;
    int old_n = L.ngames;

    if (count > 0 && games) {
        /* Compare directly against existing L.games BEFORE overwriting (zero stack arrays!) */
        int new_idx = -1;
        char new_name[24] = {0};
        char upd_name[24] = {0};
        if (had_sync) {
            for (int i = 0; i < count; i++) {
                int match = -1;
                for (int j = 0; j < old_n; j++) {
                    if (!strcmp(games[i].id, L.games[j].id)) { match = j; break; }
                }
                if (match < 0 && new_idx < 0) {
                    new_idx = i;
                    snprintf(new_name, sizeof(new_name), "%.23s", games[i].name);
                } else if (match >= 0 && lib_cmp_ver(games[i].ver, L.games[match].ver) > 0 && !upd_name[0]) {
                    snprintf(upd_name, sizeof(upd_name), "%.23s", games[i].name);
                }
            }
        }

        memcpy(L.games, games, (size_t)count * sizeof(lib_game_t));
        L.ngames = count;
        L.initial_synced = true;
        park_world_layout_rides(L.games, L.ngames, L.rides, &L.world);
        if (!had_sync || !L.player_moved) {
            place_player_at_lobby_spawn();
        } else {
            park_world_clamp_walkable(&L.px, &L.py, &L.world, L.rides, L.ngames);
        }
        L.near_poi = park_world_near_poi(L.px, L.py, L.rides, L.games, L.ngames);

        int found = -1;
        if (had_sync && new_idx >= 0 && (L.mode == MODE_SHELF || L.mode == MODE_PARK) && !L.touch) {
            found = new_idx;
        } else if (had_sync && prev_id[0]) {
            for (int i = 0; i < L.ngames; i++)
                if (!strcmp(L.games[i].id, prev_id)) { found = i; break; }
        }
        if (found < 0 && L.slot.valid) {
            for (int i = 0; i < L.ngames; i++)
                if (!strcmp(L.games[i].id, L.slot.id)) { found = i; break; }
        }
        if (found < 0 && prev_id[0]) {
            for (int i = 0; i < L.ngames; i++)
                if (!strcmp(L.games[i].id, prev_id)) { found = i; break; }
        }
        L.cur = found >= 0 ? found : 0;
        if (!had_sync && !L.dragging_shelf) {
            L.scroll = (float)L.cur;
            L.scroll_vel = 0;
        }
        if (L.mode == MODE_SHELF || L.mode == MODE_PARK) {
            if (new_name[0]) {
                lib_banner("NEW GAME!", new_name, 2.2f);
                sfx(SFX_OK);
            } else if (upd_name[0]) {
                lib_banner("GAME UPDATED!", upd_name, 2.2f);
                sfx(SFX_OK);
            } else if (L.manual_sync_pending) {
                char sub[24];
                snprintf(sub, sizeof(sub), "%d ARCADE GAMES", L.ngames);
                lib_banner("SYNCED!", sub, 1.1f);
                sfx(SFX_OK);
            }
        }
        L.manual_sync_pending = false;
    } else if (!had_sync) {
        L.ngames = 0;
        L.cur = 0;
        L.scroll = 0;
        seed_offline_slot_entry();
    }
    refresh_save_mask();
    plat_unlock();
}

bool lib_can_auto_sync(void)
{
    return L.mode == MODE_PARK || L.mode == MODE_SHELF || L.mode == MODE_WIFI ||
           L.mode == MODE_PARTY || L.mode == MODE_MENU;
}

void lib_on_os_update(const lib_os_update_t *upd)
{
    int play_sfx = -1;
    plat_lock();
    if (upd && upd->available && upd->ver[0]) {
        L.os_upd = *upd;
        if (lib_has_os_update() && strcmp(L.os_upd_announced, L.os_upd.ver) != 0) {
            snprintf(L.os_upd_announced, sizeof(L.os_upd_announced), "%.15s", L.os_upd.ver);
            if (L.mode == MODE_PARK || L.mode == MODE_SHELF || L.mode == MODE_WIFI) {
                char sub[24];
                snprintf(sub, sizeof(sub), "V%.10s -> PWR", L.os_upd.ver);
                lib_banner("ARCADE OS UPDATE!", sub, 3.0f);
                play_sfx = SFX_WIN;
            }
        }
    }
    plat_unlock();
    if (play_sfx >= 0) sfx((sfx_t)play_sfx);
}

void lib_enter_os_flash_ui(const char *ver)
{
    plat_lock();
    L.installing_os = true;
    L.mode = MODE_INSTALL;
    L.mode_t = 0;
    L.os_upd.available = true;
    snprintf(L.os_upd.ver, sizeof(L.os_upd.ver), "%.15s", (ver && ver[0]) ? ver : plat_os_version());
    L.net.inst_st = INST_DOWNLOAD;
    L.net.inst_done = 0;
    L.net.inst_total = 100;
    snprintf(L.net.inst_msg, sizeof(L.net.inst_msg), "UPDATING FACTORY");
    plat_unlock();
}

void lib_on_slot(const lib_slot_t *slot)
{
    plat_lock();
    if (slot) L.slot = *slot;
    plat_storage_read(&L.sto);
    seed_offline_slot_entry();
    if (L.slot.valid && L.ngames > 0) {
        for (int i = 0; i < L.ngames; i++) {
            if (!strcmp(L.games[i].id, L.slot.id)) {
                L.cur = i;
                L.scroll = (float)i;
                break;
            }
        }
    }
    refresh_save_mask();
    plat_unlock();
}

void lib_on_net_status(const lib_net_status_t *st)
{
    int play_sfx = -1;
    plat_lock();
    if (st) {
        lib_inst_st_t old_ist = L.net.inst_st;
        uint32_t old_done = L.net.inst_done, old_tot = L.net.inst_total;
        char old_msg[32];
        memcpy(old_msg, L.net.inst_msg, sizeof(old_msg));
        L.net = *st;
        if (L.mode == MODE_INSTALL && old_ist != INST_IDLE) {
            L.net.inst_st = old_ist;
            L.net.inst_done = old_done;
            L.net.inst_total = old_tot;
            memcpy(L.net.inst_msg, old_msg, sizeof(old_msg));
        }

        /* Propagate Wi-Fi LAN IPv4 into ParkLink so IP-based Park Codes update automatically! */
        uint32_t lan_ip = 0;
        if (st->wifi == WIFI_CONNECTED && st->ip[0]) cart_ipv4_parse(st->ip, &lan_ip);
        park_link_set_local_ip(&L.park, lan_ip, 0, st->wifi == WIFI_CONNECTED);
        L.park.lan_ready = (st->wifi == WIFI_CONNECTED);

        if (L.mode == MODE_AP_SETUP && st->wifi == WIFI_CONNECTED) {
            L.mode = MODE_PARK;
            L.mode_t = 0;
            L.joining_wifi = false;
            lib_banner("WIFI READY!", st->ssid, 1.8f);
            play_sfx = SFX_OK;
        } else if (L.joining_wifi) {
            if (st->wifi == WIFI_CONNECTED) {
                L.joining_wifi = false;
                lib_banner("WIFI ONLINE!", st->ssid[0] ? st->ssid : st->ip, 1.8f);
                play_sfx = SFX_OK;
            } else if (st->wifi == WIFI_ERROR) {
                L.joining_wifi = false;
                lib_banner("WIFI FAILED", st->err[0] ? st->err : "RETRY", 2.6f);
                play_sfx = SFX_ERR;
            }
        }
    }
    plat_unlock();
    if (play_sfx >= 0) sfx((sfx_t)play_sfx);
}

void lib_on_install_progress(lib_inst_st_t st, uint32_t done, uint32_t total, const char *msg)
{
    plat_lock();
    L.net.inst_st = st;
    L.net.inst_done = done;
    L.net.inst_total = total;
    snprintf(L.net.inst_msg, sizeof(L.net.inst_msg), "%.31s", msg ? msg : "");
    if (st == INST_DONE) sfx(SFX_WIN);
    else if (st == INST_ERROR) sfx(SFX_ERR);
    plat_unlock();
}

void lib_on_wifi_scan(const lib_wifi_ap_t *aps, int count)
{
    plat_lock();
    if (count < 0) count = 0;
    if (count > LIB_MAX_SCAN) count = LIB_MAX_SCAN;
    if (count > 0 && aps) memcpy(L.scan_aps, aps, (size_t)count * sizeof(lib_wifi_ap_t));
    L.scan_n = count;
    if (L.scan_page * 4 >= L.scan_n) L.scan_page = 0;
    L.scanning = false;
    plat_unlock();
}

void lib_on_park_ble_beacon(const uint8_t *data, int len, int8_t rssi)
{
    plat_lock();
    bool was_in = L.park.local.in_party;
    uint16_t was_rid = L.park.local.room_id;
    L.park.ble_ready = true;
    park_ble_ingest(&L.park, data, len, rssi, L.t);
    if (L.park.local.in_party != was_in || L.park.local.room_id != was_rid) {
        push_park_state();
    }
    plat_unlock();
}

void lib_on_park_udp_packet(const uint8_t *data, int len, uint32_t src_ip, uint16_t src_port, bool is_lan)
{
    plat_lock();
    bool was_in = L.park.local.in_party;
    uint16_t was_rid = L.park.local.room_id;
    L.park.lan_ready = true;
    park_udp_ingest(&L.park, data, len, src_ip, src_port, is_lan, L.t);
    if (L.park.local.in_party != was_in || L.park.local.room_id != was_rid) {
        push_park_state();
    }
    plat_unlock();
}

void lib_on_park_relay_peer(uint16_t node_id, uint16_t room_id, bool is_host,
                            uint32_t dna, const char *name, float x, float y,
                            uint8_t dir, uint8_t emote, uint8_t ride,
                            uint8_t sride, uint8_t sseq, uint32_t peer_ip)
{
    plat_lock();
    L.park.relay_ready = true;
    park_relay_ingest(&L.park, node_id, room_id, is_host, dna, name, x, y,
                      dir, emote, ride, sride, sseq, peer_ip, L.t);
    plat_unlock();
}

void lib_on_park_transport_ready(bool ble_ok, bool lan_ok, bool relay_ok, uint32_t pub_ipv4)
{
    plat_lock();
    L.park.ble_ready   = ble_ok;
    L.park.lan_ready   = lan_ok;
    L.park.relay_ready = relay_ok;
    if (pub_ipv4 != 0) {
        park_link_set_local_ip(&L.park, L.park.local.lan_ipv4, pub_ipv4, L.net.wifi == WIFI_CONNECTED);
    }
    plat_unlock();
}

void lib_on_voice_msg(uint16_t sender_id, const char *sender_name, float duration_s)
{
    plat_lock();
    float hold = duration_s + 0.8f;
    if (hold < 2.0f) hold = 2.0f;
    if (hold > 6.2f) hold = 6.2f;
    bool matched = false;
    for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
        park_peer_t *p = &L.park.peers[i];
        if (p->active && p->node_id == sender_id) {
            p->voice_t = hold;
            p->emote = PL_EMOTE_TALK;
            p->emote_t = hold;
            matched = true;
            break;
        }
    }
    if (!matched && sender_name && sender_name[0]) {
        for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
            park_peer_t *p = &L.park.peers[i];
            if (p->active && !strcmp(p->avatar.name, sender_name)) {
                p->voice_t = hold;
                p->emote = PL_EMOTE_TALK;
                p->emote_t = hold;
                break;
            }
        }
    }
    snprintf(L.voice_rx_name, sizeof(L.voice_rx_name), "%.9s",
             (sender_name && sender_name[0]) ? sender_name : "FRIEND");
    L.voice_rx_t = hold;
    L.voice_has_saved = true;
    L.voice_saved_sid = sender_id;
    snprintf(L.voice_saved_name, sizeof(L.voice_saved_name), "%.9s", L.voice_rx_name);
    L.voice_saved_dur = (duration_s > 0.1f) ? duration_s : 1.0f;
    /* Incoming audio over Wi-Fi or BLE immediately wakes the watch from Arcade Low Power Mode! */
    wake_from_low_power(true);
    plat_unlock();
}

void lib_park_host(void)
{
    plat_lock();
    park_link_host_party(&L.park);
    push_park_state();
    plat_unlock();
    plat_park_request_relay();
}

bool lib_park_join_code(const char *code)
{
    plat_lock();
    bool ok = park_link_join_code(&L.park, code);
    if (ok) push_park_state();
    plat_unlock();
    if (ok) plat_park_request_relay();
    return ok;
}

void lib_park_join_nearby(void)
{
    plat_lock();
    park_link_join_nearby(&L.park);
    push_park_state();
    plat_unlock();
    plat_park_request_relay();
}

static void drain_events(void)
{
    for (;;) {
        plat_lock();
        if (s_qh == s_qt) { plat_unlock(); break; }
        lib_ev_t e = s_q[s_qh];
        s_qh = (s_qh + 1) % QLEN;
        plat_unlock();

        switch (e.type) {
        case EV_TOUCH_DOWN:
            if (L.low_power && L.mode == MODE_PARK) {
                /* First touch wakes dimmed Arcade cleanly without accidentally launching a cabinet! */
                wake_from_low_power(true);
                L.wake_swallow_up = true;
                L.touch = true;
                L.touch_t = 0;
                L.touch_dragged = false;
                L.touch_held_fired = false;
                L.tx0 = L.tx = e.x;
                L.ty0 = L.ty = e.y;
                L.joy_active = false;
                break;
            }
            L.idle_t = 0.0f;
            L.wake_swallow_up = false;
            L.touch = true;
            L.touch_t = 0;
            L.touch_dragged = false;
            L.touch_held_fired = false;
            L.tx0 = L.tx = e.x;
            L.ty0 = L.ty = e.y;
            L.joy_active = false;
            if (L.mode == MODE_SHELF && L.ngames > 1 && e.y >= 34.0f && e.y < 166.0f) {
                L.dragging_shelf = true;
                L.scroll_start = L.scroll;
                L.scroll_vel = 0;
            } else {
                L.dragging_shelf = false;
            }
            if (L.mode == MODE_PARK) {
                L.joy_x0 = e.x;
                L.joy_y0 = e.y;
                if (L.mot.valid) {
                    L.gx0 = L.mot.gx;
                    L.gy0 = L.mot.gy;
                    L.gz0 = L.mot.gz;
                    L.gyro_leveled = true;
                }
            }
            break;
        case EV_TOUCH_MOVE: {
            if (L.wake_swallow_up) break;
            L.idle_t = 0.0f;
            float prev_x = L.tx;
            L.tx = e.x;
            L.ty = e.y;
            float dist_sq = (L.tx - L.tx0) * (L.tx - L.tx0) + (L.ty - L.ty0) * (L.ty - L.ty0);
            if (dist_sq > (L.mode == MODE_SHELF ? 49.0f : 144.0f)) L.touch_dragged = true;

            if (L.mode == MODE_PARK && L.touch_dragged) {
                L.joy_active = true;
                L.has_walk_dst = false;
                L.target_poi.type = POI_NONE;
            } else if (L.dragging_shelf && L.mode == MODE_SHELF && L.ngames > 1) {
                float raw = L.scroll_start - (L.tx - L.tx0) / 86.0f;
                float lo = -0.35f, hi = (float)(L.ngames - 1) + 0.35f;
                if (raw < lo) raw = lo;
                if (raw > hi) raw = hi;
                float inst_vel = -(L.tx - prev_x) / 86.0f;
                L.scroll_vel = L.scroll_vel * 0.55f + inst_vel * 0.45f;
                L.scroll = raw;
                int nearest = (int)floorf(L.scroll + 0.5f);
                if (nearest < 0) nearest = 0;
                if (nearest >= L.ngames) nearest = L.ngames - 1;
                if (nearest != L.cur) {
                    L.cur = nearest;
                    L.note_page = 0;
                    sfx(SFX_TICK);
                }
            }
            break;
        }
        case EV_TOUCH_UP: {
            bool was_drag = L.touch_dragged;
            bool was_shelf = L.dragging_shelf;
            bool was_held = L.touch_held_fired;
            bool was_joy = L.joy_active;
            bool was_wake = L.wake_swallow_up;
            L.touch = false;
            L.touch_t = 0;
            L.touch_dragged = false;
            L.touch_held_fired = false;
            L.dragging_shelf = false;
            L.joy_active = false;
            L.wake_swallow_up = false;
            L.idle_t = 0.0f;
            if (L.mode == MODE_PARK) {
                /* Every tap or drag release resets the default neutral gyro angle (roll + forward/back pitch)
                 * after a brief 0.22 s settle so tap-to-walk & gyro never fight each other! */
                schedule_tap_gyro_reset();
            }
            if (was_held || was_joy || was_wake) break;
            if (L.mode == MODE_SHELF && was_shelf && was_drag && L.ngames > 1) {
                int start_idx = (int)floorf(L.scroll_start + 0.5f);
                float projected = L.scroll + L.scroll_vel * 2.5f;
                int target = (int)floorf(projected + 0.5f);
                float dx = e.x - L.tx0;
                /* Zero snap-back: a clear >=16px left/right swipe ALWAYS advances even if finger slowed on lift! */
                if (target == start_idx && fabsf(dx) >= 16.0f) {
                    target = start_idx + (dx < 0.0f ? 1 : -1);
                }
                if (target < 0) target = 0;
                if (target >= L.ngames) target = L.ngames - 1;
                if (target != L.cur) {
                    L.cur = target;
                    L.note_page = 0;
                    sfx(SFX_TICK);
                }
            } else {
                handle_tap(e.x, e.y);
            }
            break;
        }
        case EV_BOOT_DOWN:
            /* Non-power button (BOOT / GPIO 0) = Push-to-Talk walkie-talkie (also wakes Low Power Mode)! */
            wake_from_low_power(true);
            if (L.mode == MODE_DARK) {
                L.mode = MODE_PARK;
                L.mode_t = 0;
                plat_net_sync();
            } else if (L.mode != MODE_INSTALL && !L.ptt_active) {
                L.ptt_active = true;
                L.ptt_t = 0.0f;
                L.ptt_sent_t = 0.0f;
                L.park.local.emote = PL_EMOTE_TALK;
                push_park_state();
                plat_ptt_start();
            }
            break;
        case EV_BOOT_UP:
            if (L.ptt_active) {
                L.ptt_active = false;
                L.park.local.emote = PL_EMOTE_NONE;
                if (L.ptt_t >= 0.12f) L.ptt_sent_t = 0.9f;
                push_park_state();
                plat_ptt_stop_and_send(&L.park);
            }
            break;
        case EV_PWR_TAP:
            if (L.low_power && L.mode == MODE_PARK) {
                /* First PWR tap while dimmed wakes the Arcade straight back to full brightness! */
                wake_from_low_power(true);
                sfx(SFX_OK);
                break;
            }
            L.idle_t = 0.0f;
            if (L.mode == MODE_DARK) {
                L.mode = MODE_SHELF;
                L.mode_t = 0;
                L.scroll = (float)L.cur;
                plat_net_sync();
            } else if (L.mode == MODE_PARK) {
                /* Single PWR press (non-hold) syncs AND toggles to the classic Cartridge Library! */
                L.has_walk_dst = false;
                L.joy_active = false;
                L.target_poi.type = POI_NONE;
                L.mode = MODE_SHELF;
                L.mode_t = 0;
                L.scroll = (float)L.cur;
                if (L.net.wifi == WIFI_CONNECTED || L.net.wifi == WIFI_CONNECTING || L.net.ssid[0]) {
                    L.manual_sync_pending = true;
                    plat_net_sync();
                    plat_park_request_relay();
                }
                sfx(SFX_OK);
            } else if (L.mode == MODE_SHELF) {
                /* Pressing PWR again in the Library toggles right back to the Amusement Park! */
                L.dragging_shelf = false;
                L.mode = MODE_PARK;
                L.mode_t = 0;
                sfx(SFX_BACK);
            } else if (L.mode == MODE_AP_SETUP) {
                plat_net_ap_stop();
                L.mode = MODE_WIFI;
                L.mode_t = 0;
                sfx(SFX_BACK);
            } else if (L.mode == MODE_KEYB) {
                L.mode = MODE_WIFI_SCAN;
                L.mode_t = 0;
                sfx(SFX_BACK);
            } else if (L.mode == MODE_NAME_KEYB) {
                L.mode = MODE_AVATAR;
                L.mode_t = 0;
                sfx(SFX_BACK);
            } else if (L.mode == MODE_CODE_KEYB) {
                L.mode = MODE_PARTY;
                L.mode_t = 0;
                sfx(SFX_BACK);
            } else if (L.mode == MODE_WIFI_SCAN) {
                L.mode = MODE_WIFI;
                L.mode_t = 0;
                sfx(SFX_BACK);
            } else if (L.mode == MODE_MENU || L.mode == MODE_VOICE_MENU) {
                L.mode = MODE_PARK;
                L.mode_t = 0;
                sfx(SFX_BACK);
            } else if (L.mode == MODE_AVATAR) {
                persist_avatar_edit(false);
                L.av_sub = 0;
                L.mode = MODE_SHELF;
                L.mode_t = 0;
                L.scroll = (float)L.cur;
                sfx(SFX_OK);
            } else if (L.mode != MODE_INSTALL) {
                L.mode = MODE_SHELF;
                L.mode_t = 0;
                L.scroll = (float)L.cur;
                sfx(SFX_BACK);
            }
            break;
        case EV_PWR_HOLD:
            wake_from_low_power(false);
            if (L.mode == MODE_DARK) {
                L.mode = MODE_PARK;
                L.mode_t = 0;
                plat_net_sync();
            } else if (L.mode != MODE_INSTALL) {
                if (L.mode == MODE_AVATAR || L.av_dirty) persist_avatar_edit(false);
                if (L.mode == MODE_AP_SETUP) plat_net_ap_stop();
                L.mode = MODE_DARK;
                L.mode_t = 0;
                plat_power_off();
            }
            break;
        case EV_NET_SYNC:
            plat_net_sync();
            break;
        case EV_NET_INSTALL:
            if (e.a >= 0 && e.a < L.ngames) {
                L.cur = e.a;
                trigger_primary_action();
            }
            break;
        case EV_NET_OS_UPDATE:
            trigger_os_update(true);
            break;
        case EV_NET_PLAY:
            plat_party_handoff_save(&L.park, L.slot.valid ? L.slot.id : "");
            plat_net_play_slot();
            break;
        case EV_NET_AP_TOGGLE:
            if (L.mode == MODE_AP_SETUP) { plat_net_ap_stop(); L.mode = MODE_PARK; }
            else { L.mode = MODE_AP_SETUP; L.mode_t = 0; plat_net_ap_start(); }
            break;
        case EV_OPEN_MODE:
            wake_from_low_power(false);
            if (e.a >= 0 && e.a < MODE_DARK) {
                if (e.a == MODE_AVATAR) open_avatar_studio();
                else { L.mode = (lib_mode_t)e.a; L.mode_t = 0; }
            }
            break;
        default: break;
        }
    }
}

void lib_tick(float t, float dt)
{
    if (dt > 0.1f) dt = 0.1f;
    L.t = t;
    L.mode_t += dt;
    if (L.banner_t > 0.0f) L.banner_t = fmaxf(0.0f, L.banner_t - dt);
    if (L.emote_t > 0.0f) {
        L.emote_t -= dt;
        if (L.emote_t <= 0.0f) {
            L.emote_t = 0.0f;
            park_link_emote(&L.park, PL_EMOTE_NONE);
        }
    }
    if (L.av_dirty) {
        L.av_autosave_t -= dt;
        if (L.av_autosave_t <= 0.0f) {
            persist_avatar_edit(false);
        }
    }

    L.bat_poll_t -= dt;
    if (L.bat_poll_t <= 0.0f) {
        plat_battery_read(&L.bat);
        L.bat_poll_t = 4.0f;
    }

    drain_events();

    /* Auto-level neutral 3D wrist angle whenever entering or returning to the Arcade Room! */
    if (L.mode == MODE_PARK && L.last_tick_mode != MODE_PARK) {
        schedule_tap_gyro_reset();
    }
    L.last_tick_mode = L.mode;
    if (L.gyro_settle_t > 0.0f) {
        L.gyro_settle_t = fmaxf(0.0f, L.gyro_settle_t - dt);
        if (L.gyro_settle_t <= 0.0f && L.gyro_relevel_pending) {
            L.gyro_relevel_pending = false;
            if (L.mot.valid) {
                L.gx0 = L.mot.gx;
                L.gy0 = L.mot.gy;
                L.gz0 = L.mot.gz;
                L.gyro_leveled = true;
            }
        }
    }
    /* If watch booted resting face-down/sideways on a cable (gz0 < 0.05) and gets picked up
     * face-up (gz > 0.25) and held steady, auto-relevel to the user's hand automatically! */
    if (L.mode == MODE_PARK && L.mot.valid && L.gyro_leveled && !L.touch &&
        L.gz0 < 0.05f && L.mot.gz > 0.25f) {
        float wmag = fabsf(L.mot.wx) + fabsf(L.mot.wy) + fabsf(L.mot.wz);
        if (wmag < 35.0f) {
            L.gyro_pickup_t += dt;
            if (L.gyro_pickup_t >= 0.25f) {
                L.gx0 = L.mot.gx;
                L.gy0 = L.mot.gy;
                L.gz0 = L.mot.gz;
                L.gyro_pickup_t = 0.0f;
            }
        } else {
            L.gyro_pickup_t = 0.0f;
        }
    } else {
        L.gyro_pickup_t = 0.0f;
    }

    /* --- Park Overworld JRPG Movement (Touch Drag / Tap-Walk / Default-ON Gyro Tilt) & Smooth Camera --- */
    L.pmoving = false;
    if (L.mode == MODE_PARK) {
        if (!L.low_power) {
        float vx = 0.0f, vy = 0.0f;
        const float speed = 96.0f; /* crisp 4 tiles/sec HD-2D JRPG brisk stroll */

        /* Compute default-ON 3D angular gyro/tilt steering relative to auto-leveled wrist angle:
         * uses exact signed atan2 pitch/roll so sensitivity stays identical flat (0 deg) OR upright (80 deg)! */
        float gvx = 0.0f, gvy = 0.0f, glen = 0.0f;
        if (L.gyro_on && L.mot.valid && L.gyro_leveled && !L.touch && L.gyro_settle_t <= 0.0f) {
            float ryz  = sqrtf(L.mot.gy * L.mot.gy + L.mot.gz * L.mot.gz);
            float ryz0 = sqrtf(L.gy0 * L.gy0 + L.gz0 * L.gz0);
            float gdx = atan2f(L.mot.gx * ryz0 - ryz * L.gx0, L.mot.gx * L.gx0 + ryz * ryz0);
            float gdy = atan2f(L.mot.gy * L.gz0 - L.mot.gz * L.gy0, L.mot.gy * L.gy0 + L.mot.gz * L.gz0);
            glen = sqrtf(gdx * gdx + gdy * gdy);
            if (glen > 0.095f) { /* ~5.5 deg deadzone: rock-steady when held naturally */
                float raw = fminf(1.0f, (glen - 0.095f) / (0.38f - 0.095f)); /* full speed at ~22 deg */
                float mag = raw * (0.45f + 0.55f * raw);
                gvx = (gdx / glen) * (speed * 1.08f) * mag;
                gvy = (gdy / glen) * (speed * 1.08f) * mag;
            }
        }

        if (L.joy_active && L.touch) {
            float dx = L.tx - L.joy_x0;
            float dy = L.ty - L.joy_y0;
            float len = sqrtf(dx * dx + dy * dy);
            if (len > 6.0f) {
                float mag = fminf(1.0f, len / 32.0f);
                vx = (dx / len) * speed * mag;
                vy = (dy / len) * speed * mag;
            }
        } else if (L.has_walk_dst) {
            /* Let tap-to-walk complete cleanly unless user deliberately tilts > ~18 deg away from tap posture! */
            if (glen > 0.32f) {
                L.has_walk_dst = false;
                L.target_poi.type = POI_NONE;
                vx = gvx;
                vy = gvy;
            } else {
                float dx = L.walk_dx - L.px;
                float dy = L.walk_dy - L.py;
                float dist = sqrtf(dx * dx + dy * dy);
                if (dist < 6.0f) {
                    L.has_walk_dst = false;
                    if (L.target_poi.type != POI_NONE) {
                        park_poi_t p = L.target_poi;
                        L.target_poi.type = POI_NONE;
                        open_poi(&p);
                    }
                } else {
                    vx = (dx / dist) * speed;
                    vy = (dy / dist) * speed;
                }
            }
        } else {
            vx = gvx;
            vy = gvy;
        }

        if (fabsf(vx) > 1.0f || fabsf(vy) > 1.0f) {
            float old_x = L.px, old_y = L.py;
            park_world_move(&L.world, &L.px, &L.py, vx * dt, vy * dt, L.rides, L.ngames);
            float moved = fabsf(L.px - old_x) + fabsf(L.py - old_y);
            if (moved > 0.05f) {
                L.pmoving = true;
                L.player_moved = true;
                L.walk_anim += dt * 7.5f;
                if (fabsf(vx) > fabsf(vy)) L.pdir = (vx > 0) ? AV_DIR_RIGHT : AV_DIR_LEFT;
                else                       L.pdir = (vy > 0) ? AV_DIR_DOWN  : AV_DIR_UP;
            } else if (L.has_walk_dst) {
                /* Blocked while tap-walking: stop cleanly instead of jittering */
                L.has_walk_dst = false;
                if (L.target_poi.type != POI_NONE) {
                    float dx = L.target_poi.x - L.px, dy = L.target_poi.y - L.py;
                    if (dx * dx + dy * dy <= 52.0f * 52.0f) {
                        park_poi_t p = L.target_poi;
                        L.target_poi.type = POI_NONE;
                        open_poi(&p);
                    } else {
                        L.target_poi.type = POI_NONE;
                    }
                }
            }
        }

        /* Smooth camera follow keeping the player's HEAD dead-center of the circular display! */
        float c_lerp = fminf(1.0f, dt * 9.0f);
        float target_cam_y = L.py - player_head_off_y();
        L.cam_x += (L.px - L.cam_x) * c_lerp;
        L.cam_y += (target_cam_y - L.cam_y) * c_lerp;

        L.near_poi = park_world_near_poi(L.px, L.py, L.rides, L.games, L.ngames);
        } /* end !L.low_power */

        /* Arcade Low Power Mode: after 5 minutes (LIB_IDLE_DIM_S = 300 s) of idle time,
         * dim the AMOLED & slow CPU/IMU/heartbeat while keeping Wi-Fi + BLE audio RX active! */
        if (L.touch || L.pmoving || L.has_walk_dst || L.ptt_active || L.voice_rx_t > 0.0f) {
            L.idle_t = 0.0f;
            if (L.low_power) wake_from_low_power(true);
        } else if (!L.low_power) {
            L.idle_t += dt;
            if (L.idle_t >= LIB_IDLE_DIM_S) {
                L.idle_t = LIB_IDLE_DIM_S;
                L.low_power = true;
                L.has_walk_dst = false;
                L.joy_active = false;
                L.target_poi.type = POI_NONE;
            }
        }
    } else {
        L.idle_t = 0.0f;
        L.low_power = false;
    }

    /* Advance Push-to-Talk timers, ParkLink peer interpolation & fast live movement updates */
    if (L.ptt_active) {
        L.ptt_t += dt;
        if (L.ptt_t >= 5.0f) {
            L.ptt_active = false;
            L.park.local.emote = PL_EMOTE_NONE;
            L.ptt_sent_t = 0.9f;
            push_park_state();
            plat_ptt_stop_and_send(&L.park);
        }
    }
    if (L.ptt_sent_t > 0.0f) {
        L.ptt_sent_t -= dt;
        if (L.ptt_sent_t < 0.0f) L.ptt_sent_t = 0.0f;
    }
    if (L.voice_rx_t > 0.0f) {
        L.voice_rx_t -= dt;
        if (L.voice_rx_t < 0.0f) L.voice_rx_t = 0.0f;
    }

    park_link_tick(&L.park, t, dt);
    L.park_sync_t -= dt;
    bool stopped_moving = (L.was_moving && !L.pmoving);
    L.was_moving = L.pmoving;
    if (L.park_sync_t <= 0.0f || stopped_moving) {
        push_park_state();
        L.park_sync_t = L.pmoving ? 0.10f : (L.low_power ? 1.20f : 0.45f);
    }

    /* Express Ride Carousel spring */
    if (!L.dragging_shelf) {
        float target = (float)L.cur;
        float diff = target - L.scroll;
        if (fabsf(diff) < 0.004f) L.scroll = target;
        else L.scroll += diff * fminf(1.0f, dt * 14.0f);
    }

    /* Touch-hold 0.85s on Shelf -> open Wi-Fi setup (preserved shortcut) */
    if (L.touch && !L.touch_dragged && !L.touch_held_fired && L.mode == MODE_SHELF) {
        L.touch_t += dt;
        if (L.touch_t >= 0.85f) {
            L.touch_held_fired = true;
            L.dragging_shelf = false;
            L.prev_mode = MODE_SHELF;
            L.mode = MODE_WIFI;
            L.mode_t = 0;
            sfx(SFX_OK);
        }
    }
}

void lib_frame_begin(void) { draw_prepare(); }
void lib_draw(const band_t *B) { draw_band(B); }

int lib_frame_ms(void)
{
    if (L.mode == MODE_DARK) return 200;
    if (L.low_power && L.mode == MODE_PARK) return 250; /* Low Power Mode: 4 fps while Wi-Fi + BLE stay listening */
    if (L.mode == MODE_PARK || L.mode == MODE_INSTALL ||
        L.dragging_shelf || fabsf((float)L.cur - L.scroll) > 0.01f)
        return 33; /* crisp 30 fps JRPG park + smooth scrolling */
    return 40;
}

uint8_t lib_brightness(void)
{
    if (L.mode == MODE_DARK) return 0;
    if (L.low_power && L.mode == MODE_PARK) return 0x16; /* ~9% dimmed AMOLED Low Power Mode */
    return 0xD8;
}

void lib_status(char *buf, int n)
{
    static const char *const MN[] = {
        "PARK", "SHELF", "AVATAR", "NAME_KEYB", "PARTY", "CODE_KEYB", "MAP",
        "CONFIRM", "INFO", "INSTALL", "WIFI", "WIFI_SCAN", "KEYB", "AP_SETUP",
        "MENU", "VOICE_MENU", "OS_UPDATE", "DARK"
    };
    static const char *const WN[] = {"OFF", "CONN", "ONLINE", "AP", "ERR"};
    const char *cur_id = (L.games && L.ngames > 0 && L.cur < L.ngames) ? L.games[L.cur].id : "none";
    const char *cur_ver = (L.games && L.ngames > 0 && L.cur < L.ngames) ? L.games[L.cur].ver : "0";
    char bstr[28] = "-";
    if (L.bat.valid) {
        if (L.bat.present && L.bat.percent >= 0) {
            snprintf(bstr, sizeof(bstr), "%d%%(%dmV%s)", L.bat.percent, L.bat.mv,
                     L.bat.charging ? ",CHG" : (L.bat.usb ? ",USB" : ""));
        } else if (L.bat.usb) {
            snprintf(bstr, sizeof(bstr), "USB");
        }
    }
    snprintf(buf, (size_t)n,
             "mode=%s wifi=%s ip=%s games=%d(%dx%d) cur=%d:%s@%s save=%d slot=%s@%s av=%s(reg=%d,dna=%08lX) "
             "park=%d/%d(near=%d,tier=%s,code=%s) pos=%d,%d gyro=%s lp=%s bat=%s%s%s",
             (int)L.mode < 18 ? MN[L.mode] : "?",
             L.net.wifi < 5 ? WN[L.net.wifi] : "?",
             L.net.ip[0] ? L.net.ip : "-",
             L.ngames, L.world.cols, L.world.rows, L.cur, cur_id, cur_ver,
             (int)lib_has_save(L.cur),
             L.slot.valid ? L.slot.id : "none",
             L.slot.valid ? L.slot.ver : "0",
             L.avatar.name, (int)L.avatar_registered, (unsigned long)cart_avatar_pack(&L.avatar),
             L.park.party_count, PARK_MAX_PLAYERS, L.park.nearby_count,
             park_transport_tag(L.park.active_tier),
             L.park.local.room_code,
             (int)L.px, (int)L.py,
             L.gyro_on ? "ON" : "OFF",
             L.low_power ? "ON" : "OFF",
             bstr,
             lib_has_os_update() ? " osupd=v" : "",
             lib_has_os_update() ? L.os_upd.ver : "");
}
