/* What floats on a pond: a slow current, eddies that gather it into rafts and turn them, and fish
 * and falling drops that part it. How fast: by eye, from films of petals on moats. */
#include <math.h>

#include "leaves_parts.h"
#include "noise.h"

#define CURRENT_MPS 0.16f     /* in the middle of a canal */
#define CANAL_FROM 4.0f       /* a pond so many times as long as broad is one */
#define EDDY_M 1.7f           /* from raft to raft, about */
#define TURNS_MPS 0.20f       /* round a raft: a turn in some ten seconds */
#define GATHERS_MPS 0.16f     /* and into it, */
#define RAFT_FROM 0.52f       /* until the noise is so high, some farther in than others: */
#define RAFT_DEEP 0.30f       /* so a raft is full and its edge is loose */
#define CHANGES_PER_S 0.015f  /* the pattern itself */
#define RING_RUNS_MPS 0.9f    /* as the waves of rings.glsl */
#define RING_PUSHES_MPS 0.35f /* a ring that runs out from a mouth */
#define RING_BROAD_M 0.16f
#define FISH_NEAR_M 0.10f /* under the surface: closer than this it shoves them aside */
#define FISH_PUSHES_MPS 0.30f
#define WADES_WIDE_M 1.30f /* her legs and skirt push the water aside so far out */
#define WADES_PUSH 1.6f    /* against her own speed, close by her */

Vec2 leaf_pond_drift_mps(const Sim *sim, Vec2 at, uint32_t own) {
    const Koi *koi = &sim->koi;
    const KoiPond *pond = &koi->pond;
    if (pond->half_m.x <= 0) {
        return (Vec2){ 0, 0 };
    }
    const float shore = fminf(koi_shore(pond, at), 1), time_s = (float)sim_time_s(sim);
    const float current = CURRENT_MPS * (1 - shore * shore);
    Vec2 goes = { pond->half_m.x > CANAL_FROM * pond->half_m.y ? current : 0,
                  pond->half_m.y > CANAL_FROM * pond->half_m.x ? current : 0 };
    /* the eddies go with the current: seen from a raft they stand still */
    const float bit = 0.05f, carried_m = goes.x + goes.y > 0 ? 0.7f * CURRENT_MPS * time_s : 0;
    const bool is_along_x = pond->half_m.x > pond->half_m.y;
    const Vec2 on = { (at.x - (is_along_x ? carried_m : 0)) / EDDY_M + CHANGES_PER_S * time_s,
                      (at.y - (is_along_x ? 0 : carried_m)) / EDDY_M };
    const float here = noise2(on.x, on.y, 17);
    const Vec2 up = { (noise2(on.x + bit, on.y, 17) - here) / bit,
                      (noise2(on.x, on.y + bit, 17) - here) / bit };
    const float place = RAFT_FROM + RAFT_DEEP * unit_from_u32(own);
    const float gathers = GATHERS_MPS * smoothf(place + 0.02f, place - 0.05f, here);
    goes = vec2_add(goes, vec2_scale(up, gathers));
    goes = vec2_add(goes, (Vec2){ -TURNS_MPS * up.y, TURNS_MPS * up.x });
    for (int32_t i = 0; i < KOI_RINGS; i++) {
        const KoiRing *ring = &koi->rings[i];
        const Vec2 off = vec2_sub(at, ring->at_m);
        const float out_m = vec2_len(off), runs_m = RING_RUNS_MPS * ring->age_s;
        if (ring->strength > 0 && ring->age_s < KOI_RING_LASTS_S && out_m > 1e-3f &&
            out_m < runs_m + RING_BROAD_M) {
            const float left = ring->strength * (1 - ring->age_s / KOI_RING_LASTS_S);
            goes = vec2_add(goes, vec2_scale(off, RING_PUSHES_MPS * left / out_m));
        }
    }
    const Entity *her = &sim->world.ents[sim->hero_entity];
    const Vec2 off_her = vec2_sub(at, (Vec2){ her->pos.x, her->pos.y });
    const float her_m = fmaxf(vec2_len(off_her), 1e-3f);
    if (her_m < WADES_WIDE_M) {
        const float push =
            WADES_PUSH * vec2_len((Vec2){ her->vel.x, her->vel.y }) * (1 - her_m / WADES_WIDE_M);
        goes = vec2_add(goes, vec2_scale(off_her, push / her_m));
    }
    for (int32_t i = 0; i < koi->count; i++) {
        const KoiFish *fish = &koi->fish[i];
        const Vec2 off = vec2_sub(at, fish->now.at_m);
        const float out_m = vec2_len(off);
        if (fish->now.under_m < FISH_NEAR_M && out_m > 1e-3f && out_m < 0.5f * fish->length_m) {
            goes = vec2_add(goes, vec2_scale(off, FISH_PUSHES_MPS / out_m));
        }
    }
    return goes;
}
