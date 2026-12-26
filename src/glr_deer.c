#include "glr_deer.h"

#include "glr_mesh.h"

static MeshBuffers buffers;

void glr_deer_init(void) {
    glr_mesh_init(&buffers);
}

void glr_deer_shutdown(void) {
    glr_mesh_shutdown(&buffers);
}

void glr_deer_upload(const LookScene *look) {
    if (look->deer.mesh.index_count > 0) {
        glr_mesh_upload(&buffers, &look->deer.mesh);
    }
}

void glr_deer_draw(const LookScene *look, LookPass pass) {
    if (look->deer.mesh.index_count == 0) {
        return;
    }
    const bool is_shadow = pass == PASS_SHADOW_NEAR || pass == PASS_SHADOW_FAR;
    const ProgramId program = is_shadow ? PROGRAM_DEER_SHADOW : PROGRAM_DEER;
    glr_program_use(program, pass);
    glUniform1f(glr_program_place(program, "uSummer"), look->deer.summer);
    glBindVertexArray(buffers.mesh_vao);
    glDrawElements(GL_TRIANGLES, look->deer.mesh.index_count, GL_UNSIGNED_INT, NULL);
}
