// Dialogue engine: MultiNet top-N candidates -> intent (weighted by conversation state) -> reply.
#pragma once
#include <stddef.h>
#include "esp_err.h"
#include <stdint.h>
#include "sam_tts.h"

typedef struct {
    int intent;          /* index into the intent table (MultiNet command id - 1) */
    float prob;          /* MultiNet probability */
    const char *phrase;  /* the phrase MultiNet matched */
} dialog_cand_t;

typedef struct {
    char heard[64];      /* what to show as "you said" */
    char reply[256];     /* what Chomp says */
    uint8_t expr;        /* neutral happy sad scared sleepy love (dialog.chomp) */
    int intent;          /* the chosen intent, -1 = nothing understood */
    float prob;          /* its probability */
} dialog_result_t;

/** Map the embedded dialog.bin (compiled from dialog.chomp) and check its CRC. */
esp_err_t dialog_init(void);

int dialog_intent_count(void);
const char *dialog_intent_name(int intent);
int dialog_phrase_count(int intent);
const char *dialog_phrase(int intent, int i);
/** MultiNet7 phonemes for phrase j of intent i (generated on the PC, stored in dialog.bin). */
const char *dialog_phrase_phonemes(int intent, int i);
void dialog_voice(sam_voice_t *voice);

/** Pick the best candidate for the current state and produce the reply. n = 0 means nothing heard. */
void dialog_handle(const dialog_cand_t *cands, int n, dialog_result_t *out);
void dialog_greeting(dialog_result_t *out);
/** Intent index by name (-1 if the script has none). */
int dialog_intent_find(const char *name);
const char *dialog_state(void);
