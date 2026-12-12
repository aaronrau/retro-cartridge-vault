// Lamplight's music: ten short songs written in MML (Music Macro Language, as many 1980s Japanese
// computer RPGs were scored), a sequencer, and a four-voice chiptune synthesiser: two pulse waves,
// a triangle and noise drums. The sound effects play here too, on four more voices. Portable: the
// board's mixer and the PC simulator both call it.
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum {
    SONG_NONE, SONG_TITLE, SONG_FIELD, SONG_TOWN, SONG_DUNGEON, SONG_BATTLE, SONG_BOSS, SONG_VICTORY, SONG_INN,
    SONG_FADE, SONG_DAWN, SONG_COUNT
};
extern const char *const SONG_NAMES[SONG_COUNT];

typedef struct {
    const char *p, *start, *loop;   /* read position, the string, the loop point ('L') */
    const char *rep_at[2];
    uint8_t rep_n[2];
    int8_t rep_d;
    int8_t oct, vol, duty, gate;
    int16_t len;                    /* default length, ticks */
    int32_t left, gate_left;        /* ticks until the next event, and until the note is released */
    uint32_t phase, inc;
    int32_t amp;                    /* envelope, 0..32767 */
    int32_t peak;
    uint8_t drum;                   /* noise channel: 1 kick, 2 snare, 3 hat */
    int32_t drum_n;                 /* samples since the hit */
    bool done, on;
} mch_t;

typedef struct {
    const void *seg;                /* the effect playing (NULL: free) */
    int32_t si, n, len;
    uint32_t phase;
} mfx_t;

typedef struct {
    uint8_t id, want;
    mch_t ch[4];
    uint32_t acc, spt;              /* samples per tick, 16.16 */
    uint32_t lfsr;
    int32_t fade;                   /* samples of fade-out left before switching song */
    int sr;
    int32_t gain_q8, gain_want;     /* the music's level (it ducks under the voice); effects stay */
    mfx_t fx[4];
    uint32_t fx_lfsr;
} music_t;

void music_init(music_t *m, int sample_rate);
/** Ask for a song; it starts after a short fade. The same song again carries on. */
void music_play(music_t *m, int song);
/** Add n samples (peaks near +/-20000) into out. */
void music_render(music_t *m, int32_t *out, int n);
/** Start a sound effect (sfx_t from plat.h). */
void music_sfx(music_t *m, int sfx);
/** Duck the music (not the effects) under the voice: q8 gain, glides there. */
void music_duck(music_t *m, int gain_q8);
/** Still playing (songs that do not loop end by themselves), or an effect is. */
bool music_active(const music_t *m);
/** Ticks one pass of a channel of a song takes (for checking that the channels line up). */
int music_channel_ticks(int song, int ch);
