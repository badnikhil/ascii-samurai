#include "sky_draw.h"

#include <math.h>

#include "celestial.h"
#include "moon.h"
#include "sky_dome.h"

#define BODY_SCALE 0.92f /* of the stars' distance from the middle of the horizon */
#define SAMPLES 4        /* each way in a cell, to find how much of it the disc fills */

/* A low sun is weak enough to keep its colour in the bright air round it. */
#define SUN_LOW 0.5f
#define SUN_FULL_LUX 108000.0f /* at noon in June */

/* Luminances in cd/m2, to compare with the sky's own light, which lies in front of the moon by day.
 * The sunlit moon has 2500 (Wikipedia, "Orders of magnitude (luminance)"). At new moon a full
 * earth, 13 times larger there and 3 to 4 times whiter than the moon is here, gives it 15 lux. */
#define MOON_LUMINANCE 2500.0f
#define EARTHSHINE_LUMINANCE 0.5f
#define EARTHSHINE_SHOWN 0.3f /* linear, on the thinnest moon of a dark night */
/* Nobody sees the moon within a day of new: its lit part, 0..1, one day and 1.3 days after. */
#define MOON_FIRST_SEEN 0.0115f
#define MOON_WELL_SEEN 0.02f
#define MOON_SEA_ALBEDO 0.5f /* its dark plains, of the bright lands round them */
static const Rgbf MOON = { 1, 0.92f, 0.76f };
static const Rgbf EARTHSHINE = { 0.35f, 0.45f, 0.65f };

/* The sky's own glyphs stand out by day and are gone before one could be taken for a star. */
#define GRAIN_BY_DAY 0.9f
#define GRAIN_FULL_LUX 400.0f
#define GRAIN_NONE_LUX 5.0f

typedef struct {       /* one cell of a disc */
    float inside, lit; /* 0..1, the parts of the cell in the disc, and in its sunlit side */
} DiscCell;

static void draw_air(const SkyLight *light, SkyFrame sky, const ViewFrame *frame, SkyAir *air);
static Vec2 disc_corner(ScreenPos middle);
static void draw_sun(const SkyLight *light, SkyAir *air);
static float disc_seen(const SkyLight *light);
static void draw_moon(const SkyLight *light, Vec2 lit_toward, SkyAir *out);
static DiscCell disc_cell(int32_t index, Vec2 lit_toward, float phase_rad);
static float moon_albedo(int32_t index);
static Rgbf washed_out(Rgbf hue);
static Rgbf rgbf_times(Rgbf a, Rgbf b);
static Rgbf *patch_cell(SkyAir *air, int32_t patch, int32_t index);

void sky_draw_side(const SkyLight *light, const ViewFrame *frame, ViewOut *out) {
    const SkyFrame sky = sky_frame_of(frame);
    const ScreenPos sun = sky_body_at(sky, light->sun_dir);
    const ScreenPos moon = sky_body_at(sky, light->moon_dir);
    const Vec2 toward_sun = { sun.col - moon.col, (sun.row - moon.row) * CELL_ASPECT };
    draw_air(light, sky, frame, &out->air);
    out->air.patch_at[SKY_PATCH_SUN] = disc_corner(sun);
    out->air.patch_at[SKY_PATCH_MOON] = disc_corner(moon);
    draw_sun(light, &out->air);
    draw_moon(light, vec2_norm(toward_sun), &out->air);
}

ScreenPos sky_body_at(SkyFrame sky, Vec3 toward) {
    sky.cols_per_unit *= BODY_SCALE;
    return sky_project(sky, (Vec3){ toward.x, fabsf(toward.y), toward.z }, 0);
}

static void draw_air(const SkyLight *light, SkyFrame sky, const ViewFrame *frame, SkyAir *air) {
    const SkyDome dome = sky_dome_of(light, sky_direction_at(sky, sky_body_at(sky, light->sun_dir)),
                                     sky_direction_at(sky, sky_body_at(sky, light->moon_dir)));
    const float cols = (float)(frame->cols - 1) / (SKY_AIR_COLS - 1);
    const float rows = sky.row / (SKY_AIR_ROWS - 1);
    for (int32_t row = 0; row < SKY_AIR_ROWS; row++) {
        float r[SKY_AIR_COLS], g[SKY_AIR_COLS], b[SKY_AIR_COLS];
        for (int32_t col = 0; col < SKY_AIR_COLS; col++) {
            const ScreenPos at = { (float)col * cols, (float)row * rows, 0 };
            const Rgbf light_there = sky_dome_light(&dome, sky_direction_at(sky, at));
            r[col] = light_there.r;
            g[col] = light_there.g;
            b[col] = light_there.b;
        }
        for (int32_t col = 0; col < SKY_AIR_COLS; col++) {
            air->light[row][col] = (Rgbf){ r[col], g[col], b[col] };
        }
    }
    air->horizon = sky.row / (float)(frame->rows - 1);
    const float day = logf(light->sky_lux / GRAIN_NONE_LUX) / logf(GRAIN_FULL_LUX / GRAIN_NONE_LUX);
    air->grain = GRAIN_BY_DAY * clampf(day, 0, 1);
}

/* the disc fills its patch */
static Vec2 disc_corner(ScreenPos middle) {
    return (Vec2){ middle.col * SKY_PATCH_SCALE - SKY_PATCH_COLS / 2.0f,
                   middle.row * SKY_PATCH_SCALE - SKY_PATCH_ROWS / 2.0f };
}

static void draw_sun(const SkyLight *light, SkyAir *air) {
    const float strength =
        disc_seen(light) * lerpf(SUN_LOW, 1, clampf(light->sun_lux / SUN_FULL_LUX, 0, 1));
    const Rgbf shown = rgbf_scaled(light->sun_rgb, strength / light->sun_rgb.r); /* red is most */
    for (int32_t i = 0; i < SKY_PATCH_COLS * SKY_PATCH_ROWS; i++) {
        const DiscCell cell = disc_cell(i, (Vec2){ 1, 0 }, 0);
        *patch_cell(air, SKY_PATCH_SUN, i) =
            cell.inside > 0 ? rgbf_scaled(shown, cell.inside) : SKY_PATCH_EMPTY;
    }
}

/* Clouds hide a disc sooner than they take its light: what still comes through is spread out. */
static float disc_seen(const SkyLight *light) {
    const float open = sky_light_open_part(light);
    return open * open;
}

static void draw_moon(const SkyLight *light, Vec2 lit_toward, SkyAir *out) {
    const float sky_luminance = light->sky_lux / PI_F;
    const float full = moon_illuminated_fraction(light->moon_phase_rad), dark = 1 - full;
    const float found = disc_seen(light) *
                        clampf((full - MOON_FIRST_SEEN) / (MOON_WELL_SEEN - MOON_FIRST_SEEN), 0, 1);
    const float altitude_rad = celestial_altitude_rad(light->moon_dir);
    const Rgbf hue = washed_out(sky_light_hue_from(altitude_rad));
    const float seen = MOON_LUMINANCE / (MOON_LUMINANCE + sky_luminance);
    const Rgbf sunlit = rgbf_scaled(rgbf_times(MOON, hue), found * seen);

    /* The earth over the moon is as full as the moon is thin, and dims faster than its lit part. So
     * faint a light does not get through the long way low down. */
    const float earth = dark * dark * dark * sky_light_through_air(altitude_rad);
    const float earth_seen =
        EARTHSHINE_LUMINANCE * earth / (EARTHSHINE_LUMINANCE * earth + sky_luminance);
    const Rgbf earthlit = rgbf_scaled(EARTHSHINE, EARTHSHINE_SHOWN * found * earth * earth_seen);
    for (int32_t i = 0; i < SKY_PATCH_COLS * SKY_PATCH_ROWS; i++) {
        const DiscCell cell = disc_cell(i, lit_toward, light->moon_phase_rad);
        const Rgbf mix =
            rgbf_add(rgbf_scaled(sunlit, cell.lit), rgbf_scaled(earthlit, cell.inside - cell.lit));
        *patch_cell(out, SKY_PATCH_MOON, i) =
            cell.inside > 0 ? rgbf_scaled(mix, moon_albedo(i)) : SKY_PATCH_EMPTY;
    }
}

/* A cell that the edge runs through is dimmer: so the rim is round, and a thin moon a line with few
 * gaps. Counts sample points. The line between day and night on the disc is half an
 * ellipse: with u towards the sun and v across it, 1 on the rim, a point is lit when u >
 * -cos(phase) sqrt(1 - v^2). */
static DiscCell disc_cell(int32_t index, Vec2 lit_toward, float phase_rad) {
    const float radius_cols = SKY_PATCH_COLS / 2.0f, radius_rows = SKY_PATCH_ROWS / 2.0f;
    const float left = (float)(index % SKY_PATCH_COLS), top = (float)(index / SKY_PATCH_COLS);
    const float line = -cosf(phase_rad);
    int32_t inside = 0, lit = 0;
    for (int32_t i = 0; i < SAMPLES * SAMPLES; i++) {
        const float x = (left + ((float)(i % SAMPLES) + 0.5f) / SAMPLES) / radius_cols - 1;
        const float y = (top + ((float)(i / SAMPLES) + 0.5f) / SAMPLES) / radius_rows - 1;
        if (x * x + y * y > 1) {
            continue;
        }
        const float u = x * lit_toward.x + y * lit_toward.y;
        const float v = x * lit_toward.y - y * lit_toward.x;
        inside++;
        lit += u > line * sqrtf(fmaxf(1 - v * v, 0));
    }
    const float all = SAMPLES * SAMPLES;
    return (DiscCell){ (float)inside / all, (float)lit / all };
}

/* The seas of the moon as round patches, x to the right and y down, 1 on the rim; mirrored left to
 * right like all of the southern sky. */
static float moon_albedo(int32_t index) {
    static const struct {
        float x, y, radius;
    } SEAS[] = {
        { 0.32f, -0.42f, 0.32f },  { 0.62f, 0.02f, 0.26f },  { -0.14f, -0.36f, 0.20f },
        { -0.44f, -0.12f, 0.24f }, { -0.62f, 0.16f, 0.14f }, { 0.36f, 0.42f, 0.18f },
    };
    const float x = ((float)(index % SKY_PATCH_COLS) + 0.5f) / (SKY_PATCH_COLS / 2.0f) - 1;
    const float y = ((float)(index / SKY_PATCH_COLS) + 0.5f) / (SKY_PATCH_ROWS / 2.0f) - 1;
    for (size_t i = 0; i < sizeof SEAS / sizeof SEAS[0]; i++) {
        const float dx = x - SEAS[i].x, dy = y - SEAS[i].y;
        if (dx * dx + dy * dy < SEAS[i].radius * SEAS[i].radius) {
            return MOON_SEA_ALBEDO;
        }
    }
    return 1;
}

/* a light of this hue so bright that half of its colour is lost; the strongest channel is 1 */
static Rgbf washed_out(Rgbf hue) {
    const float most = fmaxf(hue.r, fmaxf(hue.g, hue.b));
    return (Rgbf){ sqrtf(hue.r / most), sqrtf(hue.g / most), sqrtf(hue.b / most) };
}

static Rgbf rgbf_times(Rgbf a, Rgbf b) {
    return (Rgbf){ a.r * b.r, a.g * b.g, a.b * b.b };
}

static Rgbf *patch_cell(SkyAir *air, int32_t patch, int32_t index) {
    return &air->patches[index / SKY_PATCH_COLS][patch * SKY_PATCH_COLS + index % SKY_PATCH_COLS];
}
