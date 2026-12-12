// C wrapper around the SAM core from ESP8266SAM (replaces its Arduino C++ class).
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "sam_tts.h"
#include "sam.h"
#include "reciter.h"
#include "SamData.h"

SamData *samdata;  // referenced by the SAM core via macros

static sam_voice_t s_voice = {72, 64, 128, 128};

bool sam_tts_init(void)
{
    if (!samdata) {
        samdata = calloc(1, sizeof(SamData));
    }
    return samdata != NULL;
}

void sam_tts_set_voice(const sam_voice_t *voice)
{
    s_voice = *voice;
}

bool sam_tts_say(const char *text, bool phonetic, sam_sample_cb_t cb, void *ctx)
{
    if (!samdata || !text) {
        return false;
    }
    size_t n = strlen(text);
    if (n == 0 || n > 250) {
        return false;
    }
    char input[256];
    for (size_t i = 0; i < n; i++) {
        input[i] = (char)toupper((unsigned char)text[i]);
    }
    input[n] = 0;

    EnableSingmode(0);
    SetSpeed(s_voice.speed);
    SetPitch(s_voice.pitch);
    SetThroat(s_voice.throat);
    SetMouth(s_voice.mouth);

    if (phonetic) {
        strncat(input, "\x9b", sizeof(input) - strlen(input) - 1);
    } else {
        strncat(input, "[", sizeof(input) - strlen(input) - 1);
        if (!TextToPhonemes(input)) {
            return false;
        }
    }
    SetInput(input);
    return SAMMain((void (*)(void *, unsigned char))cb, ctx) != 0;
}
