#include "glr_gl.h"

#include <assert.h>
#include <stdio.h>

#define SHADER_LOG_CHARS 1024

#define DEFINE_GL(type, name) GLR_HIDDEN type name;
GL_FUNCS(DEFINE_GL)

/* one triangle that covers the picture */
/* clang-format off */
static const char *VERTEX_SRC =
    "#version 330 core\n"
    "void main() {\n"
    "  vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);\n"
    "  gl_Position = vec4(p, 0, 1);\n"
    "}\n";
/* clang-format on */

static GLuint compile(GLenum type, const char *src);

bool glr_gl_load(GlrProcLoader load) {
#define LOAD_GL(type, name)                                  \
    name = (type)load(#name);                                \
    if (!name) {                                             \
        fprintf(stderr, "GL: missing function %s\n", #name); \
        return false;                                        \
    }
    GL_FUNCS(LOAD_GL)
    return true;
}

bool glr_texture_create(GLuint *out_tex, int32_t unit) {
    glGenTextures(1, out_tex);
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D, *out_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return *out_tex != 0;
}

GLuint glr_program_create(const char *fragment_src) {
    return glr_program_link(VERTEX_SRC, fragment_src);
}

GLuint glr_program_link(const char *vertex_src, const char *fragment_src) {
    GLuint vs = compile(GL_VERTEX_SHADER, vertex_src);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragment_src);
    if (!vs || !fs) {
        return 0;
    }
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[SHADER_LOG_CHARS];
        glGetProgramInfoLog(program, sizeof log, NULL, log);
        fprintf(stderr, "GL link: %s\n", log);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint compiled;
    glGetShaderiv(s, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        char log[SHADER_LOG_CHARS];
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        fprintf(stderr, "GL shader: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool glr_gl_ok(const char *stage) {
    bool ok = true;
    for (GLenum err = glGetError(); err != GL_NO_ERROR; err = glGetError()) {
        fprintf(stderr, "GL: error 0x%x during %s\n", err, stage);
        ok = false;
    }
    return ok;
}

bool glr_fbo_is_whole(const char *name) {
    const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (!ok) {
        fprintf(stderr, "look: this card has no framebuffer for the %s\n", name);
    }
    return ok;
}

GLuint glr_corners_make(int32_t count) {
    static const uint16_t ORDER[CORNER_INDICES] = { 0, 1, 2, 0, 2, 3 };
    static uint16_t corners[CORNERS_MAX / 4 * CORNER_INDICES];
    assert(count <= CORNERS_MAX / 4);
    for (int32_t i = 0; i < count * CORNER_INDICES; i++) {
        corners[i] = (uint16_t)(i / CORNER_INDICES * 4 + ORDER[i % CORNER_INDICES]);
    }
    GLuint buffer;
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)count * CORNER_INDICES * 2, corners,
                 GL_STATIC_DRAW);
    return buffer;
}

GLuint glr_target_texture(GLint kept, int32_t width, int32_t height, GLint filter) {
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, kept, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    return texture;
}
