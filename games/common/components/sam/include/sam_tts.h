#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SAM_SAMPLE_RATE 22050

/** Receives each rendered sample: unsigned 8-bit at 22050 Hz. */
typedef void (*sam_sample_cb_t)(void *ctx, uint8_t sample);

typedef struct {
    uint8_t speed;   /* lower = faster, default 72 */
    uint8_t pitch;   /* lower = higher voice, default 64 */
    uint8_t throat;  /* default 128 */
    uint8_t mouth;   /* default 128 */
} sam_voice_t;

/** Allocate SAM's 3.5 KB work area. Call once. */
bool sam_tts_init(void);
void sam_tts_set_voice(const sam_voice_t *voice);
/**
 * Speak one short clause (<= ~110 characters). Plain English text is converted with
 * SAM's spelling rules; pass phonetic=true to give SAM phoneme codes directly.
 * Blocks while rendering; calls cb once per sample. Not reentrant.
 */
bool sam_tts_say(const char *text, bool phonetic, sam_sample_cb_t cb, void *ctx);

#ifdef __cplusplus
}
#endif
