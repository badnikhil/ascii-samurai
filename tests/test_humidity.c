/* humidity: the water that air can hold, against published values */
#include "check.h"

#include "humidity.h"

/* the WMO's formula against the tables of Goff and Gratch, hPa */
TEST(saturation_pressure_is_that_of_the_tables) {
    CHECK_REL(humidity_saturation_hpa(0), 6.112, 1e-4);
    CHECK_REL(humidity_saturation_hpa(10), 12.27, 0.003);
    CHECK_REL(humidity_saturation_hpa(20), 23.37, 0.003);
    CHECK_REL(humidity_saturation_hpa(30), 42.43, 0.003);
    CHECK_REL(humidity_saturation_hpa(-10), 2.863, 0.005); /* over water, not over ice */
}

TEST(dew_point_of_saturated_air_is_its_temperature) {
    for (float temp_c = -20; temp_c <= 40; temp_c += 5) {
        CHECK_NEAR(humidity_dew_point_c(humidity_saturation_hpa(temp_c)), temp_c, 1e-3);
    }
}

/* 20 C and half of what it can hold: 9.3 C on any psychrometric chart */
TEST(dew_point_of_half_saturated_air_lies_well_below) {
    CHECK_NEAR(humidity_dew_point_c(0.5f * humidity_saturation_hpa(20)), 9.27, 0.05);
}

/* 1 - W of FAO paper 24, table 8, at sea level; without wind and 10 hPa apart 0.1125 times that */
TEST(share_of_the_air_in_evaporation_falls_with_warmth) {
    CHECK_NEAR(humidity_evaporation_mm_h(2, 10, 0) / 0.1125f, 0.57, 0.015);
    CHECK_NEAR(humidity_evaporation_mm_h(20, 10, 0) / 0.1125f, 0.32, 0.015);
    CHECK_NEAR(humidity_evaporation_mm_h(36, 10, 0) / 0.1125f, 0.17, 0.015);
}

/* by hand: 0.27 (1 + 0.864 * 2) 10 / 24 at 20 C, times 0.313 */
TEST(evaporation_grows_with_the_wind_and_the_lack_of_vapour) {
    CHECK_NEAR(humidity_evaporation_mm_h(20, 10, 2), 0.0961, 1e-3);
    CHECK_NEAR(humidity_evaporation_mm_h(20, 10, 0), 0.0352, 4e-4);
    CHECK_NEAR(humidity_evaporation_mm_h(20, 0, 8), 0.0, 0.0);
    CHECK_REL(humidity_evaporation_mm_h(20, 20, 2), 0.1922, 0.01);
}
