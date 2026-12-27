#include "fight_world.h"

#include "cut.h"
#include "fnv.h"
#include "grass_cut.h"
#include "grass_shock.h"
#include "grass_trail.h"
#include "hash.h"

#define PRESSED_M 1.6f /* round her feet the grass lies flat, outward */
#define PRESSED_SHARE 0.95f
#define BREAKS_M 1.15f /* and nearer the turf breaks: earth is seen */
#define BREAKS_LEAVES 0.12f
#define LIFTS_PER_S 1.1f /* what lies loose goes up with so much of the wind over it */
#define LOOSE_FROM_MPS 1.5f
#define FOLLOWS_PER_S 14.0f
#define TEARS_HALF_M 0.28f
#define TEARS_UP_M 0.22f /* over the ground: a torn way, no mown lane */
#define TEARS_J 600.0f
#define WAVE_KEEPS_PER_S 1.8f /* of what others lose: 1 / SHOCK_FADES_S */
#define DUST_RINGS 3
#define GUST_HARD 3.5f /* against a blade that is stopped; by eye: the grass parts */
#define GUST_DUSTS 5   /* along the way */
#define TIPS 90 /* of grass that it tears off along the way */
#define TIPS_FROM_CM 12

static Vec3 ground_under(const Terrain *terrain, Vec3 at) {
    return (Vec3){ at.x, at.y, terrain_height(terrain, at.x, at.y) };
}

static void raise_dust(FightWorld *world, const Terrain *terrain, Vec3 at, float hard) {
    world->dust[world->dusts++ % WORLD_DUST_MAX] =
        (BanditKnock){ .at = ground_under(terrain, at), .hard = hard };
}

static void begin_ring(FightWorld *world, const Terrain *terrain, Vec3 at, float hard) {
    world->carries = false;
    world->ring = (Shock){ .is_on = true, .at = ground_under(terrain, at), .hard = hard };
}

/* It lies away from her feet, as if trodden, and rises again as that does. */
static void press_grass(Grass *grass, Vec3 at, float hard) {
    if (!grass->is_sown) {
        return;
    }
    const float far_m = PRESSED_M * (0.6f + 0.4f * hard);
    const GroundRect rect = ground_prepare_write(
        grass->grid, ground_rect_covering((Vec2){ at.x - far_m, at.y - far_m },
                                          (Vec2){ at.x + far_m, at.y + far_m }));
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const Vec2 off = { ((float)ix + 0.5f) * GROUND_CELL_M - at.x,
                               ((float)iy + 0.5f) * GROUND_CELL_M - at.y };
            const float left = 1 - vec2_len(off) / far_m;
            const int32_t i = ground_index(grass->grid, ix, iy);
            const uint8_t level =
                grass_lying_level(left > 0 ? PRESSED_SHARE * fminf(3 * left, 1) : 0);
            if (level > grass->lying[i] && grass->cover[i] > 0) {
                grass->lying[i] = level;
                grass->lying_way[i] = grass_way_code(off);
            }
            const float whole = clampf(vec2_len(off) / (BREAKS_M * hard), BREAKS_LEAVES, 1);
            grass->cover[i] = (uint8_t)((float)grass->cover[i] * whole * whole);
        }
    }
}

/* What lies loose on the ground is taken along by the ring as it passes. */
static void blow_clippings(Clippings *clippings, const Shock *ring, float dt_s) {
    const uint32_t count = clippings_count(clippings), first = clippings->made - count;
    for (uint32_t n = first; n != clippings->made; n++) {
        Clipping *piece = &clippings->pieces[n % CLIPPINGS_MAX];
        const Vec2 wind = shock_wind(ring, (Vec2){ piece->at.x, piece->at.y });
        const float mps = vec2_len(wind);
        if (mps < LOOSE_FROM_MPS) {
            continue;
        }
        const float share = fminf(FOLLOWS_PER_S * dt_s, 1);
        piece->vel_mps.x += share * (0.5f * wind.x - piece->vel_mps.x);
        piece->vel_mps.y += share * (0.5f * wind.y - piece->vel_mps.y);
        if (piece->down_s > 0) { /* up it goes, each in its own way */
            const float own = 0.4f + 0.6f * hash_unit((int32_t)n, 3, 7u);
            piece->vel_mps.z = LIFTS_PER_S * own * sqrtf(mps);
            piece->spin_rad_s =
                vec3_scale(vec3_cross((Vec3){ wind.x, wind.y, 0 }, piece->way), own * 2);
            piece->at.z += 0.005f;
            piece->down_s = 0;
            if ((int32_t)(n - clippings->first_awake) < 0) {
                clippings->first_awake = n;
            }
        }
    }
}

/* A blade as wide as she is, square to her way, takes what stands there. */
static void tear_grass(const WorldParts *parts, Vec3 from, Vec3 to, float dt_s) {
    const Vec2 way = vec2_norm((Vec2){ to.x - from.x, to.y - from.y });
    const Vec3 aside = { -TEARS_HALF_M * way.y, TEARS_HALF_M * way.x, 0 };
    Vec3 a = ground_under(parts->terrain, from), b = ground_under(parts->terrain, to);
    a.z += TEARS_UP_M;
    b.z += TEARS_UP_M;
    const BladeLine at = { vec3_sub(a, aside), vec3_add(a, aside) },
                    then = { vec3_sub(b, aside), vec3_add(b, aside) };
    const Vec3 mps = vec3_scale(vec3_sub(b, a), 1 / dt_s), edge = { way.x, way.y, 0 };
    BladeWay blade = { .edge_from = edge,
                       .edge_to = edge,
                       .vel_base = mps,
                       .vel_tip = mps,
                       .energy_j = TEARS_J,
                       .dt_s = dt_s };
    blade_way_through(&blade, &at, &then);
    BladeCut cut;
    cut_along(&cut, &blade);
    grass_step_cuts(parts->grass, &cut, parts->terrain, parts->clippings);
}

/* The air pulls tips off tall grass and takes them along. */
static void tear_tips(const WorldParts *parts, Vec3 from, Vec3 to, uint32_t seed) {
    const Grass *grass = parts->grass;
    const Vec3 way = vec3_norm(vec3_sub(to, from));
    for (int32_t i = 0; i < TIPS && grass->is_sown; i++) {
        const float off_m = 1.2f * (hash_unit(i, 1, seed) - 0.5f);
        Vec3 at = vec3_lerp(from, to, hash_unit(i, 0, seed));
        at = ground_under(parts->terrain, (Vec3){ at.x - off_m * way.y, at.y + off_m * way.x, 0 });
        const GroundTaps taps = ground_taps(grass->grid, (Vec2){ at.x, at.y });
        const float cm = ground_sample_u8(grass->length_cm, taps);
        if (cm < TIPS_FROM_CM || ground_sample_u8(grass->cover, taps) < 1) {
            continue;
        }
        at.z += cm * GRASS_M_PER_CM;
        const float long_m = 0.05f + 0.08f * hash_unit(i, 5, seed);
        const float aside_mps = 2.5f * off_m, mps = 1 + 3 * hash_unit(i, 2, seed);
        const Vec3 goes = { mps * way.x - aside_mps * way.y, mps * way.y + aside_mps * way.x,
                            1 + 3 * hash_unit(i, 3, seed) };
        const Vec3 spin = { 0, 0, 25 * (hash_unit(i, 4, seed) - 0.5f) };
        clippings_add(parts->clippings, &(Clipping){ .at = at,
                                                     .vel_mps = goes,
                                                     .way = way,
                                                     .spin_rad_s = spin,
                                                     .length_m = long_m,
                                                     .cut_day = (float)grass->grid->calendar_day });
    }
}

/* where the ring has got to, so far out it raises dust */
static void ring_goes_on(FightWorld *world, const WorldParts *parts, float dt_s) {
    static const float FAR_M[DUST_RINGS] = { 0.7f, 1.6f, 2.8f };
    Shock *ring = &world->ring;
    const float was_m = SHOCK_MPS * ring->age_s, is_m = SHOCK_MPS * (ring->age_s + dt_s);
    for (int32_t i = 0; i < DUST_RINGS; i++) {
        for (int32_t k = 0; was_m <= FAR_M[i] && FAR_M[i] < is_m && k < 3 + 2 * i; k++) {
            const float turn = TAU_F * ((float)k + 0.4f * (float)i) / (float)(3 + 2 * i);
            const float on = 0.5f - 0.5f * cosf(turn); /* the way it runs from */
            const Vec3 at = { ring->at.x + ring->runs.x * on + FAR_M[i] * cosf(turn),
                              ring->at.y + ring->runs.y * on + FAR_M[i] * sinf(turn),
                              ring->at.z };
            raise_dust(world, parts->terrain, at, 0.55f * shock_left(ring));
        }
    }
    ring->age_s += dt_s;
    ring->hard *= world->carries ? expf(WAVE_KEEPS_PER_S * dt_s) : 1;
    if (ring->age_s > SHOCK_LASTS_S) {
        *ring = (Shock){ 0 };
        return;
    }
    grass_feel_shock(parts->grass, ring, dt_s);
    blow_clippings(parts->clippings, ring, dt_s);
}

void fight_world_step(FightWorld *world, const WorldParts *parts, const TaleSign *sign,
                      float dt_s) {
    for (int32_t i = 0; i < CRACKS_MAX; i++) {
        world->crack[i].age_s += dt_s;
    }
    for (int32_t i = 0; i < WORLD_DUST_MAX; i++) {
        world->dust[i].steps++;
    }
    switch (sign->kind) {
    case SIGN_CRACK:
        world->crack[world->cracks++ % CRACKS_MAX] =
            (WorldCrack){ ground_under(parts->terrain, sign->at), sign->hard, 0 };
        press_grass(parts->grass, sign->at, sign->hard);
        begin_ring(world, parts->terrain, sign->at, 0.45f * sign->hard);
        raise_dust(world, parts->terrain, sign->at, 1.1f * sign->hard);
        break;
    case SIGN_RING: begin_ring(world, parts->terrain, sign->at, sign->hard); break;
    case SIGN_WAVE:
        begin_ring(world, parts->terrain, sign->at, sign->hard);
        world->carries = true;
        break;
    case SIGN_GUST:
        begin_ring(world, parts->terrain, sign->at, GUST_HARD * sign->hard);
        world->ring.runs = (Vec2){ sign->to.x - sign->at.x, sign->to.y - sign->at.y };
        world->ring.along = vec2_norm(world->ring.runs);
        for (int32_t i = 0; i < GUST_DUSTS; i++) {
            const float share = (float)i / (GUST_DUSTS - 1);
            raise_dust(world, parts->terrain, vec3_lerp(sign->at, sign->to, share), sign->hard);
        }
        tear_tips(parts, sign->at, sign->to, (uint32_t)world->dusts);
        break;
    case SIGN_STREAK:
        if (vec3_len(vec3_sub(sign->to, sign->at)) > 0.01f) {
            tear_grass(parts, sign->at, sign->to, dt_s);
            raise_dust(world, parts->terrain, sign->to, 0.9f * sign->hard);
        }
        break;
    default: break;
    }
    if (world->ring.is_on) {
        ring_goes_on(world, parts, dt_s);
    }
}

uint32_t fight_world_hash(const FightWorld *world) {
    const float ring[] = { world->ring.age_s, world->ring.hard, world->ring.at.x,
                           world->ring.at.y };
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, ring, sizeof ring);
    hash = fnv1a_bytes(hash, &world->cracks, sizeof world->cracks);
    hash = fnv1a_bytes(hash, &world->dusts, sizeof world->dusts);
    for (int32_t i = 0; i < CRACKS_MAX; i++) {
        const float crack[] = { world->crack[i].at.x, world->crack[i].at.y, world->crack[i].hard,
                                world->crack[i].age_s };
        hash = fnv1a_bytes(hash, crack, sizeof crack);
    }
    return hash;
}
