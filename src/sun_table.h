/* sun_table: the sun through one day as text, for checking the ephemeris by eye
 * (`./game --sun <day>`): rise, noon and set, then every hour the altitude, the
 * compass bearing and the shadow of a 2 m post. */
#ifndef SUN_TABLE_H
#define SUN_TABLE_H
#include <stdint.h>
#include <stdio.h>

#define SUN_TABLE_LAST_DAY 365 /* days are 1..365 */

void sun_table_print(FILE *out, int32_t day_of_year, double latitude_rad);
#endif
