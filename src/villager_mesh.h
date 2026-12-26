/* villager_mesh: the people of the island as closed smooth surfaces for one picture, straight from
 * their joints: simple clothes of a few pipes each, no cloth that moves by itself. Their signs are
 * chosen as hers are (her.glsl), only larger and paler; what is painted on them is in
 * assets/look/stuff.glsl. */
#ifndef VILLAGER_MESH_H
#define VILLAGER_MESH_H
#include "solid_mesh.h"
#include "villagers.h"

/* of all of them */
#define VILLAGER_VERTICES 40000
#define VILLAGER_INDICES 220000

typedef enum { /* stuff.glsl reads these as well: after look_set.h's SET_ */
               FOLK_SKIN = 64,
               FOLK_FACE,
               FOLK_HAIR,
               FOLK_WHITE_HAIR,
               FOLK_STRAW,
               FOLK_ASH,   /* the old man's robe */
               FOLK_OCHRE, /* hers with the basket */
               FOLK_HEMP,  /* the farmer's, undyed */
               FOLK_LEGGINGS,
               FOLK_BELT,
               FOLK_SCARF,
               FOLK_WOOD,
               FOLK_WICKER,
               FOLK_LEAVES,
               FOLK_FOOT, /* bare, in a straw sandal */
               FOLK_LINEN,
               FOLK_END,
               FOLK_DARKNESS = 94, /* the black lining of the bandits (stuff.glsl) */
               FOLK_CAPE = 95      /* straws that hang */
} FolkStuff;

/* MeshVertex.place.y of a robe: 0 .. 1 down the trunk, 1 .. 2 down the skirt, 2 .. 3 down a sleeve
 */

/* places are counted from `origin`; adds to what the mesh holds */
void villager_mesh_add(SolidMesh *mesh, const Villager *v, Vec3 origin, float alpha);
#endif
