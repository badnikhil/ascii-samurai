#include "almanac.h"

#include <math.h>
#include <stdbool.h>

#include "celestial.h"
#include "moon.h"
#include "sun.h"

#define YEAR 1 /* the calendar's first year: the moon's phases depend on the year */
#define POST_HEIGHT_M 2.0f
#define DAY_S 86400
#define HOUR_S 3600
#define MINUTE_S 60
#define HOURS_PER_DAY 24
#define NOON_S (12 * HOUR_S)
#define COMPASS_POINTS 8
#define MOON_PHASES 8
#define DEG_PER_TURN 360.0
#define TIME_CHARS 16
#define BEARING_STEPS_PER_DEG 10.0 /* bearings are printed to a tenth of a degree */

typedef struct {
    char text[TIME_CHARS];
} TimeText;

static const char *const COMPASS_NAME[COMPASS_POINTS] = {
    "N", "NE", "E", "SE", "S", "SW", "W", "NW"
};

/* The eight names of the moon's phase, in the order it passes through them from new moon. */
static const char *const PHASE_NAME[MOON_PHASES] = { "new",           "waxing crescent",
                                                     "first quarter", "waxing gibbous",
                                                     "full",          "waning gibbous",
                                                     "last quarter",  "waning crescent" };

static void print_sun_events(FILE *out, int32_t day_of_year, double latitude_rad);
static void print_moon_events(FILE *out, double midnight, double latitude_rad);
static void print_horizon_crossing(FILE *out, const char *label, double midnight, double event_day,
                                   double latitude_rad);
static void print_culmination(FILE *out, double midnight, double latitude_rad);
static bool is_in_day(double midnight, double event_day);
static const char *phase_name(float phase_angle_rad);
static void print_hour(FILE *out, int32_t day_of_year, int32_t hour, double latitude_rad);
static void print_post_shadow(FILE *out, Vec3 sun);
static TimeText time_text(double seconds);
static double degrees(double radians);
static double bearing_deg(float azimuth_rad);
static const char *compass_name(float azimuth_rad);

void almanac_print(FILE *out, int32_t day_of_year, double latitude_rad) {
    fprintf(out, "day %d of year %d at latitude %.2f deg north (local solar time)\n\n", day_of_year,
            YEAR, degrees(latitude_rad));
    print_sun_events(out, day_of_year, latitude_rad);
    print_moon_events(out, moon_calendar_day(YEAR, day_of_year, 0.0), latitude_rad);
    fprintf(out,
            "\ntime   sun: altitude, azimuth, shadow of a %.0f m post      "
            "moon: altitude, azimuth\n",
            (double)POST_HEIGHT_M);
    for (int32_t hour = 0; hour < HOURS_PER_DAY; hour++) {
        print_hour(out, day_of_year, hour, latitude_rad);
    }
}

static void print_sun_events(FILE *out, int32_t day_of_year, double latitude_rad) {
    double rise_s = sunrise_s(day_of_year, latitude_rad);
    double set_s = sunset_s(day_of_year, latitude_rad);
    float rise_azimuth = celestial_azimuth_rad(sun_direction(day_of_year, rise_s, latitude_rad));
    float set_azimuth = celestial_azimuth_rad(sun_direction(day_of_year, set_s, latitude_rad));
    fprintf(out, "sunrise     %s  azimuth %5.1f deg %s\n", time_text(rise_s).text,
            bearing_deg(rise_azimuth), compass_name(rise_azimuth));
    fprintf(out, "noon        12:00:00  altitude %4.1f deg, declination %+.2f deg\n",
            degrees((double)sun_altitude_rad(day_of_year, NOON_S, latitude_rad)),
            degrees((double)sun_declination_rad(day_of_year, NOON_S)));
    fprintf(out, "sunset      %s  azimuth %5.1f deg %s\n", time_text(set_s).text,
            bearing_deg(set_azimuth), compass_name(set_azimuth));
    fprintf(out, "day length  %s\n", time_text(set_s - rise_s).text);
}

/* The moon's events that fall inside the day starting at midnight (a calendar day). About once
 * a month each of them skips a day, because the moon comes round 50 minutes later every day. */
static void print_moon_events(FILE *out, double midnight, double latitude_rad) {
    float noon_phase = moon_phase_angle_rad(midnight + 0.5);
    fprintf(out, "\nmoon        %s, %.0f %% lit at noon\n", phase_name(noon_phase),
            100.0 * (double)moon_illuminated_fraction(noon_phase));
    print_horizon_crossing(out, "moonrise", midnight, moon_next_rise_day(midnight, latitude_rad),
                           latitude_rad);
    print_culmination(out, midnight, latitude_rad);
    print_horizon_crossing(out, "moonset", midnight, moon_next_set_day(midnight, latitude_rad),
                           latitude_rad);
}

static void print_horizon_crossing(FILE *out, const char *label, double midnight, double event_day,
                                   double latitude_rad) {
    if (!is_in_day(midnight, event_day)) {
        fprintf(out, "%-10s  none on this day\n", label);
        return;
    }
    float azimuth = celestial_azimuth_rad(moon_direction(event_day, latitude_rad));
    fprintf(out, "%-10s  %s  azimuth %5.1f deg %s\n", label,
            time_text((event_day - midnight) * DAY_S).text, bearing_deg(azimuth),
            compass_name(azimuth));
}

/* The light is what a clear sky lets through onto level ground at that moment. */
static void print_culmination(FILE *out, double midnight, double latitude_rad) {
    double highest_day = moon_next_culmination_day(midnight, latitude_rad);
    if (!is_in_day(midnight, highest_day)) {
        fprintf(out, "highest     none on this day\n");
        return;
    }
    Vec3 moon = moon_direction(highest_day, latitude_rad);
    float altitude = celestial_altitude_rad(moon);
    float level_lux = moon_illuminance_lux(moon_phase_angle_rad(highest_day), altitude) * moon.z;
    fprintf(out, "highest     %s  altitude %4.1f deg, %.4f lux on level ground\n",
            time_text((highest_day - midnight) * DAY_S).text, degrees((double)altitude),
            (double)level_lux);
}

/* False for NAN too: at a polar site the moon may not rise or set at all. */
static bool is_in_day(double midnight, double event_day) {
    return event_day >= midnight && event_day < midnight + 1.0;
}

static const char *phase_name(float phase_angle_rad) {
    double ahead_of_sun_deg = DEG_PER_TURN / 2.0 - degrees((double)phase_angle_rad);
    double phase = ahead_of_sun_deg * MOON_PHASES / DEG_PER_TURN; /* 0 new .. 4 full .. 8 new */
    return PHASE_NAME[(int32_t)lround(phase) % MOON_PHASES];
}

static void print_hour(FILE *out, int32_t day_of_year, int32_t hour, double latitude_rad) {
    double day_s = (double)(hour * HOUR_S);
    Vec3 sun = sun_direction(day_of_year, day_s, latitude_rad);
    Vec3 moon = moon_direction(moon_calendar_day(YEAR, day_of_year, day_s), latitude_rad);
    float sun_azimuth = celestial_azimuth_rad(sun);
    float moon_azimuth = celestial_azimuth_rad(moon);
    fprintf(out, "%02d:00  %+6.1f    %5.1f %-2s", hour,
            degrees((double)celestial_altitude_rad(sun)), bearing_deg(sun_azimuth),
            compass_name(sun_azimuth));
    print_post_shadow(out, sun);
    fprintf(out, "     %+6.1f    %5.1f %s\n", degrees((double)celestial_altitude_rad(moon)),
            bearing_deg(moon_azimuth), compass_name(moon_azimuth));
}

/* A fixed-width column, so the moon's columns line up under it by day and by night. */
static void print_post_shadow(FILE *out, Vec3 sun) {
    if (sun.z <= 0.0f) {
        fprintf(out, "     %-28s", "sun down");
        return;
    }
    Vec2 shadow = celestial_shadow_m(sun, POST_HEIGHT_M);
    float bearing = celestial_azimuth_rad((Vec3){ shadow.x, shadow.y, 0.0f });
    fprintf(out, "     %6.2f m toward %5.1f deg %-2s", (double)hypotf(shadow.x, shadow.y),
            bearing_deg(bearing), compass_name(bearing));
}

static TimeText time_text(double seconds) {
    TimeText formatted;
    int32_t whole_s = (int32_t)lround(seconds);
    snprintf(formatted.text, sizeof formatted.text, "%02d:%02d:%02d", whole_s / HOUR_S,
             whole_s % HOUR_S / MINUTE_S, whole_s % MINUTE_S);
    return formatted;
}

static double degrees(double radians) {
    return radians / CELESTIAL_RAD_PER_DEG;
}

/* Rounded to the printed step first, so a bearing just short of a full turn reads 0.0. */
static double bearing_deg(float azimuth_rad) {
    double steps = round(degrees((double)azimuth_rad) * BEARING_STEPS_PER_DEG);
    return fmod(steps / BEARING_STEPS_PER_DEG, DEG_PER_TURN);
}

static const char *compass_name(float azimuth_rad) {
    double sector = degrees((double)azimuth_rad) * COMPASS_POINTS / DEG_PER_TURN;
    return COMPASS_NAME[(int32_t)lround(sector) % COMPASS_POINTS];
}
