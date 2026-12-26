// Portable IPv4 <-> Crockford Base32 8-char Park Code codec.
#include "cart_parkcode.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

const char CART_PARKCODE_ALPHA[33] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

#define CODE_IP_MASK   0x5A3C9617u
#define CODE_MODE_MASK 0x05u

/* 5-bit CRC-5 (x^5 + x^2 + 1) over the 35-bit (IPv4 + 3-bit mode) payload.
 * Mathematically detects 100% of all single-character typos across all 8 Base32 chars! */
static uint8_t crc5_35bits(uint32_t ipv4, uint8_t mode)
{
    uint64_t val = ((uint64_t)ipv4 << 3) | (uint64_t)(mode & 0x07u);
    uint8_t crc = 0x15u;
    for (int i = 34; i >= 0; i--) {
        uint8_t bit = (uint8_t)((val >> i) & 1u);
        uint8_t fb = (uint8_t)(((crc >> 4) ^ bit) & 1u);
        crc = (uint8_t)((crc << 1) & 0x1Fu);
        if (fb) crc ^= 0x05u; /* x^5 + x^2 + 1 */
    }
    return crc & 0x1Fu;
}

static int b32_val(char c)
{
    unsigned char u = (unsigned char)toupper((unsigned char)c);
    if (u == 'O') u = '0';
    if (u == 'I' || u == 'L') u = '1';
    for (int i = 0; i < 32; i++) {
        if ((unsigned char)CART_PARKCODE_ALPHA[i] == u) return i;
    }
    return -1;
}

bool cart_ipv4_parse(const char *ip_str, uint32_t *out_ipv4)
{
    if (!ip_str || !out_ipv4) return false;
    unsigned a = 0, b = 0, c = 0, d = 0;
    char extra = 0;
    if (sscanf(ip_str, "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) != 4) return false;
    if (a > 255 || b > 255 || c > 255 || d > 255) return false;
    *out_ipv4 = ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)c << 8) | (uint32_t)d;
    return true;
}

void cart_ipv4_format(uint32_t ipv4, char out[16])
{
    if (!out) return;
    snprintf(out, 16, "%u.%u.%u.%u",
             (unsigned)((ipv4 >> 24) & 0xFFu),
             (unsigned)((ipv4 >> 16) & 0xFFu),
             (unsigned)((ipv4 >> 8)  & 0xFFu),
             (unsigned)(ipv4 & 0xFFu));
}

bool cart_ipv4_is_private(uint32_t ipv4)
{
    uint8_t a = (uint8_t)((ipv4 >> 24) & 0xFFu);
    uint8_t b = (uint8_t)((ipv4 >> 16) & 0xFFu);
    if (a == 10) return true;
    if (a == 172 && b >= 16 && b <= 31) return true;
    if (a == 192 && b == 168) return true;
    if (a == 169 && b == 254) return true;
    if (a == 127 || a == 0) return true;
    return false;
}

void cart_parkcode_encode(uint32_t ipv4, uint8_t mode, char out_code[PARK_CODE_LEN])
{
    if (!out_code) return;
    mode &= 0x07u;
    uint8_t crc = crc5_35bits(ipv4, mode);
    uint32_t mip = ipv4 ^ CODE_IP_MASK;
    uint8_t  mmd = (uint8_t)((mode ^ CODE_MODE_MASK) & 0x07u);
    uint64_t v = ((uint64_t)mip << 8) | ((uint64_t)mmd << 5) | (uint64_t)crc;

    char raw[8];
    for (int i = 7; i >= 0; i--) {
        raw[i] = CART_PARKCODE_ALPHA[v & 0x1Fu];
        v >>= 5;
    }
    out_code[0] = raw[0];
    out_code[1] = raw[1];
    out_code[2] = raw[2];
    out_code[3] = raw[3];
    out_code[4] = '-';
    out_code[5] = raw[4];
    out_code[6] = raw[5];
    out_code[7] = raw[6];
    out_code[8] = raw[7];
    out_code[9] = '\0';
}

bool cart_parkcode_encode_ip(const char *ip_str, uint8_t mode, char out_code[PARK_CODE_LEN])
{
    uint32_t ip = 0;
    if (!cart_ipv4_parse(ip_str, &ip)) return false;
    cart_parkcode_encode(ip, mode, out_code);
    return true;
}

bool cart_parkcode_decode(const char *code, cart_parkcode_t *out)
{
    if (!code || !out) return false;
    uint64_t v = 0;
    int digits = 0;
    char canon[PARK_CODE_LEN] = {0};
    int ci = 0;
    for (const char *p = code; *p; p++) {
        if (*p == '-' || *p == ' ') continue;
        int d = b32_val(*p);
        if (d < 0 || digits >= 8) return false;
        v = (v << 5) | (uint64_t)d;
        if (ci == 4) canon[ci++] = '-';
        canon[ci++] = CART_PARKCODE_ALPHA[d];
        digits++;
    }
    if (digits != 8) return false;
    canon[9] = '\0';

    uint8_t  crc = (uint8_t)(v & 0x1Fu);
    uint8_t  mmd = (uint8_t)((v >> 5) & 0x07u);
    uint32_t mip = (uint32_t)((v >> 8) & 0xFFFFFFFFu);

    uint32_t ipv4 = mip ^ CODE_IP_MASK;
    uint8_t  mode = (uint8_t)((mmd ^ CODE_MODE_MASK) & 0x07u);
    if (crc5_35bits(ipv4, mode) != crc) return false;

    out->ipv4       = ipv4;
    out->mode       = mode;
    out->relay_only = (mode == PARK_MODE_RELAY_ONLY);
    out->port       = (uint16_t)(PARK_UDP_PORT_BASE + (out->relay_only ? 0 : mode));
    out->room_id    = cart_parkcode_room_id(canon);
    return true;
}

bool cart_parkcode_normalize(const char *code, char out_code[PARK_CODE_LEN])
{
    cart_parkcode_t dec;
    if (!cart_parkcode_decode(code, &dec)) return false;
    cart_parkcode_encode(dec.ipv4, dec.mode, out_code);
    return true;
}

uint16_t cart_parkcode_room_id(const char *code)
{
    if (!code || !code[0]) return 0;
    uint32_t h = 0x811C9DC5u;
    for (const char *p = code; *p; p++) {
        if (*p == '-' || *p == ' ') continue;
        unsigned char u = (unsigned char)toupper((unsigned char)*p);
        if (u == 'O') u = '0';
        if (u == 'I' || u == 'L') u = '1';
        h = (h ^ u) * 0x01000193u;
    }
    uint16_t rid = (uint16_t)((h ^ (h >> 16)) & 0xFFFFu);
    return rid ? rid : 1u;
}

uint16_t cart_node_id_from_mac(const uint8_t mac[6])
{
    uint32_t h = 0x811C9DC5u;
    for (int i = 0; i < 6; i++) h = (h ^ mac[i]) * 0x01000193u;
    uint16_t id = (uint16_t)((h ^ (h >> 16)) & 0xFFFFu);
    return id ? id : 1u;
}
