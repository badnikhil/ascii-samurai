#include "look_folk.h"

#include <string.h>

#include "bandit_mesh.h"

FolkWork folk_work_begin(const FolkWork *work) {
    FolkPlaces *places = work->places;
    bool are_same = places->count == work->bandits->count;
    for (int32_t i = 0; are_same && i < places->count; i++) {
        const Bandit *bandit = &work->bandits->all[i];
        are_same = places->kind[i] == bandit->kind &&
                   memcmp(places->has_sword[i], bandit->has_sword, sizeof bandit->has_sword) == 0;
    }
    if (!are_same) {
        places->count = 0;
    }
    return *work;
}

int32_t folk_work_parts(const FolkWork *work) {
    return work->places->count;
}

void folk_work_do(FolkWork *work, int32_t part) {
    const MeshEnd *end = &work->places->end[part];
    SolidMesh own = *work->mesh; /* the same arrays, but only his places in them */
    own.vertex_count = part > 0 ? end[-1].vertex : 0;
    own.index_count = part > 0 ? end[-1].index : 0;
    own.vertex_max = end->vertex;
    own.index_max = end->index;
    bandit_mesh_add(&own, &work->bandits->all[part], work->origin, work->alpha);
    work->fits[part] =
        own.left_out == 0 && own.vertex_count == end->vertex && own.index_count == end->index;
    mesh_motion(work->mesh, part > 0 ? end[-1].vertex : 0, end->vertex, work->motion);
}

void folk_work_end(FolkWork *work) {
    FolkPlaces *places = work->places;
    const Bandits *bandits = work->bandits;
    bool all_fit = places->count == bandits->count;
    for (int32_t i = 0; i < places->count; i++) {
        all_fit = all_fit && work->fits[i];
    }
    if (all_fit && places->count > 0) {
        work->mesh->vertex_count = places->end[places->count - 1].vertex;
        work->mesh->index_count = places->end[places->count - 1].index;
        return;
    }
    mesh_clear(work->mesh);
    places->made += places->count > 0 || bandits->count > 0;
    places->count = bandits->count;
    for (int32_t i = 0; i < bandits->count; i++) {
        bandit_mesh_add(work->mesh, &bandits->all[i], work->origin, work->alpha);
        places->end[i] = (MeshEnd){ work->mesh->vertex_count, work->mesh->index_count };
        places->kind[i] = bandits->all[i].kind;
        memcpy(places->has_sword[i], bandits->all[i].has_sword, sizeof places->has_sword[i]);
    }
    mesh_motion(work->mesh, 0, work->mesh->vertex_count, work->motion);
}
