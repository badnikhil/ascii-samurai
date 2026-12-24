#include "villagers.h"

#include <string.h>

#include "fnv.h"
#include "hero.h"
#include "physics_constants.h"
#include "villager_load.h"

#define RADIUS_M 0.21f
/* So far from her nobody sees them: the camera stands 40 m off at most. */
#define SLEEP_M 90.0f
#define WAKE_M 80.0f
#define NOTICE_M 6.0f  /* they look at her */
#define ANSWER_M 9.0f  /* they see her bow */
#define ANSWER_S 0.35f /* a person's time to react to what he did not expect, and some more */
#define AWAY_M 4.0f    /* from a drawn sword */
#define SAFE_M 5.0f
#define BACK_MPS 0.9f
#define ROOM_M 1.6f     /* from here on they give way to each other */
#define KEEP_OFF_M 0.8f /* and nobody comes nearer than this by himself */
#define ASIDE 0.9f      /* of the pace, to the left: as those pass who wear a sword on that side */
#define PUSH_MPS2 1.6f  /* of the feet, in everyday walking */
#define CATCH_MPS2 3.0f /* and of those who fight for their balance; both not measured */
#define FELT_MPS 0.35f  /* a jolt that puts them off their stride */
#define STEADY_MPS 0.15f
#define TURN_RADPS 2.5f
#define TURN_EASE_S 0.25f
#define NEAR_POINT_M 1.0f
#define STOOP_S 1.1f
#define BOW_RAD 0.62f
#define SPREAD 0.03f /* of the stature, from one to the next */
#define HEAD_TURN_MAX_RAD (PI_F / 3)

/* Men of the Edo time were 1.57 m tall, women 1.45 m (Hiramoto 1972, from their bones); an old man
 * has lost some of it. The masses are those of a body mass index of 21 and, for the load, a pole
 * with two full baskets of 13 kg each. Paces, steps and the lean are taste, guided by how much the
 * old and the laden slow down. */
typedef struct {
    float stature_m, mass_kg, load_kg;
    float shoulders, hips; /* times hers */
    float pace_mps, step;
    float lean, sink_m; /* tangent, forward; and how far the knees stay bent */
    float bow;          /* of BOW_RAD */
    float work_bow_rad, work_sink_m;
} Person;

static const Person PEOPLE[VILLAGER_KINDS] = {
    [VILLAGER_ELDER] = { 1.52f, 48, 1, 1.02f, 0.94f, 0.72f, 0.74f, 0.24f, 0.012f, 0.7f, 0.12f, 0 },
    [VILLAGER_WOMAN] = { 1.47f, 45, 9, 0.98f, 1.0f, 1.12f, 0.90f, 0.09f, 0.004f, 1, 0.75f, 0.22f },
    [VILLAGER_FARMER] = { 1.58f, 53, 28, 1.14f, 0.94f, 1.05f, 0.82f, 0.05f, 0.008f, 0.8f, 0.2f,
                          0.30f },
};

typedef struct {
    Vec2 to; /* a unit vector */
    float m;
} Way;

static void sleep_or_wake(Villagers *all, Villager *v, const VillagersAround *around);
static void make_up_for(Villagers *all, Villager *v, const VillagersAround *around);
static void notice_her(Villager *v, const VillagersAround *around);
static void choose_next(Villagers *all, Villager *v);
static void look_about(Villagers *all, Villager *v, const VillagersAround *around);
static Vec2 wanted(const Villagers *all, Villager *v, const VillagersAround *around);
static Vec2 along_path(Villager *v, float slope_pace);
static void next_point(Villager *v);
static int32_t nearest_point(const VillagerPath *path, Vec2 at_m);
static Vec2 with_room(const Villagers *all, const Villager *v, const HerSigns *her, Vec2 vel);
static Vec2 room_from(const Villager *v, Vec3 other, Vec2 vel);
static void turn(Villager *v, const HerSigns *her, Vec2 vel, float dt_s);
static Way way_to(const Villager *v, Vec3 to);
static HeroMotion motion_of(const Villager *v);

float villager_mass_kg(VillagerKind kind) {
    return PEOPLE[kind].mass_kg + PEOPLE[kind].load_kg;
}

void villagers_init(Villagers *v, uint32_t seed) {
    memset(v, 0, sizeof *v);
    rng_seed(&v->rng, seed);
}

bool villagers_add(Villagers *all, const VillagerSpawn *spawn, const VillagersAround *around) {
    if (all->count == VILLAGERS_MAX) {
        return false;
    }
    const Person *who = &PEOPLE[spawn->kind];
    Villager *v = &all->all[all->count];
    memset(v, 0, sizeof *v);
    const float stature_m = who->stature_m * (1 + rng_range(&all->rng, -SPREAD, SPREAD));
    v->kind = spawn->kind;
    v->build = body_build_scaled(&HER_BUILD, stature_m / STATURE_M);
    v->build.half_shoulders_m *= who->shoulders;
    v->build.half_hips_m *= who->hips;
    v->build.step = who->step;
    v->body = (Entity){ .radius_m = RADIUS_M, .height_m = stature_m, .wade_depth_m = 0.5f };
    const Vec2 at = spawn->at_m;
    entity_place(&v->body,
                 (Vec3){ at.x, at.y, terrain_height(around->ground.terrain, at.x, at.y) });
    v->body.grounded = true;
    v->set_out = v->body;
    v->heading_rad = v->facing_rad = spawn->heading_rad;
    v->path = spawn->path;
    v->along = rng_unit(&all->rng) < 0.5f ? 1 : -1;
    v->next = nearest_point(&spawn->path, at);
    v->answer_s = -1;
    v->left_s = rng_range(&all->rng, 1, 6);
    v->id = hero_body_add(around->bodies, &v->body, villager_mass_kg(v->kind));
    if (v->id == BODY_NONE) {
        return false;
    }
    const HeroMotion motion = motion_of(v);
    hero_gait_stand_as(&v->gait, &v->build, &motion, around->ground.terrain);
    villager_load_take(v, around->ground.terrain);
    all->count++;
    return true;
}

void villagers_walk(Villagers *all, const VillagersAround *around) {
    const float dt_s = around->dt_s;
    for (int32_t i = 0; i < all->count; i++) {
        Villager *v = &all->all[i];
        sleep_or_wake(all, v, around);
        if (v->sleeps) {
            v->slept_s += dt_s;
            continue;
        }
        notice_her(v, around);
        look_about(all, v, around);
        v->left_s -= dt_s;
        if (v->left_s <= 0 && v->does < VILLAGER_BACKS_OFF) {
            choose_next(all, v);
        }
        const Vec2 aim = wanted(all, v, around);
        const Vec2 was = v->vel_mps, miss = vec2_sub(aim, was);
        const float gap = vec2_len(miss);
        const float most = (v->does == VILLAGER_STUMBLES ? CATCH_MPS2 : PUSH_MPS2) * dt_s;
        v->vel_mps = gap > most ? vec2_add(v->vel_mps, vec2_scale(miss, most / gap)) : aim;
        v->accel_mps2 = vec2_scale(vec2_sub(v->vel_mps, was), 1 / dt_s);
        turn(v, &around->her, v->vel_mps, dt_s);
        const float down = v->does == VILLAGER_WORKS && vec2_len(v->vel_mps) < HERO_STILL_MPS;
        v->stoop = clampf(v->stoop + (down > 0 ? dt_s : -dt_s) / STOOP_S, 0, 1);
        v->body.vel.x = v->vel_mps.x;
        v->body.vel.y = v->vel_mps.y;
        v->set_out = v->body;
        entity_step(&v->body, &around->ground, dt_s);
        hero_body_carry((HeroBody){ around->bodies, v->id }, &v->body, dt_s);
    }
}

/* A jolt is what the others did to him, not a wall: his own way is counted before it. */
void villagers_feel(Villagers *all, const VillagersAround *around) {
    for (int32_t i = 0; i < all->count; i++) {
        Villager *v = &all->all[i];
        if (v->sleeps) {
            continue;
        }
        const Vec2 meant = { v->body.vel.x, v->body.vel.y };
        const HeroSetOut from = { v->set_out, around->ground, around->dt_s };
        hero_body_feel((HeroBody){ around->bodies, v->id }, &v->body, &from);
        const Vec2 vel = { v->body.vel.x, v->body.vel.y };
        const Vec2 jolt = vec2_sub(vel, meant);
        v->accel_mps2 = vec2_add(v->accel_mps2, vec2_scale(jolt, 1 / around->dt_s));
        const float push = vec2_len(v->accel_mps2);
        if (push > GRAVITY_MPS2) {
            v->accel_mps2 = vec2_scale(v->accel_mps2, GRAVITY_MPS2 / push);
        }
        if (vec2_len(jolt) > FELT_MPS) {
            v->does = VILLAGER_STUMBLES;
            v->bow.hold_s = 0;
        }
        v->vel_mps = vel;
    }
}

void villagers_pose(Villagers *all, const VillagersAround *around) {
    for (int32_t i = 0; i < all->count; i++) {
        Villager *v = &all->all[i];
        const Person *who = &PEOPLE[v->kind];
        if (v->sleeps) {
            continue;
        }
        const float down = v->stoop * v->stoop * (3 - 2 * v->stoop);
        v->gait.stance = (HeroStance){
            .lean = who->lean,
            .sink_m = who->sink_m + who->work_sink_m * down,
            .steady = v->kind == VILLAGER_FARMER ? 0.8f : 0,
            .bow_rad = fmaxf(hero_bow_rad(&v->bow, BOW_RAD * who->bow), who->work_bow_rad * down),
        };
        const HeroMotion motion = motion_of(v);
        hero_gait_step(&v->gait, &motion, around->ground.terrain, around->dt_s);
        villager_load_step(v, around->ground.terrain, around->dt_s);
    }
}

uint32_t villagers_hash(const Villagers *all) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &all->count, sizeof all->count);
    hash = fnv1a_bytes(hash, &all->rng.state, sizeof all->rng.state);
    for (int32_t i = 0; i < all->count; i++) {
        const Villager *v = &all->all[i];
        const int32_t whole[] = { (int32_t)v->kind, v->id,     v->next,         v->along,
                                  (int32_t)v->does, v->sleeps, v->body.grounded };
        const float parts[] = {
            v->body.pos.x, v->body.pos.y,  v->body.pos.z,  v->body.vel.x, v->body.vel.y,
            v->body.vel.z, v->left_s,      v->look_left_s, v->look_rad,   v->vel_mps.x,
            v->vel_mps.y,  v->heading_rad, v->facing_rad,  v->bow.depth,  v->bow.hold_s,
            v->answer_s,   v->stoop,       v->slept_s,     v->load.swing,
        };
        const Vec3 held[] = { v->load.grip,          v->load.foot,      v->load.lifted,
                              v->load.basket[0],     v->load.basket[1], v->load.prev_basket[0],
                              v->load.prev_basket[1] };
        hash = fnv1a_bytes(hash, whole, sizeof whole);
        hash = fnv1a_bytes(hash, parts, sizeof parts);
        hash = fnv1a_bytes(hash, held, sizeof held);
        const uint32_t gait = hero_gait_hash(&v->gait);
        hash = fnv1a_bytes(hash, &gait, sizeof gait);
    }
    return hash;
}

static void sleep_or_wake(Villagers *all, Villager *v, const VillagersAround *around) {
    const float far_m = around->her.is_there ? way_to(v, around->her.pos).m : 0;
    if (!v->sleeps && far_m > SLEEP_M) {
        v->sleeps = true;
        v->slept_s = 0;
        v->body.vel = (Vec3){ 0, 0, 0 };
        v->vel_mps = (Vec2){ 0, 0 };
        v->body.prev = v->body.pos;
        hero_body_carry((HeroBody){ around->bodies, v->id }, &v->body, around->dt_s);
    } else if (v->sleeps && far_m < WAKE_M) {
        make_up_for(all, v, around);
    }
}

/* What he did while nobody looked, an occupation at a time, then he stands where that led him. */
static void make_up_for(Villagers *all, Villager *v, const VillagersAround *around) {
    float left_s = v->slept_s;
    Vec2 at = { v->body.pos.x, v->body.pos.y };
    while (left_s > 0) {
        const float this_s = fminf(left_s, fmaxf(v->left_s, 0));
        float go_m = v->does == VILLAGER_WALKS ? this_s * PEOPLE[v->kind].pace_mps : 0;
        while (go_m > 0) {
            const Vec2 to = v->path.points[v->next], miss = vec2_sub(to, at);
            const float gap_m = vec2_len(miss);
            if (gap_m > go_m) {
                at = vec2_add(at, vec2_scale(miss, go_m / gap_m));
                v->heading_rad = atan2f(miss.y, miss.x);
                break;
            }
            at = to;
            go_m -= fmaxf(gap_m, 0.01f); /* two points in one place must not hold him for ever */
            next_point(v);
        }
        left_s -= this_s;
        v->left_s -= this_s;
        if (left_s > 0) {
            choose_next(all, v);
        }
    }
    v->sleeps = false;
    v->facing_rad = v->heading_rad;
    v->bow = (HeroBow){ 0 };
    entity_place(&v->body,
                 (Vec3){ at.x, at.y, terrain_height(around->ground.terrain, at.x, at.y) });
    v->body.grounded = true;
    const HeroMotion motion = motion_of(v);
    hero_gait_stand_as(&v->gait, &v->build, &motion, around->ground.terrain);
    villager_load_take(v, around->ground.terrain);
}

/* the sword first, then his balance, then manners */
static void notice_her(Villager *v, const VillagersAround *around) {
    const HerSigns *her = &around->her;
    const float far_m = her->is_there ? way_to(v, her->pos).m : INFINITY;
    if (v->does == VILLAGER_STUMBLES) {
        if (vec2_len(v->vel_mps) > STEADY_MPS) {
            return;
        }
        v->does = VILLAGER_STANDS;
        v->left_s = 2;
    }
    if (her->armed && far_m < AWAY_M) {
        v->does = VILLAGER_BACKS_OFF;
    } else if (v->does == VILLAGER_BACKS_OFF && (!her->armed || far_m > SAFE_M + 3)) {
        v->does = VILLAGER_STANDS;
        v->left_s = 3;
    }
    if (her->bows && far_m < ANSWER_M && v->answer_s < 0 && v->bow.depth <= 0 &&
        v->does != VILLAGER_BACKS_OFF) {
        v->answer_s = ANSWER_S;
        v->does = VILLAGER_STANDS;
        v->left_s = fmaxf(v->left_s, 4);
    }
    /* he turns to her first, and does not bow to the air beside her */
    const float off = far_m < ANSWER_M ? way_to(v, her->pos).to.x * cosf(v->heading_rad) +
                                             way_to(v, her->pos).to.y * sinf(v->heading_rad)
                                       : 1;
    if (v->answer_s >= 0 && (v->answer_s > around->dt_s || off > 0.9f)) {
        v->answer_s -= around->dt_s;
        if (v->answer_s < 0) {
            hero_bow_begin(&v->bow);
        }
    }
    hero_bow_step(&v->bow, v->does == VILLAGER_STANDS, around->dt_s);
}

static void choose_next(Villagers *all, Villager *v) {
    const float dice = rng_unit(&all->rng);
    if (v->does != VILLAGER_WALKS && v->path.count > 1 && dice < 0.65f) {
        v->does = VILLAGER_WALKS;
        v->left_s = rng_range(&all->rng, 12, 45);
    } else if (v->does != VILLAGER_WORKS && dice < 0.85f) {
        v->does = VILLAGER_WORKS;
        v->left_s = rng_range(&all->rng, 5, 12);
    } else {
        v->does = VILLAGER_STANDS;
        v->left_s = rng_range(&all->rng, 3, 9);
    }
}

static void look_about(Villagers *all, Villager *v, const VillagersAround *around) {
    v->look_left_s -= around->dt_s;
    if (v->look_left_s <= 0) {
        const float most = v->does == VILLAGER_STANDS ? HEAD_TURN_MAX_RAD : 0.3f;
        v->look_left_s = rng_range(&all->rng, 1.2f, 4);
        v->look_rad = rng_range(&all->rng, -most, most);
    }
}

/* over the ground, before his feet limit it */
static Vec2 wanted(const Villagers *all, Villager *v, const VillagersAround *around) {
    const Way her = way_to(v, around->her.pos);
    if (v->does == VILLAGER_STUMBLES) {
        return (Vec2){ 0, 0 };
    }
    if (v->does == VILLAGER_BACKS_OFF) {
        const Vec2 off = vec2_scale(her.to, her.m < SAFE_M ? -BACK_MPS : 0);
        return with_room(all, v, NULL, off);
    }
    Vec2 vel = { 0, 0 };
    if (v->does == VILLAGER_WALKS && v->bow.depth <= 0 && v->stoop <= 0) {
        const Vec2 on = { cosf(v->heading_rad), sinf(v->heading_rad) };
        const Vec3 at = v->body.pos;
        const Terrain *t = around->ground.terrain;
        const float rise = terrain_height(t, at.x + 0.5f * on.x, at.y + 0.5f * on.y) -
                           terrain_height(t, at.x - 0.5f * on.x, at.y - 0.5f * on.y);
        vel = along_path(v, hero_slope_factor(rise));
    }
    return with_room(all, v, around->her.is_there ? &around->her : NULL, vel);
}

/* ponytail: straight to the next point of the path. The steering of the animals (ANI-01) can take
 * this function's place: what it returns is the only thing the rest knows of paths. */
static Vec2 along_path(Villager *v, float slope_pace) {
    const Vec2 to = v->path.points[v->next];
    const Way way = way_to(v, (Vec3){ to.x, to.y, 0 });
    if (way.m < NEAR_POINT_M) {
        next_point(v);
    }
    /* first he turns, then he goes */
    const float ahead = way.to.x * cosf(v->heading_rad) + way.to.y * sinf(v->heading_rad);
    const float pace = PEOPLE[v->kind].pace_mps * slope_pace;
    return vec2_scale(way.to, pace * clampf(0.3f + ahead, 0.15f, 1));
}

static void next_point(Villager *v) {
    if (v->next + v->along < 0 || v->next + v->along >= v->path.count) {
        v->along = -v->along;
    }
    v->next += v->along;
}

static int32_t nearest_point(const VillagerPath *path, Vec2 at_m) {
    int32_t best = 0;
    for (int32_t i = 1; i < path->count; i++) {
        if (vec2_len(vec2_sub(path->points[i], at_m)) <
            vec2_len(vec2_sub(path->points[best], at_m))) {
            best = i;
        }
    }
    return best;
}

static Vec2 with_room(const Villagers *all, const Villager *v, const HerSigns *her, Vec2 vel) {
    Vec2 sum = vel;
    for (int32_t i = 0; i < all->count; i++) {
        if (&all->all[i] != v && !all->all[i].sleeps) {
            sum = vec2_add(sum, room_from(v, all->all[i].body.pos, vel));
        }
    }
    if (her) {
        sum = vec2_add(sum, room_from(v, her->pos, vel));
    }
    const float most = fmaxf(vec2_len(vel), BACK_MPS), speed = vec2_len(sum);
    return speed > most ? vec2_scale(sum, most / speed) : sum;
}

/* to the left past whoever is ahead, and straight away from whoever is too near */
static Vec2 room_from(const Villager *v, Vec3 other, Vec2 vel) {
    const Way way = way_to(v, other);
    const float pace = vec2_len(vel);
    if (way.m >= ROOM_M) {
        return (Vec2){ 0, 0 };
    }
    Vec2 room = { 0, 0 };
    if (pace > 0 && vec2_dot(way.to, vel) > 0.2f * pace) {
        const float aside = ASIDE * (1 - way.m / ROOM_M) + 0.3f;
        room = (Vec2){ -vel.y * aside, vel.x * aside };
    }
    const float near = fmaxf(1 - way.m / KEEP_OFF_M, 0);
    return vec2_sub(room, vec2_scale(way.to, 2 * BACK_MPS * near));
}

static void turn(Villager *v, const HerSigns *her, Vec2 vel, float dt_s) {
    const Way way = way_to(v, her->pos);
    const float to_her = atan2f(way.to.y, way.to.x);
    const bool heeds = v->does == VILLAGER_BACKS_OFF || v->answer_s >= 0 || v->bow.depth > 0;
    float heading = v->heading_rad;
    if (heeds) {
        heading = to_her;
    } else if (v->does == VILLAGER_WALKS && vec2_len(vel) > 0.1f) {
        heading = atan2f(vel.y, vel.x);
    }
    const float gap = remainderf(heading - v->heading_rad, TAU_F);
    const float rate = clampf(gap / TURN_EASE_S, -TURN_RADPS, TURN_RADPS);
    v->turn_radps = rate;
    v->heading_rad = remainderf(v->heading_rad + rate * dt_s, TAU_F);
    const float off = remainderf(to_her - v->heading_rad, TAU_F);
    const bool sees = her->is_there && way.m < NOTICE_M && fabsf(off) < 0.6f * PI_F;
    v->facing_rad =
        v->heading_rad +
        (sees || heeds ? clampf(off, -HEAD_TURN_MAX_RAD, HEAD_TURN_MAX_RAD) : v->look_rad);
}

static Way way_to(const Villager *v, Vec3 to) {
    const Vec2 off = { to.x - v->body.pos.x, to.y - v->body.pos.y };
    const float m = vec2_len(off);
    return m > 1e-4f ? (Way){ vec2_scale(off, 1 / m), m } : (Way){ { 1, 0 }, 0 };
}

static HeroMotion motion_of(const Villager *v) {
    return (HeroMotion){ .pos = v->body.pos,
                         .vel = v->body.vel,
                         .facing_rad = v->facing_rad,
                         .grounded = v->body.grounded,
                         .accel_mps2 = v->accel_mps2,
                         .heading_rad = v->heading_rad,
                         .turn_radps = v->turn_radps };
}
