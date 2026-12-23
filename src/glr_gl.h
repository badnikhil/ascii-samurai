/* glr_gl: what the files of the renderer (glr*.c) share and nobody else includes: the GL functions
 * they use, loaded by name in glr_init, and small helpers round them. */
#ifndef GLR_GL_H
#define GLR_GL_H
#include <stdbool.h>
#include <stdint.h>

#include <GL/glcorearb.h>

/* clang-format off */
#define GL_FUNCS(X)                                                                                \
    X(PFNGLGETSTRINGPROC, glGetString)                                                             \
    X(PFNGLGETERRORPROC, glGetError)                                                               \
    X(PFNGLGETINTEGERVPROC, glGetIntegerv)                                                         \
    X(PFNGLVIEWPORTPROC, glViewport)                                                               \
    X(PFNGLCLEARCOLORPROC, glClearColor)                                                           \
    X(PFNGLCLEARPROC, glClear)                                                                     \
    X(PFNGLDRAWARRAYSPROC, glDrawArrays)                                                           \
    X(PFNGLFINISHPROC, glFinish)                                                                   \
    X(PFNGLGENTEXTURESPROC, glGenTextures)                                                         \
    X(PFNGLBINDTEXTUREPROC, glBindTexture)                                                         \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture)                                                     \
    X(PFNGLTEXPARAMETERIPROC, glTexParameteri) X(PFNGLTEXIMAGE2DPROC, glTexImage2D) X(             \
        PFNGLTEXSUBIMAGE2DPROC, glTexSubImage2D) X(PFNGLPIXELSTOREIPROC, glPixelStorei)            \
        X(PFNGLDELETETEXTURESPROC, glDeleteTextures) X(PFNGLCREATESHADERPROC, glCreateShader) X(   \
            PFNGLSHADERSOURCEPROC, glShaderSource) X(PFNGLCOMPILESHADERPROC, glCompileShader)      \
            X(PFNGLGETSHADERIVPROC, glGetShaderiv) X(                                              \
                PFNGLGETSHADERINFOLOGPROC,                                                         \
                glGetShaderInfoLog) X(PFNGLDELETESHADERPROC,                                       \
                                      glDeleteShader) X(PFNGLCREATEPROGRAMPROC, glCreateProgram)   \
                X(PFNGLATTACHSHADERPROC, glAttachShader) X(PFNGLLINKPROGRAMPROC, glLinkProgram) X( \
                    PFNGLGETPROGRAMIVPROC,                                                         \
                    glGetProgramiv) X(PFNGLGETPROGRAMINFOLOGPROC,                                  \
                                      glGetProgramInfoLog) X(PFNGLUSEPROGRAMPROC, glUseProgram)    \
                    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram) X(PFNGLGETUNIFORMLOCATIONPROC,      \
                                                                 glGetUniformLocation)             \
                        X(PFNGLUNIFORM1IPROC, glUniform1i) X(PFNGLUNIFORM1FPROC, glUniform1f) X(   \
                            PFNGLUNIFORM2FPROC, glUniform2f) X(PFNGLUNIFORM4FPROC, glUniform4f)    \
                            X(PFNGLUNIFORM3FPROC, glUniform3f)                                     \
                            X(PFNGLUNIFORM2FVPROC, glUniform2fv)                                   \
                            X(PFNGLGENVERTEXARRAYSPROC,                                            \
                              glGenVertexArrays) X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray)    \
                                X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays) X(            \
                                    PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers)                   \
                                    X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) X(              \
                                        PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D)     \
                                        X(PFNGLCHECKFRAMEBUFFERSTATUSPROC,                         \
                                          glCheckFramebufferStatus)                                \
                                            X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers)   \
                                                X(PFNGLREADPIXELSPROC, glReadPixels)               \
                                                    X(PFNGLGENQUERIESPROC, glGenQueries)           \
                                                        X(PFNGLBEGINQUERYPROC, glBeginQuery)       \
                                                            X(PFNGLENDQUERYPROC, glEndQuery)       \
                                                                X(PFNGLGETQUERYOBJECTUI64VPROC,    \
                                                                  glGetQueryObjectui64v)           \
                                                                    X(PFNGLDELETEQUERIESPROC,      \
                                                                      glDeleteQueries)             \
    X(PFNGLGENERATEMIPMAPPROC, glGenerateMipmap)
/* clang-format on */

/* hidden: a driver's library must never take one of them for its own function */
#define GLR_HIDDEN __attribute__((visibility("hidden")))
#define DECLARE_GL(type, name) extern GLR_HIDDEN type name;
GL_FUNCS(DECLARE_GL)

#define GLSL_TEXT(token) #token
#define GLSL_INT(name) GLSL_TEXT(name) /* a number from a header, in the source text */

/* a texture on that unit, one texel for each pixel, its edge going on for ever */
bool glr_texture_create(GLuint *out_tex, int32_t unit);
/* 0, with a message, when the source does not compile or link */
GLuint glr_program_create(const char *fragment_src);
bool glr_gl_ok(const char *stage);
#endif
