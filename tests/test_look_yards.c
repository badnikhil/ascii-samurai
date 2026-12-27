/* the ground of a village as the picture reads it: where its people walk and what stands there */
#include "check.h"

#include "look_yards.h"
#include "scene_list.h"
#include "sim.h"

#define WALKED_FROM 160 /* of LookYard.walked: plainly a way */

typedef struct {
    Sim sim;
    LookYards yards;
} Place;

static bool place_setup(Place *p);
static void place_teardown(Place *p);

FIXTURE(Place, place_setup, place_teardown)

TEST_F(Place, ways_from_the_doors_to_the_well_are_trodden_and_the_meadow_is_not) {
    const VillageWays *ways = &fixture->sim.ways;
    const Village *village = &fixture->sim.village;
    const VillageSpot *well = &ways->spot[village_spot_of(ways, SPOT_WELL, -1, 0)];
    int32_t homes = 0;
    for (int32_t i = 0; i < ways->spot_count; i++) {
        if (ways->spot[i].kind != SPOT_HOME) {
            continue;
        }
        homes++;
        const int32_t node = ways->spot[i].node, next = ways->next[node][well->node];
        REQUIRE(next != WAYS_NOWHERE);
        const Vec2 on_the_way = vec2_lerp(ways->node[node], ways->node[next], 0.5f);
        CHECK(look_yard_at(&fixture->yards, on_the_way).walked > WALKED_FROM);
        CHECK(look_yard_at(&fixture->yards, ways->spot[i].at_m).swept > WALKED_FROM);
    }
    CHECK(homes >= VILLAGE_HOUSES_MIN);
    CHECK(look_yard_at(&fixture->yards, village->well.at_m).damp > 200);
    const Vec2 corner = vec2_add(fixture->yards.low_m, (Vec2){ 1, 1 });
    const LookYard wild = look_yard_at(&fixture->yards, corner);
    CHECK_INT(wild.walked, 128);
    CHECK_INT(wild.damp, 0);
    CHECK_INT(wild.swept, 128);
}

TEST_F(Place, yards_are_worked_out_once_and_go_with_their_village) {
    const uint32_t made = fixture->yards.made;
    look_yards_collect(&fixture->yards, &fixture->sim.village, &fixture->sim.ways);
    CHECK_INT(fixture->yards.made, made);
    const Village none = { 0 };
    look_yards_collect(&fixture->yards, &none, &fixture->sim.ways);
    CHECK(!fixture->yards.cells);
    CHECK_INT(look_yard_at(&fixture->yards, (Vec2){ 5, 5 }).walked, 128);
}

static bool place_setup(Place *p) {
    const SimConfig config = { .seed = 7, .ground = SIM_GROUND_ISLAND };
    if (!sim_init(&p->sim, &config)) {
        return false;
    }
    scene_find("island")->setup(&p->sim);
    p->yards = (LookYards){ 0 };
    look_yards_collect(&p->yards, &p->sim.village, &p->sim.ways);
    return p->yards.cells != NULL;
}

static void place_teardown(Place *p) {
    look_yards_free(&p->yards);
    sim_shutdown(&p->sim);
}
