// ParkLink 10-Player Multi-Transport Core (BLE Beacon Mesh + LAN UDP + Direct WAN + Internet Relay).
// Pure portable C11: shared by ESP32-S3 firmware (park_net_esp.c) and PC host simulator (sim.c / play.c).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "cart_avatar.h"
#include "cart_parkcode.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PARK_BLE_BEACON_LEN 29
#define PARK_UDP_PKT_LEN    48
#define PARK_PEER_TTL_S     12.0f
#define PARK_RIDE_NONE      0x1Fu
#define PARK_COORD_ORIGIN   1024.0f /* Spawn-relative coord zero so watches with different room sizes align! */

typedef enum {
    PL_LINK_NONE = 0,
    PL_LINK_BLE  = 1, /* Nearby Bluetooth LE 5.0 connectionless presence mesh (zero Wi-Fi) */
    PL_LINK_LAN  = 2, /* Same-network Wi-Fi UDP broadcast + star unicast (:8091) */
    PL_LINK_WAN  = 3, /* Direct cross-network IPv4 UDP decoded from Park Code */
    PL_LINK_NET  = 4, /* NAT-safe Internet Cloud Relay (/api/party) keyed by IP Park Code */
} park_transport_t;

typedef enum {
    PL_EMOTE_NONE = 0,
    PL_EMOTE_WAVE = 1,
    PL_EMOTE_HEART = 2,
    PL_EMOTE_TALK = 3,  /* Live Push-to-Talk speech bubble! */
    PL_EMOTE_STAR = 3,  /* Legacy alias */
} park_emote_t;

typedef enum {
    PL_UDP_STATE   = 1,
    PL_UDP_JOIN    = 2,
    PL_UDP_ACK     = 3,
    PL_UDP_SUMMON  = 4,
    PL_UDP_LEAVE   = 5,
} park_udp_type_t;

/* Local player's live park telemetry exported to BLE/LAN/Internet transports */
typedef struct {
    uint16_t      node_id;
    uint16_t      room_id;
    bool          in_party;
    bool          is_host;
    bool          has_wifi;
    uint32_t      lan_ipv4;
    uint32_t      pub_ipv4;
    char          room_code[PARK_CODE_LEN];
    cart_avatar_t avatar;
    float         x;          /* World pixel coordinates (0..768) */
    float         y;          /* World pixel coordinates (0..704) */
    uint8_t       dir;        /* AV_DIR_* */
    bool          moving;
    uint8_t       emote;      /* park_emote_t */
    uint8_t       ride_idx;   /* 0..23 or PARK_RIDE_NONE */
    uint8_t       summon_ride;/* 0..23 or PARK_RIDE_NONE */
    uint8_t       summon_seq;
} park_local_t;

/* A remote or nearby player slot in the 10-player Amusement Park */
typedef struct {
    bool          active;
    bool          in_my_party;
    bool          is_host;
    uint16_t      node_id;
    uint16_t      room_id;
    uint8_t       slot;       /* 0..9 deterministic slot within party */
    uint8_t       transport;  /* park_transport_t (highest priority active tier) */
    uint8_t       seen_mask;  /* bitmask of (1<<transport) heard recently */
    int8_t        rssi;       /* BLE RSSI if seen over BLE, else 0 */
    uint32_t      ipv4;       /* Peer LAN/WAN IPv4 if advertised or UDP source */
    uint16_t      port;       /* Peer UDP port */
    cart_avatar_t avatar;
    float         x, y;       /* Smoothed world coords for rendering */
    float         tx, ty;     /* Target world coords from network */
    uint8_t       dir;
    bool          moving;
    uint8_t       emote;
    float         emote_t;
    float         voice_t;    /* Active incoming voice message auto-play speech bubble timer */
    uint8_t       ride_idx;
    uint8_t       summon_ride;
    uint8_t       summon_seq;
    float         last_seen_t;
} park_peer_t;

/* Complete 10-player ParkLink state (index 0 = local player summary; peers[] = up to 9 remote players) */
typedef struct {
    park_local_t local;
    park_peer_t  peers[PARK_MAX_PLAYERS - 1]; /* Up to 9 remote peers + self = 10 total! */
    int          nearby_count;                /* All live nearby/visible remote peers (0..9) */
    int          party_count;                 /* Players in my party including self (1..10) */
    uint8_t      local_slot;                  /* 0..9 deterministic party slot */
    uint8_t      active_tier;                 /* Best active transport tier (PL_LINK_*) */
    bool         ble_ready;
    bool         lan_ready;
    bool         relay_ready;
    bool         joining_code;
    bool         user_left;                   /* Suppress auto-join after explicit LEAVE until user rejoins */
    uint32_t     target_ipv4;                 /* Decoded from joined Park Code */
    uint16_t     target_port;
    bool         target_relay_only;
    char         status_msg[28];
    uint8_t      last_summon_ride;
    uint8_t      last_summon_seq;
    char         last_summon_by[CART_AVATAR_NAME_MAX];
    float        summon_banner_t;
} park_link_t;

void park_link_init(park_link_t *pl, uint16_t node_id, const cart_avatar_t *av);
void park_link_set_local_avatar(park_link_t *pl, const cart_avatar_t *av);
void park_link_set_local_pos(park_link_t *pl, float x, float y, uint8_t dir, bool moving, uint8_t ride_idx);
void park_link_set_local_ip(park_link_t *pl, uint32_t lan_ipv4, uint32_t pub_ipv4, bool has_wifi);

/* Host a 10-player party and generate a Park Code from Public IP (preferred) or LAN IP (or offline BLE). */
void park_link_host_party(park_link_t *pl);

/* Join a 10-player party by 8-char IP-derived Park Code ("XXXX-XXXX"). Returns false if bad code. */
bool park_link_join_code(park_link_t *pl, const char *code);

/* Auto-join the strongest/active nearby BLE or LAN party (or create one with all nearby peers!). */
bool park_link_join_nearby(park_link_t *pl);

/* Leave current party (returns to open park roaming while still seeing nearby BLE/LAN visitors). */
void park_link_leave_party(park_link_t *pl);

/* Broadcast a ride summon ("MEET AT <RIDE>!") to all party members. */
void park_link_summon_ride(park_link_t *pl, uint8_t ride_idx);

/* Trigger a quick park emote (wave/heart/star). */
void park_link_emote(park_link_t *pl, uint8_t emote);

/* Advance peer interpolation, TTL expiry, and deterministic 10P slot election. */
void park_link_tick(park_link_t *pl, float now_t, float dt);

/* --- Wire Codecs --- */
/* Encode local state into 29-byte BLE Manufacturer-Specific Data beacon (Company 0xFFFF + "PK"). */
int  park_ble_encode(const park_link_t *pl, uint8_t out[PARK_BLE_BEACON_LEN]);
/* Decode & ingest a received 29-byte BLE beacon into the 10-player roster. */
bool park_ble_ingest(park_link_t *pl, const uint8_t *data, int len, int8_t rssi, float now_t);

/* Encode local state into 48-byte LAN/WAN UDP packet ("PL10"). */
int  park_udp_encode(const park_link_t *pl, uint8_t pkt_type, uint8_t out[PARK_UDP_PKT_LEN]);
/* Decode & ingest a received 48-byte UDP packet into the 10-player roster. */
bool park_udp_ingest(park_link_t *pl, const uint8_t *data, int len, uint32_t src_ipv4, uint16_t src_port,
                     bool is_lan, float now_t);

/* Ingest a peer state record returned by Internet Cloud Relay (/api/party). */
void park_relay_ingest(park_link_t *pl, uint16_t node_id, uint16_t room_id, bool is_host,
                       uint32_t avatar_dna, const char *name, float x, float y, uint8_t dir,
                       uint8_t emote, uint8_t ride_idx, uint8_t summon_ride, uint8_t summon_seq,
                       uint32_t peer_ip, float now_t);

const char *park_transport_tag(uint8_t transport);

#ifdef __cplusplus
}
#endif
