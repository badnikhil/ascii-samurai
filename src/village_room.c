/* the inside of a house, as far as one sees it through a door that is cut or burnt. Heights are
 * over its floor. */
#include <math.h>

#include "village_faces.h"

#define INSIDE_M 0.05f /* so far behind the outer face of a wall is its inner one */
#define LAMP_HALF_M 0.13f
#define CEILING_M (HOUSE_DOOR_UP_M + 0.38f) /* or as high as the roof lets it */

/* a part of a wall as one sees it from the room */
VillageFace *wall_add_inside(Site3 *site, const HouseLine *line, Vec2 span, Vec2 up,
                               FaceStuff stuff, float glow) {
    return add_face_lit(site,
                 (Vec3[4]){ on_wall(line, span.y, -INSIDE_M, up.y),
                            on_wall(line, span.x, -INSIDE_M, up.y),
                            on_wall(line, span.y, -INSIDE_M, up.x),
                            on_wall(line, span.x, -INSIDE_M, up.x) },
                 stuff, glow);
}

/* What is seen through a cut: one room with a floor of boards, a ceiling, a chest at the back and
 * a paper lamp on a cord. The paper doors have their inner side from village_house.c. */
void house_add_room(Site3 *site, const House *house) {
    const Vec2 half = house->walls.half_m;
    const float top_m = house->wall_top_m - house->floor_m;
    for (int32_t wall = 0; wall < WALL_COUNT; wall++) {
        const HouseLine line = house_line(house, (HouseWall)wall);
        for (int32_t i = 0; i < line.bays; i++) {
            const Vec2 span = { line.bay_m * (float)i, line.bay_m * (float)(i + 1) };
            const uint8_t bay = house->bay[wall][i];
            const float from_m = bay == BAY_PLASTER ? 0 : HOUSE_DOOR_UP_M;
            if (bay == BAY_BOARDS) {
                (void)wall_add_inside(site, &line, span, (Vec2){ 0, from_m }, FACE_BOARDS, 0);
            }
            (void)wall_add_inside(site, &line, span, (Vec2){ from_m, top_m }, FACE_PLASTER, 0);
        }
    }
    const Vec2 in = { half.x - INSIDE_M, half.y - INSIDE_M };
    const float up_m = clampf(top_m - house->eave_out_m * house->roof_rise, HOUSE_DOOR_UP_M + 0.04f,
                              CEILING_M);
    add_face(site,
             (Vec3[4]){ { -in.x, in.y, 0.01f }, { in.x, in.y, 0.01f }, { -in.x, -in.y, 0.01f },
                        { in.x, -in.y, 0.01f } },
             FACE_BOARDS);
    add_face(site,
             (Vec3[4]){ { -in.x, -in.y, up_m }, { in.x, -in.y, up_m },
                        { -in.x, in.y, up_m }, { in.x, in.y, up_m } },
             FACE_BOARDS);
    const Vec3 lamp = house_lamp_m(house);
    add_box(site, (Vec3){ lamp.x - 0.9f, in.y - 0.5f, 0 }, (Vec3){ lamp.x + 0.5f, in.y, 0.85f },
            FACE_BOARDS);
    const float r = LAMP_HALF_M;
    for (int32_t i = 0; i < 4; i++) {
        static const Vec2 RING[5] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };
        const Vec2 a = RING[i], b = RING[i + 1];
        add_face_lit(site,
                     (Vec3[4]){ { lamp.x + r * a.x, lamp.y + r * a.y, lamp.z + 1.5f * r },
                                { lamp.x + r * b.x, lamp.y + r * b.y, lamp.z + 1.5f * r },
                                { lamp.x + r * a.x, lamp.y + r * a.y, lamp.z - 1.5f * r },
                                { lamp.x + r * b.x, lamp.y + r * b.y, lamp.z - 1.5f * r } },
                     FACE_LANTERN, 1);
    }
}
