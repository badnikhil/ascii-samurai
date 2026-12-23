#include "eye.h"

#include <math.h>

/* 95 % of the way after three time constants: 20 s into the dark, 1 s into the light */
#define DARK_ADAPTATION_TAU_S (20.0f / 3)
#define LIGHT_ADAPTATION_TAU_S (1.0f / 3)
#define UNADAPTED_POWER 0.5f /* the part of a change in light that the pupil does not make up */

/* Exposure (linear light on the screen per unit of albedo) against lux for an adapted eye: two
 * power laws that meet at 1 in full moonlight. Tuned on stills: noon 8, moonless night 0.2. */
#define MOONLIT_LUX 0.15f
#define BRIGHT_POWER 0.16f
#define DARK_POWER 0.29f
#define READABLE_EXPOSURE_MIN 2.0f

/* Cones see colour, rods do not: all colour above 3 lux, none below 0.05. */
#define COLOUR_FULL_LUX 3.0f
#define COLOUR_NONE_LUX 0.05f
#define READABLE_COLOUR_MIN 0.6f

/* What fills the screen where there is no ink, dark enough that the glyphs stand out.
 * ponytail: every glyph counts as earth-backed; when thin things (grass, rain) stand against the
 * sky in the side view, upload the grids' flags and let the ground mark its cells. */
#define SKY_BRIGHTNESS 0.012f
static const Rgbf MATTER_ALBEDO = { 0.0075f, 0.0070f, 0.0055f };

static float ln_lux_of(const SkyLight *light);
static float adapted_exposure(float ln_lux);
static float colour_seen(float ln_lux);

Eye eye_used_to(const SkyLight *light) {
    return (Eye){ ln_lux_of(light) };
}

void eye_step(Eye *eye, const SkyLight *light, float dt_s) {
    const float ln_lux = ln_lux_of(light);
    const float tau_s =
        ln_lux < eye->adapted_ln_lux ? DARK_ADAPTATION_TAU_S : LIGHT_ADAPTATION_TAU_S;
    eye->adapted_ln_lux = lerpf(eye->adapted_ln_lux, ln_lux, 1 - expf(-dt_s / tau_s));
}

GlrGrade eye_grade(const Eye *eye, const SkyLight *light, NightMode night, ViewKind view) {
    const float ln_lux = ln_lux_of(light);
    float exposure = adapted_exposure(ln_lux);
    float colour = colour_seen(ln_lux);
    if (night == NIGHT_READABLE) {
        exposure = fmaxf(exposure, READABLE_EXPOSURE_MIN);
        colour = fmaxf(colour, READABLE_COLOUR_MIN);
    } else {
        exposure *= expf(UNADAPTED_POWER * (ln_lux - eye->adapted_ln_lux));
    }
    const Rgbf lit = rgbf_scaled(rgbf_hue(sky_light_mean(light)), exposure);
    const Rgbf matter = { lit.r * MATTER_ALBEDO.r, lit.g * MATTER_ALBEDO.g,
                          lit.b * MATTER_ALBEDO.b };
    const Rgbf sky = rgbf_scaled(light->sky_rgb, exposure * SKY_BRIGHTNESS);
    return (GlrGrade){ lit, view == VIEW_SIDE ? sky : matter, matter, colour };
}

static float ln_lux_of(const SkyLight *light) {
    return logf(rgbf_luminance(sky_light_mean(light)));
}

static float adapted_exposure(float ln_lux) {
    const float over_moonlight = ln_lux - logf(MOONLIT_LUX);
    return expf(over_moonlight * (over_moonlight > 0 ? BRIGHT_POWER : DARK_POWER));
}

static float colour_seen(float ln_lux) {
    const float none = logf(COLOUR_NONE_LUX), full = logf(COLOUR_FULL_LUX);
    return clampf((ln_lux - none) / (full - none), 0, 1);
}
