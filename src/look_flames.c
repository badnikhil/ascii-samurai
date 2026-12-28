#include "look_flames.h"

#include "hanging_cut.h"
#include "hash.h"
#include "look_scene.h"
#include "sim.h"
#include "wood_burn.h"

#define OF_WOOD 0x10000u /* over all numbers of cloth */
#define OF_ARROWS 0x20000u
#define OF_STEAM 0x40000u
#define STEAMS_S 2.2f
#define ARROW_FLAME_M 0.26f
#define ARROW_FLAME_THICK 0.6f
#define CLOTH_FLAME_M 0.42f
#define CLOTH_FLAME_THICK 0.35f /* as LookFlame.burns: thin cloth feeds a thin flame */
#define HOLE_STEPS 24 /* so long a flame stays at one hole */

typedef struct {
    LookFlame *out;
    int32_t count;
} FlameList;

static void add_of_cloth(FlameList *to, const HungCloth *hung, int32_t number);
static void add_of_wood(FlameList *to, const Wood *wood);
static void add_of_arrows(FlameList *to, const Sim *sim);
static void add_steam(FlameList *to, const HeroSwim *swim);

static void add(FlameList *to, LookFlame flame) {
    if (to->count < LOOK_FLAMES_MAX) {
        to->out[to->count++] = flame;
    }
}

int32_t look_flames_gather(const LookScene *look, const Sim *sim, LookFlame out[LOOK_FLAMES_MAX]) {
    FlameList to = { out, 0 };
    add_of_wood(&to, &sim->wood);
    add_of_arrows(&to, sim);
    add_steam(&to, &sim->swim);
    for (int32_t i = 0; i < HANGINGS_AWAKE_MAX; i++) {
        if (look->hangings.which[i] >= 0 && look->hangings.awake[i].burns) {
            add_of_cloth(&to, &look->hangings.awake[i], i);
        }
    }
    return to.count;
}

static void add_of_wood(FlameList *to, const Wood *wood) {
    for (int32_t i = 0; i < wood_count(wood) && wood->burning > 0; i++) {
        const WoodPiece *piece = &wood->pieces[i];
        Vec3 feet[WOOD_FLAMES];
        const int32_t count = wood_flames(wood, piece, feet);
        for (int32_t k = 0; k < count; k++) {
            const float flames = fmaxf(piece->fire.flames, 0.01f);
            add(to, (LookFlame){ .who = OF_WOOD + (uint32_t)(i * WOOD_FLAMES + k),
                                 .foot_m = feet[k],
                                 .long_m = wood_flame_m(piece) / flames,
                                 .burns = piece->fire.flames });
        }
    }
}

/* at the tips of those that burn; the one in her hand has the number after the last */
static void add_of_arrows(FlameList *to, const Sim *sim) {
    const Archery *archery = &sim->archery;
    const Vec3 held = vec3_add(archery->nock, vec3_scale(archery->arrow_way, ARROW_LONG_M));
    for (int32_t i = 0; i <= ARROWS_MAX; i++) {
        const Arrow *arrow = i < ARROWS_MAX ? &sim->arrows.all[i] : NULL;
        const bool burns = arrow ? arrow->state != ARROW_NONE && arrow->burns_s > 0
                                 : archery->has_arrow && archery->burns_s > 0;
        if (burns) {
            add(to, (LookFlame){ .who = OF_ARROWS + (uint32_t)i,
                                 .foot_m = arrow ? arrow->tip : held,
                                 .long_m = ARROW_FLAME_M / ARROW_FLAME_THICK,
                                 .burns = ARROW_FLAME_THICK });
        }
    }
}

/* where water put a flame out: a flame of a length below 0 is steam (look_grass_fire.c) */
static void add_steam(FlameList *to, const HeroSwim *swim) {
    for (int32_t i = 0; i < SWIM_MARKS && i < swim->marked; i++) {
        const SwimMark *mark = &swim->marks[i];
        if (mark->kind == SWIM_HISS && mark->age_s < STEAMS_S) {
            add(to, (LookFlame){ .who = OF_STEAM + (uint32_t)i,
                                 .foot_m = mark->at,
                                 .long_m = mark->age_s / STEAMS_S - 1 });
        }
    }
}

/* Small ones along the whole edge: at the end of each thread that burns, and between the threads
 * now here and now there, over the end, where holes open first. */
static void add_of_cloth(FlameList *to, const HungCloth *hung, int32_t number) {
    for (int32_t i = 0; i < hung->cloth.piece_count; i++) {
        const ClothPiece *piece = &hung->cloth.pieces[i];
        const int32_t threads = threads_of(hung, piece), last = nodes_along(hung, piece) - 1;
        for (int32_t n = 0; n < 2 * threads; n++) {
            const int32_t k = n / 2, beside = k + 1 < threads ? k + 1 : k > 0 ? k - 1 : k;
            if (!hung->parts[i].burns[k]) {
                continue;
            }
            const Vec3 end = hung->cloth.pos[node_on(hung, piece, k, last)];
            const Vec3 over = hung->cloth.pos[node_on(hung, piece, beside, last - 1)];
            const float luck = hash_unit(n, hung->fire_steps / HOLE_STEPS, hung->what.seed);
            const Vec3 foot = n % 2 == 0 ? end : vec3_lerp(end, over, luck);
            add(to, (LookFlame){ .who = 1 + (uint32_t)(n + 2 * HANGING_THREADS_MAX *
                                                              (i + CLOTH_PIECES_MAX * number)),
                                 .foot_m = vec3_add(hung->origin, foot),
                                 .long_m = CLOTH_FLAME_M * (0.6f + 0.8f * luck) / CLOTH_FLAME_THICK,
                                 .burns = CLOTH_FLAME_THICK });
        }
    }
}
