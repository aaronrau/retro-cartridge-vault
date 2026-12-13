// What the game needs from the platform. The device implements it in plat_esp.c; the PC
// simulator in host/plat_host.c. The game itself (game.c, draw.c, lines.c, games.c) is
// portable C with no FreeRTOS or ESP-IDF calls.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Sound effects (synthesised by the audio mixer). */
typedef enum {
    SFX_BOOP, SFX_SQUEAK, SFX_BITE, SFX_CRUNCH, SFX_GULP, SFX_BURP, SFX_BIG_BURP, SFX_PLOP, SFX_WHISTLE,
    SFX_SPLASH, SFX_SPLAT, SFX_POP, SFX_HIC, SFX_DING, SFX_RASPBERRY, SFX_ZOOM, SFX_KNOCK, SFX_CRACK,
    SFX_HATCH, SFX_FIZZ, SFX_TICK, SFX_GOOD, SFX_BAD, SFX_WHOOSH, SFX_THUD, SFX_SLURP, SFX_YAWN,
    SFX_PUMP, SFX_BLIP, SFX_TADA, SFX_SNIFF, SFX_SNEEZE, SFX_PURR, SFX_TUNE, SFX_SAUCER, SFX_BOING, SFX_CORK,
    SFX_QUACK, SFX_SPOOK, SFX_MAGIC, SFX_DRUM,
    SFX_COUNT
} sfx_t;

/* Voice variants for SAM. */
typedef enum { VOICE_NORMAL, VOICE_BABY, VOICE_SLOW, VOICE_FAST, VOICE_LOW, VOICE_HIGH, VOICE_WARBLE,
               VOICE_CREAKY, VOICE_QUIET, VOICE_COUNT } voice_t;

int64_t plat_now_us(void);
uint32_t plat_rand(void);
void plat_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/** Speak (queued, captioned). Returns false if the queue was full. */
bool plat_say(const char *text, voice_t v);
/** Stop speaking and drop the queue. */
void plat_hush(void);
bool plat_talking(void);
/** 0..1 mouth opening and 0..1 "brightness" of the voice right now. */
float plat_mouth(void);
float plat_viseme(void);
void plat_sfx(sfx_t s);
/** Play back the last utterance heard, an octave up (parrot). */
void plat_parrot(void);
/** 0 mute, 1 quiet, 2 loud. */
void plat_set_volume_mode(int mode);
/** Panel brightness 0-255. */
void plat_brightness(uint8_t level);
/** Room loudness 0..1 (mic, gated while Chomp makes sound). */
float plat_mic_level(void);
/** USB power present. */
bool plat_on_cable(void);

/** Persist one record (<= 256 bytes); returns false on failure. Load returns bytes read or 0. */
bool plat_save(const void *rec, size_t n);
size_t plat_load(void *rec, size_t n);
/** Stopwatch seconds that survive resets but not a power-off (RTC); plat_cold_boot() tells which. */
uint32_t plat_clock_s(void);
bool plat_cold_boot(void);

/** A short critical section (spinlock on the device; nothing on the PC). */
void plat_lock(void);
void plat_unlock(void);

void plat_open_library(void);
void plat_power_off(void);
