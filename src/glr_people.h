/* glr_people: draws her and the men, who are drawn as she is, by any of the programs for them. Part
 * of the 3D picture (glr_look.c). */
#ifndef GLR_PEOPLE_H
#define GLR_PEOPLE_H
#include "glr_mesh.h"
#include "glr_programs.h"
#include "look_scene.h"

typedef struct {
    const MeshBuffers *hero, *folk; /* no bones carry the men */
    float px_per_m;                 /* of the picture, at 1 m from the eye */
} GlrPeople;

void glr_people_draw(const LookScene *look, const GlrPeople *people, ProgramId id, LookPass pass);
#endif
