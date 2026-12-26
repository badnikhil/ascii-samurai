#include "look_taper.h"

#include "sim.h"
#include "villager_day.h"

#define SHINES 0.30f /* of what lights a yard */
#define SIGN_M 0.045f

static void add_flame(SolidMesh *things, Vec3 at, uint8_t lamp);

void look_tapers_collect(LookScene *look, const Villagers *folk, float alpha) {
    LookSet *set = &look->set;
    for (int32_t i = 0; i < folk->count; i++) {
        const Villager *v = &folk->all[i];
        if (v->tool != TOOL_TAPER || v->sleeps || villager_is_in(v) ||
            set->lamp_count == LOOK_LAMPS) {
            continue;
        }
        const Vec3 at = vec3_lerp(v->load.prev_grip, v->load.grip, alpha);
        set->lamp[set->lamp_count] = (LookLamp){ 0 };
        set->lamps[set->lamp_count++] =
            (Vec4){ at.x - set->at.x, at.y - set->at.y, at.z + 0.05f - set->at.z, SHINES };
        add_flame(&look->things, vec3_sub(at, look->origin), (uint8_t)set->lamp_count);
    }
}

static void add_flame(SolidMesh *things, Vec3 at, uint8_t lamp) {
    enum { RINGS = 4, COLS = 6 };
    static const Vec2 SHAPE[RINGS] = {
        { 0.002f, 0.115f }, { 0.018f, 0.070f }, { 0.026f, 0.030f }, { 0.006f, 0.0f }
    };
    MeshRing rings[RINGS];
    for (int32_t i = 0; i < RINGS; i++) {
        rings[i] = (MeshRing){ vec3_add(at, (Vec3){ 0, 0, SHAPE[i].y }),
                               { SHAPE[i].x, 0, 0 },
                               { 0, SHAPE[i].x, 0 } };
    }
    Vec3 points[RINGS * COLS];
    mesh_net_round(rings, RINGS, COLS, points);
    const int32_t vertex = things->vertex_count, letter = things->letter_count;
    const MeshNet net = { points, COLS, RINGS, true, SET_FLAME, MESH_KEPT + 9 };
    mesh_add_net(things, &net);
    mesh_add_letters(things, &net, (Vec2){ 0.6f * SIGN_M, SIGN_M });
    for (int32_t i = vertex; i < things->vertex_count; i++) {
        things->vertices[i].part = lamp;
    }
    for (int32_t i = letter; i < things->letter_count; i++) {
        things->letters[i].lamp = lamp;
        things->letters[i].place.y = 1; /* how bright */
    }
}
