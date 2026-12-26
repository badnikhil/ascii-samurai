/* deer: how near one gets by walking, creeping, running, with and against the wind; the alarm that
 * passes through the herd, their flight and their way home; and that no blade ever meets one */
#include "deer.h"

#include "check.h"
#include "deer_mesh.h"
#include "sim.h"

#define HERD 7
#define HERD_X_M 100.0f
#define HERD_Y_M 100.0f

typedef struct {
    Sim sim;
    float nearest_m;
} Meadow;

static bool meadow_setup(Meadow *fixture) {
    if (!sim_init_with_terrain(&fixture->sim, &(SimConfig){ .seed = 7 }, 200, 200)) {
        return false;
    }
    Sim *sim = &fixture->sim;
    sim_set_calendar(sim, CLOCK_START_DAY_OF_YEAR, 12 * CLOCK_HOUR_S);
    sim_set_hero(sim,
                 world_add_entity(&sim->world, (Vec3){ 75, 72, 0 }, HERO_RADIUS_M, HERO_HEIGHT_M));
    wind_set_mean(&sim->wind, (Vec2){ 0, 0.1f });
    deer_settle(&sim->deer, &sim->bodies, sim_land(sim), (Vec2){ HERD_X_M, HERD_Y_M }, HERD);
    return true;
}
static void meadow_teardown(Meadow *fixture) {
    sim_shutdown(&fixture->sim);
}
FIXTURE(Meadow, meadow_setup, meadow_teardown)

static float to_nearest(const Sim *sim) {
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    float nearest_m = 1e9f;
    for (int32_t i = 0; i < sim->deer.count; i++) {
        const Vec3 at = sim->deer.deer[i].body.pos;
        nearest_m = fminf(nearest_m, hypotf(at.x - her.x, at.y - her.y));
    }
    return nearest_m;
}

/* the herd alone, in a wind that stands: a step of the whole world costs ten times as much */
static void live(Sim *sim) {
    deer_step(&sim->deer, &sim->bodies,
              &(DeerSurroundings){ .land = sim_land(sim),
                                   .colliders = &sim->colliders,
                                   .wind = &sim->wind,
                                   .her = &sim->world.ents[sim->hero_entity],
                                   .daylight = 1,
                                   .dt_s = SIM_DT_S });
}

static int32_t in_mood(const DeerHerd *herd, DeerMood mood) {
    int32_t count = 0;
    for (int32_t i = 0; i < herd->count; i++) {
        count += herd->deer[i].mood == mood;
    }
    return count;
}

/* She goes at the herd from 45 m to the south at this speed, as if she were carried; how near she
 * is when the first one goes away or flees, 0 if she stands among them before that. */
static float goes_away_at(Meadow *m, float mps, Vec2 wind_mps) {
    Sim *sim = &m->sim;
    wind_set_mean(&sim->wind, wind_mps);
    sim_place_hero(sim, (Vec2){ HERD_X_M, HERD_Y_M - 45 });
    const Input rests = input_neutral();
    for (int32_t i = 0; i < SIM_HZ; i++) { /* the wind turns */
        sim_step(sim, &rests);
    }
    Entity *her = &sim->world.ents[sim->hero_entity];
    for (int32_t i = 0; (float)i * mps * SIM_DT_S < 45; i++) {
        live(sim);
        her->pos.y += mps * SIM_DT_S;
        her->vel = (Vec3){ 0, mps, 0 };
        if (in_mood(&sim->deer, DEER_FLEES) + in_mood(&sim->deer, DEER_LEAVES) > 0) {
            return to_nearest(sim);
        }
        if (to_nearest(sim) < 1.5f) {
            return 0;
        }
    }
    return 0;
}

/* the wind from them to her: they do not smell her */
TEST_F(Meadow, lets_her_nearer_the_slower_she_comes) {
    const Vec2 to_her = { 0, -3 };
    const float creeps_m = goes_away_at(fixture, 0.45f, to_her);
    deer_settle(&fixture->sim.deer, &fixture->sim.bodies, sim_land(&fixture->sim),
                (Vec2){ HERD_X_M, HERD_Y_M }, HERD);
    const float walks_m = goes_away_at(fixture, 1.35f, to_her);
    deer_settle(&fixture->sim.deer, &fixture->sim.bodies, sim_land(&fixture->sim),
                (Vec2){ HERD_X_M, HERD_Y_M }, HERD);
    const float runs_m = goes_away_at(fixture, 6, to_her);
    CHECK(creeps_m < 5);
    CHECK(walks_m > 5.5f && walks_m < 11);
    CHECK(runs_m > 15 && runs_m < 35);
}

TEST_F(Meadow, is_warned_by_the_wind_from_her_but_not_by_the_wind_to_her) {
    const float against_m = goes_away_at(fixture, 0.45f, (Vec2){ 0, -3 });
    deer_settle(&fixture->sim.deer, &fixture->sim.bodies, sim_land(&fixture->sim),
                (Vec2){ HERD_X_M, HERD_Y_M }, HERD);
    const float with_m = goes_away_at(fixture, 0.45f, (Vec2){ 0, 3 });
    CHECK(against_m < 5);
    CHECK(with_m > 12);
}

TEST_F(Meadow, a_fright_of_one_goes_through_the_herd_within_a_second_but_not_at_once) {
    Sim *sim = &fixture->sim;
    live(sim);
    sim->deer.deer[0].alarm = 2;
    sim->deer.deer[0].feared_m = (Vec2){ HERD_X_M, HERD_Y_M - 30 };
    live(sim);
    CHECK_INT(in_mood(&sim->deer, DEER_FLEES), 1);
    int32_t steps = 0;
    while (in_mood(&sim->deer, DEER_FLEES) < HERD && steps < 5 * SIM_HZ) {
        live(sim);
        steps++;
    }
    CHECK(steps > SIM_HZ / 10 && steps < SIM_HZ);
}

TEST_F(Meadow, they_flee_together_calm_down_and_come_home) {
    Sim *sim = &fixture->sim;
    deer_frighten(&sim->deer, (Vec2){ HERD_X_M, HERD_Y_M - 20 });
    float fastest_mps = 0;
    for (int32_t i = 0; i < 15 * SIM_HZ; i++) {
        live(sim);
        fastest_mps = fmaxf(fastest_mps, sim->deer.deer[0].walker.speed_mps);
    }
    CHECK(fastest_mps > 9 && fastest_mps < 11.6f);
    Vec2 middle = { 0, 0 };
    for (int32_t i = 0; i < HERD; i++) {
        const Vec3 at = sim->deer.deer[i].body.pos;
        middle = vec2_add(middle, vec2_scale((Vec2){ at.x, at.y }, 1.0f / HERD));
    }
    CHECK(middle.y > HERD_Y_M + 25); /* away from what frightened them */
    for (int32_t i = 0; i < HERD; i++) {
        const Vec3 at = sim->deer.deer[i].body.pos;
        CHECK(vec2_len(vec2_sub((Vec2){ at.x, at.y }, middle)) < 14);
    }
    CHECK_INT(in_mood(&sim->deer, DEER_FLEES), 0);
    for (int32_t i = 0; i < 180 * SIM_HZ; i++) {
        live(sim);
    }
    CHECK(!sim->deer.is_away);
    for (int32_t i = 0; i < HERD; i++) {
        const Vec3 at = sim->deer.deer[i].body.pos;
        CHECK(hypotf(at.x - HERD_X_M, at.y - HERD_Y_M) < 26);
    }
}

/* over three minutes in peace: most graze, one at least keeps its head up, and they move on */
TEST_F(Meadow, graze_with_one_on_the_watch) {
    Sim *sim = &fixture->sim;
    int32_t grazing = 0, unwatched = 0;
    const Vec3 from = sim->deer.deer[3].body.pos;
    float strays_m = 0;
    for (int32_t i = 0; i < 180 * SIM_HZ; i++) {
        live(sim);
        grazing += in_mood(&sim->deer, DEER_GRAZES);
        unwatched += in_mood(&sim->deer, DEER_GRAZES) == HERD;
        const Vec3 at = sim->deer.deer[3].body.pos;
        strays_m = fmaxf(strays_m, hypotf(at.x - from.x, at.y - from.y));
    }
    const float share = (float)grazing / (HERD * 180 * SIM_HZ);
    CHECK(share > 0.45f && share < 0.85f);
    CHECK(unwatched < 10 * SIM_HZ);
    CHECK(strays_m > 3 && strays_m < 30);
}

/* She stands with the drawn sword at each of them in turn and cuts. In the whole blow the blade
 * must never come into one: nearer than the ball of its chest. */
TEST_F(Meadow, no_blade_ever_meets_one) {
    Sim *sim = &fixture->sim;
    int32_t met = 0, leapt = 0;
    for (int32_t i = 0; i < HERD; i++) {
        Deer *deer = &sim->deer.deer[i];
        deer_settle(&sim->deer, &sim->bodies, sim_land(sim), (Vec2){ HERD_X_M, HERD_Y_M }, HERD);
        const Vec3 at = deer->body.pos;
        sim_place_hero(sim, (Vec2){ at.x - 1.1f, at.y });
        Input in = input_neutral();
        in.aim = (Vec2){ 1, 0 };
        in.pressed[ACT_ATTACK] = in.held[ACT_ATTACK] = true;
        for (int32_t step = 0; step < SIM_HZ; step++) {
            sim_step(sim, &in);
            in.pressed[ACT_ATTACK] = in.held[ACT_ATTACK] = false;
            leapt += step == SIM_HZ / 2 && deer->body.pos.x - at.x > 1;
            for (int32_t k = 0; k < HERD * DEER_BALLS && sim->sword.sweep.cutting; k++) {
                const BodyId id = sim->deer.deer[k / DEER_BALLS].balls[k % DEER_BALLS];
                const Vec3 ball = bodies_pos_at(&sim->bodies, id, 1);
                const Vec3 blade = vec3_sub(sim->sword.sweep.tip, sim->sword.sweep.base);
                const Vec3 way = vec3_sub(ball, sim->sword.sweep.base);
                const float t = clampf(vec3_dot(way, blade) / vec3_dot(blade, blade), 0, 1);
                met += vec3_len(vec3_sub(way, vec3_scale(blade, t))) < sim->bodies.radius_m[id];
            }
        }
    }
    CHECK_INT(met, 0);
    CHECK_INT(leapt, HERD);
}

TEST_F(Meadow, she_cannot_walk_through_one) {
    Sim *sim = &fixture->sim;
    deer_parade(&sim->deer, sim_land(sim), (Vec2){ 100, 100 }, (Vec2){ 101, 100 }, 0);
    sim_place_hero(sim, (Vec2){ 100, 97 });
    Input in = input_neutral();
    in.move = in.aim = (Vec2){ 0, 1 };
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        sim_step(sim, &in);
        const Vec3 her = sim->world.ents[sim->hero_entity].pos;
        for (int32_t ball = 0; ball < DEER_BALLS; ball++) {
            const BodyId id = sim->deer.deer[0].balls[ball];
            const Vec3 at = bodies_pos_at(&sim->bodies, id, 1);
            CHECK(hypotf(her.x - at.x, her.y - at.y) >
                  sim->bodies.radius_m[id] + sim->world.ents[sim->hero_entity].radius_m - 0.06f);
        }
    }
}

TEST_F(Meadow, a_thrown_stone_that_lands_beside_them_is_heard) {
    Sim *sim = &fixture->sim;
    const Input rests = input_neutral();
    BodySpawn stone = body_spawn_sphere((Vec3){ HERD_X_M, HERD_Y_M - 8, 4 }, 0.05f, 1.4f);
    bodies_add(&sim->bodies, &stone);
    int32_t alert = 0;
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        sim_step(sim, &rests);
        alert =
            in_mood(&sim->deer, DEER_WATCHES) > alert ? in_mood(&sim->deer, DEER_WATCHES) : alert;
    }
    CHECK(alert > 0);
}

/* half a minute of her running to and fro among them: nobody ends up in the ground, outside the
 * land or inside another */
TEST_F(Meadow, holds_out_a_wild_chase) {
    Sim *sim = &fixture->sim;
    Rng rng;
    rng_seed(&rng, 3);
    sim_place_hero(sim, (Vec2){ HERD_X_M, HERD_Y_M - 10 });
    Input in = input_neutral();
    for (int32_t i = 0; i < 30 * SIM_HZ; i++) {
        const Deer *deer = &sim->deer.deer[(i / (SIM_HZ)) % HERD];
        const Vec3 her = sim->world.ents[sim->hero_entity].pos;
        in.move = in.aim =
            vec2_norm((Vec2){ deer->body.pos.x - her.x, deer->body.pos.y - her.y + 0.01f });
        in.pressed[ACT_ATTACK] = in.held[ACT_ATTACK] = rng_unit(&rng) < 0.02f;
        sim_step(sim, &in);
        for (int32_t k = 0; k < HERD; k++) {
            const Vec3 at = sim->deer.deer[k].body.pos;
            CHECK(at.x > 0 && at.y > 0 && at.x < 200 && at.y < 200);
            CHECK_NEAR(fminf(at.z, 0), 0, 1e-4);
            CHECK(at.z < 2);
            CHECK(isfinite(sim->deer.deer[k].gait.pose.at[DEER_NOSE].x));
        }
    }
}

TEST_F(Meadow, the_same_seed_gives_the_same_herd) {
    static Meadow other;
    REQUIRE(meadow_setup(&other));
    const float first_m = goes_away_at(fixture, 1.35f, (Vec2){ 3, 0 });
    const float second_m = goes_away_at(&other, 1.35f, (Vec2){ 3, 0 });
    CHECK_NEAR(first_m, second_m, 0);
    CHECK(deer_hash(&fixture->sim.deer) == deer_hash(&other.sim.deer));
    other.sim.deer.deer[4].alarm += 1e-3f;
    CHECK(deer_hash(&fixture->sim.deer) != deer_hash(&other.sim.deer));
    meadow_teardown(&other);
}

/* ---- the tame one, the hours, and how they get used to her ---- */

static Sim *with_her_beside_the_tame_one(Meadow *m) {
    Sim *sim = &m->sim;
    const Vec2 at = { HERD_X_M - 8, HERD_Y_M - 8 };
    sim_place_hero(sim, at);
    deer_place(&sim->deer, sim_land(sim), DEER_TAME, (Vec2){ at.x + 2.2f, at.y }, PI_F);
    return sim;
}

TEST_F(Meadow, the_tame_one_looks_waits_a_breath_and_bows_back) {
    Sim *sim = with_her_beside_the_tame_one(fixture);
    const Deer *tame = &sim->deer.deer[DEER_TAME];
    Input in = input_neutral();
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        sim_step(sim, &in);
        CHECK(tame->mood != DEER_BOWS); /* nobody has bowed to it */
    }
    CHECK_INT(tame->mood, DEER_ATTENDS);
    const float high_m = tame->gait.pose.at[DEER_POLL].z;
    in.pressed[ACT_BOW] = true;
    float lowest_m = high_m, she_up_s = 0, it_down_s = 0;
    for (int32_t i = 0; i < 7 * SIM_HZ; i++) {
        sim_step(sim, &in);
        in.pressed[ACT_BOW] = false;
        const float s = (float)i * SIM_DT_S;
        she_up_s = she_up_s <= 0 && s > 1 && sim->bow.depth < 0.3f ? s : she_up_s;
        it_down_s = it_down_s <= 0 && tame->mood == DEER_BOWS ? s : it_down_s;
        lowest_m = fminf(lowest_m, tame->gait.pose.at[DEER_POLL].z);
        for (int32_t k = 0; k < HERD; k++) {
            CHECK(k == DEER_TAME || sim->deer.deer[k].mood != DEER_BOWS);
        }
    }
    CHECK(it_down_s > she_up_s + 0.5f && it_down_s < she_up_s + 1.6f);
    CHECK(lowest_m < high_m - 0.40f);
    CHECK_NEAR(tame->gait.pose.at[DEER_POLL].z, high_m, 0.08);
}

TEST_F(Meadow, a_drawn_sword_sends_even_the_tame_one_away) {
    Sim *sim = with_her_beside_the_tame_one(fixture);
    Input in = input_neutral();
    in.pressed[ACT_ATTACK] = true;
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        sim_step(sim, &in);
        in.pressed[ACT_ATTACK] = false;
    }
    CHECK(to_nearest(sim) > 15);
    CHECK_INT(sim->deer.calls, 1);
}

TEST_F(Meadow, who_has_been_quiet_beside_them_comes_nearer_the_next_time) {
    Sim *sim = &fixture->sim;
    const float first_m = goes_away_at(fixture, 1.35f, (Vec2){ 0, -3 });
    deer_settle(&sim->deer, &sim->bodies, sim_land(sim), (Vec2){ HERD_X_M, HERD_Y_M }, HERD);
    sim_place_hero(sim, (Vec2){ HERD_X_M, HERD_Y_M - 7 });
    sim->world.ents[sim->hero_entity].vel = (Vec3){ 0, 0, 0 };
    for (int32_t i = 0; i < 240 * SIM_HZ; i++) {
        live(sim);
    }
    CHECK(sim->deer.trust > 0.5f);
    CHECK(goes_away_at(fixture, 1.35f, (Vec2){ 0, -3 }) < 0.85f * first_m);
}

TEST_F(Meadow, at_noon_they_lie_down_but_for_the_stag_and_get_up_after_it) {
    Sim *sim = &fixture->sim;
    int32_t most = 0;
    for (int32_t i = 0; i < 90 * SIM_HZ; i++) {
        deer_step(&sim->deer, &sim->bodies,
                  &(DeerSurroundings){ .land = sim_land(sim),
                                       .colliders = &sim->colliders,
                                       .wind = &sim->wind,
                                       .daylight = 1,
                                       .hour = 12,
                                       .sun_up = 0.9f,
                                       .dt_s = SIM_DT_S });
        int32_t down = 0;
        for (int32_t k = 0; k < HERD; k++) {
            const Deer *deer = &sim->deer.deer[k];
            down += deer->gait.lies >= 1;
            CHECK(deer->gait.lies <= 0 || deer->walker.speed_mps < 0.1f);
            CHECK(deer->gait.pose.at[DEER_BACK].z > 0.18f * deer->gait.shoulder_m);
        }
        most = down > most ? down : most;
    }
    CHECK(most >= 4);
    CHECK_NEAR(sim->deer.deer[DEER_STAG].gait.lies, 0, 0);
    for (int32_t i = 0; i < 30 * SIM_HZ; i++) {
        live(sim); /* the hour is 0 there */
    }
    CHECK_INT(in_mood(&sim->deer, DEER_LIES), 0);
}

TEST_F(Meadow, far_from_her_nothing_of_them_is_worked_out) {
    Sim *sim = &fixture->sim;
    sim->world.ents[sim->hero_entity].pos = (Vec3){ -60, -60, 0 };
    live(sim);
    const Vec3 at = sim->deer.deer[0].gait.pose.at[DEER_NOSE];
    for (int32_t i = 0; i < 60 * SIM_HZ; i++) {
        live(sim);
    }
    CHECK_NEAR(vec3_len(vec3_sub(sim->deer.deer[0].gait.pose.at[DEER_NOSE], at)), 0, 0);
    sim->world.ents[sim->hero_entity].pos = (Vec3){ 60, 60, 0 };
    live(sim);
    CHECK_NEAR(sim->deer.asleep_s, 0, 0);
}

TEST(wears_the_red_coat_in_summer_and_the_grey_one_in_winter) {
    SimClock clock;
    clock_init(&clock);
    clock.day_of_year = 172;
    CHECK_NEAR(deer_summer_coat(&clock), 1, 1e-6);
    clock.day_of_year = 20;
    CHECK_NEAR(deer_summer_coat(&clock), 0, 1e-6);
    clock.day_of_year = 136;
    CHECK_NEAR(deer_summer_coat(&clock), 0.5, 0.01);
}
