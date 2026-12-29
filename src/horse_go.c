/* horse_go: how the horse gets over the ground: at which pace, how fast it gathers speed and loses
 * it, how tight it turns. A part of horse.c. */
#include "horse.h"
#include "rope_bridge.h"

#define NIBBLES_MPS 0.32f
#define STEEPEST 0.62f
#define STEPS_OVER_M 0.50f
#define DEEPEST_M 1.0f
#define WADES_GLADLY_M 0.8f /* by its own choice, as in horse_way.c */
#define SLOWED_PER_M 0.6f /* by water, of its speed for each metre of depth */
#define WALKS_FROM_M 0.45f /* so deep it only walks */
#define TURN_EASES_RADPS2 3.2f
#define HOLDS_MPS2 5.0f /* across, on turf */
#define SPOT_RADPS 0.55f
#define BRAKES_MPS2 3.0f
#define SLIDES_MPS2 6.5f /* on its haunches, before what it will not jump */
#define SLIDES_FROM_MPS 2.5f
#define STANDS_OFF_M 1.6f
#define LOOKS_PAST_M 2.4f /* for something to leap over, farther than for a wall */
#define LOW_M 0.5f /* so low, a thing is in the way of its legs only */
#define ROUND_LOW_RAD 0.35f
/* ridden and fast it goes round what takes a turn of less than 43 degrees, before the rest it stops */
#define REFUSES_FROM_COS 0.73f
#define COMES_TO_M 1.5f
#define DECK_STOPS_M 1.8f /* its middle, from a deck that hangs */
#define TURNS_THERE_PER_S 0.7f
#define CHANGES_LEAD_RAD 0.15f
/* flames, from the middle of its trunk: its nose is a metre ahead of that */
#define BACKS_FROM_FIRE_M 2.8f
#define BACKS_TO_M 3.4f
#define STOPS_BEFORE_FIRE_M 3.6f /* farther, or it would step back and on by turns */
#define FIRE_COMES_M 2.5f /* and so far the front comes to meet it while it stops */
#define BACKS_MPS 1.1f
#define BACKS_MOST_MPS 2.2f /* the nearer they are the faster */
#define BACKS_OVER_M 2.0f /* that ground has to be free behind it */

/* the tightest arc that each pace can go, and how fast it gathers speed in it; by eye */
static const float TIGHTEST_M[HORSE_PACES] = { 1.6f, 3.2f, 6.0f, 15.0f };
static const float GATHERS_MPS2[HORSE_PACES] = { 1.1f, 1.7f, 2.2f, 2.8f };

typedef struct {
    float speed_mps, way_rad;
    bool turns; /* it wants to look that way even if it stands */
} HorseWish;

static HorseWish towards(const Horse *horse, Vec2 to_m, float speed_mps) {
    const Vec2 way = vec2_sub(to_m, horse_at(horse));
    return (HorseWish){ speed_mps, atan2f(way.y, way.x), true };
}

static HorseWish wish_of(const Horse *horse) {
    const HorseWish still = { 0, horse->walker.heading_rad, false };
    const float left_m = vec2_len(vec2_sub(horse->goal_m, horse_at(horse)));
    switch (horse->mood) {
    case HORSE_GRAZES: /* a step or two, nose down */
        return (HorseWish){ fmodf(horse->mood_s, 7) > 5.2f ? NIBBLES_MPS : 0,
                            horse->walker.heading_rad, false };
    case HORSE_WANDERS: return towards(horse, horse->goal_m, 1.1f);
    case HORSE_DRINKS: {
        const float gap_m = vec2_len(vec2_sub(horse->drink_m, horse_at(horse)));
        return gap_m > 0.25f ? towards(horse, horse->drink_m, fminf(1.1f, 0.3f + gap_m))
                             : (HorseWish){ 0, horse->drink_rad, true };
    }
    case HORSE_COMES: {
        const float way_m = HORSE_WAY_APART_M * (float)(horse->way.count - horse->way.next);
        const float gap_m = fmaxf(left_m + way_m - COMES_TO_M, 0);
        const float speed_mps = gap_m > 22 ? HORSE_SPEEDS[HORSE_CANTER].usual_mps
                                : gap_m > 7 ? HORSE_SPEEDS[HORSE_TROT].usual_mps
                                            : fminf(0.25f + 0.4f * gap_m, 1.4f);
        /* between trunks it sees only the next point, and goes no faster than it can turn there */
        const float turns_mps = way_m > 0 ? 1 + TURNS_THERE_PER_S * left_m : speed_mps;
        return towards(horse, horse->goal_m, gap_m > 0 ? fminf(speed_mps, turns_mps) : 0);
    }
    case HORSE_SHIES: {
        const Vec2 away = vec2_sub(horse_at(horse), horse->feared_m);
        const bool runs = horse->mood_s < 0.7f * horse->until_s;
        return (HorseWish){ runs ? HORSE_SPEEDS[HORSE_CANTER].fastest_mps : 0,
                            runs ? atan2f(away.y, away.x) : horse->walker.heading_rad, runs };
    }
    case HORSE_PARADES:
        return towards(horse, horse->goal_m, HORSE_SPEEDS[horse->rein.pace - 1].usual_mps);
    case HORSE_RIDDEN: {
        const float asked_mps =
            horse->rein.pace > 0 ? HORSE_SPEEDS[horse->rein.pace - 1].usual_mps : 0;
        return (HorseWish){ asked_mps + 1.5f * horse->alarm * (asked_mps > 0), horse->rein.way_rad,
                            asked_mps > 0 };
    }
    case HORSE_LISTENS:
    case HORSE_WAITS: break;
    }
    return still;
}

float horse_water_over(const HorseSurroundings *around, Vec2 at) {
    const MappedLand land = around->land;
    return land.biomes->biome ? biomes_water_level_m(land.biomes, land.terrain, at) -
                                    terrain_height(land.terrain, at.x, at.y)
                              : 0;
}

static WayAhead what_bars(const Horse *horse, const HorseSurroundings *around) {
    return (WayAhead){ around->land.terrain, around->colliders, 0.45f, STEEPEST, DEEPEST_M,
                       STEPS_OVER_M, true, horse->body.pos.z };
}

bool horse_can_go(const Horse *horse, const HorseSurroundings *around, Vec2 to_m) {
    const WayAhead way = what_bars(horse, around);
    const Vec2 off = vec2_sub(to_m, horse_at(horse));
    const int32_t metres = (int32_t)vec2_len(off);
    for (int32_t i = 1; i <= metres; i++) {
        const float part = (float)i / (float)metres;
        if (horse_water_over(around, vec2_lerp(horse_at(horse), to_m, part)) > WADES_GLADLY_M) {
            return false;
        }
    }
    return way_is_free(&way, horse_at(horse), vec2_norm(off), vec2_len(off));
}

/* A trunk or a bucket that it is too slow to leap over, and too fast to step over. The way close
 * beside it; its own way when there is none, or nothing lies there. */
static Vec2 round_low_things(const Horse *horse, const HorseSurroundings *around, Vec2 along,
                             bool *out_barred) {
    const WayAhead way = what_bars(horse, around);
    static const float TURNS[] = { 0, ROUND_LOW_RAD, -ROUND_LOW_RAD };
    *out_barred = false;
    for (int32_t i = 0; i < 3; i++) {
        const Vec2 there = vec2_rot(along, TURNS[i]);
        HorseHurdle low;
        const bool lies = horse_find_hurdle(horse, around, there, STANDS_OFF_M + 1, &low) &&
                          low.up_m > 0 && low.up_m <= LOW_M && low.to_m - low.from_m < STANDS_OFF_M;
        if (!lies && (i == 0 || way_is_free(&way, horse_at(horse), there, STANDS_OFF_M + 1))) {
            return there;
        }
    }
    *out_barred = true;
    return along;
}

/* off: from the flames to the horse, as flames_way_off gives it; way: a unit vector */
static bool is_before(Vec2 off, Vec2 way) {
    return vec2_dot(off, way) < -0.5f * vec2_len(off);
}

static bool fire_bars(const Horse *horse, const HorseSurroundings *around, Vec2 way, float far_m) {
    const Vec2 at = horse_at(horse), there = vec2_add(at, vec2_scale(way, far_m + FIRE_COMES_M));
    return around->flames.grass &&
           (grass_fire_bars(around->flames.grass, at, there) ||
            is_before(flames_way_off(&around->flames, at, STOPS_BEFORE_FIRE_M), way));
}

/* Under her it does not wait for flames to reach it: from those before it it steps back, and from
 * others, or when it cannot, it trots off. False: none are near. */
static bool shuns_fire(const Horse *horse, const HorseSurroundings *around, HorseWish *out) {
    if (!around->flames.grass || horse->mood != HORSE_RIDDEN) {
        return false;
    }
    const Vec2 at = horse_at(horse);
    const float near_m = horse->walker.speed_mps < 0 ? BACKS_TO_M : BACKS_FROM_FIRE_M;
    const Vec2 off = flames_way_off(&around->flames, at, near_m);
    if (vec2_len(off) == 0) {
        return false;
    }
    const float heading = horse->walker.heading_rad;
    const Vec2 ahead = { cosf(heading), sinf(heading) };
    const Vec2 back = vec2_sub(at, vec2_scale(ahead, BACKS_OVER_M));
    const float backs_mps = fminf(BACKS_MPS * BACKS_TO_M / vec2_len(off), BACKS_MOST_MPS);
    const bool can_back = is_before(off, ahead) && horse_water_over(around, back) < WADES_GLADLY_M &&
                          !grass_fire_bars(around->flames.grass, at, back);
    *out = can_back
               ? (HorseWish){ -backs_mps, heading, false }
               : (HorseWish){ HORSE_SPEEDS[HORSE_TROT].usual_mps, atan2f(off.y, off.x), true };
    return true;
}

/* It looks as far as it needs to stop. Round what is in its way it finds a way itself; where there
 * is none it stands. slides: it has begun to, in the step before. */
static HorseWish avoid(Horse *horse, const HorseSurroundings *around, HorseWish wish, bool slides) {
    if (wish.speed_mps <= 0) {
        return wish;
    }
    const float goes_mps = horse->walker.speed_mps;
    float ahead_m = STANDS_OFF_M + goes_mps * goes_mps / (2 * BRAKES_MPS2);
    if (horse->mood == HORSE_COMES) { /* what is behind the next point is not in its way */
        ahead_m = fminf(ahead_m, fmaxf(vec2_len(vec2_sub(horse->goal_m, horse_at(horse))), 1));
    }
    const WayAhead way = what_bars(horse, around);
    const Vec2 wants = { cosf(wish.way_rad), sinf(wish.way_rad) };
    if (horse->jump.is_sure && !fire_bars(horse, around, wants, ahead_m)) {
        return (HorseWish){ .speed_mps = wish.speed_mps, .way_rad = horse->walker.heading_rad };
    }
    Vec2 clear = steer_clear(&way, horse_at(horse), wants, ahead_m);
    bool lies_low = false;
    const bool is_fast =
        horse->mood == HORSE_RIDDEN && goes_mps > (slides ? 0.2f : SLIDES_FROM_MPS);
    if (is_fast) {
        clear = round_low_things(horse, around, clear, &lies_low);
    }
    const Vec2 there = vec2_add(horse_at(horse), vec2_scale(clear, fminf(ahead_m, 5)));
    const bool has_no_way = clear.x == wants.x && clear.y == wants.y &&
                            !way_is_free(&way, horse_at(horse), wants, ahead_m);
    const float slides_m = STANDS_OFF_M + goes_mps * goes_mps / (2 * SLIDES_MPS2);
    const bool is_across = has_no_way || lies_low || vec2_dot(clear, wants) < REFUSES_FROM_COS;
    if (is_fast && is_across) {
        /* it goes on until it has to, and then sits down on its haunches */
        horse->jump.refuses = lies_low || !way_is_free(&way, horse_at(horse), wants, slides_m);
        return (HorseWish){ horse->jump.refuses ? 0 : wish.speed_mps, wish.way_rad, wish.turns };
    }
    const bool is_barred =
        has_no_way || horse_water_over(around, there) > DEEPEST_M || fire_bars(horse, around, clear, ahead_m);
    return (HorseWish){ is_barred ? 0 : wish.speed_mps, atan2f(clear.y, clear.x), wish.turns };
}

static void change_pace(Horse *horse, float asked_mps) {
    const float goes_mps = horse->walker.speed_mps;
    const HorsePace before = horse->pace;
    if (asked_mps > goes_mps && horse->pace < HORSE_GALLOP &&
        goes_mps > HORSE_SPEEDS[horse->pace + 1].slowest_mps + 0.1f &&
        asked_mps > HORSE_SPEEDS[horse->pace].fastest_mps) {
        horse->pace++;
    } else if (horse->pace > HORSE_WALK && goes_mps < HORSE_SPEEDS[horse->pace].slowest_mps) {
        horse->pace--;
    }
    /* it strikes off, and changes, on the lead of the curve */
    const float turns = horse->walker.turn_radps, leans = horse->gait.lean_rad.at;
    if (before < HORSE_CANTER && fabsf(turns) > 0.02f) {
        horse->leads_left = turns > 0;
    } else if (fabsf(leans) > CHANGES_LEAD_RAD) {
        horse->leads_left = leans < 0;
    }
}

static void turn(Horse *horse, HorseWish wish, float dt_s) {
    Stepper *walker = &horse->walker;
    const float goes_mps = walker->speed_mps;
    const float gap = remainderf(wish.way_rad - walker->heading_rad, TAU_F);
    const float by_arc = fminf(goes_mps / TIGHTEST_M[horse->pace], HOLDS_MPS2 / fmaxf(goes_mps, 1));
    const float most = fmaxf(by_arc, goes_mps < 0.5f ? SPOT_RADPS : 0);
    /* no quicker than it can end the turn again */
    const float ends = sqrtf(2 * TURN_EASES_RADPS2 * 0.7f * fabsf(gap));
    const float wants = wish.turns ? copysignf(fminf(most, ends), gap) : 0;
    const float change = TURN_EASES_RADPS2 * dt_s;
    walker->turn_radps += clampf(wants - walker->turn_radps, -change, change);
    walker->heading_rad = remainderf(walker->heading_rad + walker->turn_radps * dt_s, TAU_F);
}

/* It does not set a hoof on a floor that gives way: it stops before the bridge and throws up its
 * head. */
static bool refuses_deck(const Horse *horse, const HorseSurroundings *around, HorseWish wish) {
    const Vec2 way = { cosf(wish.way_rad), sinf(wish.way_rad) };
    const float brakes_m = horse->walker.speed_mps * horse->walker.speed_mps / (2 * BRAKES_MPS2);
    for (float ahead_m = 0; ahead_m < DECK_STOPS_M + brakes_m && wish.speed_mps > 0; ahead_m += 0.3f) {
        const Vec2 at = vec2_add(horse_at(horse), vec2_scale(way, ahead_m));
        if (rope_bridge_floor_m(around->colliders->deck, (Vec3){ at.x, at.y, horse->body.pos.z }) >
            -INFINITY) {
            return true;
        }
    }
    return false;
}

void horse_go(Horse *horse, const HorseSurroundings *around) {
    Entity *body = &horse->body;
    Stepper *walker = &horse->walker;
    HorseWish wish;
    const float stops_m = walker->speed_mps * walker->speed_mps / (2 * BRAKES_MPS2);
    horse_jump_look(horse, around, STANDS_OFF_M + LOOKS_PAST_M + stops_m);
    if (horse->jump.does == HORSE_JUMP_FLIES) {
        horse_jump_fly(horse, around);
        return;
    }
    const bool has_refused = horse->jump.refuses;
    horse->jump.refuses = false;
    if (!shuns_fire(horse, around, &wish)) {
        wish = wish_of(horse);
        if (refuses_deck(horse, around, wish)) {
            wish.speed_mps = 0;
            horse->alarm = 1;
        } else {
            wish = avoid(horse, around, wish, has_refused);
        }
    }
    if (has_refused && !horse->jump.refuses) { /* it stands, until she asks again */
        horse->rein.pace = 0;
        wish.speed_mps = 0;
    }
    const float depth_m = fmaxf(horse_water_over(around, horse_at(horse)), 0);
    const float off = fabsf(remainderf(wish.way_rad - walker->heading_rad, TAU_F));
    /* what lies far to its side it takes slower */
    const float slower_mps = wish.speed_mps * lerpf(1, 0.55f, smoothf(0.6f, 2, off));
    /* but a curve alone is no reason to fall out of its pace */
    const float keeps_mps = HORSE_SPEEDS[horse->pace].slowest_mps + 0.4f;
    float asked_mps = fmaxf(slower_mps, fminf(wish.speed_mps, keeps_mps));
    const float in_water_mps = lerpf(HORSE_SPEEDS[HORSE_GALLOP].fastest_mps, HORSE_SPEEDS[HORSE_WALK].fastest_mps,
                                     smoothf(HORSE_WADES_FAST_M, WALKS_FROM_M, depth_m));
    asked_mps = fminf(asked_mps, in_water_mps * (1 - SLOWED_PER_M * depth_m));
    turn(horse, wish, around->dt_s);
    const float missing = asked_mps - walker->speed_mps;
    const float brakes_mps2 = horse->jump.refuses ? SLIDES_MPS2 : BRAKES_MPS2;
    walker->speed_mps += clampf(missing, -brakes_mps2 * around->dt_s,
                                GATHERS_MPS2[horse->pace] * around->dt_s);
    change_pace(horse, asked_mps);
    const Vec2 vel = walker_vel(walker);
    body->vel = (Vec3){ vel.x, vel.y, body->grounded ? 0 : body->vel.z };
    entity_step(body, &(EntitySurroundings){ around->land.terrain, around->colliders }, around->dt_s);
    walker->at_m = horse_at(horse);
    /* a wall takes the speed that led into it; only from fire does it go backwards */
    const Vec2 along = { cosf(walker->heading_rad), sinf(walker->heading_rad) };
    walker->speed_mps =
        fmaxf(body->vel.x * along.x + body->vel.y * along.y, fminf(wish.speed_mps, 0));
}
