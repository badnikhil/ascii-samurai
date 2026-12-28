/* The crown of a felled tree on its way down: the air holds its leaves, its boughs meet the ground
 * and spring, and it lags behind the trunk for the eye. */
#include "physics_constants.h"
#include "wood.h"

/* Its twigs spring back so far, what bends them farther breaks them, and they stay down: else a tree
 * rises again on its crown. */
#define SPRINGS_M 0.10f
#define BREAKS_UNTIL_M (-0.12f) /* then the limb itself lies there and holds as hard as it must */
#define HOLDS_WEIGHTS 2.6f /* all boughs together, as they break, hold the tree so many times */
#define DAMPS_S 0.07f      /* of the speed against that of the bending */
#define SOIL_GRIP 0.6f
#define LEANS_ON_M 0.30f   /* so far round a bough its twigs give way to a wall */
#define WALL_DAMPS_S 0.10f /* as DAMPS_S */
/* TASTE: twigs that rub on each other take what is left of the swing, or it creeps for seconds */
#define RUBS_FROM_STEPS 40
#define RUBS_LEAVES 0.85f /* of the speed, each step */
#define LANDS_FROM_MPS 1.0f
/* TASTE: what one sees of the lag */
#define WHIPS_HZ 1.1f
#define WHIPS_DAMPING 0.30f
#define WHIPS_SHARE 0.5f /* of the change of the spin of the trunk */
#define WHIPS_MOST 0.16f /* rad */

static Vec3 air_pushes(const FelledBough *bough, Vec3 vel_mps, Vec2 wind_mps);
static Vec3 wall_pushes(const WoodPiece *piece, const ShapeGap *gap, Vec3 vel_mps);
static Vec3 ground_pushes(const WoodPiece *piece, float bent_m, Vec3 vel_mps, float dt_s);

void wood_crown_feel(WoodPiece *piece, Vec3 origin, const WoodAround *around, WoodWalls walls,
                     float dt_s) {
    Felled *tree = &piece->tree;
    const Vec2 wind = wind_at_ref(around->wind, origin.x + piece->at.x, origin.y + piece->at.y);
    for (int32_t i = 0; i < tree->bough_count; i++) {
        FelledBough *bough = &tree->boughs[i];
        const Vec3 at = wood_from_piece(piece, bough->at), arm = vec3_sub(at, piece->at);
        const Vec3 vel =
            vec3_add(piece->vel_mps, vec3_cross(wood_spin_of(piece, piece->momentum), arm));
        const float over_m =
            at.z + origin.z - terrain_height(around->terrain, origin.x + at.x, origin.y + at.y);
        const float blows = wind_height_factor(over_m, WIND_ROUGHNESS_SHORT_GRASS_M);
        Vec3 force = air_pushes(bough, vel, vec2_scale(wind, blows));
        if (over_m < bough->holds_m) {
            bough->holds_m = fmaxf(fminf(bough->holds_m, over_m + SPRINGS_M), BREAKS_UNTIL_M);
            force = vec3_add(force, ground_pushes(piece, bough->holds_m - over_m, vel, dt_s));
            if (-vel.z > tree->hits_mps) {
                tree->hits_mps = -vel.z;
                tree->hits_at = at;
            }
        }
        for (int32_t k = 0; k < walls.count; k++) {
            const ShapeGap gap = shape_gap(&walls.all[k], at);
            if (gap.gap_m < LEANS_ON_M && gap.gap_m > -LEANS_ON_M) { /* else it was in it before */
                force = vec3_add(force, wall_pushes(piece, &gap, vel));
            }
        }
        const Vec3 impulse_ns = vec3_scale(force, dt_s);
        wood_push(piece, impulse_ns, vec3_cross(arm, impulse_ns));
    }
}

static Vec3 air_pushes(const FelledBough *bough, Vec3 vel_mps, Vec2 wind_mps) {
    const Vec3 past = { wind_mps.x - vel_mps.x, wind_mps.y - vel_mps.y, -vel_mps.z };
    return vec3_scale(past, 0.5f * AIR_DENSITY_KGM3 * TREE_CROWN_DRAG * bough->leaves_m2 *
                                vec3_len(past));
}

/* on one bough: a few of them have to hold the whole tree */
static Vec3 wall_pushes(const WoodPiece *piece, const ShapeGap *gap, Vec3 vel_mps) {
    const float bent_m = LEANS_ON_M - gap->gap_m;
    const float stiff_n_m = GRAVITY_MPS2 * piece->mass_kg / LEANS_ON_M;
    const float comes_mps = -vec3_dot(vel_mps, gap->normal);
    return vec3_scale(gap->normal,
                      fmaxf(stiff_n_m * (bent_m + WALL_DAMPS_S * comes_mps), 0));
}

/* on one bough, N: up as a spring that only pushes, and level by friction */
static Vec3 ground_pushes(const WoodPiece *piece, float bent_m, Vec3 vel_mps, float dt_s) {
    const float share = 1 / (float)piece->tree.bough_count;
    const float most_n = HOLDS_WEIGHTS * GRAVITY_MPS2 * piece->mass_kg * share;
    const float bent = bent_m / SPRINGS_M;
    const float up_n =
        most_n * clampf(bent - DAMPS_S * vel_mps.z / SPRINGS_M, 0, fmaxf(bent, 1));
    const Vec2 slides = { vel_mps.x, vel_mps.y };
    const float slides_mps = vec2_len(slides);
    const float stops_n = share * piece->mass_kg * slides_mps / dt_s; /* at once */
    const float holds = fminf(SOIL_GRIP * up_n, stops_n) / fmaxf(slides_mps, 1e-6f);
    return (Vec3){ -holds * slides.x, -holds * slides.y, up_n };
}

void wood_crown_end_step(Wood *wood, WoodPiece *piece, Vec3 spin_before, float dt_s) {
    Felled *tree = &piece->tree;
    if (tree->landed_steps > 0) {
        tree->landed_steps++;
        if (tree->landed_steps > RUBS_FROM_STEPS) {
            piece->vel_mps = vec3_scale(piece->vel_mps, RUBS_LEAVES);
            piece->momentum = vec3_scale(piece->momentum, RUBS_LEAVES);
        }
    } else if (tree->hits_mps > LANDS_FROM_MPS) {
        tree->landed_steps = 1;
        const Vec3 under = { piece->at.x, piece->at.y, tree->hits_at.z };
        wood_tell(wood, &(WoodKnock){ .kind = WOOD_CROWN,
                                      .at_m = vec3_add(wood->origin, tree->hits_at),
                                      .to_m = vec3_add(wood->origin, under),
                                      .kg = piece->mass_kg,
                                      .hard = piece->mass_kg * tree->hits_mps });
    }
    tree->hits_mps = 0;
    const Vec3 turned = vec3_sub(wood_spin_of(piece, piece->momentum), spin_before);
    const float omega = TAU_F * WHIPS_HZ;
    const Vec3 back = vec3_add(vec3_scale(tree->whips, omega * omega),
                               vec3_scale(tree->whip_rate, 2 * WHIPS_DAMPING * omega));
    tree->was_whips = tree->whips;
    tree->whip_rate = vec3_sub(tree->whip_rate, vec3_scale(turned, WHIPS_SHARE));
    tree->whip_rate = vec3_sub(tree->whip_rate, vec3_scale(back, dt_s));
    tree->whips = vec3_add(tree->whips, vec3_scale(tree->whip_rate, dt_s));
    tree->whips = vec3_scale(tree->whips, 1 / fmaxf(vec3_len(tree->whips) / WHIPS_MOST, 1));
}
