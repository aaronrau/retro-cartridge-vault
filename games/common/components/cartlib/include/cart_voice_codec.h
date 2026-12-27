// Shared 8 kHz 4-bit IMA ADPCM Voice Codec & "PV01" Chunked Packet Reassembler.
// Used identically by the Arcade Room Lobby OS and all 21 ESP32-S3 cartridge games!
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VOICE_SAMPLE_RATE  8000
#define VOICE_MAX_SEC_MS   5000
#define VOICE_MAX_SAMPLES  ((VOICE_SAMPLE_RATE * VOICE_MAX_SEC_MS) / 1000) /* 40,000 samples (5.0 s max) */
#define VOICE_MAX_ADPCM    (VOICE_MAX_SAMPLES / 2)                         /* 20,000 bytes (4 KB/s) */
#define VOICE_HDR_LEN      20
#define VOICE_CHUNK_DATA   216  /* 20 + 216 = 236 B: fits in 1 BLE MTU=247 write OR 1 LAN UDP packet! */
#define VOICE_PKT_MAX      (VOICE_HDR_LEN + VOICE_CHUNK_DATA)
#define VOICE_MAX_CHUNKS   ((VOICE_MAX_ADPCM + VOICE_CHUNK_DATA - 1) / VOICE_CHUNK_DATA) /* 93 chunks */
#define VOICE_QUEUE_SLOTS  4    /* 4-clip FIFO ring queue for outgoing TX & incoming RX auto-play! */

void   voice_normalize_pcm(int16_t *pcm, int n_samples);
size_t voice_adpcm_encode(const int16_t *pcm, int n_samples, uint8_t *out, size_t out_cap);

/* 9-tap linear-phase anti-aliasing FIR decimator (16 kHz stereo MIC1 -> clean 8 kHz mono) */
typedef struct {
    int16_t hist[9];
    uint8_t idx;
    uint8_t phase;
} voice_decim_t;

void voice_decim_init(voice_decim_t *d);
int  voice_decim_stereo_16k_to_8k(voice_decim_t *d, const int16_t *stereo, int frames,
                                  int16_t *out, int out_cap);

/* Smooth 16 kHz playback reconstruction LPF (3.2 kHz Butterworth) + 180 Hz speaker-safe HPF */
typedef struct {
    float lp_z1, lp_z2;
    float hp_x1, hp_y1;
} voice_post_t;

void    voice_post_init(voice_post_t *p);
int16_t voice_post_filter(voice_post_t *p, int16_t s16k);

/* Render crisp 16 kHz stereo 90s Codec open chime (is_roger=false) or walkie-talkie roger beep (is_roger=true).
 * Returns number of stereo frames written (<= max_frames). */
int     voice_render_radio_beep(int16_t *stereo_out, int max_frames, bool is_roger);

typedef struct {
    int32_t pred;
    int8_t  step_idx;
} voice_dec_t;

void voice_dec_init(voice_dec_t *d);
void voice_dec_byte(voice_dec_t *d, uint8_t byte, int16_t *s0, int16_t *s1);

int voice_pack_chunk(uint8_t out[VOICE_PKT_MAX], uint8_t msg_id, uint16_t sender_id,
                     const char *sender_name, const uint8_t *adpcm, size_t total_bytes,
                     int chunk_idx);

typedef struct {
    bool     active;
    uint8_t  msg_id;
    uint16_t sender_id;
    char     sender_name[10];
    uint16_t total_bytes;
    uint8_t  total_chunks;
    uint8_t  rx_chunks;
    uint64_t mask_lo;
    uint32_t mask_hi;
    int64_t  last_rx_us;

    uint16_t last_done_sender;
    uint8_t  last_done_msg_id;
    int64_t  last_done_us;

    uint8_t *buf; /* caller-owned VOICE_MAX_ADPCM bytes */
} voice_rx_t;

void voice_rx_init(voice_rx_t *rx, uint8_t *backing_buf);
bool voice_rx_feed(voice_rx_t *rx, const uint8_t *pkt, int len, int64_t now_us);
bool voice_rx_check_timeout(voice_rx_t *rx, int64_t now_us, int64_t timeout_us);
int  voice_synth_test_clip(int16_t *pcm, int max_samples);

#ifdef __cplusplus
}
#endif
