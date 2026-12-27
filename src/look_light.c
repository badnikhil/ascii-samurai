#include "look_scene.h"

/* The one place that turns lux into the light of the picture. Real light spans a hundred million to
 * one and a real shadow at noon keeps a seventh; both are pressed together as an eye does it. */
#define DAY_GRADE 7.5f    /* luminance of GlrGrade.light at noon */
#define LEVEL_POWER 0.50f /* of the grade: a full moon is a third of a day */
#define LAST_SUN_Z 0.03f /* 1.7 degrees, eight minutes before it is gone */
#define LOW_SHADED 0.9f
#define DIRECT_POWER 0.75f
#define DIRECT_PART 2.30f /* of level light: a surface that faces the sun */
#define SKY_PART 0.22f
static const Vec3 NOON_SUN = { 0, -0.28f, 0.96f }; /* unit: 74 degrees high in the south */
#define HUE_KEPT 0.55f /* of the colours of the light; the rest is white */
#define NIGHT_BLUE_R 0.62f
#define NIGHT_BLUE_B 1.55f
#define AIR_LEVEL 0.045f /* the air at the horizon at night and at dusk, on the same scale */
#define GLOW_LEVEL 0.13f /* of a sun on the horizon */
#define ZENITH_LEVEL 0.006f
#define CLOUD_LEVEL 0.62f /* of the clear sky's middle: an even grey */
#define DAY_SUN_Z 0.42f   /* the sun this high (sine): the sky is as blue as it gets */
static const Rgbf DAY_HORIZON = { 0.210f, 0.400f, 0.620f }, DAY_ZENITH = { 0.010f, 0.070f, 0.330f };

/* Ground and grass, a picture on black: both their colour and their strength tell the hour. The sun
 * stands high, half high and on the horizon; what lies in shadow has the blue of the sky. */
static const Rgbf LIT_NIGHT = { 0.60f, 0.86f, 1.60f }, SHADE_NIGHT = { 0.042f, 0.070f, 0.118f };
static const Rgbf LIT_HIGH = { 1.75f, 1.75f, 1.45f }, SHADE_HIGH = { 0.070f, 0.100f, 0.140f };
static const Rgbf LIT_HALF = { 2.15f, 1.50f, 0.68f }, SHADE_HALF = { 0.030f, 0.070f, 0.175f };
static const Rgbf LIT_LOW = { 2.55f, 1.02f, 0.34f }, SHADE_LOW = { 0.052f, 0.048f, 0.205f };
static const Rgbf LIT_GREY = { 0.72f, 0.78f, 0.85f }, LIT_DUSK = { 0.68f, 0.64f, 0.94f };
#define READABLE_LEAST 0.55f  /* of LIT_NIGHT, without a moon */
#define LAMPS_OUT_SUN_Z 0.36f /* the first are lit in the shade of the houses, an hour and a half */
#define LAMPS_ALL_SUN_Z 0.14f /* before sunset; by then all burn */

/* The sky's own light by the height of the sun: by eye, but slower than the sky itself
 * goes out: for half an hour after sunset it still lights the land. */
typedef struct {
    float sun_z, level;
} HourRow;
static const HourRow HOURS[] = { { -0.17f, 0.16f }, { -0.105f, 0.42f }, { -0.052f, 0.52f },
                                 { 0.0f, 0.60f },   { 0.08f, 0.72f },   { 0.45f, 1.0f } };
enum { HOUR_COUNT = sizeof HOURS / sizeof HOURS[0] };
#define SUN_GONE_LEVEL 0.62f /* under this the light itself fades, not only its colour */
#define MOON_LEVEL 0.20f   /* under a full moon, high */
#define FULL_MOON_LUX 0.25f
#define LEAST_LEVEL 0.18f /* and never less, or the night has no shapes */

/* The grade: the colour of the hour in what is dim and, against it, in what is bright, and how
 * strong all colours are. By eye; only the hue of a tint counts. */
typedef struct {
    Rgbf dims, brights;
    float colourful;
} Grade;
static const Grade GRADE_NIGHT = { { 0.72f, 0.94f, 1.42f }, { 1.18f, 0.95f, 0.92f }, 1.08f };
static const Grade GRADE_HIGH = { { 0.90f, 1.01f, 1.14f }, { 1.03f, 1.00f, 0.95f }, 1.12f };
static const Grade GRADE_LOW = { { 0.84f, 0.96f, 1.36f }, { 1.14f, 0.97f, 0.86f }, 1.08f };
static const Grade GRADE_DUSK = { { 0.94f, 0.94f, 1.36f }, { 1.10f, 0.97f, 0.96f }, 1.05f };
static const Grade GRADE_GREY = { { 0.92f, 1.01f, 1.14f }, { 0.98f, 1.00f, 1.03f }, 1.02f };

static float level_of_hour(float sun_z);
static void set_grade(LookLight *light, float sun_z, float sunny);
static Grade grade_mixed(Grade a, Grade b, float share_of_b);
static void set_stage(LookLight *light, float sun_z, float sunny);
static Rgbf by_height(Rgbf high, Rgbf half, Rgbf low, float sun_z);
static Rgbf towards_white(Rgbf hue, float kept);
static void cover_with_clouds(LookLight *light, float open);

LookLight look_light(const SkyLight *sky, const Eye *eye, NightMode night) {
    const GlrGrade grade = eye_grade(eye, sky, night, VIEW_TOPDOWN);
    const SkyShade shade = sky_light_shade(sky);
    const bool is_sun = shade.to_light.x == sky->sun_dir.x && shade.to_light.y == sky->sun_dir.y;
    const float level = powf(rgbf_luminance(grade.light) / DAY_GRADE, LEVEL_POWER);
    const float direct = powf(clampf(shade.direct, 0, 1), DIRECT_POWER);
    const Rgbf from = towards_white(is_sun ? sky->sun_rgb : sky->moon_rgb, HUE_KEPT);
    Rgbf above = towards_white(sky->sky_rgb, HUE_KEPT);
    const float gold = 0.45f * clampf(1 - sky->sun_dir.z / 0.35f, 0, 1); /* a low sun */
    Rgbf moonlight = rgbf_hue((Rgbf){ from.r + gold, from.g, from.b * (1 - gold) });
    if (!is_sun) { /* what the eye makes of it: blue-grey */
        moonlight = rgbf_hue((Rgbf){ NIGHT_BLUE_R, 0.85f, NIGHT_BLUE_B });
    }
    above = rgbf_mixed(rgbf_hue((Rgbf){ 0.45f, 0.7f, 1.9f }), above, grade.colour);
    LookLight light = { .to_light = shade.to_light, .to_sun = sky->sun_dir, .day = grade.colour };
    light.direct = rgbf_scaled(is_sun ? from : moonlight, DIRECT_PART * level * direct);
    light.sky = rgbf_scaled(above, SKY_PART * level * (1.6f - 0.6f * direct));
    light.shaded = clampf(direct * 1.5f, 0, 1);
    if (is_sun) { /* a low sun throws the longest shadows: they go only with its last minutes */
        const float last = clampf(sky->sun_dir.z / LAST_SUN_Z, 0, 1);
        light.shaded = fmaxf(light.shaded, LOW_SHADED * last * sky_light_open_part(sky));
    }
    light.least =
        night == NIGHT_READABLE ? READABLE_LEAST * clampf(-sky->sun_dir.z / 0.10f, 0, 1) : 0;
    const float low = clampf(1 - fabsf(sky->sun_dir.z) / 0.30f, 0, 1); /* dawn and dusk */
    const Rgbf ember = { 2.6f, 0.80f, 0.22f };
    light.glow = rgbf_scaled(ember, GLOW_LEVEL * low * level * grade.colour);
    const float blue = level * clampf(sky->sun_dir.z / DAY_SUN_Z, 0, 1);
    light.horizon = rgbf_mixed(rgbf_scaled(above, AIR_LEVEL * level), DAY_HORIZON, blue);
    light.zenith = rgbf_mixed(rgbf_scaled(above, ZENITH_LEVEL * level), DAY_ZENITH, blue);
    const float moon = MOON_LEVEL * sqrtf(clampf(sky->moon_lux / FULL_MOON_LUX, 0, 1));
    light.of_noon = clampf(level_of_hour(sky->sun_dir.z) + moon, LEAST_LEVEL, 1);
    cover_with_clouds(&light, sky_light_open_part(sky));
    set_stage(&light, sky->sun_dir.z, is_sun ? light.shaded : 0);
    set_grade(&light, sky->sun_dir.z, is_sun ? light.shaded : 0);
    return light;
}

LookLight look_light_at_noon(void) {
    const SkyLight sky = sky_light_from(NOON_SUN, (Vec3){ 0, 0, -1 }, 0);
    const Eye eye = eye_used_to(&sky);
    return look_light(&sky, &eye, NIGHT_DARK);
}

/* `sunny` is how much of the light by day comes straight from the sun. Without it nothing throws a
 * shadow, so all counts as lit: grey under clouds, dim and blue after sunset. */
static void set_stage(LookLight *light, float sun_z, float sunny) {
    const Rgbf lit = by_height(LIT_HIGH, LIT_HALF, LIT_LOW, sun_z);
    const Rgbf shade = by_height(SHADE_HIGH, SHADE_HALF, SHADE_LOW, sun_z);
    const Rgbf sunless = rgbf_mixed(LIT_DUSK, LIT_GREY, clampf(sun_z / 0.30f, 0, 1));
    const float after_sunset = fminf(level_of_hour(sun_z) / SUN_GONE_LEVEL, 1);
    const Rgbf by_day = rgbf_scaled(rgbf_mixed(sunless, lit, sunny), after_sunset);
    light->lit = rgbf_mixed(LIT_NIGHT, by_day, light->day);
    light->shade = rgbf_mixed(SHADE_NIGHT, rgbf_scaled(shade, after_sunset), light->day);
    light->lamps =
        clampf((LAMPS_OUT_SUN_Z - sun_z) / (LAMPS_OUT_SUN_Z - LAMPS_ALL_SUN_Z), 0, 1);
}

static float level_of_hour(float sun_z) {
    int32_t i = 1;
    while (i < HOUR_COUNT - 1 && HOURS[i].sun_z < sun_z) {
        i++;
    }
    const HourRow *low = &HOURS[i - 1], *high = &HOURS[i];
    const float part = clampf((sun_z - low->sun_z) / (high->sun_z - low->sun_z), 0, 1);
    return lerpf(low->level, high->level, part);
}

static void set_grade(LookLight *light, float sun_z, float sunny) {
    const float high = clampf((sun_z - 0.18f) / 0.50f, 0, 1);
    const Grade sunless = grade_mixed(GRADE_DUSK, GRADE_GREY, clampf(sun_z / 0.30f, 0, 1));
    const Grade by_day = grade_mixed(sunless, grade_mixed(GRADE_LOW, GRADE_HIGH, high), sunny);
    const Grade now = grade_mixed(GRADE_NIGHT, by_day, light->day);
    light->dims = rgbf_hue(now.dims);
    light->brights = rgbf_hue(now.brights);
    light->colourful = now.colourful;
}

static Grade grade_mixed(Grade a, Grade b, float share_of_b) {
    return (Grade){ rgbf_mixed(a.dims, b.dims, share_of_b),
                    rgbf_mixed(a.brights, b.brights, share_of_b),
                    lerpf(a.colourful, b.colourful, share_of_b) };
}

/* `sun_z` is the sine of its height; each of the three holds for a while */
static Rgbf by_height(Rgbf high, Rgbf half, Rgbf low, float sun_z) {
    const Rgbf upper = rgbf_mixed(half, high, clampf((sun_z - 0.78f) / 0.14f, 0, 1));
    return rgbf_mixed(low, upper, clampf((sun_z - 0.18f) / 0.37f, 0, 1));
}

/* No shapes, only the grey that they make of a sky, a little darker overhead. */
static void cover_with_clouds(LookLight *light, float open) {
    const float bright =
        CLOUD_LEVEL * (rgbf_luminance(light->horizon) + rgbf_luminance(light->zenith)) / 2;
    const Rgbf grey = { 0.94f, 1.00f, 1.10f };
    light->horizon = rgbf_mixed(rgbf_scaled(grey, 1.25f * bright), light->horizon, open);
    light->zenith = rgbf_mixed(rgbf_scaled(grey, 0.75f * bright), light->zenith, open);
    light->glow = rgbf_scaled(light->glow, open);
}

static Rgbf towards_white(Rgbf hue, float kept) {
    return (Rgbf){ lerpf(1, hue.r, kept), lerpf(1, hue.g, kept), lerpf(1, hue.b, kept) };
}
