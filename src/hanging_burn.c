#include "hanging_burn.h"

#include <math.h>
#include <string.h>

#include "clock.h"
#include "hanging_cut.h"
#include "hash.h"

#define TICK_STEPS 4 /* PERF: each time it is shorter the cloth is made anew */
#define TICK_S (TICK_STEPS * SIM_DT_S)
#define CATCHES_S 1.0f /* thin dry cotton in a flame */
#define COOLS_S 3.0f
#define SIDEWAYS_S 0.7f /* from one thread to the next */
#define LEAPS_M 1.3f /* from one cloth to another */
#define WET_STOPS 0.3f
/* Flames lick up along cloth that hangs and heat what is over them; on cloth that lies they creep.
 * TASTE: thin cotton held upright burns at 0.2 to 0.6 m/s. */
#define CLIMBS_MPS 0.60f
#define CREEPS_MPS 0.10f
#define UNEVEN 0.65f      /* one thread burns so much faster or slower than the next, by turns */
#define TURN_TICKS 6
#define CATCHES_UP_M 0.55f /* one that is so far behind its neighbour burns twice as fast */
#define RAG 0.05f          /* of a thread: so much is left where it is held */

typedef struct {
    int32_t piece, thread;
} Thread;

static void burn_thread(const HungCloth *hung, const HangingAir *air, Thread at, HungPart *now);
static bool is_near_burning_cloth(const HungCloth *hung, const HangingAir *air, Vec3 end);
static float shorter_by_m(const HungCloth *hung, int32_t piece, int32_t thread);
static bool is_beside_flames(const HungPart *part, int32_t thread, int32_t threads);
static float mean_end(const HungPart *part, int32_t thread, int32_t threads);

static Vec3 end_of(const HungCloth *hung, int32_t piece, int32_t thread, int32_t from_end) {
    const ClothPiece *of = &hung->cloth.pieces[piece];
    const int32_t last = nodes_along(hung, of) - 1;
    return hung->cloth.pos[node_on(hung, of, thread, last - from_end)];
}

void hanging_burn(HungCloth *hung, const HangingAir *air) {
    const bool has_flames =
        (air->flames && flames_any(air->flames)) || air->burning_count > 0;
    if ((!hung->burns && !has_flames) || ++hung->fire_steps % TICK_STEPS != 0) {
        return;
    }
    const float soaked = air->flames ? air->flames->grass->soaked : 0;
    const bool is_wet = fmaxf(hung->wet, soaked) > WET_STOPS;
    HungPart parts[CLOTH_PIECES_MAX]; /* as they are after this tick */
    bool burnt = false;
    for (int32_t i = 0; i < hung->cloth.piece_count; i++) {
        parts[i] = hung->parts[i];
        for (int32_t k = 0; k < threads_of(hung, &hung->cloth.pieces[i]); k++) {
            burnt |= parts[i].burns[k];
            if (is_wet) {
                parts[i].burns[k] = false;
                parts[i].heat[k] = 0;
            } else {
                burn_thread(hung, air, (Thread){ i, k }, &parts[i]);
            }
        }
    }
    if (burnt && !is_wet) {
        hanging_shorten(hung, parts);
    } else {
        memcpy(hung->parts, parts, (size_t)hung->cloth.piece_count * sizeof parts[0]);
    }
    hung->burns = false;
    for (int32_t i = 0; i < hung->cloth.piece_count; i++) {
        for (int32_t k = 0; k < threads_of(hung, &hung->cloth.pieces[i]); k++) {
            hung->burns |= hung->parts[i].burns[k];
        }
    }
}

/* now: the part it is of, as it gets in this tick */
static void burn_thread(const HungCloth *hung, const HangingAir *air, Thread at, HungPart *now) {
    const int32_t k = at.thread;
    const float rag_at = now->from[k] + RAG;
    if (now->burns[k]) {
        const float long_m = hanging_breadth(hung, at.piece).size_m.y;
        now->to[k] = fmaxf(now->to[k] - shorter_by_m(hung, at.piece, k) / long_m, rag_at);
        now->burns[k] = now->to[k] > rag_at;
    } else if (now->to[k] > rag_at) {
        const Vec3 end = vec3_add(hung->origin, end_of(hung, at.piece, k, 0));
        const int32_t threads = threads_of(hung, &hung->cloth.pieces[at.piece]);
        const bool is_beside = is_beside_flames(&hung->parts[at.piece], k, threads);
        const bool is_in = (air->flames && flames_touch(air->flames, air->land, end)) ||
                           is_near_burning_cloth(hung, air, end);
        now->heat[k] += is_beside ? TICK_S / SIDEWAYS_S
                        : is_in   ? TICK_S / CATCHES_S
                                  : -TICK_S / COOLS_S;
        now->heat[k] = fmaxf(now->heat[k], 0);
        now->burns[k] = now->heat[k] >= 1;
        now->is_charred[k] |= now->burns[k];
    }
}

/* fire goes from one cloth to the next through the air between them; its own is no news */
static bool is_near_burning_cloth(const HungCloth *hung, const HangingAir *air, Vec3 end) {
    bool is = false;
    for (int32_t i = 0; i < air->burning_count && !is; i++) {
        const BurningEnd *other = &air->burning[i];
        is = other->seed != hung->what.seed && vec3_len(vec3_sub(other->at, end)) < LEAPS_M;
    }
    return is;
}

/* in this tick */
static float shorter_by_m(const HungCloth *hung, int32_t piece, int32_t thread) {
    const HungPart *part = &hung->parts[piece];
    const float long_m = hanging_breadth(hung, piece).size_m.y;
    const Vec3 up = vec3_norm(
        vec3_sub(end_of(hung, piece, thread, 1), end_of(hung, piece, thread, 0)));
    const float mps = lerpf(CREEPS_MPS, CLIMBS_MPS, clampf(up.z, 0, 1));
    const int32_t turn = hung->fire_steps / (TICK_STEPS * TURN_TICKS);
    const float luck = 1 + UNEVEN * (2 * hash_unit(thread + 8 * piece, turn, hung->what.seed) - 1);
    const int32_t threads = threads_of(hung, &hung->cloth.pieces[piece]);
    const float behind_m = (part->to[thread] - mean_end(part, thread, threads)) * long_m;
    return mps * luck * clampf(1 + behind_m / CATCHES_UP_M, 0.4f, 3) * TICK_S;
}

/* where its neighbours end */
static float mean_end(const HungPart *part, int32_t thread, int32_t threads) {
    const int32_t left = thread > 0 ? thread - 1 : thread;
    const int32_t right = thread + 1 < threads ? thread + 1 : thread;
    return 0.5f * (part->to[left] + part->to[right]);
}

static bool is_beside_flames(const HungPart *part, int32_t thread, int32_t threads) {
    return (thread > 0 && part->burns[thread - 1]) ||
           (thread + 1 < threads && part->burns[thread + 1]);
}
