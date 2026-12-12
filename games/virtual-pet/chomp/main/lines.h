// Chomp's lines, grouped by trigger. Each group is dealt like a shuffled deck (no repeats until
// every line has been used); the most frequent groups come first so their decks can be saved.
#pragma once
#include <stdint.h>

typedef enum {
    /* hot triggers (decks saved across sessions) */
    L_TAP1, L_TAP2, L_TAP3, L_BITE, L_STROKE, L_TICKLE, L_FEED, L_FLICK, L_SPLAT, L_KNOCK, L_SNIFF,
    L_WAKE, L_HELLO_SHORT, L_HELLO_LONG, L_YAWN, L_BURP, L_LOOSE, L_FACE_BACK, L_PRAISE, L_LOVE,
    L_NOT_FOOD, L_GAME_PROPOSE, L_GAME_WIN, L_GAME_LOSE,
    L_HOT_END_,
    /* everything else */
    L_BITE_DROP = L_HOT_END_, L_SQUEAK, L_ON_HEAD, L_ON_HEAD_SOCK, L_WRONG_SIDE, L_RIGHT_SIDE, L_LIGHT_OFF,
    L_LIGHT_ON, L_SKY, L_SHOOK_ME, L_FULL1, L_FULL2, L_ONE_MORE, L_TASTE, L_TOO_MANY, L_LOUD,
    L_ASK_TUMMY, L_ASK_FUN, L_ASK_MESS, L_SUPPER, L_SOLVE_TUMMY, L_SOLVE_FUN, L_SOLVE_MESS,
    L_NOT_SLEEPY, L_NOT_ASLEEP, L_GOING_DARK, L_GOODNIGHT, L_DUSTY, L_DUST_GONE, L_CABLE_IN, L_CABLE_OUT,
    L_PRANK_ASK, L_LAUGH_ALONG, L_TIMEOUT, L_KEVIN, L_RIM_DONE, L_TUMMYACHE, L_FLIES, L_SWELL, L_CHILI,
    L_COOLED, L_LAPS, L_BROC_NO, L_BROC_YES, L_PANCAKE_MISS, L_PANCAKE_CATCH, L_GUM, L_GUM_POP, L_ICE,
    L_WARM, L_LEMON, L_CANDY, L_CANDY_CRASH, L_POPCORN, L_DNP, L_DNP_STOP, L_DNP_TOLD, L_WISH_GRANTED,
    L_HOW_HUNGRY, L_HOW_TIRED, L_HOW_BORED, L_HOW_FINE, L_HUNGRY_YES, L_HUNGRY_NO, L_TIME, L_PLANT_SPROUT,
    L_PLANT_RIPE, L_PLANT_EATEN, L_HAT_TRIAL, L_HAT_YES, L_HAT_NO, L_TRANSFORM, L_SIR, L_GREMLIN, L_CHONK,
    L_WOBBLER, L_SOFTIE, L_DUSTBUNNY, L_TEEN_OUT, L_TEEN_BACK, L_ORACLE, L_BYE, L_SCARED, L_CHEER_UP,
    L_HELLO, L_ZOOMIES, L_DIZZY, L_HATCH, L_HICCUP_CURED, L_GROWN, L_NAP_DIDNT_COUNT, L_PAUSE_LIFT,
    L_SAYS_START, L_SAYS_TRIP, L_STARE_START, L_STARE_WIN, L_STARE_LOSE, L_RAIN_START, L_ALPHA_STALL,
    L_LR_START, L_LR_CHEAT, L_STATUE_START, L_STATUE_FAIL, L_SEEK_START, L_SEEK_FOUND, L_SAD_ROCK,
    L_PARTY_ON, L_PARTY_OFF, L_HUSH, L_LOUDER, L_HELP, L_NO_ANSWER, L_YES_ANSWER, L_REPEAT, L_THANKS,
    /* v5: tricks, visitors, the hoard, antics */
    L_TRICK_SPIN, L_TRICK_ROLL, L_TRICK_BOW, L_TRICK_SING, L_VISIT_SNAIL, L_SNAIL_HIDE, L_VISIT_MOTH, L_MOTH_GONE,
    L_SNEEZE, L_VISIT_CLOUD, L_CLOUD_BLOWN, L_RAINBOW, L_WET, L_BUBBLE, L_BOTTLE, L_NOTE, L_VISIT_BALL,
    L_BALL_BONK, L_BALL_BITE, L_VISIT_BUG, L_BUG_GONE, L_VISIT_SAUCER, L_SAUCER_TOOK, L_SAUCER_SAVED,
    L_SAUCER_BACK, L_HOARD_NEW, L_HOARD_DUP, L_GIFT, L_FACT, L_PRACTICE, L_EXERCISE, L_WHISTLE, L_STARE, L_LICK,
    L_HUM, L_KEVIN_WATCH, L_COUNT_CRUMBS, L_SPEECH, L_PEEKABOO1, L_PEEKABOO2, L_PEEKABOO3, L_BONK, L_MELT,
    L_REFORM, L_LAW_REPEAL, L_STALK, L_KEVIN_FOUND, L_GOLD_BURP, L_PICKUP_NOTE, L_NOTE_BLANK,
    /* v6: helpful clues, broccoli fixes, 20+ new funny interactions & visitors */
    L_BROC_SERVED, L_BROC_DUMP, L_GUM_SERVED, L_PANCAKE_SERVED, L_UHOH,
    L_DRUM, L_SWIRL, L_PEEK_OUT, L_BOTTOM_TAP, L_BOTTOM_FLIP, L_STRAW_TUG,
    L_CLAP_SCARE, L_CLAP_CALM, L_KNOCK2, L_KNOCK3, L_PINBALL_COMBO, L_ROCK_SNUG,
    L_CLIFF, L_CLIFF_SAFE, L_STEAM_COMBO, L_FIZZ_CANDY, L_LEMON_TICKLE,
    L_VISIT_DUCK, L_DUCK_SQUEAK, L_DUCK_WIN, L_VISIT_GHOST, L_GHOST_GONE,
    L_VISIT_FIREFLY, L_FIREFLY_EAT, L_VISIT_PLANE, L_PLANE_CAUGHT, L_VISIT_SPIDER, L_SPIDER_GONE,
    L_MAGIC_ASK, L_MAGIC_DO, L_MAGIC_MISS, L_FAINT_ASK, L_FAINT_UP, L_FAINT_SELF,
    L_HIGHFIVE_ASK, L_HIGHFIVE_HIT, L_HIGHFIVE_MISS, L_WEATHER, L_MIRROR, L_FORTUNE, L_TIP,
    L_COUNT
} line_t;

/** Next line of a group (shuffled, no repeats until all are used). */
const char *line_pick(line_t set);
/** Number of lines in a group. */
int line_count(line_t set);
/** Save / restore the hot decks (one bit per line already used). */
void line_decks_save(uint16_t *masks, int n);
void line_decks_load(const uint16_t *masks, int n);

/** Word lists for templates. */
const char *word_name(int i);       /* forty wrong names for the Giant */
int word_name_count(void);
const char *word_dream(int i);      /* forty dream nouns; the last few are impossible */
int word_dream_count(void);
