/* hero_mesh: her body, hair, clothes and sword as closed smooth surfaces with letters on them, for
 * one picture: from the skeleton (hero_body.h), the cloth (hero_cloth.h) and the sword. The parts
 * are cut once (hero_form.h) by hero_head, hero_hand, hero_dress, hero_drape, hero_foot and
 * hero_katana; what is painted on them is in assets/look/stuff.glsl. */
#ifndef HERO_MESH_H
#define HERO_MESH_H
#include "hero_body.h"
#include "hero_draw.h"
#include "solid_mesh.h"

#define STUFF_FACE STUFF_COUNT /* skin with a face on it, after those of hero_body.h */
#define HERO_FINE_LETTER 0.58f /* letters on face, neck and hands against those on her clothes */

/* places are counted from `origin`; adds to what the mesh holds */
void hero_mesh_add(SolidMesh *mesh, const HeroFigure *her, Vec3 origin, float alpha);
#endif
