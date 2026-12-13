// The platform layer for the PC simulator: simulated time, speech printed to stdout,
// the pet record saved to a file.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "host.h"
#include "plat.h"

double sim_t;
double sim_clock_base = 1000;
bool sim_cold;
bool sim_cable;
float sim_mic;
bool sim_quiet_sfx;
const char *sim_save_path = "pet.bin";
int sim_says;
char sim_last_say[200];

static double s_talk_until;
static uint32_t s_rng = 0x12345678;

int64_t plat_now_us(void) { return (int64_t)(sim_t * 1e6); }

uint32_t plat_rand(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

void sim_seed(uint32_t s) { s_rng = s ? s : 1; }

void plat_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    printf("  [%8.2f] ", sim_t);
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
}

static const char *const VOICES[] = {"normal", "baby", "slow", "fast", "low", "high", "warble", "creaky", "quiet"};

bool plat_say(const char *text, voice_t v)
{
    double start = s_talk_until > sim_t ? s_talk_until : sim_t;
    s_talk_until = start + 0.25 + strlen(text) * 0.065;
    printf("  [%8.2f] SAY (%s): %s\n", sim_t, VOICES[v], text);
    snprintf(sim_last_say, sizeof(sim_last_say), "%s", text);
    sim_says++;
    return true;
}

void plat_hush(void) { s_talk_until = 0; }
bool plat_talking(void) { return sim_t < s_talk_until; }
float plat_mouth(void) { return plat_talking() ? 0.45f + 0.45f * (float)sin(sim_t * 17) : 0; }
float plat_viseme(void) { return plat_talking() ? 0.5f + 0.5f * (float)sin(sim_t * 5) : 0; }

static const char *const SFX[] = {"boop", "squeak", "bite", "crunch", "gulp", "burp", "big-burp", "plop", "whistle",
                                  "splash", "splat", "pop", "hic", "ding", "raspberry", "zoom", "knock", "crack",
                                  "hatch", "fizz", "tick", "good", "bad", "whoosh", "thud", "slurp", "yawn", "pump",
                                  "blip", "tada", "sniff", "sneeze", "purr", "tune", "saucer", "boing", "cork",
                                  "quack", "spook", "magic", "drum"};

void plat_sfx(sfx_t s)
{
    if (!sim_quiet_sfx) printf("  [%8.2f] sfx %s\n", sim_t, s < SFX_COUNT ? SFX[s] : "?");
}

void plat_parrot(void) { printf("  [%8.2f] PARROT (your words, an octave up)\n", sim_t); }
void plat_set_volume_mode(int mode) { printf("  [%8.2f] volume mode %d\n", sim_t, mode); }
void plat_brightness(uint8_t level) { (void)level; }
float plat_mic_level(void) { return sim_mic; }
bool plat_on_cable(void) { return sim_cable; }

bool plat_save(const void *rec, size_t n)
{
    FILE *f = fopen(sim_save_path, "wb");
    if (!f) return false;
    bool ok = fwrite(rec, 1, n, f) == n;
    fclose(f);
    return ok;
}

size_t plat_load(void *rec, size_t n)
{
    FILE *f = fopen(sim_save_path, "rb");
    if (!f) return 0;
    size_t r = fread(rec, 1, n, f);
    fclose(f);
    return r;
}

uint32_t plat_clock_s(void) { return (uint32_t)(sim_clock_base + sim_t); }
bool plat_cold_boot(void) { return sim_cold; }
void plat_lock(void) {}
void plat_unlock(void) {}
void plat_open_library(void) { plat_log("open Retro Cartridge Library"); }
void plat_power_off(void) { plat_log("power off device (next PWR press boots Library)"); }
