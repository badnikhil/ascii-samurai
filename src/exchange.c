#include "exchange.h"

#include <string.h>

#include "exchange_clips.h"
#include "fight_shapes.h"

#define BEGINS_S 0.45f /* he is just coming into the picture */
#define HER_PART 0.52f /* so far along her blade it takes his: as in the recording */
#define HIS_PART 0.63f
#define STOPS_S 0.07f /* what a hard blow does to time */
#define FLASHES_FROM_MPS 9.0f
/* the eye: beside them, low, at the height of the breast */
#define EYE_UP_M 0.22f /* and LOOK_HEIGHT_M (orbit.c) */
#define EYE_FAR_M 6.6f
#define EYE_AHEAD_M 0.35f
#define EYE_PITCH_RAD 0.035f
#define EYE_BESIDE_RAD 1.85f /* from her way to the right: a little from before her */
#define EYE_PER_S 90.0f
#define SHAKE_M 0.035f
#define SHAKE_HZ 13.0f
#define SHAKE_FADES_S 0.10f

typedef enum { SHE, HE } Who;

static void place_him(Exchange *exchange, const Terrain *terrain, Vec2 place);

bool exchange_begin(Exchange *exchange, const Terrain *terrain, Vec2 place, float way_rad) {
    exchange_free(exchange);
    if (!exchange_make_cut(&exchange->cut) || !exchange_make_parry(&exchange->parry)) {
        exchange_free(exchange);
        return false;
    }
    exchange->build[SHE] = HER_BUILD;
    exchange->build[HE] = bandit_build(BANDIT_THROWER);
    exchange->way_rad = way_rad;
    exchange->shakes_s = 1e3f;
    exchange->runs = true;
    place_him(exchange, terrain, place);
    return true;
}

void exchange_free(Exchange *exchange) {
    clip_free(&exchange->cut);
    clip_free(&exchange->parry);
    memset(exchange, 0, sizeof *exchange);
}

static KatanaPose sword_at(ClipActor actor, float in_s, const Terrain *terrain) {
    Skeleton body;
    KatanaPose sword;
    clip_actor_step(&actor, in_s);
    clip_actor_pose(&actor, terrain, &body, &sword);
    return sword;
}

/* Where his blade must be in that moment she tells by hers. He is moved over the ground until it is
 * there, and what then is left in height his hands give. */
static void place_him(Exchange *exchange, const Terrain *terrain, Vec2 place) {
    clip_actor_begin(&exchange->she, &exchange->build[SHE], &exchange->parry, 0, place,
                     exchange->way_rad);
    clip_actor_begin(&exchange->he, &exchange->build[HE], &exchange->cut, 0, place,
                     exchange->way_rad + PI_F);
    /* the clips look along x at first: hips may face aside */
    exchange->she.now.turn_rad = exchange->way_rad;
    exchange->he.now.turn_rad = exchange->way_rad + PI_F;
    const KatanaPose hers = sword_at(exchange->she, EXCHANGE_MEETS_S, terrain);
    const KatanaPose his = sword_at(exchange->he, EXCHANGE_MEETS_S, terrain);
    const float blade_m = bandit_blade_m(BANDIT_THROWER);
    const Vec3 on_hers = vec3_add(hers.guard, vec3_scale(hers.axes.fwd, HER_PART * BLADE_M));
    const Vec3 on_his = vec3_add(his.guard, vec3_scale(his.axes.fwd, HIS_PART * blade_m));
    /* edge on edge, not in it: his lies on that side of hers from which he came */
    Vec3 apart = vec3_norm(vec3_cross(hers.axes.fwd, his.axes.fwd));
    apart = apart.z < 0 ? vec3_scale(apart, -1) : apart;
    const float thick_m = BLADE_HALF_HIGH_M + BLADE_HALF_THICK_M;
    const Vec3 to = vec3_add(on_hers, vec3_scale(apart, thick_m));
    const Vec3 lacks = vec3_sub(to, on_his);
    exchange->he.now.at = vec2_add(place, (Vec2){ lacks.x, lacks.y });
    exchange->he.hands_m = (Vec3){ 0, 0, lacks.z };
    clip_actor_step(&exchange->she, BEGINS_S);
    clip_actor_step(&exchange->he, BEGINS_S);
    exchange->time_s = BEGINS_S;
    exchange->met = to;
    /* the middle between them is the middle of the picture */
    const Vec2 aside = { EYE_AHEAD_M * cosf(exchange->way_rad),
                         EYE_AHEAD_M * sinf(exchange->way_rad) };
    const Vec2 at = vec2_add((Vec2){ to.x, to.y }, aside);
    exchange->place = (Vec3){ at.x, at.y, terrain_height(terrain, at.x, at.y) };
}

static void show_her(const Exchange *exchange, const Terrain *terrain, const HerParts *her,
                     float dt_s) {
    KatanaPose sword;
    skeleton_begin_step(her->body);
    clip_actor_pose(&exchange->she, terrain, her->body, &sword);
    const Vec3 way = vec3_sub(katana_tip(&sword), her->sword->sweep.tip);
    her->sword->channel[SWORD_RIGHT] = 1;
    hero_sword_follow(her->sword, her->body, sword.guard, &sword.axes,
                      vec3_len(way) > FLASHES_FROM_MPS * dt_s);
}

static void show_him(const Exchange *exchange, const Terrain *terrain, Bandits *bandits) {
    Bandit *man = &bandits->all[0];
    bandits->count = 1;
    man->kind = BANDIT_THROWER;
    skeleton_begin_step(&man->body);
    man->sword_prev[SIDE_RIGHT] = man->sword[SIDE_RIGHT];
    clip_actor_pose(&exchange->he, terrain, &man->body, &man->sword[SIDE_RIGHT]);
    man->has_sword[SIDE_RIGHT] = true;
    man->grip[SIDE_LEFT] = man->grip[SIDE_RIGHT] = 1;
    bandits_wear_sheath(man);
}

void exchange_step(Exchange *exchange, const Terrain *terrain, const HerParts *her,
                   Bandits *bandits, float dt_s) {
    exchange->rings = false;
    exchange->shakes_s += dt_s;
    exchange->stands_still_s -= dt_s;
    if (exchange->stands_still_s <= 0) {
        const float was_s = exchange->time_s;
        exchange->time_s += dt_s;
        clip_actor_step(&exchange->she, dt_s);
        clip_actor_step(&exchange->he, dt_s);
        if (was_s < EXCHANGE_MEETS_S && exchange->time_s >= EXCHANGE_MEETS_S) {
            exchange->rings = true;
            exchange->shakes_s = 0;
            exchange->stands_still_s = STOPS_S;
        }
    }
    show_her(exchange, terrain, her, dt_s);
    show_him(exchange, terrain, bandits);
}

/* It stands still beside them; only a blow shakes it. */
DuelView exchange_view(const Exchange *exchange) {
    const float t = exchange->shakes_s;
    const float up_m = SHAKE_M * expf(-t / SHAKE_FADES_S) * cosf(TAU_F * SHAKE_HZ * t);
    const Vec3 *place = &exchange->place;
    return (DuelView){ { place->x, place->y, place->z + EYE_UP_M + up_m },
                       exchange->way_rad + EYE_BESIDE_RAD,
                       EYE_PITCH_RAD,
                       EYE_FAR_M,
                       EYE_PER_S };
}
