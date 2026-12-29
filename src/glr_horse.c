#include "glr_horse.h"

#include "glr_mesh.h"

#define PIPES_BINDING 5 /* of the block Pipes */

static MeshBuffers buffers;
static GLuint pipes_buffer;
static bool has_form; /* the card has it, and the programs know their block */

#define BACK_FULL_MM 2.5f

static void draw_with(const LookScene *look, ProgramId id, LookPass pass);

void glr_horse_init(void) {
    glr_mesh_init(&buffers);
    glGenBuffers(1, &pipes_buffer);
    has_form = false;
}

void glr_horse_shutdown(void) {
    glr_mesh_shutdown(&buffers);
    glDeleteBuffers(1, &pipes_buffer);
    pipes_buffer = 0;
}

void glr_horse_upload(const LookScene *look) {
    const LookHorse *horse = &look->horse;
    if (!horse->is_seen) {
        return;
    }
    if (!has_form) {
        has_form = true;
        glr_mesh_upload(&buffers, &horse->form);
        static const ProgramId ITS[] = { PROGRAM_HORSE, PROGRAM_HORSE_SHADOW, PROGRAM_HORSE_STILL };
        for (int32_t i = 0; i < 3; i++) {
            const GLuint id = glr_program(ITS[i]);
            glUniformBlockBinding(id, glGetUniformBlockIndex(id, "Pipes"), PIPES_BINDING);
        }
    }
    glBindBuffer(GL_UNIFORM_BUFFER, pipes_buffer);
    glBufferData(GL_UNIFORM_BUFFER, sizeof horse->pipes, horse->pipes, GL_STREAM_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, PIPES_BINDING, pipes_buffer);
}

void glr_horse_draw(const LookScene *look, LookPass pass) {
    const bool is_shadow = pass == PASS_SHADOW_NEAR || pass == PASS_SHADOW_FAR;
    draw_with(look, is_shadow ? PROGRAM_HORSE_SHADOW : PROGRAM_HORSE, pass);
}

void glr_horse_draw_still(const LookScene *look) {
    draw_with(look, PROGRAM_HORSE_STILL, PASS_PICTURE);
}

static void draw_with(const LookScene *look, ProgramId id, LookPass pass) {
    if (!look->horse.is_seen) {
        return;
    }
    glr_program_use(id, pass);
    const bool snows = !(look->tricks_off & LOOK_SNOW);
    glUniform1f(glr_program_place(id, "uOnBack"),
                snows ? fminf(look->snow->on_horse_mm / BACK_FULL_MM, 1) : 0);
    glBindVertexArray(buffers.mesh_vao);
    glDrawElements(GL_TRIANGLES, look->horse.form.index_count, GL_UNSIGNED_INT, NULL);
}
