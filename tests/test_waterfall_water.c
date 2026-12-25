#include <math.h>
#include <stdlib.h>

#include "check.h"

#include "look_scene.h"
#include "physics_constants.h"
#include "scene.h"
#include "waterfall_fixture.h"

static bool stands_out_near(const Valley *there, Vec2 off);
static float lane_speed_down(const FallFlow *flow, int32_t lane, int32_t moment);

/* v = sqrt(2 g h), for lanes that strike nothing on their way */
TEST(water_falls_as_fast_as_anything_falls) {
    const FallFlow *flow = &valley()->flow;
    const float high_m = valley()->fall.high_m;
    int32_t free_lanes = 0;
    for (int32_t lane = 0; lane < FALL_LANES; lane++) {
        const int32_t last = (int32_t)(flow->lands_s[lane] / FALL_MOMENT_S) - 1;
        const float down_m = -flow->way[lane][last].at.z;
        const float wanted = sqrtf(2 * GRAVITY_MPS2 * down_m);
        if (lane_speed_down(flow, lane, last) > 0.9f * wanted) {
            free_lanes++;
            CHECK_NEAR(lane_speed_down(flow, lane, last), wanted, 0.4);
        }
        CHECK_NEAR(flow->way[lane][FALL_MOMENTS - 1].at.z, -high_m, 1e-3);
    }
    CHECK(free_lanes > FALL_LANES / 3);
    CHECK(free_lanes < FALL_LANES); /* ledges stop the others */
    CHECK(flow->strike_count > 4);
}

TEST(all_of_the_stream_comes_down) {
    const FallFlow *flow = &valley()->flow;
    float sum = 0;
    for (int32_t lane = 0; lane < FALL_LANES; lane++) {
        sum += flow->share[lane];
        CHECK(flow->share[lane] >= 0);
        CHECK(flow->lands_s[lane] < 2.5f ||
              flow->share[lane] * FALL_LANES < 0.03f); /* the period of a sign in fall_water.glsl */
    }
    CHECK_NEAR(sum, 1, 1e-4);
    /* on level ground at a free edge v = sqrt(g d) / 0.715 */
    CHECK_NEAR(flow->lip_mps * flow->lip_deep_m * 0.715f * 2 * FALL_LIP_HALF_M,
               valley()->fall.flow_m3s, 0.01);
}

/* Columns that stand out of the stream part it: dry lanes behind them, tongues between. */
TEST(stones_at_the_edge_part_the_sheet) {
    const Valley *there = valley();
    const FallFlow *flow = &there->flow;
    int32_t tongues = 0, dry_rows = 0;
    bool was_wet = false;
    float least = INFINITY, most = -INFINITY;
    for (int32_t lane = 0; lane < FALL_LANES; lane++) {
        const Vec3 at = flow->way[lane][0].at;
        const Vec2 off = { at.x, at.y };
        const float edge_m = vec2_dot(off, there->fall.way);
        const bool is_wet = flow->share[lane] * FALL_LANES > 0.1f;
        tongues += is_wet && !was_wet;
        was_wet = is_wet;
        least = fminf(least, edge_m);
        most = fmaxf(most, edge_m);
        if (!is_wet && lane > 2 && lane < FALL_LANES - 3) {
            dry_rows++;
            CHECK(stands_out_near(there, off));
        }
    }
    CHECK(tongues >= 3);
    CHECK(dry_rows > 6 && dry_rows < FALL_LANES / 2);
    CHECK(most - least > 0.4f); /* and the edge is no straight line */
}

/* as much goes over as comes, at the depth that a broad crest asks for */
TEST(stream_stands_as_high_as_its_edge_makes_it) {
    const Valley *there = valley();
    CHECK(there->flow.level_m > 0.08f && there->flow.level_m < 0.3f);
    static FallFlow fuller;
    Waterfall fall = there->fall;
    fall.flow_m3s *= 2;
    fall_flow_make(&fuller, &fall, &there->rock);
    CHECK(fuller.level_m > there->flow.level_m + 0.03f);
}

TEST(rain_makes_it_fuller_up_to_a_limit) {
    Waterfall fall = valley()->fall;
    waterfall_follow_rain(&fall, 0);
    CHECK_NEAR(fall.fullness, 1, 0);
    waterfall_follow_rain(&fall, 10);
    const float after_a_shower = fall.fullness;
    waterfall_follow_rain(&fall, 60);
    CHECK(after_a_shower > 1.2f && fall.fullness > after_a_shower && fall.fullness < 3);
}

/* The pool lies 7 m under the stream at the lip: what it mirrors must not hang between the two. */
TEST(mirror_lies_in_the_pool_also_from_behind_the_water) {
    static LookScene look;
    Scene *scene = at_the_fall();
    REQUIRE(scene && look_scene_init(&look));
    const Waterfall *fall = &scene->sim.waterfall;
    static const Vec2 PLACES[] = { { -1.2f, 0.2f }, { 3, 0 }, { 6, -1 }, { -5.2f, 0 } };
    for (int32_t i = 0; i < 4; i++) {
        sim_place_hero(&scene->sim, waterfall_world(fall, PLACES[i]));
        const LookFrom from = {
            &scene->sim, &scene->orbit, &scene->eye, NIGHT_DARK, 1, 1.6f, NULL
        };
        look_scene_collect(&look, &from);
        CHECK(look.has_mirror);
        const float wanted_m = i < 3 ? fall->level_m : fall->lip.z + 0.25f;
        CHECK_NEAR(look.mirror_m, wanted_m, i < 3 ? 0.3 : 0.45); /* up there the stream is steep */
    }
    look_scene_shutdown(&look);
    scene_shutdown(scene);
}

/* what floats on the pool goes round in it or out over the sill, and through no shore */
TEST(foam_keeps_to_the_water) {
    static LookFall look;
    const Valley *there = valley();
    look_fall_collect(&look, &there->fall, &there->rock);
    REQUIRE(look.is_there);
    int32_t ashore = 0, still = 0;
    for (int32_t i = 0; i < POOL_WAYS * POOL_MOMENTS; i++) {
        const PoolMoment moment = look.pool[i];
        const Vec2 local = waterfall_local(&there->fall, (Vec2){ there->fall.lip.x + moment.at.x,
                                                                 there->fall.lip.y + moment.at.y });
        ashore += local.x < 6 && waterfall_in_pool(local) < -0.12f;
        still += vec2_len(moment.mps) < 0.01f;
    }
    CHECK(ashore < POOL_WAYS * POOL_MOMENTS / 100);
    CHECK(still < POOL_WAYS * POOL_MOMENTS / 20);
    look_fall_free(&look);
}

/* a column higher than the stream, between a metre behind the edge and the edge */
static bool stands_out_near(const Valley *there, Vec2 off) {
    for (float on_m = -0.7f; on_m < 1; on_m += 0.05f) {
        const Vec2 at = vec2_add(vec2_add((Vec2){ there->fall.lip.x, there->fall.lip.y }, off),
                                 vec2_scale(there->fall.way, on_m));
        const FallColumn *column = fall_rock_at(&there->rock, at);
        if (column && column->top_m > there->fall.lip.z + there->flow.level_m) {
            return true;
        }
    }
    return false;
}

static float lane_speed_down(const FallFlow *flow, int32_t lane, int32_t moment) {
    const float before = flow->way[lane][moment - 1].at.z, after = flow->way[lane][moment].at.z;
    return (before - after) / FALL_MOMENT_S;
}
