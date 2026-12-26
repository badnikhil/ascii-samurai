/* glr_mesh: a SolidMesh on the card: its triangles and its sheets of letters. Hers stays there, and
 * only her bones and what bends freely follow. */
#ifndef GLR_MESH_H
#define GLR_MESH_H
#include <stdint.h>

#include "glr_gl.h"
#include "look_scene.h"

typedef struct { /* a mesh on the card */
    GLuint vertices, indices, letters, letter_lamps, mesh_vao, letter_vao;
    GLuint motion;  /* 0, or where places and normals come from (glr_mesh_split) */
    uint32_t made;  /* FolkPlaces.made of what is there */
    uint32_t *sent; /* owned: the indices there. Hers never change, and they are a third of her */
    int32_t sent_count, sent_max;
} MeshBuffers;

void glr_mesh_init(MeshBuffers *buffers);
/* what moves in a buffer of its own; then only the two functions below fill it */
void glr_mesh_split(MeshBuffers *buffers);
void glr_mesh_shutdown(MeshBuffers *buffers);
void glr_mesh_upload(MeshBuffers *buffers, const SolidMesh *mesh);
void glr_bones_init(void);
void glr_bones_shutdown(void);
void glr_mesh_upload_folk(MeshBuffers *buffers, const LookScene *look);
/* her mesh, and her bones into the block Bones, which it binds */
void glr_mesh_upload_her(MeshBuffers *buffers, const LookScene *look);
#endif
