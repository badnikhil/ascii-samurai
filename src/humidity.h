/* humidity: how much water vapour air can hold, its dew point, and how fast it dries what is wet.
 * Vapour as its pressure in hPa. */
#ifndef HUMIDITY_H
#define HUMIDITY_H
#include <math.h>

/* Magnus form over water, WMO Guide No. 8 (2008), annex 4.B: hPa and degrees C. */
#define HUMIDITY_MAGNUS_BASE_HPA 6.112f
#define HUMIDITY_MAGNUS_SCALE 17.62f
#define HUMIDITY_MAGNUS_OFFSET_C 243.12f

/* Penman's wind function as in Doorenbos and Pruitt (1977), FAO irrigation paper 24:
 * 0.27 (1 + U / 100) mm/day per hPa with U the 2 m wind in km/day. */
#define HUMIDITY_EVAP_COEFF_MM_DAY_HPA 0.27f
#define HUMIDITY_EVAP_WIND_REF_KM_DAY 100.0f
#define HUMIDITY_KM_DAY_PER_MPS 86.4f
#define HUMIDITY_HOURS_PER_DAY 24.0f

/* what air of this temperature holds at most; within 0.5 % from -10 to 40 C */
static inline float humidity_saturation_hpa(float temp_c) {
    return HUMIDITY_MAGNUS_BASE_HPA *
           expf(HUMIDITY_MAGNUS_SCALE * temp_c / (HUMIDITY_MAGNUS_OFFSET_C + temp_c));
}

/* the temperature at which air with this much vapour can hold no more */
static inline float humidity_dew_point_c(float vapour_hpa) {
    const float ratio_log = logf(vapour_hpa / HUMIDITY_MAGNUS_BASE_HPA);
    return HUMIDITY_MAGNUS_OFFSET_C * ratio_log / (HUMIDITY_MAGNUS_SCALE - ratio_log);
}

/* from a wet surface; deficit: how much more vapour the air could hold. The aerodynamic part of
 * Penman's equation: sunshine on the surface comes on top. */
static inline float humidity_evaporation_mm_h(float deficit_hpa, float wind_2m_mps) {
    const float wind_km_day = wind_2m_mps * HUMIDITY_KM_DAY_PER_MPS;
    const float mm_per_day = HUMIDITY_EVAP_COEFF_MM_DAY_HPA *
                             (1.0f + wind_km_day / HUMIDITY_EVAP_WIND_REF_KM_DAY) * deficit_hpa;
    return mm_per_day / HUMIDITY_HOURS_PER_DAY;
}
#endif
