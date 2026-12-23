/* humidity: saturation vapour pressure, dew point, and open-water evaporation. Pure functions,
 * no state. */
#ifndef HUMIDITY_H
#define HUMIDITY_H
#include <math.h>

/* Magnus form over water, WMO Guide No. 8 (2008), annex 4.B: hPa and degrees C. */
#define HUMIDITY_MAGNUS_BASE_HPA 6.112f
#define HUMIDITY_MAGNUS_SCALE 17.62f
#define HUMIDITY_MAGNUS_OFFSET_C 243.12f

/* Penman wind-function evaporation, Doorenbos and Pruitt (1977), FAO irrigation paper 24:
 * 0.27 (1 + U / 100) mm/day per hPa with U the 2 m wind in km/day. */
#define HUMIDITY_EVAP_COEFF_MM_DAY_HPA 0.27f
#define HUMIDITY_EVAP_WIND_REF_KM_DAY 100.0f
#define HUMIDITY_KM_DAY_PER_MPS 86.4f
#define HUMIDITY_HOURS_PER_DAY 24.0f

static inline float humidity_saturation_hpa(float temp_c) {
    return HUMIDITY_MAGNUS_BASE_HPA *
           expf(HUMIDITY_MAGNUS_SCALE * temp_c / (HUMIDITY_MAGNUS_OFFSET_C + temp_c));
}

static inline float humidity_dew_point_c(float vapour_hpa) {
    const float ratio_log = logf(vapour_hpa / HUMIDITY_MAGNUS_BASE_HPA);
    return HUMIDITY_MAGNUS_OFFSET_C * ratio_log / (HUMIDITY_MAGNUS_SCALE - ratio_log);
}

static inline float humidity_evaporation_mm_h(float deficit_hpa, float wind_2m_mps) {
    const float wind_km_day = wind_2m_mps * HUMIDITY_KM_DAY_PER_MPS;
    const float mm_per_day = HUMIDITY_EVAP_COEFF_MM_DAY_HPA *
                             (1.0f + wind_km_day / HUMIDITY_EVAP_WIND_REF_KM_DAY) * deficit_hpa;
    return mm_per_day / HUMIDITY_HOURS_PER_DAY;
}
#endif
