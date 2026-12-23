/* The sweep of the blade against geometry that is known: what stands in it is hit once and at the
 * right height, what stands just outside never. A field of stems is the consumer that grass will
 * be. */
#include "check.h"

#include <string.h>

#include "cut.h"
#include "rng.h"
#include "rotation.h"

#define BLADE_M 0.71f
#define TURN_RAD (32 * PI_F / 180) /* the most in a step */
#define JUST_M 0.001f
#define FIELD_CELLS 16 /* a side */
#define STEMS_PER_CELL 40
#define STEM_COUNT (FIELD_CELLS * FIELD_CELLS * STEMS_PER_CELL)

typedef struct { /* standing in cell i / STEMS_PER_CELL, row by row */
    Vec3 foot[STEM_COUNT], top[STEM_COUNT];
} Field;

typedef struct {
    int32_t count;
    float height_m;
} Hits;

static BladeWay random_way(Rng *rng);
static BladeWay level_way(void);
static Vec3 on_sweep(const CutSweep *sweep, float share, float out);
static Hits hits_of(const BladeCut *cut, Vec3 foot, Vec3 top);
static void sow(Field *field, Rng *rng);
static bool crosses(const CutSweep *sweep, Vec3 foot);
static float side_of_blade(const CutSweep *sweep, Vec3 foot, float share);

TEST(sweeps_of_a_step_join_without_a_gap) {
    Rng rng;
    rng_seed(&rng, 1);
    for (int32_t i = 0; i < 200; i++) {
        const BladeWay way = random_way(&rng);
        BladeCut cut;
        cut_along(&cut, &way);
        CHECK_INT(cut.count, CUT_PIECES);
        CHECK(memcmp(&cut.sweep[0].from, &way.line[0], sizeof(BladeLine)) == 0);
        CHECK(memcmp(&cut.sweep[3].to, &way.line[CUT_PIECES], sizeof(BladeLine)) == 0);
        for (int32_t k = 0; k + 1 < CUT_PIECES; k++) {
            CHECK(memcmp(&cut.sweep[k].to, &cut.sweep[k + 1].from, sizeof(BladeLine)) == 0);
        }
    }
}

/* a blade that turns evenly by 32 degrees about its lower end: the tip goes along a circle */
TEST(sweeps_stay_within_2_mm_of_the_arc_of_the_tip) {
    const BladeWay way = level_way();
    BladeCut cut;
    cut_along(&cut, &way);
    float off_m = 0;
    for (int32_t i = 0; i < CUT_PIECES; i++) {
        for (int32_t k = 0; k <= 10; k++) {
            const float share = (float)k / 10;
            const Vec3 at = vec3_lerp(cut.sweep[i].from.tip, cut.sweep[i].to.tip, share);
            off_m = fmaxf(off_m, fabsf(vec3_len(vec3_sub(at, way.line[0].base)) - BLADE_M));
        }
    }
    CHECK(off_m > 0 && off_m < 0.002f);
}

TEST(stem_in_the_sweep_is_hit_once_and_where_the_steel_passed) {
    Rng rng;
    rng_seed(&rng, 2);
    for (int32_t i = 0; i < 20000; i++) {
        const BladeWay way = random_way(&rng);
        BladeCut cut;
        cut_along(&cut, &way);
        const CutSweep *sweep = &cut.sweep[rng_u32(&rng) % CUT_PIECES];
        const Vec3 at = on_sweep(sweep, rng_unit(&rng), rng_range(&rng, 0.01f, 0.99f));
        const Vec3 half = { rng_range(&rng, -0.1f, 0.1f), rng_range(&rng, -0.1f, 0.1f), 0.3f };
        const Hits hits = hits_of(&cut, vec3_sub(at, half), vec3_add(at, half));
        CHECK_INT(hits.count, 1);
        CHECK_NEAR(hits.height_m, 0.3, 0.001);
        /* too short by 2 mm, or beginning 2 mm above the steel */
        const Vec3 up = { 0, 0, 0.3f }, bit = { 0, 0, 0.002f };
        CHECK_INT(hits_of(&cut, vec3_sub(at, up), vec3_sub(at, bit)).count, 0);
        CHECK_INT(hits_of(&cut, vec3_add(at, bit), vec3_add(at, up)).count, 0);
    }
}

/* The stem stands on the line between two sweeps, to the last digit: one of them has it. */
TEST(stem_on_the_edge_between_two_sweeps_is_hit_once) {
    Rng rng;
    rng_seed(&rng, 3);
    for (int32_t i = 0; i < 20000; i++) {
        const BladeWay way = random_way(&rng);
        BladeCut cut;
        cut_along(&cut, &way);
        const CutSweep *sweep = &cut.sweep[rng_u32(&rng) % (CUT_PIECES - 1)];
        const Vec3 at = on_sweep(sweep, 1, rng_range(&rng, 0.01f, 0.99f));
        const Vec3 half = { 0, 0, 0.3f };
        CHECK_INT(hits_of(&cut, vec3_sub(at, half), vec3_add(at, half)).count, 1);
    }
}

TEST(stem_just_outside_the_sweep_is_never_hit) {
    const BladeWay way = level_way(); /* 1 m up, from east towards north */
    BladeCut cut;
    cut_along(&cut, &way);
    for (int32_t i = 0; i <= 100; i++) {
        const float turn = TURN_RAD * (float)i / 100, out_m = BLADE_M * (float)i / 100;
        const Vec3 past = { (BLADE_M + JUST_M) * cosf(turn), (BLADE_M + JUST_M) * sinf(turn), 0 };
        const Vec3 before = { out_m, -JUST_M, 0 };
        const Vec3 behind = { out_m * cosf(TURN_RAD) - JUST_M * sinf(TURN_RAD),
                              out_m * sinf(TURN_RAD) + JUST_M * cosf(TURN_RAD), 0 };
        const Vec3 outside[] = { past, before, behind };
        for (int32_t k = 0; k < 3; k++) {
            const Vec3 top = { outside[k].x, outside[k].y, 2 };
            CHECK_INT(hits_of(&cut, outside[k], top).count, 0);
        }
        const float in_m = 0.05f + 0.9f * out_m;
        const Vec3 in = { in_m * cosf(TURN_RAD / 2), in_m * sinf(TURN_RAD / 2), 0 };
        const Vec3 below = { in.x, in.y, 1 - JUST_M }, above = { in.x, in.y, 1 + JUST_M };
        CHECK_INT(hits_of(&cut, in, below).count, 0);
        CHECK_INT(hits_of(&cut, above, vec3_add(above, (Vec3){ 0, 0, 1 })).count, 0);
        CHECK_INT(hits_of(&cut, in, above).count, 1);
    }
}

/* Its base goes east as its tip goes west, so the stem at the turning point has the blade on it
 * twice: what is hit in the second half only counts too. */
TEST(blade_that_comes_back_over_a_stem_hits_it) {
    const CutSweep sweep = { .from = { { 0, 0, 1 }, { 1, 0.1f, 1 } },
                             .to = { { 1, -0.4f, 1 }, { 0, 0.3f, 1 } },
                             .min = { 0, -0.4f, 1 },
                             .max = { 1, 0.3f, 1 } };
    Rng rng;
    rng_seed(&rng, 4);
    int32_t back = 0, differ = 0;
    for (int32_t i = 0; i < 20000; i++) {
        const Vec3 foot = { rng_unit(&rng), rng_range(&rng, -0.4f, 0.3f), 0 };
        const Vec3 top = { foot.x, foot.y, 2 };
        const bool is_hit = cut_sweep_hit_segment(&sweep, foot, top).is_hit;
        differ += is_hit != crosses(&sweep, foot);
        const float before = side_of_blade(&sweep, foot, 0);
        back += is_hit && before * side_of_blade(&sweep, foot, 1) > 0;
    }
    CHECK(differ < 20); /* the search by steps is not exact at the rim */
    CHECK(back > 100);
}

/* the consumer: only the cells under each sweep are looked into, and it finds what a search of
 * the whole field finds, each stem once */
TEST(field_of_stems_is_cut_where_the_steel_passed) {
    static Field field;
    Rng rng;
    rng_seed(&rng, 5);
    sow(&field, &rng);
    const GroundRect all = { 0, 0, FIELD_CELLS, FIELD_CELLS };
    int32_t cut_stems = 0;
    for (int32_t i = 0; i < 40; i++) {
        BladeWay way = random_way(&rng);
        for (int32_t k = 0; k <= CUT_PIECES; k++) { /* to the middle of the field, 0.3 m up */
            const Vec3 by = { 2, 2, 0.3f };
            way.line[k].base = vec3_add(way.line[k].base, by);
            way.line[k].tip = vec3_add(way.line[k].tip, by);
        }
        BladeCut cut;
        cut_along(&cut, &way);
        static uint8_t found[STEM_COUNT];
        memset(found, 0, sizeof found);
        for (int32_t k = 0; k < cut.count; k++) {
            const CutSweep *sweep = &cut.sweep[k];
            const GroundRect cells = ground_rect_intersect(cut_sweep_ground_bounds(sweep), all);
            for (int32_t cell = 0; cell < FIELD_CELLS * FIELD_CELLS; cell++) {
                const GroundCell at = { cell % FIELD_CELLS, cell / FIELD_CELLS };
                for (int32_t s = 0; s < STEMS_PER_CELL && ground_rect_contains(cells, at); s++) {
                    const int32_t stem = cell * STEMS_PER_CELL + s;
                    found[stem] +=
                        cut_sweep_hit_segment(sweep, field.foot[stem], field.top[stem]).is_hit;
                }
            }
        }
        for (int32_t stem = 0; stem < STEM_COUNT; stem++) {
            CHECK_INT(found[stem], hits_of(&cut, field.foot[stem], field.top[stem]).count);
            CHECK(found[stem] <= 1);
            cut_stems += found[stem];
        }
    }
    CHECK(cut_stems > 1000);
}

TEST(claims_never_take_more_than_the_blade_has) {
    BladeWay way = level_way();
    way.energy_j = 10;
    BladeCut cut;
    cut_along(&cut, &way);
    CHECK_NEAR(cut_claim(&cut, 4), 4, 1e-6);
    CHECK_NEAR(cut_claim(&cut, -3), 0, 1e-6); /* nothing gives energy to a blade */
    CHECK_NEAR(cut_claim(&cut, 7), 6, 1e-6);
    CHECK_NEAR(cut_claim(&cut, 1), 0, 1e-6);
    CHECK_NEAR(cut.claimed_j, 10, 1e-6);
}

TEST(hasuji_is_1_for_a_clean_cut_and_0_for_a_slap_with_the_flat) {
    BladeWay way = level_way();
    way.edge_from = (Vec3){ 0, 1, 0 };
    way.edge_to = (Vec3){ -sinf(TURN_RAD), cosf(TURN_RAD), 0 };
    way.vel_tip = (Vec3){ -5, 10, 0 }; /* some of it along the blade: that slices */
    CHECK_NEAR(blade_hasuji(&way, 0, 1), 1, 1e-5);
    way.edge_from = way.edge_to = (Vec3){ 0, 0, 1 };
    CHECK_NEAR(blade_hasuji(&way, 0, 1), 0, 1e-5);
    way.edge_from = way.edge_to = (Vec3){ 0, -1, 0 };
    CHECK_NEAR(blade_hasuji(&way, 0, 1), -1, 1e-5);
    way.edge_from = way.edge_to = (Vec3){ 0, sqrtf(0.5f), sqrtf(0.5f) };
    BladeCut cut;
    way.vel_tip = (Vec3){ 0, 10, 0 };
    cut_along(&cut, &way);
    CHECK_NEAR(blade_hasuji(&way, 0, 1), sqrtf(0.5f), 1e-5);
    CHECK_NEAR(cut.sweep[0].hasuji, sqrtf(0.5f), 0.02);
}

/* about a place near the origin, in a plane at most 60 degrees steep, so that the sweep does not
 * fold over itself seen from above */
static BladeWay random_way(Rng *rng) {
    const float steep = rng_range(rng, 0, PI_F / 3), towards = rng_range(rng, 0, TAU_F);
    const Vec3 tilt = { steep * cosf(towards), steep * sinf(towards), 0 };
    const Vec3 up = rotation_apply(tilt, (Vec3){ 0, 0, 1 });
    const float from = rng_range(rng, 0, TAU_F), turn = rng_range(rng, 0.02f, TURN_RAD);
    const Vec3 flat = { cosf(from), sinf(from), 0 };
    const Vec3 blade0 = rotation_apply(tilt, flat);
    const Vec3 blade1 = rotation_apply(vec3_scale(up, turn), blade0);
    const Vec3 ahead = vec3_cross(up, blade0);
    const Vec3 base0 = { rng_range(rng, -0.2f, 0.2f), rng_range(rng, -0.2f, 0.2f), 0 };
    const Vec3 base1 = vec3_add(base0, vec3_scale(ahead, rng_range(rng, 0, 0.1f)));
    BladeWay way = { .edge_from = ahead, .edge_to = vec3_cross(up, blade1), .energy_j = 100 };
    const BladeLine line0 = { base0, vec3_add(base0, vec3_scale(blade0, BLADE_M)) };
    const BladeLine line1 = { base1, vec3_add(base1, vec3_scale(blade1, BLADE_M)) };
    way.vel_base = vec3_scale(vec3_sub(base1, base0), 60);
    way.vel_tip = vec3_scale(vec3_sub(line1.tip, line0.tip), 60);
    blade_way_through(&way, &line0, &line1);
    return way;
}

/* about the origin, 1 m up, from east towards north */
static BladeWay level_way(void) {
    BladeWay way = { .edge_from = { 0, 1, 0 }, .edge_to = { 0, 1, 0 }, .vel_tip = { 0, 10, 0 } };
    const Vec3 base = { 0, 0, 1 };
    const Vec3 tip = { BLADE_M * cosf(TURN_RAD), BLADE_M * sinf(TURN_RAD), 1 };
    blade_way_through(&way, &(BladeLine){ base, { BLADE_M, 0, 1 } }, &(BladeLine){ base, tip });
    return way;
}

static Vec3 on_sweep(const CutSweep *sweep, float share, float out) {
    return vec3_lerp(vec3_lerp(sweep->from.base, sweep->to.base, share),
                     vec3_lerp(sweep->from.tip, sweep->to.tip, share), out);
}

static Hits hits_of(const BladeCut *cut, Vec3 foot, Vec3 top) {
    Hits hits = { 0 };
    for (int32_t i = 0; i < cut->count; i++) {
        const CutHit hit = cut_sweep_hit_segment(&cut->sweep[i], foot, top);
        hits.count += hit.is_hit;
        hits.height_m = hit.is_hit ? hit.height_m : hits.height_m;
    }
    return hits;
}

/* upright: grass that leans out of its cell is the grass's own affair */
static void sow(Field *field, Rng *rng) {
    for (int32_t i = 0; i < STEM_COUNT; i++) {
        const int32_t cell = i / STEMS_PER_CELL;
        const float x = ((float)(cell % FIELD_CELLS) + rng_unit(rng)) * GROUND_CELL_M;
        const float y = ((float)(cell / FIELD_CELLS) + rng_unit(rng)) * GROUND_CELL_M;
        field->foot[i] = (Vec3){ x, y, 0 };
        field->top[i] = (Vec3){ x, y, rng_range(rng, 0.1f, 1.2f) };
    }
}

/* by small steps: the blade is on the upright stem where the side changes */
static bool crosses(const CutSweep *sweep, Vec3 foot) {
    const int32_t steps = 4000;
    float before = side_of_blade(sweep, foot, 0);
    for (int32_t i = 1; i <= steps; i++) {
        const float share = (float)i / steps, now = side_of_blade(sweep, foot, share);
        if (before * now <= 0) {
            const Vec3 base = on_sweep(sweep, share, 0), tip = on_sweep(sweep, share, 1);
            const Vec3 blade = vec3_sub(tip, base), to = vec3_sub(foot, base);
            const float out =
                (to.x * blade.x + to.y * blade.y) / (blade.x * blade.x + blade.y * blade.y);
            if (out >= 0 && out <= 1) {
                return true;
            }
        }
        before = now;
    }
    return false;
}

/* above 0 on one side of the line through the blade, below on the other */
static float side_of_blade(const CutSweep *sweep, Vec3 foot, float share) {
    const Vec3 base = on_sweep(sweep, share, 0), tip = on_sweep(sweep, share, 1);
    return (tip.x - base.x) * (foot.y - base.y) - (tip.y - base.y) * (foot.x - base.x);
}
