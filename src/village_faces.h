/* village_faces: flat faces, boxes and beams, measured along the axes of a plot, for those who
 * build the village for the picture. */
#ifndef VILLAGE_FACES_H
#define VILLAGE_FACES_H
#include "village_look.h"

typedef struct Site3 { /* where something is built, and out of what its letters are drawn by chance */
    VillageLook *look;
    const Terrain *terrain;
    Plot plot;    /* x and y of all places are along its axes */
    float base_m; /* z = 0, metres in the world */
    uint32_t seed;
    int32_t first_face;    /* the letters of a face go by its number from there on */
    uint8_t solid, solids; /* the board or beam that is being built, 0: none; the last one */
} Site3;

/* corners: above left, above right, below left, below right, as seen from outside */
void add_face(Site3 *site, const Vec3 corners[4], FaceStuff stuff);
/* NULL when there is no room */
VillageFace *add_face_lit(Site3 *site, const Vec3 corners[4], FaceStuff stuff, float glow);
/* four sides and the top, between any two opposite corners */
void add_box(Site3 *site, Vec3 a_corner, Vec3 b_corner, FaceStuff stuff);
/* a board closed on all six sides: its broad face, and how thick it is behind that */
void add_board(Site3 *site, const Vec3 corners[4], float thick_m, FaceStuff stuff);
/* a square beam between two points, with its ends */
void add_beam(Site3 *site, Vec3 from, Vec3 to, float half_m, FaceStuff stuff);
/* a round post of eight sides that gets thinner upwards */
void add_pole(Site3 *site, Vec3 foot, Vec3 top, Vec2 radius_m, FaceStuff stuff);
/* a cord, drawn as a thin beam */
void add_cord(Site3 *site, Vec3 from, Vec3 to, float half_m, FaceStuff stuff);
/* a round beam between any two points, with its ends */
void add_round_beam(Site3 *site, Vec3 foot, Vec3 top, Vec2 radius_m, FaceStuff stuff);
/* four sheets of paper between two boards, on a cord from the hook, and its lamp */
void add_paper_lantern(Site3 *site, Vec3 hook);
/* one letter that stands on a point and leans; both sides are seen */
void add_leaf(Site3 *site, Vec3 foot, Vec3 tip, float half_m, FaceStuff stuff);
/* the ground there, on the site's own scale */
float ground_at(const Site3 *site, float x, float y);
/* the next number by chance, 0..1, the same for the same site every time */
float any_of(Site3 *site);

/* how many letters it takes, from its corners and its stuff */
void face_count_letters(VillageFace *face);

/* one kind of thing each */
void prop_add_faces(VillageLook *look, const PlacedProp *prop, const Terrain *terrain);
void house_add_faces(VillageLook *look, const House *house, const Terrain *terrain);
/* a place on a wall: along it, before its outer face, over the floor */
Vec3 on_wall(const HouseLine *line, float along_m, float out_m, float up_m);
/* village_room.c: a part of a wall as one sees it from the room; span: from where to where along
 * the wall, up: from below to above. NULL when there is no room */
VillageFace *wall_add_inside(Site3 *site, const HouseLine *line, Vec2 span, Vec2 up,
                             FaceStuff stuff, float glow);
void house_add_room(Site3 *site, const House *house);
void yard_add_faces(VillageLook *look, const Village *village, const Terrain *terrain);
#endif
