#include "eye.h"

#include <math.h>

/* 95 % of the way after three time constants: 20 s into the dark, 1 s into the light */
#define DARK_ADAPTATION_TAU_S (20.0f / 3)
#define LIGHT_ADAPTATION_TAU_S (1.0f / 3)
#define UNADAPTED_POWER 0.5f    /* the part of a change in light that the pupil does not make up */
#define UNADAPTED_GAIN_MAX 4.0f /* dazzled, not a white screen, when midnight jumps to noon */

/* Exposure (linear light on the screen per unit of albedo) against lux for an adapted eye: a
 * power law, 7.5 at noon, about 1 in full moonlight and 0.5 in a moonless night, where the ground's
 * glyphs still have a contrast of 1.4 to 1, enough to walk by. A larger power darkens nights. */
#define UNIT_EXPOSURE_LUX 0.1f
#define ADAPTED_POWER 0.15f
#define READABLE_EXPOSURE_MIN 2.0f

/* Cones see colour, rods do not: all colour above 3 lux, none below 0.05. */
#define COLOUR_FULL_LUX 3.0f
#define COLOUR_NONE_LUX 0.05f
#define READABLE_COLOUR_MIN 0.6f

/* By eye: the day under a closed sky looks duller than its lux alone would have it, for nothing
 * glints and no side of things lies in the sun. The part of the light that goes.
 */
#define DULL_LIGHT 0.3f

/* An eye that looks into a shadow opens up a little there: of the part of the light that is left
 * in a shadow it sees this power. By eye: with 1 a shadow is 0.15 of what lies in the light at noon
 * and 0.12 under the moon, and reads as a hole. */
#define SHADE_POWER 0.5f

/* Out of the light of a lantern into a dark lane: the first and quick part of getting used to the
 * dark, for lamplight is dim itself. By eye: 95 % of it within 10 s, and in 1 s the other way. */
#define LAMP_DARK_TAU_S 3.5f
#define LAMP_LIGHT_TAU_S 0.35f
#define LAMP_BLIND 2.4f  /* powers of 2, straight from the brightest place; on a walk 1 at most */
#define LAMP_DAZZLE 0.4f /* and brighter, straight out of the dark */
#define LONG_LOOK_S 1.0f /* between two pictures: it was a jump */

/* what fills the screen where there is no ink, dark enough that the glyphs stand out */
#define SKY_BRIGHTNESS 0.012f
static const Rgbf MATTER_ALBEDO = { 0.0075f, 0.0070f, 0.0055f };

static float ln_lux_of(const SkyLight *light);
static float adapted_exposure(float ln_lux);
static float colour_seen(float ln_lux);
static Rgbf shade_seen(const SkyLight *light);

Eye eye_used_to(const SkyLight *light) {
    return (Eye){ ln_lux_of(light) };
}

void eye_step(Eye *eye, const SkyLight *light, float dt_s) {
    const float ln_lux = ln_lux_of(light);
    const float tau_s =
        ln_lux < eye->adapted_ln_lux ? DARK_ADAPTATION_TAU_S : LIGHT_ADAPTATION_TAU_S;
    eye->adapted_ln_lux = lerpf(eye->adapted_ln_lux, ln_lux, 1 - expf(-dt_s / tau_s));
}

void lamp_eye_look(LampEye *eye, float lamplight, float time_s) {
    const float dt_s = time_s - eye->seen_at_s;
    const float tau_s = lamplight < eye->used_to ? LAMP_DARK_TAU_S : LAMP_LIGHT_TAU_S;
    const bool is_jump = !eye->is_open || dt_s < 0 || dt_s > LONG_LOOK_S;
    const float share = is_jump ? 1 : 1 - expf(-dt_s / tau_s);
    eye->used_to = lerpf(eye->used_to, lamplight, share);
    const float lost = eye->used_to - lamplight;
    eye->blind = lost * (lost > 0 ? LAMP_BLIND : LAMP_DAZZLE);
    eye->seen_at_s = time_s;
    eye->is_open = true;
}

GlrGrade eye_grade(const Eye *eye, const SkyLight *light, NightMode night, ViewKind view) {
    const float ln_lux = ln_lux_of(light);
    float exposure = adapted_exposure(ln_lux);
    float colour = colour_seen(ln_lux);
    const float dullness = colour * (1 - sky_light_open_part(light)); /* none at night */
    exposure *= 1 - DULL_LIGHT * dullness;
    if (night == NIGHT_READABLE) {
        exposure = fmaxf(exposure, READABLE_EXPOSURE_MIN);
        colour = fmaxf(colour, READABLE_COLOUR_MIN);
    } else {
        const float gain = expf(UNADAPTED_POWER * (ln_lux - eye->adapted_ln_lux));
        exposure *= fminf(gain, UNADAPTED_GAIN_MAX);
    }
    const Rgbf lit = rgbf_scaled(rgbf_hue(sky_light_mean(light)), exposure);
    const Rgbf matter = { lit.r * MATTER_ALBEDO.r, lit.g * MATTER_ALBEDO.g,
                          lit.b * MATTER_ALBEDO.b };
    const float sky = exposure * SKY_BRIGHTNESS;
    const Rgbf air = { sky, sky, sky };
    return (GlrGrade){ lit, view == VIEW_SIDE ? air : matter, matter, colour, shade_seen(light) };
}

static Rgbf shade_seen(const SkyLight *light) {
    const Rgbf left = sky_light_shade(light).left;
    return (Rgbf){ powf(left.r, SHADE_POWER), powf(left.g, SHADE_POWER),
                   powf(left.b, SHADE_POWER) };
}

static float ln_lux_of(const SkyLight *light) {
    return logf(rgbf_luminance(sky_light_mean(light)));
}

static float adapted_exposure(float ln_lux) {
    return expf(ADAPTED_POWER * (ln_lux - logf(UNIT_EXPOSURE_LUX)));
}

static float colour_seen(float ln_lux) {
    const float none = logf(COLOUR_NONE_LUX), full = logf(COLOUR_FULL_LUX);
    return clampf((ln_lux - none) / (full - none), 0, 1);
}
