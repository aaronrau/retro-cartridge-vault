// ParkLink 10-Player Multi-Transport Core: BLE Beacon Mesh + LAN UDP + Direct WAN + Internet Relay.
#include "park_link.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static uint8_t crc8_bytes(const uint8_t *p, int n)
{
    uint8_t crc = 0x5Au;
    for (int i = 0; i < n; i++) {
        crc ^= p[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0x07u) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

static inline uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static inline uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline void wr16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}
static inline void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

/* Transport priority: LAN (best) > Direct WAN > BLE > Internet Cloud Relay */
static int transport_rank(uint8_t t)
{
    switch (t) {
    case PL_LINK_LAN: return 4;
    case PL_LINK_WAN: return 3;
    case PL_LINK_BLE: return 2;
    case PL_LINK_NET: return 1;
    default:          return 0;
    }
}

const char *park_transport_tag(uint8_t transport)
{
    switch (transport) {
    case PL_LINK_BLE: return "BLE";
    case PL_LINK_LAN: return "LAN";
    case PL_LINK_WAN: return "WAN";
    case PL_LINK_NET: return "NET";
    default:          return "SOLO";
    }
}

static void refresh_local_code(park_link_t *pl)
{
    if (!pl) return;
    /* Keep joined external code intact while guest in a code-joined room */
    if (pl->local.in_party && !pl->local.is_host && pl->local.room_code[0]) return;

    if (pl->local.pub_ipv4 != 0) {
        cart_parkcode_encode(pl->local.pub_ipv4, PARK_MODE_HYBRID, pl->local.room_code);
    } else if (pl->local.lan_ipv4 != 0) {
        cart_parkcode_encode(pl->local.lan_ipv4, PARK_MODE_HYBRID, pl->local.room_code);
    } else {
        /* Offline BLE-only deterministic Park Code seeded from node_id */
        uint32_t seed = 0xC0A80000u | (uint32_t)pl->local.node_id;
        cart_parkcode_encode(seed, PARK_MODE_RELAY_ONLY, pl->local.room_code);
    }
    if (!pl->local.in_party || pl->local.is_host) {
        pl->local.room_id = cart_parkcode_room_id(pl->local.room_code);
    }
}

static void recompute_roster(park_link_t *pl)
{
    int nearby = 0;
    int party_n = 1;
    uint8_t best_tier = PL_LINK_NONE;

    /* Collect all party node_ids (self + matching peers) for deterministic 0..9 slot assignment */
    uint16_t ids[PARK_MAX_PLAYERS];
    int id_n = 0;
    ids[id_n++] = pl->local.node_id;

    for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
        park_peer_t *p = &pl->peers[i];
        if (!p->active) continue;
        nearby++;
        bool match = pl->local.in_party && (p->room_id == pl->local.room_id);
        p->in_my_party = match;
        if (match && id_n < PARK_MAX_PLAYERS) {
            ids[id_n++] = p->node_id;
            party_n++;
        }
        if (transport_rank(p->transport) > transport_rank(best_tier)) {
            best_tier = p->transport;
        }
    }

    /* Sort party node_ids so every watch independently agrees on slots 0..9!
     * Exception: if a peer or self explicitly flags is_host, place host in slot 0. */
    uint16_t host_id = 0;
    if (pl->local.in_party) {
        if (pl->local.is_host) host_id = pl->local.node_id;
        for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
            if (pl->peers[i].active && pl->peers[i].in_my_party && pl->peers[i].is_host) {
                if (host_id == 0 || pl->peers[i].node_id < host_id) host_id = pl->peers[i].node_id;
            }
        }
    }
    for (int i = 0; i < id_n; i++) {
        for (int j = i + 1; j < id_n; j++) {
            bool swap = false;
            if (ids[j] == host_id && ids[i] != host_id) swap = true;
            else if (ids[i] != host_id && ids[j] != host_id && ids[j] < ids[i]) swap = true;
            if (swap) { uint16_t tmp = ids[i]; ids[i] = ids[j]; ids[j] = tmp; }
        }
    }

    pl->local_slot = 0;
    for (int k = 0; k < id_n; k++) {
        if (ids[k] == pl->local.node_id) { pl->local_slot = (uint8_t)k; break; }
    }
    for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
        park_peer_t *p = &pl->peers[i];
        if (!p->active) continue;
        p->slot = (uint8_t)(i + 1);
        if (p->in_my_party) {
            for (int k = 0; k < id_n; k++) {
                if (ids[k] == p->node_id) { p->slot = (uint8_t)k; break; }
            }
        }
    }

    pl->nearby_count = nearby;
    pl->party_count  = pl->local.in_party ? party_n : 1;
    if (best_tier == PL_LINK_NONE) {
        if (pl->local.in_party && pl->relay_ready && pl->local.has_wifi) best_tier = PL_LINK_NET;
        else if (pl->lan_ready && pl->local.has_wifi) best_tier = PL_LINK_LAN;
        else if (pl->ble_ready) best_tier = PL_LINK_BLE;
    }
    pl->active_tier = best_tier;
}

void park_link_init(park_link_t *pl, uint16_t node_id, const cart_avatar_t *av)
{
    if (!pl) return;
    memset(pl, 0, sizeof(*pl));
    pl->local.node_id = node_id ? node_id : 0x1001u;
    if (av) { pl->local.avatar = *av; cart_avatar_sanitize(&pl->local.avatar); }
    else    { cart_avatar_default(&pl->local.avatar); }
    pl->local.x = PARK_COORD_ORIGIN;
    pl->local.y = PARK_COORD_ORIGIN;
    pl->local.dir = AV_DIR_DOWN;
    pl->local.ride_idx = PARK_RIDE_NONE;
    pl->local.summon_ride = PARK_RIDE_NONE;
    pl->last_summon_ride = PARK_RIDE_NONE;
    pl->party_count = 1;
    refresh_local_code(pl);
    snprintf(pl->status_msg, sizeof(pl->status_msg), "SCANNING NEARBY");
}

void park_link_set_local_avatar(park_link_t *pl, const cart_avatar_t *av)
{
    if (!pl || !av) return;
    pl->local.avatar = *av;
    cart_avatar_sanitize(&pl->local.avatar);
}

void park_link_set_local_pos(park_link_t *pl, float x, float y, uint8_t dir, bool moving, uint8_t ride_idx)
{
    if (!pl) return;
    pl->local.x = x;
    pl->local.y = y;
    pl->local.dir = dir & 3u;
    pl->local.moving = moving;
    pl->local.ride_idx = ride_idx;
}

void park_link_set_local_ip(park_link_t *pl, uint32_t lan_ipv4, uint32_t pub_ipv4, bool has_wifi)
{
    if (!pl) return;
    pl->local.has_wifi = has_wifi;
    if (lan_ipv4 != 0 || !has_wifi) pl->local.lan_ipv4 = lan_ipv4;
    if (pub_ipv4 != 0) pl->local.pub_ipv4 = pub_ipv4;
    refresh_local_code(pl);
    recompute_roster(pl);
}

void park_link_host_party(park_link_t *pl)
{
    if (!pl) return;
    pl->user_left = false;
    pl->local.in_party = true;
    pl->local.is_host = true;
    pl->joining_code = false;
    pl->target_ipv4 = 0;
    pl->target_port = PARK_UDP_PORT_BASE;
    pl->target_relay_only = false;
    refresh_local_code(pl);
    snprintf(pl->status_msg, sizeof(pl->status_msg), "HOSTING %s", pl->local.room_code);
    recompute_roster(pl);
}

bool park_link_join_code(park_link_t *pl, const char *code)
{
    if (!pl || !code) return false;
    cart_parkcode_t dec;
    char canon[PARK_CODE_LEN];
    if (!cart_parkcode_decode(code, &dec) || !cart_parkcode_normalize(code, canon)) {
        snprintf(pl->status_msg, sizeof(pl->status_msg), "INVALID CODE!");
        return false;
    }
    pl->user_left = false;
    pl->local.in_party = true;
    pl->local.is_host = false;
    pl->local.room_id = dec.room_id;
    snprintf(pl->local.room_code, sizeof(pl->local.room_code), "%s", canon);
    pl->target_ipv4 = dec.ipv4;
    pl->target_port = dec.port;
    pl->target_relay_only = dec.relay_only;
    pl->joining_code = true;
    snprintf(pl->status_msg, sizeof(pl->status_msg), "JOIN %s", canon);
    recompute_roster(pl);
    return true;
}

bool park_link_join_nearby(park_link_t *pl)
{
    if (!pl) return false;
    pl->user_left = false;
    /* Prioritize unjoined nearby BLE/LAN peers first! If a peer has an active room_id, join it;
     * if nearby peers are open BLE roamers (room_id == 0), invite/adopt them into our party! */
    int best = -1;
    int best_score = -1000;
    for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
        const park_peer_t *p = &pl->peers[i];
        if (!p->active) continue;
        int score = transport_rank(p->transport) * 20;
        if (!p->in_my_party) score += 120;
        if (p->is_host)      score += 50;
        if (p->room_id != 0) score += 30;
        if (p->rssi < 0)     score += (100 + p->rssi) / 5;
        if (score > best_score) { best_score = score; best = i; }
    }
    if (best < 0) {
        park_link_host_party(pl);
        return true;
    }
    park_peer_t *p = &pl->peers[best];
    if (p->room_id == 0) {
        /* Open nearby BLE visitors -> invite & bring all nearby open BLE peers into our room! */
        if (!pl->local.in_party) park_link_host_party(pl);
        for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
            if (pl->peers[i].active && pl->peers[i].room_id == 0) {
                pl->peers[i].room_id = pl->local.room_id;
            }
        }
        snprintf(pl->status_msg, sizeof(pl->status_msg), "INVITED NEARBY");
        recompute_roster(pl);
        return true;
    }
    pl->local.in_party = true;
    pl->local.is_host = false;
    pl->local.room_id = p->room_id;
    if (p->ipv4 != 0) {
        cart_parkcode_encode(p->ipv4, PARK_MODE_HYBRID, pl->local.room_code);
        pl->target_ipv4 = p->ipv4;
        pl->target_port = p->port ? p->port : PARK_UDP_PORT_BASE;
    }
    snprintf(pl->status_msg, sizeof(pl->status_msg), "JOINED %.9s", p->avatar.name);
    recompute_roster(pl);
    return true;
}

void park_link_leave_party(park_link_t *pl)
{
    if (!pl) return;
    pl->user_left = true;
    pl->local.in_party = false;
    pl->local.is_host = false;
    pl->joining_code = false;
    pl->target_ipv4 = 0;
    refresh_local_code(pl);
    snprintf(pl->status_msg, sizeof(pl->status_msg), "OPEN PARK ROAM");
    recompute_roster(pl);
}

void park_link_summon_ride(park_link_t *pl, uint8_t ride_idx)
{
    if (!pl) return;
    pl->local.summon_ride = ride_idx;
    pl->local.summon_seq++;
    if (!pl->local.in_party) park_link_host_party(pl);
}

void park_link_emote(park_link_t *pl, uint8_t emote)
{
    if (!pl) return;
    pl->local.emote = emote & 3u;
}

static park_peer_t *find_or_alloc_peer(park_link_t *pl, uint16_t node_id, float now_t)
{
    if (!pl || node_id == 0 || node_id == pl->local.node_id) return NULL;
    int free_i = -1;
    int oldest_i = -1;
    float oldest_t = 1e30f;
    for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
        park_peer_t *p = &pl->peers[i];
        if (p->active && p->node_id == node_id) return p;
        if (!p->active && free_i < 0) free_i = i;
        if (p->active && !p->in_my_party && p->last_seen_t < oldest_t) {
            oldest_t = p->last_seen_t;
            oldest_i = i;
        }
    }
    int idx = (free_i >= 0) ? free_i : oldest_i;
    if (idx < 0) return NULL;
    park_peer_t *p = &pl->peers[idx];
    memset(p, 0, sizeof(*p));
    p->active = true;
    p->node_id = node_id;
    p->last_seen_t = now_t;
    p->ride_idx = PARK_RIDE_NONE;
    p->summon_ride = PARK_RIDE_NONE;
    p->port = PARK_UDP_PORT_BASE;
    cart_avatar_default(&p->avatar);
    return p;
}

static void upsert_peer(park_link_t *pl, uint16_t node_id, uint16_t room_id, bool is_host,
                        uint32_t avatar_dna, const char *name, float x, float y, uint8_t dir,
                        bool moving, uint8_t emote, uint8_t ride_idx,
                        uint8_t summon_ride, uint8_t summon_seq,
                        uint8_t transport, int8_t rssi, uint32_t ipv4, uint16_t port, float now_t)
{
    bool was_new = true;
    for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
        if (pl->peers[i].active && pl->peers[i].node_id == node_id) { was_new = false; break; }
    }
    park_peer_t *p = find_or_alloc_peer(pl, node_id, now_t);
    if (!p) return;

    p->room_id = room_id;
    p->is_host = is_host;
    p->seen_mask |= (uint8_t)(1u << (transport & 7u));
    if (transport_rank(transport) >= transport_rank(p->transport) || (now_t - p->last_seen_t) > 2.5f) {
        p->transport = transport;
    }
    if (transport == PL_LINK_BLE) p->rssi = rssi;
    if (ipv4 != 0) p->ipv4 = ipv4;
    if (port != 0) p->port = port;

    cart_avatar_unpack(avatar_dna, &p->avatar);
    if (name && name[0]) {
        snprintf(p->avatar.name, sizeof(p->avatar.name), "%.9s", name);
        cart_avatar_sanitize(&p->avatar);
    }

    if (was_new) {
        p->x = p->tx = x;
        p->y = p->ty = y;
    } else {
        p->tx = x;
        p->ty = y;
    }
    p->dir = dir & 3u;
    p->moving = moving;
    if (emote != PL_EMOTE_NONE) {
        p->emote = emote & 3u;
        p->emote_t = 3.0f;
    }
    p->ride_idx = ride_idx;
    if (summon_ride != PARK_RIDE_NONE && summon_seq != p->summon_seq) {
        p->summon_ride = summon_ride;
        p->summon_seq = summon_seq;
        if (pl->local.in_party && room_id == pl->local.room_id) {
            pl->last_summon_ride = summon_ride;
            pl->last_summon_seq = summon_seq;
            snprintf(pl->last_summon_by, sizeof(pl->last_summon_by), "%.9s", p->avatar.name);
            pl->summon_banner_t = 5.0f;
        }
    }
    p->last_seen_t = now_t;
    if (pl->joining_code && room_id == pl->local.room_id) {
        pl->joining_code = false;
        snprintf(pl->status_msg, sizeof(pl->status_msg), "LINKED (%s)", park_transport_tag(p->transport));
    }

    /* Zero-click automatic nearby BLE/LAN arcade join (unless user explicitly tapped LEAVE):
     * - If a nearby BLE/LAN peer is already hosting/in a room, auto-join it!
     * - If two unpartied nearby watches meet, deterministically elect the one with LAN IP (or lower node_id)
     *   as host so both seamlessly merge into the same arcade within ~1 second! */
    if (!pl->user_left && !pl->joining_code && (transport == PL_LINK_BLE || transport == PL_LINK_LAN)) {
        bool we_have_ip   = (pl->local.lan_ipv4 != 0);
        bool peer_have_ip = (ipv4 != 0);
        bool peer_wins_host = (peer_have_ip != we_have_ip) ? peer_have_ip : (node_id < pl->local.node_id);

        if (room_id != 0) {
            bool solo_auto_host = pl->local.in_party && pl->local.is_host && pl->party_count <= 1 &&
                                  is_host && (room_id != pl->local.room_id) && peer_wins_host;
            if (!pl->local.in_party || solo_auto_host) {
                pl->local.in_party = true;
                pl->local.is_host  = false;
                pl->local.room_id  = room_id;
                if (ipv4 != 0) {
                    cart_parkcode_encode(ipv4, PARK_MODE_HYBRID, pl->local.room_code);
                    pl->target_ipv4 = ipv4;
                    pl->target_port = port ? port : PARK_UDP_PORT_BASE;
                }
                snprintf(pl->status_msg, sizeof(pl->status_msg), "JOINED %.9s", p->avatar.name);
            }
        } else if (!pl->local.in_party && !peer_wins_host) {
            park_link_host_party(pl);
        }
    }
    recompute_roster(pl);
}

int park_ble_encode(const park_link_t *pl, uint8_t out[PARK_BLE_BEACON_LEN])
{
    if (!pl || !out) return 0;
    memset(out, 0, PARK_BLE_BEACON_LEN);
    out[0] = 0xFF; /* Company ID 0xFFFF (custom retro park mesh) */
    out[1] = 0xFF;
    out[2] = 'P';
    out[3] = 'K';

    uint8_t flags = 1u; /* proto v1 */
    if (pl->local.in_party) flags |= (1u << 3);
    if (pl->local.is_host)  flags |= (1u << 4);
    if (pl->local.has_wifi) flags |= (1u << 5);
    if (pl->local.lan_ipv4) flags |= (1u << 6);
    if (pl->local.summon_ride != PARK_RIDE_NONE) flags |= (1u << 7);
    out[4] = flags;

    wr16(out + 5, pl->local.node_id);
    wr16(out + 7, pl->local.in_party ? pl->local.room_id : 0);

    /* Pack 25-bit avatar DNA + 2-bit emote + 5-bit ride_idx into 32 bits! */
    uint32_t dna = cart_avatar_pack(&pl->local.avatar) & 0x01FFFFFFu;
    dna |= ((uint32_t)(pl->local.emote & 0x03u)) << 25;
    dna |= ((uint32_t)(pl->local.ride_idx & 0x1Fu)) << 27;
    wr32(out + 9, dna);

    /* Quantize world coords (up to 2040x2040 for 64-game mega-arcade) into 8px units -> 0..255 */
    int qx = (int)(pl->local.x / 8.0f + 0.5f);
    int qy = (int)(pl->local.y / 8.0f + 0.5f);
    if (qx < 0) qx = 0;
    if (qx > 255) qx = 255;
    if (qy < 0) qy = 0;
    if (qy > 255) qy = 255;
    out[13] = (uint8_t)qx;
    out[14] = (uint8_t)qy;

    out[15] = (uint8_t)((pl->local.dir & 3u) | (pl->local.moving ? 4u : 0u) |
                        ((pl->local.summon_seq & 0x1Fu) << 3));

    for (int i = 0; i < 8 && pl->local.avatar.name[i]; i++) {
        out[16 + i] = (uint8_t)pl->local.avatar.name[i];
    }

    wr32(out + 24, pl->local.lan_ipv4);
    out[28] = crc8_bytes(out, 28);
    return PARK_BLE_BEACON_LEN;
}

bool park_ble_ingest(park_link_t *pl, const uint8_t *d, int len, int8_t rssi, float now_t)
{
    if (!pl || !d || len < PARK_BLE_BEACON_LEN) return false;
    if (d[0] != 0xFF || d[1] != 0xFF || d[2] != 'P' || d[3] != 'K') return false;
    if ((d[4] & 0x07u) != 1u) return false;
    if (crc8_bytes(d, 28) != d[28]) return false;

    uint16_t node_id = rd16(d + 5);
    if (node_id == 0 || node_id == pl->local.node_id) return false;

    uint16_t room_id = rd16(d + 7);
    bool is_host     = (d[4] & (1u << 4)) != 0;
    bool summoning   = (d[4] & (1u << 7)) != 0;

    uint32_t word    = rd32(d + 9);
    uint32_t dna     = word & 0x01FFFFFFu;
    uint8_t  emote   = (uint8_t)((word >> 25) & 0x03u);
    uint8_t  ride    = (uint8_t)((word >> 27) & 0x1Fu);

    float x = (float)d[13] * 8.0f;
    float y = (float)d[14] * 8.0f;
    uint8_t dir = d[15] & 3u;
    bool moving = (d[15] & 4u) != 0;
    uint8_t sseq = (uint8_t)((d[15] >> 3) & 0x1Fu);

    char name[CART_AVATAR_NAME_MAX] = {0};
    memcpy(name, d + 16, 8);
    name[8] = '\0';

    uint32_t peer_ip = rd32(d + 24);
    upsert_peer(pl, node_id, room_id, is_host, dna, name, x, y, dir, moving, emote, ride,
                summoning ? ride : PARK_RIDE_NONE, sseq,
                PL_LINK_BLE, rssi, peer_ip, PARK_UDP_PORT_BASE, now_t);
    return true;
}

int park_udp_encode(const park_link_t *pl, uint8_t pkt_type, uint8_t out[PARK_UDP_PKT_LEN])
{
    if (!pl || !out) return 0;
    memset(out, 0, PARK_UDP_PKT_LEN);
    out[0] = 'P'; out[1] = 'L'; out[2] = '1'; out[3] = '0';
    out[4] = pkt_type;
    out[5] = (uint8_t)((pl->local.in_party ? 1u : 0u) | (pl->local.is_host ? 2u : 0u) |
                       (pl->local.moving ? 4u : 0u));
    wr16(out + 6, pl->local.node_id);
    wr16(out + 8, pl->local.in_party ? pl->local.room_id : 0);
    wr32(out + 10, cart_avatar_pack(&pl->local.avatar));
    wr16(out + 14, (uint16_t)(pl->local.x < 0 ? 0 : (pl->local.x > 4000 ? 4000 : (int)pl->local.x)));
    wr16(out + 16, (uint16_t)(pl->local.y < 0 ? 0 : (pl->local.y > 4000 ? 4000 : (int)pl->local.y)));
    out[18] = pl->local.dir & 3u;
    out[19] = pl->local.emote & 3u;
    out[20] = pl->local.ride_idx;
    out[21] = pl->local.summon_ride;
    out[22] = pl->local.summon_seq;
    out[23] = (uint8_t)pl->party_count;
    memcpy(out + 24, pl->local.avatar.name, 9);
    wr32(out + 34, pl->local.lan_ipv4);
    wr32(out + 38, pl->local.pub_ipv4);
    wr16(out + 42, PARK_UDP_PORT_BASE);
    out[47] = crc8_bytes(out, 47);
    return PARK_UDP_PKT_LEN;
}

bool park_udp_ingest(park_link_t *pl, const uint8_t *d, int len, uint32_t src_ipv4, uint16_t src_port,
                     bool is_lan, float now_t)
{
    if (!pl || !d || len < PARK_UDP_PKT_LEN) return false;
    if (d[0] != 'P' || d[1] != 'L' || d[2] != '1' || d[3] != '0') return false;
    if (crc8_bytes(d, 47) != d[47]) return false;

    uint8_t  ptype   = d[4];
    uint16_t node_id = rd16(d + 6);
    if (node_id == 0 || node_id == pl->local.node_id) return false;

    if (ptype == PL_UDP_LEAVE) {
        for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
            if (pl->peers[i].active && pl->peers[i].node_id == node_id) {
                pl->peers[i].in_my_party = false;
                pl->peers[i].room_id = 0;
            }
        }
        recompute_roster(pl);
        return true;
    }

    uint16_t room_id = rd16(d + 8);
    bool is_host     = (d[5] & 2u) != 0;
    bool moving      = (d[5] & 4u) != 0;
    uint32_t dna     = rd32(d + 10);
    float x          = (float)rd16(d + 14);
    float y          = (float)rd16(d + 16);
    uint8_t dir      = d[18] & 3u;
    uint8_t emote    = d[19] & 3u;
    uint8_t ride     = d[20];
    uint8_t sride    = d[21];
    uint8_t sseq     = d[22];

    char name[CART_AVATAR_NAME_MAX] = {0};
    memcpy(name, d + 24, 9);
    name[9] = '\0';

    uint8_t tier = is_lan ? PL_LINK_LAN : PL_LINK_WAN;
    upsert_peer(pl, node_id, room_id, is_host, dna, name, x, y, dir, moving, emote, ride,
                sride, sseq, tier, 0, src_ipv4, src_port ? src_port : PARK_UDP_PORT_BASE, now_t);
    return true;
}

void park_relay_ingest(park_link_t *pl, uint16_t node_id, uint16_t room_id, bool is_host,
                       uint32_t avatar_dna, const char *name, float x, float y, uint8_t dir,
                       uint8_t emote, uint8_t ride_idx, uint8_t summon_ride, uint8_t summon_seq,
                       uint32_t peer_ip, float now_t)
{
    upsert_peer(pl, node_id, room_id, is_host, avatar_dna, name, x, y, dir, true, emote, ride_idx,
                summon_ride, summon_seq, PL_LINK_NET, 0, peer_ip, PARK_UDP_PORT_BASE, now_t);
}

void park_link_tick(park_link_t *pl, float now_t, float dt)
{
    if (!pl) return;
    if (pl->summon_banner_t > 0.0f) {
        pl->summon_banner_t -= dt;
        if (pl->summon_banner_t < 0.0f) pl->summon_banner_t = 0.0f;
    }

    bool changed = false;
    float lerp = fminf(1.0f, dt * 8.0f);
    for (int i = 0; i < PARK_MAX_PLAYERS - 1; i++) {
        park_peer_t *p = &pl->peers[i];
        if (!p->active) continue;
        if (now_t - p->last_seen_t > PARK_PEER_TTL_S) {
            p->active = false;
            changed = true;
            continue;
        }
        float dx = p->tx - p->x;
        float dy = p->ty - p->y;
        if (fabsf(dx) < 0.5f && fabsf(dy) < 0.5f) {
            p->x = p->tx;
            p->y = p->ty;
            p->moving = false;
        } else {
            p->x += dx * lerp;
            p->y += dy * lerp;
            p->moving = true;
            if (fabsf(dx) > fabsf(dy)) p->dir = dx > 0 ? AV_DIR_RIGHT : AV_DIR_LEFT;
            else                       p->dir = dy > 0 ? AV_DIR_DOWN  : AV_DIR_UP;
        }
        if (p->emote_t > 0.0f) {
            p->emote_t -= dt;
            if (p->emote_t <= 0.0f) { p->emote_t = 0.0f; p->emote = PL_EMOTE_NONE; }
        }
        if (p->voice_t > 0.0f) {
            p->voice_t -= dt;
            if (p->voice_t < 0.0f) p->voice_t = 0.0f;
        }
    }
    if (changed) recompute_roster(pl);
}
