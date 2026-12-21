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

    /* Real Celestial Observatory Coordinates (J2000.0, Meeus Ch. 12, 25 & 47) */
    double lst_deg;                 /* Local Sidereal Time in degrees [0, 360) */
    double obs_lat_deg;             /* Observer latitude (+37.5 deg N mid-northern hemisphere) */
    double sun_ra_deg,  sun_dec_deg;/* Real Solar Equatorial RA [0,360) & Dec [-23.44,+23.44] */
    double sun_alt_deg, sun_az_deg; /* Real Solar Horizontal Altitude & Azimuth (0=N,90=E,180=S,270=W) */
    double moon_ra_deg,  moon_dec_deg; /* Real Lunar Equatorial RA & Dec (Meeus Ch. 47, <0.3 deg) */
    double moon_alt_deg, moon_az_deg;  /* Real Lunar Horizontal Altitude & Azimuth */
} astro_state_t;

void        astro_compute(double utc_epoch_sec, int tz_offset_min, int tide_offset_min, astro_state_t *out);
int64_t     astro_make_utc_epoch(int year, int month, int day, int hour, int minute, int second, int tz_offset_min);
int         astro_days_in_month(int year, int month);
const char *astro_wday_name(int wday);
const char *astro_month_name(int month);
