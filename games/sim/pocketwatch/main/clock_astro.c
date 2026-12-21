// Astronomical Calendar, Lunar Moonphase (Jean Meeus) & Semidiurnal M2/S2 Ocean Tide Engine.
#include "clock_astro.h"

#include <math.h>
#include <string.h>

#define PI_D           3.14159265358979323846
#define DEG2RAD_D      (PI_D / 180.0)
#define SYNODIC_DAYS   29.530588853
#define M2_PERIOD_MIN  745.236072   /* 12h 25m 14.164s exact principal lunar semidiurnal M2 period */

static double norm_deg(double d)
{
    d = fmod(d, 360.0);
    return d < 0.0 ? d + 360.0 : d;
}

static double norm01(double x)
{
    x = fmod(x, 1.0);
    return x < 0.0 ? x + 1.0 : x;
}

/* Howard Hinnant exact civil-calendar algorithms (exact for all Gregorian leap years!) */
static int64_t days_from_civil(int y, int m, int d)
{
    y -= (m <= 2) ? 1 : 0;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    int64_t yoe = (int64_t)y - era * 400;
    int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void civil_from_days(int64_t z, int *y_out, int *m_out, int *d_out)
{
    z += 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    int64_t doe = z - era * 146097;
    int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t y = yoe + era * 400;
    int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int64_t mp = (5 * doy + 2) / 153;
    int d = (int)(doy - (153 * mp + 2) / 5 + 1);
    int m = (int)(mp + (mp < 10 ? 3 : -9));
    y += (m <= 2) ? 1 : 0;
    *y_out = (int)y;
    *m_out = m;
    *d_out = d;
}

int astro_days_in_month(int year, int month)
{
    static const int DM[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) return 30;
    if (month == 2) {
        bool leap = ((year % 4 == 0) && (year % 100 != 0)) || (year % 400 == 0);
        return leap ? 29 : 28;
    }
    return DM[month - 1];
}

int64_t astro_make_utc_epoch(int year, int month, int day, int hour, int minute, int second, int tz_offset_min)
{
    int64_t days = days_from_civil(year, month, day);
    int64_t local_sec = days * 86400LL + (int64_t)hour * 3600LL + (int64_t)minute * 60LL + (int64_t)second;
    return local_sec - (int64_t)tz_offset_min * 60LL;
}

const char *astro_wday_name(int wday)
{
    static const char *const W[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    return W[((wday % 7) + 7) % 7];
}

const char *astro_month_name(int month)
{
    static const char *const M[12] = {
        "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
        "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
    };
    if (month < 1 || month > 12) return "JAN";
    return M[month - 1];
}

void astro_compute(double utc_epoch_sec, int tz_offset_min, int tide_offset_min, astro_state_t *out)
{
    memset(out, 0, sizeof(*out));

    /* 1. Local Civil Date & Time */
    double local_sec = utc_epoch_sec + (double)tz_offset_min * 60.0;
    double whole = floor(local_sec);
    out->sub_sec = local_sec - whole;
    int64_t isec = (int64_t)whole;

    int64_t days = isec >= 0 ? (isec / 86400LL) : ((isec - 86399LL) / 86400LL);
    int64_t sod  = isec - days * 86400LL;
    civil_from_days(days, &out->year, &out->month, &out->day);
    out->wday = (int)((((days + 4) % 7) + 7) % 7); /* 1970-01-01 was Thursday (4) */
    out->hour = (int)(sod / 3600LL);
    out->minute = (int)((sod % 3600LL) / 60LL);
    out->second = (int)(sod % 60LL);
    out->days_in_month = astro_days_in_month(out->year, out->month);

    /* 2. Astronomical Lunar Phase (Jean Meeus Astronomical Algorithms, Ch. 48 & 49) */
    double jd = utc_epoch_sec / 86400.0 + 2440587.5;
    double T  = (jd - 2451545.0) / 36525.0;
    double T2 = T * T;

    /* Mean elongation of the Moon (D), Sun's mean anomaly (M), Moon's mean anomaly (Mp) */
    double D_deg  = norm_deg(297.8501921 + 445267.1114034 * T - 0.0018819 * T2);
    double M_deg  = norm_deg(357.5291092 +  35999.0502909 * T - 0.0001536 * T2);
    double Mp_deg = norm_deg(134.9633964 + 477198.8675055 * T + 0.0087414 * T2);

    double Dr  = D_deg  * DEG2RAD_D;
    double Mr  = M_deg  * DEG2RAD_D;
    double Mpr = Mp_deg * DEG2RAD_D;

    /* True lunar elongation including major evection & equation-of-center perturbations */
    double true_elong_deg = norm_deg(
        D_deg
        + 6.288774 * sin(Mpr)
        + 1.274027 * sin(2.0 * Dr - Mpr)
        + 0.658314 * sin(2.0 * Dr)
        + 0.213618 * sin(2.0 * Mpr)
        - 0.185116 * sin(Mr)
        - 0.114332 * sin(2.0 * Dr - 2.0 * Mpr)
    );

    out->moon_phase     = true_elong_deg / 360.0; /* 0.0 = New, 0.25 = First Qtr, 0.5 = Full, 0.75 = Last Qtr */
    out->moon_age_days  = out->moon_phase * SYNODIC_DAYS;
    /* Phase angle i (Meeus Eq. 48.4) for exact illuminated fraction */
    double i_deg = 180.0 - D_deg - 6.289 * sin(Mpr) + 2.100 * sin(Mr)
                   - 1.274 * sin(2.0 * Dr - Mpr) - 0.658 * sin(2.0 * Dr)
                   - 0.214 * sin(2.0 * Mpr) - 0.110 * sin(Dr);
    out->moon_illum_pct = 50.0 * (1.0 + cos(i_deg * DEG2RAD_D));

    /* 8 Traditional Horological Lunar Phase Names */
    int oct = (int)floor(norm01(out->moon_phase + 1.0 / 16.0) * 8.0) & 7;
    static const char *const MPHASE[8] = {
        "NEW MOON", "WAX CRES", "FIRST QTR", "WAX GIBB",
        "FULL MOON", "WAN GIBB", "LAST QTR", "WAN CRES"
    };
    out->moon_name = MPHASE[oct];

    /* 3. Astronomical Semidiurnal Lunar Tide (M2 locked to Moon's local meridian transit + S2 Spring/Neap!)
     * Local solar time angle (0 deg at local solar noon, 180 deg at midnight):
     * Moon local hour angle = local_solar_angle - true_elong_deg (cycles 360 deg per 24h 50m 28s lunar day!).
     * Semidiurnal tide has TWO highs per lunar day (upper & lower lunar transit -> 2 * HA_moon, period 12h 25m 14s).
     * Port Lunitidal Interval (tide_offset_min) shifts high tide relative to local lunar transit! */
    double local_solar_hrs = (double)out->hour + (double)out->minute / 60.0
                           + ((double)out->second + out->sub_sec) / 3600.0;
    double solar_ha_deg = (local_solar_hrs - 12.0) * 15.0; /* 0 at noon */
    double moon_ha_deg  = solar_ha_deg - true_elong_deg;
    /* Subtract port lunitidal lag (360 deg per 12h 25m 14s = 745.236 min -> 0.483068 deg/min) */
    double m2_deg = norm_deg(2.0 * moon_ha_deg - (double)tide_offset_min * (360.0 / M2_PERIOD_MIN));
    out->tide_phase = m2_deg / 360.0; /* 0.0=HIGH, 0.25=EBB, 0.50=LOW, 0.75=FLOOD */

    /* Spring/Neap tide amplitude factor from M2 + S2 solar-lunar alignment (cos(2*elong)):
     * Full/New Moon -> 1.00 (SPRING), Quarter Moon -> 0.68 (NEAP) */
    double sn = 0.5 * (1.0 + cos(2.0 * true_elong_deg * DEG2RAD_D));
    out->tide_range_factor = 0.68 + 0.32 * sn;
    double wave = cos(m2_deg * DEG2RAD_D); /* +1 at High, -1 at Low */
    out->tide_height_pct = 50.0 + 50.0 * wave * out->tide_range_factor;

    if (out->tide_phase < 0.08 || out->tide_phase >= 0.92)       out->tide_state = "HIGH TIDE";
    else if (out->tide_phase < 0.42)                             out->tide_state = "EBBING";
    else if (out->tide_phase < 0.58)                             out->tide_state = "LOW TIDE";
    else                                                         out->tide_state = "FLOODING";

    if (sn > 0.72)      out->tide_spring_str = "SPRING";
    else if (sn < 0.28) out->tide_spring_str = "NEAP";
    else                out->tide_spring_str = "MID";

    /* Countdown minutes to next High (phase 1.0) or Low (phase 0.5) turn */
    if (out->tide_phase < 0.5) {
        out->tide_next_is_high = false;
        out->tide_next_mins = (int)round((0.5 - out->tide_phase) * M2_PERIOD_MIN);
    } else {
        out->tide_next_is_high = true;
        out->tide_next_mins = (int)round((1.0 - out->tide_phase) * M2_PERIOD_MIN);
    }

    /* 4. Real Celestial Observatory Coordinates (Meeus Ch. 12 GMST/LST, Ch. 25 Sun & Ch. 47 Moon)
     * Uses observer longitude derived from timezone meridian (lon = tz_hours * 15 deg) & +37.5 deg N latitude! */
    double d_j2000 = jd - 2451545.0;
    double gmst_deg = norm_deg(280.46061837 + 360.98564736629 * d_j2000);
    double lon_deg  = ((double)tz_offset_min / 60.0) * 15.0;
    double lat_deg  = 37.5;
    out->lst_deg     = norm_deg(gmst_deg + lon_deg);
    out->obs_lat_deg = lat_deg;

    double eps_r = (23.439291 - 0.0130042 * T) * DEG2RAD_D;
    double cos_eps = cos(eps_r), sin_eps = sin(eps_r);
    double lat_r   = lat_deg * DEG2RAD_D;
    double sin_lat = sin(lat_r), cos_lat = cos(lat_r);

    /* Real Sun Ecliptic Longitude -> Equatorial (RA, Dec) -> Horizontal (Alt, Az) */
    double L0_deg  = norm_deg(280.46646 + 36000.76983 * T + 0.0003032 * T2);
    double sun_C   = (1.914602 - 0.004817 * T) * sin(Mr) + 0.019993 * sin(2.0 * Mr);
    double sun_lon = norm_deg(L0_deg + sun_C) * DEG2RAD_D;
    out->sun_ra_deg  = norm_deg(atan2(cos_eps * sin(sun_lon), cos(sun_lon)) / DEG2RAD_D);
    out->sun_dec_deg = asin(sin_eps * sin(sun_lon)) / DEG2RAD_D;
    {
        double ha = (out->lst_deg - out->sun_ra_deg) * DEG2RAD_D;
        double dr = out->sun_dec_deg * DEG2RAD_D;
        double sin_a = sin_lat * sin(dr) + cos_lat * cos(dr) * cos(ha);
        if (sin_a > 1.0) sin_a = 1.0; else if (sin_a < -1.0) sin_a = -1.0;
        double E = -cos(dr) * sin(ha);
        double N =  cos_lat * sin(dr) - sin_lat * cos(dr) * cos(ha);
        out->sun_alt_deg = asin(sin_a) / DEG2RAD_D;
        out->sun_az_deg  = norm_deg(atan2(E, N) / DEG2RAD_D);
    }

    /* Real Moon Ecliptic Longitude & Latitude (Meeus Ch. 47) -> Equatorial (RA, Dec) -> Horizontal (Alt, Az) */
    double Lp_deg = norm_deg(218.3164477 + 481267.88123421 * T - 0.0015786 * T2);
    double F_deg  = norm_deg(93.2720950  + 483202.0175233  * T - 0.0036539 * T2);
    double Fr = F_deg * DEG2RAD_D;
    double mlon_deg = norm_deg(
        Lp_deg
        + 6.288774 * sin(Mpr)
        + 1.274027 * sin(2.0 * Dr - Mpr)
        + 0.658314 * sin(2.0 * Dr)
        + 0.213618 * sin(2.0 * Mpr)
        - 0.185116 * sin(Mr)
        - 0.114332 * sin(2.0 * Fr)
    );
    double mlat_deg = 5.128122 * sin(Fr) + 0.280602 * sin(Mpr + Fr) + 0.277693 * sin(Mpr - Fr);
    double mlr = mlon_deg * DEG2RAD_D, mbr = mlat_deg * DEG2RAD_D;
    out->moon_ra_deg  = norm_deg(atan2(sin(mlr) * cos_eps - tan(mbr) * sin_eps, cos(mlr)) / DEG2RAD_D);
    double sin_mdec   = sin(mbr) * cos_eps + cos(mbr) * sin_eps * sin(mlr);
    if (sin_mdec > 1.0) sin_mdec = 1.0; else if (sin_mdec < -1.0) sin_mdec = -1.0;
    out->moon_dec_deg = asin(sin_mdec) / DEG2RAD_D;
    {
        double ha = (out->lst_deg - out->moon_ra_deg) * DEG2RAD_D;
        double dr = out->moon_dec_deg * DEG2RAD_D;
        double sin_a = sin_lat * sin(dr) + cos_lat * cos(dr) * cos(ha);
        if (sin_a > 1.0) sin_a = 1.0; else if (sin_a < -1.0) sin_a = -1.0;
        double E = -cos(dr) * sin(ha);
        double N =  cos_lat * sin(dr) - sin_lat * cos(dr) * cos(ha);
        out->moon_alt_deg = asin(sin_a) / DEG2RAD_D;
        out->moon_az_deg  = norm_deg(atan2(E, N) / DEG2RAD_D);
    }
}
