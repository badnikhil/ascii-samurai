#include "sim_arrows.h"

#include "arrow_village.h"
#include "horse.h"
#include "physics_constants.h"
#include "rotation.h"
#include "sim_grass_fire.h"
#include "sim_jars.h"
#include "sim_roof_fire.h"
#include "sim_screens.h"
#include "sim_splash.h"
#include "sim_wood.h"
#include "village_jars.h"
#include "village_look.h"
#include "village_posts.h"
#include "villager_fire.h"
#include "wood_burn.h"

#define MEETS_MOST 6 /* things in one step: a lantern has two sheets of paper */
#define GOES_ON_M 0.004f
#define SHOT_AT_MOST_S 8.0f

#define TRUNK_KG_PER_M3 500.0f /* living wood, and whatever is said to be only solid */
#define SHAKEN_OFF_M 0.03f /* a piece of wood that has moved so far lets go of it */
#define ON_ROOF_M 1.5f /* over the ground, or it is in a wall or the soil under one */
#define THROUGH_WOOD_M 0.30f   /* TASTE: it goes no deeper into anything than this */
#define PAPER_COSTS_J 0.5f
#define HOLE_M 0.024f /* torn by the head, half across; estimated */
/* TASTE: torn paper takes a hundredth of that push; so one sees it swing */
#define PAPER_SWINGS_RADPS 1.1f
#define STONE_FROM 0.7f /* what gives back so much of a blow is stone */

/* off what it does not stick in */
#define GLANCES_BELOW 0.17f /* the sine of the angle it comes in at: 10 degrees */
#define SKIDS_BELOW 0.07f   /* the same on soil: it runs on through the grass */
#define GIVES_BACK 0.28f
#define SLIDES_ON 0.45f
#define SKID_SHARE 0.3f /* of its energy, that one hears */
#define TUMBLES_RADPS 17.0f
#define SLIPS_RADPS 2.0f /* one that nothing holds any more */
#define LIES_UP_M 0.02f

#define QUIVERS_M 0.055f /* how far its end swings after a shot at full draw */
#define FULL_J 43.0f

#define SINKS_S 1.6f
#define WATER_SLOWS_PER_S 9.0f

#define RAIN_PUTS_OUT 0.6f /* seconds of burning for each second and mm/h */
#define LIGHTS_EVERY_S 0.15f
#define OIL_SPLASHES_S 0.4f /* the rag round its tip is full of it */
#define SMEARS_TWIGS_S 1.3f /* oil stays on dry twigs that it flies through: as so long a touch */
#define LIGHTS_BELOW_M 0.5f /* over the ground: its fire gets into the grass */
#define FALLS_SHORT_M 0.15f /* it lights the ground beside it, where the tip is in the soil */

#define DEER_FEAR_M 7.0f
#define FOLK_FEAR_M 3.6f
#define HORSE_FEARS_M 5.0f

typedef enum { WAY_PROP, WAY_HOUSE, WAY_SOLID, WAY_GROUND, WAY_WATER, WAY_NOTHING } OnWay;

typedef struct {
    OnWay kind;
    float share;
    VillageHit village;
    ColliderHit solid;
} Meeting;

static void go(Sim *sim, Arrow *arrow);
static Meeting first_on_way(const Sim *sim, Vec3 from, Vec3 by);
static bool meet(Sim *sim, Arrow *arrow, const Meeting *what, Vec3 at);
static bool meet_village(Sim *sim, Arrow *arrow, const VillageHit *hit, Vec3 at);
static void stick(Sim *sim, Arrow *arrow, Vec3 at, float deep_m, ArrowKnock knock);
static void glance(Arrow *arrow, Vec3 at, Vec3 out);
static void tumble(Sim *sim, Arrow *arrow);
static void sink(Arrow *arrow);
static void hold(Sim *sim, Arrow *arrow);
static void burn(Sim *sim, Arrow *arrow);
static void frighten(Sim *sim, const Arrow *arrow);

void sim_arrows_shoot(Sim *sim, Vec3 tip, Vec3 way, float mps, float burns_s) {
    Arrows *arrows = &sim->arrows;
    arrows->all[arrows->shot++ % ARROWS_MAX] =
        (Arrow){ .state = ARROW_FLIES, .tip = tip,     .was_tip = tip,
                 .way = way,           .was_way = way, .mps = vec3_scale(way, mps),
                 .burns_s = burns_s,   .prop = -1,     .in = COLLIDER_NONE,
                 .piece = -1 };
}

void sim_arrows_step(Sim *sim) {
    Arrows *arrows = &sim->arrows;
    arrows->flying = arrows->burning = 0;
    for (int32_t i = 0; i < arrows_count(arrows); i++) {
        Arrow *arrow = &arrows->all[i];
        if (arrow->state == ARROW_NONE) {
            continue;
        }
        arrow->state_s += SIM_DT_S;
        if (arrow->state != ARROW_FLIES) {
            arrow->was_tip = arrow->tip;
            arrow->was_way = arrow->way;
        }
        switch (arrow->state) {
        case ARROW_FLIES: go(sim, arrow); break;
        case ARROW_TUMBLES: tumble(sim, arrow); break;
        case ARROW_SINKS: sink(arrow); break;
        case ARROW_STICKS: hold(sim, arrow); break;
        default: break;
        }
        if (arrow->burns_s > 0) {
            burn(sim, arrow);
        }
        arrows->flying += arrow->state == ARROW_FLIES || arrow->state == ARROW_TUMBLES;
        arrows->burning += arrow->burns_s > 0;
    }
}

static void tell(Sim *sim, ArrowKnock knock) {
    knock.step = sim->clock.step;
    sim->arrows.knocks[sim->arrows.knocked++ % ARROW_KNOCKS] = knock;
}

/* for cloth on its way */
static void note_pass(Sim *sim, Vec3 from, Vec3 to, bool burns) {
    sim->arrows.passes[sim->arrows.passed++ % ARROW_PASSES] =
        (ArrowPass){ from, to, burns, sim->clock.step };
}

void sim_arrows_burn_through(Sim *sim, Vec3 from, Vec3 to) {
    const BannerFireAround banners = { &sim->village, &sim->terrain, sim_flames(sim) };
    note_pass(sim, from, to, true);
    banner_fires_shot(&sim->banner_fires, &banners, from, to);
}

/* one step of its flight, past or into all that is on the way */
static void go(Sim *sim, Arrow *arrow) {
    const float up_m = arrow->tip.z - terrain_height(&sim->terrain, arrow->tip.x, arrow->tip.y);
    const Vec2 wind = vec2_scale(wind_at_ref(&sim->wind, arrow->tip.x, arrow->tip.y),
                                 wind_height_factor(up_m, WIND_ROUGHNESS_SHORT_GRASS_M));
    arrow_fly(arrow, wind, SIM_DT_S);
    Vec3 from = arrow->was_tip;
    const Vec3 end = arrow->tip;
    const int32_t cord = arrow_meets_cord(sim, from, vec3_sub(end, from));
    if (cord >= 0) {
        const Vec3 hook = village_post_hook(&sim->village.posts[cord], &sim->terrain);
        tell(sim, (ArrowKnock){ .what = ARROW_CUTS_CORD, .at = hook, .away = { 0, 0, 1 } });
        sim_wood_cut_cord(sim, cord);
    }
    for (int32_t i = 0; i < MEETS_MOST; i++) {
        const Vec3 by = vec3_sub(end, from);
        const Meeting what = first_on_way(sim, from, by);
        if (what.kind == WAY_NOTHING) {
            break;
        }
        const Vec3 at = vec3_add(from, vec3_scale(by, what.share));
        if (meet(sim, arrow, &what, at)) {
            break;
        }
        from = vec3_add(at, vec3_scale(vec3_norm(by), GOES_ON_M));
    }
    if (arrow->burns_s > 0) {
        sim_arrows_burn_through(sim, arrow->was_tip, arrow->tip);
        wood_burn_touch_crown(&sim->wood, arrow->tip, SMEARS_TWIGS_S);
    } else {
        note_pass(sim, arrow->was_tip, arrow->tip, false);
    }
    frighten(sim, arrow);
    if (arrow->state == ARROW_FLIES && arrow->state_s > SHOT_AT_MOST_S) {
        arrow->state = ARROW_NONE;
    }
}

/* solid things that are not the village's own; those it knows better */
static bool meets_solid(const Sim *sim, Vec3 from, Vec3 by, ColliderHit *out) {
    float past = 0; /* of the way */
    for (int32_t i = 0; i < 2 * MEETS_MOST; i++) {
        const ShapePath path = { vec3_add(from, vec3_scale(by, past)),
                                 vec3_scale(by, 1 - past), 0 };
        if (!colliders_sweep(&sim->colliders, &path, 0, out)) {
            return false;
        }
        out->share = past + (1 - past) * out->share;
        if (!arrow_knows_collider(sim, out->id)) {
            return true;
        }
        past = out->share + GOES_ON_M / fmaxf(vec3_len(by), GOES_ON_M);
        if (past >= 1) {
            return false;
        }
    }
    return false;
}

/* where the way goes under the surface that `height` gives, or 2 */
static float goes_under(const Sim *sim, Vec3 from, Vec3 by, bool is_water) {
    enum { HALVINGS = 8 };
    float over = 0, under = 1;
    for (int32_t i = 0; i <= HALVINGS; i++) {
        const float share = i == 0 ? 1 : 0.5f * (over + under);
        const Vec3 at = vec3_add(from, vec3_scale(by, share));
        const Vec2 on = { at.x, at.y };
        const float height_m =
            is_water ? skim_water_at_m(sim, on) : terrain_height(&sim->terrain, at.x, at.y);
        const bool is_under = at.z < height_m;
        if (i == 0 && !is_under) {
            return 2;
        }
        *(is_under ? &under : &over) = share;
    }
    return under;
}

static Meeting first_on_way(const Sim *sim, Vec3 from, Vec3 by) {
    Meeting first = { .kind = WAY_NOTHING, .share = 2 };
    VillageHit hit;
    ColliderHit solid;
    if (sim->village.is_there || sim->village.prop_count > 0) {
        if (arrow_meets_prop(sim, from, by, &hit)) {
            first = (Meeting){ .kind = WAY_PROP, .share = hit.share, .village = hit };
        }
        if (arrow_meets_house(sim, from, by, &hit) && hit.share < first.share) {
            first = (Meeting){ .kind = WAY_HOUSE, .share = hit.share, .village = hit };
        }
    }
    if (meets_solid(sim, from, by, &solid) && solid.share < first.share) {
        first = (Meeting){ .kind = WAY_SOLID, .share = solid.share, .solid = solid };
    }
    const float ground = goes_under(sim, from, by, false), water = goes_under(sim, from, by, true);
    if (ground < first.share) {
        first = (Meeting){ .kind = WAY_GROUND, .share = ground };
    }
    if (water < first.share) {
        first = (Meeting){ .kind = WAY_WATER, .share = water };
    }
    return first;
}

/* true: its flight is over */
static bool meet(Sim *sim, Arrow *arrow, const Meeting *what, Vec3 at) {
    const float energy_j = arrow_energy_j(arrow);
    switch (what->kind) {
    case WAY_PROP:
        if (prop_is_jar(sim->village.props[what->village.prop].what)) {
            return sim_jars_shot(sim, arrow, what->village.prop, at, what->village.out);
        }
        return meet_village(sim, arrow, &what->village, at);
    case WAY_HOUSE: return meet_village(sim, arrow, &what->village, at);
    case WAY_SOLID: {
        const SurfaceProps *surface = &colliders_get(&sim->colliders, what->solid.id)->surface;
        if (surface->restitution > STONE_FROM) {
            tell(sim, (ArrowKnock){ ARROW_OFF_STONE, at, what->solid.normal, energy_j, 0 });
            glance(arrow, at, what->solid.normal);
            return true;
        }
        arrow->in = what->solid.id;
        stick(sim, arrow, at, arrow_deep_in_wood_m(energy_j, TRUNK_KG_PER_M3),
              (ArrowKnock){ ARROW_IN_WOOD, at, what->solid.normal, energy_j, 0 });
        return true;
    }
    case WAY_GROUND:
        if (sim_splash(sim, &(Splash){ .at = at, .kg = ARROW_KG, .mps = vec3_len(arrow->mps) })) {
            arrow->burns_s = 0;
        }
        if (-arrow->way.z < SKIDS_BELOW) {
            tell(sim, (ArrowKnock){ ARROW_IN_SOIL, at, { 0, 0, 1 }, SKID_SHARE * energy_j, 0 });
            glance(arrow, at, (Vec3){ 0, 0, 1 });
        } else {
            stick(sim, arrow, at, arrow_deep_in_soil_m(energy_j),
                  (ArrowKnock){ ARROW_IN_SOIL, at, { 0, 0, 1 }, energy_j, 0 });
        }
        return true;
    case WAY_WATER:
        tell(sim, (ArrowKnock){ ARROW_IN_WATER, at, { 0, 0, 1 }, energy_j, 0 });
        (void)sim_splash(sim, &(Splash){ .at = at, .kg = ARROW_KG, .mps = vec3_len(arrow->mps) });
        arrow->tip = at;
        arrow->state = ARROW_SINKS;
        arrow->state_s = arrow->burns_s = 0;
        return true;
    default: return false;
    }
}

/* it goes on through the paper of a lantern, and of a door into the room */
static bool meet_paper(Sim *sim, Arrow *arrow, const VillageHit *hit, Vec3 at) {
    const ArrowKnock knock = { ARROW_THROUGH_PAPER, at, hit->out, PAPER_COSTS_J, 0 };
    if (hit->prop < 0) {
        if (!hit->piece && sim_screens_pierce(sim, at, HOLE_M, arrow->burns_s > 0)) {
            tell(sim, knock);
        }
        return false;
    }
    const LanternPost *post = arrow_post_of(&sim->village, hit->prop);
    const float faces = vec3_dot(hit->out, arrow->way);
    const float left_j = fmaxf(arrow_energy_j(arrow) - PAPER_COSTS_J, 0);
    arrow->mps = vec3_scale(vec3_norm(arrow->mps), sqrtf(2 * left_j / ARROW_KG));
    if (post && !sim->wood.props_cut[hit->prop] && faces < 0) {
        const Vec2 level = { arrow->way.x, arrow->way.y };
        const Vec2 push = vec2_scale(level, 0.5f * PAPER_SWINGS_RADPS); /* for each sheet */
        if (arrow_meets_flame(sim, hit->prop, at, vec3_scale(arrow->way, ARROW_LONG_M))) {
            (void)lamp_orders_put_out(&sim->lamp_orders, village_post_lamp_m(post),
                                      sim_time_s(sim));
        }
        tell(sim, knock);
        sim_wood_push_lantern(sim, (int32_t)(post - sim->village.posts), push);
    }
    return false;
}

static bool meet_village(Sim *sim, Arrow *arrow, const VillageHit *hit, Vec3 at) {
    const float energy_j = arrow_energy_j(arrow);
    ArrowKnock knock = { ARROW_IN_WOOD, at, hit->out, energy_j, 0 };
    float deep_m;
    switch (hit->stuff) {
    case FACE_LANTERN:
    case FACE_TORN:
    case FACE_SHOJI:
    case FACE_SHOJI_BACK:
    case FACE_PAPER: return meet_paper(sim, arrow, hit, at);
    case FACE_STONE:
        knock.what = ARROW_OFF_STONE;
        tell(sim, knock);
        glance(arrow, at, hit->out);
        return true;
    case FACE_RINGS: return false; /* the paper on a target; the straw is behind it */
    case FACE_THATCH:
    case FACE_THATCH_END:
    case FACE_BUNDLE:
        knock.what = ARROW_IN_STRAW;
        deep_m = arrow_deep_in_straw_m(energy_j);
        break;
    default:
        deep_m = arrow_deep_in_wood_m(energy_j, hit->prop < 0 ? TRUNK_KG_PER_M3
                                                              : sim->village.props[hit->prop]
                                                                    .what->timber.kg_per_m3);
        break;
    }
    /* straw has nothing hard that would turn it away */
    if (knock.what != ARROW_IN_STRAW && -vec3_dot(arrow->way, hit->out) < GLANCES_BELOW) {
        glance(arrow, at, hit->out);
        return true;
    }
    arrow->prop = hit->prop;
    if (hit->piece) {
        arrow->piece = (int32_t)(hit->piece - sim->wood.pieces);
        arrow->piece_at = vec3_add(sim->wood.origin, hit->piece->at);
    }
    stick(sim, arrow, at, deep_m, knock);
    return true;
}

static void stick(Sim *sim, Arrow *arrow, Vec3 at, float deep_m, ArrowKnock knock) {
    arrow->tip = vec3_add(at, vec3_scale(arrow->way, fminf(deep_m, THROUGH_WOOD_M)));
    arrow->quivers = QUIVERS_M * sqrtf(knock.energy_j / FULL_J);
    arrow->mps = (Vec3){ 0, 0, 0 };
    arrow->state = ARROW_STICKS;
    arrow->state_s = 0;
    tell(sim, knock);
}

static void glance(Arrow *arrow, Vec3 at, Vec3 out) {
    const Vec3 into = vec3_scale(out, vec3_dot(arrow->mps, out));
    const Vec3 along = vec3_sub(arrow->mps, into);
    arrow->mps = vec3_sub(vec3_scale(along, SLIDES_ON), vec3_scale(into, GIVES_BACK));
    arrow->spins = vec3_scale(vec3_norm(vec3_cross(arrow->way, out)), TUMBLES_RADPS);
    arrow->tip = vec3_add(at, vec3_scale(out, GOES_ON_M));
    arrow->state = ARROW_TUMBLES;
    arrow->state_s = 0;
}

/* It turns about its middle as it falls, and lies where that comes down. */
static void tumble(Sim *sim, Arrow *arrow) {
    Vec3 middle = vec3_sub(arrow->tip, vec3_scale(arrow->way, 0.5f * ARROW_LONG_M));
    arrow->mps.z -= GRAVITY_MPS2 * SIM_DT_S;
    middle = vec3_add(middle, vec3_scale(arrow->mps, SIM_DT_S));
    arrow->way = vec3_norm(rotation_apply(vec3_scale(arrow->spins, SIM_DT_S), arrow->way));
    const float ground_m = terrain_height(&sim->terrain, middle.x, middle.y) + LIES_UP_M;
    if (middle.z < ground_m) {
        Vec2 level = vec2_norm((Vec2){ arrow->way.x, arrow->way.y });
        level = vec2_len(level) > 0 ? level : (Vec2){ 1, 0 };
        const Vec2 end = { middle.x + 0.5f * ARROW_LONG_M * level.x,
                           middle.y + 0.5f * ARROW_LONG_M * level.y };
        const float rise_m = terrain_height(&sim->terrain, end.x, end.y) + LIES_UP_M - ground_m;
        arrow->way = vec3_norm((Vec3){ level.x, level.y, 2 * rise_m / ARROW_LONG_M });
        middle.z = ground_m;
        arrow->state = ARROW_LIES;
        arrow->state_s = 0;
    }
    arrow->tip = vec3_add(middle, vec3_scale(arrow->way, 0.5f * ARROW_LONG_M));
}

static void sink(Arrow *arrow) {
    arrow->mps = vec3_scale(arrow->mps, expf(-WATER_SLOWS_PER_S * SIM_DT_S));
    arrow->tip = vec3_add(arrow->tip, vec3_scale(arrow->mps, SIM_DT_S));
    if (arrow->state_s > SINKS_S) {
        arrow->state = ARROW_NONE;
    }
}

/* cut again, still falling, or pushed */
static bool has_moved(const Wood *wood, const Arrow *arrow) {
    const Vec3 at = vec3_add(wood->origin, wood->pieces[arrow->piece].at);
    return vec3_len(vec3_sub(at, arrow->piece_at)) > SHAKEN_OFF_M;
}

/* it was in thatch that has burnt away */
static bool has_lost_roof(const Sim *sim, const Arrow *arrow) {
    const float up_m = arrow->tip.z - terrain_height(&sim->terrain, arrow->tip.x, arrow->tip.y);
    return up_m > ON_ROOF_M &&
           roof_fires_is_open(&sim->roof_fires, (Vec2){ arrow->tip.x, arrow->tip.y });
}

/* until what it sticks in is cut, burnt or taken away */
static void hold(Sim *sim, Arrow *arrow) {
    const bool is_loose = arrow->prop >= 0 ? sim->wood.props_cut[arrow->prop]
                          : arrow->piece >= 0 ? has_moved(&sim->wood, arrow)
                          : arrow->in != COLLIDER_NONE &&
                                !colliders_get(&sim->colliders, arrow->in)->alive;
    if (is_loose || has_lost_roof(sim, arrow)) {
        const Vec3 down = { 0, 0, -1 };
        arrow->spins = vec3_scale(vec3_norm(vec3_cross(arrow->way, down)), SLIPS_RADPS);
        arrow->state = ARROW_TUMBLES;
        arrow->state_s = 0;
    }
}

/* its flame, and what that does where it has come to rest */
static void burn(Sim *sim, Arrow *arrow) {
    const float rain = RAIN_PUTS_OUT * sim->rain.rate_mm_h;
    arrow->burns_s = fmaxf(arrow->burns_s - SIM_DT_S * (1 + rain), 0);
    if (arrow->state != ARROW_STICKS && arrow->state != ARROW_LIES) {
        return;
    }
    if (arrow->prop >= 0) {
        wood_burn_touch(&sim->wood, &sim->village, arrow->prop, SIM_DT_S);
    } else {
        sim_roof_touch(sim, arrow->tip, SIM_DT_S);
    }
    wood_burn_touch_crown(&sim->wood, arrow->tip, SIM_DT_S);
    const Vec2 at = { arrow->tip.x - FALLS_SHORT_M * arrow->way.x,
                      arrow->tip.y - FALLS_SHORT_M * arrow->way.y };
    const float up_m = arrow->tip.z - terrain_height(&sim->terrain, at.x, at.y);
    const bool is_time = floorf(arrow->state_s / LIGHTS_EVERY_S) !=
                         floorf((arrow->state_s - SIM_DT_S) / LIGHTS_EVERY_S);
    if (up_m < LIGHTS_BELOW_M && is_time) {
        (void)sim_light_grass(sim, at, arrow->state_s < OIL_SPLASHES_S);
    }
}

static void frighten(Sim *sim, const Arrow *arrow) {
    const Vec2 at = { arrow->tip.x, arrow->tip.y };
    for (int32_t i = 0; i < sim->deer.count; i++) {
        const Vec3 deer = sim->deer.deer[i].body.pos;
        if (hypotf(deer.x - at.x, deer.y - at.y) < DEER_FEAR_M) {
            deer_frighten(&sim->deer, at);
            break;
        }
    }
    for (int32_t i = 0; i < sim->villagers.count; i++) {
        Villager *v = &sim->villagers.all[i];
        const bool is_near = hypotf(v->body.pos.x - at.x, v->body.pos.y - at.y) < FOLK_FEAR_M;
        if (is_near && !v->sleeps && v->day.stage != DAY_INSIDE) {
            villager_startle(v, arrow->tip);
        }
    }
    if (sim->horse.is_there && sim->horse.mood != HORSE_RIDDEN &&
        vec2_len(vec2_sub(horse_at(&sim->horse), at)) < HORSE_FEARS_M) {
        horse_frighten(&sim->horse, at);
    }
}
