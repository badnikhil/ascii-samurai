#include "villager_door.h"

#include "villager_mesh.h"

#define TALL_M 1.88f /* as the doors of village_house.c */
#define DARK_OUT_M 0.012f
#define LEAF_OUT_M 0.055f /* before the other leaf and the post between them */
#define EDGE_M 0.02f
#define PART 250 /* the villagers' own end before that */

typedef struct {
    float x, out_m; /* along the front, and before the wall */
} BoardLine;

static void add_board(SolidMesh *mesh, const House *house, Vec3 origin, const BoardLine *lines,
                      int32_t count, int32_t stuff);

void villager_door_add(SolidMesh *mesh, const House *house, float open, Vec3 origin) {
    if (open <= 0) {
        return;
    }
    const Vec2 way = house_doorway(house);
    const float left = way.x - way.y, right = way.x + way.y;
    const BoardLine dark[2] = { { left, DARK_OUT_M }, { right, DARK_OUT_M } };
    add_board(mesh, house, origin, dark, 2, FOLK_DARKNESS);
    const float eased = open * open * (3 - 2 * open);
    const float slid_m = (house->door ? 1 : -1) * 2 * way.y * 0.94f * eased;
    const float a = left + slid_m, b = right + slid_m;
    const BoardLine leaf[6] = { { a, 0 },
                                { a, LEAF_OUT_M },
                                { a + EDGE_M, LEAF_OUT_M },
                                { b - EDGE_M, LEAF_OUT_M },
                                { b, LEAF_OUT_M },
                                { b, 0 } };
    add_board(mesh, house, origin, leaf, 6, FOLK_WOOD);
}

/* upright, from the lintel down to the floor */
static void add_board(SolidMesh *mesh, const House *house, Vec3 origin, const BoardLine *lines,
                      int32_t count, int32_t stuff) {
    enum { ROWS = 5 };
    Vec3 points[6 * ROWS];
    for (int32_t i = 0; i < count * ROWS; i++) {
        const BoardLine *line = &lines[i % count];
        const Vec2 at =
            plot_to_world(&house->walls, (Vec2){ line->x, -house->walls.half_m.y - line->out_m });
        const float up_m = TALL_M * (1 - (float)(i / count) / (ROWS - 1));
        points[i] = vec3_sub((Vec3){ at.x, at.y, house->floor_m + up_m }, origin);
    }
    const int32_t first = mesh->vertex_count;
    mesh_add_net(mesh, &(MeshNet){
                           .points = points, .cols = count, .rows = ROWS, .stuff = (uint8_t)stuff });
    const float wide_m = 2 * house_doorway(house).y;
    for (int32_t i = first; i < mesh->vertex_count; i++) {
        MeshVertex *vertex = &mesh->vertices[i];
        vertex->weave = (Vec3){ vertex->place.x, vertex->place.y * TALL_M, wide_m };
        vertex->part = PART;
    }
}
