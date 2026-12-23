#include "sun_table.h"

#include <math.h>

#include "celestial.h"
#include "sun.h"

#define POST_HEIGHT_M 2.0f
#define HOUR_S 3600
#define MINUTE_S 60
#define HOURS_PER_DAY 24
#define NOON_S (12 * HOUR_S)
#define COMPASS_POINTS 8
#define DEG_PER_TURN 360.0
#define TIME_CHARS 16
#define BEARING_STEPS_PER_DEG 10.0 /* bearings are printed to a tenth of a degree */

typedef struct {
    char text[TIME_CHARS];
} TimeText;

static const char *const COMPASS_NAME[COMPASS_POINTS] = {
    "N", "NE", "E", "SE", "S", "SW", "W", "NW"
};

static void print_events(FILE *out, int32_t day_of_year, double latitude_rad);
static void print_hour(FILE *out, int32_t day_of_year, int32_t hour, double latitude_rad);
static TimeText time_text(double seconds);
static double degrees(double radians);
static double bearing_deg(float azimuth_rad);
static const char *compass_name(float azimuth_rad);

void sun_table_print(FILE *out, int32_t day_of_year, double latitude_rad) {
    fprintf(out, "sun on day %d at latitude %.2f deg north (local solar time)\n", day_of_year,
            degrees(latitude_rad));
    print_events(out, day_of_year, latitude_rad);
    fprintf(out, "\ntime   altitude  azimuth      shadow of a %.0f m post\n",
            (double)POST_HEIGHT_M);
    for (int32_t hour = 0; hour < HOURS_PER_DAY; hour++) {
        print_hour(out, day_of_year, hour, latitude_rad);
    }
}

static void print_events(FILE *out, int32_t day_of_year, double latitude_rad) {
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

static void print_hour(FILE *out, int32_t day_of_year, int32_t hour, double latitude_rad) {
    Vec3 direction = sun_direction(day_of_year, (double)(hour * HOUR_S), latitude_rad);
    float azimuth = celestial_azimuth_rad(direction);
    fprintf(out, "%02d:00  %+6.1f    %5.1f %-2s", hour,
            degrees((double)celestial_altitude_rad(direction)), bearing_deg(azimuth),
            compass_name(azimuth));
    if (direction.z > 0.0f) {
        Vec2 shadow = celestial_shadow_m(direction, POST_HEIGHT_M);
        float bearing = celestial_azimuth_rad((Vec3){ shadow.x, shadow.y, 0.0f });
        fprintf(out, "     %6.2f m toward %5.1f deg %s\n", (double)hypotf(shadow.x, shadow.y),
                bearing_deg(bearing), compass_name(bearing));
    } else {
        fprintf(out, "     sun down\n");
    }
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
