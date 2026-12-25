/* hero_play_fixture: what the tests of hero_play share: test_hero_play.c, test_hero_play_feet.c. */
#ifndef HERO_PLAY_FIXTURE_H
#define HERO_PLAY_FIXTURE_H
#include <string.h>

#include "check.h"

#include "clock.h"
#include "rng.h"
#include "sim.h"

#define PLAY_STEPS test_share(5 * 60 * SIM_HZ)
#define MAP_POSTS 256
#define EDGE_M 40.0f     /* nearer to the edge than this she is sent back */
#define JUMP_SHARE 0.15f /* of the changes of keys */
#define TAP_SHARE 0.3f   /* the key is held for less than a quarter of a second */
#define RELEASE_STEPS 6  /* between the two presses of a sprint */

typedef struct {  /* who plays */
    bool at_once; /* walls and blows: every new speed within one step */
    bool jumps;
    bool walks; /* never touches the run key */
} Player;

typedef enum { LEVEL, HILLS, SLIDES, BAYS, GROUND_COUNT } Ground;

typedef struct {
    Sim sim;
    Rng rng;
    Input keys;
    float keys_for_s;   /* how long the keys stay as they are */
    int32_t sprints_in; /* steps until the run key is pressed again */
} Play;

static const Player PLAYERS[] = {
    { true, false, false }, { false, false, false }, { true, true, false }, { false, true, false }
};

enum { PLAYER_COUNT = sizeof PLAYERS / sizeof PLAYERS[0] };

static inline bool play_setup(Play *fixture);
static inline void play_teardown(Play *fixture);
static inline void shape_ground(Play *p, Ground ground);
static inline void put_in_the_middle(Play *p);
static inline void play_a_step(Play *p, Player player);
static inline void press_other_keys(Play *p, Player player);

static inline bool play_setup(Play *fixture) {
    const SimConfig config = { .seed = 11 };
    if (!sim_init_with_terrain(&fixture->sim, &config, MAP_POSTS, MAP_POSTS)) {
        return false;
    }
    Sim *sim = &fixture->sim;
    rng_seed(&fixture->rng, 11);
    const Vec3 middle = { MAP_POSTS / 2.0f, MAP_POSTS / 2.0f, 0 };
    sim_set_hero(sim, world_add_entity(&sim->world, middle, HERO_RADIUS_M, HERO_HEIGHT_M));
    shape_ground(fixture, LEVEL);
    return true;
}

static inline void play_teardown(Play *fixture) {
    sim_shutdown(&fixture->sim);
}

/* hills up to 20 degrees; up to 46, where she slides; bays too deep to wade through */
static inline void shape_ground(Play *p, Ground ground) {
    static const float STEEP_M[] = { 0, 1.2f, 3.5f, 4 }, LONG[] = { 1, 1, 1, 0.4f };
    Terrain *t = &p->sim.terrain;
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        const float x = (float)(i % t->posts_x), y = (float)(i / t->posts_x);
        t->height[i] = STEEP_M[ground] * sinf(0.3f * LONG[ground] * (x - MAP_POSTS / 2.0f) + 1.2f) *
                       cosf(0.27f * LONG[ground] * (y - MAP_POSTS / 2.0f));
    }
    t->sea_level_m = ground == BAYS ? 0 : -100;
    terrain_update_height_bounds(t);
    put_in_the_middle(p);
}

/* Without her clothes: they follow her and move nothing, but take most of the time of a step. Their
 * own play is in test_hero_cloth.c. */
static inline void put_in_the_middle(Play *p) {
    sim_place_hero(&p->sim, (Vec2){ MAP_POSTS / 2.0f, MAP_POSTS / 2.0f });
    p->sim.outfit = (HeroCloth){ 0 };
}

static inline void play_a_step(Play *p, Player player) {
    Input *in = &p->keys;
    memset(in->pressed, 0, sizeof in->pressed);
    p->keys_for_s -= SIM_DT_S;
    if (p->sprints_in > 0 && --p->sprints_in == 0) {
        in->held[ACT_RUN] = in->pressed[ACT_RUN] = true;
    } else if (p->keys_for_s <= 0) {
        press_other_keys(p, player);
        Entity *she = &p->sim.world.ents[p->sim.hero_entity];
        if (player.at_once && she->grounded) {
            const float mps = in->held[ACT_RUN] ? HERO_SPRINT_MPS : HERO_WALK_MPS;
            she->vel = (Vec3){ in->move.x * mps, in->move.y * mps, 0 };
        }
    }
    sim_step(&p->sim, in);
}

/* stop, walk, run or sprint in one of eight directions, often straight back; now and then only for
 * a moment */
static inline void press_other_keys(Play *p, Player player) {
    Input *in = &p->keys;
    const Vec3 at = sim_hero_motion(&p->sim).pos;
    const Vec2 to_middle = { MAP_POSTS / 2.0f - at.x, MAP_POSTS / 2.0f - at.y };
    const float way_rad = (float)(rng_u32(&p->rng) % 8) * PI_F / 4;
    Vec2 way = { 0.999f * cosf(way_rad), 0.999f * sinf(way_rad) };
    if (vec2_len(to_middle) > MAP_POSTS / 2.0f - EDGE_M) {
        way = vec2_norm(to_middle);
    } else if (rng_u32(&p->rng) % 4 == 0) {
        way = vec2_scale(in->move, -1);
    }
    in->move = rng_u32(&p->rng) % 4 == 0 ? (Vec2){ 0, 0 } : way;
    const uint32_t gait = player.walks ? 0 : rng_u32(&p->rng) % 4;
    in->pressed[ACT_RUN] = gait > 0 && !in->held[ACT_RUN];
    in->held[ACT_RUN] = gait == 1 || gait == 2;
    p->sprints_in = gait == 3 ? RELEASE_STEPS : 0;
    in->pressed[ACT_JUMP] = player.jumps && rng_unit(&p->rng) < JUMP_SHARE;
    const bool taps = rng_unit(&p->rng) < TAP_SHARE;
    p->keys_for_s = taps ? rng_range(&p->rng, 0.02f, 0.25f) : rng_range(&p->rng, 0.25f, 1.5f);
}
#endif
