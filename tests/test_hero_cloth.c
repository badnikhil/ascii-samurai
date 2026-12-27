/* Her hair and clothes on her while she stands, runs, stops, turns and jumps: they come to rest,
 * stay outside her, keep their length and stream with the wind. */
#include <string.h>

#include "check.h"

#include "cloth_body.h"
#include "hero_cloth_fixture.h"
#include "hero_shape.h"
#include "rng.h"
#include "sim.h"
#include "view_grounds.h"

#define LEGS STUFF_BIT(STUFF_LEGGINGS)

typedef struct {      /* what went wrong in a dance */
    float inside_m;   /* the deepest that a node was inside a part it lies on */
    float stretch;    /* the most: of a strand, or of one column of the hakama */
    int32_t steps;    /* of these: */
    int32_t torn;     /* something was more than 3 % too long */
    int32_t legs_out; /* a leg was outside a row of the hakama */
} Faults;

static void dance_all(Dancer *dancer, Faults *faults);
static void look(const Dancer *dancer, Faults *faults);
static float depth_in_body(const BodySolids *solids, uint32_t trunk, Vec3 at);
static float depth_in_ball(const SolidOval *oval, Vec3 at);
static float stretch_down(const Cloth *cloth, const ClothPiece *piece);
static bool leg_is_out(const Dancer *dancer, int32_t side, int32_t row);
static Vec3 leg_point(const Skeleton *body, int32_t side, float below_hip_m, Vec3 *up);
static Vec3 end_of(const Dancer *dancer, OutfitPart part);
static float half_width(const HeroCloth *outfit, int32_t row);
static float lowest_above_ground_m(const Dancer *dancer);

FIXTURE(Dancer, dancer_setup, dancer_teardown)

TEST_F(Dancer, the_ponytail_hangs_down_her_back_at_its_length) {
    dance(fixture, 5, (Vec2){ 0, 0 });
    const Cloth *cloth = &fixture->sim.outfit.cloth;
    const ClothPiece *tail = &cloth->pieces[OUTFIT_TAIL];
    const Vec3 band = cloth->pos[tail->first + 1], end = cloth->pos[tail->first + tail->rows - 1];
    CHECK_REL(band.z - end.z, 0.45, 0.03);
    CHECK_NEAR(end.x, band.x, 0.03);
    CHECK_NEAR(end.y, band.y, 0.01);
}

/* narrow at the waist, a little wider at the hem than at the hips */
TEST_F(Dancer, the_hakama_has_the_shape_of_an_a) {
    dance(fixture, 3, (Vec2){ 0, 0 });
    const HeroCloth *outfit = &fixture->sim.outfit;
    const float waist_m = half_width(outfit, 0), hips_m = half_width(outfit, 2);
    CHECK(waist_m < 0.7f * hips_m);
    CHECK(half_width(outfit, HEM_ROW) > hips_m && half_width(outfit, HEM_ROW) < 1.5f * hips_m);
}

/* Run, stop, run back, turn, jump, all of it in a wind. For a moment a thread is too long; nothing
 * is ever inside her and no leg outside the hakama. */
TEST_F(Dancer, nothing_goes_through_her_or_tears) {
    Faults faults = { 0 };
    wind_set_mean(&fixture->sim.wind, (Vec2){ 4, 2 });
    dance_all(fixture, &faults);
    CHECK_NEAR(faults.inside_m, 0, 0.001);
    CHECK_NEAR(faults.stretch, 0, 0.08);
    CHECK_NEAR(faults.torn, 0, faults.steps / 8);
    CHECK_INT(faults.legs_out, 0);
}

/* draw cut, falling cut, rising cut, sheathed again: her hands go at up to 9 m/s, and the sleeves
 * hang on them */
TEST_F(Dancer, a_cut_does_not_pull_the_sleeves_through_her) {
    Faults faults = { 0 };
    dance(fixture, 1, (Vec2){ 0, 0 });
    for (int32_t i = 0; i < 6 * SIM_HZ; i++) {
        fixture->input.pressed[ACT_ATTACK] = i < 3 * SIM_HZ && i % SIM_HZ == 0;
        fixture->input.pressed[ACT_SHEATHE] = i == 3 * SIM_HZ;
        dance(fixture, SIM_DT_S, (Vec2){ 0, 0 });
        look(fixture, &faults);
    }
    CHECK_NEAR(faults.inside_m, 0, 0.001);
    CHECK_NEAR(faults.stretch, 0, 0.08);
    CHECK_INT(faults.legs_out, 0);
}

/* on a slope the ground is higher under one side of the hem than under her feet */
TEST_F(Dancer, nothing_hangs_into_the_ground) {
    ground_plane(&fixture->sim, 0.6f, 60, 0);
    sim_set_hero(&fixture->sim,
                 world_add_entity(&fixture->sim.world, (Vec3){ 60, 50, 0 }, 0.3f, 1.7f));
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        dance(fixture, SIM_DT_S, (Vec2){ i < SIM_HZ, 0 });
        /* the ground is looked up where a node was before the step */
        CHECK(lowest_above_ground_m(fixture) > -0.03f);
    }
    CHECK_NEAR(lowest_above_ground_m(fixture), 0, 0.002);
}

TEST_F(Dancer, a_wind_streams_her_hair_and_sleeves_downwind_and_they_flutter) {
    dance(fixture, 3, (Vec2){ 0, 0 });
    const Vec3 tail = end_of(fixture, OUTFIT_TAIL), ribbon = end_of(fixture, OUTFIT_RIBBON_LEFT);
    const Vec3 sleeve = end_of(fixture, OUTFIT_SLEEVE_LEFT);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 0, 6 }); /* from her right */
    dance(fixture, 2, (Vec2){ 0, 0 });
    float least = INFINITY, most = -INFINITY, tail_sum = 0, sleeve_sum = 0;
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        dance(fixture, SIM_DT_S, (Vec2){ 0, 0 });
        const float off_m = end_of(fixture, OUTFIT_RIBBON_LEFT).y - ribbon.y;
        least = fminf(least, off_m);
        most = fmaxf(most, off_m);
        tail_sum += (end_of(fixture, OUTFIT_TAIL).y - tail.y) / (4 * SIM_HZ);
        sleeve_sum += (end_of(fixture, OUTFIT_SLEEVE_LEFT).y - sleeve.y) / (4 * SIM_HZ);
    }
    CHECK(tail_sum > 0.08f);
    CHECK(sleeve_sum > 0.04f);
    CHECK(least > 0 && most - least > 0.02f);
}

/* She stops and it swings past where it hangs, and hardly a third time. */
TEST_F(Dancer, the_ponytail_swings_forward_when_she_stops_and_settles) {
    dance(fixture, 5, (Vec2){ 0, 0 });
    const float hangs_m = end_of(fixture, OUTFIT_TAIL).x;
    dance(fixture, 2, (Vec2){ 1, 0 });
    CHECK(end_of(fixture, OUTFIT_TAIL).x < hangs_m - 0.04f);
    float forward_m = 0, late_m = 0;
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        dance(fixture, SIM_DT_S, (Vec2){ 0, 0 });
        const float off_m = end_of(fixture, OUTFIT_TAIL).x - hangs_m;
        forward_m = fmaxf(forward_m, off_m);
        late_m = i > 5 * SIM_HZ / 2 ? fmaxf(late_m, fabsf(off_m)) : late_m;
    }
    CHECK(forward_m > 0.06f);
    CHECK(late_m < 0.05f);
}

/* half of its height up, all of it down: the hem goes out only on the way down */
TEST_F(Dancer, the_hakama_opens_when_she_comes_down) {
    dance(fixture, 2, (Vec2){ 0, 0 });
    fixture->input.pressed[ACT_JUMP] = true;
    float up_m = 0, down_m = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        dance(fixture, SIM_DT_S, (Vec2){ 0, 0 });
        const Entity *hero = &fixture->sim.world.ents[0];
        float hem_m = 0;
        for (int32_t col = 0; col < COLS; col++) {
            const Vec3 at = fixture->sim.outfit.cloth
                                .pos[fixture->sim.outfit.cloth.pieces[OUTFIT_HAKAMA].first + col +
                                     HEM_ROW * COLS];
            const Vec3 pelvis =
                vec3_sub(fixture->sim.gait.body.joint[JOINT_PELVIS], fixture->sim.outfit.origin);
            hem_m += hypotf(at.x - pelvis.x, at.y - pelvis.y) / COLS;
        }
        up_m = fabsf(hero->vel.z) < 0.4f && hero->pos.z > 0.3f ? hem_m : up_m;
        down_m = hero->vel.z < -2 ? fmaxf(down_m, hem_m) : down_m;
    }
    CHECK(up_m > 0 && down_m > 1.2f * up_m);
}

/* Whipped into the corner between shoulder and trunk, the way out of the one leads into the other.
 */
TEST_F(Dancer, hair_between_shoulder_and_trunk_gets_out_of_both) {
    dance(fixture, 1, (Vec2){ 0, 0 });
    HeroCloth *outfit = &fixture->sim.outfit;
    Cloth *cloth = &outfit->cloth;
    const ClothPiece *tail = &cloth->pieces[OUTFIT_TAIL];
    const BodyPose pose = body_pose_at(&fixture->sim.gait.body, 1);
    BodySolids solids;
    body_solids_at(&solids, &pose, outfit->origin, STUFF_BIT(STUFF_SHIRT));
    const ClothUnder under = { STUFF_BIT(STUFF_SHIRT), 0.02f };
    Rng rng;
    rng_seed(&rng, 8);
    float deepest_m = 0;
    for (int32_t i = 0; i < 4000; i++) {
        const Vec3 off = { 0.2f * (rng_unit(&rng) - 0.5f), 0.2f * (rng_unit(&rng) - 0.5f),
                           0.2f * (rng_unit(&rng) - 0.5f) };
        const Vec3 shoulder = vec3_sub(pose.joint[JOINT_SHOULDER + i % SIDE_COUNT], outfit->origin);
        const int32_t node = tail->first + tail->rows - 1;
        cloth->pos[node] = cloth->before[node] = vec3_add(shoulder, off);
        cloth_keep_out(cloth, tail, under, &solids, &solids);
        deepest_m = fmaxf(deepest_m, depth_in_body(&solids, under.stuffs, cloth->pos[node]));
    }
    CHECK_NEAR(deepest_m, 0, 0.001);
}

/* any keys at all, the sword's too, in gusts, for a minute (20 in a soak); then she stands still */
TEST_F(Dancer, a_minute_of_anything_leaves_it_whole_and_outside_her) {
    Rng rng;
    rng_seed(&rng, 5);
    Faults faults = { 0 };
    const HeroCloth *outfit = &fixture->sim.outfit;
    const int32_t rounds = test_share(200);
    for (int32_t i = 0; i < rounds; i++) {
        const Vec2 move = { rng_unit(&rng) * 2 - 1, rng_unit(&rng) * 2 - 1 };
        wind_set_mean(&fixture->sim.wind,
                      (Vec2){ rng_unit(&rng) * 30 - 15, rng_unit(&rng) * 30 - 15 });
        fixture->input.held[ACT_RUN] = rng_unit(&rng) < 0.6f;
        fixture->input.pressed[ACT_JUMP] = rng_unit(&rng) < 0.3f;
        fixture->input.pressed[ACT_ATTACK] = rng_unit(&rng) < 0.4f;
        fixture->input.pressed[ACT_SHEATHE] = rng_unit(&rng) < 0.1f;
        for (int32_t step = 0; step < 18; step++) {
            dance(fixture, SIM_DT_S, vec2_len(move) < 0.4f ? (Vec2){ 0, 0 } : vec2_norm(move));
            look(fixture, &faults);
        }
        const Vec3 pelvis = vec3_sub(fixture->sim.gait.body.joint[JOINT_PELVIS], outfit->origin);
        float farthest_m = 0;
        for (int32_t node = 0; node < outfit->cloth.node_count; node++) {
            const float away_m = vec3_len(vec3_sub(outfit->cloth.pos[node], pelvis));
            farthest_m = away_m <= farthest_m ? farthest_m : away_m; /* takes a NaN too */
        }
        CHECK(farthest_m < 1.6f);
    }
    CHECK_NEAR(faults.inside_m, 0, 0.001);
    CHECK_INT(faults.legs_out, 0);
    wind_set_mean(&fixture->sim.wind, (Vec2){ 0, 0 });
    dance(fixture, 8, (Vec2){ 0, 0 });
    CHECK(fastest_mps(&outfit->cloth) < 0.02f);
}

/* put down somewhere else, she wears it there */
TEST_F(Dancer, it_goes_along_when_she_is_put_elsewhere) {
    dance(fixture, 1, (Vec2){ 1, 0 });
    sim_place_hero(&fixture->sim, (Vec2){ 90, 40 });
    dance(fixture, 1, (Vec2){ 0, 0 });
    const HeroCloth *outfit = &fixture->sim.outfit;
    const Vec3 pelvis = fixture->sim.gait.body.joint[JOINT_PELVIS];
    for (int32_t i = 0; i < outfit->cloth.node_count; i++) {
        CHECK(vec3_len(vec3_sub(hero_cloth_at(outfit, i, 0), pelvis)) < 1.3f);
    }
    CHECK(fastest_mps(&outfit->cloth) < 0.5f);
}

TEST_F(Dancer, the_same_dance_ends_in_the_same_folds) {
    Faults faults = { 0 };
    wind_set_mean(&fixture->sim.wind, (Vec2){ 4, 2 });
    dance_all(fixture, &faults);
    CHECK_GOLDEN("after_the_dance", hero_cloth_hash(&fixture->sim.outfit));
}

static void dance_all(Dancer *dancer, Faults *faults) {
    static const struct {
        float seconds;
        Vec2 move;
        bool jump;
    } DANCE[] = {
        { 1.5f, { 0, 0 }, false }, { 2, { 1, 0 }, false }, { 1, { 0, 0 }, false },
        { 1, { -1, 0 }, false },   { 1, { 1, 0 }, false }, { 0.6f, { 0, 1 }, false },
        { 1.5f, { 0, -1 }, true }, { 1, { 0, 0 }, true },  { 1.5f, { 0, 0 }, false },
    };
    for (size_t k = 0; k < sizeof DANCE / sizeof DANCE[0]; k++) {
        dancer->input.pressed[ACT_JUMP] = DANCE[k].jump;
        for (int32_t i = 0; i < (int32_t)(DANCE[k].seconds * SIM_HZ); i++) {
            dance(dancer, SIM_DT_S, DANCE[k].move);
            look(dancer, faults);
        }
    }
}

static void look(const Dancer *dancer, Faults *faults) {
    static const struct { /* what each part lies on */
        OutfitPart part;
        uint32_t limbs, trunk; /* a sleeve is held inside its own arm, so not against that */
    } LIES_ON[] = {
        { OUTFIT_TAIL, STUFF_BIT(STUFF_SHIRT), STUFF_BIT(STUFF_SHIRT) },
        { OUTFIT_RIBBON_LEFT, STUFF_BIT(STUFF_HAIR), 0 },
        { OUTFIT_RIBBON_RIGHT, STUFF_BIT(STUFF_HAIR), 0 },
        { OUTFIT_SLEEVE_LEFT, LEGS, STUFF_BIT(STUFF_SHIRT) | LEGS },
        { OUTFIT_SLEEVE_RIGHT, LEGS, STUFF_BIT(STUFF_SHIRT) | LEGS },
        { OUTFIT_SASH_LEFT, LEGS, LEGS },
        { OUTFIT_SASH_RIGHT, LEGS, LEGS },
        { OUTFIT_HAKAMA, LEGS, LEGS },
    };
    const HeroCloth *outfit = &dancer->sim.outfit;
    const Cloth *cloth = &outfit->cloth;
    const BodyPose pose = body_pose_at(&dancer->sim.gait.body, 1);
    for (size_t k = 0; k < sizeof LIES_ON / sizeof LIES_ON[0]; k++) {
        const ClothPiece *piece = &cloth->pieces[LIES_ON[k].part];
        BodySolids solids;
        body_solids_at(&solids, &pose, outfit->origin, LIES_ON[k].limbs);
        const int32_t nodes = piece->cols * piece->rows;
        for (int32_t i = piece->held_rows * piece->cols; i < nodes; i++) {
            const Vec3 at = cloth->pos[piece->first + i];
            faults->inside_m =
                fmaxf(faults->inside_m, depth_in_body(&solids, LIES_ON[k].trunk, at));
        }
    }
    float stretch = 0;
    for (int32_t part = 0; part < OUTFIT_COUNT; part++) {
        const ClothPiece *piece = &cloth->pieces[part];
        if (piece->cols == 1 || piece->closed) {
            stretch = fmaxf(stretch, stretch_down(cloth, piece));
        }
    }
    faults->stretch = fmaxf(faults->stretch, stretch);
    faults->torn += stretch > 0.03f;
    bool is_out = false;
    for (int32_t i = 0; i < SIDE_COUNT * (HEM_ROW - 1); i++) {
        is_out |= leg_is_out(dancer, i % SIDE_COUNT, 2 + i / SIDE_COUNT);
    }
    faults->steps++;
    faults->legs_out += is_out;
}

/* below the skin of its rods and ovals and of the slices of `trunk` */
static float depth_in_body(const BodySolids *solids, uint32_t trunk, Vec3 at) {
    float depth_m = 0;
    for (int32_t i = 0; i < solids->rod_count; i++) {
        const SolidRod *rod = &solids->rods[i];
        const Vec3 along = vec3_sub(rod->b, rod->a), from_a = vec3_sub(at, rod->a);
        const float share = clampf(vec3_dot(from_a, along) / vec3_dot(along, along), 0, 1);
        const float off_m = vec3_len(vec3_sub(from_a, vec3_scale(along, share)));
        depth_m = fmaxf(depth_m, lerpf(rod->radius_a_m, rod->radius_b_m, share) - off_m);
    }
    for (int32_t i = 0; i < solids->oval_count; i++) {
        depth_m = fmaxf(depth_m, depth_in_ball(&solids->ovals[i], at));
    }
    for (int32_t i = 0; i < BODY_STACK_COUNT; i++) {
        const BodyStack *stack = &BODY_STACKS[i];
        const BodyAxes *axes = &solids->stack_axes[i];
        const Vec3 off = vec3_sub(at, solids->stack_foot[i]);
        const float up_m = vec3_dot(off, axes->up);
        for (int32_t k = 0; k + 1 < stack->count && (trunk & STUFF_BIT(stack->stuff)); k++) {
            const BodySlice a = stack->slices[k], b = stack->slices[k + 1];
            if (up_m < a.up_m || up_m >= b.up_m) {
                continue;
            }
            const float t = (up_m - a.up_m) / (b.up_m - a.up_m);
            const float fwd_m = vec3_dot(off, axes->fwd) - lerpf(a.fwd_m, b.fwd_m, t);
            const float half_fwd_m = lerpf(a.half_fwd_m, b.half_fwd_m, t);
            const float half_left_m = lerpf(a.half_left_m, b.half_left_m, t);
            const float out = hypotf(fwd_m / half_fwd_m, vec3_dot(off, axes->left) / half_left_m);
            depth_m = fmaxf(depth_m, (1 - out) * fminf(half_fwd_m, half_left_m));
        }
    }
    return depth_m;
}

static float depth_in_ball(const SolidOval *oval, Vec3 at) {
    const Vec3 off = vec3_sub(at, oval->centre);
    const Vec3 ball = { vec3_dot(off, oval->axes.fwd) / oval->half.x,
                        vec3_dot(off, oval->axes.left) / oval->half.y,
                        vec3_dot(off, oval->axes.up) / oval->half.z };
    return (1 - vec3_len(ball)) * fminf(fminf(oval->half.x, oval->half.y), oval->half.z);
}

/* The column that is longest, all its links from row to row together, as a share of their length;
 * 0 if every one is slack. */
static float stretch_down(const Cloth *cloth, const ClothPiece *piece) {
    float now_m[COLS] = { 0 }, open_m[COLS] = { 0 }, most = 0;
    for (int32_t i = 0; i < cloth->link_count; i++) {
        const ClothLink link = cloth->links[i];
        const int32_t end = piece->first + piece->cols * piece->rows;
        if (link.b == link.a + piece->cols && link.a >= piece->first && link.b < end &&
            link.shortest_m > 0 && link.longest_m <= link.shortest_m) {
            const int32_t col = (link.a - piece->first) % piece->cols;
            now_m[col] += vec3_len(vec3_sub(cloth->pos[link.b], cloth->pos[link.a]));
            open_m[col] += link.longest_m;
        }
    }
    for (int32_t col = 0; col < piece->cols; col++) {
        most = fmaxf(most, now_m[col] / open_m[col] - 1);
    }
    return most;
}

/* Seen along the leg, the row does not go round it. Where the hakama is divided, each leg has its
 * own half, which goes round it but for the side of the other leg: 120 degrees at least. */
static bool leg_is_out(const Dancer *dancer, int32_t side, int32_t row) {
    const HeroCloth *outfit = &dancer->sim.outfit;
    const int32_t first = outfit->cloth.pieces[OUTFIT_HAKAMA].first + row * COLS;
    Vec3 up;
    const Vec3 leg =
        leg_point(&dancer->sim.gait.body, side, 0.9f * (float)row / HEM_ROW - 0.17f, &up);
    const Vec3 ahead = vec3_norm(vec3_cross(up, (Vec3){ 0.3f, 0.9f, 0.1f }));
    const Vec3 aside = vec3_cross(up, ahead);
    float turned_rad = 0;
    const bool is_divided = row >= 3;
    const int32_t from = is_divided ? 1 + side * COLS / 2 : 0;
    const int32_t end = is_divided ? from + COLS / 2 - 2 : COLS;
    for (int32_t col = from; col < end; col++) {
        Vec2 ends[2];
        for (int32_t k = 0; k < 2; k++) {
            const Vec3 off = vec3_sub(hero_cloth_at(outfit, first + (col + k) % COLS, 1), leg);
            ends[k] = (Vec2){ vec3_dot(off, ahead), vec3_dot(off, aside) };
        }
        turned_rad +=
            atan2f(ends[0].x * ends[1].y - ends[0].y * ends[1].x, vec2_dot(ends[0], ends[1]));
    }
    return fabsf(turned_rad) < (is_divided ? 0.65f : 1) * PI_F;
}

static Vec3 leg_point(const Skeleton *body, int32_t side, float below_hip_m, Vec3 *up) {
    const int32_t from = (below_hip_m < THIGH_M ? JOINT_HIP : JOINT_KNEE) + side;
    const int32_t to = (below_hip_m < THIGH_M ? JOINT_KNEE : JOINT_ANKLE) + side;
    const float share =
        below_hip_m < THIGH_M ? below_hip_m / THIGH_M : (below_hip_m - THIGH_M) / SHANK_M;
    /* a bent knee is looked at between its two bones, as the cloth lies there */
    const Vec3 *joint = body->joint + side;
    const Vec3 thigh = vec3_norm(vec3_sub(joint[JOINT_HIP], joint[JOINT_KNEE]));
    const Vec3 shin = vec3_norm(vec3_sub(joint[JOINT_KNEE], joint[JOINT_ANKLE]));
    *up = vec3_norm(vec3_lerp(thigh, shin, shape_smooth(-0.12f, 0.12f, below_hip_m - THIGH_M)));
    return vec3_lerp(body->joint[from], body->joint[to], share);
}

/* the last node of a part, from where she stands */
static Vec3 end_of(const Dancer *dancer, OutfitPart part) {
    const HeroCloth *outfit = &dancer->sim.outfit;
    const ClothPiece *piece = &outfit->cloth.pieces[part];
    return vec3_sub(hero_cloth_at(outfit, piece->first + piece->cols * piece->rows - 1, 1),
                    dancer->sim.world.ents[0].pos);
}

/* of the hakama from side to side: she looks east */
static float half_width(const HeroCloth *outfit, int32_t row) {
    const int32_t first = outfit->cloth.pieces[OUTFIT_HAKAMA].first + row * COLS;
    float least = INFINITY, most = -INFINITY;
    for (int32_t i = first; i < first + COLS; i++) {
        least = fminf(least, outfit->cloth.pos[i].y);
        most = fmaxf(most, outfit->cloth.pos[i].y);
    }
    return (most - least) / 2;
}

static float lowest_above_ground_m(const Dancer *dancer) {
    float least_m = INFINITY;
    for (int32_t i = 0; i < dancer->sim.outfit.cloth.node_count; i++) {
        const Vec3 at = hero_cloth_at(&dancer->sim.outfit, i, 1);
        least_m = fminf(least_m, at.z - terrain_height(&dancer->sim.terrain, at.x, at.y));
    }
    return least_m;
}
