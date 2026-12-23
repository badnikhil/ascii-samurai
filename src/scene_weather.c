/* scene weather: a meadow with a hill, posts and a wall, under the weather of the seed. The keys
 * hold a regime, or set the clock to shortly before the next rain that comes out of an open sky. */
#include "grass_sow.h"
#include "scene_list.h"
#include "view.h"

#define HILL_HEIGHT_M 2.5f
#define HILL_RADIUS_M 9.0f
#define START_X_M 48.0f
#define START_Y_M 64.0f
#define BEFORE_FRONT_S (75 * 60.0) /* it begins to show an hour before the rain */
/* the clouds can be seen closing by day and after two hours of open sky */
#define FIRST_FRONT_HOUR 9
#define LAST_FRONT_HOUR 17
#define OPEN_HOURS 3
#define FRONT_SEARCH_HOURS (CLOCK_DAYS_PER_YEAR * CLOCK_HOURS_PER_DAY)

static const Vec2 HILL_CENTRE_M = { 64.0f, 64.0f };
static const Vec2 POSTS_M[] = { { 2, 2 }, { -4, 1 }, { 5, -2 } }; /* from the start */

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);
static void hold_next(Sim *sim, int32_t direction);
static void go_before_next_rain(Sim *sim);

enum { KEY_WORSE, KEY_BETTER, KEY_FRONT, KEY_LET_GO };

const SceneDef scene_weather = {
    .name = "weather",
    .summary = "the weather in figures over a meadow; best with F1 off and T for faster time",
    .setup = setup,
    .places = { { "start", { START_X_M, START_Y_M } },
                { "tall grass", { 42, 71 } },
                { "hill top", { 64, 64 } } },
    .on_key = on_key,
    .key_names = { "worse weather", "better", "just before a rain", "let it change by itself" },
    .debug_layers = DEBUG_LAYER_WEATHER,
};

static void setup(Sim *sim) {
    terrain_add_hill(&sim->terrain, HILL_CENTRE_M, HILL_HEIGHT_M, HILL_RADIUS_M);
    grass_sow(&sim->grass, &sim->terrain);
    for (size_t i = 0; i < sizeof POSTS_M / sizeof POSTS_M[0]; i++) {
        const Vec3 foot = { START_X_M + POSTS_M[i].x, START_Y_M + POSTS_M[i].y, 0 };
        const Shape post = shape_post(foot, 0.12f, 2);
        colliders_add_prop(&sim->colliders, &post, &SURFACE_WOOD);
    }
    sim_set_calendar(sim, CLOCK_START_DAY_OF_YEAR, 10 * CLOCK_HOUR_S);
}

static void on_key(Sim *sim, int32_t key) {
    switch (key) {
    case KEY_WORSE: hold_next(sim, 1); break;
    case KEY_BETTER: hold_next(sim, -1); break;
    case KEY_FRONT: go_before_next_rain(sim); break;
    case KEY_LET_GO: atmosphere_release(&sim->atmosphere); break;
    }
}

static void hold_next(Sim *sim, int32_t direction) {
    const int32_t next = (int32_t)sim_atmosphere(sim)->regime + direction;
    if (next >= 0 && next < REGIME_COUNT) {
        atmosphere_hold(&sim->atmosphere, (Regime)next);
    }
}

/* A look ahead with a copy of the air, hour by hour. Without such a rain within a year the clock
 * stays. */
static void go_before_next_rain(Sim *sim) {
    atmosphere_release(&sim->atmosphere);
    Atmosphere look = sim->atmosphere;
    const int32_t now = (int32_t)(clock_calendar_day(&sim->clock) * CLOCK_HOURS_PER_DAY);
    int32_t open_hours = 0;
    for (int32_t hour = now + 1; hour < now + FRONT_SEARCH_HOURS; hour++) {
        atmosphere_step(&look, (hour + 0.5) / CLOCK_HOURS_PER_DAY, 0);
        const int32_t hour_of_day = hour % CLOCK_HOURS_PER_DAY;
        const bool by_day = hour_of_day >= FIRST_FRONT_HOUR && hour_of_day <= LAST_FRONT_HOUR;
        if (look.regime >= REGIME_DRIZZLE && open_hours >= OPEN_HOURS && by_day) {
            const int32_t days = hour / CLOCK_HOURS_PER_DAY - now / CLOCK_HOURS_PER_DAY;
            sim_set_calendar(sim, sim->clock.day_of_year + days,
                             hour_of_day * CLOCK_HOUR_S - BEFORE_FRONT_S);
            return;
        }
        open_hours = look.regime <= REGIME_FAIR ? open_hours + 1 : 0;
    }
}
