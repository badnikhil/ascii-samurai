/* almanac: one day of the sky as text, for checking the sun and the moon by eye
 * (`./game --almanac <day>`): the sun's rise, noon, set and day length; the
 * moon's phase, rise, culmination, set and light; then every hour where both
 * stand, with the shadow of a 2 m post. The day is a day of the calendar's
 * first year, the year the moon's phases are counted from. */
#ifndef ALMANAC_H
#define ALMANAC_H
#include <stdint.h>
#include <stdio.h>

#include "clock.h"

#define ALMANAC_LAST_DAY CLOCK_DAYS_PER_YEAR /* days are 1..365 */

void almanac_print(FILE *out, int32_t day_of_year, double latitude_rad);
#endif
