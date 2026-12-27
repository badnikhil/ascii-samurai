/* hero_mesh: her body, hair, clothes and sword as closed smooth surfaces with letters on them, for
 * one picture: from the skeleton (hero_body.h), the cloth (hero_cloth.h) and the sword. The parts
 * are cut once (hero_form.h) by hero_head, hero_hand, hero_dress, hero_drape, hero_foot and
 * hero_katana; what is painted on them is in assets/look/stuff.glsl. */
#ifndef HERO_MESH_H
#define HERO_MESH_H
#include "hero_body.h"
#include "hero_drape.h"
#include "hero_draw.h"
#include "hero_form.h"
#include "solid_mesh.h"

#define STUFF_SCARF 28 /* 15 to 27 are ThingStuff (look_set.h) */
#define STUFF_FACE 29  /* her skin, with what is painted on it */
#define STUFF_HOOD 30  /* dark cloth round her neck, under the scarf */
#define STUFF_EYE 32
#define STUFF_HAT 33
#define STUFF_TABI 34  /* her socks: white cotton */
#define STUFF_UNDER 31 /* that, and lower the white collar she wears under the robe */

/* stuff.glsl reads these as well. MeshVertex.place on her face is a share of a square so wide, seen
 * from the front, its middle in the middle of the skull. */
#define FACE_SQUARE_M 0.24f
#define PLEAT_STEEP 0.13f /* the share of a pleat that is its short side */

/* Places are counted from `origin`. Without `bones` it adds to what the mesh holds; with them the
 * mesh is hers alone, and stays as it is from picture to picture (forms_begin). `sleeves` or NULL.
 */
void hero_mesh_add(SolidMesh *mesh, const HeroFigure *her, Vec3 origin, float alpha,
                   FormBones *bones, SleeveMemory *sleeves);
/* her joints as they are drawn: arms that hang are held off the hakama */
BodyPose hero_mesh_pose(const HeroFigure *her, float alpha);
#endif
