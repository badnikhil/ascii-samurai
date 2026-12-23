#include "almanac.h"

#include <math.h>
#include <stdbool.h>

#include "celestial.h"
#include "clock.h"
#include "moon.h"
#include "sun.h"

#define POST_HEIGHT_M 2.0f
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
    FILE *out;
    int32_t day_of_year;
    double midnight; /* the calendar day the page starts at, as clock_calendar_day counts them */
    double latitude_rad;
} Page;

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

static double midnight_before(int32_t day_of_year);
static void print_sun_events(const Page *page);
static void print_moon_events(const Page *page);
static void print_horizon_crossing(const Page *page, const char *label, double event_day);
static void print_culmination(const Page *page);
static bool is_on_page(const Page *page, double event_day);
static const char *phase_name(float phase_angle_rad);
static void print_hour(const Page *page, int32_t hour);
static void print_post_shadow(FILE *out, Vec3 sun);
static TimeText time_text(double seconds);
static double degrees(double radians);
static double bearing_deg(float azimuth_rad);
static const char *compass_name(float azimuth_rad);

void almanac_print(FILE *out, int32_t day_of_year, double latitude_rad) {
    const Page page = { out, day_of_year, midnight_before(day_of_year), latitude_rad };
    fprintf(out, "day %d of year %d at latitude %.2f deg north (local solar time)\n\n", day_of_year,
            CLOCK_START_YEAR, degrees(latitude_rad));
    print_sun_events(&page);
    print_moon_events(&page);
    fprintf(out,
            "\ntime   sun: altitude, azimuth, shadow of a %.0f m post      "
            "moon: altitude, azimuth\n",
            (double)POST_HEIGHT_M);
    for (int32_t hour = 0; hour < HOURS_PER_DAY; hour++) {
        print_hour(&page, hour);
    }
}

/* in the calendar's first year */
static double midnight_before(int32_t day_of_year) {
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, day_of_year, 0);
    return clock_calendar_day(&clock);
}

static void print_sun_events(const Page *page) {
    const int32_t day = page->day_of_year;
    const double latitude_rad = page->latitude_rad;
    double rise_s = sunrise_s(day, latitude_rad);
    double set_s = sunset_s(day, latitude_rad);
    float rise_azimuth = celestial_azimuth_rad(sun_direction(day, rise_s, latitude_rad));
    float set_azimuth = celestial_azimuth_rad(sun_direction(day, set_s, latitude_rad));
    fprintf(page->out, "sunrise     %s  azimuth %5.1f deg %s\n", time_text(rise_s).text,
            bearing_deg(rise_azimuth), compass_name(rise_azimuth));
    fprintf(page->out, "noon        12:00:00  altitude %4.1f deg, declination %+.2f deg\n",
            degrees((double)sun_altitude_rad(day, NOON_S, latitude_rad)),
            degrees((double)sun_declination_rad(day, NOON_S)));
    fprintf(page->out, "sunset      %s  azimuth %5.1f deg %s\n", time_text(set_s).text,
            bearing_deg(set_azimuth), compass_name(set_azimuth));
    fprintf(page->out, "day length  %s\n", time_text(sun_day_length_s(day, latitude_rad)).text);
}

/* The moon's events between this midnight and the next. About once a month each of them skips a
 * day, because the moon comes round 50 minutes later every day on average. */
static void print_moon_events(const Page *page) {
    const double midnight = page->midnight, latitude_rad = page->latitude_rad;
    float noon_phase = moon_phase_angle_rad(midnight + 0.5);
    fprintf(page->out, "\nmoon        %s, %.0f %% lit at noon\n", phase_name(noon_phase),
            100.0 * (double)moon_illuminated_fraction(noon_phase));
    print_horizon_crossing(page, "moonrise", moon_next_rise_day(midnight, latitude_rad));
    print_culmination(page);
    print_horizon_crossing(page, "moonset", moon_next_set_day(midnight, latitude_rad));
}

static void print_horizon_crossing(const Page *page, const char *label, double event_day) {
    if (!is_on_page(page, event_day)) {
        fprintf(page->out, "%-10s  none on this day\n", label);
        return;
    }
    float azimuth = celestial_azimuth_rad(moon_direction(event_day, page->latitude_rad));
    fprintf(page->out, "%-10s  %s  azimuth %5.1f deg %s\n", label,
            time_text((event_day - page->midnight) * CLOCK_DAY_S).text, bearing_deg(azimuth),
            compass_name(azimuth));
}

/* The light is what a clear sky lets through onto level ground at that moment. */
static void print_culmination(const Page *page) {
    double highest_day = moon_next_culmination_day(page->midnight, page->latitude_rad);
    if (!is_on_page(page, highest_day)) {
        fprintf(page->out, "highest     none on this day\n");
        return;
    }
    Vec3 moon = moon_direction(highest_day, page->latitude_rad);
    float altitude = celestial_altitude_rad(moon);
    float level_lux = moon_illuminance_lux(moon_phase_angle_rad(highest_day), altitude) * moon.z;
    fprintf(page->out, "highest     %s  altitude %4.1f deg, %.4f lux on level ground\n",
            time_text((highest_day - page->midnight) * CLOCK_DAY_S).text, degrees((double)altitude),
            (double)level_lux);
}

/* False for NAN too: at a polar site the moon may not rise or set at all. */
static bool is_on_page(const Page *page, double event_day) {
    return event_day >= page->midnight && event_day < page->midnight + 1.0;
}

static const char *phase_name(float phase_angle_rad) {
    double ahead_of_sun_deg = DEG_PER_TURN / 2.0 - degrees((double)phase_angle_rad);
    double phase = ahead_of_sun_deg * MOON_PHASES / DEG_PER_TURN; /* 0 new .. 4 full .. 8 new */
    return PHASE_NAME[(int32_t)lround(phase) % MOON_PHASES];
}

static void print_hour(const Page *page, int32_t hour) {
    double day_s = (double)(hour * HOUR_S);
    Vec3 sun = sun_direction(page->day_of_year, day_s, page->latitude_rad);
    Vec3 moon = moon_direction(page->midnight + day_s / CLOCK_DAY_S, page->latitude_rad);
    float sun_azimuth = celestial_azimuth_rad(sun);
    float moon_azimuth = celestial_azimuth_rad(moon);
    fprintf(page->out, "%02d:00  %+6.1f    %5.1f %-2s", hour,
            degrees((double)celestial_altitude_rad(sun)), bearing_deg(sun_azimuth),
            compass_name(sun_azimuth));
    print_post_shadow(page->out, sun);
    fprintf(page->out, "     %+6.1f    %5.1f %s\n", degrees((double)celestial_altitude_rad(moon)),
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
