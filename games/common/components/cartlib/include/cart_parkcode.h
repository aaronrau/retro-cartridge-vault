// Portable IPv4 <-> 8-char Crockford Base32 Park Code codec & 10-player deterministic party helpers.
//
// Format: "XXXX-XXXX" (8 Crockford Base32 chars = 40 bits):
//   bits 39..8 : 32-bit IPv4 address (XOR-masked for arcade-friendly readability)
//   bits  7..5 : 3-bit mode/port offset (0 = port 8091 Hybrid Direct+Relay, 1..6 = 8091+n, 7 = Relay-only room)
//   bits  4..0 : 5-bit CRC-5 checksum (100% guaranteed single-character typo detection at every position!)
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PARK_MAX_PLAYERS       10
#define PARK_CODE_LEN          10   /* "XXXX-XXXX" + NUL */
#define PARK_UDP_PORT_BASE     8091
#define PARK_MODE_HYBRID       0u
#define PARK_MODE_RELAY_ONLY   7u

typedef struct {
    uint32_t ipv4;       /* Host byte order: (a<<24)|(b<<16)|(c<<8)|d */
    uint16_t port;       /* UDP port (8091..8105) */
    uint8_t  mode;       /* 0..14 = Direct UDP + Relay hybrid; 15 = Relay-only random room */
    bool     relay_only;
    uint16_t room_id;    /* Deterministic 16-bit room ID derived from the code */
} cart_parkcode_t;

/* Crockford Base32 alphabet (32 unambiguous characters, no I/L/O/U). */
extern const char CART_PARKCODE_ALPHA[33];

/* Parse "a.b.c.d" into host-order uint32_t IPv4. Returns false if invalid. */
bool cart_ipv4_parse(const char *ip_str, uint32_t *out_ipv4);

/* Format host-order uint32_t IPv4 into "a.b.c.d". */
void cart_ipv4_format(uint32_t ipv4, char out[16]);

/* True if ipv4 is RFC1918 private LAN (10/8, 172.16/12, 192.168/16) or link-local (169.254/16). */
bool cart_ipv4_is_private(uint32_t ipv4);

/* Encode an IPv4 address + mode nibble (0..15) into an 8-char "XXXX-XXXX" Park Code. */
void cart_parkcode_encode(uint32_t ipv4, uint8_t mode, char out_code[PARK_CODE_LEN]);

/* Convenience: encode from dotted IPv4 string ("203.0.113.42" -> "XXXX-XXXX"). */
bool cart_parkcode_encode_ip(const char *ip_str, uint8_t mode, char out_code[PARK_CODE_LEN]);

/* Decode & CRC-4 verify an 8-char Park Code (tolerates missing '-', lowercase, O->0, I/L->1). */
bool cart_parkcode_decode(const char *code, cart_parkcode_t *out);

/* Normalize a valid Park Code into canonical uppercase "XXXX-XXXX". Returns false if invalid. */
bool cart_parkcode_normalize(const char *code, char out_code[PARK_CODE_LEN]);

/* Deterministic 16-bit room ID for matching BLE beacons, LAN UDP packets, and Relay rooms. */
uint16_t cart_parkcode_room_id(const char *code);

/* Derive a stable 16-bit non-zero node ID from a 6-byte MAC address. */
uint16_t cart_node_id_from_mac(const uint8_t mac[6]);

#ifdef __cplusplus
}
#endif
