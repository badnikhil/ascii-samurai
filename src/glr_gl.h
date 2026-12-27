/* glr_gl: what the files of the renderer (glr*.c) share and nobody else includes: the GL functions
 * they use, loaded by name in glr_init, and small helpers round them. */
#ifndef GLR_GL_H
#define GLR_GL_H
#include <stdbool.h>
#include <stdint.h>

#include <GL/glcorearb.h>

#include "glr.h"

/* clang-format off */
#define GL_FUNCS(X)                                                                                \
    X(PFNGLGETSTRINGPROC, glGetString)                                                             \
    X(PFNGLFRAMEBUFFERTEXTURELAYERPROC, glFramebufferTextureLayer)                                 \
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
                            X(PFNGLUNIFORM4FVPROC, glUniform4fv)                                   \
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
    X(PFNGLSCISSORPROC, glScissor)                                                                 \
    X(PFNGLTEXIMAGE2DMULTISAMPLEPROC, glTexImage2DMultisample)                                     \
    X(PFNGLFENCESYNCPROC, glFenceSync)                                                             \
    X(PFNGLCLIENTWAITSYNCPROC, glClientWaitSync)                                                   \
    X(PFNGLDELETESYNCPROC, glDeleteSync)                                                           \
    X(PFNGLFLUSHPROC, glFlush)                                                                     \
    X(PFNGLCOLORMASKPROC, glColorMask)                                                             \
    X(PFNGLUNIFORM4IVPROC, glUniform4iv)                                                           \
    X(PFNGLUNIFORM4FVPROC, glUniform4fv)                                                           \
    X(PFNGLGENERATEMIPMAPPROC, glGenerateMipmap)                                                   \
    X(PFNGLENABLEPROC, glEnable)                                                                   \
    X(PFNGLDISABLEPROC, glDisable)                                                                 \
    X(PFNGLDEPTHFUNCPROC, glDepthFunc)                                                             \
    X(PFNGLDEPTHMASKPROC, glDepthMask)                                                             \
    X(PFNGLCULLFACEPROC, glCullFace)                                                               \
    X(PFNGLBLENDFUNCPROC, glBlendFunc)                                                             \
    X(PFNGLPOLYGONOFFSETPROC, glPolygonOffset)                                                     \
    X(PFNGLDRAWBUFFERPROC, glDrawBuffer)                                                           \
    X(PFNGLDRAWBUFFERSPROC, glDrawBuffers)                                                         \
    X(PFNGLCLEARBUFFERFVPROC, glClearBufferfv)                                                     \
    X(PFNGLRENDERBUFFERSTORAGEPROC, glRenderbufferStorage)                                         \
    X(PFNGLREADBUFFERPROC, glReadBuffer)                                                           \
    X(PFNGLGENBUFFERSPROC, glGenBuffers)                                                           \
    X(PFNGLCOPYBUFFERSUBDATAPROC, glCopyBufferSubData)                                             \
    X(PFNGLBINDBUFFERPROC, glBindBuffer)                                                           \
    X(PFNGLBUFFERDATAPROC, glBufferData)                                                           \
    X(PFNGLBUFFERSUBDATAPROC, glBufferSubData)                                                     \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers)                                                     \
    X(PFNGLBINDBUFFERBASEPROC, glBindBufferBase)                                                   \
    X(PFNGLGETUNIFORMBLOCKINDEXPROC, glGetUniformBlockIndex)                                       \
    X(PFNGLUNIFORMBLOCKBINDINGPROC, glUniformBlockBinding)                                         \
    X(PFNGLGETACTIVEUNIFORMBLOCKIVPROC, glGetActiveUniformBlockiv)                                 \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)                                         \
    X(PFNGLVERTEXATTRIBIPOINTERPROC, glVertexAttribIPointer)                                       \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray)                                 \
    X(PFNGLTRANSFORMFEEDBACKVARYINGSPROC, glTransformFeedbackVaryings)                             \
    X(PFNGLBEGINTRANSFORMFEEDBACKPROC, glBeginTransformFeedback)                                   \
    X(PFNGLENDTRANSFORMFEEDBACKPROC, glEndTransformFeedback)                                       \
    X(PFNGLVERTEXATTRIB4FPROC, glVertexAttrib4f)                                                   \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray)                               \
    X(PFNGLVERTEXATTRIBDIVISORPROC, glVertexAttribDivisor)                                         \
    X(PFNGLDRAWELEMENTSPROC, glDrawElements)                                                       \
    X(PFNGLDRAWARRAYSINSTANCEDPROC, glDrawArraysInstanced)                                         \
    X(PFNGLFRAMEBUFFERTEXTURELAYERPROC, glFramebufferTextureLayer)                                 \
    X(PFNGLDRAWELEMENTSINSTANCEDPROC, glDrawElementsInstanced)                                     \
    X(PFNGLTEXIMAGE3DPROC, glTexImage3D)                                                           \
    X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers)                                               \
    X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer)                                               \
    X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, glRenderbufferStorageMultisample)                   \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer)                                 \
    X(PFNGLDELETERENDERBUFFERSPROC, glDeleteRenderbuffers)                                         \
    X(PFNGLGENSAMPLERSPROC, glGenSamplers)                                                         \
    X(PFNGLBINDSAMPLERPROC, glBindSampler)                                                         \
    X(PFNGLDELETESAMPLERSPROC, glDeleteSamplers)                                                   \
    X(PFNGLSAMPLERPARAMETERIPROC, glSamplerParameteri)                                             \
    X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer)
/* clang-format on */

/* hidden: a driver's library must never take one of them for its own function */
#define GLR_HIDDEN __attribute__((visibility("hidden")))
#define DECLARE_GL(type, name) extern GLR_HIDDEN type name;
GL_FUNCS(DECLARE_GL)

#define GLSL_TEXT(token) #token
#define GLSL_INT(name) GLSL_TEXT(name) /* a number from a header, in the source text */

/* false, with a message, when the card lacks one of GL_FUNCS */
MUST_CHECK bool glr_gl_load(GlrProcLoader load);
/* a texture on that unit, one texel for each pixel, its edge going on for ever */
bool glr_texture_create(GLuint *out_tex, int32_t unit);
/* 0, with a message, when the source does not compile or link */
GLuint glr_program_create(const char *fragment_src);
GLuint glr_program_link(const char *vertex_src, const char *fragment_src);
bool glr_gl_ok(const char *stage);
/* the framebuffer that is bound; false, with a message, when the card cannot draw into it */
bool glr_fbo_is_whole(const char *name);
/* a texture to draw into and read from, bound to the active unit */
GLuint glr_target_texture(GLint kept, int32_t width, int32_t height, GLint filter);
/* PERF: the two triangles of a four-cornered thing share two corners, so each is worked out once: the
 * indices for `count` of them, corner 4 n + 0 .. 3 being those of the nth, round it. Bound to the
 * vertex array that is bound now, to be drawn with GL_UNSIGNED_SHORT. */
#define CORNER_INDICES 6 /* for each */
#define CORNERS_MAX 16384
GLuint glr_corners_make(int32_t count);
#endif
