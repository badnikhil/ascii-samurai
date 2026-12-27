#include "fnv.h"
#include "villagers.h"

uint32_t villagers_hash(const Villagers *all) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &all->count, sizeof all->count);
    hash = fnv1a_bytes(hash, &all->rng.state, sizeof all->rng.state);
    hash = fnv1a_bytes(hash, &all->lit, sizeof all->lit);
    for (int32_t i = 0; i < all->count; i++) {
        const Villager *v = &all->all[i];
        const int32_t whole[] = { (int32_t)v->kind, v->id,     v->next,         v->along,
                                  (int32_t)v->does, v->sleeps, v->body.grounded };
        const float parts[] = {
            v->body.pos.x, v->body.pos.y,  v->body.pos.z,  v->body.vel.x, v->body.vel.y,
            v->body.vel.z, v->left_s,      v->look_left_s, v->look_rad,   v->vel_mps.x,
            v->vel_mps.y,  v->heading_rad, v->facing_rad,  v->bow.depth,  v->bow.hold_s,
            v->answer_s,   v->stoop,       v->slept_s,     v->load.swing,
            v->nod_s,      v->nodded_s,    v->load.sag_m,  v->load.sag_mps,
            v->load.shoulder_z, v->load.shoulder_mps, (float)v->looks_at,
        };
        const Vec3 held[] = { v->load.grip,          v->load.foot,      v->load.lifted,
                              v->load.basket[0],     v->load.basket[1], v->load.prev_basket[0],
                              v->load.prev_basket[1] };
        const int32_t day[] = { (int32_t)v->tool, (int32_t)v->day.stage, (int32_t)v->day.duty,
                                v->day.home,      v->day.spot,           v->day.node,
                                v->day.round,     v->day.shelters, v->day.runs,
                                v->day.cape };
        const float hours[] = { v->day.left_s,  v->day.door,    v->day.sit,
                                v->day.greet_s, v->day.stuck_s, v->day.gap_m,
                                v->day.hand,    v->day.cover,
                                v->day.speaks };
        if (v->day.found_gone || v->day.gone_s > 0) {
            hash = fnv1a_bytes(hash, &v->day.found_gone, sizeof v->day.found_gone);
            hash = fnv1a_bytes(hash, &v->day.gone_s, sizeof v->day.gone_s);
        }
        hash = fnv1a_bytes(hash, day, sizeof day);
        hash = fnv1a_bytes(hash, hours, sizeof hours);
        hash = fnv1a_bytes(hash, whole, sizeof whole);
        hash = fnv1a_bytes(hash, parts, sizeof parts);
        hash = fnv1a_bytes(hash, held, sizeof held);
        const uint32_t gait = hero_gait_hash(&v->gait);
        hash = fnv1a_bytes(hash, &gait, sizeof gait);
    }
    return hash;
}
