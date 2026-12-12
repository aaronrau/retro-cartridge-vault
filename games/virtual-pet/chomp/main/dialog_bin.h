// On-flash layout of dialog.bin, produced by tools/compile_dialog.py from dialog.chomp.
// Read in place through these structs: no parsing, no heap. Little-endian, packed.
#pragma once
#include <stdint.h>

#define DLG_MAGIC    0x4C444843u   /* "CHDL" */
#define DLG_VERSION  1
#define DLG_NONE     0xFFFFu       /* no index / default next state */
#define DLG_INHERIT  0xFFu         /* option uses the rule's expr/action */
#define DLG_STATE_GLOBAL 0
#define DLG_STATE_IDLE   1

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint16_t version, hdr_size;
    uint16_t n_intents, n_phrases, n_states, n_rules, n_opts;
    uint16_t greeting_rule, fallback_rule;
    uint8_t voice_speed, voice_pitch, voice_throat, voice_mouth;
    uint8_t min_prob_pct, reserved;
    uint32_t off_intents, off_phrases, off_states, off_rules, off_opts, off_strings;
    uint32_t strings_size, crc32;   /* CRC-32 (zlib) of everything after the header */
} dlg_header_t;

typedef struct __attribute__((packed)) {
    uint16_t name, first_phrase, n_phrases;
} dlg_intent_t;

typedef struct __attribute__((packed)) {
    uint16_t text, phonemes, intent;
} dlg_phrase_t;

typedef struct __attribute__((packed)) {
    uint16_t name, first_rule, n_rules, wildcard_rule, fallback_rule;
} dlg_state_t;

typedef struct __attribute__((packed)) {
    uint16_t intent;   /* DLG_NONE for wildcard / fallback / greeting rules */
    uint16_t first_opt;
    uint8_t n_opts, expr, action, pad;
    uint16_t next;     /* DLG_NONE = default */
} dlg_rule_t;

typedef struct __attribute__((packed)) {
    uint16_t text;
    uint8_t expr, action;   /* DLG_INHERIT = take the rule's */
    uint16_t next;          /* DLG_NONE = take the rule's */
} dlg_opt_t;

typedef enum {
    DLG_ACT_NONE, DLG_ACT_VOLUME_UP, DLG_ACT_VOLUME_DOWN, DLG_ACT_BRIGHTER, DLG_ACT_DIMMER,
    DLG_ACT_SLEEP, DLG_ACT_WAKE, DLG_ACT_POINT, DLG_ACT_RESET_SCORE,
} dlg_action_t;

_Static_assert(sizeof(dlg_header_t) == 60, "header layout");
_Static_assert(sizeof(dlg_intent_t) == 6 && sizeof(dlg_phrase_t) == 6 && sizeof(dlg_opt_t) == 6, "record layout");
_Static_assert(sizeof(dlg_state_t) == 10 && sizeof(dlg_rule_t) == 10, "record layout");
