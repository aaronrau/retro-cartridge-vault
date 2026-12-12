// Dialogue engine over the packed dialog.bin (see dialog_bin.h). Everything is read in place
// from memory-mapped flash; the only RAM is the current state, the quiz score and one
// rotation counter byte per rule.
#include "dialog.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "dialog_bin.h"
#include "esp_log.h"
#include "esp_rom_crc.h"

static const char *TAG = "dialog";

extern const uint8_t dialog_bin_start[] asm("_binary_dialog_bin_start");
extern const uint8_t dialog_bin_end[] asm("_binary_dialog_bin_end");

#define W_STATE    2.0f   /* intent the current state is waiting for */
#define W_WILDCARD 1.0f
#define W_GLOBAL   1.0f

static const dlg_header_t *H;
static const dlg_intent_t *s_intents;
static const dlg_phrase_t *s_phrases;
static const dlg_state_t *s_states;
static const dlg_rule_t *s_rules;
static const dlg_opt_t *s_opts;
static const char *s_str;
static uint8_t *s_rr;              /* rotation counter per rule */
static uint16_t s_state = DLG_STATE_IDLE;
static int s_score;

#define STR(off) (s_str + (off))

esp_err_t dialog_init(void)
{
    size_t size = dialog_bin_end - dialog_bin_start;
    H = (const dlg_header_t *)dialog_bin_start;
    if (size < sizeof(*H) || H->magic != DLG_MAGIC || H->version != DLG_VERSION) {
        ESP_LOGE(TAG, "dialog.bin: bad magic/version");
        return ESP_FAIL;
    }
    uint32_t crc = esp_rom_crc32_le(0, dialog_bin_start + H->hdr_size, size - H->hdr_size);
    if (crc != H->crc32) {
        ESP_LOGE(TAG, "dialog.bin: CRC mismatch (0x%08lx vs 0x%08lx)", (unsigned long)crc, (unsigned long)H->crc32);
        return ESP_FAIL;
    }
    s_intents = (const dlg_intent_t *)(dialog_bin_start + H->off_intents);
    s_phrases = (const dlg_phrase_t *)(dialog_bin_start + H->off_phrases);
    s_states = (const dlg_state_t *)(dialog_bin_start + H->off_states);
    s_rules = (const dlg_rule_t *)(dialog_bin_start + H->off_rules);
    s_opts = (const dlg_opt_t *)(dialog_bin_start + H->off_opts);
    s_str = (const char *)(dialog_bin_start + H->off_strings);
    s_rr = calloc(H->n_rules, 1);
    if (!s_rr) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "dialog.bin %u bytes: %u intents, %u phrases, %u states, %u rules, %u replies", (unsigned)size,
             H->n_intents, H->n_phrases, H->n_states, H->n_rules, H->n_opts);
    return ESP_OK;
}

int dialog_intent_count(void) { return H->n_intents; }

int dialog_intent_find(const char *name)
{
    for (int i = 0; i < H->n_intents; i++)
        if (!strcmp(STR(s_intents[i].name), name)) return i;
    return -1;
}
const char *dialog_intent_name(int i) { return i >= 0 && i < H->n_intents ? STR(s_intents[i].name) : "?"; }
int dialog_phrase_count(int i) { return s_intents[i].n_phrases; }
const char *dialog_phrase(int i, int j) { return STR(s_phrases[s_intents[i].first_phrase + j].text); }
const char *dialog_phrase_phonemes(int i, int j) { return STR(s_phrases[s_intents[i].first_phrase + j].phonemes); }
const char *dialog_state(void) { return STR(s_states[s_state].name); }

void dialog_voice(sam_voice_t *v)
{
    v->speed = H->voice_speed;
    v->pitch = H->voice_pitch;
    v->throat = H->voice_throat;
    v->mouth = H->voice_mouth;
}

/* ------------------------------------------------------------------ replies */

static void do_action(uint8_t a)
{
    /* volume, light and sleep are the game's (game.c); the script only keeps score */
    switch (a) {
    case DLG_ACT_POINT: s_score++; break;
    case DLG_ACT_RESET_SCORE: s_score = 0; break;
    default: break;
    }
}

/* Copy text, filling in {score} and {volume}. */
static void format_reply(const char *src, char *dst, size_t n)
{
    size_t o = 0;
    while (*src && o + 1 < n) {
        if (!strncmp(src, "{score}", 7)) {
            o += snprintf(dst + o, n - o, "%d", s_score);
            src += 7;
        } else if (!strncmp(src, "{volume}", 8)) {
            o += snprintf(dst + o, n - o, "%d", board_get_volume());
            src += 8;
        } else {
            dst[o++] = *src++;
        }
    }
    dst[o < n ? o : n - 1] = 0;
}

/* Run rule r: rotate through its replies, act, set expression and next state.
 * default_next: DLG_NONE = stay in the current state. */
static void apply(uint16_t r, uint16_t default_next, dialog_result_t *out)
{
    const dlg_rule_t *rule = &s_rules[r];
    const dlg_opt_t *opt = &s_opts[rule->first_opt + s_rr[r]++ % rule->n_opts];
    uint8_t expr = opt->expr != DLG_INHERIT ? opt->expr : rule->expr;
    uint8_t act = opt->action != DLG_INHERIT ? opt->action : rule->action;
    uint16_t next = opt->next != DLG_NONE ? opt->next : rule->next != DLG_NONE ? rule->next : default_next;
    do_action(act);                      /* before formatting, so {score} includes this point */
    format_reply(STR(opt->text), out->reply, sizeof(out->reply));
    out->expr = expr < 6 ? expr : 0;
    if (next != DLG_NONE && next < H->n_states) s_state = next;
}

void dialog_greeting(dialog_result_t *out)
{
    memset(out, 0, sizeof(*out));
    out->intent = -1;
    apply(H->greeting_rule, DLG_NONE, out);
}

static uint16_t find_rule(const dlg_state_t *st, int intent)
{
    for (int i = 0; i < st->n_rules; i++) {
        if (s_rules[st->first_rule + i].intent == intent) return st->first_rule + i;
    }
    return DLG_NONE;
}

/* "TELL ME A JOKE" -> "Tell me a joke" (the 8-bit font shows it in capitals anyway) */
static void pretty_heard(const char *p, char *dst, size_t n)
{
    size_t o = 0;
    for (int i = 0; p[i] && o + 1 < n; i++) {
        dst[o++] = (char)(i == 0 ? toupper((unsigned char)p[i]) : tolower((unsigned char)p[i]));
    }
    dst[o] = 0;
}

void dialog_handle(const dialog_cand_t *c, int n, dialog_result_t *out)
{
    memset(out, 0, sizeof(*out));
    out->intent = -1;
    const dlg_state_t *st = &s_states[s_state], *gl = &s_states[DLG_STATE_GLOBAL];
    uint16_t best_rule = DLG_NONE, best_next = DLG_NONE;
    float best = 0;
    int best_i = -1;

    for (int i = 0; i < n; i++) {
        uint16_t r, def_next;
        float w;
        if ((r = find_rule(st, c[i].intent)) != DLG_NONE) { w = W_STATE; def_next = DLG_STATE_IDLE; }
        else if ((r = st->wildcard_rule) != DLG_NONE) { w = W_WILDCARD; def_next = DLG_STATE_IDLE; }
        else if ((r = find_rule(gl, c[i].intent)) != DLG_NONE) { w = W_GLOBAL; def_next = DLG_NONE; }
        else continue;
        float score = c[i].prob * w;
        ESP_LOGI(TAG, "  cand %d: %-12s p=%.3f w=%.1f -> %.3f", i, dialog_intent_name(c[i].intent), c[i].prob, w, score);
        if (score > best) { best = score; best_rule = r; best_next = def_next; best_i = i; }
    }

    if (best_rule != DLG_NONE && c[best_i].prob * 100.0f >= H->min_prob_pct) {
        pretty_heard(c[best_i].phrase, out->heard, sizeof(out->heard));
        out->intent = c[best_i].intent;
        out->prob = c[best_i].prob;
        ESP_LOGI(TAG, "state %s + %s", dialog_state(), dialog_intent_name(c[best_i].intent));
        apply(best_rule, best_next, out);
    } else {
        uint16_t fb = st->fallback_rule != DLG_NONE ? st->fallback_rule : H->fallback_rule;
        strlcpy(out->heard, n ? "?" : "...", sizeof(out->heard));
        ESP_LOGI(TAG, "state %s + (no match)", dialog_state());
        apply(fb, DLG_NONE, out);
    }
    ESP_LOGI(TAG, "-> \"%s\" [%s], now in state %s", out->reply, out->heard, dialog_state());
}
