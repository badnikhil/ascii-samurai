/* sun: where the sun stands for a date, a time of day and a latitude, and when
 * it rises and sets. Pure functions, no state. Time is given as the calendar's
 * two fields: day_of_year (1 = 1 January, 365 days, no leap day) and day_s
 * (seconds since local midnight). Any finite value works: a day_s outside
 * [0, 86400) and a day outside 1..365 carry into the neighbouring day or year.
 *
 * The clock is local apparent solar time: the sun crosses the meridian at
 * 12:00:00 every day. The equation of time (a real clock runs up to 16 minutes
 * ahead of or behind the sun) is left out. Positions are true, unrefracted
 * positions of the centre of the disc; the air lifts the image by 0.57 deg at
 * the horizon, 0.09 deg at 10 deg and nothing worth counting above 45 deg, and
 * only the rise and set times allow for it. Within 0.25 deg of the real sun
 * (0.12 deg against 2026); a 365-day calendar cannot follow the leap cycle
 * closer than that. Double inside, float out. */
#ifndef SUN_H
#define SUN_H
#include <stdint.h>

#include "celestial.h"
#include "vec.h"

/* True altitude of the disc's centre when its upper edge appears on the horizon: the standard
 * -50 arcminutes = 34 of refraction + 16 of semi-diameter. */
#define SUN_HORIZON_ALTITUDE_RAD (-50.0 / 60.0 * CELESTIAL_RAD_PER_DEG)

/* Angle along the ecliptic from the March equinox, [0, 2 pi): 0 at the March equinox, pi/2 at
 * the June solstice. The moon's and the stars' positions are counted from it. */
double sun_ecliptic_longitude_rad(int32_t day_of_year, double day_s);
/* Angle north of the celestial equator, within +/- CELESTIAL_OBLIQUITY_RAD. */
float sun_declination_rad(int32_t day_of_year, double day_s);
/* Unit vector toward the sun (x east, y north, z up); z < 0 while it is below the horizon. */
Vec3 sun_direction(int32_t day_of_year, double day_s, double latitude_rad);
float sun_altitude_rad(int32_t day_of_year, double day_s, double latitude_rad);

/* day_s at which the sun crosses SUN_HORIZON_ALTITUDE_RAD before and after noon. Where it does
 * not cross that day both are noon in the polar night (day length 0) and they are 0 and 86400
 * under the midnight sun (day length 86400). */
double sunrise_s(int32_t day_of_year, double latitude_rad);
double sunset_s(int32_t day_of_year, double latitude_rad);
double sun_day_length_s(int32_t day_of_year, double latitude_rad);
#endif
