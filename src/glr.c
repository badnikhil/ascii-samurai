#include "glr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <GL/glcorearb.h>

#define ATLAS_MAGIC "ATL1"
#define ATLAS_HEADER_WORDS 3
#define RGB_BYTES 3
#define TEXTURE_COUNT 4
#define QUERY_FRAMES                                                           \
  2 /* double-buffered timer queries: read last frame's, never stall */
#define SHADER_LOG_CHARS 1024
#define NS_PER_MS 1e-6f

enum { TEX_WORLD, TEX_FINE, TEX_ATLAS_WORLD, TEX_ATLAS_FINE, TEX_FBO };

/* only the GL functions this file uses, loaded by name */
#define GL_FUNCS(X)                                                                       \
  X(PFNGLGETSTRINGPROC, glGetString)                                                      \
  X(PFNGLGETERRORPROC, glGetError) X(PFNGLVIEWPORTPROC, glViewport) X(                    \
      PFNGLCLEARCOLORPROC,                                                                \
      glClearColor) X(PFNGLCLEARPROC,                                                     \
                      glClear) X(PFNGLDRAWARRAYSPROC,                                     \
                                 glDrawArrays) X(PFNGLFINISHPROC,                         \
                                                 glFinish) X(PFNGLGENTEXTURESPROC,        \
                                                             glGenTextures)               \
      X(PFNGLBINDTEXTUREPROC, glBindTexture) X(                                           \
          PFNGLACTIVETEXTUREPROC,                                                         \
          glActiveTexture) X(PFNGLTEXPARAMETERIPROC,                                      \
                             glTexParameteri) X(PFNGLTEXIMAGE2DPROC,                      \
                                                glTexImage2D) X(PFNGLTEXSUBIMAGE2DPROC,   \
                                                                glTexSubImage2D)          \
          X(PFNGLPIXELSTOREIPROC, glPixelStorei) X(                                       \
              PFNGLDELETETEXTURESPROC,                                                    \
              glDeleteTextures) X(PFNGLCREATESHADERPROC,                                  \
                                  glCreateShader) X(PFNGLSHADERSOURCEPROC,                \
                                                    glShaderSource)                       \
              X(PFNGLCOMPILESHADERPROC, glCompileShader) X(                               \
                  PFNGLGETSHADERIVPROC,                                                   \
                  glGetShaderiv) X(PFNGLGETSHADERINFOLOGPROC,                             \
                                   glGetShaderInfoLog) X(PFNGLDELETESHADERPROC,           \
                                                         glDeleteShader)                  \
                  X(PFNGLCREATEPROGRAMPROC, glCreateProgram) X(                           \
                      PFNGLATTACHSHADERPROC,                                              \
                      glAttachShader) X(PFNGLLINKPROGRAMPROC,                             \
                                        glLinkProgram) X(PFNGLGETPROGRAMIVPROC,           \
                                                         glGetProgramiv)                  \
                      X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) X(               \
                          PFNGLUSEPROGRAMPROC,                                            \
                          glUseProgram) X(PFNGLDELETEPROGRAMPROC,                         \
                                          glDeleteProgram) X(PFNGLGETUNIFORMLOCATIONPROC, \
                                                             glGetUniformLocation)        \
                          X(PFNGLUNIFORM1IPROC, glUniform1i) X(                           \
                              PFNGLUNIFORM1FPROC,                                         \
                              glUniform1f) X(PFNGLUNIFORM2FPROC,                          \
                                             glUniform2f) X(PFNGLUNIFORM4FPROC,           \
                                                            glUniform4f)                  \
                              X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays) X(           \
                                  PFNGLBINDVERTEXARRAYPROC,                               \
                                  glBindVertexArray) X(PFNGLDELETEVERTEXARRAYSPROC,       \
                                                       glDeleteVertexArrays)              \
                                  X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) X(       \
                                      PFNGLBINDFRAMEBUFFERPROC,                           \
                                      glBindFramebuffer) X(PFNGLFRAMEBUFFERTEXTURE2DPROC, \
                                                           glFramebufferTexture2D)        \
                                      X(PFNGLCHECKFRAMEBUFFERSTATUSPROC,                  \
                                        glCheckFramebufferStatus)                         \
                                          X(PFNGLDELETEFRAMEBUFFERSPROC,                  \
                                            glDeleteFramebuffers)                         \
                                              X(PFNGLREADPIXELSPROC,                      \
                                                glReadPixels) X(PFNGLGENQUERIESPROC,      \
                                                                glGenQueries)             \
                                                  X(PFNGLBEGINQUERYPROC,                  \
                                                    glBeginQuery) X(PFNGLENDQUERYPROC,    \
                                                                    glEndQuery)           \
                                                      X(PFNGLGETQUERYOBJECTUI64VPROC,     \
                                                        glGetQueryObjectui64v)            \
                                                          X(PFNGLDELETEQUERIESPROC,       \
                                                            glDeleteQueries)

#define DECLARE_GL(type, name) static type name;
GL_FUNCS(DECLARE_GL)

static const char *VERTEX_SRC =
    "#version 330 core\n"
    "void main() {\n"
    "  vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);\n"
    "  gl_Position = vec4(p, 0, 1);\n"
    "}\n";

/* pass 0, the glyph stamp: p = framebuffer pixel (y down) + scroll; each layer
 * finds its cell, its glyph, the atlas bit; the fine layer covers the world
 * layer where it has ink */
static const char *GLYPH_SRC =
    "#version 330 core\n"
    "uniform sampler2D uWorld, uFine, uAtlasWorld, uAtlasFine;\n"
    "uniform vec2 uCell, uGridWorld, uGridFine, uScroll, uFb;\n"
    "uniform vec4 uViewport;\n"
    "uniform float uGlyphs;\n"
    "out vec4 outColour;\n"
    "vec3 layer(sampler2D state, sampler2D atlas, vec2 grid, vec2 cell, vec2 "
    "p, out float hit) {\n"
    "  vec2 c = floor(p / cell);\n"
    "  vec2 q = (p - c * cell) / cell;\n"
    "  vec4 s = texture(state, (c + 0.5) / grid);\n"
    "  float g = floor(s.r * 255.0 + 0.5);\n"
    "  float ink = texture(atlas, vec2((g + q.x) / uGlyphs, q.y)).r;\n"
    "  hit = step(0.5, g) * step(0.5, ink);\n"
    "  return s.gba * hit;\n"
    "}\n"
    "void main() {\n"
    "  vec2 p = vec2((gl_FragCoord.x - uViewport.x) * uFb.x / uViewport.z,\n"
    "                (uViewport.y + uViewport.w - gl_FragCoord.y) * uFb.y / "
    "uViewport.w) + uScroll;\n"
    "  float hitWorld, hitFine;\n"
    "  vec3 world = layer(uWorld, uAtlasWorld, uGridWorld, uCell, p, "
    "hitWorld);\n"
    "  vec3 fine = layer(uFine, uAtlasFine, uGridFine, uCell * 0.5, p, "
    "hitFine);\n"
    "  outColour = vec4(mix(world, fine, hitFine), 1.0);\n"
    "}\n";

typedef struct {
  GLuint program;
  GLint u_scroll, u_viewport;
} Pass;
typedef struct {
  float x, y, w, h;
} Viewport;

/* one GL context per process, so the renderer state is a single hidden instance
 * behind this API */
static struct {
  GlrConfig cfg;
  int32_t win_w, win_h, cell_w, cell_h;
  GLuint tex[TEXTURE_COUNT + 1], vao, fbo, query[QUERY_FRAMES];
  int32_t query_index;
  bool query_ready[QUERY_FRAMES];
  float gpu_ms;
  Pass glyph_pass; /* ponytail: one pass; becomes an array with the second pass
                    */
  char renderer[128];
} R;

static bool load_functions(GlrProcLoader load);
static bool read_header(FILE *f, Atlas *a);
static void texture_setup(GLuint tex, int32_t unit);
static void atlas_upload(GLuint tex, int32_t unit, const Atlas *a);
static bool pass_init(Pass *p, const char *frag_src);
static GLuint compile(GLenum type, const char *src);
static void glyph_pass_set_constants(const Pass *p);
static bool fbo_init(void);
static Viewport letterbox(void);
static void timer_begin(void);
static void timer_end(void);
static void upload_grid(int32_t unit, const Grid *g);

bool atlas_init(Atlas *a, int32_t cw, int32_t ch) {
  a->cw = cw;
  a->ch = ch;
  a->bits = calloc((size_t)GLYPH_COUNT * (size_t)cw * (size_t)ch, 1);
  if (!a->bits) {
    fprintf(stderr, "atlas: cannot allocate %dx%d\n", cw, ch);
  }
  return a->bits != NULL;
}

bool atlas_load(Atlas *a, const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) {
    fprintf(stderr, "atlas: missing %s (run: make atlas)\n", path);
    return false;
  }
  bool ok = read_header(f, a) && atlas_init(a, a->cw, a->ch);
  if (ok) {
    size_t n = (size_t)GLYPH_COUNT * (size_t)a->cw * (size_t)a->ch;
    ok = fread(a->bits, 1, n, f) == n;
  }
  fclose(f);
  if (!ok) {
    fprintf(stderr, "atlas: bad file %s\n", path);
  }
  return ok;
}

void atlas_path(int32_t cw, int32_t ch, char *out_path, size_t n) {
  snprintf(out_path, n, "assets/atlas_%dx%d.raw", cw, ch);
}

void atlas_free(Atlas *a) {
  free(a->bits);
  a->bits = NULL;
}

bool glr_init(GlrProcLoader load, GlrConfig config, AtlasPair atlases) {
  memset(&R, 0, sizeof R);
  R.cfg = config;
  R.win_w = config.fb_w;
  R.win_h = config.fb_h;
  R.cell_w = atlases.world->cw;
  R.cell_h = atlases.world->ch;
  if (!load_functions(load)) {
    return false;
  }
  snprintf(R.renderer, sizeof R.renderer, "%s | GL %s",
           (const char *)glGetString(GL_RENDERER),
           (const char *)glGetString(GL_VERSION));
  glGenVertexArrays(1, &R.vao);
  glBindVertexArray(R.vao);
  glGenTextures(TEXTURE_COUNT, R.tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  texture_setup(R.tex[TEX_WORLD], TEX_WORLD);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, config.cols, config.rows, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, NULL);
  texture_setup(R.tex[TEX_FINE], TEX_FINE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, config.fine_cols, config.fine_rows,
               0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  atlas_upload(R.tex[TEX_ATLAS_WORLD], TEX_ATLAS_WORLD, atlases.world);
  atlas_upload(R.tex[TEX_ATLAS_FINE], TEX_ATLAS_FINE, atlases.fine);
  if (!pass_init(&R.glyph_pass, GLYPH_SRC)) {
    return false;
  }
  glyph_pass_set_constants(&R.glyph_pass);
  glGenQueries(QUERY_FRAMES, R.query);
  if (config.offscreen && !fbo_init()) {
    return false;
  }
  glClearColor(0, 0, 0, 1);
  if (glGetError() != GL_NO_ERROR) {
    fprintf(stderr, "GL: error during renderer init\n");
    return false;
  }
  return true;
}

void glr_set_window(int32_t win_w, int32_t win_h) {
  R.win_w = win_w;
  R.win_h = win_h;
}

void glr_draw(const Grid *world, const Grid *fine, Vec2 scroll_cells) {
  timer_begin();
  upload_grid(TEX_WORLD, world);
  upload_grid(TEX_FINE, fine);
  glBindFramebuffer(GL_FRAMEBUFFER, R.cfg.offscreen ? R.fbo : 0);
  glViewport(0, 0, R.cfg.offscreen ? R.cfg.fb_w : R.win_w,
             R.cfg.offscreen ? R.cfg.fb_h : R.win_h);
  glClear(GL_COLOR_BUFFER_BIT);
  Viewport v = letterbox();
  glViewport((GLint)v.x, (GLint)v.y, (GLsizei)v.w, (GLsizei)v.h);
  glUseProgram(R.glyph_pass.program);
  glUniform2f(R.glyph_pass.u_scroll, scroll_cells.x * (float)R.cell_w,
              scroll_cells.y * (float)R.cell_h);
  glUniform4f(R.glyph_pass.u_viewport, v.x, v.y, v.w, v.h);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  timer_end();
}

bool glr_read_ppm(const char *path) {
  if (!R.cfg.offscreen) {
    fprintf(stderr, "glr: stills need the offscreen renderer\n");
    return false;
  }
  int32_t w = R.cfg.fb_w, h = R.cfg.fb_h;
  uint8_t *px = malloc((size_t)w * (size_t)h * RGB_BYTES);
  FILE *f = fopen(path, "wb");
  bool ok = px && f;
  if (!ok) {
    fprintf(stderr, "glr: cannot write %s\n", path);
  } else {
    glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px);
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int32_t y = h - 1; y >= 0 && ok; y--) { /* GL rows are bottom-up */
      ok = fwrite(px + (size_t)y * (size_t)w * RGB_BYTES, RGB_BYTES, (size_t)w,
                  f) == (size_t)w;
    }
  }
  if (f) {
    ok = fclose(f) == 0 && ok;
  }
  free(px);
  return ok;
}

const char *glr_renderer(void) { return R.renderer; }

float glr_gpu_ms(void) { return R.gpu_ms; }

void glr_shutdown(void) {
  glFinish();
  glDeleteQueries(QUERY_FRAMES, R.query);
  glDeleteProgram(R.glyph_pass.program);
  if (R.fbo) {
    glDeleteFramebuffers(1, &R.fbo);
  }
  glDeleteTextures(TEXTURE_COUNT + 1, R.tex);
  glDeleteVertexArrays(1, &R.vao);
}

static bool load_functions(GlrProcLoader load) {
#define LOAD_GL(type, name)                                                    \
  name = (type)load(#name);                                                    \
  if (!name) {                                                                 \
    fprintf(stderr, "GL: missing function %s\n", #name);                       \
    return false;                                                              \
  }
  GL_FUNCS(LOAD_GL)
  return true;
}

static bool read_header(FILE *f, Atlas *a) {
  char magic[4];
  uint32_t header[ATLAS_HEADER_WORDS];
  bool ok = fread(magic, 1, sizeof magic, f) == sizeof magic &&
            memcmp(magic, ATLAS_MAGIC, sizeof magic) == 0;
  ok = ok && fread(header, sizeof header[0], ATLAS_HEADER_WORDS, f) ==
                 ATLAS_HEADER_WORDS;
  ok = ok && header[2] == GLYPH_COUNT && header[0] > 0 && header[1] > 0;
  if (ok) {
    a->cw = (int32_t)header[0];
    a->ch = (int32_t)header[1];
  }
  return ok;
}

static void texture_setup(GLuint tex, int32_t unit) {
  glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

/* the file is glyph-major (glyph, row, col); the texture is one strip,
 * row-major: repack once */
static void atlas_upload(GLuint tex, int32_t unit, const Atlas *a) {
  int32_t strip_w = a->cw * GLYPH_COUNT;
  uint8_t *strip = malloc((size_t)strip_w * (size_t)a->ch);
  if (!strip) {
    fprintf(stderr, "GL: cannot allocate the atlas strip\n");
    return;
  }
  for (int32_t g = 0; g < GLYPH_COUNT; g++) {
    for (int32_t y = 0; y < a->ch; y++) {
      memcpy(strip + y * strip_w + g * a->cw,
             a->bits + ((size_t)g * (size_t)a->ch + (size_t)y) * (size_t)a->cw,
             (size_t)a->cw);
    }
  }
  texture_setup(tex, unit);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, strip_w, a->ch, 0, GL_RED,
               GL_UNSIGNED_BYTE, strip);
  free(strip);
}

static bool pass_init(Pass *p, const char *frag_src) {
  GLuint vs = compile(GL_VERTEX_SHADER, VERTEX_SRC),
         fs = compile(GL_FRAGMENT_SHADER, frag_src);
  if (!vs || !fs) {
    return false;
  }
  p->program = glCreateProgram();
  glAttachShader(p->program, vs);
  glAttachShader(p->program, fs);
  glLinkProgram(p->program);
  glDeleteShader(vs);
  glDeleteShader(fs);
  GLint linked;
  glGetProgramiv(p->program, GL_LINK_STATUS, &linked);
  if (!linked) {
    char log[SHADER_LOG_CHARS];
    glGetProgramInfoLog(p->program, sizeof log, NULL, log);
    fprintf(stderr, "GL link: %s\n", log);
    return false;
  }
  glUseProgram(p->program);
  p->u_scroll = glGetUniformLocation(p->program, "uScroll");
  p->u_viewport = glGetUniformLocation(p->program, "uViewport");
  return true;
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

static void glyph_pass_set_constants(const Pass *p) {
  GLuint prog = p->program;
  glUniform1i(glGetUniformLocation(prog, "uWorld"), TEX_WORLD);
  glUniform1i(glGetUniformLocation(prog, "uFine"), TEX_FINE);
  glUniform1i(glGetUniformLocation(prog, "uAtlasWorld"), TEX_ATLAS_WORLD);
  glUniform1i(glGetUniformLocation(prog, "uAtlasFine"), TEX_ATLAS_FINE);
  glUniform2f(glGetUniformLocation(prog, "uCell"), (float)R.cell_w,
              (float)R.cell_h);
  glUniform2f(glGetUniformLocation(prog, "uGridWorld"), (float)R.cfg.cols,
              (float)R.cfg.rows);
  glUniform2f(glGetUniformLocation(prog, "uGridFine"), (float)R.cfg.fine_cols,
              (float)R.cfg.fine_rows);
  glUniform2f(glGetUniformLocation(prog, "uFb"), (float)R.cfg.fb_w,
              (float)R.cfg.fb_h);
  glUniform1f(glGetUniformLocation(prog, "uGlyphs"), (float)GLYPH_COUNT);
}

static bool fbo_init(void) {
  glGenFramebuffers(1, &R.fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, R.fbo);
  glGenTextures(1, &R.tex[TEX_FBO]);
  texture_setup(R.tex[TEX_FBO], TEX_FBO);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, R.cfg.fb_w, R.cfg.fb_h, 0, GL_RGB,
               GL_UNSIGNED_BYTE, NULL);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         R.tex[TEX_FBO], 0);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    fprintf(stderr, "GL: offscreen framebuffer incomplete\n");
    return false;
  }
  return true;
}

static Viewport letterbox(void) {
  if (R.cfg.offscreen) {
    return (Viewport){0, 0, (float)R.cfg.fb_w, (float)R.cfg.fb_h};
  }
  float scale = (float)R.win_w / (float)R.cfg.fb_w;
  if ((float)R.cfg.fb_h * scale > (float)R.win_h) {
    scale = (float)R.win_h / (float)R.cfg.fb_h;
  }
  float w = (float)R.cfg.fb_w * scale, h = (float)R.cfg.fb_h * scale;
  return (Viewport){((float)R.win_w - w) * 0.5f, ((float)R.win_h - h) * 0.5f, w,
                    h};
}

static void timer_begin(void) {
  int32_t q = R.query_index;
  if (R.query_ready[q]) {
    GLuint64 ns;
    glGetQueryObjectui64v(R.query[q], GL_QUERY_RESULT, &ns);
    R.gpu_ms = (float)ns * NS_PER_MS;
  }
  glBeginQuery(GL_TIME_ELAPSED, R.query[q]);
}

static void timer_end(void) {
  glEndQuery(GL_TIME_ELAPSED);
  R.query_ready[R.query_index] = true;
  R.query_index = (R.query_index + 1) % QUERY_FRAMES;
}

static void upload_grid(int32_t unit, const Grid *g) {
  glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
  glBindTexture(GL_TEXTURE_2D, R.tex[unit]);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, g->cols, g->rows, GL_RGBA,
                  GL_UNSIGNED_BYTE, g->cells);
}
