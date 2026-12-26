#include "scene_panel.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "celestial.h"
#include "moon.h"

#define PLACE_1_F_KEY 5 /* ACT_DEBUG_PLACE_1 is on F5 */
#define KEY_GAP "   "
#define TOP_LINE_CHARS 160
#define COMPASS_POINTS 8

static const char DEBUG_KEYS_TEXT[] =
    "P pause   . one step   , slow motion   [ ] hour   - = day   T time x1 / x60 / x600   R rain";

/* the legend of the map, at the right edge */
#define LEGEND_COLS 22
#define LEGEND_ROW 2
#define LEGEND_TEXT_COL 6 /* after the colour or the number */
static const Rgb LEGEND_TEXT = { 235, 228, 208 };
static const Rgb PLACE_NUMBER = { 255, 255, 255 };
static const Biome LEGEND[] = { BIOME_MEADOW, BIOME_FOREST, BIOME_BAMBOO, BIOME_WETLAND,
                                BIOME_BEACH,  BIOME_ROCK,   BIOME_RIVER,  BIOME_BROOK,
                                BIOME_POND,   BIOME_PATH,   BIOME_VILLAGE };
enum { LEGEND_BIOMES = sizeof LEGEND / sizeof LEGEND[0] };

static const char *heading_name(Vec2 toward);
static const char *weather_name(const Atmosphere *air, Regime regime);
static void put_top_line(Grid *hud, const char *line);
static float height_deg(Vec3 direction);
static void number_text(Grid *hud, CellPos at, int32_t place);

void scene_panel_info(const Scene *s, HudInfo *info) {
    const Sim *sim = &s->sim;
    const SimClock *clock = sim_clock(sim);
    const SkyLight *sky = sim_sky(sim);
    const HeroMotion hero = sim_hero_motion(sim);
    info->scene_name = s->def->name;
    info->view_name = view_of(s->view)->name;
    info->cols_per_m = s->camera.cells_per_metre;
    info->hero_x_m = hero.pos.x;
    info->hero_y_m = hero.pos.y;
    info->hero_mps = hypotf(hero.vel.x, hero.vel.y);
    info->sword_move = hero_sword_move(&sim->sword, sim->sword.move)->name;
    info->best_tip_mps = sim->sword.best_tip_mps;
    info->step = sim_step_count(sim);
    info->seed = sim_seed(sim);
    info->sim_time_s = (float)sim_time_s(sim);
    info->entities = sim->world.nents;
    info->time = clock_time_of_day(clock);
    info->day_of_year = clock->day_of_year;
    info->time_scale = clock->time_scale;
    info->sun_lux = sky->sun_lux * fmaxf(sky->sun_dir.z, 0);
    info->sky_lux = sky->sky_lux;
    info->moon_lux = sky->moon_lux * fmaxf(sky->moon_dir.z, 0);
    info->sun_height_deg = height_deg(sky->sun_dir);
    info->moon_height_deg = height_deg(sky->moon_dir);
    info->moon_lit = moon_illuminated_fraction(moon_phase_angle_rad(clock_calendar_day(clock)));
}

/* "F5 start   F6 hill top   1 throw a stone"; what does not fit is cut off */
void scene_panel_keys(const SceneDef *def, HudInfo *info) {
    snprintf(info->key_lines[0], HUD_KEY_LINE_CHARS, "%s", DEBUG_KEYS_TEXT);
    char *line = info->key_lines[1];
    int32_t used = snprintf(line, HUD_KEY_LINE_CHARS, "F%d %s", PLACE_1_F_KEY, def->places[0].name);
    for (int32_t i = 1; i < SCENE_PLACES && used < HUD_KEY_LINE_CHARS; i++) {
        if (def->places[i].name) {
            used += snprintf(line + used, (size_t)(HUD_KEY_LINE_CHARS - used), KEY_GAP "F%d %s",
                             PLACE_1_F_KEY + i, def->places[i].name);
        }
    }
    for (int32_t i = 0; i < SCENE_KEYS && used < HUD_KEY_LINE_CHARS; i++) {
        if (def->key_names[i]) {
            used += snprintf(line + used, (size_t)(HUD_KEY_LINE_CHARS - used), KEY_GAP "%d %s",
                             1 + i, def->key_names[i]);
        }
    }
}

void scene_panel_wind_line(const Scene *s, Grid *hud) {
    const WindField *wind = &s->sim.wind;
    const Vec3 hero = s->sim.world.ents[s->marker].pos;
    float here_mps = vec2_len(wind_at_ref(wind, hero.x, hero.y));
    float at_2_m = wind_height_factor(2, WIND_ROUGHNESS_SHORT_GRASS_M);
    float at_half_m = wind_height_factor(0.5f, WIND_ROUGHNESS_SHORT_GRASS_M);
    char line[TOP_LINE_CHARS];
    snprintf(line, sizeof line,
             "WIND %.1f m/s to the %s, %s   at her %.1f at 10 m, %.1f at 2 m, %.1f at 0.5 m   "
             "blue calm, green 6, red 12 m/s",
             (double)vec2_len(wind->mean_mps), heading_name(wind->mean_mps),
             wind->mean_is_held ? "held" : "changing", (double)here_mps,
             (double)(here_mps * at_2_m), (double)(here_mps * at_half_m));
    put_top_line(hud, line);
}

/* "18:20 fair -> rain in 0:35, T 24.1 C, dew point 19.0 C, clouds 5/8, ..." */
void scene_panel_weather_line(const Scene *s, Grid *hud) {
    const Atmosphere *air = sim_atmosphere(&s->sim);
    const ClockTime time = clock_time_of_day(sim_clock(&s->sim));
    const int32_t minutes = (int32_t)(air->next_in_s / 60);
    const Vec2 upwind = vec2_scale(air->wind_mean_mps, -1);
    char coming[TOP_LINE_CHARS / 4] = "held";
    if (!air->is_held) {
        snprintf(coming, sizeof coming, "-> %s in %d:%02d", weather_name(air, air->next),
                 minutes / 60, minutes % 60);
    }
    char line[TOP_LINE_CHARS];
    snprintf(line, sizeof line,
             "%02d:%02d day %d  %s %s, T %.1f C, dew point %.1f C, clouds %d/8, rain %.1f mm/h, "
             "wind %.1f m/s from %s, sight %.0f km",
             time.hour, time.minute, sim_clock(&s->sim)->day_of_year,
             weather_name(air, air->regime), coming, (double)air->temp_c, (double)air->dew_point_c,
             (int32_t)lroundf(air->cloud_cover * 8), (double)air->rain_rate_mm_h,
             (double)vec2_len(air->wind_mean_mps), heading_name(upwind),
             (double)(air->visibility_m / 1000));
    put_top_line(hud, line);
}

static const char *heading_name(Vec2 toward) {
    static const char *const NAMES[COMPASS_POINTS] = { "E", "NE", "N", "NW", "W", "SW", "S", "SE" };
    const float eighths = atan2f(toward.y, toward.x) / (TAU_F / COMPASS_POINTS);
    return NAMES[floor_to_i32(eighths + 0.5f) & (COMPASS_POINTS - 1)];
}

static const char *weather_name(const Atmosphere *air, Regime regime) {
    if (regime < REGIME_DRIZZLE || air->temp_c >= ATMOSPHERE_SLEET_BELOW_C) {
        return REGIME_AIR[regime].name;
    }
    return air->temp_c < ATMOSPHERE_SNOW_BELOW_C ? "snow" : "sleet";
}

static void put_top_line(Grid *hud, const char *line) {
    const int32_t col = (hud->cols - (int32_t)strlen(line)) / 2;
    grid_text(hud, (CellPos){ col, 0 }, line, HUD_GOOD);
}

void scene_panel_map(const Scene *s, const ViewOut *out, Grid *hud) {
    const Biomes *biomes = &s->sim.biomes;
    if (!biomes->biome) {
        return;
    }
    const HudBox box = { hud->cols - LEGEND_COLS - 1, LEGEND_ROW, LEGEND_COLS,
                         LEGEND_BIOMES + PLACE_COUNT + 3 };
    hud_panel(hud, box, "map");
    int32_t row = box.row + 1;
    for (int32_t i = 0; i < LEGEND_BIOMES; i++, row++) {
        const Cell colour = cell_glyph(GLYPH_BLOCK_8, ground_map_colour(LEGEND[i]));
        grid_put(hud, (CellPos){ box.col + 2, row }, colour);
        grid_put(hud, (CellPos){ box.col + 3, row }, colour);
        grid_text(hud, (CellPos){ box.col + LEGEND_TEXT_COL, row }, BIOME_NAMES[LEGEND[i]],
                  LEGEND_TEXT);
    }
    row++;
    for (int32_t i = 0; i < PLACE_COUNT; i++, row++) {
        const Vec2 at = scene_map_point(s, out, biomes->places[i].at_m);
        number_text(
            hud,
            (CellPos){ (int32_t)(at.x * (float)hud->cols), (int32_t)(at.y * (float)hud->rows) }, i);
        number_text(hud, (CellPos){ box.col + 3, row }, i);
        grid_text(hud, (CellPos){ box.col + LEGEND_TEXT_COL, row }, PLACE_NAMES[i], LEGEND_TEXT);
    }
}

static void number_text(Grid *hud, CellPos at, int32_t place) {
    const char text[] = { (char)('1' + place), '\0' };
    grid_text(hud, at, text, PLACE_NUMBER);
}

static float height_deg(Vec3 direction) {
    return celestial_altitude_rad(direction) / (float)CELESTIAL_RAD_PER_DEG;
}
