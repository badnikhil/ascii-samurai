#include "glr_deer.h"

#include "glr_mesh.h"

#define PIPES_BINDING 3 /* of the block Pipes */

static MeshBuffers buffers;
static GLuint pipes_buffer;
static bool has_forms; /* the card has them, and the programs know their block */

static int32_t shown(const LookDeer *deer);

void glr_deer_init(void) {
    glr_mesh_init(&buffers);
    glGenBuffers(1, &pipes_buffer);
    has_forms = false;
}

void glr_deer_shutdown(void) {
    glr_mesh_shutdown(&buffers);
    glDeleteBuffers(1, &pipes_buffer);
    pipes_buffer = 0;
}

void glr_deer_upload(const LookScene *look) {
    const LookDeer *deer = &look->deer;
    if (shown(deer) == 0) {
        return;
    }
    if (!has_forms) {
        has_forms = true;
        glr_mesh_upload(&buffers, &deer->forms.mesh);
        static const ProgramId THEIRS[] = { PROGRAM_DEER, PROGRAM_DEER_SHADOW };
        for (int32_t i = 0; i < 2; i++) {
            const GLuint id = glr_program(THEIRS[i]);
            glUniformBlockBinding(id, glGetUniformBlockIndex(id, "Pipes"), PIPES_BINDING);
        }
    }
    glBindBuffer(GL_UNIFORM_BUFFER, pipes_buffer);
    glBufferData(GL_UNIFORM_BUFFER, sizeof deer->pipes, deer->pipes, GL_STREAM_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, PIPES_BINDING, pipes_buffer);
}

void glr_deer_draw(const LookScene *look, LookPass pass) {
    const LookDeer *deer = &look->deer;
    if (shown(deer) == 0) {
        return;
    }
    const bool is_shadow = pass == PASS_SHADOW_NEAR || pass == PASS_SHADOW_FAR;
    const ProgramId program = is_shadow ? PROGRAM_DEER_SHADOW : PROGRAM_DEER;
    glr_program_use(program, pass);
    glUniform1f(glr_program_place(program, "uSummer"), deer->summer);
    glBindVertexArray(buffers.mesh_vao);
    int32_t first = 0;
    for (int32_t kind = 0; kind < DEER_KINDS; first += deer->count[kind++]) {
        if (deer->count[kind] == 0) {
            continue;
        }
        const DeerNet net = is_shadow ? deer->forms.coarse[kind] : deer->forms.fine[kind];
        glUniform1i(glr_program_place(program, "uFirst"), first);
        glDrawElementsInstanced(GL_TRIANGLES, net.count, GL_UNSIGNED_INT,
                                (const void *)((size_t)net.first * sizeof(uint32_t)),
                                deer->count[kind]);
    }
}

static int32_t shown(const LookDeer *deer) {
    int32_t sum = 0;
    for (int32_t kind = 0; kind < DEER_KINDS; kind++) {
        sum += deer->count[kind];
    }
    return sum;
}
