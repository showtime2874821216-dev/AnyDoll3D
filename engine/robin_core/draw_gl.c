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
static int qa_hair_hidden(void);
static int qa_hide_all_native(void);

#define ROBIN_MAX_TEX 128
#define ROBIN_HEAD_TEX 120
#define ROBIN_MAX_MAT ROBIN_SCENE_MAX_MAT
#define ROBIN_FILTER_RADIUS 1.5f
#define ROBIN_BASE_BODY_VERTS 14896u /* original 1.51 shell before the donor-head/hair append */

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
      GL_FALSE=0, GL_TRUE=1, GL_NONE=0, GL_NO_ERROR=0, GL_ZERO=0, GL_ONE=1, GL_TRIANGLES=0x0004, GL_LESS=0x0201, GL_LEQUAL=0x0203, GL_GREATER=0x0204,
      GL_ONE_MINUS_SRC_ALPHA=0x0303, GL_FRONT=0x0404, GL_BACK=0x0405, GL_CCW=0x0901, GL_CULL_FACE=0x0B44,
      GL_DEPTH_TEST=0x0B71, GL_BLEND=0x0BE2, GL_UNPACK_ALIGNMENT=0x0CF5, GL_MAX_TEXTURE_SIZE=0x0D33,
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
      X(void,UniformBlockBinding,(GLuint,GLuint,GLuint)) X(void,Uniform1i,(GLint,GLint)) X(void,Uniform1f,(GLint,GLfloat)) X(void,Uniform4f,(GLint,GLfloat,GLfloat,GLfloat,GLfloat)) \
      X(void,DrawElements,(GLenum,GLsizei,GLenum,const void*)) X(void,DrawArrays,(GLenum,GLint,GLsizei))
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
#include "robin_bare_body.h"

enum { P_SHADOW, P_FLOOR, P_BODY, P_FACE, P_EYE, P_OUTLINE, P_RESOLVE, P_FEET, P_FEET_SHADOW, P_FEET_OUTLINE, P_NORM, P_BODY_DONOR, P_COUNT };

struct DrawGL {
    GeomScene sc; RobinGpuCaps caps; RobinGpuProfile profile;
    int w, h, rw, rh, n_tex, has_vb, shadow_valid, feet_vb_valid, body_vb_valid;
    float bg_rgba[4], render_scale, sharpen;
    int show_floor, want_alpha_rt, shoes_hidden, clothes_hidden, outer_hidden, skirt_hidden;
    float last_light[3], *dyn_cpu, *sv_cpu;
    uint32_t n_verts, n_shell_idx;
    GLuint vao[3], vao_bare[2], vao_nude[2], vb_static, vb_dyn, ib, ib_shell, ib_bare, ib_shell_bare, ib_nude, ib_shell_nude, ubo_frame, ubo_mats[ROBIN_MAX_MAT];
    BareFeetMesh feet;
    BareBodyMesh body;
    GLuint vao_feet, vb_feet, ib_feet;
    GLuint vao_body, vb_body, ib_body, vao_body_outline, ib_body_outline;
    /* v3.9.30: full-undress donor draw split by UV island.  The 1.51 skin shell
     * (uv.x < 1) is shaded by the natural FS_BODY skin path; the appended donor
     * head/hair atlas islands (uv.x >= 1) are shaded by FS_FEET (t_head). */
    GLuint vao_body_atlas, ib_body_atlas;
    GLuint ib_neck; uint32_t n_neck_idx;
    GLuint ib_shadow_non_nc; /* nude shadow index without HC_NECK to avoid blocky ribbon shadow */
    uint32_t n_body_draw, n_body_outline, n_body_atlas_draw;
    GLuint tex[ROBIN_MAX_TEX], tex_white, tex_neutral, samp_lin, samp_lin_nomip, samp_nearest, samp_shadow, samp_resolve, prog[P_COUNT];
    uint8_t tex_external[ROBIN_MAX_TEX], tex_has_mip[ROBIN_MAX_TEX];
    uint8_t mat_hidden[ROBIN_MAX_MAT];
    uint8_t *hide_class;
    uint8_t *neck_rear; /* whole HC_NECK components whose centroid is in the rear half */
    int outfit_dirty, neck_flat;
    uint32_t *ib_src, *sh_src;
    const BodyPack *pk_ref;
    GLint loc_taps_body, loc_taps_body_donor, loc_taps_outline, loc_outline_is_face, loc_resolve, loc_resolve_so, loc_taps_feet, loc_taps_feet_outline;
    GLint loc_resolve_norm, loc_inner_line;
    GLuint shadow_fbo, shadow_tex, msaa_fbo, msaa_color_rb, msaa_depth_rb, resolve_fbo, resolve_tex, resolve_depth_rb;
    GLuint norm_fbo, norm_tex, norm_depth_rb; int norm_w, norm_h; /* v3.9.28 normal G-buffer */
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
    static const char *const SAMP[12] = { "t_main","t_light","t_other","t_other2","t_mc0","t_mc1","t_mc2","t_mc3","t_mc4","t_shadow","t_color","t_head" };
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
    glUseProgram(p);
    for (int i = 0; i < 12; i++) { GLint l = glGetUniformLocation(p, SAMP[i]); if (l >= 0) glUniform1i(l, i == 10 ? 0 : i); }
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
        "out vec3 v_wpos, v_wn; out vec4 v_wt, v_uv, v_misc, v_misc2, v_etint;\n"
        "void main() {\n"
        "    vec3 wp = (g_arm * vec4(a_pos, 1.0)).xyz;\n"
        "    v_wpos = wp; v_wn = mat3(g_arm) * a_nrm;\n"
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
        "out vec3 v_wpos, v_wn; out vec4 v_wt, v_uv, v_misc, v_misc2, v_etint;\n"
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
        "    v_wn = arm3 * a_nrm;\n"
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
        "    float ishead = step(1.0, uv0.x);\n"
        "    vec2 uvh = clamp(uv0 - vec2(ishead, 0.0), vec2(0.0), vec2(1.0));\n"
        "    vec3 hcol = texture(t_head, uvh, -0.25).rgb;\n"
        "    /* 1.51 authored head atlas (颜/发/脖子) is already lit art. Use its colors directly;\n"
        "       feeding them through the body skin toon normal bands made face/neck wrinkles. */\n"
        "    if (ishead > 0.5) { frag_color = vec4(hcol, 1.0); return; }\n"
        "    vec3 leg_alb = mix(texture(t_main, uv0, -0.45).rgb, hcol, ishead) * m_color.rgb;\n"
        "    float blush = sat(v_uv.z);\n"
        "    vec3 alb = mix(leg_alb, leg_alb * vec3(1.03, 0.87, 0.88), blush * 0.45);\n"
        "    vec3 Nt = texture(t_light, mix(uv0, vec2(0.3205539, 0.7308309), ishead), -0.35).rgb;\n"
        "    float bump = m_f0.x * (1.0 - ishead), nx = (sat(Nt.r)*2.0-1.004)*bump, ny = (sat(Nt.g)*2.0-1.004)*bump;\n"
        "    float nz = sqrt(max(1.0 - min(nx*nx + ny*ny, 1.0), 0.0));\n"
        "    vec3 nv = safe_norm(v_wn), T = safe_norm(v_wt.xyz);\n"
        "    vec3 npert = safe_norm(normal_map(vec3(nx, ny, nz), T, v_wt.w, nv));\n"
        "    vec3 L = g_light.xyz;\n"
        "    float NdL = dot(npert, L);\n"
        "    const int zi = 2;\n"
        "    vec4 w03; vec3 w46; band_terms(NdL, max(z_p1[zi].x, 1e-5), w03, w46);\n"
        "    /* Head/neck region uses clean toon bands (no shadow-map stair artifacts); body keeps its shadows. */\n"
        "    float vis = (ishead > 0.5 || v_wpos.z > 1.23) ? 1.0 : shadow_vis_b(v_wpos, NdL, 0.003);\n"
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
        "    /* Native neck renders warmer and brighter than this graft path. */\n"
        "    col *= vec3(1.038, 1.059, 1.031);\n"
        "    frag_color = vec4(col, 1.0);\n"
        "}\n";
    static const char *const FS_FEET_OUTLINE =
        "void main() {\n"
        "    vec3 alb = texture(t_main, v_uv.xy, -0.45).rgb * m_color.rgb;\n"
        "    const int zi = 2;\n"
        "    vec3 c = sat3((alb - 1.0) * z_outline[zi].a + 1.0);\n"
        "    float Vv = maxc(c), Ss = Vv > 0.0 ? (Vv - minc(c)) / Vv : 0.0;\n"
        "    vec3 zv = safe_norm(g_cam_z.xyz), n0 = safe_norm(v_wn);\n"
        "    vec3 nf = n0 - zv * (2.0 * dot(n0, zv));\n"
        "    float lit = sat((dot(nf, g_light.xyz) - 0.28) * 10.0) * shadow_vis_b(v_wpos, 1.0, 0.003);\n"
        "    float v2 = Vv * (0.8 - 0.2 * (1.0 + Vv - Ss)) * (lit * 0.3 + 0.7);\n"
        "    vec3 oc = (Vv > 0.0 ? c * (v2 / Vv) : vec3(0.0)) * z_outline[zi].rgb;\n"
        "    frag_color = vec4(oc * POST_OUTLINE_TINT * LIGHT_NORM + oc * ENTITY_AMBIENT, 1.0);\n"
        "}\n";
    const struct { GLenum t; int n; const char *lbl; const char *p[5]; } S[19] = {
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
        {GL_FRAGMENT_SHADER, 5, "fs_feet",  {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, FS_FEET}}, /* donor body/head authored atlas */
        {GL_VERTEX_SHADER,   3, "vs_fshd",  {h, ROBIN_GL_UBO_FRAME, VS_FEET_SHADOW, NULL, NULL}},
        {GL_VERTEX_SHADER,   3, "vs_fshl",  {h, ROBIN_GL_UBO_FRAME, VS_FEET_SHELL, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 5, "fs_fout",  {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, FS_FEET_OUTLINE}},
        {GL_FRAGMENT_SHADER, 2, "fs_norm",  {h, ROBIN_GL_FS_NORM, NULL, NULL, NULL}},
        {GL_FRAGMENT_SHADER, 5, "fs_fskin", {h, ROBIN_GL_UBO_FRAME, ROBIN_GL_FS_COMMON_A, ROBIN_GL_FS_COMMON_B, ROBIN_GL_FS_BODY}} /* welded bare feet keep the exact FS_BODY skin path */
    };
    static const struct { int vs, fs; const char *lbl; } P[P_COUNT] = {
        {2,9,"shadow"}, {3,10,"floor"}, {0,5,"body"}, {0,6,"face"}, {0,7,"eye"}, {1,8,"outline"}, {4,11,"resolve"},
        {12,18,"feet"}, {14,9,"feet_shadow"}, {15,16,"feet_outline"}, {12,17,"norm"}, {12,13,"body_donor"}
    };
    GLuint sh[19] = {0}; int rc = -1;
    for (int i = 0; i < 19; i++) if (!(sh[i] = compile_sh(S[i].t, S[i].p, S[i].n, S[i].lbl, err, el))) goto end;
    for (int i = 0; i < P_COUNT; i++) if (!(d->prog[i] = link_prog(sh[P[i].vs], sh[P[i].fs], P[i].lbl, err, el))) goto end;
    d->loc_taps_body         = glGetUniformLocation(d->prog[P_BODY], "u_shadow_taps");
    d->loc_taps_outline      = glGetUniformLocation(d->prog[P_OUTLINE], "u_shadow_taps");
    d->loc_outline_is_face   = glGetUniformLocation(d->prog[P_OUTLINE], "u_is_face");
    d->loc_resolve           = glGetUniformLocation(d->prog[P_RESOLVE], "u_resolve");
    d->loc_resolve_so        = glGetUniformLocation(d->prog[P_RESOLVE], "u_so");
    d->loc_resolve_norm      = glGetUniformLocation(d->prog[P_RESOLVE], "t_norm");
    d->loc_inner_line        = glGetUniformLocation(d->prog[P_RESOLVE], "u_inner_line");
    d->loc_taps_feet         = glGetUniformLocation(d->prog[P_FEET], "u_shadow_taps");
    d->loc_taps_body_donor   = glGetUniformLocation(d->prog[P_BODY_DONOR], "u_shadow_taps");
    d->loc_taps_feet_outline = glGetUniformLocation(d->prog[P_FEET_OUTLINE], "u_shadow_taps");
    rc = 0;
end:
    for (int i = 0; i < 19; i++) if (sh[i]) glDeleteShader(sh[i]);
    return rc;
}

static GLuint make_buf(GLenum target, GLsizeiptr sz, const void *data, GLenum usage)
{
    GLuint b = 0; glGenBuffers(1, &b); glBindBuffer(target, b); glBufferData(target, sz, data, usage); glBindBuffer(target, 0); return b;
}

static void setup_mesh_vao(GLuint vao, GLuint vb_static, GLuint vb_dyn, GLuint ib)
{
    static const struct { GLuint loc; GLint n; GLsizei st; uintptr_t off; } A[9] = {
        {0,2,64,0},{1,2,64,8},{2,4,64,16},{3,4,64,32},{4,4,64,48},{5,3,52,0},{6,3,52,12},{7,4,52,24},{8,3,52,40}
    };
    glBindVertexArray(vao); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
    for (int i = 0; i < 9; i++) {
        if (i == 0 || i == 5) glBindBuffer(GL_ARRAY_BUFFER, i == 0 ? vb_static : vb_dyn);
        glEnableVertexAttribArray(A[i].loc);
        glVertexAttribPointer(A[i].loc, A[i].n, GL_FLOAT, GL_FALSE, A[i].st, (const void *)A[i].off);
    }
    glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
}

enum { HC_KEEP = 0, HC_SHOE = 1, HC_OUTER = 2, HC_SKIRT = 3, HC_NOTE = 4, HC_CALF = 5, HC_GLOVE = 6, HC_NECK = 7 };

static int bone_name_has(const BodyPack *pk, uint16_t bone, const char *key)
{
    if (!pk || bone == BODY_NO_BONE || bone >= pk->n_bones) return 0;
    const char *nm = body_str(pk, pk->bones[bone].name);
    return nm && strstr(nm, key);
}

static uint32_t uf_find(uint32_t *par, uint32_t x)
{
    while (par[x] != x) { par[x] = par[par[x]]; x = par[x]; }
    return x;
}

static void classify_outfit(DrawGL *d, const BodyPack *pk)
{
    free(d->hide_class);
    d->hide_class = (uint8_t *)calloc(pk->n_verts, 1);
    if (!d->hide_class) return;
    free(d->neck_rear);
    d->neck_rear = (uint8_t *)calloc(pk->n_verts, 1);

    /* Face, eyes, brows, hair, earrings, and wings stay in every outfit state. */
    for (uint32_t m = 2; m < pk->n_meshes; m++) {
        const BodyMesh *me = &pk->meshes[m];
        for (uint32_t v = 0; v < me->n_verts; v++) d->hide_class[me->vert0 + v] = HC_KEEP;
    }

    /* Body_2 is only the halo and the waist note brooch. Keep the halo. */
    if (pk->n_meshes > 1) {
        const BodyMesh *me = &pk->meshes[1];
        uint32_t inf = pk->info->max_influences ? pk->info->max_influences : 4;
        for (uint32_t v = 0; v < me->n_verts; v++) {
            uint32_t gv = me->vert0 + v;
            uint32_t gp = me->point0 + pk->vt_point[gv];
            int note = 0;
            for (uint32_t k = 0; k < inf; k++) {
                if (pk->pt_wgt[gp * inf + k] > 0.15f && bone_name_has(pk, pk->pt_bone[gp * inf + k], "Note"))
                    note = 1;
            }
            d->hide_class[gv] = note ? HC_NOTE : HC_KEEP;
        }
    }

    if (pk->n_meshes == 0) return;
    const BodyMesh *m0 = &pk->meshes[0];
    uint32_t np = m0->n_points;
    uint32_t *par = (uint32_t *)malloc((size_t)np * sizeof(uint32_t));
    float *cmaxy = (float *)malloc((size_t)np * sizeof(float));
    float *cmaxx = (float *)malloc((size_t)np * sizeof(float));
    float *cmeanz = (float *)calloc((size_t)np, sizeof(float));
    uint16_t *dom = (uint16_t *)malloc((size_t)np * sizeof(uint16_t));
    uint32_t *cpts = (uint32_t *)calloc((size_t)np, sizeof(uint32_t));
    int *votes = (int *)calloc(pk->n_bones ? pk->n_bones : 1, sizeof(int));
    if (!par || !cmaxy || !cmaxx || !cmeanz || !dom || !votes) { free(par); free(cmaxy); free(cmaxx); free(cmeanz); free(dom); free(votes); return; }
    for (uint32_t i = 0; i < np; i++) { par[i] = i; cmaxy[i] = -1e9f; cmaxx[i] = 0.f; dom[i] = BODY_NO_BONE; }
    for (uint32_t t = 0; t < m0->n_tris; t++) {
        uint32_t p0 = pk->vt_point[m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 0]];
        uint32_t p1 = pk->vt_point[m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 1]];
        uint32_t p2 = pk->vt_point[m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 2]];
        if (p0 >= np || p1 >= np || p2 >= np) continue;
        uint32_t r0 = uf_find(par, p0), r1 = uf_find(par, p1), r2 = uf_find(par, p2);
        if (r0 != r1) par[r1] = r0;
        r0 = uf_find(par, p0); r2 = uf_find(par, p2);
        if (r0 != r2) par[r2] = r0;
    }
    uint32_t inf = pk->info->max_influences ? pk->info->max_influences : 4;
    for (uint32_t p = 0; p < np; p++) {
        uint32_t r = uf_find(par, p);
        float x = pk->pt_pos[(m0->point0 + p) * 3 + 0];
        float y = pk->pt_pos[(m0->point0 + p) * 3 + 1];
        if (y > cmaxy[r]) cmaxy[r] = y;
        if (fabsf(x) > cmaxx[r]) cmaxx[r] = fabsf(x);
        if (cmeanz) cmeanz[r] += pk->pt_pos[(m0->point0 + p) * 3 + 2];
        if (cpts) cpts[r]++;
    }
    /* Dominant bone is voted per component after roots settle. */
    uint8_t *cls = (uint8_t *)calloc(np, 1);
    if (!cls) { free(par); free(cmaxy); free(cmaxx); free(dom); free(votes); return; }
    for (uint32_t root = 0; root < np; root++) {
        if (uf_find(par, root) != root) continue;
        memset(votes, 0, (size_t)pk->n_bones * sizeof(int));
        for (uint32_t p = 0; p < np; p++) {
            if (uf_find(par, p) != root) continue;
            uint32_t gp = m0->point0 + p;
            uint16_t best = BODY_NO_BONE; float bw = -1.f;
            for (uint32_t k = 0; k < inf; k++) {
                float w = pk->pt_wgt[gp * inf + k];
                if (w > bw) { bw = w; best = pk->pt_bone[gp * inf + k]; }
            }
            if (best < pk->n_bones) votes[best]++;
        }
        int bestc = 0; uint16_t bone = BODY_NO_BONE;
        for (uint32_t b = 0; b < pk->n_bones; b++) if (votes[b] > bestc) { bestc = votes[b]; bone = (uint16_t)b; }
        const char *nm = bone < pk->n_bones ? body_str(pk, pk->bones[bone].name) : "";
        uint8_t kind = HC_OUTER;
        if (cmaxy[root] < 0.220f) kind = HC_SHOE;
        else if (nm && (strstr(nm, "Calf") || strstr(nm, "Knee")) && cmaxy[root] < 0.85f && cmaxy[root] > 0.16f)
            kind = HC_CALF; /* native lower leg hides when the grafted bare calf is shown */
        else if (nm && (strstr(nm, "Skirt") || strstr(nm, "Pelvis") || strstr(nm, "Tape"))) kind = HC_SKIRT;
        else if (cmaxx[root] < 0.20f && cmaxy[root] < 1.02f) kind = HC_SKIRT; /* hip shorts and waist lining */
        else kind = HC_OUTER; /* sleeves, gloves, bodice, collar, choker, bracelet, chest cloth */
        /* v3.9.21: the 1.51 body now keeps its own upper arm; only the original
         * forearm + hand + bracelets (HC_GLOVE) are shown. All original UpArm pieces
         * are hidden so two upper-arm skins cannot overlap at the shoulder/back. */
        /* v3.9.25b: keep 1.51 forearm underneath AND restore the full original forearm glove
         * (Hand+ForeArm+ShouHuan) on top; only cut the 1.51 hand. This may hide the wrist
         * rim with the glove's own cuff while avoiding an elbow hole. */
        if (nm && (strstr(nm, "Hand") || strstr(nm, "ForeArm") || strstr(nm, "ShouHuan"))) kind = HC_GLOVE;
        /* v3.9.17: keep the original neck skin / collar / choker / necklace pieces on
         * the 1.51 bare torso, so the original head (not lowered) has its own neck +
         * decor. EXCLUDE the 3 large Spine2 chest sheets (206+ points, the skin that
         * hid the 1.51 chest from neck down) and the Sleeve* pieces. Their smaller
         * ornaments remain HC_NECK. */
        if (kind == HC_OUTER && cmaxy[root] > 1.25f && !(nm && strstr(nm, "Sleeve")) &&
            !(nm && strstr(nm, "UpArm")) &&
            !(nm && strstr(nm, "Spine2") && cpts && cpts[root] > 150))
            kind = HC_NECK;
        /* (trial hiding 11455 revealed black neck gaps; it is needed as connecting neck skin) */
        /* v3.9.22: root 11455 (124-pt HEAD neck skin) stays in the main pass, but is
         * excluded from the rear-only overlay set (cpts<100 below). */
        cls[root] = kind;
    }
    uint8_t *keep = (uint8_t *)calloc(pk->n_verts, 1);
    if (keep) {
        for (uint32_t i = 0; i < ROBIN_BB_NKEEP; i++) {
            uint32_t vt = (uint32_t)ROBIN_BB_KEEP_VT[i] + m0->vert0;
            if (vt < pk->n_verts) keep[vt] = 1;
        }
    }
    for (uint32_t v = 0; v < m0->n_verts; v++) {
        uint32_t gv = m0->vert0 + v;
        uint32_t p = pk->vt_point[gv];
        if (p >= np) continue;
        /* Only the baked porcelain neck verts stay in every bare-leg state.
         * Native calves hide with the skirt so the continuous graft can meet the ankle. */
        uint32_t vr = uf_find(par, p);
        if (keep && keep[gv]) d->hide_class[gv] = HC_KEEP;
        else d->hide_class[gv] = cls[vr];
        /* v3.9.22: root 11455 is the 124-pt original HEAD/neck-skin sheet (not an ornament).
         * Exclude it from the rear overlay (cpts>100); it was creating the light skin patch /
         * line that appeared to belong to a non-nude model when drawn behind the body. */
        if (d->neck_rear && d->hide_class[gv] == HC_NECK && cpts && cpts[vr] < 100 && cmeanz[vr] < 0.0f) d->neck_rear[gv] = 1;
    }
    free(keep);
    free(cls); free(par); free(cmaxy); free(cmaxx); free(cmeanz); free(dom); free(cpts); free(votes);
}

static int class_hidden(const DrawGL *d, uint8_t cls)
{
    if (!d) return 0;
    /* Full undress owns one continuous 1.51 body, including its own head and
     * neck.  Keeping any native head/neck/glove islands over that mesh causes
     * the collar lining, throat pillar and arm/torso overlaps seen in the
     * mixed-head builds. */
    if (d->outer_hidden && d->skirt_hidden) return 1;
    if (cls == HC_GLOVE) return 0; /* original gloves always overlay the 1.51 body */
    if (cls == HC_KEEP || cls == HC_NECK) return 0; /* original head and neck/decor stay in every state */
    int full = 0;
    /* Head/hair + original gloved hands are returned above before this point, so a
     * full-undressed frame now shows the original Robin head over the 1.51 body. */
    if (full) return 1;
    if (cls == HC_SHOE) return d->shoes_hidden || d->skirt_hidden;
    if (cls == HC_NOTE) return d->outer_hidden || d->skirt_hidden;
    if (cls == HC_OUTER) return d->outer_hidden;
    if (cls == HC_SKIRT) return d->skirt_hidden; /* top waist peplum is trimmed per-triangle in rebuild_outfit_ib */
    if (cls == HC_CALF) return d->skirt_hidden || (d->shoes_hidden && d->outer_hidden); /* v3.9.25c: shoes-only uses original calf, not a cut 1.51 lower body */
    return 0;
}

static void xform_bone_head(const BodyPack *pk, const BodyFrame *fr, int bone, float out[3])
{
    const float *M = fr->deform + 16 * (size_t)bone;
    const float *h = pk->bones[bone].head;
    out[0] = M[0] * h[0] + M[4] * h[1] + M[8] * h[2] + M[12];
    out[1] = M[1] * h[0] + M[5] * h[1] + M[9] * h[2] + M[13];
    out[2] = M[2] * h[0] + M[6] * h[1] + M[10] * h[2] + M[14];
}

/* The native collar climbs the side of the neck. Project that rim onto one
 * plane perpendicular to the neck, then relax the kept neck so the weld is a
 * level ring instead of a curved crease under the chin. */
static void flatten_neck_weld(DrawGL *d, const BodyPack *pk, const BodyFrame *fr)
{
    if (!d || !pk || !fr || !fr->deform || !d->dyn_cpu || pk->n_meshes == 0) return;
    int neck_b = -1, head_b = -1;
    for (uint32_t b = 0; b < pk->n_bones; b++) {
        const char *nm = body_str(pk, pk->bones[b].name);
        if (!nm) continue;
        if (!strcmp(nm, "Bip001 Neck")) neck_b = (int)b;
        if (!strcmp(nm, "Bip001 Head")) head_b = (int)b;
    }
    if (neck_b < 0 || head_b < 0) return;
    float nh[3], hh[3];
    xform_bone_head(pk, fr, neck_b, nh);
    xform_bone_head(pk, fr, head_b, hh);
    float ax = hh[0] - nh[0], ay = hh[1] - nh[1], az = hh[2] - nh[2];
    float al = sqrtf(ax * ax + ay * ay + az * az);
    if (al < 1e-5f) return;
    ax /= al; ay /= al; az /= al;

    const BodyMesh *m0 = &pk->meshes[0];
    uint32_t nv = pk->n_verts;
    uint8_t *keep = (uint8_t *)calloc(nv, 1);
    int *dist = (int *)malloc((size_t)nv * sizeof(int));
    uint32_t *queue = (uint32_t *)malloc((size_t)nv * sizeof(uint32_t));
    float *next = (float *)malloc((size_t)nv * 3 * sizeof(float));
    if (!keep || !dist || !queue || !next) {
        free(keep); free(dist); free(queue); free(next);
        return;
    }
    for (uint32_t i = 0; i < ROBIN_BB_NKEEP; i++) {
        uint32_t vt = (uint32_t)ROBIN_BB_KEEP_VT[i] + m0->vert0;
        if (vt < nv) keep[vt] = 1;
    }
    for (uint32_t i = 0; i < nv; i++) dist[i] = -1;

    float cx = 0.f, cy = 0.f, cz = 0.f;
    int cn = 0;
    for (uint32_t s = 0; s < ROBIN_BB_NSEAM; s++) {
        uint32_t rv = (uint32_t)ROBIN_BB_SEAM_ROBIN_VT[s];
        if (rv >= nv) continue;
        const float *rd = d->dyn_cpu + 13 * (size_t)rv;
        cx += rd[0]; cy += rd[1]; cz += rd[2];
        cn++;
        keep[rv] = 1;
    }
    if (cn < 8) {
        free(keep); free(dist); free(queue); free(next);
        return;
    }
    cx /= (float)cn; cy /= (float)cn; cz /= (float)cn;

    /* Pull every kept neck vert on the graft side of the plane onto the ring,
     * including the front flaps that otherwise hang below the weld. */
    for (uint32_t v = 0; v < nv; v++) {
        if (!keep[v]) continue;
        float *rd = d->dyn_cpu + 13 * (size_t)v;
        float along = (rd[0] - cx) * ax + (rd[1] - cy) * ay + (rd[2] - cz) * az;
        int seam = 0;
        for (uint32_t s = 0; s < ROBIN_BB_NSEAM; s++) {
            if ((uint32_t)ROBIN_BB_SEAM_ROBIN_VT[s] == v) { seam = 1; break; }
        }
        /* Move only the welded rim. Pulling every vert below the plane
         * collapsed the front collar and opened the neck. */
        if (seam) {
            rd[0] -= ax * along;
            rd[1] -= ay * along;
            rd[2] -= az * along;
            dist[v] = 0;
        }
    }
    /* Split verts of one point must stay together. */
    for (uint32_t v = 0; v < nv; v++) {
        if (dist[v] != 0) continue;
        uint32_t p = pk->vt_point[v];
        for (uint32_t u = m0->vert0; u < m0->vert0 + m0->n_verts; u++) {
            if (pk->vt_point[u] != p || dist[u] == 0) continue;
            memcpy(d->dyn_cpu + 13 * (size_t)u, d->dyn_cpu + 13 * (size_t)v, 3 * sizeof(float));
            keep[u] = 1;
            dist[u] = 0;
        }
    }

    uint32_t qh = 0, qt = 0;
    for (uint32_t v = 0; v < nv; v++) if (dist[v] == 0) queue[qt++] = v;
    while (qh < qt) {
        uint32_t v = queue[qh++];
        if (dist[v] >= 6) continue;
        uint32_t p = pk->vt_point[v];
        for (uint32_t t = 0; t < m0->n_tris; t++) {
            uint32_t ids[3] = {
                m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 0],
                m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 1],
                m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 2]
            };
            int hit = 0;
            for (int k = 0; k < 3; k++) if (ids[k] < nv && pk->vt_point[ids[k]] == p) hit = 1;
            if (!hit) continue;
            for (int k = 0; k < 3; k++) {
                uint32_t u = ids[k];
                if (u >= nv || !keep[u] || dist[u] >= 0) continue;
                dist[u] = dist[v] + 1;
                queue[qt++] = u;
            }
        }
    }

    for (int iter = 0; iter < 6; iter++) {
    for (int ring = 1; ring <= 5; ring++) {
        for (uint32_t v = 0; v < nv; v++) {
            const float *rd = d->dyn_cpu + 13 * (size_t)v;
            next[3 * v + 0] = rd[0];
            next[3 * v + 1] = rd[1];
            next[3 * v + 2] = rd[2];
        }
        for (uint32_t v = 0; v < nv; v++) {
            if (dist[v] != ring) continue;
            float sx = 0.f, sy = 0.f, sz = 0.f;
            uint32_t n = 0;
            uint32_t p = pk->vt_point[v];
            for (uint32_t t = 0; t < m0->n_tris; t++) {
                uint32_t ids[3] = {
                    m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 0],
                    m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 1],
                    m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 2]
                };
                int hit = 0;
                for (int k = 0; k < 3; k++) if (ids[k] < nv && pk->vt_point[ids[k]] == p) hit = 1;
                if (!hit) continue;
                for (int k = 0; k < 3; k++) {
                    uint32_t u = ids[k];
                    if (u >= nv || !keep[u] || u == v) continue;
                    const float *q = d->dyn_cpu + 13 * (size_t)u;
                    sx += q[0]; sy += q[1]; sz += q[2];
                    n++;
                }
            }
            if (!n) continue;
            float t = 0.38f * (1.0f - (float)(ring - 1) / 4.0f);
            const float *rd = d->dyn_cpu + 13 * (size_t)v;
            next[3 * v + 0] = rd[0] * (1.0f - t) + (sx / (float)n) * t;
            next[3 * v + 1] = rd[1] * (1.0f - t) + (sy / (float)n) * t;
            next[3 * v + 2] = rd[2] * (1.0f - t) + (sz / (float)n) * t;
        }
        for (uint32_t v = 0; v < nv; v++) {
            if (dist[v] < 1 || dist[v] > 5) continue;
            float *rd = d->dyn_cpu + 13 * (size_t)v;
            rd[0] = next[3 * v + 0];
            rd[1] = next[3 * v + 1];
            rd[2] = next[3 * v + 2];
        }
    }
    }

    /* Reshade the moved neck from the posed triangles, and point the outline
     * along the same normal so the hull cannot draw the old curved rim. */
    for (uint32_t v = 0; v < nv; v++) {
        if (dist[v] < 0 || dist[v] > 5) continue;
        float *rd = d->dyn_cpu + 13 * (size_t)v;
        rd[3] = rd[4] = rd[5] = 0.f;
    }
    for (uint32_t t = 0; t < m0->n_tris; t++) {
        uint32_t ids[3] = {
            m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 0],
            m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 1],
            m0->vert0 + pk->tris[(m0->tri0 + t) * 3 + 2]
        };
        if (ids[0] >= nv || ids[1] >= nv || ids[2] >= nv) continue;
        if (!keep[ids[0]] || !keep[ids[1]] || !keep[ids[2]]) continue;
        const float *a = d->dyn_cpu + 13 * (size_t)ids[0];
        const float *b = d->dyn_cpu + 13 * (size_t)ids[1];
        const float *c = d->dyn_cpu + 13 * (size_t)ids[2];
        float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
        float e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        float nx = e1[1] * e2[2] - e1[2] * e2[1];
        float ny = e1[2] * e2[0] - e1[0] * e2[2];
        float nz = e1[0] * e2[1] - e1[1] * e2[0];
        for (int k = 0; k < 3; k++) {
            if (dist[ids[k]] < 0 || dist[ids[k]] > 5) continue;
            float *rd = d->dyn_cpu + 13 * (size_t)ids[k];
            rd[3] += nx; rd[4] += ny; rd[5] += nz;
        }
    }
    for (uint32_t v = 0; v < nv; v++) {
        if (dist[v] < 0 || dist[v] > 5) continue;
        float *rd = d->dyn_cpu + 13 * (size_t)v;
        float nl = sqrtf(rd[3] * rd[3] + rd[4] * rd[4] + rd[5] * rd[5]);
        if (nl > 1e-6f) { rd[3] /= nl; rd[4] /= nl; rd[5] /= nl; }
        rd[10] = rd[3]; rd[11] = rd[4]; rd[12] = rd[5];
    }
    free(keep); free(dist); free(queue); free(next);
}

static void sync_neck_outline(DrawGL *d, int bare)
{
    if (!d || !d->sv_cpu || !d->vb_static || !d->pk_ref || d->pk_ref->n_meshes == 0) return;
    const BodyPack *pk = d->pk_ref;
    const BodyMesh *m0 = &pk->meshes[0];
    size_t nv = pk->n_verts;
    float *sv = (float *)malloc(nv * 16 * sizeof(float));
    if (!sv) return;
    memcpy(sv, d->sv_cpu, nv * 16 * sizeof(float));
    if (bare) {
        for (uint32_t i = 0; i < ROBIN_BB_NKEEP; i++) {
            uint32_t vt = (uint32_t)ROBIN_BB_KEEP_VT[i] + m0->vert0;
            if (vt >= nv) continue;
            uint32_t p = m0->point0 + pk->vt_point[vt];
            float y = pk->pt_pos[3 * (size_t)p + 1];
            float x = fabsf(pk->pt_pos[3 * (size_t)p + 0]);
            if (y > 1.250f && y < 1.370f && x < 0.080f) sv[16 * (size_t)vt + 9] = 0.0f;
        }
        for (uint32_t s = 0; s < ROBIN_BB_NSEAM; s++) {
            uint32_t vt = (uint32_t)ROBIN_BB_SEAM_ROBIN_VT[s];
            if (vt < nv) sv[16 * (size_t)vt + 9] = 0.0f;
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, d->vb_static);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(nv * 16 * sizeof(float)), sv);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    free(sv);
}

static int bb_lower_arm_bone_name(const char *nm)
{
    /* v3.9.27: replace the whole 1.51 forearm with the intact original glove
     * (Hand+ForeArm+ShouHuan) so no 1.51 skin pokes through the glove. */
    return nm && (strstr(nm, "ForeArm") || strstr(nm, "Forearm") || strstr(nm, "Hand") ||
                  strstr(nm, "Finger") || strstr(nm, "Elbow"));
}

static void rebuild_outfit_ib(DrawGL *d)
{
    if (!d || !d->ib_src || !d->hide_class || !d->pk_ref) return;
    const BodyPack *pk = d->pk_ref;
    uint32_t *ib = (uint32_t *)malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
    uint32_t sh_alloc = d->n_shell_idx > 0 ? d->n_shell_idx : 3;
    uint32_t *sh = (uint32_t *)calloc(sh_alloc, sizeof(uint32_t));
    if (!ib || !sh) { free(ib); free(sh); return; }
    memcpy(ib, d->ib_src, (size_t)pk->n_tris * 3 * sizeof(uint32_t));
    if (d->sh_src && d->n_shell_idx) memcpy(sh, d->sh_src, (size_t)d->n_shell_idx * sizeof(uint32_t));
    /* Skirt-only tradeoff: keep the original high-waist skirt top as a short peplum.
     * It covers the corset's lower opening instead of showing a dark gap, and looks
     * like the original white waist frill (no purple placeholder liner). */
    const float keepy = 1.00f;
    int skirt_only = d->skirt_hidden && !d->outer_hidden;
    for (uint32_t t = 0; t < pk->n_tris; t++) {
        uint32_t i0 = ib[3*t], i1 = ib[3*t+1], i2 = ib[3*t+2];
        if (i0 >= pk->n_verts || i1 >= pk->n_verts || i2 >= pk->n_verts) continue;
        int hid = class_hidden(d, d->hide_class[i0]) || class_hidden(d, d->hide_class[i1]) || class_hidden(d, d->hide_class[i2]);
        if (skirt_only && d->hide_class[i0] == HC_SKIRT) {
            float yy = (pk->pt_pos[3 * pk->vt_point[i0] + 1] + pk->pt_pos[3 * pk->vt_point[i1] + 1] + pk->pt_pos[3 * pk->vt_point[i2] + 1]) / 3.0f;
            hid = yy < keepy;
        }
        if (hid) { ib[3*t+1] = i0; ib[3*t+2] = i0; }
    }
    for (uint32_t t = 0; t + 2 < d->n_shell_idx; t += 3) {
        uint32_t i0 = sh[t], i1 = sh[t+1], i2 = sh[t+2];
        if (i0 >= pk->n_verts) continue;
        int hid = class_hidden(d, d->hide_class[i0]) || (i1 < pk->n_verts && class_hidden(d, d->hide_class[i1]))
            || (i2 < pk->n_verts && class_hidden(d, d->hide_class[i2]));
        if (skirt_only && d->hide_class[i0] == HC_SKIRT) {
            uint32_t j1 = i1 < pk->n_verts ? i1 : i0, j2 = i2 < pk->n_verts ? i2 : i0;
            float yy = (pk->pt_pos[3 * pk->vt_point[i0] + 1] + pk->pt_pos[3 * pk->vt_point[j1] + 1] + pk->pt_pos[3 * pk->vt_point[j2] + 1]) / 3.0f;
            hid = yy < keepy;
        }
        if (hid) { sh[t+1] = i0; sh[t+2] = i0; }
    }
    if (d->ib_nude) glDeleteBuffers(1, &d->ib_nude);
    if (d->ib_shell_nude) glDeleteBuffers(1, &d->ib_shell_nude);
    d->ib_nude = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)pk->n_tris * 3 * sizeof(uint32_t)), ib, GL_STATIC_DRAW);
    d->ib_shell_nude = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)sh_alloc * sizeof(uint32_t)), sh, GL_STATIC_DRAW);
    if (d->vao_nude[0]) {
        setup_mesh_vao(d->vao_nude[0], d->vb_static, d->vb_dyn, d->ib_nude);
        setup_mesh_vao(d->vao_nude[1], d->vb_static, d->vb_dyn, d->ib_shell_nude);
    }
    /* v3.9.18: HC_NECK-only triangle subset for a post-body depth-greater redraw. */
    uint32_t *neck_idx = (uint32_t *)malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
    uint32_t nn = 0;
    if (neck_idx) {
        for (uint32_t t = 0; t < pk->n_tris; t++) {
            uint32_t i0 = ib[3*t], i1 = ib[3*t+1], i2 = ib[3*t+2];
            if (i0 < pk->n_verts && i1 < pk->n_verts && i2 < pk->n_verts &&
                d->hide_class[i0] == HC_NECK && d->hide_class[i1] == HC_NECK && d->hide_class[i2] == HC_NECK) {
                /* v3.9.21: select whole connected neck pieces whose centroid is in the rear half.
                 * No triangle is cut by z, so the collar boundary cannot get sawtooth edges. */
                if (d->neck_rear && d->neck_rear[i0]) { neck_idx[nn++] = i0; neck_idx[nn++] = i1; neck_idx[nn++] = i2; }
            }
        }
    }
    if (d->ib_neck) glDeleteBuffers(1, &d->ib_neck);
    d->ib_neck = 0; d->n_neck_idx = 0;
    if (nn) { d->ib_neck = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)nn * sizeof(uint32_t)), neck_idx, GL_STATIC_DRAW); d->n_neck_idx = nn; }
    free(neck_idx);
    /* v3.9.20: shadow casters excluding HC_NECK (blocky collar-ribbon shadow on bare chest). */
    uint32_t *shadow_non_nc = (uint32_t *)malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
    if (shadow_non_nc) {
        memcpy(shadow_non_nc, ib, (size_t)pk->n_tris * 3 * sizeof(uint32_t));
        for (uint32_t t = 0; t < pk->n_tris; t++) {
            uint32_t i0 = ib[3*t], i1 = ib[3*t+1], i2 = ib[3*t+2];
            if (i0 < pk->n_verts && i1 < pk->n_verts && i2 < pk->n_verts &&
                d->hide_class[i0] == HC_NECK && d->hide_class[i1] == HC_NECK && d->hide_class[i2] == HC_NECK) {
                shadow_non_nc[3*t+1] = i0; shadow_non_nc[3*t+2] = i0;
            }
        }
    }
    if (d->ib_shadow_non_nc) glDeleteBuffers(1, &d->ib_shadow_non_nc);
    d->ib_shadow_non_nc = shadow_non_nc ? make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)pk->n_tris * 3 * sizeof(uint32_t)), shadow_non_nc, GL_STATIC_DRAW) : 0;
    free(shadow_non_nc);
    free(ib); free(sh);
    d->shadow_valid = 0;
    d->n_body_atlas_draw = 0;
    if (d->body.n_indices && d->ib_body) {
        uint32_t *idx = (uint32_t *)malloc((size_t)d->body.n_indices * sizeof(uint32_t));
        uint32_t *idx_atlas = (uint32_t *)malloc((size_t)d->body.n_indices * sizeof(uint32_t));
        uint32_t n = 0, na = 0;
        if (idx && idx_atlas) {
            int full = d->outer_hidden && d->skirt_hidden;
            for (uint32_t t = 0; t + 2 < d->body.n_indices; t += 3) {
                uint32_t i0 = d->body.indices[t], i1 = d->body.indices[t+1], i2 = d->body.indices[t+2];
                /* Full undress uses the complete continuous donor body/head
                 * from the original 1.51 package.  Exclude only appended
                 * experimental mirror/cap vertices above the donor range. */
                if (full) {
                    /* The first appended vertex block is the v3.9.30
                     * continuous-neck patch. Older mirror/cap vertices follow
                     * it and remain excluded in full undress. */
                    if (i0 >= ROBIN_BB_NVERTS + ROBIN_BB_NECK_PATCH_VERTS || i1 >= ROBIN_BB_NVERTS + ROBIN_BB_NECK_PATCH_VERTS || i2 >= ROBIN_BB_NVERTS + ROBIN_BB_NECK_PATCH_VERTS) continue;
                    /* The appended donor Body overlaps the original shell by
                     * design for a different head graft.  Full-undress uses the
                     * original continuous shell plus only the atlas-authored
                     * donor head/neck islands, avoiding a duplicate chest sheet. */
                    int neck_patch = i0 >= ROBIN_BB_NVERTS && i0 < ROBIN_BB_NVERTS + ROBIN_BB_NECK_PATCH_VERTS &&
                                     i1 >= ROBIN_BB_NVERTS && i1 < ROBIN_BB_NVERTS + ROBIN_BB_NECK_PATCH_VERTS &&
                                     i2 >= ROBIN_BB_NVERTS && i2 < ROBIN_BB_NVERTS + ROBIN_BB_NECK_PATCH_VERTS;
                    if (!neck_patch && (i0 >= ROBIN_BASE_BODY_VERTS || i1 >= ROBIN_BASE_BODY_VERTS || i2 >= ROBIN_BASE_BODY_VERTS)) {
                        if (d->body.verts[i0].uv[0] < 1.0f && d->body.verts[i1].uv[0] < 1.0f && d->body.verts[i2].uv[0] < 1.0f) continue;
                    }
                    /* v3.9.30: the donor head/hair islands live at uv.x >= 1 and
                     * are authored against the t_head atlas (FS_FEET).  The 1.51
                     * skin shell and its continuous-neck patch use the natural
                     * FS_BODY skin path, so the low-poly chest no longer carries
                     * the hard zone-2 toon bands that read as a skin-coloured bib. */
                    if (!neck_patch && (d->body.verts[i0].uv[0] >= 1.0f || d->body.verts[i1].uv[0] >= 1.0f || d->body.verts[i2].uv[0] >= 1.0f)) {
                        idx_atlas[na++] = i0; idx_atlas[na++] = i1; idx_atlas[na++] = i2;
                    } else {
                        idx[n++] = i0; idx[n++] = i1; idx[n++] = i2;
                    }
                    continue;
                }
                /* Use only the original 14896-vert 1.51 Body shell. The previously appended
                 * 1.51 Body duplicate (y>1.15) and donor head are no longer drawn, which
                 * removes the extra skin layer on the upper chest. The original Robin
                 * head/hair and original neck skin+ornaments stay at natural height. */
                if ((i0 >= ROBIN_BASE_BODY_VERTS && i0 < ROBIN_BB_NVERTS) || (i1 >= ROBIN_BASE_BODY_VERTS && i1 < ROBIN_BB_NVERTS) ||
                    (i2 >= ROBIN_BASE_BODY_VERTS && i2 < ROBIN_BB_NVERTS)) continue; /* v3.9.28: allow appended mirrored-neck verts */
                float y = (d->body.verts[i0].pos[1] + d->body.verts[i1].pos[1] + d->body.verts[i2].pos[1]) / 3.0f;
                float x = (d->body.verts[i0].pos[0] + d->body.verts[i1].pos[0] + d->body.verts[i2].pos[0]) / 3.0f;
                int arm = fabsf(x) > 0.17f; /* existing split for upper/lower states */
                int arm_bone = 0, arm_bone_verts = 0;
                uint32_t vv3[3] = {i0, i1, i2};
                for (int j = 0; j < 3; j++) {
                    const BareBodyVert *bv = &d->body.verts[vv3[j]];
                    int this_lower = 0;
                    for (int k = 0; k < 4; k++) {
                        int bb = bv->bone[k];
                        if (bv->wgt[k] > 0.02f && bb >= 0 && (uint32_t)bb < pk->n_bones &&
                            bb_lower_arm_bone_name(body_str(pk, pk->bones[bb].name))) { this_lower = 1; break; }
                    }
                    if (this_lower) arm_bone_verts++;
                }
                arm_bone = arm_bone_verts >= 3; /* all 3 verts lower-arm: remove; boundary band stays under the original glove */
                int upper = arm || y > 0.96f;
                int lower = !arm && y < 1.04f;
                /* Outer-only uses the original native head/hair + original neck skin/decor
                 * (HC_NECK) at natural height over this torso. Skirt-only keeps the original
                 * head at home position and uses the top peplum as its waist cover. */
                int shoe_only = d->shoes_hidden && !d->outer_hidden && !d->skirt_hidden;
                /* v3.9.23: shoes-only should expose the bare feet/lower calf only.
                 * The old (shoes_hidden && lower) branch drew the whole 1.51 torso/thighs
                 * under the original skirt and caused crotch holes / underwear clipping. */
                int keep = full || (d->outer_hidden && upper) || ((d->skirt_hidden || d->shoes_hidden) && lower);
                if (shoe_only) keep = 0; /* v3.9.27: shoes-only = original HC_CALF + welded bare feet (no 1.51 ankle cut) */
                /* v3.9.16: replace the whole 1.51 arm (shoulder→hand) with the intact
                 * original upper-arm/forearm/glove meshes (HC_GLOVE) so the two do not
                 * share the same arm volume or leave an elbow cut line. v3.9.17 keeps
                 * only main upper-arm skin, glove and bracelets (no sleeve fragments). */
                /* v3.9.22: v3.9.21 removed any triangle touching a lower-arm bone, which
                 * opened a gap at the elbow (visible broken layer). Now remove only
                 * triangles whose ALL 3 verts are lower-arm; the boundary band stays under
                 * the original glove and seals the elbow. Upper arm stays single-owner. */
                if (d->outer_hidden && arm_bone) keep = 0; /* v3.9.25 hand-only cut at wrist; 1.51 forearm stays */
                if (!keep) continue;
                idx[n++] = i0; idx[n++] = i1; idx[n++] = i2;
            }
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_body);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)n * sizeof(uint32_t)), idx, GL_STATIC_DRAW);
            d->n_body_draw = n;
            if (d->ib_body_atlas) {
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_body_atlas);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)na * sizeof(uint32_t)), idx_atlas, GL_STATIC_DRAW);
                d->n_body_atlas_draw = na;
            }
            /* Foot and toe triangles stay out of the inverted hull. Their gaps
             * are narrower than the outline, so the hull shows through as brown clumps. */
            if (d->ib_body_outline) {
                uint32_t no = 0;
                for (uint32_t t = 0; t + 2 < n; t += 3) {
                    uint32_t i0 = idx[t], i1 = idx[t+1], i2 = idx[t+2];
                    float y = (d->body.verts[i0].pos[1] + d->body.verts[i1].pos[1] + d->body.verts[i2].pos[1]) / 3.0f;
                    if (y < 0.095f) continue;
                    idx[no++] = i0; idx[no++] = i1; idx[no++] = i2;
                }
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_body_outline);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)no * sizeof(uint32_t)), idx, GL_STATIC_DRAW);
                d->n_body_outline = no;
            }
            free(idx); free(idx_atlas);
        } else {
            free(idx); free(idx_atlas);
        }
    }
    sync_neck_outline(d, d->outer_hidden || d->skirt_hidden);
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
        if (qa_hair_hidden() && (sd->mesh == 4 || sd->mesh == 5)) continue;
            if (qa_hide_all_native()) continue;
            if (sd->pass) for (uint32_t k = 0; k < sd->index_count; k++) sh_cpu[sd->index_start + k] += (uint32_t)sd->base_vertex;
        }
    }
    d->vb_static = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)(nv * 16 * sizeof(float)), sv, GL_STATIC_DRAW);
    free(d->sv_cpu);
    d->sv_cpu = (float *)malloc(nv * 16 * sizeof(float));
    if (d->sv_cpu) memcpy(d->sv_cpu, sv, nv * 16 * sizeof(float));
    d->vb_dyn    = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)(nv * 13 * sizeof(float)), d->dyn_cpu, GL_STREAM_DRAW);
    d->ib        = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)pk->n_tris * 3 * sizeof(uint32_t)), ib_cpu, GL_STATIC_DRAW);
    d->ib_shell  = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)sh_alloc * sizeof(uint32_t)), sh_cpu, GL_STATIC_DRAW);

    /* Snapshot the clothed index buffers before the shoe mask mutates them. */
    d->pk_ref = pk;
    d->ib_src = (uint32_t *)malloc((size_t)pk->n_tris * 3 * sizeof(uint32_t));
    d->sh_src = (uint32_t *)calloc(sh_alloc, sizeof(uint32_t));
    if (d->ib_src) memcpy(d->ib_src, ib_cpu, (size_t)pk->n_tris * 3 * sizeof(uint32_t));
    if (d->sh_src && d->n_shell_idx) memcpy(d->sh_src, sh_cpu, (size_t)d->n_shell_idx * sizeof(uint32_t));

    /* Build connected-component shoe-masked index buffers on Robin_Body_1 (zero jagged ankle cuts, straps intact) */
    uint8_t *is_shoe = (uint8_t *)calloc(nv, 1);
    if (is_shoe && pk->n_meshes > 0) {
        const BodyMesh *m0 = &pk->meshes[0];
        uint32_t np = m0->n_points;
        uint32_t *par = (uint32_t *)malloc((size_t)np * sizeof(uint32_t));
        float *c_miny = (float *)malloc((size_t)np * sizeof(float));
        float *c_maxy = (float *)malloc((size_t)np * sizeof(float));
        if (par && c_miny && c_maxy) {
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
            for (uint32_t v = 0; v < m0->n_verts; v++) {
                uint32_t gv = m0->vert0 + v;
                uint32_t p = pk->vt_point[gv];
                if (p >= np) continue;
                uint32_t r = p;
                while (par[r] != r) { par[r] = par[par[r]]; r = par[r]; }
                /* Hide shoes + integrated ankle straps, stars, clasps & boot stumps cleanly (all have max_y <= 0.205) */
                if (c_maxy[r] < 0.220f) is_shoe[gv] = 1;
            }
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
        free(par); free(c_miny); free(c_maxy);
    }
    free(is_shoe);
    d->ib_bare       = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)pk->n_tris * 3 * sizeof(uint32_t)), ib_cpu, GL_STATIC_DRAW);
    d->ib_shell_bare = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)sh_alloc * sizeof(uint32_t)), sh_cpu, GL_STATIC_DRAW);

    /* Outfit index buffers are rebuilt from per-vertex classes: shoes, outer, skirt, note brooch. */
    classify_outfit(d, pk);
    d->outer_hidden = 1;
    d->skirt_hidden = 1;
    rebuild_outfit_ib(d);
    d->outer_hidden = 0;
    d->skirt_hidden = 0;

    free(sv); free(ib_cpu); free(sh_cpu);
    glGenVertexArrays(3, d->vao);
    setup_mesh_vao(d->vao[0], d->vb_static, d->vb_dyn, d->ib);
    setup_mesh_vao(d->vao[1], d->vb_static, d->vb_dyn, d->ib_shell);
    glGenVertexArrays(2, d->vao_bare);
    setup_mesh_vao(d->vao_bare[0], d->vb_static, d->vb_dyn, d->ib_bare);
    setup_mesh_vao(d->vao_bare[1], d->vb_static, d->vb_dyn, d->ib_shell_bare);
    if (d->ib_nude && d->ib_shell_nude) {
        glGenVertexArrays(2, d->vao_nude);
        setup_mesh_vao(d->vao_nude[0], d->vb_static, d->vb_dyn, d->ib_nude);
        setup_mesh_vao(d->vao_nude[1], d->vb_static, d->vb_dyn, d->ib_shell_nude);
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

    /* 1.51 Arm+Body graft: complete torso/arms/hands/thighs under the clothes. */
    if (bare_body_init(&d->body, pk) == 0 && d->body.n_verts > 0 && d->body.n_indices > 0) {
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
        glGenBuffers(1, &d->ib_body_outline);
        glGenVertexArrays(1, &d->vao_body_outline);
        glBindVertexArray(d->vao_body_outline);
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_body);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_body_outline);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 52, (const void *)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 52, (const void *)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 52, (const void *)24);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 52, (const void *)36);
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 52, (const void *)44);
        glEnableVertexAttribArray(5); glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, 52, (const void *)48);
        glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
        /* v3.9.30: second index set of the same donor VBO for the t_head atlas islands. */
        glGenBuffers(1, &d->ib_body_atlas);
        glGenVertexArrays(1, &d->vao_body_atlas);
        glBindVertexArray(d->vao_body_atlas);
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_body);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_body_atlas);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 52, (const void *)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 52, (const void *)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 52, (const void *)24);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 52, (const void *)36);
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 52, (const void *)44);
        glEnableVertexAttribArray(5); glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, 52, (const void *)48);
        glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
        d->n_body_draw = d->body.n_indices;
        d->n_body_outline = d->body.n_indices;
        rebuild_outfit_ib(d);
    }

    d->ubo_frame = make_buf(GL_UNIFORM_BUFFER, (GLsizeiptr)sizeof(FrameCB), NULL, GL_DYNAMIC_DRAW);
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
    GLuint fbs[3] = {d->msaa_fbo, d->resolve_fbo, d->norm_fbo}, rbs[4] = {d->msaa_color_rb, d->msaa_depth_rb, d->resolve_depth_rb, d->norm_depth_rb};
    glDeleteFramebuffers(3, fbs); glDeleteRenderbuffers(4, rbs); glDeleteTextures(1, &d->resolve_tex); glDeleteTextures(1, &d->norm_tex);
    d->msaa_fbo = d->resolve_fbo = d->msaa_color_rb = d->msaa_depth_rb = d->resolve_depth_rb = d->resolve_tex = 0;
    d->norm_fbo = d->norm_tex = d->norm_depth_rb = 0; d->norm_w = d->norm_h = 0;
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
    if (ok) {
        glGenFramebuffers(1, &d->norm_fbo); glGenTextures(1, &d->norm_tex);
        glBindTexture(GL_TEXTURE_2D, d->norm_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, d->norm_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, d->norm_tex, 0);
        d->norm_depth_rb = attach_depth_rb(w, h, 0);
        d->norm_w = w; d->norm_h = h;
        ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && glGetError() == GL_NO_ERROR;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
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
    GLuint bufs[13] = {d->ubo_frame, d->vb_static, d->vb_dyn, d->ib, d->ib_shell, d->ib_bare, d->ib_shell_bare, d->ib_nude, d->ib_shell_nude, d->vb_feet, d->ib_feet, d->vb_body, d->ib_body};
    glDeleteSamplers(5, samps); glDeleteBuffers(13, bufs); glDeleteBuffers(ROBIN_MAX_MAT, d->ubo_mats);
    glDeleteVertexArrays(3, d->vao); glDeleteVertexArrays(2, d->vao_bare); glDeleteVertexArrays(2, d->vao_nude);
    if (d->vao_feet) glDeleteVertexArrays(1, &d->vao_feet);
    if (d->vao_body) glDeleteVertexArrays(1, &d->vao_body);
    if (d->vao_body_outline) glDeleteVertexArrays(1, &d->vao_body_outline);
    if (d->vao_body_atlas) glDeleteVertexArrays(1, &d->vao_body_atlas);
    if (d->ib_body_atlas) glDeleteBuffers(1, &d->ib_body_atlas);
    if (d->ib_body_outline) glDeleteBuffers(1, &d->ib_body_outline);
    if (d->ib_neck) glDeleteBuffers(1, &d->ib_neck);
    if (d->ib_shadow_non_nc) glDeleteBuffers(1, &d->ib_shadow_non_nc);
    bare_feet_free(&d->feet);
    bare_body_free(&d->body);
    free(d->hide_class); free(d->neck_rear); free(d->ib_src); free(d->sh_src);
    free(d->dyn_cpu); free(d->sv_cpu); geom_scene_free(&d->sc); free(d);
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
    if (draw_gl_upload_head_atlas(d, pk, err, el) != 0) { free(buf); return -1; }
    free(buf); return 0;
}

/* Android's Java texture loop uploads only the 17 pack textures; this helper is
 * also called from anydoll_gl_init so t_head=slot 120 actually gets its atlas. */
int draw_gl_upload_head_atlas(DrawGL *d, const BodyPack *pk, char *err, size_t el)
{
    if (!d || !pk) { set_err(err, el, "null DrawGL/BodyPack"); return -1; }
    /* 4096x2048 top-origin RTEX (4x2 cells of 1024). body_texture_read only
     * accepts RTEX; a .ppm here silently failed and left t_head on t_main/white. */
    char hp[700]; snprintf(hp, sizeof hp, "%s/donor_head_atlas.rtex", pk->dir);
    const size_t hcap=(size_t)4096*2048*4; uint32_t hw=0, hh=0, hf=0;
    uint8_t *hb=(uint8_t*)malloc(hcap);
    if (!hb || body_texture_read(hp, &hw, &hh, &hf, hb, hcap) != 0) {
        free(hb); set_err(err, el, "cannot read %s", hp); return -1;
    }
    draw_gl_set_texture_rgba(d, ROBIN_HEAD_TEX, (int)hw, (int)hh, 1, hb);
    free(hb);
    return 0;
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
    if (visible && d->clothes_hidden) return;
    d->shoes_hidden = visible ? 0 : 1;
    d->shadow_valid = 0;
    /* Outfit index rebuild uses GL buffers. The studio UI calls this from the
     * Android UI thread, which has no current EGL context, so the rebuild
     * waits until draw_gl_frame on the render thread. */
    d->outfit_dirty = 1;
}
int draw_gl_shoes_visible(const DrawGL *d)
{
    return (!d || !d->shoes_hidden) ? 1 : 0;
}
void draw_gl_set_outfit(DrawGL *d, int hide_shoes, int hide_outer, int hide_skirt)
{
    if (!d) return;
    d->shoes_hidden = hide_shoes ? 1 : 0;
    d->outer_hidden = hide_outer ? 1 : 0;
    d->skirt_hidden = hide_skirt ? 1 : 0;
    d->clothes_hidden = (d->outer_hidden && d->skirt_hidden) ? 1 : 0;
    if (d->clothes_hidden) d->shoes_hidden = 1;
    d->outfit_dirty = 1;
}
void draw_gl_set_clothes_visible(DrawGL *d, int visible)
{
    if (!d) return;
    if (visible) draw_gl_set_outfit(d, d->shoes_hidden && !d->clothes_hidden ? 1 : 0, 0, 0);
    else draw_gl_set_outfit(d, 1, 1, 1);
}
int draw_gl_clothes_visible(const DrawGL *d)
{
    return (!d || !d->clothes_hidden) ? 1 : 0;
}
int draw_gl_outer_visible(const DrawGL *d)
{
    return (!d || !d->outer_hidden) ? 1 : 0;
}
int draw_gl_skirt_visible(const DrawGL *d)
{
    return (!d || !d->skirt_hidden) ? 1 : 0;
}
const RobinGpuCaps    *draw_gl_caps(const DrawGL *d)    { return d ? &d->caps : NULL; }
const RobinGpuProfile *draw_gl_profile(const DrawGL *d) { return d ? &d->profile : NULL; }

static int qa_hair_hidden(void){static int v=-1; if(v<0){const char*e=getenv("ROBIN_HIDE_HAIR"); v=(e&&e[0]=='1')?1:0;} return v;}
static int qa_hide_all_native(void){static int v=-1; if(v<0){const char*e=getenv("ROBIN_QA_NATIVE_OFF"); v=(e&&e[0]=='1')?1:0;} return v;}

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
    glActiveTexture((GLenum)(GL_TEXTURE0 + 11));
    glBindTexture(GL_TEXTURE_2D, d->tex[ROBIN_HEAD_TEX] ? d->tex[ROBIN_HEAD_TEX] : d->tex_white);
    glBindSampler(11, d->tex_has_mip[ROBIN_HEAD_TEX] ? d->samp_lin : d->samp_lin_nomip);
}

static void draw_slot(const SlotDraw *sd)
{
    glDrawElements(GL_TRIANGLES, (GLsizei)sd->index_count, GL_UNSIGNED_INT, (const void *)((uintptr_t)sd->index_start * sizeof(uint32_t)));
}

int draw_gl_frame(DrawGL *d, const BodyPack *pk, const BodyFrame *fr, const DrawView *v, int pose_dirty)
{
    if (!d || !pk || !fr || !v) return -1;
    if (d->outfit_dirty) {
        rebuild_outfit_ib(d);
        d->outfit_dirty = 0;
    }
    if (pose_dirty || !d->has_vb) {
        geom_scene_build_vb(&d->sc, pk, fr, d->dyn_cpu);
        GLsizeiptr vb_sz = (GLsizeiptr)((size_t)d->n_verts * 13 * sizeof(float));
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_dyn);
        glBufferData(GL_ARRAY_BUFFER, vb_sz, NULL, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, vb_sz, d->dyn_cpu);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        d->has_vb = 1; d->shadow_valid = 0; d->feet_vb_valid = 0; d->body_vb_valid = 0;
        d->neck_flat = 0;
    }

    int hide_clothes = d->outer_hidden || d->skirt_hidden;
    int hide_shoes = d->shoes_hidden || d->skirt_hidden || (d->outer_hidden && d->skirt_hidden);
    /* The 1.51 body already includes seamless feet; shoes-only now also uses its
     * continuous legs (native HC_CALF hidden), so the old separate feet mesh stays off. */
    int draw_feet = (d->shoes_hidden && !d->outer_hidden && !d->skirt_hidden && d->vao_feet && d->feet.n_verts > 0 && d->feet.n_indices > 0 && !d->mat_hidden[0]) ? 1 : 0; /* v3.9.27: shoes-only uses the welded bare-feet mesh on the original calf loops */
    int draw_body = ((hide_clothes || hide_shoes) && d->vao_body && d->body.n_verts > 0 && d->body.n_indices > 0 && !d->mat_hidden[0]);
    if (0 && draw_body && !d->neck_flat) {
        flatten_neck_weld(d, pk, fr);
        GLsizeiptr vb_sz = (GLsizeiptr)((size_t)d->n_verts * 13 * sizeof(float));
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_dyn);
        glBufferSubData(GL_ARRAY_BUFFER, 0, vb_sz, d->dyn_cpu);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        d->neck_flat = 1;
        d->body_vb_valid = 0;
        d->shadow_valid = 0;
    } else if (!draw_body && d->neck_flat) {
        geom_scene_build_vb(&d->sc, pk, fr, d->dyn_cpu);
        GLsizeiptr vb_sz = (GLsizeiptr)((size_t)d->n_verts * 13 * sizeof(float));
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_dyn);
        glBufferSubData(GL_ARRAY_BUFFER, 0, vb_sz, d->dyn_cpu);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        d->neck_flat = 0;
        d->shadow_valid = 0;
    }
    if (draw_feet && !d->feet_vb_valid) {
        bare_feet_skin(&d->feet, pk, fr, d->dyn_cpu);
        GLsizeiptr fsz = (GLsizeiptr)((size_t)d->feet.n_verts * ROBIN_BF_STRIDE_F * sizeof(float));
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_feet);
        glBufferData(GL_ARRAY_BUFFER, fsz, NULL, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, fsz, d->feet.dyn_cpu);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        d->feet_vb_valid = 1;
    }
    if (draw_body && !d->body_vb_valid) {
        bare_body_skin(&d->body, pk, fr, d->dyn_cpu);
        GLsizeiptr bsz = (GLsizeiptr)((size_t)d->body.n_verts * ROBIN_BB_STRIDE_F * sizeof(float));
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_body);
        glBufferData(GL_ARRAY_BUFFER, bsz, NULL, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, bsz, d->body.dyn_cpu);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        d->body_vb_valid = 1;
    }

    const SlotDraw *body_slot = NULL;
    for (int s = 0; s < d->sc.n_slots; s++) {
        if (d->sc.slots[s].pass == 0 && d->sc.slots[s].material == 0) { body_slot = &d->sc.slots[s]; break; }
    }

    int rw = d->rw > 0 ? d->rw : d->w, rh = d->rh > 0 ? d->rh : d->h;
    FrameCB fcb;
    geom_fill_frame_cb(&d->sc, pk, fr, v, rw, rh, d->profile.shadow_size, 1, &fcb);
    if (!d->want_alpha_rt) {
        fcb.floor[0] = d->bg_rgba[0]; fcb.floor[1] = d->bg_rgba[1]; fcb.floor[2] = d->bg_rgba[2];
    }
    glBindBuffer(GL_UNIFORM_BUFFER, d->ubo_frame); glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr)sizeof(FrameCB), &fcb);
    glBindBuffer(GL_UNIFORM_BUFFER, 0); glBindBufferBase(GL_UNIFORM_BUFFER, 0, d->ubo_frame);

    GLuint main_vao  = d->vao[0];
    GLuint shell_vao = d->vao[1];
    if ((hide_clothes || hide_shoes) && d->vao_nude[0]) { main_vao = d->vao_nude[0]; shell_vao = d->vao_nude[1]; }
    else if (hide_shoes && d->vao_bare[0]) { main_vao = d->vao_bare[0]; shell_vao = d->vao_bare[1]; }

    /* Pass 1: Shadow map (skipped when pose and light are unchanged) */
    int light_dirty = fabsf(fcb.light[0] - d->last_light[0]) > 1e-6f || fabsf(fcb.light[1] - d->last_light[1]) > 1e-6f ||
                      fabsf(fcb.light[2] - d->last_light[2]) > 1e-6f;
    if (!d->shadow_valid || light_dirty) {
        glBindFramebuffer(GL_FRAMEBUFFER, d->shadow_fbo); glViewport(0, 0, d->profile.shadow_size, d->profile.shadow_size);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE); glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
        glDisable(GL_CULL_FACE); glDisable(GL_BLEND); CLEAR_DEPTH_1(); glClear(GL_DEPTH_BUFFER_BIT);
        glUseProgram(d->prog[P_SHADOW]); glBindVertexArray(main_vao);
        int switch_shadow_nc = d->outer_hidden && d->ib_shadow_non_nc;
        if (switch_shadow_nc) glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_shadow_non_nc);
        for (int s = 0; s < d->sc.n_slots; s++) {
            const SlotDraw *sd = &d->sc.slots[s];
        if (qa_hair_hidden() && (sd->mesh == 4 || sd->mesh == 5)) continue;
            if (qa_hide_all_native()) continue;
            if (sd->pass == 0 && !sd->eye && sd->index_count && !d->mat_hidden[sd->material]) draw_slot(sd);
        }
        if (switch_shadow_nc) glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_nude);
        if (draw_feet) {
            glUseProgram(d->prog[P_FEET_SHADOW]);
            glBindVertexArray(d->vao_feet);
            glDrawElements(GL_TRIANGLES, (GLsizei)d->feet.n_indices, GL_UNSIGNED_INT, (const void *)0);
        }
        if (draw_body) {
            glUseProgram(d->prog[P_FEET_SHADOW]);
            glBindVertexArray(d->vao_body);
            glDrawElements(GL_TRIANGLES, (GLsizei)d->n_body_draw, GL_UNSIGNED_INT, (const void *)0);
            if (d->n_body_atlas_draw && d->vao_body_atlas) {
                glBindVertexArray(d->vao_body_atlas);
                glDrawElements(GL_TRIANGLES, (GLsizei)d->n_body_atlas_draw, GL_UNSIGNED_INT, (const void *)0);
            }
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

    glBindVertexArray(main_vao);
    for (int s = 0; s < d->sc.n_slots; s++) {
        const SlotDraw *sd = &d->sc.slots[s];
        if (qa_hair_hidden() && (sd->mesh == 4 || sd->mesh == 5)) continue;
            if (qa_hide_all_native()) continue;
        if (sd->pass != 0 || sd->eye || !sd->index_count || d->mat_hidden[sd->material]) continue;
        apply_cull(sd->cull); bind_slot(d, sd, 0);
        if (sd->shader == BODY_SHADER_FACE) glUseProgram(d->prog[P_FACE]);
        else { glUseProgram(d->prog[P_BODY]); if (d->loc_taps_body >= 0) glUniform1i(d->loc_taps_body, d->profile.shadow_taps); }
        draw_slot(sd);
    }

    if (draw_feet && body_slot) {
        apply_cull(CULL_BACK);
        bind_slot(d, body_slot, 0);
        glUseProgram(d->prog[P_FEET]);
        if (d->loc_taps_feet >= 0) glUniform1i(d->loc_taps_feet, d->profile.shadow_taps);
        glBindVertexArray(d->vao_feet);
        glDrawElements(GL_TRIANGLES, (GLsizei)d->feet.n_indices, GL_UNSIGNED_INT, (const void *)0);
    }

    if (draw_body && body_slot) {
        apply_cull(CULL_BACK);
        bind_slot(d, body_slot, 0);
        glUseProgram(d->prog[P_FEET]);
        if (d->loc_taps_feet >= 0) glUniform1i(d->loc_taps_feet, d->profile.shadow_taps);
        glBindVertexArray(d->vao_body);
        glDrawElements(GL_TRIANGLES, (GLsizei)d->n_body_draw, GL_UNSIGNED_INT, (const void *)0);
        if (d->n_body_atlas_draw && d->vao_body_atlas) {
            glUseProgram(d->prog[P_BODY_DONOR]);
            if (d->loc_taps_body_donor >= 0) glUniform1i(d->loc_taps_body_donor, d->profile.shadow_taps);
            glBindVertexArray(d->vao_body_atlas);
            glDrawElements(GL_TRIANGLES, (GLsizei)d->n_body_atlas_draw, GL_UNSIGNED_INT, (const void *)0);
        }
    }

    if (d->outer_hidden && draw_body && body_slot && d->ib_neck && d->n_neck_idx > 0 && v->cam[9] > 0.0f) {
        /* v3.9.19: in rear/side views (cam[9]>0) the 1.51 upper-back skin can cover the
         * original back/side collar. Redraw only HC_NECK triangles where the 1.51 skin won the depth (GL_GREATER);
         * then re-run the normal main pass with GL_LEQUAL so hair/head still cover the
         * collar. No body triangle is removed, so no new skin gaps are created. */
        glBindVertexArray(main_vao);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_neck);
        apply_cull(body_slot->cull);
        bind_slot(d, body_slot, 0);
        if (body_slot->shader == BODY_SHADER_FACE) glUseProgram(d->prog[P_FACE]);
        else { glUseProgram(d->prog[P_BODY]); if (d->loc_taps_body >= 0) glUniform1i(d->loc_taps_body, d->profile.shadow_taps); }
        glDepthFunc(GL_GREATER);
        glDepthMask(GL_FALSE); /* do not destroy 1.51 body depth (caused see-through back) */
        glDrawElements(GL_TRIANGLES, (GLsizei)d->n_neck_idx, GL_UNSIGNED_INT, (const void *)0);
        glDepthMask(GL_TRUE);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ib_nude);
        glDepthFunc(GL_LEQUAL);
        for (int s = 0; s < d->sc.n_slots; s++) {
            const SlotDraw *sd = &d->sc.slots[s];
            if (qa_hair_hidden() && (sd->mesh == 4 || sd->mesh == 5)) continue;
            if (qa_hide_all_native()) continue;
            if (sd->pass != 0 || sd->eye || !sd->index_count || d->mat_hidden[sd->material]) continue;
            apply_cull(sd->cull); bind_slot(d, sd, 0);
            if (sd->shader == BODY_SHADER_FACE) glUseProgram(d->prog[P_FACE]);
            else { glUseProgram(d->prog[P_BODY]); if (d->loc_taps_body >= 0) glUniform1i(d->loc_taps_body, d->profile.shadow_taps); }
            draw_slot(sd);
        }
        glDepthFunc(GL_LESS);
    }

    if (d->n_shell_idx > 0) {
        glBindVertexArray(shell_vao); apply_cull(CULL_FRONT); glUseProgram(d->prog[P_OUTLINE]);
        if (d->loc_taps_outline >= 0) glUniform1i(d->loc_taps_outline, d->profile.shadow_taps);
        for (int s = 0; s < d->sc.n_slots; s++) {
            const SlotDraw *sd = &d->sc.slots[s];
        if (qa_hair_hidden() && (sd->mesh == 4 || sd->mesh == 5)) continue;
            if (qa_hide_all_native()) continue;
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
        /* v3.9.5: bare-body inverted hull removed. At wrist/chest/crotch creases the
         * extruded backfaces poked through and read as dark seam wedges; the skin uses
         * PBR-Toon shading without an outline shell. Clothing/hair outlines are untouched. */
        if (0 && draw_body && body_slot) {
            bind_slot(d, body_slot, 0);
            glUseProgram(d->prog[P_FEET_OUTLINE]);
            if (d->loc_taps_feet_outline >= 0) glUniform1i(d->loc_taps_feet_outline, d->profile.shadow_taps);
            glBindVertexArray(d->vao_body_outline ? d->vao_body_outline : d->vao_body);
            glDrawElements(GL_TRIANGLES, (GLsizei)(d->vao_body_outline ? d->n_body_outline : d->n_body_draw), GL_UNSIGNED_INT, (const void *)0);
        }
    }

    glDepthMask(GL_FALSE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    if (v->floor && d->show_floor) { glDisable(GL_CULL_FACE); glUseProgram(d->prog[P_FLOOR]); glBindVertexArray(d->vao[2]); glDrawArrays(GL_TRIANGLES, 0, 6); }
    glBindVertexArray(d->vao[0]);
    glUseProgram(d->prog[P_EYE]);
    for (int s = 0; s < d->sc.n_slots; s++) {
        const SlotDraw *sd = &d->sc.slots[s];
        if (qa_hair_hidden() && (sd->mesh == 4 || sd->mesh == 5)) continue;
            if (qa_hide_all_native()) continue;
        if (sd->pass == 0 && sd->eye && sd->index_count && !d->mat_hidden[sd->material]) { apply_cull(sd->cull); bind_slot(d, sd, 1); draw_slot(sd); }
    }
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glActiveTexture((GLenum)(GL_TEXTURE0 + 9)); glBindTexture(GL_TEXTURE_2D, 0);

    /* v3.9.28: normal G-buffer pass for inner contour linework (1.51 body only). */
    if (draw_body && d->norm_fbo && d->norm_w == rw && d->norm_h == rh && d->vao_body && d->n_body_draw > 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, d->norm_fbo);
        glViewport(0, 0, rw, rh);
        glDisable(GL_BLEND); glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
        glClearColor(0.5f, 0.5f, 0.5f, 0.0f); CLEAR_DEPTH_1();
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        apply_cull(CULL_BACK);
        glUseProgram(d->prog[P_NORM]);
        glBindVertexArray(d->vao_body);
        glDrawElements(GL_TRIANGLES, (GLsizei)d->n_body_draw, GL_UNSIGNED_INT, (const void *)0);
        if (d->n_body_atlas_draw && d->vao_body_atlas) {
            glBindVertexArray(d->vao_body_atlas);
            glDrawElements(GL_TRIANGLES, (GLsizei)d->n_body_atlas_draw, GL_UNSIGNED_INT, (const void *)0);
        }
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
    glUseProgram(d->prog[P_RESOLVE]);
    float eff_scale = (d->w > 0) ? ((float)rw / (float)d->w) : 1.0f;
    if (d->loc_resolve >= 0) glUniform4f(d->loc_resolve, d->sharpen, 1.0f, eff_scale, d->want_alpha_rt ? 1.0f : 0.0f);
    if (d->loc_resolve_so >= 0) glUniform4f(d->loc_resolve_so, d->bg_rgba[0], d->bg_rgba[1], d->bg_rgba[2], draw_body ? 1.0f : 0.0f);
    /* The continuous donor mesh has much denser anatomical curvature than the
     * mixed graft.  At the old 0.72 weight its breast/hip creases read as harsh
     * drawn-on lines, so retain them as soft form contours only in full undress. */
    if (d->loc_inner_line >= 0) glUniform1f(d->loc_inner_line, (d->outer_hidden && d->skirt_hidden) ? 0.28f : 0.72f);
    glActiveTexture((GLenum)(GL_TEXTURE0 + 1)); glBindTexture(GL_TEXTURE_2D, d->norm_tex); glBindSampler(1, 0);
    if (d->loc_resolve_norm >= 0) glUniform1i(d->loc_resolve_norm, 1);
    glBindVertexArray(d->vao[2]); glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D, 0); glUseProgram(0);
    glActiveTexture((GLenum)(GL_TEXTURE0 + 1)); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0);
    return 0;
}
