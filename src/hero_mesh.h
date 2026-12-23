/* hero_mesh: her body, hair, clothes and sword as closed smooth surfaces with letters on them,
 * built anew for each display frame from the skeleton (hero_body.h), the cloth (hero_cloth.h) and
 * the sword. */
#ifndef HERO_MESH_H
#define HERO_MESH_H
#include "hero_body.h"
#include "hero_draw.h"
#include "solid_mesh.h"

#define STUFF_FACE STUFF_COUNT /* skin with a face on it, after those of hero_body.h */

/* places are counted from `origin`; adds to what the mesh holds */
void hero_mesh_add(SolidMesh *mesh, const HeroFigure *her, Vec3 origin, float alpha);
#endif
