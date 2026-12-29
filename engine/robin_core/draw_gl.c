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
      X(void,UniformBlockBinding,(GLuint,GLuint,GLuint)) X(void,Uniform1i,(GLint,GLint)) X(void,Uniform4f,(GLint,GLfloat,GLfloat,GLfloat,GLfloat)) \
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
#include "robin_v2_body.h"
#include "robin_v2_native_keep.h"
#include "robin_v2_outfit_keep.h"

enum {
    P_SHADOW, P_FLOOR, P_BODY, P_FACE, P_EYE, P_OUTLINE, P_RESOLVE,
    P_FEET, P_FEET_SHADOW, P_FEET_OUTLINE, P_NORM, P_BARE_BODY, P_STOCKING, P_COUNT
};

struct DrawGL {
    GeomScene sc; RobinGpuCaps caps; RobinGpuProfile profile;
    int w, h, rw, rh, n_tex, has_vb, shadow_valid, feet_vb_valid, body_vb_valid;
    int last_body_mode;
    float bg_rgba[4], render_scale, sharpen;
    int show_floor, want_alpha_rt, shoes_hidden, clothes_hidden, outer_hidden, skirt_hidden, inner_bare;
    int stocking_enabled, stocking_style;
    float stocking_rgb[3], stocking_denier, stocking_l, stocking_r;
    float outer_peel, skirt_peel;
    uint8_t *vert_garment;
    float *vert_rest_y;
    float last_light[3], *dyn_cpu;
    uint32_t n_verts, n_shell_idx;
    GLuint vao[3], vao_bare[2], vao_nude[2], vb_static, vb_dyn;
    GLuint vao_no_outer[2], vao_no_outer_bare[2], vao_no_skirt[2], vao_no_skirt_bare[2];
    GLuint vao_inner_bare[2];
    GLuint ib, ib_shell, ib_bare, ib_shell_bare, ib_nude, ib_shell_nude;
    GLuint ib_no_outer, ib_shell_no_outer, ib_no_outer_bare, ib_shell_no_outer_bare;
    GLuint ib_no_skirt, ib_shell_no_skirt, ib_no_skirt_bare, ib_shell_no_skirt_bare;
    GLuint ib_inner_bare, ib_shell_inner_bare;
    GLuint ubo_frame, ubo_mats[ROBIN_MAX_MAT];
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
    GLint loc_taps_body, loc_taps_outline, loc_outline_is_face, loc_resolve, loc_resolve_so, loc_resolve_norm;
    GLint loc_taps_feet, loc_taps_feet_outline, loc_taps_bare_body;
    GLint loc_stocking_cfg, loc_stocking_col;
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
    static const char *const FS_BARE_BODY =
        "void main() {\n"
        "    /* Sample Robin_Body_Map1_D at original porcelain skin texel (0.318, 0.728)\n"
        "     * so bare-body skin matches Robin's native neck/face/limb skin tone with\n"
        "     * zero UV seam artifacts and no external atlas dependency. */\n"
        "    vec3 alb = textureLod(t_main, vec2(0.318, 0.728), 0.0).rgb * m_color.rgb;\n"
        "    vec3 npert = safe_norm(v_wn);\n"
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
        "    frag_color = vec4(col, 1.0);\n"
        "}\n";
    static const char *const VS_STOCKING =
        "layout(location=0) in vec3 a_pos;\n"
        "layout(location=1) in vec3 a_nrm;\n"
        "layout(location=3) in vec2 a_uv;\n"
        "uniform vec4 u_stocking_cfg;\n"
        "out vec3 v_wpos, v_wn;\n"
        "out vec4 v_st_info;\n"
        "void main() {\n"
        "    float rx = a_uv.x, ry = a_uv.y;\n"
        "    float top_l = u_stocking_cfg.z * 0.94;\n"
        "    float top_r = u_stocking_cfg.w * 0.94;\n"
        "    float side = smoothstep(-0.022, 0.022, rx);\n"
        "    float top_y = mix(top_r, top_l, side);\n"
        "    float pull_amt = clamp((0.88 - top_y) / 0.55, 0.0, 1.0);\n"
        "    float dc = (ry - (top_y - 0.015)) / 0.016;\n"
        "    float cuff = exp(-dc * dc) * step(ry, top_y + 0.006) * smoothstep(0.02, 0.06, top_y);\n"
        "    float wave = sin(ry * 260.0) * 0.00055 * cuff * (0.35 + 0.65 * pull_amt);\n"
        "    float lift = 0.0014 + cuff * (0.0012 + 0.0038 * pull_amt) + wave;\n"
        "    vec3 n_loc = normalize(a_nrm);\n"
        "    vec3 pos_off = a_pos + n_loc * lift;\n"
        "    vec3 wp = (g_arm * vec4(pos_off, 1.0)).xyz;\n"
        "    v_wpos = wp;\n"
        "    v_wn = mat3(g_arm) * n_loc;\n"
        "    v_st_info = vec4(rx, ry, cuff, top_y);\n"
        "    gl_Position = g_proj * (g_view * vec4(wp, 1.0));\n"
        "}\n";
    static const char *const FS_STOCKING =
        "uniform vec4 u_stocking_cfg;\n"
        "uniform vec4 u_stocking_col;\n"
        "in vec3 v_wpos, v_wn;\n"
        "in vec4 v_st_info;\n"
        "layout(location=0) out vec4 frag_color;\n"
        "void main() {\n"
        "    float rx = v_st_info.x, ry = v_st_info.y;\n"
        "    float cuff = v_st_info.z, top_y = v_st_info.w;\n"
        "    if (top_y < 0.018 || ry > top_y + 0.003 || ry > 0.955) discard;\n"
        "    float edge_aa = 1.0 - smoothstep(top_y - 0.004, top_y + 0.002, ry);\n"
        "    vec3 N = normalize(v_wn);\n"
        "    vec3 V = normalize(g_cam_pos.xyz - v_wpos);\n"
        "    vec3 L = normalize(g_light.xyz);\n"
        "    vec3 H = normalize(L + V);\n"
        "    float ndv = abs(dot(N, V));\n"
        "    /* Optical path from fabric-tear.vercel.app: grazing silhouette thickens naturally */\n"
        "    float path = inversesqrt(ndv * ndv + 0.18 * (1.0 - ndv * ndv));\n"
        "    float thickness = clamp(u_stocking_cfg.y, 0.0, 1.0);\n"
        "    float style = u_stocking_col.w;\n"
        "    float knee_mask = exp(-pow((ry - 0.44) / 0.075, 2.0));\n"
        "    float base_d = (0.08 + 0.90 * thickness * sqrt(max(thickness, 1e-4))) * (1.0 - 0.12 * knee_mask);\n"
        "    float band = smoothstep(top_y - 0.032, top_y - 0.015, ry);\n"
        "    float toes = 1.0 - smoothstep(0.045, 0.095, ry);\n"
        "    float density = mix(base_d, max(base_d, 0.88), band * 0.78);\n"
        "    density = mix(density, max(density, 0.92), cuff * 0.72);\n"
        "    density = mix(density, max(density, 0.56), toes * 0.55);\n"
        "    /* Screen-space-filtered procedural nylon knit weave / rib / fishnet */\n"
        "    float ang = atan(N.z, N.x);\n"
        "    float fw = fwidth(ry) * 420.0;\n"
        "    float lod = 1.0 - smoothstep(0.25, 0.95, fw);\n"
        "    float knit = (sin(ang * 140.0 + sin(ry * 220.0) * 0.6) * sin(ry * 780.0)) * 0.5 * lod;\n"
        "    if (style > 2.5) {\n"
        "        /* Fishnet diamond mesh */\n"
        "        float u1 = fract((ang * 9.5 + ry * 46.0) * 0.5);\n"
        "        float u2 = fract((ang * 9.5 - ry * 46.0) * 0.5);\n"
        "        float d1 = min(u1, 1.0 - u1), d2 = min(u2, 1.0 - u2);\n"
        "        float net = 1.0 - smoothstep(0.055, 0.115, min(d1, d2));\n"
        "        density = mix(0.06, 0.92, max(net, max(band * 0.85, toes * 0.65)));\n"
        "    } else if (style > 1.5) {\n"
        "        /* Ribbed mid-calf / knee socks */\n"
        "        float rib = 0.5 + 0.5 * sin(ang * 56.0);\n"
        "        density = clamp(density + (rib - 0.5) * 0.16 * lod, 0.10, 0.98);\n"
        "    } else if (style > 0.5) {\n"
        "        /* Thigh-high lace top trim */\n"
        "        float lace = band * (0.5 + 0.5 * sin(ang * 36.0)) * (0.5 + 0.5 * sin(ry * 360.0));\n"
        "        density = clamp(density + lace * 0.22, 0.05, 0.98);\n"
        "    }\n"
        "    float a = clamp(density + density * (1.0 - density) * 0.85 * knit, 0.02, 0.985);\n"
        "    float alpha = (1.0 - pow(max(1.0 - a, 0.01), path)) * edge_aa;\n"
        "    /* Warm anisotropic nylon silk sheen preserving dark nylon richness */\n"
        "    vec3 ucol = u_stocking_col.rgb;\n"
        "    float diff = max(dot(N, L), 0.0);\n"
        "    float back_fill = max(dot(N, normalize(vec3(0.8, 1.1, -1.8))), 0.0);\n"
        "    float spec = pow(max(dot(N, H), 0.0), 18.0) * (0.16 + 0.14 * (1.0 - ndv));\n"
        "    float rim = pow(1.0 - ndv, 2.6) * 0.09;\n"
        "    float luma = dot(ucol, vec3(0.2126, 0.7152, 0.0722));\n"
        "    float black_yarn = 1.0 - smoothstep(0.008, 0.035, luma);\n"
        "    vec3 silk_tint = mix(vec3(1.0), vec3(0.70, 0.595, 0.56), black_yarn);\n"
        "    vec3 col = ucol * (0.58 + 0.44 * diff + 0.16 * back_fill) + (spec + rim) * silk_tint;\n"
        "    /* Subtle rolled-cuff fold shading */\n"
        "    col *= (1.0 - cuff * 0.14 * (0.5 + 0.5 * sin(ry * 260.0)));\n"
        "    frag_color = vec4(col * alpha, alpha);\n"
        "}\n";
    const struct { GLenum t; int n; const char *lbl; const char *p[5]; } S[21] = {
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
        {GL_FRAGMENT_SHADER, 3, "fs_stock", {h, ROBIN_GL_UBO_FRAME, FS_STOCKING, NULL, NULL}}
    };
    static const struct { int vs, fs; const char *lbl; } P[P_COUNT] = {
        {2,9,"shadow"}, {3,10,"floor"}, {0,5,"body"}, {0,6,"face"}, {0,7,"eye"}, {1,8,"outline"}, {4,11,"resolve"},
        {12,13,"feet"}, {14,9,"feet_shadow"}, {15,16,"feet_outline"}, {12,17,"norm"}, {12,18,"bare_body"},
        {19,20,"stocking"}
    };
    GLuint sh[21] = {0}; int rc = -1;
    for (int i = 0; i < 21; i++) if (!(sh[i] = compile_sh(S[i].t, S[i].p, S[i].n, S[i].lbl, err, el))) goto end;
    for (int i = 0; i < P_COUNT; i++) if (!(d->prog[i] = link_prog(sh[P[i].vs], sh[P[i].fs], P[i].lbl, err, el))) goto end;
    d->loc_taps_body         = glGetUniformLocation(d->prog[P_BODY], "u_shadow_taps");
    d->loc_taps_outline      = glGetUniformLocation(d->prog[P_OUTLINE], "u_shadow_taps");
    d->loc_outline_is_face   = glGetUniformLocation(d->prog[P_OUTLINE], "u_is_face");
    d->loc_resolve           = glGetUniformLocation(d->prog[P_RESOLVE], "u_resolve");
    d->loc_resolve_so        = glGetUniformLocation(d->prog[P_RESOLVE], "u_so");
    d->loc_resolve_norm      = glGetUniformLocation(d->prog[P_RESOLVE], "t_norm");
    d->loc_taps_feet         = glGetUniformLocation(d->prog[P_FEET], "u_shadow_taps");
    d->loc_taps_feet_outline = glGetUniformLocation(d->prog[P_FEET_OUTLINE], "u_shadow_taps");
    d->loc_taps_bare_body    = glGetUniformLocation(d->prog[P_BARE_BODY], "u_shadow_taps");
    d->loc_stocking_cfg      = glGetUniformLocation(d->prog[P_STOCKING], "u_stocking_cfg");
    d->loc_stocking_col      = glGetUniformLocation(d->prog[P_STOCKING], "u_stocking_col");
    rc = 0;
end:
    for (int i = 0; i < 21; i++) if (sh[i]) glDeleteShader(sh[i]);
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
    /* Classify outfit vertices for continuous pinch-and-peel garment sliding */
    d->vert_garment = (uint8_t *)calloc(nv, 1);
    d->vert_rest_y  = (float *)calloc(nv, sizeof(float));
    if (d->vert_garment && d->vert_rest_y) {
        for (uint32_t m = 0; m < pk->n_meshes; m++) {
            const BodyMesh *me = &pk->meshes[m];
            for (uint32_t k = 0; k < me->n_verts; k++) {
                uint32_t gv = me->vert0 + k;
                uint32_t gp = pk->vt_point[gv];
                if (gp < pk->n_points) d->vert_rest_y[gv] = pk->pt_pos[3 * (size_t)gp + 1];
            }
        }
        for (uint32_t t = 0; t < pk->n_tris; t++) {
            uint32_t i0 = ib_cpu[3 * t], i1 = ib_cpu[3 * t + 1], i2 = ib_cpu[3 * t + 2];
            if (v2_native_keep(i0) && v2_native_keep(i1) && v2_native_keep(i2)) continue;
            uint8_t g = 0;
            if (v2_tri_bit(ROBIN_V2_TRI_OUTER_BITS, t)) g = 1;
            else if (v2_tri_bit(ROBIN_V2_TRI_SKIRT_BITS, t)) g = 2;
            if (g) {
                if (i0 < nv && !v2_native_keep(i0)) d->vert_garment[i0] = g;
                if (i1 < nv && !v2_native_keep(i1)) d->vert_garment[i1] = g;
                if (i2 < nv && !v2_native_keep(i2)) d->vert_garment[i2] = g;
            }
        }
    }
    d->vb_static = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)(nv * 16 * sizeof(float)), sv, GL_STATIC_DRAW);
    d->vb_dyn    = make_buf(GL_ARRAY_BUFFER, (GLsizeiptr)(nv * 13 * sizeof(float)), d->dyn_cpu, GL_STREAM_DRAW);
    d->ib        = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)pk->n_tris * 3 * sizeof(uint32_t)), ib_cpu, GL_STATIC_DRAW);
    d->ib_shell  = make_buf(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)sh_alloc * sizeof(uint32_t)), sh_cpu, GL_STATIC_DRAW);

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
    glGenVertexArrays(3, d->vao);
    setup_mesh_vao(d->vao[0], d->vb_static, d->vb_dyn, d->ib);
    setup_mesh_vao(d->vao[1], d->vb_static, d->vb_dyn, d->ib_shell);
    glGenVertexArrays(2, d->vao_bare);
    setup_mesh_vao(d->vao_bare[0], d->vb_static, d->vb_dyn, d->ib_bare);
    setup_mesh_vao(d->vao_bare[1], d->vb_static, d->vb_dyn, d->ib_shell_bare);
    glGenVertexArrays(2, d->vao_nude);
    setup_mesh_vao(d->vao_nude[0], d->vb_static, d->vb_dyn, d->ib_nude);
    setup_mesh_vao(d->vao_nude[1], d->vb_static, d->vb_dyn, d->ib_shell_nude);
    if (d->ib_no_outer) {
        glGenVertexArrays(2, d->vao_no_outer);
        setup_mesh_vao(d->vao_no_outer[0], d->vb_static, d->vb_dyn, d->ib_no_outer);
        setup_mesh_vao(d->vao_no_outer[1], d->vb_static, d->vb_dyn, d->ib_shell_no_outer);
        glGenVertexArrays(2, d->vao_no_outer_bare);
        setup_mesh_vao(d->vao_no_outer_bare[0], d->vb_static, d->vb_dyn, d->ib_no_outer_bare);
        setup_mesh_vao(d->vao_no_outer_bare[1], d->vb_static, d->vb_dyn, d->ib_shell_no_outer_bare);
        glGenVertexArrays(2, d->vao_no_skirt);
        setup_mesh_vao(d->vao_no_skirt[0], d->vb_static, d->vb_dyn, d->ib_no_skirt);
        setup_mesh_vao(d->vao_no_skirt[1], d->vb_static, d->vb_dyn, d->ib_shell_no_skirt);
        glGenVertexArrays(2, d->vao_no_skirt_bare);
        setup_mesh_vao(d->vao_no_skirt_bare[0], d->vb_static, d->vb_dyn, d->ib_no_skirt_bare);
        setup_mesh_vao(d->vao_no_skirt_bare[1], d->vb_static, d->vb_dyn, d->ib_shell_no_skirt_bare);
        glGenVertexArrays(2, d->vao_inner_bare);
        setup_mesh_vao(d->vao_inner_bare[0], d->vb_static, d->vb_dyn, d->ib_inner_bare);
        setup_mesh_vao(d->vao_inner_bare[1], d->vb_static, d->vb_dyn, d->ib_shell_inner_bare);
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
    GLuint bufs[23] = {d->ubo_frame, d->vb_static, d->vb_dyn, d->ib, d->ib_shell, d->ib_bare, d->ib_shell_bare,
                       d->ib_nude, d->ib_shell_nude, d->vb_feet, d->ib_feet, d->vb_body, d->ib_body,
                       d->ib_no_outer, d->ib_shell_no_outer, d->ib_no_outer_bare, d->ib_shell_no_outer_bare,
                       d->ib_no_skirt, d->ib_shell_no_skirt, d->ib_no_skirt_bare, d->ib_shell_no_skirt_bare,
                       d->ib_inner_bare, d->ib_shell_inner_bare};
    glDeleteSamplers(5, samps); glDeleteBuffers(23, bufs); glDeleteBuffers(ROBIN_MAX_MAT, d->ubo_mats);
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
    free(d->vert_garment); free(d->vert_rest_y);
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
    d->stocking_style  = style < 0 ? 0 : (style > 3 ? 3 : style);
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
        d->has_vb = 0;
        d->shadow_valid = 0;
        d->body_vb_valid = 0;
    }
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
        /* Continuous manual pinch-and-peel garment sliding (outer top & skirt stop at ANY height!) */
        if ((d->outer_peel > 0.005f || d->skirt_peel > 0.005f) && d->vert_garment && d->vert_rest_y) {
            float op = d->outer_peel;
            float sp = d->skirt_peel;
            float outer_cut = 1.28f - op * 0.44f; /* slides from shoulders (1.28m) down to waist (0.84m) */
            float skirt_cut = 0.96f - sp * 0.56f; /* slides from waist (0.96m) down to knees/calves (0.40m) */
            for (uint32_t v = 0; v < d->n_verts; v++) {
                uint8_t g = d->vert_garment[v];
                if (!g) continue;
                float *o = d->dyn_cpu + (size_t)v * 13;
                float ry = d->vert_rest_y[v];
                if (g == 1 && op > 0.005f && !d->outer_hidden) {
                    float drop = op * 0.24f;
                    float over = ry - outer_cut;
                    if (over > 0.0f) {
                        /* Gather peeled upper fabric cleanly into the rolled-down hem ring */
                        float gather = over * 0.88f;
                        float flare = 0.016f * op * (1.0f - expf(-over * 12.0f));
                        o[0] += o[3] * flare;
                        o[1] -= (drop + gather);
                        o[2] += o[5] * flare;
                    } else {
                        o[0] += o[3] * (0.008f * op);
                        o[1] -= drop * 0.55f;
                        o[2] += o[5] * (0.008f * op);
                    }
                } else if (g == 2 && sp > 0.005f && !d->skirt_hidden) {
                    float drop = sp * 0.40f;
                    float flare = 0.018f * sp;
                    float over = ry - skirt_cut;
                    float gather = (over > 0.0f) ? (over * 0.72f) : 0.0f;
                    o[0] += o[3] * flare;
                    o[1] -= (drop + gather);
                    o[2] += o[5] * flare;
                }
            }
        }
        GLsizeiptr vb_sz = (GLsizeiptr)((size_t)d->n_verts * 13 * sizeof(float));
        glBindBuffer(GL_ARRAY_BUFFER, d->vb_dyn);
        glBufferData(GL_ARRAY_BUFFER, vb_sz, NULL, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, vb_sz, d->dyn_cpu);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        d->has_vb = 1; d->shadow_valid = 0; d->feet_vb_valid = 0; d->body_vb_valid = 0;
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
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        d->feet_vb_valid = 1;
    }
    int need_body_skin = draw_body || draw_stocking;
    int skin_lower_only = draw_body ? use_lower_body : 1;
    int skin_omit_feet = draw_body ? omit_bare_feet : (!d->shoes_hidden);
    if (need_body_skin && (!d->body_vb_valid || d->soft_body.active || d->last_body_mode != (skin_lower_only | (skin_omit_feet << 1)))) {
        d->last_body_mode = (skin_lower_only | (skin_omit_feet << 1));
        bare_body_skin(&d->body, pk, fr, &d->soft_body, skin_lower_only, skin_omit_feet);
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
    if (draw_body) {
        if (!d->outer_hidden && !d->skirt_hidden && (d->inner_bare || peeling_outer || peeling_skirt)) {
            if ((d->inner_bare || d->shoes_hidden) && d->vao_inner_bare[0]) {
                main_vao  = d->vao_inner_bare[0];
                shell_vao = d->vao_inner_bare[1];
            } else {
                main_vao  = d->vao[0];
                shell_vao = d->vao[1];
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

    glBindVertexArray(main_vao);
    for (int s = 0; s < d->sc.n_slots; s++) {
        const SlotDraw *sd = &d->sc.slots[s];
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
        glUseProgram(d->prog[P_BARE_BODY]);
        if (d->loc_taps_bare_body >= 0) glUniform1i(d->loc_taps_bare_body, d->profile.shadow_taps);
        glBindVertexArray(body_vao);
        glDrawElements(GL_TRIANGLES, (GLsizei)body_nidx, GL_UNSIGNED_INT, (const void *)0);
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
        GLuint st_vao = (!d->shoes_hidden && d->vao_body_lower_no_feet && d->n_body_lower_no_feet_idx > 0)
                        ? d->vao_body_lower_no_feet
                        : ((d->vao_body_lower && d->n_body_lower_idx > 0) ? d->vao_body_lower : d->vao_body);
        uint32_t st_nidx = (!d->shoes_hidden && d->vao_body_lower_no_feet && d->n_body_lower_no_feet_idx > 0)
                           ? d->n_body_lower_no_feet_idx
                           : ((d->vao_body_lower && d->n_body_lower_idx > 0) ? d->n_body_lower_idx : d->body.n_indices);
        apply_cull(CULL_BACK);
        glUseProgram(d->prog[P_STOCKING]);
        if (d->loc_stocking_cfg >= 0) {
            glUniform4f(d->loc_stocking_cfg, 1.0f, d->stocking_denier, d->stocking_l, d->stocking_r);
        }
        if (d->loc_stocking_col >= 0) {
            glUniform4f(d->loc_stocking_col, d->stocking_rgb[0], d->stocking_rgb[1], d->stocking_rgb[2], (float)d->stocking_style);
        }
        glBindVertexArray(st_vao);
        glDrawElements(GL_TRIANGLES, (GLsizei)st_nidx, GL_UNSIGNED_INT, (const void *)0);
    }
    if (v->floor && d->show_floor) { glDisable(GL_CULL_FACE); glUseProgram(d->prog[P_FLOOR]); glBindVertexArray(d->vao[2]); glDrawArrays(GL_TRIANGLES, 0, 6); }
    glBindVertexArray(d->vao[0]);
    glUseProgram(d->prog[P_EYE]);
    for (int s = 0; s < d->sc.n_slots; s++) {
        const SlotDraw *sd = &d->sc.slots[s];
        if (sd->pass == 0 && sd->eye && sd->index_count && !d->mat_hidden[sd->material]) { apply_cull(sd->cull); bind_slot(d, sd, 1); draw_slot(sd); }
    }
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glActiveTexture((GLenum)(GL_TEXTURE0 + 9)); glBindTexture(GL_TEXTURE_2D, 0);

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
    glBindVertexArray(d->vao[2]); glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, 0); glUseProgram(0);
    return 0;
}
