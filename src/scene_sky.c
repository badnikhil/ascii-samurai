/* scene sky: a clear evening on open ground with a ridge to the north, just before the first stars.
 * Best in the side view, which looks at the sky. */
#include "scene_list.h"

#define NEW_MOON_DAY 172
#define FULL_MOON_DAY 187
#define WINTER_NEW_MOON_DAY 349
#define DUSK_HOUR 19.8 /* sunset was at 19:15; the first star comes out about 19:55 */

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);

const SceneDef scene_sky = {
    .name = "sky",
    .summary = "dusk without a moon, then the stars; best with --view side",
    .setup = setup,
    .script = NULL,
    .places = { { "start", { 50, 64 } },
                { "behind the ridge", { 40, 90 } },
                { "hill top", { 68, 64 } },
                { "under the ridge", { 40, 64 } } },
    .on_key = on_key,
    .key_names = { "dusk", "midnight", "full moon", "winter" },
};

static void setup(Sim *sim) {
    terrain_add_hill(&sim->terrain, (Vec2){ 68, 64 }, 3, 5);
    terrain_add_hill(&sim->terrain, (Vec2){ 40, 80 }, 4, 5);
    sim_set_calendar(sim, NEW_MOON_DAY, DUSK_HOUR * CLOCK_HOUR_S);
}

static void on_key(Sim *sim, int32_t key) {
    static const struct {
        int32_t day;
        double hour;
    } NIGHTS[SCENE_KEYS] = { { NEW_MOON_DAY, DUSK_HOUR },
                             { NEW_MOON_DAY, 0 },
                             { FULL_MOON_DAY, 0 },
                             { WINTER_NEW_MOON_DAY, 0 } };
    sim_set_calendar(sim, NIGHTS[key].day, NIGHTS[key].hour * CLOCK_HOUR_S);
}
