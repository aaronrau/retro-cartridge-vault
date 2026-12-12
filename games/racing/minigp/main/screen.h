// Ring Road's screen: the 8-bit band renderer and the game loop (see screen.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/** Bring up the panel and start the render + game task (call after game_init). */
esp_err_t screen_start(void);
/** Fixed brightness for testing; -1 = follow the game. */
void screen_brightness_override(int level);
/** Freeze the game clock (console). */
void screen_pause(bool on);
void screen_stats(float *fps, float *cpu_ms);
#define TH_ROWS 160   /* LH rounded up to whole bands */
/** Draw the current frame into dst (LWP x TH_ROWS palette indices). False on timeout. */
bool screen_snapshot(uint8_t *dst);
