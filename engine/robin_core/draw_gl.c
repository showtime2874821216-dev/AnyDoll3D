/* draw_gl.c: Universal adaptive OpenGL 3.3 Core / OpenGL ES 3.0 / WebGL2 renderer for Robin. */
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw_gl.h"
#include "shaders/robin_gl_shaders.h"

#define ROBIN_MAX_TEX 128
#define ROBIN_MAX_MAT ROBIN_SCENE_MAX_MAT
#define ROBIN_FILTER_RADIUS 1.5f

#if defined(__EMSCRIPTEN__) || defined(__ANDROID__) || defined(__OHOS__)
  #include <GLES3/gl3.h>
  #define ROBIN_GL_ES 1
  #define ROBIN_GL_NEED_LOADER 0
#elif defined(__APPLE__)
  #include <TargetConditionals.h>
  #if TARGET_OS_IPHONE
    #include <OpenGLES/ES3/gl.h>
    #define ROBIN_GL_ES 1
  #else
    #include <OpenGL/gl3.h>
    #define ROBIN_GL_ES 0
  #endif
  #define ROBIN_GL_NEED_LOADER 0
#else
  #define ROBIN_GL_ES 0
  #define ROBIN_GL_NEED_LOADER 1
  #if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #ifndef NOMINMAX
      #define NOMINMAX
    #endif
    #include <windows.h>
    #define ROBIN_GL_API APIENTRY
  #else
    #define ROBIN_GL_API
  #endif
  typedef unsigned int GLenum, GLbitfield, GLuint; typedef unsigned char GLboolean, GLubyte;
  typedef int GLint, GLsizei; typedef float GLfloat; typedef double GLdouble; typedef char GLchar;
  typedef ptrdiff_t GLintptr, GLsizeiptr;
  enum {
      GL_FALSE=0, GL_TRUE=1, GL_NONE=0, GL_NO_ERROR=0, GL_ZERO=0, GL_ONE=1, GL_TRIANGLES=0x0004, GL_LESS=0x0201,
      GL_ONE_MINUS_SRC_ALPHA=0x0303, GL_FRONT=0x0404, GL_BACK=0x0405, GL_CCW=0x0901, GL_CULL_FACE=0x0B44,
      GL_DEPTH_TEST=0x0B71, GL_BLEND=0x0BE2, GL_POLYGON_OFFSET_FILL=0x8037, GL_UNPACK_ALIGNMENT=0x0CF5, GL_MAX_TEXTURE_SIZE=0x0D33,
      GL_TEXTURE_2D=0x0DE1, GL_UNSIGNED_BYTE=0x1401, GL_UNSIGNED_SHORT=0x1403, GL_UNSIGNED_INT=0x1405,
      GL_FLOAT=0x1406, GL_HALF_FLOAT=0x140B, GL_DEPTH_COMPONENT=0x1902, GL_RGB=0x1907, GL_RGBA=0x1908,
      GL_VENDOR=0x1F00, GL_RENDERER=0x1F01, GL_EXTENSIONS=0x1F03, GL_NEAREST=0x2600, GL_LINEAR=0x2601,
      GL_LINEAR_MIPMAP_LINEAR=0x2703, GL_TEXTURE_MAG_FILTER=0x2800, GL_TEXTURE_MIN_FILTER=0x2801,
      GL_TEXTURE_WRAP_S=0x2802, GL_TEXTURE_WRAP_T=0x2803, GL_REPEAT=0x2901, GL_RGBA8=0x8058,
      GL_CLAMP_TO_EDGE=0x812F, GL_TEXTURE_MAX_LEVEL=0x813D, GL_DEPTH_COMPONENT16=0x81A5, GL_DEPTH_COMPONENT24=0x81A6,
      GL_NUM_EXTENSIONS=0x821D, GL_TEXTURE0=0x84C0, GL_RGBA16F=0x881A, GL_TEXTURE_COMPARE_MODE=0x884C,
      GL_ARRAY_BUFFER=0x8892, GL_ELEMENT_ARRAY_BUFFER=0x8893, GL_STREAM_DRAW=0x88E0, GL_STATIC_DRAW=0x88E4,
      GL_DYNAMIC_DRAW=0x88E8, GL_UNIFORM_BUFFER=0x8A11, GL_FRAGMENT_SHADER=0x8B30, GL_VERTEX_SHADER=0x8B31,
      GL_COMPILE_STATUS=0x8B81, GL_LINK_STATUS=0x8B82, GL_R11F_G11F_B10F=0x8C3A,
      GL_UNSIGNED_INT_10F_11F_11F_REV=0x8C3B, GL_SRGB8_ALPHA8=0x8C43, GL_READ_FRAMEBUFFER=0x8CA8,
      GL_DRAW_FRAMEBUFFER=0x8CA9, GL_FRAMEBUFFER_COMPLETE=0x8CD5, GL_COLOR_ATTACHMENT0=0x8CE0,
      GL_DEPTH_ATTACHMENT=0x8D00, GL_FRAMEBUFFER=0x8D40, GL_RENDERBUFFER=0x8D41, GL_MAX_SAMPLES=0x8D57,
      GL_DEPTH_BUFFER_BIT=0x0100, GL_COLOR_BUFFER_BIT=0x4000
  };
  #define GL_INVALID_INDEX 0xFFFFFFFFu
  #define ROBIN_GL_PROCS(X) \
      X(void,Enable,(GLenum)) X(void,Disable,(GLenum)) X(void,Clear,(GLbitfield)) X(void,ClearColor,(GLfloat,GLfloat,GLfloat,GLfloat)) \
      X(void,ClearDepth,(GLdouble)) X(void,Viewport,(GLint,GLint,GLsizei,GLsizei)) X(void,DepthFunc,(GLenum)) X(void,DepthMask,(GLboolean)) \
      X(void,FrontFace,(GLenum)) X(void,CullFace,(GLenum)) X(void,BlendFunc,(GLenum,GLenum)) X(void,ColorMask,(GLboolean,GLboolean,GLboolean,GLboolean)) \
      X(void,PixelStorei,(GLenum,GLint)) X(void,GetIntegerv,(GLenum,GLint*)) X(void,GetFloatv,(GLenum,GLfloat*)) X(GLenum,GetError,(void)) \
      X(const GLubyte*,GetString,(GLenum)) X(const GLubyte*,GetStringi,(GLenum,GLuint)) X(void,GenBuffers,(GLsizei,GLuint*)) \
      X(void,DeleteBuffers,(GLsizei,const GLuint*)) X(void,BindBuffer,(GLenum,GLuint)) X(void,BufferData,(GLenum,GLsizeiptr,const void*,GLenum)) \
      X(void,BufferSubData,(GLenum,GLintptr,GLsizeiptr,const void*)) X(void,BindBufferBase,(GLenum,GLuint,GLuint)) \
      X(void,GenVertexArrays,(GLsizei,GLuint*)) X(void,DeleteVertexArrays,(GLsizei,const GLuint*)) X(void,BindVertexArray,(GLuint)) \
      X(void,EnableVertexAttribArray,(GLuint)) X(void,VertexAttribPointer,(GLuint,GLint,GLenum,GLboolean,GLsizei,const void*)) \
      X(void,GenTextures,(GLsizei,GLuint*)) X(void,DeleteTextures,(GLsizei,const GLuint*)) X(void,ActiveTexture,(GLenum)) \
      X(void,BindTexture,(GLenum,GLuint)) X(void,TexImage2D,(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*)) \
      X(void,TexParameteri,(GLenum,GLenum,GLint)) X(void,TexParameterf,(GLenum,GLenum,GLfloat)) X(void,GenerateMipmap,(GLenum)) \
      X(void,GenSamplers,(GLsizei,GLuint*)) X(void,DeleteSamplers,(GLsizei,const GLuint*)) X(void,BindSampler,(GLuint,GLuint)) \
      X(void,SamplerParameteri,(GLuint,GLenum,GLint)) X(void,SamplerParameterf,(GLuint,GLenum,GLfloat)) \
      X(void,GenFramebuffers,(GLsizei,GLuint*)) X(void,DeleteFramebuffers,(GLsizei,const GLuint*)) X(void,BindFramebuffer,(GLenum,GLuint)) \
      X(void,FramebufferTexture2D,(GLenum,GLenum,GLenum,GLuint,GLint)) X(void,FramebufferRenderbuffer,(GLenum,GLenum,GLenum,GLuint)) \
      X(GLenum,CheckFramebufferStatus,(GLenum)) X(void,DrawBuffers,(GLsizei,const GLenum*)) X(void,ReadBuffer,(GLenum)) \
      X(void,BlitFramebuffer,(GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLbitfield,GLenum)) \
      X(void,GenRenderbuffers,(GLsizei,GLuint*)) X(void,DeleteRenderbuffers,(GLsizei,const GLuint*)) X(void,BindRenderbuffer,(GLenum,GLuint)) \
      X(void,RenderbufferStorage,(GLenum,GLenum,GLsizei,GLsizei)) X(void,RenderbufferStorageMultisample,(GLenum,GLsizei,GLenum,GLsizei,GLsizei)) \
      X(GLuint,CreateShader,(GLenum)) X(void,DeleteShader,(GLuint)) X(void,ShaderSource,(GLuint,GLsizei,const GLchar*const*,const GLint*)) \
      X(void,CompileShader,(GLuint)) X(void,GetShaderiv,(GLuint,GLenum,GLint*)) X(void,GetShaderInfoLog,(GLuint,GLsizei,GLsizei*,GLchar*)) \
      X(GLuint,CreateProgram,(void)) X(void,DeleteProgram,(GLuint)) X(void,AttachShader,(GLuint,GLuint)) X(void,LinkProgram,(GLuint)) \
      X(void,GetProgramiv,(GLuint,GLenum,GLint*)) X(void,GetProgramInfoLog,(GLuint,GLsizei,GLsizei*,GLchar*)) X(void,UseProgram,(GLuint)) \
      X(GLint,GetUniformLocation,(GLuint,const GLchar*)) X(GLuint,GetUniformBlockIndex,(GLuint,const GLchar*)) \
      X(void,UniformBlockBinding,(GLuint,GLuint,GLuint)) X(void,Uniform1i,(GLint,GLint)) X(void,Uniform4f,(GLint,GLfloat,GLfloat,GLfloat,GLfloat)) \
      X(void,DrawElements,(GLenum,GLsizei,GLenum,const void*)) X(void,DrawArrays,(GLenum,GLint,GLsizei)) X(void,PolygonOffset,(GLfloat,GLfloat))
  #define X_DECL(r, n, a) static r (ROBIN_GL_API *gl##n) a;
  ROBIN_GL_PROCS(X_DECL)
  #undef X_DECL
  static int gl_load_procs(RobinGlGetProc loader)
  {
      if (!loader) return -1;
      int ok = 1;
  #if defined(_WIN32)
      static HMODULE gl32 = NULL; if (!gl32) gl32 = LoadLibraryA("opengl32.dll");
    #define _WIN32_GL_FB(nm, p) if (!(p) || (uintptr_t)(p) <= 3 || (p) == (void *)(intptr_t)-1) { \
        FARPROC fp_ = gl32 ? GetProcAddress(gl32, nm) : NULL; (p) = NULL; if (fp_) memcpy(&(p), &fp_, sizeof(p)); }
  #else
    #define _WIN32_GL_FB(nm, p)
  #endif
  #define X_LOAD(r, n, a) do { void *p_ = loader("gl" #n); _WIN32_GL_FB("gl" #n, p_) memcpy(&gl##n, &p_, sizeof(gl##n)); if (!p_) ok = 0; } while (0);
      ROBIN_GL_PROCS(X_LOAD)
  #undef _WIN32_GL_FB
  #undef X_LOAD
      return ok ? 0 : -1;
  }
#endif

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
  #define GL_TEXTURE_MAX_ANISOTROPY_EXT     0x84FE
  #define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
#ifndef GL_R11F_G11F_B10F
  #define GL_R11F_G11F_B10F                 0x8C3A
  #define GL_UNSIGNED_INT_10F_11F_11F_REV   0x8C3B
#endif
#if ROBIN_GL_ES
  #define CLEAR_DEPTH_1() glClearDepthf(1.0f)
#else
  #define CLEAR_DEPTH_1() glClearDepth(1.0)
#endif

#include "robin_bare_feet.h"
#include "robin_std_feet.h"
#include "robin_v2_body.h"
#include "robin_v2_native_keep.h"
#include "robin_v2_outfit_keep.h"

enum {
    P_SHADOW, P_FLOOR, P_BODY, P_FACE, P_EYE, P_OUTLINE, P_RESOLVE,
    P_FEET, P_FEET_SHADOW, P_FEET_OUTLINE, P_NORM, P_BARE_BODY, P_STOCKING, P_LIQ_DROP, P_COUNT
};

typedef struct StockSubdiv {
    uint32_t n_verts, n_indices;
    uint32_t *src_a, *src_b;
    uint8_t *is_bdy;
    float *dyn_cpu, *rest_cpu;
    uint32_t *idx_cpu;
    GLuint vao, vb_dyn, vb_rest, ib;
    int dyn_dirty;
} StockSubdiv;

struct DrawGL {
    GeomScene sc; RobinGpuCaps caps; RobinGpuProfile profile;
    int w, h, rw, rh, n_tex, has_vb, shadow_valid, feet_vb_valid, body_vb_valid;
    int last_body_mode;
    float bg_rgba[4], render_scale, sharpen;
    int show_floor, want_alpha_rt, shoes_hidden, clothes_hidden, outer_hidden, skirt_hidden, inner_bare;
    int stocking_enabled, stocking_style, stocking_tear_count;
    float stocking_rgb[3], stocking_denier, stocking_l, stocking_r;
    float stocking_tear_pos[12 * 4], stocking_tear_cfg[12 * 4], stocking_tear_nrm[12 * 4];
    float stocking_stiffness, stocking_toughness, stocking_run_tendency, stocking_tension, stocking_adhesion;
    int   stocking_pull_wrinkles, stocking_wet_active;
    float stocking_pull_anchor[4], stocking_pull_disp[4], stocking_pull_nrm[4];
    float stocking_liquid_rgba[4];
    int   air_count;
    float air_pts[96 * 8];
    float last_arm[16];
    int   last_arm_valid, last_draw_body, last_draw_feet, last_omit_bare_feet;
    float outer_peel, skirt_peel;
    int peel_dirty;
    uint32_t *ib_full_cpu, *sh_full_cpu, *ib_peel_cpu, *sh_peel_cpu;
    uint32_t n_full_tris, n_sh_alloc;
    uint8_t *tri_garment;
    float *tri_cy;
    GLuint vao_peel[2], ib_peel, ib_shell_peel;
    GLuint vb_rest, vb_body_rest, vb_feet_rest, tex_knit, tex_wet, vao_air, vb_air;
    GLuint vao_stock_body, vao_stock_body_lower, vao_stock_body_no_feet, vao_stock_body_lower_no_feet;
    GLuint vao_stock_body_std, vao_stock_body_lower_std;
    GLuint vb_body_stock_std, vb_body_stock_std_rest, ib_body_stock_std, ib_body_stock_lower_std;
    uint32_t n_body_stock_std_idx, n_body_stock_lower_std_idx;
    float *body_stock_dyn_cpu;
    BareFeetMesh body_stock_dome;
    GLuint vao_stock_feet_std, vb_feet_std, vb_feet_std_rest, ib_feet_std;
    BareFeetMesh feet_std;
    StockSubdiv st_native_shoes, st_native_bare, st_shoe_feet_body;
    float last_light[3], *dyn_cpu;
    uint32_t n_verts, n_shell_idx;
    GLuint vao[3], vao_bare[2], vao_nude[2], vb_static, vb_dyn;
    GLuint vao_no_outer[2], vao_no_outer_bare[2], vao_no_skirt[2], vao_no_skirt_bare[2];
    GLuint vao_inner_bare[2];
    GLuint ib, ib_shell, ib_bare, ib_shell_bare, ib_nude, ib_shell_nude;
    GLuint ib_no_outer, ib_shell_no_outer, ib_no_outer_bare, ib_shell_no_outer_bare;
    GLuint ib_no_skirt, ib_shell_no_skirt, ib_no_skirt_bare, ib_shell_no_skirt_bare;
    GLuint ib_inner_bare, ib_shell_inner_bare;
    GLuint ubo_frame, ubo_fluid, ubo_mats[ROBIN_MAX_MAT];
    BareFeetMesh feet;
    GLuint vao_feet, vb_feet, ib_feet;
    BareBodyMesh body;
    RobinSoftBodyState soft_body;
    GLuint vao_body, vb_body, ib_body, vao_body_lower, ib_body_lower;
    GLuint vao_body_no_feet, ib_body_no_feet, vao_body_lower_no_feet, ib_body_lower_no_feet;
    uint32_t n_body_lower_idx, n_body_no_feet_idx, n_body_lower_no_feet_idx;
    GLuint tex[ROBIN_MAX_TEX], tex_white, tex_neutral, samp_lin, samp_lin_nomip, samp_nearest, samp_shadow, samp_resolve, prog[P_COUNT];
    uint8_t tex_external[ROBIN_MAX_TEX], tex_has_mip[ROBIN_MAX_TEX];
    uint8_t mat_hidden[ROBIN_MAX_MAT];
    GLint loc_taps_body, loc_taps_outline, loc_outline_is_face, loc_resolve, loc_resolve_so, loc_resolve_norm, loc_resolve_pfx;
    GLint loc_taps_feet, loc_taps_feet_outline, loc_taps_bare_body;
    GLint loc_body_wet, loc_body_liq, loc_body_wcfg;
    GLint loc_face_wet, loc_face_liq, loc_face_wcfg;
    GLint loc_bbody_wet, loc_bbody_liq, loc_bbody_wcfg;
    GLint loc_feet_wet, loc_feet_liq, loc_feet_wcfg;
    GLint loc_drop_liq;
    GLint loc_stocking_cfg, loc_stocking_col, loc_stocking_knit, loc_stocking_wet, loc_liquid_col, loc_wet_cfg;
    GLint loc_tear_count, loc_tear_pos[12], loc_tear_cfg[12], loc_tear_nrm[12];
    GLint loc_pull_anchor, loc_pull_disp, loc_pull_nrm, loc_phys_cfg;
    float light_azim, light_elev, light_temp, bloom, dof;
    int   custom_light;
    GLuint shadow_fbo, shadow_tex, msaa_fbo, msaa_color_rb, msaa_depth_rb, resolve_fbo, resolve_tex, resolve_depth_rb;
    GLuint norm_fbo, norm_tex, norm_depth_rb;
    int norm_w, norm_h;
};

static void set_err(char *err, size_t n, const char *fmt, ...)
{
    if (!err || !n) return;
    va_list ap; va_start(ap, fmt); vsnprintf(err, n, fmt, ap); va_end(ap);
}

static int has_gl_ext(const char *ext)
{
    GLint n = 0; glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; i++) {
        const char *e = (const char *)glGetStringi(GL_EXTENSIONS, (GLuint)i);
        if (e && !strcmp(e, ext)) return 1;
    }
    return 0;
}

static void probe_gpu_caps(RobinGpuCaps *c)
{
    memset(c, 0, sizeof *c);
    const char *v = NULL, *r = NULL;
#ifdef __EMSCRIPTEN__
    while (glGetError() != GL_NO_ERROR) {}
    v = (const char *)glGetString(0x9245); /* GL_UNMASKED_VENDOR_WEBGL */
    r = (const char *)glGetString(0x9246); /* GL_UNMASKED_RENDERER_WEBGL */
    while (glGetError() != GL_NO_ERROR) {}
#endif
    if (!v || !v[0]) v = (const char *)glGetString(GL_VENDOR);
    if (!r || !r[0]) r = (const char *)glGetString(GL_RENDERER);
    if (v) snprintf(c->vendor, sizeof c->vendor, "%s", v);
    if (r) snprintf(c->renderer, sizeof c->renderer, "%s", r);
    GLint ms = 0, mt = 2048; glGetIntegerv(GL_MAX_SAMPLES, &ms); glGetIntegerv(GL_MAX_TEXTURE_SIZE, &mt);
    c->max_samples = (int)ms; c->max_tex_size = (int)mt;
#if ROBIN_GL_ES
    int cbf = has_gl_ext("GL_EXT_color_buffer_float") || has_gl_ext("EXT_color_buffer_float");
    c->has_r11f_rt = cbf;
    c->has_rgba16f_rt = cbf || has_gl_ext("GL_EXT_color_buffer_half_float") || has_gl_ext("EXT_color_buffer_half_float");
#else
    c->has_r11f_rt = c->has_rgba16f_rt = 1;
#endif
    c->has_aniso = has_gl_ext("GL_EXT_texture_filter_anisotropic") || has_gl_ext("EXT_texture_filter_anisotropic") ||
                   has_gl_ext("GL_ARB_texture_filter_anisotropic");
    c->max_aniso = 1.0f;
    if (c->has_aniso) { GLfloat ma = 1.0f; glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &ma); c->max_aniso = ma >= 1.0f ? (float)ma : 1.0f; }
    robin_gpu_classify(c);
}

static GLuint compile_sh(GLenum type, const char *const *parts, int n, const char *lbl, char *err, size_t el)
{
    GLuint sh = glCreateShader(type);
    if (!sh) { set_err(err, el, "glCreateShader %s", lbl); return 0; }
    glShaderSource(sh, n, parts, NULL); glCompileShader(sh);
    GLint ok = 0; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512]; GLsizei len = 0; glGetShaderInfoLog(sh, (GLsizei)sizeof log, &len, log);
        log[sizeof log - 1] = '\0'; set_err(err, el, "shader %s: %s", lbl, log); glDeleteShader(sh); return 0;
    }
    return sh;
}

static GLuint link_prog(GLuint vs, GLuint fs, const char *lbl, char *err, size_t el)
{
    static const char *const SAMP[11] = { "t_main","t_light","t_other","t_other2","t_mc0","t_mc1","t_mc2","t_mc3","t_mc4","t_shadow","t_color" };
    GLuint p = glCreateProgram();
    if (!p) { set_err(err, el, "glCreateProgram %s", lbl); return 0; }
    glAttachShader(p, vs); glAttachShader(p, fs); glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512]; GLsizei len = 0; glGetProgramInfoLog(p, (GLsizei)sizeof log, &len, log);
        log[sizeof log - 1] = '\0'; set_err(err, el, "program %s: %s", lbl, log); glDeleteProgram(p); return 0;
    }
    GLuint bi = glGetUniformBlockIndex(p, "Frame"); if (bi != GL_INVALID_INDEX) glUniformBlockBinding(p, bi, 0);
    bi = glGetUniformBlockIndex(p, "Mat");          if (bi != GL_INVALID_INDEX) glUniformBlockBinding(p, bi, 1);
    bi = glGetUniformBlockIndex(p, "FluidDrops");   if (bi != GL_INVALID_INDEX) glUniformBlockBinding(p, bi, 2);
    glUseProgram(p);
    for (int i = 0; i < 11; i++) { GLint l = glGetUniformLocation(p, SAMP[i]); if (l >= 0) glUniform1i(l, i == 10 ? 0 : i); }
    glUseProgram(0);
    return p;
}

static int create_programs(DrawGL *d, char *err, size_t el)
{
#if ROBIN_GL_ES
    const char *h = ROBIN_GL_HDR_ES3;
#else
    const char *h = ROBIN_GL_HDR_GL33;
#endif
    static const char *const VS_FEET =
        "layout(location=0) in vec3 a_pos;\n"
        "layout(location=1) in vec3 a_nrm;\n"
        "layout(location=3) in vec2 a_uv;\n"
        "layout(location=4) in float a_blush;\n"
        "out vec3 v_wpos, v_wn, v_rest, v_rn; out vec4 v_wt, v_uv, v_misc, v_misc2, v_etint;\n"
        "void main() {\n"
        "    vec3 wp = (g_arm * vec4(a_pos, 1.0)).xyz;\n"
        "    v_wpos = wp; v_wn = mat3(g_arm) * a_nrm; v_rest = a_pos; v_rn = a_nrm;\n"
        "    vec3 n0 = normalize(v_wn);\n"
        "    vec3 t0 = abs(n0.y) < 0.99 ? normalize(cross(vec3(0.0, 1.0, 0.0), n0)) : normalize(cross(vec3(1.0, 0.0, 0.0), n0));\n"
        "    v_wt = vec4(t0, 1.0);\n"
        "    v_uv = vec4(a_uv, a_blush, 0.0);\n"
        "    v_misc = vec4(0.0); v_misc2 = vec4(0.0); v_etint = vec4(1.0);\n"
        "    gl_Position = g_proj * (g_view * vec4(wp, 1.0));\n"
        "}\n";
    static const char *const VS_FEET_SHADOW =
        "layout(location=0) in vec3 a_pos;\n"
        "void main() {\n"
        "    vec3 s = (g_shadow * vec4((g_arm * vec4(a_pos, 1.0)).xyz, 1.0)).xyz;\n"
        "    gl_Position = vec4(s * 2.0 - 1.0, 1.0);\n"
        "}\n";
    static const char *const VS_FEET_SHELL =
        "layout(location=0) in vec3 a_pos;\n"
        "layout(location=1) in vec3 a_nrm;\n"
        "layout(location=2) in vec3 a_sdir;\n"
        "layout(location=3) in vec2 a_uv;\n"
        "layout(location=4) in float a_blush;\n"
        "layout(location=5) in float a_ow;\n"
        "out vec3 v_wpos, v_wn, v_rest, v_rn; out vec4 v_wt, v_uv, v_misc, v_misc2, v_etint;\n"
        "vec3 safe_norm(vec3 v) { float l = length(v); return l > 0.0 ? v / l : vec3(0.0); }\n"
        "float sat(float x) { return clamp(x, 0.0, 1.0); }\n"
        "void main() {\n"
        "    mat3 arm3 = mat3(g_arm);\n"
        "    vec3 P = (g_arm * vec4(a_pos, 1.0)).xyz;\n"
        "    vec3 n = safe_norm(arm3 * a_sdir);\n"
        "    vec3 p = (g_view * vec4(P, 1.0)).xyz;\n"
        "    vec2 nn = safe_norm(vec3((mat3(g_view) * n).xy, 1e-5)).xy;\n"
        "    float d = -p.z * g_misc.y;\n"
        "    float w = mix(0.00105 * sat(d * 10.0), 0.005, sat(d - 0.1));\n"
        "    w = mix(w, 0.0035, sat(d * 0.5 - 1.05));\n"
        "    vec3 pv = vec3(p.xy + nn * (w * a_ow), p.z);\n"
        "    gl_Position = g_proj * vec4(pv, 1.0);\n"
        "    v_wpos = (g_camw * vec4(pv, 1.0)).xyz;\n"
        "    v_wn = arm3 * a_nrm; v_rest = a_pos; v_rn = a_nrm;\n"
        "    vec3 n0 = safe_norm(v_wn);\n"
        "    vec3 t0 = abs(n0.y) < 0.99 ? safe_norm(cross(vec3(0.0, 1.0, 0.0), n0)) : safe_norm(cross(vec3(1.0, 0.0, 0.0), n0));\n"
        "    v_wt = vec4(t0, 1.0);\n"
        "    v_uv = vec4(a_uv, a_blush, 0.0);\n"
        "    v_misc = vec4(0.0); v_misc2 = vec4(0.0); v_etint = vec4(1.0);\n"
        "}\n";
    static const char *const FS_FEET =
        "void main() {\n"
        "    /* Match Body_1 Zone-2 skin: same UV0 island, LightTex normal map, and mip bias as the calf. */\n"
        "    vec2 uv0 = v_uv.xy;\n"
        "    vec3 leg_alb = texture(t_main, uv0, -0.45).rgb * m_color.rgb;\n"
        "    float blush = sat(v_uv.z);\n"
        "    vec3 alb = mix(leg_alb, leg_alb * vec3(1.03, 0.87, 0.88), blush * 0.45);\n"
        "    vec3 Nt = texture(t_light, uv0, -0.35).rgb;\n"
        "    float bump = m_f0.x, nx = (sat(Nt.r)*2.0-1.004)*bump, ny = (sat(Nt.g)*2.0-1.004)*bump;\n"
        "    float nz = sqrt(max(1.0 - min(nx*nx + ny*ny, 1.0), 0.0));\n"
        "    vec3 nv = safe_norm(v_wn), T = safe_norm(v_wt.xyz);\n"
        "    vec3 npert = safe_norm(normal_map(vec3(nx, ny, nz), T, v_wt.w, nv));\n"
        "    vec3 L = g_light.xyz;\n"
        "    float NdL = dot(npert, L);\n"
        "    const int zi = 2;\n"
        "    vec4 w03; vec3 w46; band_terms(NdL, max(z_p1[zi].x, 1e-5), w03, w46);\n"
        "    float vis = shadow_vis(v_wpos, NdL);\n"
        "    vis = (vis >= 0.0 && vis <= 1.0) ? vis : 1.0;\n"
        "    float lit = sat(vis * 2.0 - 1.0), mid = sat(min(vis * 2.0, 2.0 - vis * 2.0)), shd = max(1.0 - lit - mid, 0.0);\n"
        "    float lm = lit + mid, upper = (w03.w + w46.x) + (w46.y + w46.z);\n"
        "    float Wsd = w03.x + w03.y, Wsh = (lm * w03.w + shd * upper) + w03.z;\n"
        "    float Wsss = (w46.z + w46.y) * mid + lm * w46.x, Wfr = w46.y * lit, Wpure = w46.z * lit;\n"
        "    float k = cam_k(v_wpos);\n"
        "    vec3 Dl = fade(z_shallow[zi].rgb, k) * SKIN_SHALLOW_TINT * LIGHT_NORM * Wsh\n"
        "            + fade(z_shadow[zi].rgb, k) * SKIN_SHADOW_TINT * LIGHT_NORM * Wsd\n"
        "            + MENU_LIGHT * (SKIN_SSS_TINT * Wsss + SKIN_FRONT_TINT * Wfr + Wpure);\n"
        "    vec3 c2 = saturate_shadow(alb, L, NdL, npert, 0.0, 1.0);\n"
        "    vec3 col = c2 * Dl * 0.96 + c2 * ENTITY_AMBIENT;\n"
        "    col = apply_robin_liquid(col, v_rest, safe_norm(v_rn), npert, safe_norm(g_cam_pos.xyz - v_wpos), L, 1.0, 0.0);\n"
        "    frag_color = vec4(col, 1.0);\n"
        "}\n";
    static const char *const FS_FEET_OUTLINE =
        "void main() {\n"
        "    vec3 alb = (v_uv.z > 0.95)\n"
        "        ? textureLod(t_main, vec2(0.318, 0.728), 0.0).rgb * m_color.rgb\n"
        "        : texture(t_main, v_uv.xy, -0.45).rgb * m_color.rgb;\n"
        "    const int zi = 2;\n"
        "    vec3 c = sat3((alb - 1.0) * z_outline[zi].a + 1.0);\n"
        "    float Vv = maxc(c), Ss = Vv > 0.0 ? (Vv - minc(c)) / Vv : 0.0;\n"
        "    vec3 zv = safe_norm(g_cam_z.xyz), n0 = safe_norm(v_wn);\n"
        "    vec3 nf = n0 - zv * (2.0 * dot(n0, zv));\n"
        "    float lit = sat((dot(nf, g_light.xyz) - 0.28) * 10.0) * shadow_vis(v_wpos, 1.0);\n"
        "    float v2 = Vv * (0.8 - 0.2 * (1.0 + Vv - Ss)) * (lit * 0.3 + 0.7);\n"
        "    vec3 oc = (Vv > 0.0 ? c * (v2 / Vv) : vec3(0.0)) * z_outline[zi].rgb;\n"
        "    frag_color = vec4(oc * POST_OUTLINE_TINT * LIGHT_NORM + oc * ENTITY_AMBIENT, 1.0);\n"
        "}\n";
    static const char *const VS_BARE_BODY =
        "layout(location=0) in vec3 a_pos;\n"
        "layout(location=1) in vec3 a_nrm;\n"
        "layout(location=2) in vec3 a_rest;\n"
        "layout(location=3) in vec3 a_rest_nrm;\n"
        "layout(location=4) in vec3 a_nat_uv;\n"
        "out vec3 v_wpos, v_wn, v_rest, v_rn; out vec4 v_wt, v_uv, v_misc, v_misc2, v_etint;\n"
        "void main() {\n"
        "    vec3 wp = (g_arm * vec4(a_pos, 1.0)).xyz;\n"
        "    v_wpos = wp; v_wn = mat3(g_arm) * a_nrm; v_rest = a_rest; v_rn = a_rest_nrm;\n"
        "    vec3 n0 = normalize(v_wn);\n"
        "    vec3 t0 = abs(n0.y) < 0.99 ? normalize(cross(vec3(0.0, 1.0, 0.0), n0)) : normalize(cross(vec3(1.0, 0.0, 0.0), n0));\n"
        "    v_wt = vec4(t0, 1.0);\n"
        "    v_uv = vec4(a_nat_uv.xy, a_nat_uv.z, 0.0);\n"
        "    v_misc = vec4(a_rest, 1.0);\n"
        "    v_misc2 = vec4(0.0); v_etint = vec4(1.0);\n"
        "    gl_Position = g_proj * (g_view * vec4(wp, 1.0));\n"
        "}\n";
    static const char *const FS_BARE_BODY =
        "void main() {\n"
        "    /* Clean porcelain skin base (0.318, 0.728) blended with exact Native Robin_Body_1\n"
        "     * leg diffuse (t_main) + normal map (t_light) on conformed legs (v_uv.z in [0..1])\n"
        "     * so front patella, back popliteal tendons, and thighs match Full Outfit identically. */\n"
        "    vec3 flat_skin = textureLod(t_main, vec2(0.318, 0.728), 0.0).rgb * m_color.rgb;\n"
        "    float leg_w = sat(v_uv.z);\n"
        "    vec3 alb = flat_skin;\n"
        "    vec3 nv = safe_norm(v_wn);\n"
        "    vec3 npert = nv;\n"
        "    if (leg_w > 0.002) {\n"
        "        vec2 luv = clamp(v_uv.xy, vec2(0.240, 0.680), vec2(0.395, 0.905));\n"
        "        vec3 nat_leg = texture(t_main, luv, -0.45).rgb * m_color.rgb;\n"
        "        alb = mix(flat_skin, nat_leg, leg_w);\n"
        "        vec3 dp1 = dFdx(v_wpos), dp2 = dFdy(v_wpos);\n"
        "        vec2 duv1 = dFdx(luv), duv2 = dFdy(luv);\n"
        "        float det = duv1.x * duv2.y - duv1.y * duv2.x;\n"
        "        if (abs(det) > 1e-8 && leg_w > 0.04) {\n"
        "            vec3 T_raw = (dp1 * duv2.y - dp2 * duv1.y) / det;\n"
        "            vec3 B_raw = (-dp1 * duv2.x + dp2 * duv1.x) / det;\n"
        "            vec3 T = safe_norm(T_raw - nv * dot(nv, T_raw));\n"
        "            vec3 B = safe_norm(B_raw - nv * dot(nv, B_raw));\n"
        "            vec3 Nt = texture(t_light, luv, -0.35).rgb;\n"
        "            float bump = m_f0.x * leg_w * leg_w * 0.75;\n"
        "            float nx = (sat(Nt.r) * 2.0 - 1.004) * bump;\n"
        "            float ny = (sat(Nt.g) * 2.0 - 1.004) * bump;\n"
        "            float nz = sqrt(max(1.0 - min(nx * nx + ny * ny, 1.0), 0.0));\n"
        "            npert = safe_norm(nx * T + ny * B + nz * nv);\n"
        "        }\n"
        "    }\n"
        "    vec3 L = g_light.xyz;\n"
        "    float NdL = dot(npert, L);\n"
        "    const int zi = 2;\n"
        "    vec4 w03; vec3 w46; band_terms(NdL, max(z_p1[zi].x, 1e-5), w03, w46);\n"
        "    float vis = shadow_vis_b(v_wpos, NdL, 0.003);\n"
        "    vis = (vis >= 0.0 && vis <= 1.0) ? vis : 1.0;\n"
        "    float lit = sat(vis * 2.0 - 1.0), mid = sat(min(vis * 2.0, 2.0 - vis * 2.0)), shd = max(1.0 - lit - mid, 0.0);\n"
        "    float lm = lit + mid, upper = (w03.w + w46.x) + (w46.y + w46.z);\n"
        "    float Wsd = w03.x + w03.y, Wsh = (lm * w03.w + shd * upper) + w03.z;\n"
        "    float Wsss = (w46.z + w46.y) * mid + lm * w46.x, Wfr = w46.y * lit, Wpure = w46.z * lit;\n"
        "    float k = cam_k(v_wpos);\n"
        "    vec3 Dl = fade(z_shallow[zi].rgb, k) * SKIN_SHALLOW_TINT * LIGHT_NORM * Wsh\n"
        "            + fade(z_shadow[zi].rgb, k) * SKIN_SHADOW_TINT * LIGHT_NORM * Wsd\n"
        "            + MENU_LIGHT * (SKIN_SSS_TINT * Wsss + SKIN_FRONT_TINT * Wfr + Wpure);\n"
        "    vec3 c2 = saturate_shadow(alb, L, NdL, npert, 0.0, 1.0);\n"
        "    vec3 col = c2 * Dl * 0.96 + c2 * ENTITY_AMBIENT;\n"
        "    col = apply_robin_liquid(col, v_rest, safe_norm(v_rn), npert, safe_norm(g_cam_pos.xyz - v_wpos), L, 1.0, 0.0);\n"
        "    frag_color = vec4(col, 1.0);\n"
        "}\n";
    static const char *const VS_STOCKING =
        "layout(location=0) in vec3 a_pos;\n"
        "layout(location=1) in vec3 a_nrm;\n"
        "layout(location=2) in vec3 a_rest;\n"
        "layout(location=3) in vec3 a_rest_nrm;\n"
        "uniform vec4 u_stocking_cfg;\n"
        "uniform vec4 u_stocking_col;\n"
        "uniform vec4 u_pull_anchor;\n"
        "uniform vec4 u_pull_disp;\n"
        "uniform vec4 u_pull_nrm;\n"
        "out vec3 v_wpos, v_wn, v_rest, v_rn;\n"
        "out vec2 v_st_cuff, v_pull_info;\n"
        "void main() {\n"
        "    float rx = a_rest.x, ry = a_rest.y;\n"
        "    float style = u_stocking_col.w;\n"
        "    float max_top = (style < 0.5 || (style > 2.5 && style < 3.5) || (style > 4.5 && style < 5.5)) ? 0.972 : 0.94;\n"
        "    float top_l = u_stocking_cfg.z * max_top;\n"
        "    float top_r = u_stocking_cfg.w * max_top;\n"
        "    float side = smoothstep(-0.018, 0.018, rx);\n"
        "    float top_y = mix(top_r, top_l, side);\n"
        "    float pull_amt = clamp((0.88 - top_y) / 0.55, 0.0, 1.0);\n"
        "    float dc = (ry - (top_y - 0.013)) / 0.014;\n"
        "    float cuff = exp(-dc * dc) * step(ry, top_y + 0.004) * smoothstep(0.02, 0.06, top_y);\n"
        "    float wave = sin(ry * 260.0) * 0.00042 * cuff * (0.35 + 0.65 * pull_amt);\n"
        "    float lift = 0.0006 + cuff * (0.0009 + 0.0028 * pull_amt) + wave;\n"
        "    float d_top = top_y - ry;\n"
        "    if (style > 3.5 && style < 4.5) {\n"
        "        /* Combed Cotton Sock: soft yarn thickness + thick 1x1 folded ribbed welt cuff */\n"
        "        float welt = smoothstep(-0.002, 0.004, d_top) * (1.0 - smoothstep(0.036, 0.046, d_top));\n"
        "        lift += 0.0016 + welt * 0.0013;\n"
        "    } else if (style > 4.5 && style < 5.5) {\n"
        "        /* Velvet Tights: plush micro-fleece pile lift */\n"
        "        lift += 0.0010;\n"
        "    } else if (style > 5.5 && style < 6.5) {\n"
        "        /* Knit Slouch / Loose Socks: chunky 2x2 knit base + real 3D accordion slouch folds on calf/ankle */\n"
        "        float sl_hi = min(top_y - 0.018, 0.52);\n"
        "        float sl_env = smoothstep(0.085, 0.145, ry) * (1.0 - smoothstep(sl_hi - 0.04, sl_hi + 0.01, ry)) * step(0.16, top_y);\n"
        "        float sl_fold = 0.55 * sin(ry * 116.0 + rx * 14.0) + 0.45 * sin(ry * 192.0 + 1.4);\n"
        "        float sl_welt = smoothstep(-0.002, 0.004, d_top) * (1.0 - smoothstep(0.028, 0.040, d_top));\n"
        "        lift += 0.0022 + sl_env * (0.0022 + 0.0028 * (0.5 + 0.5 * sl_fold)) + sl_welt * 0.0022;\n"
        "    }\n"
        "    vec3 n_loc = normalize(a_nrm);\n"
        "    vec3 r_nrm = normalize(a_rest_nrm);\n"
        "    vec3 pos_off = a_pos + n_loc * lift;\n"
        "    vec3 wp = (g_arm * vec4(pos_off, 1.0)).xyz;\n"
        "    vec3 wn = normalize(mat3(g_arm) * n_loc);\n"
        "    float local_strain = 0.0, local_wrinkle = 0.0;\n"
        "    float tent_r = u_pull_anchor.w;\n"
        "    if (tent_r > 0.001) {\n"
        "        float dlen = length(u_pull_disp.xyz);\n"
        "        if (dlen > 1e-5) {\n"
        "            vec3 p_nrm = normalize(u_pull_nrm.xyz + vec3(0.0, 0.0, 1e-5));\n"
        "            float hemi = smoothstep(-0.18, 0.30, dot(r_nrm, p_nrm));\n"
        "            vec3 d_rest = a_rest - u_pull_anchor.xyz;\n"
        "            float dist = length(d_rest);\n"
        "            if (dist < tent_r && hemi > 0.001) {\n"
        "                float u = clamp(dist / tent_r, 0.0, 1.0);\n"
        "                float one_u2 = max(0.0, 1.0 - u * u);\n"
        "                float bell = pow(one_u2, 1.85) * hemi;\n"
        "                wp += u_pull_disp.xyz * bell;\n"
        "                local_strain = u_pull_disp.w * bell;\n"
        "                /* Subtle tent cone normal tilt for realistic grazing light */\n"
        "                vec3 t_rad_w = normalize(mat3(g_arm) * (d_rest + p_nrm * 0.001));\n"
        "                float slope = clamp(dlen / max(tent_r, 0.015), 0.0, 1.2) * u * one_u2 * hemi;\n"
        "                wn = normalize(wn + t_rad_w * (slope * 0.42));\n"
        "                if (u_pull_nrm.w > 0.5) {\n"
        "                    vec3 tv = vec3(0.0, 1.0, 0.0) - p_nrm * p_nrm.y;\n"
        "                    if (dot(tv, tv) < 0.04) tv = vec3(0.0, 0.0, 1.0) - p_nrm * p_nrm.z;\n"
        "                    tv = normalize(tv);\n"
        "                    vec3 tu = normalize(cross(tv, p_nrm));\n"
        "                    float ang = atan(dot(d_rest, tv), dot(d_rest, tu));\n"
        "                    float skirt = sin(u * 3.14159265) * hemi * clamp(u_pull_disp.w, 0.0, 1.25);\n"
        "                    local_wrinkle = (0.60 * sin(ang * 9.0 + u * 5.0) + 0.40 * cos(ang * 15.0 - u * 3.5)) * skirt;\n"
        "                    wp += wn * (local_wrinkle * 0.0020);\n"
        "                }\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "    v_wpos = wp;\n"
        "    v_wn = wn;\n"
        "    v_rest = a_rest;\n"
        "    v_rn = r_nrm;\n"
        "    v_st_cuff = vec2(cuff, top_y);\n"
        "    v_pull_info = vec2(local_strain, local_wrinkle);\n"
        "    gl_Position = g_proj * (g_view * vec4(wp, 1.0));\n"
        "}\n";
    static const char *const FS_STOCKING =
        "uniform vec4 u_stocking_cfg;\n"
        "uniform vec4 u_stocking_col;\n"
        "uniform sampler2D t_knit;\n"
        "uniform sampler2D t_wet;\n"
        "uniform vec4 u_liquid_col;\n"
        "uniform vec4 u_wet_cfg;\n"
        "uniform int  u_tear_count;\n"
        "uniform vec4 u_tear_pos[12];\n"
        "uniform vec4 u_tear_cfg[12];\n"
        "uniform vec4 u_tear_nrm[12];\n"
        "uniform vec4 u_phys_cfg;\n"
        "layout(std140) uniform FluidDrops {\n"
        "    vec4 fd_meta;\n"
        "    vec4 fd_mouth;\n"
        "    vec4 fd_p0[64];\n"
        "    vec4 fd_p1[64];\n"
        "    vec4 fd_p2[64];\n"
        "};\n"
        "in vec3 v_wpos, v_wn, v_rest, v_rn;\n"
        "in vec2 v_st_cuff, v_pull_info;\n"
        "layout(location=0) out vec4 frag_color;\n"
        "const float FABRIC_SHEEN_PEAK = 0.145000;\n"
        "float fabricOpticalPath(float ndv) {\n"
        "    return inversesqrt(ndv * ndv + 0.18 * (1.0 - ndv * ndv));\n"
        "}\n"
        "/* 1:1 upgraded fabric-tear.vercel.app analytical tri-planar V-stitch knit with Nyquist pixelRatio LOD */\n"
        "struct FabricKnitSample {\n"
        "    vec3 gradient;\n"
        "    float coverage;\n"
        "    float sheen;\n"
        "};\n"
        "vec3 fabricKnitHash(vec2 cell) {\n"
        "    vec3 p = fract(vec3(cell.x, cell.y, cell.x) * vec3(0.1031, 0.1030, 0.0973));\n"
        "    p += dot(p, p.yxz + 33.33);\n"
        "    return fract((p.xxy + p.yzz) * p.zyx);\n"
        "}\n"
        "float fabricKnitCapsuleMass(float segLen, float r) {\n"
        "    return 0.9142857143 * segLen * r + 0.7853981634 * r * r;\n"
        "}\n"
        "vec3 fabricKnitArm(vec2 pt, vec2 seg, float invL2, float segLen, float r, float fr, out float mean) {\n"
        "    vec2 q = pt - vec2(0.0, -0.31);\n"
        "    float along = clamp(dot(q, seg) * invL2, 0.0, 1.0);\n"
        "    vec2 delta = q - seg * along;\n"
        "    float invVar = 1.0 / (fr * fr);\n"
        "    float one = max(0.0, 1.0 - dot(delta, delta) * invVar);\n"
        "    mean = fabricKnitCapsuleMass(segLen, r);\n"
        "    float mass = mean / fabricKnitCapsuleMass(segLen, fr);\n"
        "    float prof = mass * one * one * one;\n"
        "    vec2 deriv = -6.0 * mass * one * one * invVar * delta;\n"
        "    return vec3(deriv, prof);\n"
        "}\n"
        "vec3 fabricKnitPlane(vec2 matUV, vec2 uvDx, vec2 uvDy, float pixelRatio, float weight) {\n"
        "    if (weight <= 0.001) return vec3(0.0);\n"
        "    vec2 cellSize = vec2(0.00085, 0.00115);\n"
        "    vec2 dx = uvDx / cellSize, dy = uvDy / cellSize;\n"
        "    float fp = max(length(dx), length(dy));\n"
        "    float lod = 1.0 - smoothstep(0.18, 0.68, fp * max(pixelRatio, 1.0));\n"
        "    if (lod <= 0.0) return vec3(0.0);\n"
        "    vec2 cell = matUV / cellSize;\n"
        "    float row = floor(cell.y), parity = mod(row, 2.0);\n"
        "    cell.x += 0.5 * parity;\n"
        "    vec3 rnd = fabricKnitHash(floor(cell));\n"
        "    vec2 pt = fract(cell) - 0.5 - (rnd.xy - 0.5) * 0.024;\n"
        "    float r = 0.082;\n"
        "    float fr = min(0.15, sqrt(r * r + 0.22 * fp * fp * pixelRatio * pixelRatio));\n"
        "    float ly = mix(0.61, 0.55, parity), ry = mix(0.55, 0.61, parity);\n"
        "    float lInv = 2.2059225280, sInv = 2.6060329663;\n"
        "    float lLen = 0.6732941408, sLen = 0.6194554060;\n"
        "    float lMean, rMean;\n"
        "    vec3 left  = fabricKnitArm(pt, vec2(-0.285, ly), mix(lInv, sInv, parity), mix(lLen, sLen, parity), r, fr, lMean);\n"
        "    vec3 right = fabricKnitArm(pt, vec2( 0.285, ry), mix(sInv, lInv, parity), mix(sLen, lLen, parity), r, fr, rMean);\n"
        "    vec3 res = left + right;\n"
        "    res.xy *= 0.0000040 / cellSize;\n"
        "    res.z -= lMean + rMean;\n"
        "    return res * (lod * weight * smoothstep(0.001, 0.010, weight));\n"
        "}\n"
        "FabricKnitSample sampleFabricKnit(vec3 matPos, vec3 matNrm, vec3 restDx, vec3 restDy,\n"
        "                                  vec3 worldDx, vec3 worldDy, vec3 macroN, float pixelRatio) {\n"
        "    vec3 w = abs(matNrm); w *= w; w *= w;\n"
        "    w /= max(dot(w, vec3(1.0)), 1e-8);\n"
        "    vec3 x = fabricKnitPlane(matPos.zy, restDx.zy, restDy.zy, pixelRatio, w.x);\n"
        "    vec3 y = fabricKnitPlane(matPos.xz, restDx.xz, restDy.xz, pixelRatio, w.y);\n"
        "    vec3 z = fabricKnitPlane(matPos.xy, restDx.xy, restDy.xy, pixelRatio, w.z);\n"
        "    float cov = x.z + y.z + z.z;\n"
        "    vec3 mGrad = vec3(y.x + z.x, x.y + z.y, x.x + y.y);\n"
        "    vec3 grad = vec3(0.0);\n"
        "    if (dot(mGrad, mGrad) > 1e-16) {\n"
        "        vec3 n = normalize(macroN);\n"
        "        vec3 u = cross(worldDy, n), v = cross(n, worldDx);\n"
        "        float det = dot(worldDx, u);\n"
        "        float cond = det * det / max(dot(worldDx, worldDx) * dot(worldDy, worldDy), 1e-30);\n"
        "        if (cond > 1e-7 && abs(det) > 1e-20) {\n"
        "            grad = (u * dot(mGrad, restDx) + v * dot(mGrad, restDy)) / det;\n"
        "            grad *= smoothstep(1e-7, 1e-4, cond) * min(1.0, 0.055 / max(length(grad), 1e-8));\n"
        "        }\n"
        "    }\n"
        "    return FabricKnitSample(grad, cov, 1.0 + 0.06 * cov);\n"
        "}\n"
        "/* 1:1 fabric-tear.vercel.app sinc-filtered yarn organization & anisotropic +/-20 deg sheen lobe */\n"
        "float fabricSheenLineFilter(float phaseDx, float phaseDy, float pixelRatio) {\n"
        "    vec2 fp = abs(vec2(phaseDx, phaseDy)) * max(pixelRatio, 1.0);\n"
        "    vec2 width = 3.14159265359 * min(fp, vec2(0.65));\n"
        "    vec2 sq = width * width;\n"
        "    vec2 sinc = 1.0 - sq * (0.1666666667 - sq * (0.0083333333 - sq * 0.0001984127));\n"
        "    return max(0.0, sinc.x * sinc.y) * (1.0 - smoothstep(0.38, 0.65, max(fp.x, fp.y)));\n"
        "}\n"
        "float fabricSheenYarn(vec3 matPos, vec3 matDx, vec3 matDy, float pixelRatio) {\n"
        "    const float TAU = 6.28318530718;\n"
        "    vec3 crossAxis = vec3(0.8, 0.0, 0.6);\n"
        "    float u = dot(matPos, crossAxis), y = matPos.y;\n"
        "    vec2 du = vec2(dot(matDx, crossAxis), dot(matDy, crossAxis));\n"
        "    vec2 dy = vec2(matDx.y, matDy.y);\n"
        "    float along = y / 0.0035, slowAlong = y / 0.0055;\n"
        "    float alongCos = cos(TAU * along), slowCos = cos(TAU * slowAlong);\n"
        "    float finePhase  = u / 0.0012 + (0.35 / TAU) * sin(TAU * along);\n"
        "    float broadPhase = u / 0.0032 + (0.22 / TAU) * sin(TAU * slowAlong);\n"
        "    vec2 fineD  = du / 0.0012 + 0.35 * alongCos * dy / 0.0035;\n"
        "    vec2 broadD = du / 0.0032 + 0.22 * slowCos  * dy / 0.0055;\n"
        "    float fineFilter  = fabricSheenLineFilter(fineD.x, fineD.y, pixelRatio);\n"
        "    float broadFilter = fabricSheenLineFilter(broadD.x, broadD.y, pixelRatio);\n"
        "    float fineAlong   = fabricSheenLineFilter(dy.x / 0.0035, dy.y / 0.0035, pixelRatio);\n"
        "    float broadAlong  = fabricSheenLineFilter(dy.x / 0.0055, dy.y / 0.0055, pixelRatio);\n"
        "    float fine  = cos(TAU * finePhase)  * (0.30 + 0.70 * alongCos * fineAlong) * fineFilter;\n"
        "    float broad = cos(TAU * broadPhase) * slowCos * broadAlong * broadFilter;\n"
        "    return 0.70 * fine + 0.30 * broad;\n"
        "}\n"
        "vec2 fabricSheenFibre(float tangentHalf) {\n"
        "    float s = max(0.0, 1.0 - tangentHalf * tangentHalf);\n"
        "    float broad = s * s * s;\n"
        "    return vec2(broad, broad * broad);\n"
        "}\n"
        "vec4 fabricSheenFrame(vec3 restNormal, vec3 restDx, vec3 restDy,\n"
        "                      vec3 worldDx, vec3 worldDy, vec3 worldNormal) {\n"
        "    vec3 nr = normalize(restNormal), n = normalize(worldNormal);\n"
        "    vec3 yarn = vec3(0.0, 1.0, 0.0) - nr * nr.y;\n"
        "    float longitudinal = dot(yarn, yarn);\n"
        "    vec3 fallback = vec3(0.0, 0.0, 1.0) - nr * nr.z;\n"
        "    float poleQuality = smoothstep(0.015, 0.10, longitudinal);\n"
        "    if (longitudinal <= 0.015) yarn = fallback;\n"
        "    yarn *= inversesqrt(max(dot(yarn, yarn), 1e-12));\n"
        "    float aa = dot(restDx, restDx), ab = dot(restDx, restDy), bb = dot(restDy, restDy);\n"
        "    vec3 restArea = cross(restDx, restDy);\n"
        "    float det = dot(restArea, restArea);\n"
        "    float cond = det / max(aa * bb, 1e-30);\n"
        "    vec3 defaultT = vec3(0.0, 1.0, 0.0) - n * n.y;\n"
        "    if (dot(defaultT, defaultT) < 0.001) defaultT = vec3(0.0, 0.0, 1.0) - n * n.z;\n"
        "    defaultT = normalize(defaultT);\n"
        "    if (cond <= 1e-7 || det < 1e-30) return vec4(defaultT, 0.0);\n"
        "    float u = dot(yarn, restDx), v = dot(yarn, restDy);\n"
        "    vec3 dir = worldDx * ((u * bb - v * ab) / det) + worldDy * ((v * aa - u * ab) / det);\n"
        "    dir -= n * dot(dir, n);\n"
        "    float l2 = dot(dir, dir);\n"
        "    if (l2 < 1e-10) return vec4(defaultT, 0.0);\n"
        "    float waa = dot(worldDx, worldDx), wbb = dot(worldDy, worldDy);\n"
        "    vec3 wArea = cross(worldDx, worldDy);\n"
        "    float wCond = dot(wArea, wArea) / max(waa * wbb, 1e-30);\n"
        "    float q = smoothstep(1e-7, 1e-4, min(cond, wCond)) * poleQuality;\n"
        "    return vec4(dir * inversesqrt(l2), q);\n"
        "}\n"
        "float fabricSheenOrganizedLobe(vec3 normal, vec3 yarn, float quality, vec3 light, vec3 view, float org) {\n"
        "    vec3 n = normalize(normal), l = normalize(light), v = normalize(view);\n"
        "    float nl = max(dot(n, l), 0.0), nv = max(dot(n, v), 0.0);\n"
        "    vec3 hv = l + v;\n"
        "    float hl = dot(hv, hv);\n"
        "    if (hl < 1e-10) return 0.0;\n"
        "    vec3 h = hv * inversesqrt(hl);\n"
        "    float nh = max(dot(n, h), 0.0);\n"
        "    vec3 across = cross(n, yarn);\n"
        "    float ht = dot(h, yarn), hb = dot(h, across);\n"
        "    vec2 armA = fabricSheenFibre(ht * 0.93969262 + hb * 0.34202014);\n"
        "    vec2 armB = fabricSheenFibre(ht * 0.93969262 - hb * 0.34202014);\n"
        "    vec2 course = fabricSheenFibre(hb);\n"
        "    vec2 fibrePair = mix(course, 0.5 * (armA + armB), 0.82);\n"
        "    float isoS = 0.5 + 0.5 * nh * nh;\n"
        "    float isoB = isoS * isoS * isoS;\n"
        "    fibrePair = mix(vec2(isoB, isoB * isoB), fibrePair, clamp(quality, 0.0, 1.0));\n"
        "    float fibre = 0.5 * (fibrePair.x + fibrePair.y);\n"
        "    float cloth = pow(max(1.0 - nh * nh, 0.0), 0.83333333) * nl / max(nl + nv - nl * nv, 1e-5);\n"
        "    float resp = mix(fibre, cloth, 0.14);\n"
        "    resp = resp * (1.0 + 0.22 * org) + 0.2064 * (fibrePair.y - fibrePair.x) * org;\n"
        "    float spec_ridge = pow(nh, 20.0) * 0.42 + pow(nh, 54.0) * 0.36;\n"
        "    float illum = smoothstep(0.0, 0.20, nl) * (0.25 + 0.75 * sqrt(nl));\n"
        "    float vis = smoothstep(0.0, 0.16, nv);\n"
        "    return FABRIC_SHEEN_PEAK * (resp * 0.68 + spec_ridge * 0.32) * illum * vis;\n"
        "}\n"
        "/* 1:1 fabric-tear.vercel.app bowed tear-edge micro-fibres */\n"
        "float tearEdgeFibreBand(float residual, float radius, float aa) {\n"
        "    return max(0.0, smoothstep(-radius - aa, -radius + aa, residual)\n"
        "                  - smoothstep( radius - aa,  radius + aa, residual));\n"
        "}\n"
        "float tearEdgeFibrePlane(vec2 uv, vec2 uvDx, vec2 uvDy, float sd, float sdDx, float sdDy, float pixelRatio, float w) {\n"
        "    if (w < 0.001) return 0.0;\n"
        "    float fp = max(length(uvDx), length(uvDy));\n"
        "    float lod = 1.0 - smoothstep(0.0014, 0.0032, fp * max(pixelRatio, 1.0));\n"
        "    if (lod <= 0.0) return 0.0;\n"
        "    float det = uvDx.x * uvDy.y - uvDy.x * uvDx.y;\n"
        "    float qual = det * det / max(dot(uvDx, uvDx) * dot(uvDy, uvDy), 1e-30);\n"
        "    if (qual < 1e-7 || abs(det) < 1e-20) return 0.0;\n"
        "    vec2 eGrad = vec2(sdDx * uvDy.y - sdDy * uvDx.y, sdDy * uvDx.x - sdDx * uvDy.x) / det;\n"
        "    float nearH = smoothstep(0.50, 0.82, abs(eGrad.y) / max(length(eGrad), 1e-7));\n"
        "    if (nearH <= 0.0) return 0.0;\n"
        "    vec2 cellSize = vec2(0.007, 0.005);\n"
        "    vec2 grid = uv / cellSize;\n"
        "    grid.x += 0.5 * mod(floor(grid.y), 2.0);\n"
        "    vec3 rnd = fabricKnitHash(floor(grid));\n"
        "    if (rnd.z > 0.45) return 0.0;\n"
        "    vec2 pt = (fract(grid) - 0.5) * cellSize;\n"
        "    pt.x -= (rnd.x - 0.5) * 0.0006;\n"
        "    float halfLen = mix(0.00125, 0.00275, rnd.y);\n"
        "    float x = pt.x / halfLen;\n"
        "    float one = max(0.0, 1.0 - x * x);\n"
        "    float sag = mix(0.0006, 0.0015, fract(rnd.x * 7.13 + rnd.y * 3.91));\n"
        "    float target = 0.00015 - sag * one * one;\n"
        "    float slope = 4.0 * sag * x * one / halfLen;\n"
        "    float res = sd - target;\n"
        "    float resDx = sdDx - slope * uvDx.x, resDy = sdDy - slope * uvDy.x;\n"
        "    float aa = max((abs(resDx) + abs(resDy)) * 0.5, 0.000003);\n"
        "    float radius = mix(0.00011, 0.00018, rnd.x);\n"
        "    float cssPx = length(vec2(resDx, resDy)) * max(pixelRatio, 1.0);\n"
        "    float fRad = min(0.00028, max(radius, cssPx * 0.20));\n"
        "    float line = tearEdgeFibreBand(res, fRad, aa);\n"
        "    float capAA = min(max((abs(uvDx.x) + abs(uvDy.x)) * 0.5, 0.00001), 0.0004);\n"
        "    float cap = 1.0 - smoothstep(halfLen - capAA, halfLen + capAA, abs(pt.x));\n"
        "    float row = 1.0 - smoothstep(0.00165, 0.00235, abs(pt.y));\n"
        "    float sup = smoothstep(-0.0023, -0.0020, sd) * (1.0 - smoothstep(0.0005, 0.0008, sd));\n"
        "    return line * cap * row * sup * nearH * lod * w * 0.88;\n"
        "}\n"
        "/* 1:1 fabric-tear.vercel.app wet fabric pore reflection + pooled liquid meniscus interface */\n"
        "vec3 wetFabricReflection(vec3 n, vec3 l, vec3 v, float sat) {\n"
        "    vec3 sum = l + v;\n"
        "    vec3 h = sum * inversesqrt(max(dot(sum, sum), 1e-8));\n"
        "    float nl = max(dot(n, l), 0.0), nv = max(dot(n, v), 0.025), nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0);\n"
        "    float a2 = 0.03111696; /* 0.42^4 */\n"
        "    float d = nh * nh * (a2 - 1.0) + 1.0;\n"
        "    float dist = a2 / max(3.14159265 * d * d, 1e-7);\n"
        "    float k = 0.25205;\n"
        "    float vis = 1.0 / max((nv * (1.0 - k) + k) * (nl * (1.0 - k) + k) * 4.0, 0.015);\n"
        "    float fres = 0.0204 + 0.9796 * pow(1.0 - vh, 5.0);\n"
        "    return vec3(1.0, 0.96, 0.91) * min(dist * vis * fres * nl * sat * 0.45, 0.075);\n"
        "}\n"
        "vec4 shadeLiquidInterface(vec3 n, vec3 baseN, vec3 v, vec3 l, vec3 up, vec3 tint, float opacity, float depth, float gmag) {\n"
        "    float nv = max(dot(n, v), 0.03), nl = max(dot(n, l), 0.0);\n"
        "    vec3 sum = l + v;\n"
        "    vec3 h = sum * inversesqrt(max(dot(sum, sum), 1e-8));\n"
        "    float nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0);\n"
        "    float bead = smoothstep(0.00025, 0.00145, depth);\n"
        "    float rough = mix(0.26, 0.055, bead);\n"
        "    float r2 = rough * rough; float a2 = r2 * r2;\n"
        "    float den = nh * nh * (a2 - 1.0) + 1.0;\n"
        "    float dist = a2 / max(3.14159265 * den * den, 1e-7);\n"
        "    float k = (rough + 1.0) * (rough + 1.0) * 0.125;\n"
        "    float vis = 0.25 / max((nv * (1.0 - k) + k) * (nl * (1.0 - k) + k), 0.008);\n"
        "    float fres = 0.0204 + 0.9796 * pow(1.0 - vh, 5.0);\n"
        "    float direct = min(dist * vis * fres * nl * 0.65, 1.25);\n"
        "    vec3 refl = reflect(-v, n);\n"
        "    vec3 keyDir = normalize(l - 0.45 * up);\n"
        "    vec3 lU = normalize(cross(up + vec3(0.001, 0.002, 0.003), keyDir));\n"
        "    vec3 lV = cross(keyDir, lU);\n"
        "    vec2 key = vec2(dot(refl, lU) / mix(0.14, 0.07, bead), dot(refl, lV) / mix(0.42, 0.22, bead));\n"
        "    float keyL = exp(-0.5 * dot(key, key)) * smoothstep(0.08, 0.36, dot(refl, keyDir));\n"
        "    vec3 fillDir = normalize(l - 0.85 * lU + 0.18 * up);\n"
        "    vec3 fU = normalize(cross(up + vec3(0.002, 0.001, 0.003), fillDir));\n"
        "    vec3 fV = cross(fillDir, fU);\n"
        "    vec2 fill = vec2(dot(refl, fU) / 0.24, dot(refl, fV) / 0.42);\n"
        "    float fillL = exp(-0.5 * dot(fill, fill)) * smoothstep(0.08, 0.36, dot(refl, fillDir));\n"
        "    float grazing = pow(1.0 - nv, 3.6);\n"
        "    /* Plano-convex refractive caustic bright crescent on lower light-opposite rim */\n"
        "    vec3 n_tan = n - baseN * dot(n, baseN);\n"
        "    float nt_l = max(length(n_tan), 1e-4);\n"
        "    float caust_dir = max(dot(-n_tan / nt_l, normalize(l - baseN * dot(l, baseN) + vec3(1e-4))), 0.0);\n"
        "    float caustic = pow(caust_dir, 2.3) * smoothstep(0.12, 0.55, gmag) * (0.25 + 0.75 * bead) * (1.0 - clamp(opacity, 0.0, 1.0) * 0.78) * 0.48;\n"
        "    float reflection = min(0.95, direct + keyL * (0.42 + 0.22 * grazing) + fillL * (0.05 + 0.06 * grazing) + grazing * (0.18 + 0.26 * bead));\n"
        "    reflection *= smoothstep(0.00001, 0.00007, depth);\n"
        "    float surW = (0.02 + 0.05 * grazing) * bead * (1.0 - min(reflection, 0.95));\n"
        "    vec3 sur = mix(vec3(0.10, 0.09, 0.11), vec3(0.55, 0.52, 0.54), smoothstep(-0.35, 0.85, dot(refl, up)));\n"
        "    float optP = depth * (1.0 + 0.40 * (1.0 - nv) * (1.0 - nv));\n"
        "    float bodyA = 1.0 - pow(max(1.0 - clamp(opacity, 0.0, 1.0), 1e-6), optP / 0.0018);\n"
        "    float bodyW = bodyA * (1.0 - min(reflection, 0.95) - surW);\n"
        "    float alpha = clamp(reflection + surW + bodyW + caustic * 0.45, 0.0, 0.98);\n"
        "    float wrapL = max((dot(n, l) + 0.36) / 1.36, 0.0);\n"
        "    vec3 beer = exp(-(vec3(1.0) - tint) * (optP * 950.0));\n"
        "    vec3 bodyCol = mix(tint * beer, tint, clamp(opacity, 0.0, 1.0)) * (0.28 + 0.56 * wrapL + 0.08 * max(dot(n, up), 0.0));\n"
        "    vec3 col = (bodyCol * bodyW + sur * surW + vec3(1.0, 0.98, 0.96) * (reflection + caustic * 0.72)) / max(alpha, 1e-5);\n"
        "    return vec4(col, alpha);\n"
        "}\n"
        "/* Seamless periodic dual-leg wetness+droplet grid lookup in 256x128 3-region atlas */\n"
        "vec4 sampleWetField(float leg_id, float u01, float vh) {\n"
        "    float u0 = leg_id * 0.25;\n"
        "    float vv = clamp(vh, 0.004, 0.996);\n"
        "    float sx = fract(u01) * 64.0;\n"
        "    float f = fract(sx);\n"
        "    float c0 = mod(floor(sx), 64.0);\n"
        "    float c1 = mod(c0 + 1.0, 64.0);\n"
        "    vec4 w0 = texture(t_wet, vec2(u0 + (c0 + 0.5) / 256.0, vv));\n"
        "    vec4 w1 = texture(t_wet, vec2(u0 + (c1 + 0.5) / 256.0, vv));\n"
        "    return mix(w0, w1, f);\n"
        "}\n"
        "/* Exact measured 8-knot Robin BareBodyMesh rest-pose leg centerline (<1.5mm error ankle-to-hip) */\n"
        "vec2 legCenterXZ(float y) {\n"
        "    vec2 c = mix(vec2(0.115, 0.016), vec2(0.121, 0.003), clamp((y - 0.06) / 0.10, 0.0, 1.0));\n"
        "    c = mix(c, vec2(0.126, -0.009), smoothstep(0.16, 0.26, y));\n"
        "    c = mix(c, vec2(0.125, -0.015), smoothstep(0.26, 0.36, y));\n"
        "    c = mix(c, vec2(0.116, -0.010), smoothstep(0.36, 0.42, y));\n"
        "    c = mix(c, vec2(0.096,  0.014), smoothstep(0.42, 0.52, y));\n"
        "    c = mix(c, vec2(0.092,  0.013), smoothstep(0.52, 0.62, y));\n"
        "    c = mix(c, vec2(0.086,  0.008), smoothstep(0.62, 0.74, y));\n"
        "    c = mix(c, vec2(0.080, -0.010), smoothstep(0.74, 0.82, y));\n"
        "    return c;\n"
        "}\n"
        "vec3 packedYarnNormal(vec3 baseN, vec3 macroN, vec2 dh, vec3 wDx, vec3 wDy) {\n"
        "    vec3 rx = cross(wDy, macroN), ry = cross(macroN, wDx);\n"
        "    float det = dot(wDx, rx);\n"
        "    if (abs(det) <= 1e-12) return baseN;\n"
        "    vec3 grad = (rx * dh.x + ry * dh.y) / det;\n"
        "    grad *= min(1.0, 0.28 / max(length(grad), 1e-7));\n"
        "    return normalize(baseN - grad);\n"
        "}\n"
        "float evalFishnetPlane(vec2 uv, vec2 duvDx, vec2 duvDy, float pitch, float cord_w) {\n"
        "    vec2 g = uv * pitch;\n"
        "    float p1 = fract(g.x + g.y) - 0.5;\n"
        "    float p2 = fract(g.x - g.y) - 0.5;\n"
        "    float fw1 = (abs(duvDx.x + duvDx.y) + abs(duvDy.x + duvDy.y)) * pitch;\n"
        "    float fw2 = (abs(duvDx.x - duvDx.y) + abs(duvDy.x - duvDy.y)) * pitch;\n"
        "    float aa1 = clamp(fw1 * 0.85, 0.012, 0.18);\n"
        "    float aa2 = clamp(fw2 * 0.85, 0.012, 0.18);\n"
        "    float s1 = 1.0 - smoothstep(cord_w, cord_w + aa1, abs(p1));\n"
        "    float s2 = 1.0 - smoothstep(cord_w, cord_w + aa2, abs(p2));\n"
        "    return clamp(max(s1, s2) + s1 * s2 * 0.25, 0.0, 1.0);\n"
        "}\n"
        "/* Ornate Scalloped Floral Lace Cuff (22-lobe picot arch top, 11 five-petal medallions, double stay-up seam) */\n"
        "void evalLaceCuff(float u_circ, float ry, float top_y, float leg_r, float style,\n"
        "                  out float out_edge_aa, out float out_emb, out float out_band, out float out_tulle) {\n"
        "    float u01 = fract(u_circ + 0.5);\n"
        "    bool ornate = (style > 0.5 && style < 1.5) || (style > 2.5 && style < 3.5 && top_y <= 0.85) ||\n"
        "                  (style > 6.5) || (style < 0.5 && top_y < 0.85);\n"
        "    if (!ornate) {\n"
        "        out_edge_aa = 1.0 - smoothstep(top_y - 0.0028, top_y + 0.0018, ry);\n"
        "        out_emb = 0.0; out_band = 0.0; out_tulle = 0.0;\n"
        "        return;\n"
        "    }\n"
        "    float circ_m = max(6.2831853 * leg_r, 0.24);\n"
        "    float sc_ph = fract(u01 * 22.0);\n"
        "    float sc_h = 0.0056 * sin(3.14159265 * sc_ph);\n"
        "    float eff_top = top_y + sc_h;\n"
        "    out_edge_aa = 1.0 - smoothstep(eff_top - 0.0011, eff_top + 0.0009, ry);\n"
        "    float d_sc = eff_top - ry;\n"
        "    float picot_rim = smoothstep(0.0025, 0.0008, abs(d_sc - 0.0009)) * step(-0.0008, d_sc);\n"
        "    float d_top = top_y - ry;\n"
        "    float in_lace = smoothstep(-0.006, 0.0005, d_top) * (1.0 - smoothstep(0.0355, 0.0390, d_top));\n"
        "    float tulle = (0.5 + 0.5 * cos(u01 * 264.0 * 3.14159265) * cos(d_top * 920.0)) * in_lace;\n"
        "    /* 11 repeating 5-petal embroidered floral medallions centered under every 2 scallops */\n"
        "    float fl_u = fract(u01 * 11.0) - 0.5;\n"
        "    float dx = fl_u * (circ_m / 11.0);\n"
        "    float dy = d_top - 0.0175;\n"
        "    float r = length(vec2(dx, dy));\n"
        "    float ang = atan(dy, dx);\n"
        "    float r_pet = 0.0060 + 0.0025 * cos(5.0 * ang + 1.570796);\n"
        "    float fl_ring = 1.0 - smoothstep(0.0007, 0.0019, abs(r - r_pet));\n"
        "    float fl_core = (1.0 - smoothstep(0.0012, 0.0023, r)) * 0.55;\n"
        "    float dx_b = (fract(u01 * 11.0 + 0.5) - 0.5) * (circ_m / 11.0);\n"
        "    float mid_dot = (1.0 - smoothstep(0.0014, 0.0025, length(vec2(dx_b, dy)))) * 0.85;\n"
        "    float floral = clamp(max(fl_ring, max(fl_core, mid_dot)) * in_lace, 0.0, 1.0);\n"
        "    /* Crisp double-seam stay-up border at bottom of lace band */\n"
        "    float seam1 = 1.0 - smoothstep(0.0009, 0.0021, abs(d_top - 0.0358));\n"
        "    float seam2 = (1.0 - smoothstep(0.0005, 0.0013, abs(d_top - 0.0402))) * 0.72;\n"
        "    out_emb = clamp(max(max(picot_rim, floral), max(seam1, seam2)), 0.0, 1.0);\n"
        "    out_band = in_lace;\n"
        "    out_tulle = tulle;\n"
        "}\n"
        "void main() {\n"
        "    float rx = v_rest.x, ry = v_rest.y, rz = v_rest.z;\n"
        "    float cuff = v_st_cuff.x, top_y = v_st_cuff.y;\n"
        "    float style = u_stocking_col.w;\n"
        "    float pixelRatio = max(u_wet_cfg.y, 1.0);\n"
        "    vec3 restDx = dFdx(v_rest), restDy = dFdy(v_rest);\n"
        "    vec3 worldDx = dFdx(v_wpos), worldDy = dFdy(v_wpos);\n"
        "    vec3 N = normalize(v_wn);\n"
        "    vec3 RN = normalize(v_rn);\n"
        "    vec3 V = normalize(g_cam_pos.xyz - v_wpos);\n"
        "    vec3 L = normalize(g_light.xyz);\n"
        "    vec3 H = normalize(L + V);\n"
        "    bool is_garter = (style > 6.5);\n"
        "    bool is_cotton = (style > 3.5 && style < 4.5);\n"
        "    bool is_velvet = (style > 4.5 && style < 5.5);\n"
        "    bool is_slouch = (style > 5.5 && style < 6.5);\n"
        "    bool is_fishnet = (style > 2.5 && style < 3.5);\n"
        "    bool is_ribbed = (style > 1.5 && style < 2.5);\n"
        "    bool is_pantyhose = (style < 0.5 && top_y > 0.85);\n"
        "    bool is_velvet_tights = (is_velvet && top_y > 0.85);\n"
        "    bool is_fishnet_tights = (is_fishnet && top_y > 0.85);\n"
        "    if (top_y < 0.018 || ry > 0.988) discard;\n"
        "    /* Exclude hanging bare forearms/wrists using anatomically tapered hip-to-waist X envelope */\n"
        "    float hip_max_x = mix(0.165, 0.132, smoothstep(0.84, 0.96, ry));\n"
        "    if (ry > 0.72 && abs(rx) > hip_max_x) discard;\n"
        "    if (!is_garter && ry > top_y + 0.0085) discard;\n"
        "    if (is_garter && ry > 0.945) discard;\n"
        "    /* Cylindrical leg coords for scalloped lace cuff, fishnet/rib/cotton/slouch & dual-leg wetness grid */\n"
        "    float leg_id = (rx >= 0.0) ? 1.0 : 0.0;\n"
        "    float leg_sgn = (rx >= 0.0) ? 1.0 : -1.0;\n"
        "    vec2 lc = legCenterXZ(ry);\n"
        "    vec2 tube_v = vec2(rx - leg_sgn * lc.x, rz - lc.y);\n"
        "    float tube_r2 = max(dot(tube_v, tube_v), 0.00018);\n"
        "    float leg_r = sqrt(tube_r2);\n"
        "    float u_circ = atan(tube_v.y, tube_v.x) * 0.15915494;\n"
        "    float edge_aa = 1.0, lace_emb = 0.0, lace_band = 0.0, lace_tulle = 0.0;\n"
        "    evalLaceCuff(u_circ, ry, top_y, leg_r, style, edge_aa, lace_emb, lace_band, lace_tulle);\n"
        "    /* Style 7: Razor-straight dual vertical front/back satin garter suspender straps rising from lace cuff to hip */\n"
        "    float garter_strap = 0.0, garter_clasp = 0.0, garter_belt = 0.0;\n"
        "    if (is_garter && top_y < 0.88 && ry > top_y - 0.012) {\n"
        "        float strap_x = leg_sgn * mix(0.088, 0.076, smoothstep(top_y, 0.925, ry));\n"
        "        float fb_dist = abs(rx - strap_x);\n"
        "        float fb_hemi = smoothstep(0.006, 0.022, abs(rz)); /* front & back faces only, not inner/outer thigh */\n"
        "        float strap_w = (1.0 - smoothstep(0.0062, 0.0080, fb_dist)) * fb_hemi;\n"
        "        float strap_y = smoothstep(top_y - 0.004, top_y + 0.004, ry) * (1.0 - smoothstep(0.924, 0.942, ry));\n"
        "        garter_strap = strap_w * strap_y;\n"
        "        /* Crisp metallic/satin garter clasp buckle right at cuff join */\n"
        "        float cl_w = (1.0 - smoothstep(0.0082, 0.0102, fb_dist)) * fb_hemi;\n"
        "        float cl_y = 1.0 - smoothstep(0.0075, 0.0110, abs(ry - (top_y + 0.006)));\n"
        "        garter_clasp = cl_w * cl_y;\n"
        "        /* Sleek matching waist garter belt band at ry in [0.908, 0.940] */\n"
        "        garter_belt = smoothstep(0.906, 0.911, ry) * (1.0 - smoothstep(0.936, 0.942, ry));\n"
        "        float g_any = clamp(max(max(garter_strap, garter_clasp), garter_belt), 0.0, 1.0);\n"
        "        edge_aa = max(edge_aa, g_any);\n"
        "    }\n"
        "    if (edge_aa < 0.004) discard;\n"
        "    vec4 sFrame = fabricSheenFrame(RN, restDx, restDy, worldDx, worldDy, N);\n"
        "    FabricKnitSample knit = sampleFabricKnit(v_rest, RN, restDx, restDy, worldDx, worldDy, N, pixelRatio);\n"
        "    float yarnOrg = fabricSheenYarn(v_rest, restDx, restDy, pixelRatio);\n"
        "    vec2 tv_dx = dFdx(tube_v), tv_dy = dFdy(tube_v);\n"
        "    float duc_dx = ((tube_v.x * tv_dx.y - tube_v.y * tv_dx.x) / tube_r2) * 0.15915494;\n"
        "    float duc_dy = ((tube_v.x * tv_dy.y - tube_v.y * tv_dy.x) / tube_r2) * 0.15915494;\n"
        "    float uc_fw = max(abs(duc_dx) + abs(duc_dy), 0.0002);\n"
        "    /* Sample dual-reservoir capillary saturation (smooth bilinear; high-res raised beads come from 3D analytical droplets) */\n"
        "    float wet = 0.0, film_norm = 0.0;\n"
        "    vec2 film_grad = vec2(0.0);\n"
        "    if (u_wet_cfg.x > 0.5) {\n"
        "        vec4 wf = sampleWetField(leg_id, u_circ + 0.5, ry / 0.98);\n"
        "        float sat_w = clamp(wf.r, 0.0, 1.0);\n"
        "        wet = (1.0 - exp(-2.7 * sat_w)) / 0.9327945;\n"
        "        wet = clamp(wet + knit.coverage * wet * (1.0 - wet) * 0.22, 0.0, 1.0);\n"
        "        film_norm = clamp(wf.g, 0.0, 1.0) * 0.08;\n"
        "        film_grad = (wf.ba * 2.0 - 1.0) * 0.10;\n"
        "        knit.gradient *= (1.0 - wet * 0.50);\n"
        "    }\n"
        "    /* Infinite-resolution 3D analytical droplets on leg/stocking surface */\n"
        "    if (fd_meta.x > 0.5) {\n"
        "        int nd = min(int(fd_meta.x + 0.5), 64);\n"
        "        vec3 r_up = normalize(vec3(0.0, 1.0, 0.0) - RN * RN.y + vec3(0.0, 1e-5, 0.0));\n"
        "        vec3 r_side = normalize(cross(RN, r_up));\n"
        "        float best_h = 0.0;\n"
        "        vec2 best_g = vec2(0.0);\n"
        "        for (int di = 0; di < 64; di++) {\n"
        "            if (di >= nd) break;\n"
        "            vec4 dp0 = fd_p0[di];\n"
        "            if (dp0.w >= 0.0) continue;\n"
        "            float dr = -dp0.w;\n"
        "            vec3 dlt = v_rest - dp0.xyz;\n"
        "            vec4 dp2 = fd_p2[di];\n"
        "            float mr = dr * 2.8 + dp2.w;\n"
        "            if (dot(dlt, dlt) > mr * mr) continue;\n"
        "            vec4 dp1 = fd_p1[di];\n"
        "            vec3 dn = dp1.xyz;\n"
        "            if (dot(RN, dn) < 0.35) continue;\n"
        "            float dn_d = dot(dlt, dn);\n"
        "            float st_t = min(max(dr * 1.65, 0.006), 0.012);\n"
        "            if (abs(dn_d) > st_t) continue;\n"
        "            float att = 1.0 - smoothstep(st_t * 0.55, st_t, abs(dn_d));\n"
        "            vec3 dt = dlt - dn * dn_d;\n"
        "            float al = dot(dt, dp2.xyz);\n"
        "            vec3 pp = dt - dp2.xyz * al;\n"
        "            float rp_l = length(pp);\n"
        "            float str = max(dp1.w, 1.0);\n"
        "            float rxs = (al > 0.0) ? mix(1.0, 0.56, clamp(al / (dr * str), 0.0, 1.0)) : 1.0;\n"
        "            float qy = al / (dr * (al > 0.0 ? str : 0.90));\n"
        "            float qx = rp_l / max(dr * rxs, 1e-5);\n"
        "            float r2 = qx * qx + qy * qy;\n"
        "            if (r2 < 1.0) {\n"
        "                float dm = pow(sqrt(max(1.0 - r2, 0.0)) * att, 0.72) * 0.96;\n"
        "                if (dm > best_h) {\n"
        "                    best_h = dm;\n"
        "                    vec3 pd = (rp_l > 1e-5) ? (pp / rp_l) : vec3(0.0);\n"
        "                    vec3 g3 = (pd * (qx / max(dr * rxs, 1e-5)) + dp2.xyz * (qy / (dr * (al > 0.0 ? str : 0.90)))) * (dr * 0.65);\n"
        "                    best_g = vec2(dot(g3, r_side), dot(g3, r_up));\n"
        "                }\n"
        "                wet = max(wet, smoothstep(1.0, 0.35, r2) * 0.78 * att);\n"
        "            }\n"
        "            if (dp2.w > 0.002 && al > 0.0 && al < dp2.w) {\n"
        "                float tf = al / dp2.w;\n"
        "                float rt = rp_l / max(dr * mix(0.50, 0.16, tf), 1e-5);\n"
        "                if (rt < 1.0) wet = max(wet, sqrt(max(1.0 - rt * rt, 0.0)) * (1.0 - tf) * 0.70 * att);\n"
        "            }\n"
        "        }\n"
        "        if (best_h > film_norm) { film_norm = best_h; film_grad = best_g; }\n"
        "    }\n"
        "    /* Real-time tears, gathered rim, ladders/runs & bowed edge micro-fibres */\n"
        "    float tear_open = 0.0, tear_rim = 0.0, tear_ladder = 0.0, tear_strands = 0.0, tear_loose = 0.0;\n"
        "    float nearest_sd = 100.0;\n"
        "    float edge_noise = 0.6 * sin(dot(v_rest, vec3(1700.0, 1100.0, 1300.0))) +\n"
        "                       0.4 * sin(dot(v_rest, vec3(900.0, -2100.0, 700.0)) + 1.7);\n"
        "    float run_scale = clamp(u_phys_cfg.y, 0.0, 2.0);\n"
        "    for (int ti = 0; ti < 12; ti++) {\n"
        "        if (ti >= u_tear_count) break;\n"
        "        vec4 tp = u_tear_pos[ti];\n"
        "        vec4 tc = u_tear_cfg[ti];\n"
        "        vec4 tn = u_tear_nrm[ti];\n"
        "        vec3 delta = v_rest - tp.xyz;\n"
        "        float eff_run = tc.z * (0.25 + 0.75 * run_scale);\n"
        "        float bound_r = max(tp.w, tc.x) + eff_run + 0.05;\n"
        "        if (dot(delta, delta) > bound_r * bound_r) continue;\n"
        "        vec3 t_nrm = (tn.w > 0.5) ? normalize(tn.xyz)\n"
        "                                  : normalize(vec3(tp.x - ((tp.x >= 0.0) ? 0.084 : -0.084), 0.0, tp.z) + vec3(0.0, 0.0, 1e-4));\n"
        "        if (dot(RN, t_nrm) < 0.12) continue;\n"
        "        vec3 ax_v = vec3(0.0, 1.0, 0.0) - t_nrm * t_nrm.y;\n"
        "        if (dot(ax_v, ax_v) < 0.04) ax_v = vec3(0.0, 0.0, 1.0) - t_nrm * t_nrm.z;\n"
        "        ax_v = normalize(ax_v);\n"
        "        vec3 ax_u = normalize(cross(ax_v, t_nrm));\n"
        "        float lx = dot(delta, ax_u), ly = dot(delta, ax_v);\n"
        "        float ca = cos(tc.y), sa = sin(tc.y);\n"
        "        float u = lx * ca - ly * sa;\n"
        "        float v = lx * sa + ly * ca;\n"
        "        float r_x = max(tp.w, 0.004), r_y = max(tc.x, 0.006);\n"
        "        float qx = u / r_x, qy = v / r_y;\n"
        "        float theta = atan(qy, qx);\n"
        "        float harm = 1.0 + 0.13 * sin(theta * 3.0 + tc.w) + 0.08 * cos(theta * 5.0 - tc.w * 1.7)\n"
        "                         + 0.04 * sin(theta * 7.0 + tc.w * 2.3);\n"
        "        float qlen = length(vec2(qx, qy)) / harm;\n"
        "        float min_r = min(r_x, r_y);\n"
        "        float sd = (qlen - 1.0) * min_r + min(0.0005, min_r * 0.08) * edge_noise;\n"
        "        nearest_sd = min(nearest_sd, sd);\n"
        "        float op = 1.0 - smoothstep(-0.0006, 0.0006, sd);\n"
        "        tear_open = max(tear_open, op);\n"
        "        float rim = smoothstep(-0.0005, 0.0009, sd) * (1.0 - smoothstep(0.0014, 0.0056, sd));\n"
        "        tear_rim = max(tear_rim, rim);\n"
        "        if (op > 0.25) {\n"
        "            float st_y = sin(ly * 620.0 + tc.w * 7.0) * sin(ly * 210.0 - tc.w * 3.0);\n"
        "            float strand = smoothstep(0.78, 0.95, st_y) * (1.0 - smoothstep(0.32, 0.95, abs(qx)));\n"
        "            tear_loose = max(tear_loose, strand * 0.82);\n"
        "        }\n"
        "        if (eff_run > 0.005 && abs(ly) < r_y + eff_run) {\n"
        "            float progress = clamp((abs(ly) - r_y * 0.72) / max(eff_run, 0.001), 0.0, 1.0);\n"
        "            float end_taper = 1.0 - smoothstep(0.45, 1.0, progress);\n"
        "            float lad_w = max(0.0022, r_x * 0.58 * (0.35 + 0.65 * end_taper));\n"
        "            if (abs(lx) < lad_w) {\n"
        "                float col_fade = (1.0 - smoothstep(lad_w * 0.28, lad_w, abs(lx))) * end_taper;\n"
        "                float cols = 0.60 + 0.40 * sin(lx * 960.0 + tc.w);\n"
        "                float lad = col_fade * cols * (1.0 - op);\n"
        "                tear_ladder = max(tear_ladder, lad * 0.76);\n"
        "                float rung = smoothstep(0.38, 0.88, sin(ly * 1450.0 + tc.w)) * col_fade * (1.0 - op);\n"
        "                tear_strands = max(tear_strands, rung * 0.55);\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "    if (u_tear_count > 0 && nearest_sd > -0.0023 && nearest_sd < 0.0008) {\n"
        "        float sdDx = dFdx(nearest_sd), sdDy = dFdy(nearest_sd);\n"
        "        vec2 ew = abs(RN.xz); ew *= ew; ew *= ew;\n"
        "        float esum = ew.x + ew.y; ew /= max(esum, 0.0001);\n"
        "        float upright = smoothstep(0.002, 0.04, esum);\n"
        "        float f_side  = tearEdgeFibrePlane(v_rest.zy, restDx.zy, restDy.zy, nearest_sd, sdDx, sdDy, pixelRatio, ew.x);\n"
        "        float f_front = tearEdgeFibrePlane(v_rest.xy, restDx.xy, restDy.xy, nearest_sd, sdDx, sdDy, pixelRatio, ew.y);\n"
        "        tear_loose = max(tear_loose, clamp((f_side + f_front) * upright, 0.0, 1.0));\n"
        "    }\n"
        "    if (tear_open > 0.5 && tear_loose < 0.015) discard;\n"
        "    float intact_knit = 1.0 - clamp(tear_ladder * 1.4, 0.0, 1.0);\n"
        "    vec3 T_yarn = sFrame.xyz;\n"
        "    vec3 B_yarn = normalize(cross(N, T_yarn));\n"
        "    vec3 fibreN = normalize(N - knit.gradient * intact_knit);\n"
        "    float knit_cov = knit.coverage * intact_knit;\n"
        "    float knit_sheen = mix(1.0, knit.sheen, intact_knit);\n"
        "    float ndv = abs(dot(N, V));\n"
        "    float path = fabricOpticalPath(ndv);\n"
        "    float thickness = clamp(u_stocking_cfg.y, 0.0, 1.0);\n"
        "    float d_top = top_y - ry;\n"
        "    float knee_mask = exp(-pow((ry - 0.495) / 0.075, 2.0));\n"
        "    float upper = smoothstep(top_y - 0.08, top_y - 0.035, ry) * smoothstep(0.76, 0.90, top_y);\n"
        "    float band = smoothstep(top_y - 0.028, top_y - 0.014, ry);\n"
        "    float toes = smoothstep(0.082, 0.112, rz) * (1.0 - smoothstep(0.032, 0.065, ry));\n"
        "    float heel = smoothstep(-0.018, -0.042, rz) * (1.0 - smoothstep(0.055, 0.115, ry));\n"
        "    float base_d = mix(0.16, 0.94, pow(max(thickness, 1e-4), 0.80)) * (1.0 - 0.12 * knee_mask);\n"
        "    float density = mix(base_d, max(base_d, 0.78), upper * 0.28);\n"
        "    /* Pantyhose 2.0 / Velvet Tights: 3.6cm ribbed elastic waistband, center pelvic seam & control-top brief */\n"
        "    float ph_waistband = 0.0, ph_seam = 0.0, ph_brief = 0.0, ph_rib_v = 0.0;\n"
        "    if (is_pantyhose || is_velvet_tights || is_fishnet_tights) {\n"
        "        float wb = smoothstep(-0.002, 0.003, d_top) * (1.0 - smoothstep(0.033, 0.039, d_top));\n"
        "        float u_waist = atan(rz, rx) * 0.15915494 + 0.5;\n"
        "        float wb_rib = 0.5 + 0.5 * cos(u_waist * 168.0 * 3.14159265);\n"
        "        float wb_hem = 1.0 - smoothstep(0.0012, 0.0028, abs(d_top - 0.0355));\n"
        "        float wb_top = 1.0 - smoothstep(0.0010, 0.0024, abs(d_top - 0.0025));\n"
        "        ph_waistband = wb;\n"
        "        ph_rib_v = wb * (wb_rib - 0.5);\n"
        "        /* Arched control-top / T-crotch reinforced brief zone */\n"
        "        float y_brief = 0.768 + 0.052 * smoothstep(0.018, 0.145, abs(rx));\n"
        "        ph_brief = smoothstep(y_brief - 0.008, y_brief + 0.010, ry) * (1.0 - wb * 0.85);\n"
        "        float brief_seam = (1.0 - smoothstep(0.0009, 0.0026, abs(ry - y_brief))) * smoothstep(0.010, 0.025, d_top) * 0.78;\n"
        "        /* Refined center front/back vertical pelvic flatlock seam strictly ABOVE crotch apex (y >= 0.812) */\n"
        "        float center_seam = (1.0 - smoothstep(0.0009, 0.0025, abs(rx))) * smoothstep(0.812, 0.832, ry) * (1.0 - wb * 0.35) * 0.72;\n"
        "        ph_seam = clamp(max(max(brief_seam, center_seam), max(wb_hem, wb_top)), 0.0, 1.0);\n"
        "        density = mix(density, max(density, 0.78), ph_brief * 0.50);\n"
        "        density = mix(density, 0.96, wb * 0.90);\n"
        "        density = mix(density, 0.94, ph_seam * 0.72);\n"
        "        fibreN = normalize(fibreN + B_yarn * (sin(u_waist * 168.0 * 3.14159265) * 0.18 * wb));\n"
        "    }\n"
        "    if (lace_band > 0.005 || lace_emb > 0.005) {\n"
        "        /* Sheer micro-tulle lace cuff background with crisp high-density floral embroidery & scalloped rim */\n"
        "        float tulle_d = mix(base_d * 0.68, base_d * 0.92, lace_tulle);\n"
        "        density = mix(density, tulle_d, lace_band);\n"
        "        density = mix(density, 0.96, lace_emb);\n"
        "    } else if (!is_pantyhose && !is_cotton && !is_slouch && !is_velvet && !is_fishnet_tights) {\n"
        "        density = mix(density, max(density, 0.95), band * 0.88);\n"
        "    }\n"
        "    density = mix(density, max(density, 0.94), cuff * (is_cotton || is_slouch ? 0.30 : 0.82));\n"
        "    density = mix(density, max(density, 0.62), toes * 0.55);\n"
        "    /* Clamped >=1.0 stretch dilation (matches fabric-tear.vercel.app: never <1.0 compression streaks!) */\n"
        "    float rest_area = length(cross(restDx, restDy));\n"
        "    float world_area = length(cross(worldDx, worldDy));\n"
        "    float pose_dil = 1.0 + clamp(world_area / max(rest_area, 1e-10) - 1.0, 0.0, 0.80) * 0.40;\n"
        "    float area_ratio = clamp(pose_dil + v_pull_info.x * 1.15, 1.0, 3.20);\n"
        "    float net_sheen_boost = 1.0;\n"
        "    float leg_zone = smoothstep(0.105, 0.125, ry);\n"
        "    float fishnet_cord = 1.0;\n"
        "    float cotton_stripe = 0.0, cotton_welt = 0.0, cotton_rib_n = 0.0;\n"
        "    float slouch_trough = 0.0, slouch_crest = 0.0;\n"
        "    if (is_fishnet) {\n"
        "        /* Seamless 360-deg conformal cylindrical knotted diamond fishnet (22 loops aligned to 22 lace arches, zero 45-deg ghosting!) */\n"
        "        float u_f = fract(u_circ + 0.5) * 22.0;\n"
        "        float v_f = 51.25 * log(1.0 + 1.647 * max(ry, 0.0));\n"
        "        float p1 = fract(u_f + v_f) - 0.5;\n"
        "        float p2 = fract(u_f - v_f) - 0.5;\n"
        "        float dv_dy = 51.25 * 1.647 / (1.0 + 1.647 * max(ry, 0.0));\n"
        "        float duf_x = duc_dx * 22.0, duf_y = duc_dy * 22.0;\n"
        "        float dvf_x = restDx.y * dv_dy, dvf_y = restDy.y * dv_dy;\n"
        "        float aa1 = clamp((abs(duf_x + dvf_x) + abs(duf_y + dvf_y)) * 0.85, 0.012, 0.18);\n"
        "        float aa2 = clamp((abs(duf_x - dvf_x) + abs(duf_y - dvf_y)) * 0.85, 0.012, 0.18);\n"
        "        float cord_w = mix(0.044, 0.070, thickness);\n"
        "        float s1 = 1.0 - smoothstep(cord_w, cord_w + aa1, abs(p1));\n"
        "        float s2 = 1.0 - smoothstep(cord_w, cord_w + aa2, abs(p2));\n"
        "        /* Authentic raised woven circular knot beads where the two diagonal cords cross */\n"
        "        float knot_r = length(vec2(p1, p2));\n"
        "        float knot = 1.0 - smoothstep(cord_w * 1.25, cord_w * 1.65 + max(aa1, aa2), knot_r);\n"
        "        float net = clamp(max(max(s1, s2), knot), 0.0, 1.0);\n"
        "        if (is_fishnet_tights) net *= (1.0 - ph_brief * 0.96);\n"
        "        /* 3D tubular cord normal tilt for crisp rounded nylon thread specular */\n"
        "        vec2 cord_g = vec2(p1 * s1 + p2 * s2, p1 * s1 - p2 * s2) / max(cord_w, 0.02);\n"
        "        fibreN = normalize(fibreN + (B_yarn * cord_g.x + T_yarn * cord_g.y) * (0.28 * net));\n"
        "        float foot_cap = clamp(max(toes * 0.92, (1.0 - smoothstep(0.055, 0.088, ry)) * 0.72), 0.0, 1.0);\n"
        "        float tights_solid = is_fishnet_tights ? clamp(max(ph_waistband * 0.96, max(ph_brief * 0.72, ph_seam * 0.92)), 0.0, 1.0) : 0.0;\n"
        "        float cuff_solid = is_fishnet_tights ? 0.0 : max(lace_emb * 0.96, lace_band * 0.28);\n"
        "        fishnet_cord = clamp(max(net, max(tights_solid, max(cuff_solid, foot_cap))), 0.0, 1.0);\n"
        "        net_sheen_boost = mix(0.20, 1.40 + 0.35 * knot, net);\n"
        "        density = mix(0.012, 0.95, fishnet_cord);\n"
        "    } else if (is_ribbed) {\n"
        "        float rib_lod = (1.0 - smoothstep(0.08, 0.35, uc_fw * 176.0)) * leg_zone;\n"
        "        float rib_ph = u_circ * 276.46015;\n"
        "        float rib = 0.5 + 0.5 * sin(rib_ph);\n"
        "        float r_welt = smoothstep(-0.002, 0.004, d_top) * (1.0 - smoothstep(0.026, 0.032, d_top));\n"
        "        float r_stitch = (1.0 - smoothstep(0.0008, 0.0020, abs(d_top - 0.029))) * 0.85;\n"
        "        density = clamp(density + (rib - 0.5) * 0.22 * rib_lod + r_welt * 0.16 + r_stitch * 0.14, 0.12, 0.98);\n"
        "        fibreN = normalize(fibreN + B_yarn * (cos(rib_ph) * (0.22 + 0.12 * r_welt) * rib_lod));\n"
        "    } else if (is_cotton) {\n"
        "        /* Combed Cotton Sock: opaque matte knit + 4.4cm 1x1 ribbed welt cuff with 2 classic academy stripes */\n"
        "        density = mix(0.955, 0.988, max(thickness, 0.5));\n"
        "        cotton_welt = smoothstep(-0.002, 0.004, d_top) * (1.0 - smoothstep(0.041, 0.047, d_top));\n"
        "        float rib_lod = (1.0 - smoothstep(0.08, 0.36, uc_fw * 110.0)) * leg_zone;\n"
        "        float c_rib_ph = u_circ * 603.18579; /* 96 bold 1x1 knit ribs */\n"
        "        float c_rib = 0.5 + 0.5 * cos(c_rib_ph);\n"
        "        float jersey = 0.5 + 0.5 * sin(u_circ * 1130.0) * sin(ry * 1650.0);\n"
        "        cotton_rib_n = mix((jersey - 0.5) * 0.12, (c_rib - 0.5) * 0.42, cotton_welt);\n"
        "        fibreN = normalize(fibreN + B_yarn * (sin(c_rib_ph) * (0.08 + 0.32 * cotton_welt) * rib_lod));\n"
        "        float s1 = smoothstep(0.0125, 0.0140, d_top) * (1.0 - smoothstep(0.0185, 0.0200, d_top));\n"
        "        float s2 = smoothstep(0.0245, 0.0260, d_top) * (1.0 - smoothstep(0.0305, 0.0320, d_top));\n"
        "        cotton_stripe = clamp(max(s1, s2), 0.0, 1.0);\n"
        "        float welt_hem = 1.0 - smoothstep(0.0010, 0.0025, abs(d_top - 0.044));\n"
        "        float top_roll = 1.0 - smoothstep(0.0008, 0.0040, d_top);\n"
        "        cotton_rib_n -= (welt_hem * 0.22 + top_roll * 0.25);\n"
        "        net_sheen_boost = 0.12;\n"
        "        area_ratio = 1.0; /* Cotton doesn't sheer out under normal pose stretch */\n"
        "    } else if (is_velvet) {\n"
        "        /* Deep Cut-Pile Velvet Tights */\n"
        "        density = mix(0.80, 0.96, pow(max(thickness, 0.2), 0.7));\n"
        "        float v_cuff = smoothstep(-0.002, 0.004, d_top) * (1.0 - smoothstep(0.034, 0.040, d_top));\n"
        "        float v_hem = 1.0 - smoothstep(0.0010, 0.0026, abs(d_top - 0.0365));\n"
        "        density = mix(density, 0.97, max(v_cuff * 0.75, max(ph_brief * 0.55, max(v_hem, ph_seam))));\n"
        "        net_sheen_boost = 0.22;\n"
        "    } else if (is_slouch) {\n"
        "        /* Chunky 2x2 Cable/Rib Knit Slouch Socks with horizontal accordion folds */\n"
        "        density = 0.985;\n"
        "        float rib_lod = (1.0 - smoothstep(0.08, 0.36, uc_fw * 64.0)) * leg_zone;\n"
        "        float s_rib_ph = u_circ * 326.7256; /* 52 chunky 2x2 knit columns */\n"
        "        float s_rib = 0.5 + 0.5 * cos(s_rib_ph);\n"
        "        float s_course = 0.5 + 0.5 * cos(ry * 780.0 + 0.6 * sin(s_rib_ph));\n"
        "        float sl_hi = min(top_y - 0.018, 0.52);\n"
        "        float sl_env = smoothstep(0.085, 0.145, ry) * (1.0 - smoothstep(sl_hi - 0.04, sl_hi + 0.01, ry)) * step(0.16, top_y);\n"
        "        float sl_f1 = sin(ry * 116.0 + rx * 14.0);\n"
        "        float sl_f2 = sin(ry * 192.0 + 1.4);\n"
        "        float sl_val = 0.55 * sl_f1 + 0.45 * sl_f2;\n"
        "        float sl_deriv = 0.55 * cos(ry * 116.0 + rx * 14.0) + 0.45 * cos(ry * 192.0 + 1.4);\n"
        "        slouch_trough = clamp((-sl_val) * 0.5 + 0.35, 0.0, 1.0) * sl_env;\n"
        "        slouch_crest  = clamp(( sl_val) * 0.5 + 0.35, 0.0, 1.0) * sl_env;\n"
        "        float sl_welt = smoothstep(-0.002, 0.004, d_top) * (1.0 - smoothstep(0.032, 0.038, d_top));\n"
        "        float sl_roll = 1.0 - smoothstep(0.001, 0.0055, d_top);\n"
        "        cotton_rib_n = (s_rib - 0.5) * 0.34 + (s_course - 0.5) * 0.12 - sl_roll * 0.28;\n"
        "        fibreN = normalize(fibreN + B_yarn * (sin(s_rib_ph) * (0.34 + 0.10 * sl_welt) * rib_lod)\n"
        "                                  - T_yarn * (sl_deriv * 0.36 * sl_env));\n"
        "        net_sheen_boost = 0.10;\n"
        "        area_ratio = 1.0;\n"
        "    } else if (is_garter) {\n"
        "        /* Silk Satin Garter Stockings: glossy sheer silk + lace cuff + opaque satin suspender straps */\n"
        "        net_sheen_boost = 1.85;\n"
        "        if (garter_strap > 0.05 || garter_clasp > 0.05 || garter_belt > 0.05) {\n"
        "            density = mix(density, 0.96, clamp(max(max(garter_strap, garter_clasp), garter_belt), 0.0, 1.0));\n"
        "        }\n"
        "    }\n"
        "    /* Yarn-loop coverage, material-aware wet translucency/darkening & optical path */\n"
        "    vec3 uColor = pow(max(u_stocking_col.rgb, vec3(0.0)), vec3(2.2));\n"
        "    float luma = dot(uColor, vec3(0.2126, 0.7152, 0.0722));\n"
        "    float paleYarn = smoothstep(0.035, 0.45, luma);\n"
        "    /* Apply classic academy contrast stripes on Combed Cotton welt cuff & subtle heel/toe knit tone */\n"
        "    if (is_cotton) {\n"
        "        vec3 stripeCol = (luma > 0.32) ? vec3(0.045, 0.075, 0.19) : vec3(0.76, 0.78, 0.82);\n"
        "        uColor = mix(uColor, stripeCol, cotton_stripe * 0.92);\n"
        "        uColor = mix(uColor, uColor * 0.92, max(toes, heel) * 0.45);\n"
        "    }\n"
        "    float y_width = (1.0 - sqrt(max(1.0 - density, 0.002))) / sqrt(area_ratio);\n"
        "    float stretched_d = 1.0 - (1.0 - y_width) * (1.0 - y_width);\n"
        "    float a = clamp(stretched_d + stretched_d * (1.0 - stretched_d) * 1.30 * knit_cov, 0.008, 0.985);\n"
        "    /* Material-aware wet alpha: sheer nylon/silk turns translucent on pale yarn; cotton/slouch/velvet STAY OPAQUE! */\n"
        "    if (wet > 0.0001) {\n"
        "        if (is_cotton || is_slouch) {\n"
        "            a = max(a, 0.965);\n"
        "        } else if (is_velvet) {\n"
        "            a = mix(a, min(0.985, a + 0.06), wet);\n"
        "        } else {\n"
        "            a = mix(a, 1.0 - pow(max(1.0 - a, 0.01), 1.5), wet * (1.0 - paleYarn));\n"
        "            a *= (1.0 - 0.40 * wet * paleYarn);\n"
        "        }\n"
        "    }\n"
        "    float intact_a = (is_cotton || is_slouch) ? clamp(a, 0.94, 0.988) : (1.0 - pow(max(1.0 - a, 0.01), path));\n"
        "    a = clamp(intact_a * (1.0 - tear_ladder) + tear_strands * 0.22, 0.0, 0.988);\n"
        "    float piled = 1.0 - pow(max(1.0 - intact_a, 0.005), 1.60);\n"
        "    a = mix(a, max(a, piled), tear_rim);\n"
        "    if (tear_open > 0.5) a = min(0.96, max(0.68, intact_a)) * tear_loose;\n"
        "    else a = max(a, tear_loose * intact_a);\n"
        "    a = mix(a, max(a, 0.92), lace_emb * (1.0 - tear_open));\n"
        "    if (is_garter) {\n"
        "        float g_solid = max(max(garter_strap, garter_clasp), garter_belt);\n"
        "        a = mix(a, 0.96, g_solid * (1.0 - tear_open));\n"
        "    }\n"
        "    a *= edge_aa;\n"
        "    float yarn_h = tear_rim * 1.4 + tear_strands * 0.8 + v_pull_info.y * 0.65 + lace_emb * 1.55 + ph_seam * 0.85;\n"
        "    vec2 yarn_dh = vec2(dFdx(yarn_h), dFdy(yarn_h)) * 0.00022;\n"
        "    if (tear_rim > 0.01 || tear_strands > 0.01 || abs(v_pull_info.y) > 0.01 || lace_emb > 0.01 || ph_seam > 0.01) {\n"
        "        fibreN = packedYarnNormal(fibreN, N, yarn_dh, worldDx, worldDy);\n"
        "    }\n"
        "    float diff = max(dot(fibreN, L), 0.0);\n"
        "    float back_fill = max(dot(fibreN, normalize(vec3(0.8, 1.1, -1.8))), 0.0);\n"
        "    float sheen = fabricSheenOrganizedLobe(fibreN, T_yarn, sFrame.w, L, V, yarnOrg * intact_knit)\n"
        "                * knit_sheen * net_sheen_boost * inversesqrt(max(area_ratio, 1.0));\n"
        "    float blackYarn = 1.0 - smoothstep(0.008, 0.030, luma);\n"
        "    vec3 silkLight = vec3(sheen) * mix(vec3(1.0), vec3(0.70, 0.595, 0.56), blackYarn);\n"
        "    vec3 col = uColor * (0.44 + 0.46 * diff + 0.14 * back_fill) + silkLight;\n"
        "    /* Style-specific physically distinct BRDF shading */\n"
        "    if (is_cotton || is_slouch) {\n"
        "        /* Soft Oren-Nayar / Charlie cotton & chunky wool diffuse + powdery fuzz rim */\n"
        "        float wrap_d = clamp((dot(fibreN, L) + 0.35) / 1.35, 0.0, 1.0);\n"
        "        float fuzz_rim = pow(1.0 - ndv, 2.35) * (0.11 + 0.06 * wrap_d) * (1.0 - 0.85 * wet);\n"
        "        col = uColor * (0.38 + 0.54 * wrap_d + 0.12 * back_fill) + (uColor * 0.55 + vec3(0.18)) * fuzz_rim + silkLight * 0.18;\n"
        "        col *= (1.0 + cotton_rib_n * 0.42);\n"
        "        if (is_slouch) {\n"
        "            col *= (1.0 - 0.34 * slouch_trough + 0.12 * slouch_crest);\n"
        "        }\n"
        "    } else if (is_velvet) {\n"
        "        /* Deep Cut-Pile Ashikhmin/Charlie Velvet: ultra-deep dark core head-on, glowing powdery grazing halo */\n"
        "        float core_depth = mix(0.88, 0.44, pow(ndv, 1.30));\n"
        "        float velvet_halo = pow(1.0 - ndv, 2.15) * (0.46 + 0.36 * diff) * (1.0 - 0.82 * wet);\n"
        "        vec3 pile_tint = mix(uColor * 1.95 + vec3(0.08, 0.075, 0.10), vec3(0.90, 0.88, 0.96), 0.28);\n"
        "        col = uColor * core_depth * (0.38 + 0.52 * diff + 0.14 * back_fill) + pile_tint * velvet_halo + silkLight * 0.25;\n"
        "    } else if (is_garter) {\n"
        "        /* High-luster anisotropic silk satin grazing luster + metallic clasp glint */\n"
        "        float silk_glaze = pow(1.0 - ndv, 2.4) * (0.16 + 0.14 * diff) + pow(max(dot(fibreN, H), 0.0), 36.0) * diff * 0.22;\n"
        "        col += mix(uColor, vec3(0.96, 0.95, 1.0), 0.52) * silk_glaze;\n"
        "        if (garter_clasp > 0.15) {\n"
        "            vec3 metal_c = vec3(0.82, 0.78, 0.72) * (0.45 + 0.65 * diff) + vec3(1.0) * pow(max(dot(N, H), 0.0), 48.0) * 0.65;\n"
        "            col = mix(col, metal_c, smoothstep(0.25, 0.80, garter_clasp) * 0.72);\n"
        "        }\n"
        "    }\n"
        "    /* Pantyhose 2.0 waistband ribbing & crisp flatlock brief/center seam micro-shadow */\n"
        "    if (is_pantyhose || is_velvet_tights || is_fishnet_tights) {\n"
        "        col *= (1.0 + ph_rib_v * 0.24 - ph_seam * 0.24 - ph_waistband * 0.08);\n"
        "    }\n"
        "    float darkFibre = 1.0 - smoothstep(0.03, 0.20, luma);\n"
        "    float relief = 0.08 * darkFibre * (0.70 * (diff - max(dot(N, L), 0.0)) +\n"
        "                   0.30 * (pow(max(dot(fibreN, H), 0.0), 4.0) - pow(max(dot(N, H), 0.0), 4.0)));\n"
        "    col *= 1.0 - min(0.18, max(-relief, 0.0) * 16.0);\n"
        "    col += vec3(max(relief, 0.0));\n"
        "    /* Material-aware wet fabric optical response */\n"
        "    if (wet > 0.0001) {\n"
        "        if (is_cotton || is_slouch) {\n"
        "            /* Porous hydrophilic cotton/knit: strong classic dark wet blotches, soft damp satin (not plastic!) */\n"
        "            float wet_dark = mix(0.50, 0.56, paleYarn) + (is_slouch ? slouch_trough * 0.14 : 0.0);\n"
        "            col *= (1.0 - clamp(wet_dark, 0.0, 0.68) * wet);\n"
        "            if (tear_open < 0.5) col += wetFabricReflection(fibreN, L, V, wet) * 0.34;\n"
        "        } else if (is_velvet) {\n"
        "            /* Velvet wet patches flatten pile (halo already suppressed above) + glossy clearcoat wet reflection */\n"
        "            col *= (1.0 - 0.44 * wet);\n"
        "            if (tear_open < 0.5) {\n"
        "                col += wetFabricReflection(N, L, V, wet) * 1.45;\n"
        "                col += vec3(0.95, 0.96, 1.0) * pow(max(dot(N, H), 0.0), 56.0) * diff * wet * 0.28;\n"
        "            }\n"
        "        } else if (is_fishnet) {\n"
        "            /* Fishnet: liquid sheen beads brightly along raised diamond cords */\n"
        "            col *= 1.0 - 0.36 * wet;\n"
        "            if (tear_open < 0.5) col += wetFabricReflection(N, L, V, wet) * (0.45 + 1.25 * fishnet_cord);\n"
        "        } else {\n"
        "            col *= 1.0 - mix(0.42, 0.10, paleYarn) * wet;\n"
        "            col -= silkLight * wet * 0.30;\n"
        "            col = max(col, vec3(0.0));\n"
        "            if (tear_open < 0.5) col += wetFabricReflection(N, L, V, wet) * (is_garter ? 1.35 : 1.0);\n"
        "        }\n"
        "    }\n"
        "    col = mix(col, uColor * 0.80, min(0.5, tear_strands * 0.25));\n"
        "    col = (col - silkLight * tear_rim * 0.65) * (1.0 - tear_rim * 0.16);\n"
        "    if (!is_cotton && !is_slouch && !is_pantyhose) {\n"
        "        col *= (1.0 - cuff * 0.18 * (0.5 + 0.5 * sin(ry * 260.0)));\n"
        "    }\n"
        "    col = max(col, vec3(0.0));\n"
        "    /* Pooled free-liquid & 3D beaded droplet meniscus overlay (supported only by intact fabric) */\n"
        "    vec4 out_premul = vec4(col * a, clamp(a, 0.0, 0.988));\n"
        "    if (film_norm > 0.008 && tear_open < 0.5) {\n"
        "        float visc_n = clamp(fd_mouth.w, 0.0, 1.0);\n"
        "        float depth = film_norm * max(u_wet_cfg.z, 0.0022) * mix(1.0, 1.50, visc_n);\n"
        "        float fcov = smoothstep(0.00001, 0.00007, depth) * edge_aa;\n"
        "        if (is_fishnet) fcov *= (0.35 + 0.65 * fishnet_cord);\n"
        "        float gmag = length(film_grad) * 2.38;\n"
        "        float s_bulge = mix(2.25, 3.15, visc_n);\n"
        "        vec3 n_film = normalize(N - B_yarn * (film_grad.x * s_bulge) - T_yarn * (film_grad.y * s_bulge));\n"
        "        /* Delicate contact-line ambient occlusion shadow right around bulging 3D bead rims */\n"
        "        float ao_rim = smoothstep(0.14, 0.58, gmag) * (1.0 - smoothstep(0.55, 0.95, film_norm)) * mix(0.20, 0.34, visc_n) * fcov;\n"
        "        out_premul.rgb *= (1.0 - ao_rim);\n"
        "        vec3 liqTint = pow(max(u_liquid_col.rgb, vec3(0.0)), vec3(2.2));\n"
        "        vec4 liq = shadeLiquidInterface(n_film, N, V, L, vec3(0.0, 1.0, 0.0), liqTint, u_liquid_col.a, depth, gmag);\n"
        "        float la = clamp(liq.a * fcov, 0.0, 0.97);\n"
        "        out_premul.rgb = liq.rgb * la + out_premul.rgb * (1.0 - la);\n"
        "        out_premul.a   = la + out_premul.a * (1.0 - la);\n"
        "    }\n"
        "    frag_color = vec4(out_premul.rgb, clamp(out_premul.a, 0.0, 0.988));\n"
        "}\n";
    static const char *const VS_LIQ_DROP =
        "layout(location=0) in vec3 a_pos;\n"
        "layout(location=1) in vec2 a_uv;\n"
        "layout(location=2) in float a_alpha;\n"
        "out vec2 v_uv;\n"
        "out float v_alpha;\n"
        "void main() {\n"
        "    v_uv = a_uv;\n"
        "    v_alpha = a_alpha;\n"
        "    gl_Position = g_proj * (g_view * vec4(a_pos, 1.0));\n"
        "}\n";
    static const char *const FS_LIQ_DROP =
        "uniform vec4 u_liquid_col;\n"
        "in vec2 v_uv;\n"
        "in float v_alpha;\n"
        "layout(location=0) out vec4 frag_color;\n"
        "void main() {\n"
        "    /* Teardrop lens SDF in [-1,1]^2: plump lower bulb (y<0), tapered upper tail (y>0) */\n"
        "    float y = v_uv.y;\n"
        "    float taper = (y > 0.0) ? (1.0 - 0.52 * y) : 1.0;\n"
        "    vec2 q = vec2(v_uv.x / max(taper, 0.28), y);\n"
        "    float r2 = dot(q, q);\n"
        "    if (r2 >= 1.0) discard;\n"
        "    float z = sqrt(1.0 - r2);\n"
        "    vec3 N = normalize(vec3(q.x, q.y, z));\n"
        "    vec3 L = normalize(vec3(0.35, 0.65, 0.68));\n"
        "    vec3 H = normalize(L + vec3(0.0, 0.0, 1.0));\n"
        "    float fres = 0.04 + 0.96 * pow(1.0 - z, 3.2);\n"
        "    float spec = pow(max(dot(N, H), 0.0), 64.0) * 1.45;\n"
        "    float caust = pow(max(dot(vec2(-q.x, -q.y), L.xy), 0.0), 2.2) * smoothstep(0.35, 0.92, r2) * (1.0 - u_liquid_col.a * 0.75) * 0.65;\n"
        "    vec3 tint = pow(max(u_liquid_col.rgb, vec3(0.0)), vec3(2.2));\n"
        "    float bodyA = mix(0.24, 0.94, u_liquid_col.a);\n"
        "    float menisc = smoothstep(0.40, 0.92, r2) * (1.0 - smoothstep(0.90, 1.0, r2));\n"
        "    float a = clamp((bodyA * z + fres * 0.78 + spec * 0.65 + caust * 0.5 + menisc * 0.38) * smoothstep(1.0, 0.76, r2) * v_alpha, 0.0, 0.97);\n"
        "    vec3 col = tint * (0.42 + 0.46 * max(dot(N, L), 0.0)) * bodyA * (1.0 - menisc * 0.42) + vec3(1.0, 0.98, 0.96) * (fres * 0.68 + spec + caust);\n"
        "    frag_color = vec4(col * a, a);\n"
        "}\n";
    const struct { GLenum t; int n; const char *lbl; const char *p[5]; } S[24] = {
        {GL_VERTEX_SHADER,   4, "vs_surf",  {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_VS_ATTRIBS, ROBIN_GL_VS_SURFACE, NULL}},
        {GL_VERTEX_SHADER,   4, "vs_shell", {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_VS_ATTRIBS, ROBIN_GL_VS_SHELL, NULL}},
        {GL_VERTEX_SHADER,   4, "vs_shad",  {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_VS_ATTRIBS, ROBIN_GL_VS_SHADOW, NULL}},
        {GL_VERTEX_SHADER,   3, "vs_floor", {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_VS_FLOOR, NULL, NULL}},
        {GL_VERTEX_SHADER,   2, "vs_full",  {h, ROBIN_GL_VS_FULL, NULL, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 5, "fs_body",  {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, ROBIN_GL_FS_BODY}},
        {GL_FRAGMENT_SHADER, 5, "fs_face",  {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, ROBIN_GL_FS_FACE}},
        {GL_FRAGMENT_SHADER, 5, "fs_eye",   {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, ROBIN_GL_FS_EYE}},
        {GL_FRAGMENT_SHADER, 5, "fs_out",   {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, ROBIN_GL_FS_OUTLINE}},
        {GL_FRAGMENT_SHADER, 2, "fs_shad",  {h, ROBIN_GL_FS_SHADOW, NULL, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 3, "fs_floor", {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_FLOOR, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 2, "fs_res",   {h, ROBIN_GL_FS_RESOLVE, NULL, NULL, NULL}},
        {GL_VERTEX_SHADER,   3, "vs_feet",  {h, ROBIN_GL_UBO_FRAME, VS_FEET, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 5, "fs_feet",  {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, FS_FEET}},
        {GL_VERTEX_SHADER,   3, "vs_fshd",  {h, ROBIN_GL_UBO_FRAME, VS_FEET_SHADOW, NULL, NULL}},
        {GL_VERTEX_SHADER,   3, "vs_fshl",  {h, ROBIN_GL_UBO_FRAME, VS_FEET_SHELL, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 5, "fs_fout",  {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, FS_FEET_OUTLINE}},
        {GL_FRAGMENT_SHADER, 2, "fs_norm",  {h, ROBIN_GL_FS_NORM, NULL, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 5, "fs_bbody", {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, FS_BARE_BODY}},
        {GL_VERTEX_SHADER,   3, "vs_stock", {h, ROBIN_GL_UBO_FRAME, VS_STOCKING, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 3, "fs_stock", {h, ROBIN_GL_UBO_FRAME, FS_STOCKING, NULL, NULL}},
        {GL_VERTEX_SHADER,   3, "vs_bbody", {h, ROBIN_GL_UBO_FRAME, VS_BARE_BODY, NULL, NULL}},
        {GL_VERTEX_SHADER,   3, "vs_ldrop", {h, ROBIN_GL_UBO_FRAME, VS_LIQ_DROP, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 2, "fs_ldrop", {h, FS_LIQ_DROP, NULL, NULL, NULL}}
    };
    static const struct { int vs, fs; const char *lbl; } P[P_COUNT] = {
        {2,9,"shadow"}, {3,10,"floor"}, {0,5,"body"}, {0,6,"face"}, {0,7,"eye"}, {1,8,"outline"}, {4,11,"resolve"},
        {12,13,"feet"}, {14,9,"feet_shadow"}, {15,16,"feet_outline"}, {12,17,"norm"}, {21,18,"bare_body"},
        {19,20,"stocking"}, {22,23,"liq_drop"}
    };
    GLuint sh[24] = {0}; int rc = -1;
    for (int i = 0; i < 24; i++) if (!(sh[i] = compile_sh(S[i].t, S[i].p, S[i].n, S[i].lbl, err, el))) goto end;
    for (int i = 0; i < P_COUNT; i++) if (!(d->prog[i] = link_prog(sh[P[i].vs], sh[P[i].fs], P[i].lbl, err, el))) goto end;
    d->loc_taps_body         = glGetUniformLocation(d->prog[P_BODY], "u_shadow_taps");
    d->loc_body_wet          = glGetUniformLocation(d->prog[P_BODY], "t_wet");
    d->loc_body_liq          = glGetUniformLocation(d->prog[P_BODY], "u_liquid_col");
    d->loc_body_wcfg         = glGetUniformLocation(d->prog[P_BODY], "u_wet_cfg");
    d->loc_face_wet          = glGetUniformLocation(d->prog[P_FACE], "t_wet");
    d->loc_face_liq          = glGetUniformLocation(d->prog[P_FACE], "u_liquid_col");
    d->loc_face_wcfg         = glGetUniformLocation(d->prog[P_FACE], "u_wet_cfg");
    d->loc_taps_outline      = glGetUniformLocation(d->prog[P_OUTLINE], "u_shadow_taps");
    d->loc_outline_is_face   = glGetUniformLocation(d->prog[P_OUTLINE], "u_is_face");
    d->loc_resolve           = glGetUniformLocation(d->prog[P_RESOLVE], "u_resolve");
    d->loc_resolve_so        = glGetUniformLocation(d->prog[P_RESOLVE], "u_so");
    d->loc_resolve_norm      = glGetUniformLocation(d->prog[P_RESOLVE], "t_norm");
    d->loc_resolve_pfx       = glGetUniformLocation(d->prog[P_RESOLVE], "u_post_fx");
    d->loc_taps_feet         = glGetUniformLocation(d->prog[P_FEET], "u_shadow_taps");
    d->loc_feet_wet          = glGetUniformLocation(d->prog[P_FEET], "t_wet");
    d->loc_feet_liq          = glGetUniformLocation(d->prog[P_FEET], "u_liquid_col");
    d->loc_feet_wcfg         = glGetUniformLocation(d->prog[P_FEET], "u_wet_cfg");
    d->loc_taps_feet_outline = glGetUniformLocation(d->prog[P_FEET_OUTLINE], "u_shadow_taps");
    d->loc_taps_bare_body    = glGetUniformLocation(d->prog[P_BARE_BODY], "u_shadow_taps");
    d->loc_bbody_wet         = glGetUniformLocation(d->prog[P_BARE_BODY], "t_wet");
    d->loc_bbody_liq         = glGetUniformLocation(d->prog[P_BARE_BODY], "u_liquid_col");
    d->loc_bbody_wcfg        = glGetUniformLocation(d->prog[P_BARE_BODY], "u_wet_cfg");
    d->loc_drop_liq          = glGetUniformLocation(d->prog[P_LIQ_DROP], "u_liquid_col");
    d->loc_stocking_cfg      = glGetUniformLocation(d->prog[P_STOCKING], "u_stocking_cfg");
    d->loc_stocking_col      = glGetUniformLocation(d->prog[P_STOCKING], "u_stocking_col");
    d->loc_stocking_knit     = glGetUniformLocation(d->prog[P_STOCKING], "t_knit");
    d->loc_stocking_wet      = glGetUniformLocation(d->prog[P_STOCKING], "t_wet");
    d->loc_liquid_col        = glGetUniformLocation(d->prog[P_STOCKING], "u_liquid_col");
    d->loc_wet_cfg           = glGetUniformLocation(d->prog[P_STOCKING], "u_wet_cfg");
    d->loc_tear_count        = glGetUniformLocation(d->prog[P_STOCKING], "u_tear_count");
    for (int ti = 0; ti < 12; ti++) {
        char ubuf[32];
        snprintf(ubuf, sizeof(ubuf), "u_tear_pos[%d]", ti);
        d->loc_tear_pos[ti] = glGetUniformLocation(d->prog[P_STOCKING], ubuf);
        snprintf(ubuf, sizeof(ubuf), "u_tear_cfg[%d]", ti);
        d->loc_tear_cfg[ti] = glGetUniformLocation(d->prog[P_STOCKING], ubuf);
        snprintf(ubuf, sizeof(ubuf), "u_tear_nrm[%d]", ti);
        d->loc_tear_nrm[ti] = glGetUniformLocation(d->prog[P_STOCKING], ubuf);
    }
    d->loc_pull_anchor = glGetUniformLocation(d->prog[P_STOCKING], "u_pull_anchor");
    d->loc_pull_disp   = glGetUniformLocation(d->prog[P_STOCKING], "u_pull_disp");
    d->loc_pull_nrm    = glGetUniformLocation(d->prog[P_STOCKING], "u_pull_nrm");
    d->loc_phys_cfg    = glGetUniformLocation(d->prog[P_STOCKING], "u_phys_cfg");
    rc = 0;
end:
    for (int i = 0; i < 24; i++) if (sh[i]) glDeleteShader(sh[i]);
    return rc;
}

static GLuint make_buf(GLenum target, GLsizeiptr sz, const void *data, GLenum usage)
{
    GLuint b = 0; glGenBuffers(1, &b); glBindBuffer(target, b); glBufferData(target, sz, data, usage); glBindBuffer(target, 0); return b;
}

static void setup_mesh_vao(GLuint vao, GLuint vb_static, GLuint vb_dyn, GLuint vb_rest, GLuint ib)
{
    static const struct { GLuint loc; GLint n; GLsizei st; uintptr_t off; } A[11] = {
        {0,2,64,0},{1,2,64,8},{2,4,64,16},{3,4,64,32},{4,4,64,48},
        {5,3,52,0},{6,3,52,12},{7,4,52,24},{8,3,52,40},
        {9,3,24,0},{10,3,24,12}
    };
    glBindVertexArray(vao); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
    for (int i = 0; i < 11; i++) {
        if (i == 0) glBindBuffer(GL_ARRAY_BUFFER, vb_static);
        else if (i == 5) glBindBuffer(GL_ARRAY_BUFFER, vb_dyn);
        else if (i == 9) glBindBuffer(GL_ARRAY_BUFFER, vb_rest);
        glEnableVertexAttribArray(A[i].loc);
        glVertexAttribPointer(A[i].loc, A[i].n, GL_FLOAT, GL_FALSE, A[i].st, (const void *)A[i].off);
    }
    glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
}

static int v2_native_keep(uint32_t vt)
{
    uint32_t lo = 0, hi = ROBIN_V2_NATIVE_KEEP_N;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        uint32_t v = (uint32_t)ROBIN_V2_NATIVE_KEEP_VT[mid];
        if (v == vt) return 1;
        if (v < vt) lo = mid + 1;
        else hi = mid;
    }
    return 0;
}

static inline int v2_tri_bit(const uint8_t *bits, uint32_t gt)
{
    if (gt >= ROBIN_V2_OUTFIT_NTRIS) return 0;
    return (bits[gt >> 3] >> (gt & 7u)) & 1;
}

static void build_outfit_ibs(const BodyPack *pk, const GeomScene *sc, uint32_t sh_alloc,
                             uint32_t *ib_cpu, uint32_t *sh_cpu, uint8_t *vt_ok,
                             int keep_skirt, int keep_outer, int keep_shoe,
                             GLuint *out_ib, GLuint *out_sh)
{
    size_t nv = pk->n_verts;
    memset(vt_ok, 0, nv);
    for (uint32_t m = 0; m < pk->n_meshes; m++) {
        const BodyMesh *me = &pk->meshes[m];
        for (uint32_t k = 0; k < me->n_tris * 3; k++) ib_cpu[me->tri0 * 3 + k] = pk->tris[me->tri0 * 3 + k] + me->vert0;
    }
    for (uint32_t t = 0; t < pk->n_tris; t++) {
        uint32_t i0 = ib_cpu[3 * t], i1 = ib_cpu[3 * t + 1], i2 = ib_cpu[3 * t + 2];
        int keep = (v2_native_keep(i0) && v2_native_keep(i1) && v2_native_keep(i2));
        if (!keep && keep_skirt && v2_tri_bit(ROBIN_V2_TRI_SKIRT_BITS, t)) keep = 1;
        if (!keep && keep_outer && v2_tri_bit(ROBIN_V2_TRI_OUTER_BITS, t)) keep = 1;
        if (!keep && keep_shoe  && v2_tri_bit(ROBIN_V2_TRI_SHOE_BITS,  t)) keep = 1;
        if (keep) {
            if (i0 < nv) vt_ok[i0] = 1;
            if (i1 < nv) vt_ok[i1] = 1;
            if (i2 < nv) vt_ok[i2] = 1;
        } else {
            ib_cpu[3 * t + 1] = i0; ib_cpu[3 * t + 2] = i0;
        }
    }
    uint32_t n_sh = geom_count_shell_indices(pk);
    if (n_sh > 0) {
        geom_pack_shell_ib(pk, sh_cpu);
        for (int s_i = 0; s_i < sc->n_slots; s_i++) {
            const SlotDraw *sd = &sc->slots[s_i];
            if (sd->pass) for (uint32_t k = 0; k < sd->index_count; k++) sh_cpu[sd->index_start + k] += (uint32_t)sd->base_vertex;
        }
        for (uint32_t t = 0; t + 2 < n_sh; t += 3) {
            uint32_t i0 = sh_cpu[t], i1 = sh_cpu[t + 1], i2 = sh_cpu[t + 2];
            if (!(i0 < nv && i1 < nv && i2 < nv && vt_ok[i0] && vt_ok[i1] && vt_ok[i2])) {
                sh_cpu[t + 1] = i0; sh_cpu[t + 2] = i0;
            }
        }
    }
    *out_ib = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)pk->n_tris * 3 * sizeof(uint32_t)), ib_cpu, GL_STATIC_DRAW);
    *out_sh = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)sh_alloc * sizeof(uint32_t)), sh_cpu, GL_STATIC_DRAW);
}


static GLuint create_knit_texture(const RobinGpuCaps *caps)
{
    /* 2K (2048x2048) procedural anisotropic micro-knit texture with 32x24 staggered V-loops
     * and deterministic 1.2% per-cell organic jitter (seamless periodic wrap). */
    const int N = 2048;
    uint8_t *rgba = (uint8_t *)malloc((size_t)N * N * 4);
    if (!rgba) return 0;
    const int TILES_U = 32, TILES_V = 24;
    const float tiles_u = (float)TILES_U, tiles_v = (float)TILES_V;
    for (int y = 0; y < N; y++) {
        float v = ((float)y + 0.5f) / (float)N * tiles_v;
        int row_i = (int)floorf(v);
        int row_w = ((row_i % TILES_V) + TILES_V) % TILES_V;
        float fv_base = v - (float)row_i - 0.5f;
        float row_off = (row_w & 1) ? 0.5f : 0.0f;
        for (int x = 0; x < N; x++) {
            float u = ((float)x + 0.5f) / (float)N * tiles_u + row_off;
            int col_i = (int)floorf(u);
            int col_w = ((col_i % TILES_U) + TILES_U) % TILES_U;
            uint32_t hcell = (uint32_t)(col_w * 73856093u ^ row_w * 19349663u);
            hcell ^= hcell >> 13; hcell *= 1274126177u; hcell ^= hcell >> 16;
            float jx = (((float)(hcell & 255u) / 255.0f) - 0.5f) * 0.024f;
            float jy = (((float)((hcell >> 8) & 255u) / 255.0f) - 0.5f) * 0.024f;
            float fu = (u - (float)col_i - 0.5f) + jx;
            float fv = fv_base + jy;
            /* Two interlocking V-loop nylon yarn arms per cell */
            float h = 0.0f, gx = 0.0f, gy = 0.0f, sheen = 0.15f;
            const float arms[2][4] = {
                { -0.27f, 0.62f, 0.125f, 1.0f },
                {  0.27f, 0.58f, 0.125f, 1.0f }
            };
            for (int a = 0; a < 2; a++) {
                float sx = arms[a][0], sy = arms[a][1], rad = arms[a][2];
                float qx = fu, qy = fv + 0.31f;
                float l2 = sx * sx + sy * sy;
                float t = (qx * sx + qy * sy) / l2;
                if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
                float dx = qx - sx * t, dy = qy - sy * t;
                float d2 = dx * dx + dy * dy;
                float r2 = rad * rad;
                if (d2 < r2) {
                    float one = 1.0f - d2 / r2;
                    float prof = one * one * one;
                    float dprof = -6.0f * one * one / r2;
                    /* Subtle micro-twist filament ripple along yarn axis */
                    float twist = 1.0f + 0.08f * sinf(t * 25.1327f);
                    h += prof * twist;
                    gx += dprof * dx * twist;
                    gy += dprof * dy * twist;
                    sheen += prof * (0.65f + 0.35f * sinf(t * 3.14159f));
                }
            }
            /* Horizontal cross-course loop bridge */
            {
                float dy = fv_base + 0.34f;
                float r2 = 0.085f * 0.085f;
                if (dy * dy < r2) {
                    float one = 1.0f - (dy * dy) / r2;
                    float prof = 0.52f * one * one;
                    h += prof;
                    gy += -2.08f * one * dy / r2;
                    sheen += prof * 0.45f;
                }
            }
            float nx = -gx * 0.22f, ny = -gy * 0.22f, nz = 1.0f;
            float inv = 1.0f / sqrtf(nx * nx + ny * ny + nz * nz);
            nx *= inv; ny *= inv; nz *= inv;
            float cov = h; if (cov > 1.0f) cov = 1.0f;
            float sh  = sheen; if (sh > 1.0f) sh = 1.0f;
            size_t idx = ((size_t)y * N + (size_t)x) * 4;
            rgba[idx + 0] = (uint8_t)(int)fminf(255.0f, fmaxf(0.0f, (nx * 0.5f + 0.5f) * 255.0f));
            rgba[idx + 1] = (uint8_t)(int)fminf(255.0f, fmaxf(0.0f, (ny * 0.5f + 0.5f) * 255.0f));
            rgba[idx + 2] = (uint8_t)(int)fminf(255.0f, fmaxf(0.0f, cov * 255.0f));
            rgba[idx + 3] = (uint8_t)(int)fminf(255.0f, fmaxf(0.0f, sh * 255.0f));
        }
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, N, N, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    if (caps && caps->has_aniso && caps->max_aniso > 1.0f) {
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, caps->max_aniso > 8.0f ? 8.0f : caps->max_aniso);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    free(rgba);
    return tex;
}

static void stock_subdiv_free(StockSubdiv *st)
{
    if (!st) return;
    if (st->vao) glDeleteVertexArrays(1, &st->vao);
    if (st->vb_dyn) glDeleteBuffers(1, &st->vb_dyn);
    if (st->vb_rest) glDeleteBuffers(1, &st->vb_rest);
    if (st->ib) glDeleteBuffers(1, &st->ib);
    free(st->src_a); free(st->src_b); free(st->is_bdy); free(st->dyn_cpu); free(st->rest_cpu); free(st->idx_cpu);
    memset(st, 0, sizeof *st);
}

static void stock_subdiv_eval_phong(const float *pa, const float *na, const float *pb, const float *nb,
                                    float out_p[3], float out_n[3])
{
    float mx = 0.5f * (pa[0] + pb[0]), my = 0.5f * (pa[1] + pb[1]), mz = 0.5f * (pa[2] + pb[2]);
    float abx = pb[0] - pa[0], aby = pb[1] - pa[1], abz = pb[2] - pa[2];
    /* Outward-clamped Phong tessellation: smooths convex leg curvature, zero concave clipping */
    float da = -0.5f * (abx * na[0] + aby * na[1] + abz * na[2]);
    float db =  0.5f * (abx * nb[0] + aby * nb[1] + abz * nb[2]);
    if (da < 0.0f) da = 0.0f;
    if (db < 0.0f) db = 0.0f;
    const float alpha = 0.52f;
    out_p[0] = mx + alpha * 0.5f * (da * na[0] + db * nb[0]);
    out_p[1] = my + alpha * 0.5f * (da * na[1] + db * nb[1]);
    out_p[2] = mz + alpha * 0.5f * (da * na[2] + db * nb[2]);
    float nx = na[0] + nb[0], ny = na[1] + nb[1], nz = na[2] + nb[2];
    float nl = sqrtf(nx * nx + ny * ny + nz * nz);
    if (nl > 1e-6f) { out_n[0] = nx / nl; out_n[1] = ny / nl; out_n[2] = nz / nl; }
    else { out_n[0] = na[0]; out_n[1] = na[1]; out_n[2] = na[2]; }
}

static int stock_subdiv_build(StockSubdiv *st, const uint32_t *src_ib, uint32_t n_src_idx,
                              const float *nrest, uint32_t nv_total)
{
    memset(st, 0, sizeof *st);
    if (!src_ib || n_src_idx < 3 || !nrest || nv_total == 0) return -1;
    uint32_t n_tris = n_src_idx / 3;
    /* Open-addressing hash map for original verts and edge midpoints */
    uint32_t max_v = n_tris * 6 + 16;
    uint32_t hcap = 1;
    while (hcap < max_v * 2) hcap <<= 1;
    uint64_t *hkey = (uint64_t *)malloc((size_t)hcap * sizeof(uint64_t));
    uint32_t *hval = (uint32_t *)malloc((size_t)hcap * sizeof(uint32_t));
    uint16_t *hcnt = (uint16_t *)calloc((size_t)hcap, sizeof(uint16_t));
    uint32_t *sa   = (uint32_t *)malloc((size_t)max_v * sizeof(uint32_t));
    uint32_t *sb   = (uint32_t *)malloc((size_t)max_v * sizeof(uint32_t));
    uint8_t  *bdy  = (uint8_t  *)calloc((size_t)max_v, sizeof(uint8_t));
    uint32_t *ib   = (uint32_t *)malloc((size_t)n_tris * 12 * sizeof(uint32_t));
    if (!hkey || !hval || !hcnt || !sa || !sb || !bdy || !ib) {
        free(hkey); free(hval); free(hcnt); free(sa); free(sb); free(bdy); free(ib);
        return -1;
    }
    memset(hkey, 0xFF, (size_t)hcap * sizeof(uint64_t));
    uint32_t nv = 0, ni = 0, hmask = hcap - 1;
    for (uint32_t t = 0; t < n_tris; t++) {
        uint32_t v[3] = { src_ib[3 * t], src_ib[3 * t + 1], src_ib[3 * t + 2] };
        if (v[0] >= nv_total || v[1] >= nv_total || v[2] >= nv_total) continue;
        uint32_t c[3], m[3];
        for (int k = 0; k < 3; k++) {
            uint64_t key = ((uint64_t)v[k] << 32) | (uint64_t)v[k];
            uint32_t h = (uint32_t)((key * 11400714819323198485ULL) >> 32) & hmask;
            while (hkey[h] != UINT64_MAX && hkey[h] != key) h = (h + 1) & hmask;
            if (hkey[h] == UINT64_MAX) {
                hkey[h] = key; hval[h] = nv;
                sa[nv] = v[k]; sb[nv] = v[k];
                c[k] = nv++;
            } else c[k] = hval[h];
        }
        for (int k = 0; k < 3; k++) {
            uint32_t a = v[k], b = v[(k + 1) % 3];
            if (a > b) { uint32_t tmp = a; a = b; b = tmp; }
            uint64_t key = ((uint64_t)a << 32) | (uint64_t)b;
            uint32_t h = (uint32_t)((key * 11400714819323198485ULL) >> 32) & hmask;
            while (hkey[h] != UINT64_MAX && hkey[h] != key) h = (h + 1) & hmask;
            if (hkey[h] == UINT64_MAX) {
                hkey[h] = key; hval[h] = nv; hcnt[h] = 1;
                sa[nv] = a; sb[nv] = b;
                m[k] = nv++;
            } else {
                if (hcnt[h] < 65535) hcnt[h]++;
                m[k] = hval[h];
            }
        }
        /* 4 sub-triangles */
        ib[ni++] = c[0]; ib[ni++] = m[0]; ib[ni++] = m[2];
        ib[ni++] = m[0]; ib[ni++] = c[1]; ib[ni++] = m[1];
        ib[ni++] = m[2]; ib[ni++] = m[1]; ib[ni++] = c[2];
        ib[ni++] = m[0]; ib[ni++] = m[1]; ib[ni++] = m[2];
    }
    for (uint32_t h = 0; h < hcap; h++) {
        if (hkey[h] != UINT64_MAX && hcnt[h] == 1) {
            uint32_t vid = hval[h];
            if (vid < nv && sa[vid] != sb[vid]) bdy[vid] = 1;
        }
    }
    free(hkey); free(hval); free(hcnt);
    if (nv == 0 || ni == 0) { free(sa); free(sb); free(bdy); free(ib); return -1; }

    float *rest = (float *)malloc((size_t)nv * 6 * sizeof(float));
    st->dyn_cpu = (float *)calloc((size_t)nv * 6, sizeof(float));
    if (!rest || !st->dyn_cpu) {
        free(rest); free(st->dyn_cpu); free(sa); free(sb); free(bdy); free(ib);
        memset(st, 0, sizeof *st);
        return -1;
    }
    for (uint32_t i = 0; i < nv; i++) {
        uint32_t a = sa[i], b = sb[i];
        if (a == b) {
            memcpy(rest + 6 * (size_t)i, nrest + 6 * (size_t)a, 6 * sizeof(float));
        } else if (bdy[i]) {
            /* Boundary edge midpoint stays strictly linear to weld watertightly onto bare_feet! */
            const float *pa = nrest + 6 * (size_t)a, *pb = nrest + 6 * (size_t)b;
            float *op = rest + 6 * (size_t)i;
            op[0] = 0.5f * (pa[0] + pb[0]); op[1] = 0.5f * (pa[1] + pb[1]); op[2] = 0.5f * (pa[2] + pb[2]);
            float nx = pa[3] + pb[3], ny = pa[4] + pb[4], nz = pa[5] + pb[5];
            float nl = sqrtf(nx * nx + ny * ny + nz * nz);
            if (nl > 1e-6f) { op[3] = nx / nl; op[4] = ny / nl; op[5] = nz / nl; }
            else { op[3] = pa[3]; op[4] = pa[4]; op[5] = pa[5]; }
        } else {
            stock_subdiv_eval_phong(nrest + 6 * (size_t)a, nrest + 6 * (size_t)a + 3,
                                    nrest + 6 * (size_t)b, nrest + 6 * (size_t)b + 3,
                                    rest + 6 * (size_t)i, rest + 6 * (size_t)i + 3);
        }
    }
    st->n_verts = nv;
    st->n_indices = ni;
    st->src_a = sa;
    st->src_b = sb;
    st->is_bdy = bdy;
    st->vb_rest = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)nv * 6 * sizeof(float)), rest, GL_STATIC_DRAW);
    st->vb_dyn  = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)nv * 6 * sizeof(float)), rest, GL_STREAM_DRAW);
    st->ib      = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)ni * sizeof(uint32_t)), ib, GL_STATIC_DRAW);
    st->rest_cpu = rest;
    st->idx_cpu  = ib;

    glGenVertexArrays(1, &st->vao);
    glBindVertexArray(st->vao);
    glBindBuffer(GL_ARRAY_BUFFER, st->vb_dyn);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, (const void *)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 24, (const void *)12);
    glBindBuffer(GL_ARRAY_BUFFER, st->vb_rest);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 24, (const void *)0);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, 24, (const void *)12);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, st->ib);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    st->dyn_dirty = 1;
    return 0;
}

static void stock_subdiv_skin(StockSubdiv *st, const float *dyn_cpu)
{
    if (!st || !st->vao || !st->dyn_cpu || !dyn_cpu || !st->dyn_dirty) return;
    for (uint32_t i = 0; i < st->n_verts; i++) {
        uint32_t a = st->src_a[i], b = st->src_b[i];
        const float *da = dyn_cpu + 13 * (size_t)a;
        if (a == b) {
            memcpy(st->dyn_cpu + 6 * (size_t)i, da, 6 * sizeof(float));
        } else if (st->is_bdy && st->is_bdy[i]) {
            const float *db = dyn_cpu + 13 * (size_t)b;
            float *op = st->dyn_cpu + 6 * (size_t)i;
            op[0] = 0.5f * (da[0] + db[0]); op[1] = 0.5f * (da[1] + db[1]); op[2] = 0.5f * (da[2] + db[2]);
            float nx = da[3] + db[3], ny = da[4] + db[4], nz = da[5] + db[5];
            float nl = sqrtf(nx * nx + ny * ny + nz * nz);
            if (nl > 1e-6f) { op[3] = nx / nl; op[4] = ny / nl; op[5] = nz / nl; }
            else { op[3] = da[3]; op[4] = da[4]; op[5] = da[5]; }
        } else {
            const float *db = dyn_cpu + 13 * (size_t)b;
            stock_subdiv_eval_phong(da, da + 3, db, db + 3,
                                    st->dyn_cpu + 6 * (size_t)i, st->dyn_cpu + 6 * (size_t)i + 3);
        }
    }
    GLsizeiptr sz = (GLsizeiptr)((size_t)st->n_verts * 6 * sizeof(float));
    glBindBuffer(GL_ARRAY_BUFFER, st->vb_dyn);
    glBufferData(GL_ARRAY_BUFFER, sz, NULL, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sz, st->dyn_cpu);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    st->dyn_dirty = 0;
}

static int create_geometry(DrawGL *d, const BodyPack *pk, char *err, size_t el)
{
    size_t nv = pk->n_verts; d->n_verts = pk->n_verts; d->n_shell_idx = geom_count_shell_indices(pk);
    uint32_t sh_alloc = d->n_shell_idx > 0 ? d->n_shell_idx : 3;
    float *sv = (float *)malloc(nv * 16 * sizeof(float));
    d->dyn_cpu = (float *)calloc(nv * 13, sizeof(float));
    uint32_t *ib_cpu = (uint32_t *)malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
    uint32_t *sh_cpu = (uint32_t *)calloc(sh_alloc, sizeof(uint32_t));
    if (!sv || !d->dyn_cpu || !ib_cpu || !sh_cpu) { free(sv); free(ib_cpu); free(sh_cpu); set_err(err, el, "OOM geometry"); return -1; }
    geom_pack_static_vb(pk, sv);
    for (uint32_t m = 0; m < pk->n_meshes; m++) {
        const BodyMesh *me = &pk->meshes[m];
        for (uint32_t k = 0; k < me->n_tris * 3; k++) ib_cpu[me->tri0 * 3 + k] = pk->tris[me->tri0 * 3 + k] + me->vert0;
    }
    if (d->n_shell_idx > 0) {
        geom_pack_shell_ib(pk, sh_cpu);
        for (int s = 0; s < d->sc.n_slots; s++) {
            const SlotDraw *sd = &d->sc.slots[s];
            if (sd->pass) for (uint32_t k = 0; k < sd->index_count; k++) sh_cpu[sd->index_start + k] += (uint32_t)sd->base_vertex;
        }
    }
    /* Cache full IB + per-triangle garment class & centroid Y for ZERO-TEARING whole-triangle peel */
    d->n_full_tris = pk->n_tris;
    d->n_sh_alloc  = sh_alloc;
    d->ib_full_cpu = (uint32_t *)malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
    d->sh_full_cpu = (uint32_t *)malloc((size_t)sh_alloc * sizeof(uint32_t));
    d->ib_peel_cpu = (uint32_t *)malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
    d->sh_peel_cpu = (uint32_t *)malloc((size_t)sh_alloc * sizeof(uint32_t));
    d->tri_garment = (uint8_t *)calloc(pk->n_tris, 1);
    d->tri_cy      = (float *)calloc(pk->n_tris, sizeof(float));
    if (d->ib_full_cpu && d->sh_full_cpu && d->tri_garment && d->tri_cy) {
        memcpy(d->ib_full_cpu, ib_cpu, (size_t)pk->n_tris * 3 * sizeof(uint32_t));
        memcpy(d->sh_full_cpu, sh_cpu, (size_t)sh_alloc * sizeof(uint32_t));
        for (uint32_t t = 0; t < pk->n_tris; t++) {
            uint32_t i0 = ib_cpu[3 * t], i1 = ib_cpu[3 * t + 1], i2 = ib_cpu[3 * t + 2];
            uint32_t p0 = pk->vt_point[i0], p1 = pk->vt_point[i1], p2 = pk->vt_point[i2];
            float cy = 0.0f;
            if (p0 < pk->n_points && p1 < pk->n_points && p2 < pk->n_points) {
                cy = (pk->pt_pos[3 * (size_t)p0 + 1] + pk->pt_pos[3 * (size_t)p1 + 1] + pk->pt_pos[3 * (size_t)p2 + 1]) / 3.0f;
            }
            d->tri_cy[t] = cy;
            if (v2_native_keep(i0) && v2_native_keep(i1) && v2_native_keep(i2)) continue;
            if (v2_tri_bit(ROBIN_V2_TRI_OUTER_BITS, t)) d->tri_garment[t] = 1;
            else if (v2_tri_bit(ROBIN_V2_TRI_SKIRT_BITS, t)) d->tri_garment[t] = 2;
            else if (v2_tri_bit(ROBIN_V2_TRI_SHOE_BITS, t)) d->tri_garment[t] = 3;
        }
        d->ib_peel       = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)pk->n_tris * 3 * sizeof(uint32_t)), d->ib_full_cpu, GL_DYNAMIC_DRAW);
        d->ib_shell_peel = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)sh_alloc * sizeof(uint32_t)), d->sh_full_cpu, GL_DYNAMIC_DRAW);
    }
    d->vb_static = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)(nv * 16 * sizeof(float)), sv, GL_STATIC_DRAW);
    d->vb_dyn    = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)(nv * 13 * sizeof(float)), d->dyn_cpu, GL_STREAM_DRAW);
    d->ib        = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)pk->n_tris * 3 * sizeof(uint32_t)), ib_cpu, GL_STATIC_DRAW);
    d->ib_shell  = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)sh_alloc * sizeof(uint32_t)), sh_cpu, GL_STATIC_DRAW);

    /* Build connected-component shoe & foot-skin masks on Robin_Body_1 (zero jagged ankle cuts, zero barefoot overlap) */
    uint8_t *is_shoe = (uint8_t *)calloc(nv, 1);
    uint8_t *is_foot_skin = (uint8_t *)calloc(nv, 1);
    uint8_t *is_foot_skin_body = (uint8_t *)calloc(nv, 1);
    if (is_shoe && is_foot_skin && is_foot_skin_body && pk->n_meshes > 0) {
        const BodyMesh *m0 = &pk->meshes[0];
        uint32_t np = m0->n_points;
        uint32_t *par = (uint32_t *)malloc((size_t)np * sizeof(uint32_t));
        float *c_miny = (float *)malloc((size_t)np * sizeof(float));
        float *c_maxy = (float *)malloc((size_t)np * sizeof(float));
        uint32_t *c_tris = (uint32_t *)calloc((size_t)np, sizeof(uint32_t));
        uint32_t *c_sbit = (uint32_t *)calloc((size_t)np, sizeof(uint32_t));
        if (par && c_miny && c_maxy && c_tris && c_sbit) {
            for (uint32_t i = 0; i < np; i++) { par[i] = i; c_miny[i] = 1e9f; c_maxy[i] = -1e9f; }
            for (uint32_t t = 0; t < m0->n_tris; t++) {
                uint32_t p0 = pk->vt_point[m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 0]];
                uint32_t p1 = pk->vt_point[m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 1]];
                uint32_t p2 = pk->vt_point[m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 2]];
                if (p0 >= np || p1 >= np || p2 >= np) continue;
                while (par[p0] != p0) { par[p0] = par[par[p0]]; p0 = par[p0]; }
                while (par[p1] != p1) { par[p1] = par[par[p1]]; p1 = par[p1]; }
                while (par[p2] != p2) { par[p2] = par[par[p2]]; p2 = par[p2]; }
                if (p0 != p1) par[p1] = p0;
                if (p0 != p2) par[p2] = p0;
            }
            for (uint32_t p = 0; p < np; p++) {
                uint32_t r = p;
                while (par[r] != r) { par[r] = par[par[r]]; r = par[r]; }
                float y = pk->pt_pos[(m0->point0 + p) * 3 + 1];
                if (y < c_miny[r]) c_miny[r] = y;
                if (y > c_maxy[r]) c_maxy[r] = y;
            }
            for (uint32_t t = 0; t < m0->n_tris; t++) {
                uint32_t gt = m0->tri0 + t;
                uint32_t p0 = pk->vt_point[m0->vert0 + pk->tris[gt * 3 + 0]];
                if (p0 >= np) continue;
                uint32_t r = p0;
                while (par[r] != r) { par[r] = par[par[r]]; r = par[r]; }
                c_tris[r]++;
                if (v2_tri_bit(ROBIN_V2_TRI_SHOE_BITS, gt)) c_sbit[r]++;
            }
            for (uint32_t v = 0; v < m0->n_verts; v++) {
                uint32_t gv = m0->vert0 + v;
                uint32_t p = pk->vt_point[gv];
                if (p >= np) continue;
                uint32_t r = p;
                while (par[r] != r) { par[r] = par[par[r]]; r = par[r]; }
                /* Hide shoes + integrated ankle straps, stars, clasps & boot stumps cleanly (all have max_y <= 0.205) */
                if (c_maxy[r] < 0.220f) {
                    is_shoe[gv] = 1;
                    /* Native foot-skin components visible when high heels are ON:
                     * 1) Left ankle skin between crisscross straps (c_sbit == 0, c_tris >= 20)
                     * 2) Left & right instep/ankle foot skin inside shoes (c_miny in [0.015..0.025], c_maxy >= 0.100, c_tris >= 60) */
                    int is_instep_skin = (c_tris[r] >= 60 && c_miny[r] >= 0.015f && c_miny[r] <= 0.025f && c_maxy[r] >= 0.100f);
                    int is_ankle_skin  = (c_sbit[r] == 0 && c_tris[r] >= 20);
                    if (is_instep_skin || is_ankle_skin) is_foot_skin[gv] = 1;
                    if (is_instep_skin) is_foot_skin_body[gv] = 1;
                }
            }
            /* Build 4x high-poly Phong-subdivided stocking meshes BEFORE mutating ib_cpu for ib_bare */
            float *nrest = (float *)calloc(nv * 6, sizeof(float));
            if (nrest && d->ib_full_cpu) {
                for (uint32_t v = 0; v < nv; v++) {
                    uint32_t gp = pk->vt_point[v];
                    if (gp < pk->n_points) {
                        nrest[6 * (size_t)v + 0] = pk->pt_pos[3 * (size_t)gp + 0];
                        nrest[6 * (size_t)v + 1] = pk->pt_pos[3 * (size_t)gp + 1];
                        nrest[6 * (size_t)v + 2] = pk->pt_pos[3 * (size_t)gp + 2];
                    }
                }
                for (uint32_t t_i = 0; t_i < pk->n_tris; t_i++) {
                    uint32_t i0 = d->ib_full_cpu[3 * t_i], i1 = d->ib_full_cpu[3 * t_i + 1], i2 = d->ib_full_cpu[3 * t_i + 2];
                    if (i0 >= nv || i1 >= nv || i2 >= nv) continue;
                    const float *a = nrest + 6 * (size_t)i0, *b = nrest + 6 * (size_t)i1, *c = nrest + 6 * (size_t)i2;
                    float e1x = b[0] - a[0], e1y = b[1] - a[1], e1z = b[2] - a[2];
                    float e2x = c[0] - a[0], e2y = c[1] - a[1], e2z = c[2] - a[2];
                    float nx = e1y * e2z - e1z * e2y, ny = e1z * e2x - e1x * e2z, nz = e1x * e2y - e1y * e2x;
                    nrest[6 * (size_t)i0 + 3] += nx; nrest[6 * (size_t)i0 + 4] += ny; nrest[6 * (size_t)i0 + 5] += nz;
                    nrest[6 * (size_t)i1 + 3] += nx; nrest[6 * (size_t)i1 + 4] += ny; nrest[6 * (size_t)i1 + 5] += nz;
                    nrest[6 * (size_t)i2 + 3] += nx; nrest[6 * (size_t)i2 + 4] += ny; nrest[6 * (size_t)i2 + 5] += nz;
                }
                for (uint32_t v = 0; v < nv; v++) {
                    float *rn = nrest + 6 * (size_t)v + 3;
                    float nl = sqrtf(rn[0] * rn[0] + rn[1] * rn[1] + rn[2] * rn[2]);
                    if (nl > 1e-6f) { rn[0] /= nl; rn[1] /= nl; rn[2] /= nl; }
                    else { rn[0] = 0.0f; rn[1] = 0.0f; rn[2] = 1.0f; }
                }
                uint32_t *ib_sh = (uint32_t *)malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
                uint32_t *ib_br = (uint32_t *)malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
                uint32_t *ib_fb = (uint32_t *)malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
                uint32_t n_sh = 0, n_br = 0, n_fb = 0;
                if (ib_sh && ib_br && ib_fb) {
                    for (uint32_t s = 0; s < pk->n_slots; s++) {
                        const BodySlot *sl = &pk->slots[s];
                        if (sl->pass != 0 || sl->material != 0) continue;
                        for (uint32_t t = sl->tri0; t < sl->tri0 + sl->n_tris && t < pk->n_tris; t++) {
                            if (v2_tri_bit(ROBIN_V2_TRI_OUTER_BITS, t)) continue;
                            if (v2_tri_bit(ROBIN_V2_TRI_SKIRT_BITS, t)) continue;
                            uint32_t i0 = d->ib_full_cpu[3 * t], i1 = d->ib_full_cpu[3 * t + 1], i2 = d->ib_full_cpu[3 * t + 2];
                            if (i0 >= nv || i1 >= nv || i2 >= nv) continue;
                            uint32_t p0 = pk->vt_point[i0], p1 = pk->vt_point[i1], p2 = pk->vt_point[i2];
                            if (p0 >= pk->n_points || p1 >= pk->n_points || p2 >= pk->n_points) continue;
                            float cx = (pk->pt_pos[3 * (size_t)p0 + 0] + pk->pt_pos[3 * (size_t)p1 + 0] + pk->pt_pos[3 * (size_t)p2 + 0]) / 3.0f;
                            float cy = (pk->pt_pos[3 * (size_t)p0 + 1] + pk->pt_pos[3 * (size_t)p1 + 1] + pk->pt_pos[3 * (size_t)p2 + 1]) / 3.0f;
                            if (cy >= 0.985f || (cy >= 0.85f && fabsf(cx) >= 0.175f) || fabsf(cx) >= 0.24f) continue;
                            int any_shoe = is_shoe[i0] || is_shoe[i1] || is_shoe[i2];
                            int all_fskin = is_foot_skin[i0] && is_foot_skin[i1] && is_foot_skin[i2];
                            int all_fbody = is_foot_skin_body[i0] && is_foot_skin_body[i1] && is_foot_skin_body[i2];
                            if (!any_shoe) {
                                ib_br[n_br++] = i0; ib_br[n_br++] = i1; ib_br[n_br++] = i2;
                                ib_sh[n_sh++] = i0; ib_sh[n_sh++] = i1; ib_sh[n_sh++] = i2;
                            } else if (all_fskin) {
                                ib_sh[n_sh++] = i0; ib_sh[n_sh++] = i1; ib_sh[n_sh++] = i2;
                                if (all_fbody && (cx < 0.0f || cy < 0.072f)) {
                                    ib_fb[n_fb++] = i0; ib_fb[n_fb++] = i1; ib_fb[n_fb++] = i2;
                                }
                            }
                        }
                    }
                    if (n_sh > 0) stock_subdiv_build(&d->st_native_shoes, ib_sh, n_sh, nrest, (uint32_t)nv);
                    if (n_br > 0) stock_subdiv_build(&d->st_native_bare,  ib_br, n_br, nrest, (uint32_t)nv);
                    if (n_fb > 0) stock_subdiv_build(&d->st_shoe_feet_body, ib_fb, n_fb, nrest, (uint32_t)nv);
                }
                free(ib_sh); free(ib_br); free(ib_fb);
            }
            free(nrest);

            for (uint32_t t = 0; t < pk->n_tris; t++) {
                uint32_t i0 = ib_cpu[3*t], i1 = ib_cpu[3*t+1], i2 = ib_cpu[3*t+2];
                if ((i0 < nv && is_shoe[i0]) || (i1 < nv && is_shoe[i1]) || (i2 < nv && is_shoe[i2])) {
                    ib_cpu[3*t+1] = i0; ib_cpu[3*t+2] = i0;
                }
            }
            for (uint32_t t = 0; t + 2 < d->n_shell_idx; t += 3) {
                uint32_t i0 = sh_cpu[t], i1 = sh_cpu[t+1], i2 = sh_cpu[t+2];
                if ((i0 < nv && is_shoe[i0]) || (i1 < nv && is_shoe[i1]) || (i2 < nv && is_shoe[i2])) {
                    sh_cpu[t+1] = i0; sh_cpu[t+2] = i0;
                }
            }
        }
        free(par); free(c_miny); free(c_maxy); free(c_tris); free(c_sbit);
    }
    free(is_shoe); free(is_foot_skin); free(is_foot_skin_body);
    d->ib_bare       = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)pk->n_tris * 3 * sizeof(uint32_t)), ib_cpu, GL_STATIC_DRAW);
    d->ib_shell_bare = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)sh_alloc * sizeof(uint32_t)), sh_cpu, GL_STATIC_DRAW);

    /* Build whole-component native whitelist index buffers for undressed mode
     * (100% of Eyebrow, Face, Hair, Wings, Halo/Crown, Neck Choker, and both Gloved Hands). */
    for (uint32_t m = 0; m < pk->n_meshes; m++) {
        const BodyMesh *me = &pk->meshes[m];
        for (uint32_t k = 0; k < me->n_tris * 3; k++) ib_cpu[me->tri0 * 3 + k] = pk->tris[me->tri0 * 3 + k] + me->vert0;
    }
    for (uint32_t t = 0; t < pk->n_tris; t++) {
        uint32_t i0 = ib_cpu[3 * t], i1 = ib_cpu[3 * t + 1], i2 = ib_cpu[3 * t + 2];
        if (!(v2_native_keep(i0) && v2_native_keep(i1) && v2_native_keep(i2))) {
            ib_cpu[3 * t + 1] = i0; ib_cpu[3 * t + 2] = i0;
        }
    }
    if (d->n_shell_idx > 0) {
        geom_pack_shell_ib(pk, sh_cpu);
        for (int s = 0; s < d->sc.n_slots; s++) {
            const SlotDraw *sd = &d->sc.slots[s];
            if (sd->pass) for (uint32_t k = 0; k < sd->index_count; k++) sh_cpu[sd->index_start + k] += (uint32_t)sd->base_vertex;
        }
        for (uint32_t t = 0; t + 2 < d->n_shell_idx; t += 3) {
            uint32_t i0 = sh_cpu[t], i1 = sh_cpu[t + 1], i2 = sh_cpu[t + 2];
            if (!(v2_native_keep(i0) && v2_native_keep(i1) && v2_native_keep(i2))) {
                sh_cpu[t + 1] = i0; sh_cpu[t + 2] = i0;
            }
        }
    }
    d->ib_nude       = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)pk->n_tris * 3 * sizeof(uint32_t)), ib_cpu, GL_STATIC_DRAW);
    d->ib_shell_nude = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)sh_alloc * sizeof(uint32_t)), sh_cpu, GL_STATIC_DRAW);

    uint8_t *vt_ok = (uint8_t *)calloc(nv, 1);
    if (vt_ok) {
        build_outfit_ibs(pk, &d->sc, sh_alloc, ib_cpu, sh_cpu, vt_ok, 1, 0, 1, &d->ib_no_outer,      &d->ib_shell_no_outer);
        build_outfit_ibs(pk, &d->sc, sh_alloc, ib_cpu, sh_cpu, vt_ok, 1, 0, 0, &d->ib_no_outer_bare, &d->ib_shell_no_outer_bare);
        build_outfit_ibs(pk, &d->sc, sh_alloc, ib_cpu, sh_cpu, vt_ok, 0, 1, 1, &d->ib_no_skirt,      &d->ib_shell_no_skirt);
        build_outfit_ibs(pk, &d->sc, sh_alloc, ib_cpu, sh_cpu, vt_ok, 0, 1, 0, &d->ib_no_skirt_bare, &d->ib_shell_no_skirt_bare);
        build_outfit_ibs(pk, &d->sc, sh_alloc, ib_cpu, sh_cpu, vt_ok, 1, 1, 0, &d->ib_inner_bare,    &d->ib_shell_inner_bare);
        free(vt_ok);
    }

    free(sv); free(ib_cpu); free(sh_cpu);
    {
        float *pt_rn = (float *)calloc((size_t)pk->n_points * 3, sizeof(float));
        float *vrest = (float *)calloc(nv * 6, sizeof(float));
        if (pt_rn && vrest) {
            for (uint32_t mi = 0; mi < pk->n_meshes; mi++) {
                const BodyMesh *me = &pk->meshes[mi];
                for (uint32_t t = 0; t < me->n_tris; t++) {
                    uint32_t gt = me->tri0 + t;
                    uint32_t v0 = me->vert0 + pk->tris[3 * gt + 0];
                    uint32_t v1 = me->vert0 + pk->tris[3 * gt + 1];
                    uint32_t v2 = me->vert0 + pk->tris[3 * gt + 2];
                    if (v0 >= nv || v1 >= nv || v2 >= nv) continue;
                    uint32_t p0 = me->point0 + pk->vt_point[v0];
                    uint32_t p1 = me->point0 + pk->vt_point[v1];
                    uint32_t p2 = me->point0 + pk->vt_point[v2];
                    if (p0 >= pk->n_points || p1 >= pk->n_points || p2 >= pk->n_points) continue;
                    const float *a = pk->pt_pos + 3 * (size_t)p0;
                    const float *b = pk->pt_pos + 3 * (size_t)p1;
                    const float *c = pk->pt_pos + 3 * (size_t)p2;
                    float e1x = b[0] - a[0], e1y = b[1] - a[1], e1z = b[2] - a[2];
                    float e2x = c[0] - a[0], e2y = c[1] - a[1], e2z = c[2] - a[2];
                    float nx = e1y * e2z - e1z * e2y;
                    float ny = e1z * e2x - e1x * e2z;
                    float nz = e1x * e2y - e1y * e2x;
                    pt_rn[3 * p0] += nx; pt_rn[3 * p0 + 1] += ny; pt_rn[3 * p0 + 2] += nz;
                    pt_rn[3 * p1] += nx; pt_rn[3 * p1 + 1] += ny; pt_rn[3 * p1 + 2] += nz;
                    pt_rn[3 * p2] += nx; pt_rn[3 * p2 + 1] += ny; pt_rn[3 * p2 + 2] += nz;
                }
            }
            for (uint32_t i = 0; i < pk->n_points; i++) {
                float *n = pt_rn + 3 * (size_t)i;
                float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (l > 1e-7f) { n[0] /= l; n[1] /= l; n[2] /= l; }
                else { n[0] = 0.0f; n[1] = 0.0f; n[2] = 1.0f; }
            }
            for (uint32_t mi = 0; mi < pk->n_meshes; mi++) {
                const BodyMesh *me = &pk->meshes[mi];
                for (uint32_t lv = 0; lv < me->n_verts; lv++) {
                    size_t v = (size_t)me->vert0 + lv;
                    if (v >= nv) continue;
                    uint32_t pt = me->point0 + pk->vt_point[v];
                    if (pt < pk->n_points) {
                        memcpy(vrest + v * 6 + 0, pk->pt_pos + 3 * (size_t)pt, 12);
                        memcpy(vrest + v * 6 + 3, pt_rn + 3 * (size_t)pt, 12);
                    }
                }
            }
            d->vb_rest = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)(nv * 6 * sizeof(float)), vrest, GL_STATIC_DRAW);
        }
        free(pt_rn);
        free(vrest);
    }
    glGenVertexArrays(3, d->vao);
    setup_mesh_vao(d->vao[0], d->vb_static, d->vb_dyn, d->vb_rest, d->ib);
    setup_mesh_vao(d->vao[1], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_shell);
    glGenVertexArrays(2, d->vao_bare);
    setup_mesh_vao(d->vao_bare[0], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_bare);
    setup_mesh_vao(d->vao_bare[1], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_shell_bare);
    glGenVertexArrays(2, d->vao_nude);
    setup_mesh_vao(d->vao_nude[0], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_nude);
    setup_mesh_vao(d->vao_nude[1], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_shell_nude);
    if (d->ib_no_outer) {
        glGenVertexArrays(2, d->vao_no_outer);
        setup_mesh_vao(d->vao_no_outer[0], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_no_outer);
        setup_mesh_vao(d->vao_no_outer[1], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_shell_no_outer);
        glGenVertexArrays(2, d->vao_no_outer_bare);
        setup_mesh_vao(d->vao_no_outer_bare[0], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_no_outer_bare);
        setup_mesh_vao(d->vao_no_outer_bare[1], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_shell_no_outer_bare);
        glGenVertexArrays(2, d->vao_no_skirt);
        setup_mesh_vao(d->vao_no_skirt[0], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_no_skirt);
        setup_mesh_vao(d->vao_no_skirt[1], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_shell_no_skirt);
        glGenVertexArrays(2, d->vao_no_skirt_bare);
        setup_mesh_vao(d->vao_no_skirt_bare[0], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_no_skirt_bare);
        setup_mesh_vao(d->vao_no_skirt_bare[1], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_shell_no_skirt_bare);
        glGenVertexArrays(2, d->vao_inner_bare);
        setup_mesh_vao(d->vao_inner_bare[0], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_inner_bare);
        setup_mesh_vao(d->vao_inner_bare[1], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_shell_inner_bare);
    }
    if (d->ib_peel && d->ib_shell_peel) {
        glGenVertexArrays(2, d->vao_peel);
        setup_mesh_vao(d->vao_peel[0], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_peel);
        setup_mesh_vao(d->vao_peel[1], d->vb_static, d->vb_dyn, d->vb_rest, d->ib_shell_peel);
    }
    d->tex_knit = create_knit_texture(&d->caps);
    d->stocking_liquid_rgba[0] = 1.0f;
    d->stocking_liquid_rgba[1] = 1.0f;
    d->stocking_liquid_rgba[2] = 1.0f;
    d->stocking_liquid_rgba[3] = 0.08f;
    d->stocking_wet_active = 0;
    {
        static const uint8_t dry_px[4] = { 0, 0, 128, 128 };
        glGenTextures(1, &d->tex_wet);
        glBindTexture(GL_TEXTURE_2D, d->tex_wet);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, dry_px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    /* High-poly welded watertight anime bare feet (stitched directly onto Robin's exact calf loops) */
    if (bare_feet_init(&d->feet, pk) == 0 && d->feet.n_verts > 0 && d->feet.n_indices > 0) {
        d->vb_feet = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)d->feet.n_verts * ROBIN_BF_STRIDE_F * sizeof(float)), d->feet.dyn_cpu, GL_STREAM_DRAW);
        d->ib_feet = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)d->feet.n_indices * sizeof(uint32_t)), d->feet.indices, GL_STATIC_DRAW);
        glGenVertexArrays(1, &d->vao_feet);
        glBindVertexArray(d->vao_feet);
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_feet);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_feet);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 52, (const void *)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 52, (const void *)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 52, (const void *)24);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 52, (const void *)36);
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 52, (const void *)44);
        glEnableVertexAttribArray(5); glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, 52, (const void *)48);
        glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    /* Clean-room rebuilt manifold bare body mesh */
    if (bare_body_init(&d->body, pk) == 0 && d->body.n_verts > 0 && d->body.n_indices > 0) {
        /* bare_body arms are already topologically welded to the exact native L cuff rim and
         * R lace Layer-7 ring in robin_v2_body_data.h (zero runtime x-clipping needed). */
        d->vb_body = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)d->body.n_verts * ROBIN_BB_STRIDE_F * sizeof(float)), d->body.dyn_cpu, GL_STREAM_DRAW);
        d->ib_body = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)d->body.n_indices * sizeof(uint32_t)), d->body.indices, GL_STATIC_DRAW);
        glGenVertexArrays(1, &d->vao_body);
        glBindVertexArray(d->vao_body);
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_body);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_body);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 52, (const void *)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 52, (const void *)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 52, (const void *)24);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 52, (const void *)36);
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 52, (const void *)44);
        glEnableVertexAttribArray(5); glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, 52, (const void *)48);
        glBindVertexArray(0);
        /* Filtered bare-body VAOs:
         * - lower: y < 1.050 m and |x| < 0.20 m (covers waist behind bodice with zero gap, excludes hanging bare forearms)
         * - no_feet: omits flat bare feet below ankle straps (y >= 0.145 right / y >= 0.170 left) when high heels are ON
         */
        uint32_t *tmp_ib = (uint32_t *)malloc((size_t)d->body.n_indices * sizeof(uint32_t));
        if (tmp_ib) {
            for (int variant = 0; variant < 3; variant++) {
                int want_lower   = (variant == 0 || variant == 2);
                int want_no_feet = (variant == 1 || variant == 2);
                uint32_t nc = 0;
                for (uint32_t t = 0; t + 2 < d->body.n_indices; t += 3) {
                    uint32_t ids[3] = { d->body.indices[t], d->body.indices[t + 1], d->body.indices[t + 2] };
                    int ok = 1;
                    float tri_max_y = -1e9f, tri_cx = 0.0f;
                    for (int k = 0; k < 3; k++) {
                        float vx = d->body.verts[ids[k]].pos[0];
                        float vy = d->body.verts[ids[k]].pos[1];
                        if (vy > tri_max_y) tri_max_y = vy;
                        tri_cx += vx;
                        if (want_lower && (vy >= 1.090f || (vy >= 0.850f && fabsf(vx) >= 0.175f))) { ok = 0; break; }
                    }
                    if (ok && want_no_feet) {
                        float ankle_y = (tri_cx < 0.0f) ? 0.168f : 0.068f;
                        if (tri_max_y < ankle_y) ok = 0;
                    }
                    if (ok) { tmp_ib[nc++] = ids[0]; tmp_ib[nc++] = ids[1]; tmp_ib[nc++] = ids[2]; }
                }
                if (nc > 0) {
                    GLuint *out_vao = (variant == 0) ? &d->vao_body_lower : (variant == 1 ? &d->vao_body_no_feet : &d->vao_body_lower_no_feet);
                    GLuint *out_ib  = (variant == 0) ? &d->ib_body_lower  : (variant == 1 ? &d->ib_body_no_feet  : &d->ib_body_lower_no_feet);
                    uint32_t *out_n = (variant == 0) ? &d->n_body_lower_idx : (variant == 1 ? &d->n_body_no_feet_idx : &d->n_body_lower_no_feet_idx);
                    *out_n = nc;
                    *out_ib = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)nc * sizeof(uint32_t)), tmp_ib, GL_STATIC_DRAW);
                    glGenVertexArrays(1, out_vao);
                    glBindVertexArray(*out_vao);
                    glBindBuffer(GL_ARRAY_BUFFER, d->vb_body);
                    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, *out_ib);
                    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 52, (const void *)0);
                    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 52, (const void *)12);
                    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 52, (const void *)24);
                    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 52, (const void *)36);
                    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 52, (const void *)44);
                    glEnableVertexAttribArray(5); glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, 52, (const void *)48);
                    glBindVertexArray(0);
                }
            }
            free(tmp_ib);
        } glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    if (d->feet.n_verts > 0 && d->vb_feet && d->ib_feet) {
        if (std_feet_init(&d->feet_std, pk) == 0 && d->feet_std.n_verts > 0 && d->feet_std.n_indices > 0) {
            float *srest = (float *)calloc((size_t)d->feet_std.n_verts * 6, sizeof(float));
            if (srest) {
                for (uint32_t i = 0; i < d->feet_std.n_verts; i++) {
                    srest[6 * (size_t)i + 0] = d->feet_std.verts[i].pos[0];
                    srest[6 * (size_t)i + 1] = d->feet_std.verts[i].pos[1];
                    srest[6 * (size_t)i + 2] = d->feet_std.verts[i].pos[2];
                    srest[6 * (size_t)i + 3] = d->feet_std.verts[i].nrm[0];
                    srest[6 * (size_t)i + 4] = d->feet_std.verts[i].nrm[1];
                    srest[6 * (size_t)i + 5] = d->feet_std.verts[i].nrm[2];
                }
                d->vb_feet_std_rest = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)d->feet_std.n_verts * 6 * sizeof(float)), srest, GL_STATIC_DRAW);
                d->vb_feet_std = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)d->feet_std.n_verts * ROBIN_BF_STRIDE_F * sizeof(float)), NULL, GL_STREAM_DRAW);
                d->ib_feet_std = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)d->feet_std.n_indices * sizeof(uint32_t)), d->feet_std.indices, GL_STATIC_DRAW);
                free(srest);
                glGenVertexArrays(1, &d->vao_stock_feet_std);
                glBindVertexArray(d->vao_stock_feet_std);
                glBindBuffer(GL_ARRAY_BUFFER, d->vb_feet_std);
                glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 52, (const void *)0);
                glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 52, (const void *)12);
                glBindBuffer(GL_ARRAY_BUFFER, d->vb_feet_std_rest);
                glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 24, (const void *)0);
                glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, 24, (const void *)12);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_feet_std);
                glBindVertexArray(0);
            }
        }
    }
    if (d->body.n_verts > 0 && d->vb_body && d->ib_body) {
        float *brest = (float *)calloc((size_t)d->body.n_verts * 9, sizeof(float));
        if (brest) {
            for (uint32_t i = 0; i < d->body.n_verts; i++) {
                brest[9 * (size_t)i + 0] = d->body.verts[i].pos[0];
                brest[9 * (size_t)i + 1] = d->body.verts[i].pos[1];
                brest[9 * (size_t)i + 2] = d->body.verts[i].pos[2];
                brest[9 * (size_t)i + 3] = d->body.verts[i].nrm[0];
                brest[9 * (size_t)i + 4] = d->body.verts[i].nrm[1];
                brest[9 * (size_t)i + 5] = d->body.verts[i].nrm[2];
                brest[9 * (size_t)i + 6] = d->body.verts[i].uv[0];
                brest[9 * (size_t)i + 7] = d->body.verts[i].uv[1];
                brest[9 * (size_t)i + 8] = d->body.verts[i].leg_uv_w;
            }
            d->vb_body_rest = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)d->body.n_verts * 9 * sizeof(float)), brest, GL_STATIC_DRAW);
            free(brest);
            const struct { GLuint ib; GLuint *vao; } STV[4] = {
                { d->ib_body,                &d->vao_stock_body },
                { d->ib_body_lower,          &d->vao_stock_body_lower },
                { d->ib_body_no_feet,        &d->vao_stock_body_no_feet },
                { d->ib_body_lower_no_feet,  &d->vao_stock_body_lower_no_feet }
            };
            for (int k = 0; k < 4; k++) {
                if (!STV[k].ib) continue;
                glGenVertexArrays(1, STV[k].vao);
                glBindVertexArray(*STV[k].vao);
                glBindBuffer(GL_ARRAY_BUFFER, d->vb_body);
                glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 52, (const void *)0);
                glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 52, (const void *)12);
                glBindBuffer(GL_ARRAY_BUFFER, d->vb_body_rest);
                glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 36, (const void *)0);
                glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, 36, (const void *)12);
                glEnableVertexAttribArray(4); glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, 36, (const void *)24);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, STV[k].ib);
                glBindVertexArray(0);
            }
        }
        /* Unified continuous watertight body+rounded-toe stocking VAO for draw_body barefoot modes */
        if (std_dome_init(&d->body_stock_dome, pk) == 0 && d->body_stock_dome.n_verts > 0) {
            uint32_t tot_v = d->body.n_verts + d->body_stock_dome.n_verts;
            float *urest = (float *)calloc((size_t)tot_v * 6, sizeof(float));
            d->body_stock_dyn_cpu = (float *)calloc((size_t)tot_v * ROBIN_BB_STRIDE_F, sizeof(float));
            uint32_t *ib_full = NULL, *ib_low = NULL;
            uint32_t n_full = 0, n_low = 0;
            if (urest && d->body_stock_dyn_cpu &&
                std_body_stock_build_indices(&d->body, 0, &ib_full, &n_full) == 0 &&
                std_body_stock_build_indices(&d->body, 1, &ib_low, &n_low) == 0) {
                for (uint32_t i = 0; i < d->body.n_verts; i++) {
                    urest[6 * (size_t)i + 0] = d->body.verts[i].pos[0];
                    urest[6 * (size_t)i + 1] = d->body.verts[i].pos[1];
                    urest[6 * (size_t)i + 2] = d->body.verts[i].pos[2];
                    urest[6 * (size_t)i + 3] = d->body.verts[i].nrm[0];
                    urest[6 * (size_t)i + 4] = d->body.verts[i].nrm[1];
                    urest[6 * (size_t)i + 5] = d->body.verts[i].nrm[2];
                }
                for (uint32_t i = 0; i < d->body_stock_dome.n_verts; i++) {
                    uint32_t dst_i = d->body.n_verts + i;
                    urest[6 * (size_t)dst_i + 0] = d->body_stock_dome.verts[i].pos[0];
                    urest[6 * (size_t)dst_i + 1] = d->body_stock_dome.verts[i].pos[1];
                    urest[6 * (size_t)dst_i + 2] = d->body_stock_dome.verts[i].pos[2];
                    urest[6 * (size_t)dst_i + 3] = d->body_stock_dome.verts[i].nrm[0];
                    urest[6 * (size_t)dst_i + 4] = d->body_stock_dome.verts[i].nrm[1];
                    urest[6 * (size_t)dst_i + 5] = d->body_stock_dome.verts[i].nrm[2];
                }
                d->vb_body_stock_std_rest = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)tot_v * 6 * sizeof(float)), urest, GL_STATIC_DRAW);
                d->vb_body_stock_std = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)tot_v * ROBIN_BB_STRIDE_F * sizeof(float)), NULL, GL_STREAM_DRAW);
                d->ib_body_stock_std = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)n_full * sizeof(uint32_t)), ib_full, GL_STATIC_DRAW);
                d->ib_body_stock_lower_std = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)n_low * sizeof(uint32_t)), ib_low, GL_STATIC_DRAW);
                d->n_body_stock_std_idx = n_full;
                d->n_body_stock_lower_std_idx = n_low;
                const struct { GLuint ib; GLuint *vao; } UTV[2] = {
                    { d->ib_body_stock_std,       &d->vao_stock_body_std },
                    { d->ib_body_stock_lower_std, &d->vao_stock_body_lower_std }
                };
                for (int k = 0; k < 2; k++) {
                    glGenVertexArrays(1, UTV[k].vao);
                    glBindVertexArray(*UTV[k].vao);
                    glBindBuffer(GL_ARRAY_BUFFER, d->vb_body_stock_std);
                    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 52, (const void *)0);
                    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 52, (const void *)12);
                    glBindBuffer(GL_ARRAY_BUFFER, d->vb_body_stock_std_rest);
                    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 24, (const void *)0);
                    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, 24, (const void *)12);
                    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, UTV[k].ib);
                    glBindVertexArray(0);
                }
            }
            free(urest); free(ib_full); free(ib_low);
        }
    }
    d->ubo_frame = make_buf(GL_UNIFORM_BUFFER, (GLsizeiptr)sizeof(FrameCB), NULL, GL_DYNAMIC_DRAW);
    {
        float zf[776];
        memset(zf, 0, sizeof zf);
        d->ubo_fluid = make_buf(GL_UNIFORM_BUFFER, (GLsizeiptr)sizeof(zf), zf, GL_DYNAMIC_DRAW);
    }
    for (int m = 0; m < d->sc.n_mats; m++)
        d->ubo_mats[m] = make_buf(GL_UNIFORM_BUFFER, (GLsizeiptr)sizeof(MatCB), &d->sc.mats[m], GL_STATIC_DRAW);
    return 0;
}

static GLuint make_sampler(GLint minf, GLint magf, GLint wrap, float aniso, int no_cmp)
{
    GLuint s = 0; glGenSamplers(1, &s);
    glSamplerParameteri(s, GL_TEXTURE_MIN_FILTER, minf); glSamplerParameteri(s, GL_TEXTURE_MAG_FILTER, magf);
    glSamplerParameteri(s, GL_TEXTURE_WRAP_S, wrap); glSamplerParameteri(s, GL_TEXTURE_WRAP_T, wrap);
    if (aniso > 1.0f) {
        while (glGetError() != GL_NO_ERROR) {}
        glSamplerParameterf(s, GL_TEXTURE_MAX_ANISOTROPY_EXT, aniso);
        while (glGetError() != GL_NO_ERROR) {}
    }
    if (no_cmp) glSamplerParameteri(s, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    return s;
}

static void set_tex_nearest(int no_cmp)
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (no_cmp) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
}

static void destroy_color_fbos(DrawGL *d)
{
    GLuint fbs[3] = {d->msaa_fbo, d->resolve_fbo, d->norm_fbo};
    GLuint rbs[4] = {d->msaa_color_rb, d->msaa_depth_rb, d->resolve_depth_rb, d->norm_depth_rb};
    GLuint texs[2] = {d->resolve_tex, d->norm_tex};
    glDeleteFramebuffers(3, fbs); glDeleteRenderbuffers(4, rbs); glDeleteTextures(2, texs);
    d->msaa_fbo = d->resolve_fbo = d->norm_fbo = 0;
    d->msaa_color_rb = d->msaa_depth_rb = d->resolve_depth_rb = d->norm_depth_rb = 0;
    d->resolve_tex = d->norm_tex = 0;
    d->norm_w = d->norm_h = 0;
}

static void destroy_framebuffers(DrawGL *d)
{
    glDeleteFramebuffers(1, &d->shadow_fbo); glDeleteTextures(1, &d->shadow_tex);
    d->shadow_fbo = d->shadow_tex = 0; d->shadow_valid = 0;
    destroy_color_fbos(d);
}

static GLuint attach_depth_rb(int w, int h, int samples)
{
    GLuint rb = 0; glGenRenderbuffers(1, &rb); glBindRenderbuffer(GL_RENDERBUFFER, rb);
    if (samples >= 2) glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, w, h);
    else              glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || glGetError() != GL_NO_ERROR) {
        while (glGetError() != GL_NO_ERROR) {}
        if (samples >= 2) glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT16, w, h);
        else              glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
    }
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    return rb;
}

static void build_norm_fbo(DrawGL *d, int w, int h)
{
    while (glGetError() != GL_NO_ERROR) {}
    glGenFramebuffers(1, &d->norm_fbo); glGenTextures(1, &d->norm_tex);
    glBindTexture(GL_TEXTURE_2D, d->norm_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    set_tex_nearest(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, d->norm_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, d->norm_tex, 0);
    d->norm_depth_rb = attach_depth_rb(w, h, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        d->norm_w = w; d->norm_h = h;
    } else {
        glDeleteFramebuffers(1, &d->norm_fbo); glDeleteTextures(1, &d->norm_tex);
        glDeleteRenderbuffers(1, &d->norm_depth_rb);
        d->norm_fbo = d->norm_tex = d->norm_depth_rb = 0;
        d->norm_w = d->norm_h = 0;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static int build_shadow_fbo(DrawGL *d, int ssz)
{
    glGenFramebuffers(1, &d->shadow_fbo); glGenTextures(1, &d->shadow_tex);
    glBindTexture(GL_TEXTURE_2D, d->shadow_tex); set_tex_nearest(1);
    glBindFramebuffer(GL_FRAMEBUFFER, d->shadow_fbo);
    GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE);
    while (glGetError() != GL_NO_ERROR) {}
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, ssz, ssz, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, d->shadow_tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || glGetError() != GL_NO_ERROR) {
        while (glGetError() != GL_NO_ERROR) {}
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT16, ssz, ssz, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, NULL);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, d->shadow_tex, 0);
    }
    int ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glBindTexture(GL_TEXTURE_2D, 0);
    return ok ? 0 : -1;
}

/* hdr_mode: 2 = R11F_G11F_B10F (32b HDR), 1 = RGBA16F (64b HDR), 0 = RGBA8 */
static int build_color_fbos(DrawGL *d, int w, int h, int hdr_mode, int samples)
{
    static const GLenum IFMT[3] = {GL_RGBA8, GL_RGBA16F, GL_R11F_G11F_B10F}, FMT[3] = {GL_RGBA, GL_RGBA, GL_RGB},
                        TYPE[3] = {GL_UNSIGNED_BYTE, GL_HALF_FLOAT, GL_UNSIGNED_INT_10F_11F_11F_REV};
    while (glGetError() != GL_NO_ERROR) {}
    glGenFramebuffers(1, &d->resolve_fbo); glGenTextures(1, &d->resolve_tex);
    glBindTexture(GL_TEXTURE_2D, d->resolve_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)IFMT[hdr_mode], w, h, 0, FMT[hdr_mode], TYPE[hdr_mode], NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, d->resolve_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, d->resolve_tex, 0);
    if (samples < 2) d->resolve_depth_rb = attach_depth_rb(w, h, 0);
    int ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && glGetError() == GL_NO_ERROR;
    if (ok && samples >= 2) {
        glGenFramebuffers(1, &d->msaa_fbo); glGenRenderbuffers(1, &d->msaa_color_rb);
        glBindFramebuffer(GL_FRAMEBUFFER, d->msaa_fbo); glBindRenderbuffer(GL_RENDERBUFFER, d->msaa_color_rb);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, IFMT[hdr_mode], w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, d->msaa_color_rb);
        d->msaa_depth_rb = attach_depth_rb(w, h, samples);
        ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && glGetError() == GL_NO_ERROR;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (ok) build_norm_fbo(d, w, h);
    return ok ? 0 : -1;
}

static int create_color_fbos_adaptive(DrawGL *d)
{
    destroy_color_fbos(d);
    if (d->w < 1) d->w = 1;
    if (d->h < 1) d->h = 1;
    float sc = d->render_scale >= 0.75f ? (d->render_scale <= 1.65f ? d->render_scale : 1.65f) : 1.0f;
    int rw = (int)roundf((float)d->w * sc), rh = (int)roundf((float)d->h * sc);
    int maxd = d->caps.max_tex_size > 0 ? d->caps.max_tex_size : 4096;
    if (maxd > 4096) maxd = 4096;
    if (rw > maxd) { rh = (int)((long long)rh * maxd / rw); rw = maxd; }
    if (rh > maxd) { rw = (int)((long long)rw * maxd / rh); rh = maxd; }
    if (rw < 1) rw = 1;
    if (rh < 1) rh = 1;
    d->rw = rw; d->rh = rh;
    int s = d->profile.msaa_samples;
    if (d->profile.use_hdr_f16) {
        int tries[3] = { s, s > 4 ? 4 : (s > 2 ? 2 : 0), 0 }, nt = ROBIN_GL_ES ? 2 : 3;
        for (int k = 0; k < nt; k++) {
            int ms = tries[k];
            if (k > 0 && ms == tries[k - 1]) continue;
            int allow_r11f = !d->want_alpha_rt && d->caps.has_r11f_rt && !(d->caps.is_mobile && ms >= 2);
            if (allow_r11f && build_color_fbos(d, rw, rh, 2, ms) == 0) { d->profile.msaa_samples = ms; return 0; }
            destroy_color_fbos(d);
            if (d->caps.has_rgba16f_rt && build_color_fbos(d, rw, rh, 1, ms) == 0) { d->profile.msaa_samples = ms; return 0; }
            destroy_color_fbos(d);
        }
        d->profile.use_hdr_f16 = 0;
    }
    if (build_color_fbos(d, rw, rh, 0, s) == 0) return 0;
    destroy_color_fbos(d);
    if (s >= 2) { d->profile.msaa_samples = 0; if (build_color_fbos(d, rw, rh, 0, 0) == 0) return 0; destroy_color_fbos(d); }
    return -1;
}

static int create_framebuffers(DrawGL *d)
{
    destroy_framebuffers(d);
    if (build_shadow_fbo(d, d->profile.shadow_size) || create_color_fbos_adaptive(d)) { destroy_framebuffers(d); return -1; }
    return 0;
}

DrawGL *draw_gl_create(const BodyPack *pk, const uint8_t *look_side_buf, size_t look_side_len,
                       int width, int height, RobinGpuTier tier, RobinGlGetProc gl_loader, char *err, size_t el)
{
    if (!pk) { set_err(err, el, "null BodyPack"); return NULL; }
#if ROBIN_GL_NEED_LOADER
    if (gl_load_procs(gl_loader) != 0) { set_err(err, el, "failed to load GL 3.3 procs"); return NULL; }
#else
    (void)gl_loader;
#endif
    DrawGL *d = (DrawGL *)calloc(1, sizeof(DrawGL));
    if (!d) { set_err(err, el, "OOM"); return NULL; }
    d->w = width > 0 ? width : 1; d->h = height > 0 ? height : 1;
    d->render_scale = 1.25f; d->sharpen = 0.55f;
    d->bg_rgba[0] = 0.055f; d->bg_rgba[1] = 0.070f; d->bg_rgba[2] = 0.105f; d->bg_rgba[3] = 1.0f;
    d->show_floor = 1; d->want_alpha_rt = 0;
    d->stocking_stiffness = 0.50f;
    d->stocking_toughness = 0.50f;
    d->stocking_run_tendency = 1.00f;
    d->stocking_tension = 1.00f;
    d->stocking_adhesion = 0.12f;
    d->stocking_pull_wrinkles = 1;
    d->light_azim = 28.0f;
    d->light_elev = 32.0f;
    d->light_temp = 0.0f;
    d->bloom = 0.18f;
    d->dof = 0.0f;
    d->custom_light = 0;
    d->n_tex = (int)(pk->n_textures <= ROBIN_MAX_TEX ? pk->n_textures : ROBIN_MAX_TEX);
    if (geom_scene_init(&d->sc, pk, look_side_buf, look_side_len, err, el)) { draw_gl_destroy(d); return NULL; }
    probe_gpu_caps(&d->caps);
    d->profile = robin_gpu_build_profile(&d->caps, tier);
    if (create_programs(d, err, el) || create_geometry(d, pk, err, el)) { draw_gl_destroy(d); return NULL; }

    float aniso = (d->caps.has_aniso && d->caps.max_aniso > 1.0f) ? (d->caps.max_aniso > 16.0f ? 16.0f : d->caps.max_aniso) : 1.0f;
    d->samp_lin       = make_sampler(GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT, aniso, 0);
    d->samp_lin_nomip = make_sampler(GL_LINEAR, GL_LINEAR, GL_REPEAT, 1.0f, 0);
    d->samp_nearest   = make_sampler(GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE, 1.0f, 0);
    d->samp_shadow    = make_sampler(GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE, 1.0f, 1);
    d->samp_resolve   = make_sampler(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, 1.0f, 0);

    static const uint8_t WHITE[4] = {255, 255, 255, 255}, NEUTRAL[4] = {0, 0, 0, 255};
    glGenTextures(1, &d->tex_white); glBindTexture(GL_TEXTURE_2D, d->tex_white); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, WHITE);
    set_tex_nearest(0);
    glGenTextures(1, &d->tex_neutral); glBindTexture(GL_TEXTURE_2D, d->tex_neutral);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, NEUTRAL);
    set_tex_nearest(0); glBindTexture(GL_TEXTURE_2D, 0);
    if (create_framebuffers(d)) { set_err(err, el, "FBO init failed (%dx%d, shadow %d)", d->w, d->h, d->profile.shadow_size); draw_gl_destroy(d); return NULL; }
    return d;
}

void draw_gl_destroy(DrawGL *d)
{
    if (!d) return;
    destroy_framebuffers(d);
    for (int i = 0; i < P_COUNT; i++) if (d->prog[i]) glDeleteProgram(d->prog[i]);
    for (int i = 0; i < ROBIN_MAX_TEX; i++) if (d->tex[i] && !d->tex_external[i]) glDeleteTextures(1, &d->tex[i]);
    glDeleteTextures(1, &d->tex_white); glDeleteTextures(1, &d->tex_neutral);
    GLuint samps[5] = {d->samp_lin, d->samp_lin_nomip, d->samp_nearest, d->samp_shadow, d->samp_resolve};
    GLuint bufs[24] = {d->ubo_frame, d->vb_static, d->vb_dyn, d->vb_rest, d->ib, d->ib_shell, d->ib_bare, d->ib_shell_bare,
                       d->ib_nude, d->ib_shell_nude, d->vb_feet, d->ib_feet, d->vb_body, d->ib_body,
                       d->ib_no_outer, d->ib_shell_no_outer, d->ib_no_outer_bare, d->ib_shell_no_outer_bare,
                       d->ib_no_skirt, d->ib_shell_no_skirt, d->ib_no_skirt_bare, d->ib_shell_no_skirt_bare,
                       d->ib_inner_bare, d->ib_shell_inner_bare};
    glDeleteSamplers(5, samps); glDeleteBuffers(24, bufs); glDeleteBuffers(ROBIN_MAX_MAT, d->ubo_mats);
    glDeleteVertexArrays(3, d->vao); glDeleteVertexArrays(2, d->vao_bare); glDeleteVertexArrays(2, d->vao_nude);
    glDeleteVertexArrays(2, d->vao_no_outer); glDeleteVertexArrays(2, d->vao_no_outer_bare);
    glDeleteVertexArrays(2, d->vao_no_skirt); glDeleteVertexArrays(2, d->vao_no_skirt_bare);
    glDeleteVertexArrays(2, d->vao_inner_bare);
    if (d->vao_feet) glDeleteVertexArrays(1, &d->vao_feet);
    if (d->vao_body) glDeleteVertexArrays(1, &d->vao_body);
    if (d->vao_body_lower) glDeleteVertexArrays(1, &d->vao_body_lower);
    if (d->ib_body_lower) glDeleteBuffers(1, &d->ib_body_lower);
    if (d->vao_body_no_feet) glDeleteVertexArrays(1, &d->vao_body_no_feet);
    if (d->ib_body_no_feet) glDeleteBuffers(1, &d->ib_body_no_feet);
    if (d->vao_body_lower_no_feet) glDeleteVertexArrays(1, &d->vao_body_lower_no_feet);
    if (d->ib_body_lower_no_feet) glDeleteBuffers(1, &d->ib_body_lower_no_feet);
    bare_feet_free(&d->feet);
    bare_body_free(&d->body);
    if (d->vao_peel[0]) glDeleteVertexArrays(2, d->vao_peel);
    if (d->ib_peel) glDeleteBuffers(1, &d->ib_peel);
    if (d->ib_shell_peel) glDeleteBuffers(1, &d->ib_shell_peel);
    if (d->vb_rest) glDeleteBuffers(1, &d->vb_rest);
    if (d->vb_body_rest) glDeleteBuffers(1, &d->vb_body_rest);
    if (d->vao_air) glDeleteVertexArrays(1, &d->vao_air);
    if (d->vb_air) glDeleteBuffers(1, &d->vb_air);
    if (d->ubo_fluid) glDeleteBuffers(1, &d->ubo_fluid);
    if (d->vb_feet_rest) glDeleteBuffers(1, &d->vb_feet_rest);
    if (d->tex_knit) glDeleteTextures(1, &d->tex_knit);
    if (d->tex_wet) glDeleteTextures(1, &d->tex_wet);
    stock_subdiv_free(&d->st_native_shoes);
    stock_subdiv_free(&d->st_native_bare);
    stock_subdiv_free(&d->st_shoe_feet_body);
    if (d->vao_stock_body) glDeleteVertexArrays(1, &d->vao_stock_body);
    if (d->vao_stock_body_lower) glDeleteVertexArrays(1, &d->vao_stock_body_lower);
    if (d->vao_stock_body_no_feet) glDeleteVertexArrays(1, &d->vao_stock_body_no_feet);
    if (d->vao_stock_body_lower_no_feet) glDeleteVertexArrays(1, &d->vao_stock_body_lower_no_feet);
    bare_feet_free(&d->feet_std);
    bare_feet_free(&d->body_stock_dome);
    free(d->body_stock_dyn_cpu);
    if (d->vao_stock_feet_std) glDeleteVertexArrays(1, &d->vao_stock_feet_std);
    if (d->vb_feet_std) glDeleteBuffers(1, &d->vb_feet_std);
    if (d->vb_feet_std_rest) glDeleteBuffers(1, &d->vb_feet_std_rest);
    if (d->ib_feet_std) glDeleteBuffers(1, &d->ib_feet_std);
    if (d->vao_stock_body_std) glDeleteVertexArrays(1, &d->vao_stock_body_std);
    if (d->vao_stock_body_lower_std) glDeleteVertexArrays(1, &d->vao_stock_body_lower_std);
    if (d->vb_body_stock_std) glDeleteBuffers(1, &d->vb_body_stock_std);
    if (d->vb_body_stock_std_rest) glDeleteBuffers(1, &d->vb_body_stock_std_rest);
    if (d->ib_body_stock_std) glDeleteBuffers(1, &d->ib_body_stock_std);
    if (d->ib_body_stock_lower_std) glDeleteBuffers(1, &d->ib_body_stock_lower_std);
    free(d->ib_full_cpu); free(d->sh_full_cpu); free(d->ib_peel_cpu); free(d->sh_peel_cpu);
    free(d->tri_garment); free(d->tri_cy);
    free(d->dyn_cpu); geom_scene_free(&d->sc); free(d);
}

void draw_gl_bind_tex_for_upload(DrawGL *d, int ti)
{
    if (!d || ti < 0 || ti >= ROBIN_MAX_TEX) return;
    if (d->tex[ti] && d->tex_external[ti]) { d->tex[ti] = 0; d->tex_external[ti] = 0; }
    if (!d->tex[ti]) glGenTextures(1, &d->tex[ti]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, d->tex[ti]); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    while (glGetError() != GL_NO_ERROR) {}
}

void draw_gl_finish_tex_upload(DrawGL *d, int ti)
{
    if (!d || ti < 0 || ti >= ROBIN_MAX_TEX || !d->tex[ti]) return;
    glBindTexture(GL_TEXTURE_2D, d->tex[ti]);
    while (glGetError() != GL_NO_ERROR) {}
    glGenerateMipmap(GL_TEXTURE_2D);
    int has_mip = (glGetError() == GL_NO_ERROR);
    d->tex_has_mip[ti] = (uint8_t)has_mip;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, has_mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, has_mip ? 1000 : 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    if (has_mip && d->caps.has_aniso && d->caps.max_aniso > 1.0f)
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, d->caps.max_aniso > 16.0f ? 16.0f : d->caps.max_aniso);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void draw_gl_set_texture_rgba(DrawGL *d, int ti, int w, int h, int is_srgb, const uint8_t *rgba)
{
    if (!d || ti < 0 || ti >= ROBIN_MAX_TEX || w <= 0 || h <= 0 || !rgba) return;
    draw_gl_bind_tex_for_upload(d, ti);
    glTexImage2D(GL_TEXTURE_2D, 0, is_srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    if (glGetError() != GL_NO_ERROR) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        while (glGetError() != GL_NO_ERROR) {}
    }
    draw_gl_finish_tex_upload(d, ti);
}

void draw_gl_set_external_tex(DrawGL *d, int ti, uint32_t id)
{
    if (!d || ti < 0 || ti >= ROBIN_MAX_TEX) return;
    if (d->tex[ti] && !d->tex_external[ti]) glDeleteTextures(1, &d->tex[ti]);
    d->tex[ti] = (GLuint)id; d->tex_external[ti] = id ? 1 : 0;
}

int draw_gl_upload_textures_rtex(DrawGL *d, const BodyPack *pk, char *err, size_t el)
{
    if (!d || !pk) { set_err(err, el, "null DrawGL/BodyPack"); return -1; }
    uint32_t maxp = 0, ntex = pk->n_textures <= ROBIN_MAX_TEX ? pk->n_textures : ROBIN_MAX_TEX;
    for (uint32_t i = 0; i < ntex; i++) { uint32_t p = pk->textures[i].width * pk->textures[i].height; if (p > maxp) maxp = p; }
    uint8_t *buf = (uint8_t *)malloc((size_t)maxp * 4 + 16);
    if (!buf) { set_err(err, el, "OOM texture upload"); return -1; }
    for (uint32_t i = 0; i < ntex; i++) {
        const BodyTexture *bt = &pk->textures[i];
        char path[700]; snprintf(path, sizeof path, "%s/%s", pk->dir, body_str(pk, bt->file));
        uint32_t w = 0, h = 0, fl = 0;
        if (body_texture_read(path, &w, &h, &fl, buf, (size_t)maxp * 4) != 0) { free(buf); set_err(err, el, "cannot read %s", path); return -1; }
        draw_gl_set_texture_rgba(d, (int)i, (int)w, (int)h, ((bt->flags | fl) & BODY_TEX_SRGB) != 0, buf);
    }
    free(buf); return 0;
}

int draw_gl_resize(DrawGL *d, int width, int height)
{
    if (!d) return -1;
    width = width > 0 ? width : 1; height = height > 0 ? height : 1;
    if (d->w == width && d->h == height) return 0;
    d->w = width; d->h = height;
    return create_color_fbos_adaptive(d);
}

int draw_gl_set_tier(DrawGL *d, RobinGpuTier tier) { if (!d) return -1; d->profile = robin_gpu_build_profile(&d->caps, tier); return create_framebuffers(d); }
void draw_gl_set_background(DrawGL *d, float r, float g, float b, float a, int show_floor)
{
    if (!d) return;
    d->bg_rgba[0] = r; d->bg_rgba[1] = g; d->bg_rgba[2] = b; d->bg_rgba[3] = a;
    d->show_floor = show_floor ? 1 : 0;
    int need_alpha = a < 0.99f ? 1 : 0;
    if (need_alpha != d->want_alpha_rt) {
        d->want_alpha_rt = need_alpha;
        create_color_fbos_adaptive(d);
    }
}
void draw_gl_set_crispness(DrawGL *d, float render_scale, float sharpen)
{
    if (!d) return;
    if (render_scale < 0.75f) render_scale = 0.75f;
    if (render_scale > 1.65f) render_scale = 1.65f;
    if (sharpen < 0.0f) sharpen = 0.0f;
    if (sharpen > 1.0f) sharpen = 1.0f;
    d->sharpen = sharpen;
    if (fabsf(render_scale - d->render_scale) > 0.02f) {
        d->render_scale = render_scale;
        create_color_fbos_adaptive(d);
    }
}
void draw_gl_set_mat_visible(DrawGL *d, int mat_idx, int visible)
{
    if (!d || mat_idx < 0 || mat_idx >= ROBIN_MAX_MAT) return;
    d->mat_hidden[mat_idx] = visible ? 0 : 1;
    d->shadow_valid = 0;
}
int draw_gl_mat_visible(const DrawGL *d, int mat_idx)
{
    if (!d || mat_idx < 0 || mat_idx >= ROBIN_MAX_MAT) return 1;
    return d->mat_hidden[mat_idx] ? 0 : 1;
}
void draw_gl_set_shoes_visible(DrawGL *d, int visible)
{
    if (!d) return;
    d->shoes_hidden = visible ? 0 : 1;
    d->shadow_valid = 0;
}
int draw_gl_shoes_visible(const DrawGL *d)
{
    return (!d || (!d->shoes_hidden && !d->clothes_hidden)) ? 1 : 0;
}
void draw_gl_set_clothes_visible(DrawGL *d, int visible)
{
    if (!d) return;
    int hid = visible ? 0 : 1;
    d->clothes_hidden = hid;
    d->outer_hidden = hid;
    d->skirt_hidden = hid;
    if (hid) d->shoes_hidden = 1;
    d->shadow_valid = 0;
}
int draw_gl_clothes_visible(const DrawGL *d)
{
    return (!d || !d->clothes_hidden) ? 1 : 0;
}
void draw_gl_set_outfit(DrawGL *d, int hide_shoes, int hide_outer, int hide_skirt)
{
    if (!d) return;
    d->shoes_hidden = hide_shoes ? 1 : 0;
    d->outer_hidden = hide_outer ? 1 : 0;
    d->skirt_hidden = hide_skirt ? 1 : 0;
    d->clothes_hidden = (d->outer_hidden && d->skirt_hidden) ? 1 : 0;
    if (d->clothes_hidden) d->shoes_hidden = 1;
    d->shadow_valid = 0;
}

void draw_gl_set_inner_bare(DrawGL *d, int inner_bare)
{
    if (!d) return;
    d->inner_bare = inner_bare ? 1 : 0;
    if (d->inner_bare) d->shoes_hidden = 1;
    d->shadow_valid = 0;
    d->feet_vb_valid = 0;
    d->body_vb_valid = 0;
}

int draw_gl_inner_bare(const DrawGL *d)
{
    return d ? d->inner_bare : 0;
}
int draw_gl_outer_visible(const DrawGL *d)
{
    return (!d || !d->outer_hidden) ? 1 : 0;
}
int draw_gl_skirt_visible(const DrawGL *d)
{
    return (!d || !d->skirt_hidden) ? 1 : 0;
}
void draw_gl_set_soft_body(DrawGL *d, const RobinSoftBodyState *state)
{
    if (!d) return;
    if (state) {
        d->soft_body = *state;
        if (state->active) d->body_vb_valid = 0;
    } else {
        memset(&d->soft_body, 0, sizeof d->soft_body);
    }
}

void draw_gl_set_stocking(DrawGL *d, int enabled, float r, float g, float b,
                          float denier, int style, float left_lvl, float right_lvl)
{
    if (!d) return;
    d->stocking_enabled = enabled ? 1 : 0;
    d->stocking_rgb[0] = r < 0.0f ? 0.0f : (r > 1.0f ? 1.0f : r);
    d->stocking_rgb[1] = g < 0.0f ? 0.0f : (g > 1.0f ? 1.0f : g);
    d->stocking_rgb[2] = b < 0.0f ? 0.0f : (b > 1.0f ? 1.0f : b);
    d->stocking_denier = denier < 0.0f ? 0.0f : (denier > 1.0f ? 1.0f : denier);
    int st_clean = style % 10;
    d->stocking_style  = st_clean < 0 ? 0 : (st_clean > 7 ? 7 : st_clean);
    d->stocking_l      = left_lvl < 0.0f ? 0.0f : (left_lvl > 1.0f ? 1.0f : left_lvl);
    d->stocking_r      = right_lvl < 0.0f ? 0.0f : (right_lvl > 1.0f ? 1.0f : right_lvl);
}

void draw_gl_set_garment_peel(DrawGL *d, float outer_peel, float skirt_peel)
{
    if (!d) return;
    float op = outer_peel < 0.0f ? 0.0f : (outer_peel > 1.0f ? 1.0f : outer_peel);
    float sp = skirt_peel < 0.0f ? 0.0f : (skirt_peel > 1.0f ? 1.0f : skirt_peel);
    if (fabsf(op - d->outer_peel) > 1e-4f || fabsf(sp - d->skirt_peel) > 1e-4f) {
        d->outer_peel = op;
        d->skirt_peel = sp;
        d->peel_dirty = 1;
        d->shadow_valid = 0;
        d->body_vb_valid = 0;
    }
}

void draw_gl_set_stocking_tears(DrawGL *d, int count, const float *pos4, const float *cfg4)
{
    if (!d) return;
    if (count < 0) count = 0;
    if (count > 12) count = 12;
    d->stocking_tear_count = count;
    if (count > 0 && pos4 && cfg4) {
        memcpy(d->stocking_tear_pos, pos4, (size_t)count * 4 * sizeof(float));
        memcpy(d->stocking_tear_cfg, cfg4, (size_t)count * 4 * sizeof(float));
    }
}

void draw_gl_set_stocking_tear_normals(DrawGL *d, int count, const float *nrm4)
{
    if (!d) return;
    if (count < 0) count = 0;
    if (count > 12) count = 12;
    if (count > 0 && nrm4) {
        memcpy(d->stocking_tear_nrm, nrm4, (size_t)count * 4 * sizeof(float));
    } else if (count == 0) {
        memset(d->stocking_tear_nrm, 0, sizeof(d->stocking_tear_nrm));
    }
}

void draw_gl_set_stocking_physics(DrawGL *d, float stiffness, float toughness,
                                  float run_tendency, float tension, float adhesion, int pull_wrinkles)
{
    if (!d) return;
    d->stocking_stiffness    = stiffness < 0.0f ? 0.0f : (stiffness > 1.0f ? 1.0f : stiffness);
    d->stocking_toughness    = toughness < 0.0f ? 0.0f : (toughness > 1.0f ? 1.0f : toughness);
    d->stocking_run_tendency = run_tendency < 0.0f ? 0.0f : (run_tendency > 2.0f ? 2.0f : run_tendency);
    d->stocking_tension      = tension < 0.0f ? 0.0f : (tension > 2.0f ? 2.0f : tension);
    d->stocking_adhesion     = adhesion < 0.0f ? 0.0f : (adhesion > 1.0f ? 1.0f : adhesion);
    d->stocking_pull_wrinkles = pull_wrinkles ? 1 : 0;
}

void draw_gl_set_stocking_pull(DrawGL *d, const float anchor_rest[3], float tent_r,
                               const float disp_world[3], float strain, const float anchor_rnrm[3])
{
    if (!d) return;
    if (!anchor_rest || tent_r <= 0.0005f || !disp_world) {
        memset(d->stocking_pull_anchor, 0, sizeof(d->stocking_pull_anchor));
        memset(d->stocking_pull_disp, 0, sizeof(d->stocking_pull_disp));
        return;
    }
    d->stocking_pull_anchor[0] = anchor_rest[0];
    d->stocking_pull_anchor[1] = anchor_rest[1];
    d->stocking_pull_anchor[2] = anchor_rest[2];
    d->stocking_pull_anchor[3] = tent_r;
    d->stocking_pull_disp[0]   = disp_world[0];
    d->stocking_pull_disp[1]   = disp_world[1];
    d->stocking_pull_disp[2]   = disp_world[2];
    d->stocking_pull_disp[3]   = strain < 0.0f ? 0.0f : (strain > 2.0f ? 2.0f : strain);
    if (anchor_rnrm) {
        d->stocking_pull_nrm[0] = anchor_rnrm[0];
        d->stocking_pull_nrm[1] = anchor_rnrm[1];
        d->stocking_pull_nrm[2] = anchor_rnrm[2];
    } else {
        d->stocking_pull_nrm[0] = 0.0f; d->stocking_pull_nrm[1] = 0.0f; d->stocking_pull_nrm[2] = 1.0f;
    }
    d->stocking_pull_nrm[3] = d->stocking_pull_wrinkles ? 1.0f : 0.0f;
}

void draw_gl_set_stocking_wet_tex(DrawGL *d, int w, int h, const uint8_t *rgba, int active)
{
    if (!d) return;
    d->stocking_wet_active = active ? 1 : 0;
    if (!rgba || w <= 0 || h <= 0) return;
    if (!d->tex_wet) glGenTextures(1, &d->tex_wet);
    glActiveTexture((GLenum)(GL_TEXTURE0 + 1));
    glBindTexture(GL_TEXTURE_2D, d->tex_wet);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void draw_gl_set_stocking_liquid(DrawGL *d, float r, float g, float b, float opacity)
{
    if (!d) return;
    d->stocking_liquid_rgba[0] = r < 0.0f ? 0.0f : (r > 1.0f ? 1.0f : r);
    d->stocking_liquid_rgba[1] = g < 0.0f ? 0.0f : (g > 1.0f ? 1.0f : g);
    d->stocking_liquid_rgba[2] = b < 0.0f ? 0.0f : (b > 1.0f ? 1.0f : b);
    d->stocking_liquid_rgba[3] = opacity < 0.0f ? 0.0f : (opacity > 1.0f ? 1.0f : opacity);
}

void draw_gl_set_liquid_particles(DrawGL *d, int count, const float *pts_8f)
{
    if (!d) return;
    if (!pts_8f || count <= 0) { d->air_count = 0; return; }
    if (count > 96) count = 96;
    memcpy(d->air_pts, pts_8f, (size_t)count * 8 * sizeof(float));
    d->air_count = count;
}

void draw_gl_set_fluid_ubo(DrawGL *d, const float *ubo_776f)
{
    if (!d || !d->ubo_fluid || !ubo_776f) return;
    glBindBuffer(GL_UNIFORM_BUFFER, d->ubo_fluid);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr)(776 * sizeof(float)), ubo_776f);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void draw_gl_set_studio_lighting(DrawGL *d, float azim_deg, float elev_deg,
                                 float temp, float bloom, float dof)
{
    if (!d) return;
    d->light_azim = azim_deg;
    d->light_elev = elev_deg < -20.0f ? -20.0f : (elev_deg > 85.0f ? 85.0f : elev_deg);
    d->light_temp = (temp > 1.5f) ? 2.0f : (temp < -1.0f ? -1.0f : (temp > 1.0f ? 1.0f : temp));
    d->bloom = bloom < 0.0f ? 0.0f : (bloom > 1.0f ? 1.0f : bloom);
    d->dof = dof < 0.0f ? 0.0f : (dof > 1.0f ? 1.0f : dof);
    d->custom_light = 1;
    d->shadow_valid = 0;
}

typedef struct StockPickCtx {
    float ro[3], rd[3];
    float arm[16];
    float top_l, top_r;
    float best_t;
    int   hit;
    float world[3], wnrm[3], rest[3], rnrm[3];
} StockPickCtx;

static void stock_pick_xform_pt(const float m[16], const float p[3], float o[3])
{
    o[0] = m[0]*p[0] + m[4]*p[1] + m[8]*p[2]  + m[12];
    o[1] = m[1]*p[0] + m[5]*p[1] + m[9]*p[2]  + m[13];
    o[2] = m[2]*p[0] + m[6]*p[1] + m[10]*p[2] + m[14];
}

static void stock_pick_xform_nrm(const float m[16], const float n[3], float o[3])
{
    float x = m[0]*n[0] + m[4]*n[1] + m[8]*n[2];
    float y = m[1]*n[0] + m[5]*n[1] + m[9]*n[2];
    float z = m[2]*n[0] + m[6]*n[1] + m[10]*n[2];
    float l = sqrtf(x*x + y*y + z*z);
    if (l > 1e-6f) { o[0] = x/l; o[1] = y/l; o[2] = z/l; }
    else { o[0] = 0.0f; o[1] = 0.0f; o[2] = 1.0f; }
}

static void stock_pick_test_tri(StockPickCtx *ctx,
                                const float p0[3], const float p1[3], const float p2[3],
                                const float n0[3], const float n1[3], const float n2[3],
                                const float r0[3], const float r1[3], const float r2[3],
                                const float rn0[3], const float rn1[3], const float rn2[3])
{
    float w0[3], w1[3], w2[3];
    stock_pick_xform_pt(ctx->arm, p0, w0);
    stock_pick_xform_pt(ctx->arm, p1, w1);
    stock_pick_xform_pt(ctx->arm, p2, w2);
    float e1[3] = { w1[0] - w0[0], w1[1] - w0[1], w1[2] - w0[2] };
    float e2[3] = { w2[0] - w0[0], w2[1] - w0[1], w2[2] - w0[2] };
    float h[3]  = {
        ctx->rd[1]*e2[2] - ctx->rd[2]*e2[1],
        ctx->rd[2]*e2[0] - ctx->rd[0]*e2[2],
        ctx->rd[0]*e2[1] - ctx->rd[1]*e2[0]
    };
    float a = e1[0]*h[0] + e1[1]*h[1] + e1[2]*h[2];
    if (fabsf(a) < 1e-7f) return;
    float f = 1.0f / a;
    float s[3] = { ctx->ro[0] - w0[0], ctx->ro[1] - w0[1], ctx->ro[2] - w0[2] };
    float u = f * (s[0]*h[0] + s[1]*h[1] + s[2]*h[2]);
    if (u < 0.0f || u > 1.0f) return;
    float q[3] = {
        s[1]*e1[2] - s[2]*e1[1],
        s[2]*e1[0] - s[0]*e1[2],
        s[0]*e1[1] - s[1]*e1[0]
    };
    float v = f * (ctx->rd[0]*q[0] + ctx->rd[1]*q[1] + ctx->rd[2]*q[2]);
    if (v < 0.0f || u + v > 1.0f) return;
    float t = f * (e2[0]*q[0] + e2[1]*q[1] + e2[2]*q[2]);
    if (t <= 0.005f || t >= ctx->best_t) return;

    float w = 1.0f - u - v;
    float rp[3] = { w*r0[0] + u*r1[0] + v*r2[0], w*r0[1] + u*r1[1] + v*r2[1], w*r0[2] + u*r1[2] + v*r2[2] };
    /* Verify hit point lies inside the currently worn stocking height */
    float side = (rp[0] < -0.018f) ? 0.0f : ((rp[0] > 0.018f) ? 1.0f : (rp[0] + 0.018f) / 0.036f);
    float top_y = ctx->top_r + (ctx->top_l - ctx->top_r) * side;
    if (top_y < 0.018f || rp[1] > top_y + 0.005f || rp[1] > 0.950f) return;

    float wn_loc[3] = { w*n0[0] + u*n1[0] + v*n2[0], w*n0[1] + u*n1[1] + v*n2[1], w*n0[2] + u*n1[2] + v*n2[2] };
    float wn[3];
    stock_pick_xform_nrm(ctx->arm, wn_loc, wn);
    /* Front-facing check against camera ray */
    if (wn[0]*ctx->rd[0] + wn[1]*ctx->rd[1] + wn[2]*ctx->rd[2] > 0.08f) return;

    float rn[3] = { w*rn0[0] + u*rn1[0] + v*rn2[0], w*rn0[1] + u*rn1[1] + v*rn2[1], w*rn0[2] + u*rn1[2] + v*rn2[2] };
    float rl = sqrtf(rn[0]*rn[0] + rn[1]*rn[1] + rn[2]*rn[2]);
    if (rl > 1e-6f) { rn[0] /= rl; rn[1] /= rl; rn[2] /= rl; }

    ctx->best_t = t;
    ctx->hit = 1;
    ctx->world[0] = ctx->ro[0] + ctx->rd[0] * t;
    ctx->world[1] = ctx->ro[1] + ctx->rd[1] * t;
    ctx->world[2] = ctx->ro[2] + ctx->rd[2] * t;
    memcpy(ctx->wnrm, wn, sizeof(wn));
    memcpy(ctx->rest, rp, sizeof(rp));
    memcpy(ctx->rnrm, rn, sizeof(rn));
}

static void stock_pick_subdiv(StockPickCtx *ctx, const StockSubdiv *st)
{
    if (!st || !st->dyn_cpu || !st->rest_cpu || !st->idx_cpu || st->n_indices < 3) return;
    for (uint32_t i = 0; i + 2 < st->n_indices; i += 3) {
        uint32_t i0 = st->idx_cpu[i], i1 = st->idx_cpu[i + 1], i2 = st->idx_cpu[i + 2];
        if (i0 >= st->n_verts || i1 >= st->n_verts || i2 >= st->n_verts) continue;
        const float *d0 = st->dyn_cpu + 6 * (size_t)i0, *d1 = st->dyn_cpu + 6 * (size_t)i1, *d2 = st->dyn_cpu + 6 * (size_t)i2;
        const float *r0 = st->rest_cpu + 6 * (size_t)i0, *r1 = st->rest_cpu + 6 * (size_t)i1, *r2 = st->rest_cpu + 6 * (size_t)i2;
        stock_pick_test_tri(ctx, d0, d1, d2, d0 + 3, d1 + 3, d2 + 3, r0, r1, r2, r0 + 3, r1 + 3, r2 + 3);
    }
}

static void stock_pick_bare_feet(StockPickCtx *ctx, const BareFeetMesh *bf)
{
    if (!bf || !bf->dyn_cpu || !bf->verts || !bf->indices || bf->n_indices < 3) return;
    for (uint32_t i = 0; i + 2 < bf->n_indices; i += 3) {
        uint32_t i0 = bf->indices[i], i1 = bf->indices[i + 1], i2 = bf->indices[i + 2];
        if (i0 >= bf->n_verts || i1 >= bf->n_verts || i2 >= bf->n_verts) continue;
        const float *d0 = bf->dyn_cpu + ROBIN_BF_STRIDE_F * (size_t)i0;
        const float *d1 = bf->dyn_cpu + ROBIN_BF_STRIDE_F * (size_t)i1;
        const float *d2 = bf->dyn_cpu + ROBIN_BF_STRIDE_F * (size_t)i2;
        stock_pick_test_tri(ctx, d0, d1, d2, d0 + 3, d1 + 3, d2 + 3,
                            bf->verts[i0].pos, bf->verts[i1].pos, bf->verts[i2].pos,
                            bf->verts[i0].nrm, bf->verts[i1].nrm, bf->verts[i2].nrm);
    }
}

static void stock_pick_bare_body(StockPickCtx *ctx, const BareBodyMesh *bb)
{
    if (!bb || !bb->dyn_cpu || !bb->verts || !bb->indices || bb->n_indices < 3) return;
    for (uint32_t i = 0; i + 2 < bb->n_indices; i += 3) {
        uint32_t i0 = bb->indices[i], i1 = bb->indices[i + 1], i2 = bb->indices[i + 2];
        if (i0 >= bb->n_verts || i1 >= bb->n_verts || i2 >= bb->n_verts) continue;
        const float *d0 = bb->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i0;
        const float *d1 = bb->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i1;
        const float *d2 = bb->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i2;
        stock_pick_test_tri(ctx, d0, d1, d2, d0 + 3, d1 + 3, d2 + 3,
                            bb->verts[i0].pos, bb->verts[i1].pos, bb->verts[i2].pos,
                            bb->verts[i0].nrm, bb->verts[i1].nrm, bb->verts[i2].nrm);
    }
}

int draw_gl_pick_stocking_surface(const DrawGL *d, const float ray_o_w[3], const float ray_d_w[3],
                                  float out_world[3], float out_wnrm[3],
                                  float out_rest[3], float out_rnrm[3])
{
    if (!d || !ray_o_w || !ray_d_w || !d->last_arm_valid || !d->stocking_enabled) return 0;
    if (d->stocking_l <= 0.01f && d->stocking_r <= 0.01f) return 0;

    StockPickCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    memcpy(ctx.ro, ray_o_w, 3 * sizeof(float));
    float rdl = sqrtf(ray_d_w[0]*ray_d_w[0] + ray_d_w[1]*ray_d_w[1] + ray_d_w[2]*ray_d_w[2]);
    if (rdl < 1e-6f) return 0;
    ctx.rd[0] = ray_d_w[0] / rdl; ctx.rd[1] = ray_d_w[1] / rdl; ctx.rd[2] = ray_d_w[2] / rdl;
    memcpy(ctx.arm, d->last_arm, sizeof(ctx.arm));
    float st_max_top = (d->stocking_style == 0 || d->stocking_style == 3 || d->stocking_style == 5) ? 0.972f : 0.94f;
    ctx.top_l = d->stocking_l * st_max_top;
    ctx.top_r = d->stocking_r * st_max_top;
    ctx.best_t = 1e9f;

    if (d->last_draw_body) {
        stock_pick_bare_body(&ctx, &d->body);
        if (d->last_omit_bare_feet) {
            stock_pick_subdiv(&ctx, &d->st_shoe_feet_body);
        } else if (d->body_stock_dome.n_verts > 0) {
            stock_pick_bare_feet(&ctx, &d->body_stock_dome);
        }
    } else if (d->last_draw_feet) {
        stock_pick_subdiv(&ctx, &d->st_native_bare);
        stock_pick_bare_feet(&ctx, &d->feet_std);
    } else {
        stock_pick_subdiv(&ctx, &d->st_native_shoes);
    }

    if (!ctx.hit) return 0;
    if (out_world) memcpy(out_world, ctx.world, 3 * sizeof(float));
    if (out_wnrm)  memcpy(out_wnrm,  ctx.wnrm,  3 * sizeof(float));
    if (out_rest)  memcpy(out_rest,  ctx.rest,  3 * sizeof(float));
    if (out_rnrm)  memcpy(out_rnrm,  ctx.rnrm,  3 * sizeof(float));
    return 1;
}

typedef struct {
    float ro[3], rd[3], arm[16];
    float best_t;
    int   hit, zone, is_stocking;
    float world[3], wnrm[3], arm_pt[3], rest[3], rnrm[3];
} ModelPickCtx;

static void model_pick_test_tri(ModelPickCtx *ctx,
                                const float *p0, const float *p1, const float *p2,
                                const float *n0, const float *n1, const float *n2,
                                const float *r0, const float *r1, const float *r2,
                                const float *rn0, const float *rn1, const float *rn2,
                                int zone_hint, int is_stock)
{
    float w0[3], w1[3], w2[3];
    stock_pick_xform_pt(ctx->arm, p0, w0);
    stock_pick_xform_pt(ctx->arm, p1, w1);
    stock_pick_xform_pt(ctx->arm, p2, w2);
    float e1[3] = { w1[0] - w0[0], w1[1] - w0[1], w1[2] - w0[2] };
    float e2[3] = { w2[0] - w0[0], w2[1] - w0[1], w2[2] - w0[2] };
    float h[3]  = {
        ctx->rd[1]*e2[2] - ctx->rd[2]*e2[1],
        ctx->rd[2]*e2[0] - ctx->rd[0]*e2[2],
        ctx->rd[0]*e2[1] - ctx->rd[1]*e2[0]
    };
    float a = e1[0]*h[0] + e1[1]*h[1] + e1[2]*h[2];
    if (fabsf(a) < 1e-7f) return;
    float f = 1.0f / a;
    float s[3] = { ctx->ro[0] - w0[0], ctx->ro[1] - w0[1], ctx->ro[2] - w0[2] };
    float u = f * (s[0]*h[0] + s[1]*h[1] + s[2]*h[2]);
    if (u < 0.0f || u > 1.0f) return;
    float q[3] = {
        s[1]*e1[2] - s[2]*e1[1],
        s[2]*e1[0] - s[0]*e1[2],
        s[0]*e1[1] - s[1]*e1[0]
    };
    float v = f * (ctx->rd[0]*q[0] + ctx->rd[1]*q[1] + ctx->rd[2]*q[2]);
    if (v < 0.0f || u + v > 1.0f) return;
    float t = f * (e2[0]*q[0] + e2[1]*q[1] + e2[2]*q[2]);
    if (t <= 0.005f || t >= ctx->best_t) return;

    float w = 1.0f - u - v;
    float wn_loc[3] = { w*n0[0] + u*n1[0] + v*n2[0], w*n0[1] + u*n1[1] + v*n2[1], w*n0[2] + u*n1[2] + v*n2[2] };
    float wn[3];
    stock_pick_xform_nrm(ctx->arm, wn_loc, wn);
    /* Allow two-sided cloth/hair (skirt/hair), require front-facing for body/stocking */
    if (zone_hint != 3 && zone_hint != 1) {
        if (wn[0]*ctx->rd[0] + wn[1]*ctx->rd[1] + wn[2]*ctx->rd[2] > 0.15f) return;
    }

    float ap[3] = { w*p0[0] + u*p1[0] + v*p2[0], w*p0[1] + u*p1[1] + v*p2[1], w*p0[2] + u*p1[2] + v*p2[2] };
    float rp[3] = {
        r0 ? (w*r0[0] + u*r1[0] + v*r2[0]) : ap[0],
        r0 ? (w*r0[1] + u*r1[1] + v*r2[1]) : ap[1],
        r0 ? (w*r0[2] + u*r1[2] + v*r2[2]) : ap[2]
    };
    float rn[3] = {
        rn0 ? (w*rn0[0] + u*rn1[0] + v*rn2[0]) : wn_loc[0],
        rn0 ? (w*rn0[1] + u*rn1[1] + v*rn2[1]) : wn_loc[1],
        rn0 ? (w*rn0[2] + u*rn1[2] + v*rn2[2]) : wn_loc[2]
    };
    float rl = sqrtf(rn[0]*rn[0] + rn[1]*rn[1] + rn[2]*rn[2]);
    if (rl > 1e-6f) { rn[0] /= rl; rn[1] /= rl; rn[2] /= rl; }

    int z = zone_hint;
    if (z <= 0) {
        if (ap[1] >= 1.30f) z = 1;
        else if (ap[1] >= 0.86f && fabsf(ap[0]) > 0.165f) z = 4;
        else if (ap[1] >= 0.83f) z = 2;
        else if (ap[1] >= 0.09f) z = 5;
        else z = 6;
    }

    ctx->best_t      = t;
    ctx->hit         = 1;
    ctx->zone        = z;
    ctx->is_stocking = is_stock;
    ctx->world[0]    = ctx->ro[0] + ctx->rd[0] * t;
    ctx->world[1]    = ctx->ro[1] + ctx->rd[1] * t;
    ctx->world[2]    = ctx->ro[2] + ctx->rd[2] * t;
    memcpy(ctx->wnrm,   wn, sizeof(wn));
    memcpy(ctx->arm_pt, ap, sizeof(ap));
    memcpy(ctx->rest,   rp, sizeof(rp));
    memcpy(ctx->rnrm,   rn, sizeof(rn));
}

int draw_gl_pick_model_surface(const DrawGL *d, const float ray_o_w[3], const float ray_d_w[3],
                               float out_world[3], float out_wnrm[3],
                               float out_arm[3], float out_rest[3], float out_rnrm[3],
                               int *out_zone, int *out_is_stocking)
{
    if (!d || !ray_o_w || !ray_d_w || !d->last_arm_valid) return 0;
    float rdl = sqrtf(ray_d_w[0]*ray_d_w[0] + ray_d_w[1]*ray_d_w[1] + ray_d_w[2]*ray_d_w[2]);
    if (rdl < 1e-6f) return 0;

    ModelPickCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    memcpy(ctx.ro, ray_o_w, 3 * sizeof(float));
    ctx.rd[0] = ray_d_w[0] / rdl; ctx.rd[1] = ray_d_w[1] / rdl; ctx.rd[2] = ray_d_w[2] / rdl;
    memcpy(ctx.arm, d->last_arm, sizeof(ctx.arm));
    ctx.best_t = 1e9f;

    /* 1. Full live-skinned outfit / hair / head / skirt / limbs mesh */
    if (d->dyn_cpu && d->ib_full_cpu && d->n_full_tris > 0) {
        int peeling = (d->outer_peel > 0.005f && !d->outer_hidden) || (d->skirt_peel > 0.005f && !d->skirt_hidden);
        const uint32_t *ib = (peeling && d->ib_peel_cpu) ? d->ib_peel_cpu : d->ib_full_cpu;
        int hide_outer = d->outer_hidden || d->clothes_hidden;
        int hide_skirt = d->skirt_hidden || d->clothes_hidden;
        int hide_shoes = d->shoes_hidden;
        for (uint32_t t = 0; t < d->n_full_tris; t++) {
            uint8_t g = d->tri_garment ? d->tri_garment[t] : 0;
            if ((g == 1 && hide_outer) || (g == 2 && hide_skirt) || (g == 3 && hide_shoes)) continue;
            uint32_t i0 = ib[3 * (size_t)t], i1 = ib[3 * (size_t)t + 1], i2 = ib[3 * (size_t)t + 2];
            if (i0 == i1 || i1 == i2 || i0 == i2) continue;
            if (i0 >= d->n_verts || i1 >= d->n_verts || i2 >= d->n_verts) continue;
            const float *v0 = d->dyn_cpu + 13 * (size_t)i0;
            const float *v1 = d->dyn_cpu + 13 * (size_t)i1;
            const float *v2 = d->dyn_cpu + 13 * (size_t)i2;
            int zhint = (g == 2) ? 3 : (g == 3) ? 6 : (g == 1) ? 2 : 0;
            model_pick_test_tri(&ctx, v0, v1, v2, v0 + 3, v1 + 3, v2 + 3,
                                NULL, NULL, NULL, NULL, NULL, NULL, zhint, 0);
        }
    }

    /* 2. Bare body mesh (when visible in any undressed/peel mode) */
    if (d->last_draw_body && d->body.dyn_cpu && d->body.verts && d->body.indices) {
        for (uint32_t i = 0; i + 2 < d->body.n_indices; i += 3) {
            uint32_t i0 = d->body.indices[i], i1 = d->body.indices[i + 1], i2 = d->body.indices[i + 2];
            if (i0 >= d->body.n_verts || i1 >= d->body.n_verts || i2 >= d->body.n_verts) continue;
            const float *v0 = d->body.dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i0;
            const float *v1 = d->body.dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i1;
            const float *v2 = d->body.dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i2;
            model_pick_test_tri(&ctx, v0, v1, v2, v0 + 3, v1 + 3, v2 + 3,
                                d->body.verts[i0].pos, d->body.verts[i1].pos, d->body.verts[i2].pos,
                                d->body.verts[i0].nrm, d->body.verts[i1].nrm, d->body.verts[i2].nrm,
                                0, 0);
        }
    }

    /* 3. Bare feet mesh (when shoes removed) */
    if (d->last_draw_feet && d->feet.dyn_cpu && d->feet.verts && d->feet.indices) {
        for (uint32_t i = 0; i + 2 < d->feet.n_indices; i += 3) {
            uint32_t i0 = d->feet.indices[i], i1 = d->feet.indices[i + 1], i2 = d->feet.indices[i + 2];
            if (i0 >= d->feet.n_verts || i1 >= d->feet.n_verts || i2 >= d->feet.n_verts) continue;
            const float *v0 = d->feet.dyn_cpu + ROBIN_BF_STRIDE_F * (size_t)i0;
            const float *v1 = d->feet.dyn_cpu + ROBIN_BF_STRIDE_F * (size_t)i1;
            const float *v2 = d->feet.dyn_cpu + ROBIN_BF_STRIDE_F * (size_t)i2;
            model_pick_test_tri(&ctx, v0, v1, v2, v0 + 3, v1 + 3, v2 + 3,
                                d->feet.verts[i0].pos, d->feet.verts[i1].pos, d->feet.verts[i2].pos,
                                d->feet.verts[i0].nrm, d->feet.verts[i1].nrm, d->feet.verts[i2].nrm,
                                6, 0);
        }
    }

    /* 4. Active stocking surface override when visible and unoccluded */
    if (d->stocking_enabled && (d->stocking_l > 0.01f || d->stocking_r > 0.01f)) {
        float sw[3], swn[3], sr[3], srn[3];
        if (draw_gl_pick_stocking_surface(d, ray_o_w, ray_d_w, sw, swn, sr, srn)) {
            float dx = sw[0] - ctx.ro[0], dy = sw[1] - ctx.ro[1], dz = sw[2] - ctx.ro[2];
            float st = dx * ctx.rd[0] + dy * ctx.rd[1] + dz * ctx.rd[2];
            if (!ctx.hit || st <= ctx.best_t + 0.006f) {
                ctx.hit         = 1;
                ctx.best_t      = st;
                ctx.zone        = 5;
                ctx.is_stocking = 1;
                memcpy(ctx.world, sw,  sizeof(sw));
                memcpy(ctx.wnrm,  swn, sizeof(swn));
                memcpy(ctx.rest,  sr,  sizeof(sr));
                memcpy(ctx.rnrm,  srn, sizeof(srn));
            }
        }
    }

    if (!ctx.hit) return 0;
    if (out_world)       memcpy(out_world, ctx.world,  3 * sizeof(float));
    if (out_wnrm)        memcpy(out_wnrm,  ctx.wnrm,   3 * sizeof(float));
    if (out_arm)         memcpy(out_arm,   ctx.arm_pt, 3 * sizeof(float));
    if (out_rest)        memcpy(out_rest,  ctx.rest,   3 * sizeof(float));
    if (out_rnrm)        memcpy(out_rnrm,  ctx.rnrm,   3 * sizeof(float));
    if (out_zone)        *out_zone        = ctx.zone;
    if (out_is_stocking) *out_is_stocking = ctx.is_stocking;
    return 1;
}
const RobinGpuCaps    *draw_gl_caps(const DrawGL *d)    { return d ? &d->caps : NULL; }
const RobinGpuProfile *draw_gl_profile(const DrawGL *d) { return d ? &d->profile : NULL; }

static void apply_cull(int c) { if (c == CULL_NONE) glDisable(GL_CULL_FACE); else { glEnable(GL_CULL_FACE); glCullFace(c == CULL_FRONT ? GL_FRONT : GL_BACK); } }

static void bind_slot(const DrawGL *d, const SlotDraw *sd, int pt_light)
{
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, d->ubo_mats[sd->material]);
    for (int i = 0; i < 9; i++) {
        glActiveTexture((GLenum)(GL_TEXTURE0 + i));
        int ti = sd->tex[i], ok = (ti >= 0 && ti < ROBIN_MAX_TEX && d->tex[ti]);
        GLuint fallback = (i == 2 || i == 3) ? d->tex_neutral : d->tex_white;
        glBindTexture(GL_TEXTURE_2D, ok ? d->tex[ti] : fallback);
        glBindSampler((GLuint)i, (i == 1 && pt_light) ? d->samp_nearest : (ok && !d->tex_has_mip[ti] ? d->samp_lin_nomip : d->samp_lin));
    }
}

static void draw_slot(const SlotDraw *sd)
{
    glDrawElements(GL_TRIANGLES, (GLsizei)sd->index_count, GL_UNSIGNED_INT, (const void *)((uintptr_t)sd->index_start * sizeof(uint32_t)));
}

int draw_gl_frame(DrawGL *d, const BodyPack *pk, const BodyFrame *fr, const DrawView *v, int pose_dirty)
{
    if (!d || !pk || !fr || !v) return -1;
    if (pose_dirty || !d->has_vb) {
        geom_scene_build_vb(&d->sc, pk, fr, d->dyn_cpu);
        GLsizeiptr vb_sz = (GLsizeiptr)((size_t)d->n_verts * 13 * sizeof(float));
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_dyn);
        glBufferData(GL_ARRAY_BUFFER, vb_sz, NULL, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, vb_sz, d->dyn_cpu);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        d->has_vb = 1; d->shadow_valid = 0; d->feet_vb_valid = 0; d->body_vb_valid = 0;
        d->st_native_shoes.dyn_dirty = 1; d->st_native_bare.dyn_dirty = 1; d->st_shoe_feet_body.dyn_dirty = 1;
    }

    int peeling_outer = (d->outer_peel > 0.005f && !d->outer_hidden);
    int peeling_skirt = (d->skirt_peel > 0.005f && !d->skirt_hidden);
    int hide_clothes = d->clothes_hidden || d->outer_hidden || d->skirt_hidden || d->inner_bare || peeling_outer || peeling_skirt;
    int draw_body = (hide_clothes && d->vao_body && d->body.n_verts > 0 && d->body.n_indices > 0 && !d->mat_hidden[0]);
    int draw_feet = (!draw_body && d->shoes_hidden && d->vao_feet && d->feet.n_verts > 0 && d->feet.n_indices > 0 && !d->mat_hidden[0]);
    int draw_stocking = (d->stocking_enabled && (d->stocking_l > 0.01f || d->stocking_r > 0.01f)
                         && d->vao_body && d->body.n_verts > 0 && !d->mat_hidden[0]);
    int use_lower_body = (draw_body && !d->outer_hidden && !peeling_outer && d->vao_body_lower && d->n_body_lower_idx > 0);
    int omit_bare_feet = (draw_body && !d->shoes_hidden && !d->inner_bare);
    GLuint   body_vao  = d->vao_body;
    uint32_t body_nidx = d->body.n_indices;
    if (use_lower_body && omit_bare_feet && d->vao_body_lower_no_feet && d->n_body_lower_no_feet_idx > 0) {
        body_vao = d->vao_body_lower_no_feet; body_nidx = d->n_body_lower_no_feet_idx;
    } else if (use_lower_body) {
        body_vao = d->vao_body_lower; body_nidx = d->n_body_lower_idx;
    } else if (omit_bare_feet && d->vao_body_no_feet && d->n_body_no_feet_idx > 0) {
        body_vao = d->vao_body_no_feet; body_nidx = d->n_body_no_feet_idx;
    }

    if (draw_feet && !d->feet_vb_valid) {
        bare_feet_skin(&d->feet, pk, fr, d->dyn_cpu);
        GLsizeiptr fsz = (GLsizeiptr)((size_t)d->feet.n_verts * ROBIN_BF_STRIDE_F * sizeof(float));
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_feet);
        glBufferData(GL_ARRAY_BUFFER, fsz, NULL, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, fsz, d->feet.dyn_cpu);
        if (d->feet_std.n_verts > 0 && d->vb_feet_std) {
            std_feet_skin(&d->feet_std, pk, fr, d->dyn_cpu);
            GLsizeiptr ssz = (GLsizeiptr)((size_t)d->feet_std.n_verts * ROBIN_BF_STRIDE_F * sizeof(float));
            glBindBuffer(GL_ARRAY_BUFFER, d->vb_feet_std);
            glBufferData(GL_ARRAY_BUFFER, ssz, NULL, GL_STREAM_DRAW);
            glBufferSubData(GL_ARRAY_BUFFER, 0, ssz, d->feet_std.dyn_cpu);
        }
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        d->feet_vb_valid = 1;
    }
    if (draw_body && (!d->body_vb_valid || d->soft_body.active || d->last_body_mode != (use_lower_body | (omit_bare_feet << 1)))) {
        d->last_body_mode = (use_lower_body | (omit_bare_feet << 1));
        bare_body_skin(&d->body, pk, fr, &d->soft_body, use_lower_body, omit_bare_feet);
        GLsizeiptr bsz = (GLsizeiptr)((size_t)d->body.n_verts * ROBIN_BB_STRIDE_F * sizeof(float));
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_body);
        glBufferData(GL_ARRAY_BUFFER, bsz, NULL, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, bsz, d->body.dyn_cpu);
        if (draw_stocking && !omit_bare_feet && d->body_stock_dome.n_verts > 0 && d->vb_body_stock_std && d->body_stock_dyn_cpu) {
            bare_feet_skin(&d->body_stock_dome, pk, fr, NULL);
            memcpy(d->body_stock_dyn_cpu, d->body.dyn_cpu, (size_t)bsz);
            size_t dsz = (size_t)d->body_stock_dome.n_verts * ROBIN_BF_STRIDE_F * sizeof(float);
            memcpy((uint8_t *)d->body_stock_dyn_cpu + (size_t)bsz, d->body_stock_dome.dyn_cpu, dsz);
            GLsizeiptr usz = bsz + (GLsizeiptr)dsz;
            glBindBuffer(GL_ARRAY_BUFFER, d->vb_body_stock_std);
            glBufferData(GL_ARRAY_BUFFER, usz, NULL, GL_STREAM_DRAW);
            glBufferSubData(GL_ARRAY_BUFFER, 0, usz, d->body_stock_dyn_cpu);
        }
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        d->body_vb_valid = 1;
    }

    const SlotDraw *body_slot = NULL;
    for (int s = 0; s < d->sc.n_slots; s++) {
        if (d->sc.slots[s].pass == 0 && d->sc.slots[s].material == 0) { body_slot = &d->sc.slots[s]; break; }
    }

    int rw = d->rw > 0 ? d->rw : d->w, rh = d->rh > 0 ? d->rh : d->h;
    DrawView v_eff = *v;
    if (d->custom_light) {
        float az = d->light_azim * 0.0174532925f;
        float el = d->light_elev * 0.0174532925f;
        float cel = cosf(el);
        /* Robin world is Blender Z-up with character facing -Y */
        v_eff.light[0] = sinf(az) * cel;
        v_eff.light[1] = -cosf(az) * cel;
        v_eff.light[2] = sinf(el);
    }
    FrameCB fcb;
    geom_fill_frame_cb(&d->sc, pk, fr, &v_eff, rw, rh, d->profile.shadow_size, 1, &fcb);
    memcpy(d->last_arm, fcb.arm, sizeof(d->last_arm));
    d->last_arm_valid      = 1;
    d->last_draw_body      = draw_body;
    d->last_draw_feet      = draw_feet;
    d->last_omit_bare_feet = omit_bare_feet;
    if (!d->want_alpha_rt) {
        fcb.floor[0] = d->bg_rgba[0]; fcb.floor[1] = d->bg_rgba[1]; fcb.floor[2] = d->bg_rgba[2];
    }
    glBindBuffer(GL_UNIFORM_BUFFER, d->ubo_frame); glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr)sizeof(FrameCB), &fcb);
    glBindBuffer(GL_UNIFORM_BUFFER, 0); glBindBufferBase(GL_UNIFORM_BUFFER, 0, d->ubo_frame);
    if (d->ubo_fluid) glBindBufferBase(GL_UNIFORM_BUFFER, 2, d->ubo_fluid);

    GLuint main_vao  = d->vao[0];
    GLuint shell_vao = d->vao[1];
    if ((peeling_outer || peeling_skirt) && d->ib_peel && d->ib_full_cpu && d->ib_peel_cpu && d->tri_garment && d->tri_cy) {
        if (d->peel_dirty) {
            float outer_cut = (d->outer_peel >= 0.98f) ? -1.0f : (1.40f - d->outer_peel * 0.62f);
            float skirt_cut = (d->skirt_peel >= 0.98f) ? -1.0f : (0.98f - d->skirt_peel * 0.56f);
            int hide_sh = d->shoes_hidden || d->inner_bare;
            memcpy(d->ib_peel_cpu, d->ib_full_cpu, (size_t)d->n_full_tris * 3 * sizeof(uint32_t));
            uint8_t *v_keep = (uint8_t *)calloc(d->n_verts, 1);
            for (uint32_t t_i = 0; t_i < d->n_full_tris; t_i++) {
                uint8_t g = d->tri_garment[t_i];
                int drop = 0;
                if (g == 1 && (d->outer_hidden || (peeling_outer && d->tri_cy[t_i] > outer_cut))) drop = 1;
                else if (g == 2 && (d->skirt_hidden || (peeling_skirt && d->tri_cy[t_i] > skirt_cut))) drop = 1;
                else if (g == 3 && hide_sh) drop = 1;
                if (drop) {
                    uint32_t i0 = d->ib_peel_cpu[3 * t_i];
                    d->ib_peel_cpu[3 * t_i + 1] = i0;
                    d->ib_peel_cpu[3 * t_i + 2] = i0;
                } else if (v_keep) {
                    v_keep[d->ib_peel_cpu[3 * t_i]] = 1;
                    v_keep[d->ib_peel_cpu[3 * t_i + 1]] = 1;
                    v_keep[d->ib_peel_cpu[3 * t_i + 2]] = 1;
                }
            }
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_peel);
            glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, (GLsizeiptr)((size_t)d->n_full_tris * 3 * sizeof(uint32_t)), d->ib_peel_cpu);
            if (d->n_shell_idx > 0 && d->sh_full_cpu && d->sh_peel_cpu) {
                memcpy(d->sh_peel_cpu, d->sh_full_cpu, (size_t)d->n_sh_alloc * sizeof(uint32_t));
                for (uint32_t s_i = 0; s_i + 2 < d->n_shell_idx; s_i += 3) {
                    uint32_t i0 = d->sh_peel_cpu[s_i], i1 = d->sh_peel_cpu[s_i + 1], i2 = d->sh_peel_cpu[s_i + 2];
                    if (v_keep && !(v_keep[i0] && v_keep[i1] && v_keep[i2])) {
                        d->sh_peel_cpu[s_i + 1] = i0; d->sh_peel_cpu[s_i + 2] = i0;
                    }
                }
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_shell_peel);
                glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, (GLsizeiptr)((size_t)d->n_sh_alloc * sizeof(uint32_t)), d->sh_peel_cpu);
            }
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
            free(v_keep);
            d->peel_dirty = 0;
        }
        main_vao  = d->vao_peel[0];
        shell_vao = d->vao_peel[1];
    } else if (draw_body) {
        if (!d->outer_hidden && !d->skirt_hidden && d->inner_bare) {
            if (d->vao_inner_bare[0]) {
                main_vao  = d->vao_inner_bare[0];
                shell_vao = d->vao_inner_bare[1];
            }
        } else if (d->outer_hidden && !d->skirt_hidden && d->vao_no_outer[0]) {
            main_vao  = d->shoes_hidden ? d->vao_no_outer_bare[0] : d->vao_no_outer[0];
            shell_vao = d->shoes_hidden ? d->vao_no_outer_bare[1] : d->vao_no_outer[1];
        } else if (!d->outer_hidden && d->skirt_hidden && d->vao_no_skirt[0]) {
            main_vao  = d->shoes_hidden ? d->vao_no_skirt_bare[0] : d->vao_no_skirt[0];
            shell_vao = d->shoes_hidden ? d->vao_no_skirt_bare[1] : d->vao_no_skirt[1];
        } else if (d->vao_nude[0]) {
            main_vao = d->vao_nude[0]; shell_vao = d->vao_nude[1];
        }
    } else if (d->shoes_hidden && d->vao_bare[0]) { main_vao = d->vao_bare[0]; shell_vao = d->vao_bare[1]; }

    /* Pass 1: Shadow map (skipped when pose and light are unchanged) */
    int light_dirty = fabsf(fcb.light[0] - d->last_light[0]) > 1e-6f || fabsf(fcb.light[1] - d->last_light[1]) > 1e-6f ||
                      fabsf(fcb.light[2] - d->last_light[2]) > 1e-6f;
    if (!d->shadow_valid || light_dirty) {
        glBindFramebuffer(GL_FRAMEBUFFER, d->shadow_fbo); glViewport(0, 0, d->profile.shadow_size, d->profile.shadow_size);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE); glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
        glDisable(GL_CULL_FACE); glDisable(GL_BLEND); CLEAR_DEPTH_1(); glClear(GL_DEPTH_BUFFER_BIT);
        glUseProgram(d->prog[P_SHADOW]); glBindVertexArray(main_vao);
        for (int s = 0; s < d->sc.n_slots; s++) {
            const SlotDraw *sd = &d->sc.slots[s];
            if (sd->pass == 0 && !sd->eye && sd->index_count && !d->mat_hidden[sd->material]) draw_slot(sd);
        }
        if (draw_feet) {
            glUseProgram(d->prog[P_FEET_SHADOW]);
            glBindVertexArray(d->vao_feet);
            glDrawElements(GL_TRIANGLES, (GLsizei)d->feet.n_indices, GL_UNSIGNED_INT, (const void *)0);
        }
        if (draw_body) {
            glUseProgram(d->prog[P_FEET_SHADOW]);
            glBindVertexArray(body_vao);
            glDrawElements(GL_TRIANGLES, (GLsizei)body_nidx, GL_UNSIGNED_INT, (const void *)0);
        }
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        memcpy(d->last_light, fcb.light, sizeof d->last_light); d->shadow_valid = 1;
    }

    /* Pass 2: Main shaded pass (supersampled rw x rh + MSAA) */
    glBindFramebuffer(GL_FRAMEBUFFER, d->profile.msaa_samples >= 2 ? d->msaa_fbo : d->resolve_fbo);
    glViewport(0, 0, rw, rh);
    glClearColor(d->bg_rgba[0], d->bg_rgba[1], d->bg_rgba[2], d->bg_rgba[3]); CLEAR_DEPTH_1();
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS); glFrontFace(GL_CCW); glDisable(GL_BLEND);
    glActiveTexture((GLenum)(GL_TEXTURE0 + 9)); glBindTexture(GL_TEXTURE_2D, d->shadow_tex); glBindSampler(9, d->samp_shadow);
    glActiveTexture((GLenum)(GL_TEXTURE0 + 10)); glBindTexture(GL_TEXTURE_2D, d->tex_wet ? d->tex_wet : d->tex_white); glBindSampler(10, 0);

    glBindVertexArray(main_vao);
    for (int s = 0; s < d->sc.n_slots; s++) {
        const SlotDraw *sd = &d->sc.slots[s];
        if (sd->pass != 0 || sd->eye || !sd->index_count || d->mat_hidden[sd->material]) continue;
        apply_cull(sd->cull); bind_slot(d, sd, 0);
        if (sd->shader == BODY_SHADER_FACE) {
            glUseProgram(d->prog[P_FACE]);
            if (d->loc_face_wet >= 0) glUniform1i(d->loc_face_wet, 10);
            if (d->loc_face_liq >= 0) glUniform4f(d->loc_face_liq, d->stocking_liquid_rgba[0], d->stocking_liquid_rgba[1], d->stocking_liquid_rgba[2], d->stocking_liquid_rgba[3]);
            if (d->loc_face_wcfg >= 0) glUniform4f(d->loc_face_wcfg, d->stocking_wet_active ? 1.0f : 0.0f, 1.0f, 0.0022f, 0.0f);
        } else {
            glUseProgram(d->prog[P_BODY]);
            if (d->loc_taps_body >= 0) glUniform1i(d->loc_taps_body, d->profile.shadow_taps);
            if (d->loc_body_wet >= 0) glUniform1i(d->loc_body_wet, 10);
            if (d->loc_body_liq >= 0) glUniform4f(d->loc_body_liq, d->stocking_liquid_rgba[0], d->stocking_liquid_rgba[1], d->stocking_liquid_rgba[2], d->stocking_liquid_rgba[3]);
            if (d->loc_body_wcfg >= 0) glUniform4f(d->loc_body_wcfg, d->stocking_wet_active ? 1.0f : 0.0f, 1.0f, 0.0022f, 0.0f);
        }
        draw_slot(sd);
    }

    if (draw_feet && body_slot) {
        apply_cull(CULL_BACK);
        bind_slot(d, body_slot, 0);
        glUseProgram(d->prog[P_FEET]);
        if (d->loc_taps_feet >= 0) glUniform1i(d->loc_taps_feet, d->profile.shadow_taps);
        if (d->loc_feet_wet >= 0) glUniform1i(d->loc_feet_wet, 10);
        if (d->loc_feet_liq >= 0) glUniform4f(d->loc_feet_liq, d->stocking_liquid_rgba[0], d->stocking_liquid_rgba[1], d->stocking_liquid_rgba[2], d->stocking_liquid_rgba[3]);
        if (d->loc_feet_wcfg >= 0) glUniform4f(d->loc_feet_wcfg, d->stocking_wet_active ? 1.0f : 0.0f, 1.0f, 0.0022f, 0.0f);
        glBindVertexArray(d->vao_feet);
        glDrawElements(GL_TRIANGLES, (GLsizei)d->feet.n_indices, GL_UNSIGNED_INT, (const void *)0);
    }

    if (draw_body && body_slot) {
        GLuint bb_vao = d->vao_stock_body ? d->vao_stock_body : body_vao;
        uint32_t bb_nidx = d->body.n_indices;
        if (use_lower_body && omit_bare_feet && d->vao_stock_body_lower_no_feet) {
            bb_vao = d->vao_stock_body_lower_no_feet; bb_nidx = d->n_body_lower_no_feet_idx;
        } else if (use_lower_body && d->vao_stock_body_lower) {
            bb_vao = d->vao_stock_body_lower; bb_nidx = d->n_body_lower_idx;
        } else if (omit_bare_feet && d->vao_stock_body_no_feet) {
            bb_vao = d->vao_stock_body_no_feet; bb_nidx = d->n_body_no_feet_idx;
        }
        apply_cull(CULL_BACK);
        bind_slot(d, body_slot, 0);
        glUseProgram(d->prog[P_BARE_BODY]);
        if (d->loc_taps_bare_body >= 0) glUniform1i(d->loc_taps_bare_body, d->profile.shadow_taps);
        if (d->loc_bbody_wet >= 0) glUniform1i(d->loc_bbody_wet, 10);
        if (d->loc_bbody_liq >= 0) glUniform4f(d->loc_bbody_liq, d->stocking_liquid_rgba[0], d->stocking_liquid_rgba[1], d->stocking_liquid_rgba[2], d->stocking_liquid_rgba[3]);
        if (d->loc_bbody_wcfg >= 0) glUniform4f(d->loc_bbody_wcfg, d->stocking_wet_active ? 1.0f : 0.0f, 1.0f, 0.0022f, 0.0f);
        glBindVertexArray(bb_vao);
        glDrawElements(GL_TRIANGLES, (GLsizei)bb_nidx, GL_UNSIGNED_INT, (const void *)0);
    }

    if (d->n_shell_idx > 0) {
        glBindVertexArray(shell_vao); apply_cull(CULL_FRONT); glUseProgram(d->prog[P_OUTLINE]);
        if (d->loc_taps_outline >= 0) glUniform1i(d->loc_taps_outline, d->profile.shadow_taps);
        for (int s = 0; s < d->sc.n_slots; s++) {
            const SlotDraw *sd = &d->sc.slots[s];
            if (!sd->pass || !sd->index_count || d->mat_hidden[sd->material]) continue;
            bind_slot(d, sd, 0);
            if (d->loc_outline_is_face >= 0) glUniform1i(d->loc_outline_is_face, sd->shader == BODY_SHADER_FACE ? 1 : 0);
            draw_slot(sd);
        }
        if (draw_feet && body_slot) {
            bind_slot(d, body_slot, 0);
            glUseProgram(d->prog[P_FEET_OUTLINE]);
            if (d->loc_taps_feet_outline >= 0) glUniform1i(d->loc_taps_feet_outline, d->profile.shadow_taps);
            glBindVertexArray(d->vao_feet);
            glDrawElements(GL_TRIANGLES, (GLsizei)d->feet.n_indices, GL_UNSIGNED_INT, (const void *)0);
        }
        if (draw_body && body_slot) {
            bind_slot(d, body_slot, 0);
            glUseProgram(d->prog[P_FEET_OUTLINE]);
            if (d->loc_taps_feet_outline >= 0) glUniform1i(d->loc_taps_feet_outline, d->profile.shadow_taps);
            glBindVertexArray(body_vao);
            glDrawElements(GL_TRIANGLES, (GLsizei)body_nidx, GL_UNSIGNED_INT, (const void *)0);
        }
    }

    glDepthMask(GL_FALSE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    if (draw_stocking) {
        apply_cull(CULL_BACK);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(-1.5f, -1.5f);
        glUseProgram(d->prog[P_STOCKING]);
        if (d->loc_stocking_cfg >= 0) {
            glUniform4f(d->loc_stocking_cfg, 1.0f, d->stocking_denier, d->stocking_l, d->stocking_r);
        }
        if (d->loc_stocking_col >= 0) {
            glUniform4f(d->loc_stocking_col, d->stocking_rgb[0], d->stocking_rgb[1], d->stocking_rgb[2], (float)d->stocking_style);
        }
        if (d->loc_tear_count >= 0) glUniform1i(d->loc_tear_count, d->stocking_tear_count);
        for (int ti = 0; ti < d->stocking_tear_count && ti < 12; ti++) {
            const float *tp = d->stocking_tear_pos + 4 * ti;
            const float *tc = d->stocking_tear_cfg + 4 * ti;
            const float *tn = d->stocking_tear_nrm + 4 * ti;
            if (d->loc_tear_pos[ti] >= 0) glUniform4f(d->loc_tear_pos[ti], tp[0], tp[1], tp[2], tp[3]);
            if (d->loc_tear_cfg[ti] >= 0) glUniform4f(d->loc_tear_cfg[ti], tc[0], tc[1], tc[2], tc[3]);
            if (d->loc_tear_nrm[ti] >= 0) glUniform4f(d->loc_tear_nrm[ti], tn[0], tn[1], tn[2], tn[3]);
        }
        if (d->loc_pull_anchor >= 0) {
            glUniform4f(d->loc_pull_anchor, d->stocking_pull_anchor[0], d->stocking_pull_anchor[1],
                        d->stocking_pull_anchor[2], d->stocking_pull_anchor[3]);
        }
        if (d->loc_pull_disp >= 0) {
            glUniform4f(d->loc_pull_disp, d->stocking_pull_disp[0], d->stocking_pull_disp[1],
                        d->stocking_pull_disp[2], d->stocking_pull_disp[3]);
        }
        if (d->loc_pull_nrm >= 0) {
            glUniform4f(d->loc_pull_nrm, d->stocking_pull_nrm[0], d->stocking_pull_nrm[1],
                        d->stocking_pull_nrm[2], d->stocking_pull_wrinkles ? 1.0f : 0.0f);
        }
        if (d->loc_phys_cfg >= 0) {
            glUniform4f(d->loc_phys_cfg, d->stocking_tension, d->stocking_run_tendency,
                        d->stocking_adhesion, d->stocking_stiffness);
        }
        if (d->loc_liquid_col >= 0) {
            glUniform4f(d->loc_liquid_col, d->stocking_liquid_rgba[0], d->stocking_liquid_rgba[1],
                        d->stocking_liquid_rgba[2], d->stocking_liquid_rgba[3]);
        }
        if (d->loc_wet_cfg >= 0) {
            float pr = (float)(rw > rh ? rh : rw) / 480.0f;
            if (pr < 2.2f) pr = 2.2f;
            if (pr > 4.0f) pr = 4.0f;
            glUniform4f(d->loc_wet_cfg, d->stocking_wet_active ? 1.0f : 0.0f, pr, 0.0022f, 0.0f);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, d->tex_knit ? d->tex_knit : d->tex_white);
        glBindSampler(0, 0);
        if (d->loc_stocking_knit >= 0) glUniform1i(d->loc_stocking_knit, 0);
        glActiveTexture((GLenum)(GL_TEXTURE0 + 1));
        glBindTexture(GL_TEXTURE_2D, d->tex_wet ? d->tex_wet : d->tex_white);
        glBindSampler(1, 0);
        if (d->loc_stocking_wet >= 0) glUniform1i(d->loc_stocking_wet, 1);
        if (draw_body) {
            /* Unified continuous watertight rounded-toe stocking for barefoot body, or shoe-adapted mesh when shoes ON */
            GLuint st_vao = 0;
            uint32_t st_nidx = 0;
            if (omit_bare_feet) {
                if (use_lower_body && d->vao_stock_body_lower_no_feet) {
                    st_vao = d->vao_stock_body_lower_no_feet; st_nidx = d->n_body_lower_no_feet_idx;
                } else if (d->vao_stock_body_no_feet) {
                    st_vao = d->vao_stock_body_no_feet; st_nidx = d->n_body_no_feet_idx;
                }
            } else {
                if (use_lower_body && d->vao_stock_body_lower_std && d->n_body_stock_lower_std_idx > 0) {
                    st_vao = d->vao_stock_body_lower_std; st_nidx = d->n_body_stock_lower_std_idx;
                } else if (d->vao_stock_body_std && d->n_body_stock_std_idx > 0) {
                    st_vao = d->vao_stock_body_std; st_nidx = d->n_body_stock_std_idx;
                } else {
                    st_vao = use_lower_body ? d->vao_stock_body_lower : d->vao_stock_body;
                    st_nidx = use_lower_body ? d->n_body_lower_idx : d->body.n_indices;
                }
            }
            if (st_vao && st_nidx > 0) {
                glBindVertexArray(st_vao);
                glDrawElements(GL_TRIANGLES, (GLsizei)st_nidx, GL_UNSIGNED_INT, (const void *)0);
            }
            if (omit_bare_feet && d->st_shoe_feet_body.vao && d->st_shoe_feet_body.n_indices > 0) {
                stock_subdiv_skin(&d->st_shoe_feet_body, d->dyn_cpu);
                glBindVertexArray(d->st_shoe_feet_body.vao);
                glDrawElements(GL_TRIANGLES, (GLsizei)d->st_shoe_feet_body.n_indices, GL_UNSIGNED_INT, (const void *)0);
            }
        } else if (draw_feet) {
            /* Barefoot: 4x high-poly Phong-subdivided native legs + unified continuous watertight rounded-toe stocking feet! */
            if (d->st_native_bare.vao && d->st_native_bare.n_indices > 0) {
                stock_subdiv_skin(&d->st_native_bare, d->dyn_cpu);
                glBindVertexArray(d->st_native_bare.vao);
                glDrawElements(GL_TRIANGLES, (GLsizei)d->st_native_bare.n_indices, GL_UNSIGNED_INT, (const void *)0);
            }
            if (d->vao_stock_feet_std && d->feet_std.n_indices > 0) {
                glBindVertexArray(d->vao_stock_feet_std);
                glDrawElements(GL_TRIANGLES, (GLsizei)d->feet_std.n_indices, GL_UNSIGNED_INT, (const void *)0);
            }
        } else {
            /* Full Outfit with Shoes ON: 4x high-poly Phong-subdivided native legs + full foot skin inside BOTH high heels! */
            if (d->st_native_shoes.vao && d->st_native_shoes.n_indices > 0) {
                stock_subdiv_skin(&d->st_native_shoes, d->dyn_cpu);
                glBindVertexArray(d->st_native_shoes.vao);
                glDrawElements(GL_TRIANGLES, (GLsizei)d->st_native_shoes.n_indices, GL_UNSIGNED_INT, (const void *)0);
            }
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
    if (v->floor && d->show_floor) { glDisable(GL_CULL_FACE); glUseProgram(d->prog[P_FLOOR]); glBindVertexArray(d->vao[2]); glDrawArrays(GL_TRIANGLES, 0, 6); }
    glBindVertexArray(d->vao[0]);
    glUseProgram(d->prog[P_EYE]);
    for (int s = 0; s < d->sc.n_slots; s++) {
        const SlotDraw *sd = &d->sc.slots[s];
        if (sd->pass == 0 && sd->eye && sd->index_count && !d->mat_hidden[sd->material]) { apply_cull(sd->cull); bind_slot(d, sd, 1); draw_slot(sd); }
    }
    if (d->air_count > 0 && d->prog[P_LIQ_DROP]) {
        if (!d->vao_air) {
            glGenVertexArrays(1, &d->vao_air);
            glGenBuffers(1, &d->vb_air);
            glBindVertexArray(d->vao_air);
            glBindBuffer(GL_ARRAY_BUFFER, d->vb_air);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(96 * 6 * 6 * sizeof(float)), NULL, GL_STREAM_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, (const void *)0);
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 24, (const void *)12);
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 24, (const void *)20);
            glBindVertexArray(0);
        }
        float vbuf[96 * 6 * 6];
        const float *cam_m = v->cam;
        float cam_r[3] = { cam_m[0], cam_m[1], cam_m[2] };
        float cam_u[3] = { cam_m[4], cam_m[5], cam_m[6] };
        float cam_f[3] = { -cam_m[8], -cam_m[9], -cam_m[10] };
        int n = d->air_count > 96 ? 96 : d->air_count;
        int out_v = 0;
        for (int i = 0; i < n; i++) {
            const float *p = d->air_pts + i * 8;
            float px = p[0], py = p[1], pz = p[2];
            float vx = p[3], vy = p[4], vz = p[5];
            float rad = p[6] * 1.45f;
            float alpha = p[7];
            /* Align teardrop tail opposite velocity in camera plane */
            float spd = sqrtf(vx * vx + vy * vy + vz * vz);
            float upx = cam_u[0], upy = cam_u[1], upz = cam_u[2];
            if (spd > 0.08f) {
                float tx = -vx / spd, ty = -vy / spd, tz = -vz / spd;
                float dt_f = tx * cam_f[0] + ty * cam_f[1] + tz * cam_f[2];
                tx -= cam_f[0] * dt_f; ty -= cam_f[1] * dt_f; tz -= cam_f[2] * dt_f;
                float tl = sqrtf(tx * tx + ty * ty + tz * tz);
                if (tl > 0.05f) { upx = tx / tl; upy = ty / tl; upz = tz / tl; }
            }
            float rtx = upy * cam_f[2] - upz * cam_f[1];
            float rty = upz * cam_f[0] - upx * cam_f[2];
            float rtz = upx * cam_f[1] - upy * cam_f[0];
            float rl = sqrtf(rtx * rtx + rty * rty + rtz * rtz);
            if (rl > 1e-5f) { rtx /= rl; rty /= rl; rtz /= rl; }
            else { rtx = cam_r[0]; rty = cam_r[1]; rtz = cam_r[2]; }
            float stretch = 1.0f + (spd * 0.85f > 2.2f ? 2.2f : spd * 0.85f);
            float rx = rtx * rad, ry = rty * rad, rz = rtz * rad;
            float ux = upx * rad * stretch, uy = upy * rad * stretch, uz = upz * rad * stretch;
            static const float Q[6][2] = { {-1,-1},{1,-1},{1,1}, {-1,-1},{1,1},{-1,1} };
            for (int k = 0; k < 6; k++) {
                float *o = vbuf + (out_v++) * 6;
                o[0] = px + rx * Q[k][0] + ux * Q[k][1];
                o[1] = py + ry * Q[k][0] + uy * Q[k][1];
                o[2] = pz + rz * Q[k][0] + uz * Q[k][1];
                o[3] = Q[k][0]; o[4] = Q[k][1]; o[5] = alpha;
            }
        }
        glDisable(GL_CULL_FACE);
        glUseProgram(d->prog[P_LIQ_DROP]);
        if (d->loc_drop_liq >= 0) {
            glUniform4f(d->loc_drop_liq, d->stocking_liquid_rgba[0], d->stocking_liquid_rgba[1],
                        d->stocking_liquid_rgba[2], d->stocking_liquid_rgba[3]);
        }
        glBindVertexArray(d->vao_air);
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_air);
        glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(out_v * 6 * sizeof(float)), vbuf);
        glDrawArrays(GL_TRIANGLES, 0, out_v);
    }
    glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    glActiveTexture((GLenum)(GL_TEXTURE0 + 10)); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture((GLenum)(GL_TEXTURE0 + 9)); glBindTexture(GL_TEXTURE_2D, 0);

    /* Pass 2b: Bare-body normal & visibility mask G-buffer.
     * Pre-pass native preserved meshes depth-only so hair, choker, and gloved hands
     * occlude the bare body, then render bare body with alpha=1.0. Result: t_norm.a
     * is 1.0 strictly on visible bare-body pixels and 0.0 on all original meshes. */
    if (0 && draw_body && d->norm_fbo && d->norm_w == rw && d->norm_h == rh) {
        glBindFramebuffer(GL_FRAMEBUFFER, d->norm_fbo);
        glViewport(0, 0, rw, rh);
        glDisable(GL_BLEND); glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
        glClearColor(0.5f, 0.5f, 0.5f, 0.0f); CLEAR_DEPTH_1();
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glBindVertexArray(main_vao);
        glUseProgram(d->prog[P_BODY]);
        for (int s = 0; s < d->sc.n_slots; s++) {
            const SlotDraw *sd = &d->sc.slots[s];
            if (sd->pass != 0 || sd->eye || !sd->index_count || d->mat_hidden[sd->material]) continue;
            apply_cull(sd->cull);
            draw_slot(sd);
        }
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        apply_cull(CULL_BACK);
        glUseProgram(d->prog[P_NORM]);
        glBindVertexArray(body_vao);
        glDrawElements(GL_TRIANGLES, (GLsizei)body_nidx, GL_UNSIGNED_INT, (const void *)0);
        glBindVertexArray(0);
    }

    /* Pass 3: MSAA blit + SSAA Downscale + CAS Crisp Sharpen & sRGB OETF */
    if (d->profile.msaa_samples >= 2) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, d->msaa_fbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, d->resolve_fbo);
        glReadBuffer(GL_COLOR_ATTACHMENT0); glBlitFramebuffer(0, 0, rw, rh, 0, 0, rw, rh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, d->w, d->h);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, d->resolve_tex); glBindSampler(0, d->samp_resolve);
    glActiveTexture((GLenum)(GL_TEXTURE0 + 1)); glBindTexture(GL_TEXTURE_2D, d->norm_tex ? d->norm_tex : d->tex_neutral); glBindSampler(1, d->samp_nearest);
    glUseProgram(d->prog[P_RESOLVE]);
    float eff_scale = (d->w > 0) ? ((float)rw / (float)d->w) : 1.0f;
    if (d->loc_resolve >= 0) glUniform4f(d->loc_resolve, d->sharpen, 1.0f, eff_scale, d->want_alpha_rt ? 1.0f : 0.0f);
    if (d->loc_resolve_so >= 0) glUniform4f(d->loc_resolve_so, d->bg_rgba[0], d->bg_rgba[1], d->bg_rgba[2], 0.0f);
    if (d->loc_resolve_norm >= 0) glUniform1i(d->loc_resolve_norm, 1);
    if (d->loc_resolve_pfx >= 0) {
        float vig = d->want_alpha_rt ? 0.0f : (0.10f + 0.16f * d->dof);
        glUniform4f(d->loc_resolve_pfx, d->bloom, d->dof, d->light_temp, vig);
    }
    glBindVertexArray(d->vao[2]); glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, 0); glUseProgram(0);
    return 0;
}
