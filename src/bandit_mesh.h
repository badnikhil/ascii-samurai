/* bandit_mesh: the three men as closed smooth surfaces for one picture, straight from their joints
 * and swords. It reads nothing but the Bandit and keeps nothing. Clothes hang from the axes of his
 * own body, never from up and down in the world: he may kneel or lie. Their signs are chosen as
 * hers are (her.glsl); what is painted on them is in assets/look/stuff.glsl. */
#ifndef BANDIT_MESH_H
#define BANDIT_MESH_H
#include "bandits.h"
#include "solid_mesh.h"

/* of all three */
#define BANDIT_VERTICES 30000
#define BANDIT_INDICES 160000

/* places are counted from `origin`; adds to what the mesh holds */
void bandit_mesh_add(SolidMesh *mesh, const Bandit *bandit, Vec3 origin, float alpha);
#endif
