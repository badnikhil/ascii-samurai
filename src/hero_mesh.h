/* hero_mesh: her body, hair, clothes and sword as closed smooth surfaces with letters on them, for
 * one picture: from the skeleton (hero_body.h), the cloth (hero_cloth.h) and the sword. The parts
 * are cut once (hero_form.h) by hero_head, hero_hand, hero_dress, hero_drape, hero_foot and
 * hero_katana; what is painted on them is in assets/look/stuff.glsl. */
#ifndef HERO_MESH_H
#define HERO_MESH_H
#include "hero_body.h"
#include "hero_draw.h"
#include "solid_mesh.h"

#define STUFF_MASK 28   /* lacquer; 15 to 27 are ThingStuff (look_set.h) */
#define STUFF_THROAT 29 /* the plates under it */
#define STUFF_HOOD 30   /* dark cloth round her head and neck, under the mask */
#define STUFF_UNDER 31  /* that, and lower the white collar she wears under the robe */

/* places are counted from `origin`; adds to what the mesh holds */
void hero_mesh_add(SolidMesh *mesh, const HeroFigure *her, Vec3 origin, float alpha);
#endif
