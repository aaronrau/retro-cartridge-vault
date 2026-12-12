// Sound out (see audio.c): one mixer task is the only writer to the speaker.
#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "plat.h"

esp_err_t audio_init(void);
/** Queue a line (copied; split into clauses). False if the queue is full. */
bool audio_say(const char *text);
/** Stop talking and drop the queue. */
void audio_hush(void);
bool audio_talking(void);
void audio_sfx(sfx_t s);
/** 0 mute, 1 quiet, 2 loud. */
void audio_set_mode(int mode);
