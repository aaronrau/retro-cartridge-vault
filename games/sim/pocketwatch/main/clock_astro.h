// Astronomical Calendar, Lunar Moonphase (Jean Meeus) & Semidiurnal M2/S2 Ocean Tide Engine.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    /* Local Gregorian Date & Time */
    int    year, month, day;        /* e.g. 2026, 12, 20 */
    int    wday;                    /* 0=SUN .. 6=SAT */
    int    hour, minute, second;    /* 0..23, 0..59, 0..59 */
    double sub_sec;                 /* 0.0 .. <1.0 */
    int    days_in_month;           /* 28..31 */

    /* Astronomical Lunar Phase (Jean Meeus Ch. 48/49 accuracy < 0.3 deg) */
    double moon_phase;              /* [0.0, 1.0): 0=New, 0.25=First Qtr, 0.5=Full, 0.75=Last Qtr */
    double moon_age_days;           /* 0.0 .. 29.530588853 days */
    double moon_illum_pct;          /* 0.0 .. 100.0 % illuminated */
    const char *moon_name;          /* Short horology phase name */

    /* Astronomical Semidiurnal Lunar Tide (M2 12h 25m 14s + S2 Spring/Neap modulation) */
    double tide_phase;              /* [0.0, 1.0): 0.0=HIGH, 0.25=EBB, 0.5=LOW, 0.75=FLOOD */
    double tide_height_pct;         /* 0.0 .. 100.0 % relative height */
    double tide_range_factor;       /* ~0.72 (Neap) .. 1.00 (Spring) */
    int    tide_next_mins;          /* Minutes until next High or Low tide turn */
    bool   tide_next_is_high;       /* True if next turn is HIGH, false if LOW */
    const char *tide_state;         /* "HIGH", "EBBING", "LOW", "FLOOD" */
    const char *tide_spring_str;    /* "SPRING", "MID", "NEAP" */
} astro_state_t;

void        astro_compute(double utc_epoch_sec, int tz_offset_min, int tide_offset_min, astro_state_t *out);
int64_t     astro_make_utc_epoch(int year, int month, int day, int hour, int minute, int second, int tz_offset_min);
int         astro_days_in_month(int year, int month);
const char *astro_wday_name(int wday);
const char *astro_month_name(int month);
