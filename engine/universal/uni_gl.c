/* uni_gl.c: 2K/4K Crisp OpenGL ES 3.0 / GL 3.3 Renderer with 2K PCF Shadows, 4x MSAA, 16x Aniso & CAS Resolve. */
#include "uni_gl.h"
#include "uni_gl_shaders.h"
#include "uni_math.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__ANDROID__) || defined(__EMSCRIPTEN__) || defined(__OHOS__)
  #include <GLES3/gl3.h>
  #define UNI_GL_ES 1
#elif defined(__APPLE__)
  #include <TargetConditionals.h>
  #if TARGET_OS_IPHONE
    #include <OpenGLES/ES3/gl.h>
    #define UNI_GL_ES 1
  #else
    #include <OpenGL/gl3.h>
    #define UNI_GL_ES 0
  #endif
#else
  #define UNI_GL_ES 0
  typedef unsigned int GLuint;
  typedef int GLint;
#endif

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
  #define GL_TEXTURE_MAX_ANISOTROPY_EXT     0x84FE
  #define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

#define UNI_MAX_TEX 512
#define UNI_MAX_MAT 512
#define UNI_GPU_MAX_BONES 256

struct UniGL {
    int w, h, rw, rh;
    int bg_theme;
    int show_floor;
    int show_outline;
    int shadow_size;
    int msaa_samples;
    float render_scale;
    float sharpen;
    float max_aniso;
    uint32_t n_verts;
    uint32_t n_tex;
    int gpu_skin_ok;
    float *dyn_vb;

    GLuint vao_mesh, vao_empty, vao_air;
    GLuint vb_dyn, vb_uv, vb_rest, vb_rnrm, vb_joints, vb_weights, vb_air, ib, ubo_fluid, ubo_bones;
    GLuint tex[UNI_MAX_TEX];
    GLuint tex_white, tex_wet;
    uint8_t mat_hidden[UNI_MAX_MAT];
    int   wet_active, air_count;
    float liquid_rgba[4];
    float body_bounds[4]; /* y_foot, y_hip, y_top, 0 */
    float leg_x[2];       /* leg_x_hi, leg_x_lo */
    float leg_z[2];       /* leg_z_hi, leg_z_lo */
    float air_pts[96 * 8];
    int   stock_enabled, stock_style;
    float stock_rgb[3], stock_denier, stock_l, stock_r;
    float light_azim, light_elev, light_temp, bloom, dof;
    int   custom_light;

    GLuint shadow_fbo, shadow_tex;
    GLuint msaa_fbo, msaa_col_rb, msaa_dep_rb;
    GLuint res_fbo, res_tex, res_dep_rb;

    GLuint prog_bg, prog_shadow, prog_floor, prog_toon, prog_outline, prog_resolve, prog_drop;
    GLint bg_top, bg_bot;
    GLint sh_lvp, sh_gskin;
    GLint fl_vp, fl_y, fl_col;
    GLint tn_vp, tn_lvp, tn_cam, tn_light, tn_base, tn_shade, tn_rim, tn_emis, tn_shd, tn_flg, tn_tex, tn_shtex, tn_shon;
    GLint tn_wet, tn_liq, tn_wcfg, tn_bnds, tn_stcfg, tn_stcol, tn_gskin;
    GLint dr_vp, dr_liq;
    GLint ol_vp, ol_cam, ol_w, ol_col, ol_flg, ol_shd, ol_tex, ol_gskin;
    GLint rs_tex, rs_cfg, rs_pfx;
};

static void set_err(char *err, size_t n, const char *msg) {
    if (err && n) snprintf(err, n, "%s", msg ? msg : "");
}

void uni_cam_compute_vp(const UniCamera *cam, float aspect, float out_eye[3], float out_view[16], float out_vp[16]) {
    float asp = aspect > 0.1f ? aspect : 0.5625f;
    float z = um_clampf(cam->zoom, -2.2f, 4.0f);
    float dist = cam->dist_full * powf(fmaxf(cam->dist_face / fmaxf(cam->dist_full, 0.2f), 0.04f), z);
    dist = um_clampf(dist, 0.025f, 30.0f);
    float cp = cosf(cam->pitch), sp = sinf(cam->pitch);
    float sy = sinf(cam->yaw), cyaw = cosf(cam->yaw);
    /* Gimbal-free continuous 360-degree orthonormal basis (Y-up world) */
    float b[3]  = { sy * cp, sp, cyaw * cp };
    float rt[3] = { cyaw, 0.0f, -sy };
    float up[3] = { -sy * sp, cp, -cyaw * sp };
    float target[3];
    if (cam->pan_world_active) {
        target[0] = cam->pan_world[0];
        target[1] = cam->center_y + cam->pan_world[1];
        target[2] = cam->pan_world[2];
    } else {
        float pan_mag = sqrtf(cam->pan[0]*cam->pan[0] + cam->pan[1]*cam->pan[1]);
        float face_w = um_clampf(z, 0.0f, 1.0f) * um_clampf(1.0f - pan_mag * 2.5f, 0.0f, 1.0f);
        float cy = cam->center_y + (cam->face_y - cam->center_y) * face_w;
        target[0] = cam->pan[0];
        target[1] = cy + cam->pan[1];
        target[2] = 0.0f;
    }
    float eye[3] = { target[0] + dist * b[0], target[1] + dist * b[1], target[2] + dist * b[2] };
    /* Direct view matrix from orthonormal (rt, up, b) — zero singularity at pitch = ±90 deg */
    float view[16];
    view[0]  = rt[0]; view[4]  = rt[1]; view[8]  = rt[2]; view[12] = -(rt[0]*eye[0] + rt[1]*eye[1] + rt[2]*eye[2]);
    view[1]  = up[0]; view[5]  = up[1]; view[9]  = up[2]; view[13] = -(up[0]*eye[0] + up[1]*eye[1] + up[2]*eye[2]);
    view[2]  = b[0];  view[6]  = b[1];  view[10] = b[2];  view[14] = -(b[0]*eye[0]  + b[1]*eye[1]  + b[2]*eye[2]);
    view[3]  = 0.0f;  view[7]  = 0.0f;  view[11] = 0.0f;  view[15] = 1.0f;
    float proj[16];
    um_m4_perspective(proj, (cam->fov_deg > 10.0f ? cam->fov_deg : 34.0f) * (float)M_PI / 180.0f, asp, 0.008f, 90.0f);
    if (out_eye) memcpy(out_eye, eye, 12);
    if (out_view) memcpy(out_view, view, 64);
    if (out_vp) um_m4_mul(out_vp, proj, view);
}

#if UNI_GL_ES || defined(__APPLE__)
static GLuint compile_sh(GLenum type, const char *hdr, const char *src, char *err, size_t el) {
    GLuint s = glCreateShader(type);
    if (!s) return 0;
    const char *parts[2] = {hdr, src};
    glShaderSource(s, 2, parts, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = "";
        glGetShaderInfoLog(s, sizeof log - 1, NULL, log);
        if (err && el) snprintf(err, el, "uni shader: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint make_prog(const char *vs_src, const char *fs_src, char *err, size_t el) {
    const char *hdr = UNI_GL_ES ? UNI_GL_HDR_ES3 : UNI_GL_HDR_GL33;
    GLuint vs = compile_sh(GL_VERTEX_SHADER, hdr, vs_src, err, el);
    if (!vs) return 0;
    GLuint fs = compile_sh(GL_FRAGMENT_SHADER, hdr, fs_src, err, el);
    if (!fs) { glDeleteShader(vs); return 0; }
    GLuint p = glCreateProgram();
    glAttachShader(p, vs); glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs); glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512] = "";
        glGetProgramInfoLog(p, sizeof log - 1, NULL, log);
        if (err && el) snprintf(err, el, "uni link: %s", log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

static void destroy_fbos(UniGL *g) {
    GLuint fbs[3] = {g->shadow_fbo, g->msaa_fbo, g->res_fbo};
    GLuint rbs[3] = {g->msaa_col_rb, g->msaa_dep_rb, g->res_dep_rb};
    GLuint txs[2] = {g->shadow_tex, g->res_tex};
    glDeleteFramebuffers(3, fbs);
    glDeleteRenderbuffers(3, rbs);
    glDeleteTextures(2, txs);
    g->shadow_fbo = g->msaa_fbo = g->res_fbo = 0;
    g->msaa_col_rb = g->msaa_dep_rb = g->res_dep_rb = 0;
    g->shadow_tex = g->res_tex = 0;
}

static void rebuild_fbos(UniGL *g) {
    destroy_fbos(g);
    int maxd = 4096;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxd);
    if (maxd > 4096) maxd = 4096;

    /* 1. 2K Shadow Depth FBO */
    int ssz = g->shadow_size > 256 ? g->shadow_size : 2048;
    if (ssz > maxd) ssz = maxd;
    glGenFramebuffers(1, &g->shadow_fbo);
    glGenTextures(1, &g->shadow_tex);
    glBindTexture(GL_TEXTURE_2D, g->shadow_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    while (glGetError() != GL_NO_ERROR) {}
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, ssz, ssz, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    glBindFramebuffer(GL_FRAMEBUFFER, g->shadow_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g->shadow_tex, 0);
    GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || glGetError() != GL_NO_ERROR) {
        while (glGetError() != GL_NO_ERROR) {}
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT16, ssz, ssz, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, NULL);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g->shadow_tex, 0);
    }
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glDeleteFramebuffers(1, &g->shadow_fbo); glDeleteTextures(1, &g->shadow_tex);
        g->shadow_fbo = g->shadow_tex = 0;
    }

    /* 2. Supersampled Color + 4x MSAA FBO */
    float sc = um_clampf(g->render_scale, 0.75f, 1.5f);
    int rw = (int)roundf((float)g->w * sc), rh = (int)roundf((float)g->h * sc);
    if (rw > maxd) { rh = (int)((long long)rh * maxd / rw); rw = maxd; }
    if (rh > maxd) { rw = (int)((long long)rw * maxd / rh); rh = maxd; }
    if (rw < 1) rw = 1;
    if (rh < 1) rh = 1;
    g->rw = rw; g->rh = rh;

    GLint max_s = 0; glGetIntegerv(GL_MAX_SAMPLES, &max_s);
    int samples = max_s >= 4 ? 4 : (max_s >= 2 ? 2 : 0);

    glGenFramebuffers(1, &g->res_fbo);
    glGenTextures(1, &g->res_tex);
    glBindTexture(GL_TEXTURE_2D, g->res_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, rw, rh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, g->res_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g->res_tex, 0);

    g->msaa_samples = 0;
    if (samples >= 2) {
        while (glGetError() != GL_NO_ERROR) {}
        glGenFramebuffers(1, &g->msaa_fbo);
        glGenRenderbuffers(1, &g->msaa_col_rb);
        glGenRenderbuffers(1, &g->msaa_dep_rb);
        glBindFramebuffer(GL_FRAMEBUFFER, g->msaa_fbo);
        glBindRenderbuffer(GL_RENDERBUFFER, g->msaa_col_rb);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, rw, rh);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g->msaa_col_rb);
        glBindRenderbuffer(GL_RENDERBUFFER, g->msaa_dep_rb);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, rw, rh);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g->msaa_dep_rb);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && glGetError() == GL_NO_ERROR) {
            g->msaa_samples = samples;
        } else {
            glDeleteFramebuffers(1, &g->msaa_fbo);
            glDeleteRenderbuffers(1, &g->msaa_col_rb);
            glDeleteRenderbuffers(1, &g->msaa_dep_rb);
            g->msaa_fbo = g->msaa_col_rb = g->msaa_dep_rb = 0;
        }
    }
    if (g->msaa_samples == 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, g->res_fbo);
        glGenRenderbuffers(1, &g->res_dep_rb);
        glBindRenderbuffer(GL_RENDERBUFFER, g->res_dep_rb);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, rw, rh);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g->res_dep_rb);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
}

UniGL *uni_gl_create(const UniModel *m, int width, int height, char *err, size_t errlen) {
    if (!m || m->n_verts == 0 || m->n_indices == 0) { set_err(err, errlen, "empty model"); return NULL; }
    UniGL *g = calloc(1, sizeof(UniGL));
    if (!g) { set_err(err, errlen, "OOM UniGL"); return NULL; }
    g->w = width > 0 ? width : 1;
    g->h = height > 0 ? height : 1;
    g->bg_theme = 0;
    g->show_floor = 1;
    g->show_outline = 1;
    g->shadow_size = 2048;
    g->render_scale = 1.25f;
    g->sharpen = 0.55f;
    g->max_aniso = 1.0f;
    {
        while (glGetError() != GL_NO_ERROR) {}
        GLfloat ma = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &ma);
        if (glGetError() == GL_NO_ERROR && ma > 1.0f) g->max_aniso = ma > 16.0f ? 16.0f : ma;
    }

    g->n_verts = m->n_verts;
    g->n_tex = m->n_textures < UNI_MAX_TEX ? m->n_textures : UNI_MAX_TEX;
    g->dyn_vb = calloc((size_t)m->n_verts * 6, sizeof(float));
    if (!g->dyn_vb) { uni_gl_destroy(g); set_err(err, errlen, "OOM dyn_vb"); return NULL; }

    g->prog_bg      = make_prog(UNI_VS_BG, UNI_FS_BG, err, errlen);
    g->prog_shadow  = make_prog(UNI_VS_SHADOW, UNI_FS_SHADOW, err, errlen);
    g->prog_floor   = make_prog(UNI_VS_FLOOR, UNI_FS_FLOOR, err, errlen);
    g->prog_toon    = make_prog(UNI_VS_SURF, UNI_FS_TOON, err, errlen);
    g->prog_outline = make_prog(UNI_VS_OUTLINE, UNI_FS_OUTLINE, err, errlen);
    g->prog_resolve = make_prog(UNI_VS_BG, UNI_FS_RESOLVE, err, errlen);
    g->prog_drop    = make_prog(UNI_VS_DROP, UNI_FS_DROP, err, errlen);
    if (!g->prog_bg || !g->prog_shadow || !g->prog_floor || !g->prog_toon || !g->prog_outline || !g->prog_resolve || !g->prog_drop) {
        uni_gl_destroy(g); return NULL;
    }

    g->bg_top   = glGetUniformLocation(g->prog_bg, "u_bg_top");
    g->bg_bot   = glGetUniformLocation(g->prog_bg, "u_bg_bot");
    g->sh_lvp   = glGetUniformLocation(g->prog_shadow, "u_light_vp");
    g->sh_gskin = glGetUniformLocation(g->prog_shadow, "u_gpu_skin");
    g->fl_vp    = glGetUniformLocation(g->prog_floor, "u_vp");
    g->fl_y     = glGetUniformLocation(g->prog_floor, "u_floor_y");
    g->fl_col   = glGetUniformLocation(g->prog_floor, "u_floor_col");
    g->tn_vp    = glGetUniformLocation(g->prog_toon, "u_vp");
    g->tn_lvp   = glGetUniformLocation(g->prog_toon, "u_light_vp");
    g->tn_cam   = glGetUniformLocation(g->prog_toon, "u_cam_pos");
    g->tn_light = glGetUniformLocation(g->prog_toon, "u_light_dir");
    g->tn_base  = glGetUniformLocation(g->prog_toon, "u_base_color");
    g->tn_shade = glGetUniformLocation(g->prog_toon, "u_shade_color");
    g->tn_rim   = glGetUniformLocation(g->prog_toon, "u_rim_color");
    g->tn_emis  = glGetUniformLocation(g->prog_toon, "u_emission");
    g->tn_shd   = glGetUniformLocation(g->prog_toon, "u_shading");
    g->tn_flg   = glGetUniformLocation(g->prog_toon, "u_flags");
    g->tn_tex   = glGetUniformLocation(g->prog_toon, "t_base");
    g->tn_shtex = glGetUniformLocation(g->prog_toon, "t_shadow");
    g->tn_shon  = glGetUniformLocation(g->prog_toon, "u_shadow_on");
    g->tn_wet   = glGetUniformLocation(g->prog_toon, "t_wet");
    g->tn_liq   = glGetUniformLocation(g->prog_toon, "u_liquid_col");
    g->tn_wcfg  = glGetUniformLocation(g->prog_toon, "u_wet_cfg");
    g->tn_bnds  = glGetUniformLocation(g->prog_toon, "u_body_bounds");
    g->tn_stcfg = glGetUniformLocation(g->prog_toon, "u_stock_cfg");
    g->tn_stcol = glGetUniformLocation(g->prog_toon, "u_stock_col");
    g->tn_gskin = glGetUniformLocation(g->prog_toon, "u_gpu_skin");
    {
        GLuint bi = glGetUniformBlockIndex(g->prog_toon, "FluidDrops");
        if (bi != GL_INVALID_INDEX) glUniformBlockBinding(g->prog_toon, bi, 0);
        GLuint b1 = glGetUniformBlockIndex(g->prog_shadow,  "BoneSkin");
        GLuint b2 = glGetUniformBlockIndex(g->prog_toon,    "BoneSkin");
        GLuint b3 = glGetUniformBlockIndex(g->prog_outline, "BoneSkin");
        if (b1 != GL_INVALID_INDEX) glUniformBlockBinding(g->prog_shadow,  b1, 1);
        if (b2 != GL_INVALID_INDEX) glUniformBlockBinding(g->prog_toon,    b2, 1);
        if (b3 != GL_INVALID_INDEX) glUniformBlockBinding(g->prog_outline, b3, 1);
    }
    g->dr_vp    = glGetUniformLocation(g->prog_drop, "u_vp");
    g->dr_liq   = glGetUniformLocation(g->prog_drop, "u_liquid_col");
    g->ol_vp    = glGetUniformLocation(g->prog_outline, "u_vp");
    g->ol_cam   = glGetUniformLocation(g->prog_outline, "u_cam_pos");
    g->ol_w     = glGetUniformLocation(g->prog_outline, "u_outline_w");
    g->ol_col   = glGetUniformLocation(g->prog_outline, "u_outline_col");
    g->ol_flg   = glGetUniformLocation(g->prog_outline, "u_flags");
    g->ol_shd   = glGetUniformLocation(g->prog_outline, "u_shading");
    g->ol_tex   = glGetUniformLocation(g->prog_outline, "t_base");
    g->ol_gskin = glGetUniformLocation(g->prog_outline, "u_gpu_skin");
    g->rs_tex   = glGetUniformLocation(g->prog_resolve, "t_color");
    g->rs_cfg   = glGetUniformLocation(g->prog_resolve, "u_res");
    g->rs_pfx   = glGetUniformLocation(g->prog_resolve, "u_post_fx");

    g->liquid_rgba[0] = 1.0f; g->liquid_rgba[1] = 1.0f; g->liquid_rgba[2] = 1.0f; g->liquid_rgba[3] = 0.07f;
    g->stock_rgb[0] = 0.09f; g->stock_rgb[1] = 0.09f; g->stock_rgb[2] = 0.11f;
    g->stock_denier = 0.55f; g->stock_style = 1; g->stock_l = 0.78f; g->stock_r = 0.78f;
    g->light_azim = 28.0f; g->light_elev = 32.0f; g->light_temp = 0.0f; g->bloom = 0.18f; g->dof = 0.0f;
    {
        float mh = fmaxf(m->bounds_max[1] - m->bounds_min[1], 0.5f);
        g->body_bounds[0] = m->bounds_min[1];
        g->body_bounds[1] = m->bounds_min[1] + mh * 0.55f;
        g->body_bounds[2] = m->bounds_max[1];
        g->body_bounds[3] = 0.0f;
        g->leg_x[0] = mh * 0.055f;
        g->leg_x[1] = mh * 0.062f;
    }

    glGenVertexArrays(1, &g->vao_mesh);
    glGenVertexArrays(1, &g->vao_empty);
    glGenBuffers(1, &g->vb_dyn);
    glGenBuffers(1, &g->vb_uv);
    glGenBuffers(1, &g->vb_rest);
    glGenBuffers(1, &g->vb_rnrm);
    glGenBuffers(1, &g->vb_joints);
    glGenBuffers(1, &g->vb_weights);
    glGenBuffers(1, &g->ib);
    glGenBuffers(1, &g->ubo_fluid);
    glGenBuffers(1, &g->ubo_bones);
    {
        float zbuf[776];
        memset(zbuf, 0, sizeof zbuf);
        glBindBuffer(GL_UNIFORM_BUFFER, g->ubo_fluid);
        glBufferData(GL_UNIFORM_BUFFER, (GLsizeiptr)sizeof(zbuf), zbuf, GL_DYNAMIC_DRAW);
        float *bzero = (float *)calloc((size_t)UNI_GPU_MAX_BONES * 12, sizeof(float));
        if (bzero) {
            for (int b = 0; b < UNI_GPU_MAX_BONES; b++) {
                bzero[b * 4 + 0] = 1.0f;
                bzero[(UNI_GPU_MAX_BONES + b) * 4 + 1] = 1.0f;
                bzero[(UNI_GPU_MAX_BONES * 2 + b) * 4 + 2] = 1.0f;
            }
            glBindBuffer(GL_UNIFORM_BUFFER, g->ubo_bones);
            glBufferData(GL_UNIFORM_BUFFER, (GLsizeiptr)((size_t)UNI_GPU_MAX_BONES * 12 * sizeof(float)), bzero, GL_DYNAMIC_DRAW);
            free(bzero);
        }
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
    }

    glBindVertexArray(g->vao_mesh);
    glBindBuffer(GL_ARRAY_BUFFER, g->vb_dyn);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)m->n_verts * 6 * sizeof(float)), NULL, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, (const void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 24, (const void *)12);

    glBindBuffer(GL_ARRAY_BUFFER, g->vb_uv);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)m->n_verts * 2 * sizeof(float)), m->uv, GL_STATIC_DRAW);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8, (const void *)0);

    glBindBuffer(GL_ARRAY_BUFFER, g->vb_rest);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)m->n_verts * 3 * sizeof(float)), m->rest_pos, GL_STATIC_DRAW);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, 12, (const void *)0);

    glBindBuffer(GL_ARRAY_BUFFER, g->vb_rnrm);
    if (m->rest_nrm) {
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)m->n_verts * 3 * sizeof(float)), m->rest_nrm, GL_STATIC_DRAW);
    } else {
        float *zn = (float *)calloc((size_t)m->n_verts * 3, sizeof(float));
        if (zn) { for (uint32_t i = 0; i < m->n_verts; i++) zn[i * 3 + 2] = 1.0f; }
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)m->n_verts * 3 * sizeof(float)), zn, GL_STATIC_DRAW);
        free(zn);
    }
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, 12, (const void *)0);

    glBindBuffer(GL_ARRAY_BUFFER, g->vb_joints);
    if (m->joints) {
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)m->n_verts * 4 * sizeof(uint16_t)), m->joints, GL_STATIC_DRAW);
    } else {
        uint16_t *zj = (uint16_t *)calloc((size_t)m->n_verts * 4, sizeof(uint16_t));
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)m->n_verts * 4 * sizeof(uint16_t)), zj, GL_STATIC_DRAW);
        free(zj);
    }
    glEnableVertexAttribArray(5);
    glVertexAttribIPointer(5, 4, GL_UNSIGNED_SHORT, 8, (const void *)0);

    glBindBuffer(GL_ARRAY_BUFFER, g->vb_weights);
    if (m->weights) {
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)m->n_verts * 4 * sizeof(float)), m->weights, GL_STATIC_DRAW);
    } else {
        float *zw = (float *)calloc((size_t)m->n_verts * 4, sizeof(float));
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)m->n_verts * 4 * sizeof(float)), zw, GL_STATIC_DRAW);
        free(zw);
    }
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, 16, (const void *)0);
    g->gpu_skin_ok = (m->n_bones > 0 && m->n_bones <= UNI_GPU_MAX_BONES && m->joints && m->weights && g->ubo_bones) ? 1 : 0;

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ib);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)m->n_indices * sizeof(uint32_t)), m->indices, GL_STATIC_DRAW);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    static const uint8_t WHT[4] = {255, 255, 255, 255};
    glGenTextures(1, &g->tex_white);
    glBindTexture(GL_TEXTURE_2D, g->tex_white);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, WHT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    rebuild_fbos(g);

    for (uint32_t i = 0; i < g->n_tex; i++) {
        if (m->textures[i].rgba && m->textures[i].width > 0 && m->textures[i].height > 0) {
            uni_gl_set_texture_rgba(g, (int)i, (int)m->textures[i].width, (int)m->textures[i].height,
                                    m->textures[i].is_srgb, m->textures[i].rgba);
        }
    }
    return g;
}

void uni_gl_destroy(UniGL *g) {
    if (!g) return;
    destroy_fbos(g);
    if (g->prog_bg) glDeleteProgram(g->prog_bg);
    if (g->prog_shadow) glDeleteProgram(g->prog_shadow);
    if (g->prog_floor) glDeleteProgram(g->prog_floor);
    if (g->prog_toon) glDeleteProgram(g->prog_toon);
    if (g->prog_outline) glDeleteProgram(g->prog_outline);
    if (g->prog_resolve) glDeleteProgram(g->prog_resolve);
    if (g->prog_drop) glDeleteProgram(g->prog_drop);
    if (g->vao_mesh) glDeleteVertexArrays(1, &g->vao_mesh);
    if (g->vao_empty) glDeleteVertexArrays(1, &g->vao_empty);
    if (g->vao_air) glDeleteVertexArrays(1, &g->vao_air);
    if (g->vb_dyn) glDeleteBuffers(1, &g->vb_dyn);
    if (g->vb_uv) glDeleteBuffers(1, &g->vb_uv);
    if (g->vb_rest) glDeleteBuffers(1, &g->vb_rest);
    if (g->vb_rnrm) glDeleteBuffers(1, &g->vb_rnrm);
    if (g->vb_joints) glDeleteBuffers(1, &g->vb_joints);
    if (g->vb_weights) glDeleteBuffers(1, &g->vb_weights);
    if (g->vb_air) glDeleteBuffers(1, &g->vb_air);
    if (g->ib) glDeleteBuffers(1, &g->ib);
    if (g->ubo_fluid) glDeleteBuffers(1, &g->ubo_fluid);
    if (g->ubo_bones) glDeleteBuffers(1, &g->ubo_bones);
    for (uint32_t i = 0; i < UNI_MAX_TEX; i++) if (g->tex[i]) glDeleteTextures(1, &g->tex[i]);
    if (g->tex_white) glDeleteTextures(1, &g->tex_white);
    if (g->tex_wet) glDeleteTextures(1, &g->tex_wet);
    free(g->dyn_vb);
    free(g);
}

void uni_gl_resize(UniGL *g, int width, int height) {
    if (!g) return;
    int nw = width > 0 ? width : 1, nh = height > 0 ? height : 1;
    if (g->w == nw && g->h == nh) return;
    g->w = nw; g->h = nh;
    rebuild_fbos(g);
}

void uni_gl_set_quality(UniGL *g, float render_scale, float sharpen, int shadow_size) {
    if (!g) return;
    g->sharpen = um_clampf(sharpen, 0.0f, 1.0f);
    float ns = um_clampf(render_scale, 0.75f, 1.5f);
    int nsh = shadow_size >= 512 ? shadow_size : 2048;
    if (fabsf(ns - g->render_scale) > 0.02f || nsh != g->shadow_size) {
        g->render_scale = ns;
        g->shadow_size = nsh;
        rebuild_fbos(g);
    }
}

void uni_gl_set_texture_rgba(UniGL *g, int ti, int w, int h, int is_srgb, const uint8_t *rgba) {
    if (!g || ti < 0 || ti >= UNI_MAX_TEX || w <= 0 || h <= 0 || !rgba) return;
    if (!g->tex[ti]) glGenTextures(1, &g->tex[ti]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g->tex[ti]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    while (glGetError() != GL_NO_ERROR) {}
    glTexImage2D(GL_TEXTURE_2D, 0, is_srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    if (glGetError() != GL_NO_ERROR) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        while (glGetError() != GL_NO_ERROR) {}
    }
    glGenerateMipmap(GL_TEXTURE_2D);
    int mip = (glGetError() == GL_NO_ERROR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    if (mip && g->max_aniso > 1.0f) {
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, g->max_aniso);
        while (glGetError() != GL_NO_ERROR) {}
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

void uni_gl_set_background(UniGL *g, int theme_id, int show_floor, int show_outline) {
    if (!g) return;
    g->bg_theme = theme_id;
    g->show_floor = show_floor ? 1 : 0;
    g->show_outline = show_outline ? 1 : 0;
}

static void draw_prim_toon(const UniGL *g, const UniModel *m, const UniPrim *pr) {
    const UniMaterial *mt = &m->materials[pr->material];
    if (mt->double_sided) glDisable(GL_CULL_FACE);
    else { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); }

    int ti = mt->base_tex;
    int has_tex = (ti >= 0 && ti < UNI_MAX_TEX && g->tex[ti] != 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, has_tex ? g->tex[ti] : g->tex_white);
    glUniform1i(g->tn_tex, 0);
    glUniform4fv(g->tn_base, 1, mt->base_color);
    glUniform4fv(g->tn_shade, 1, mt->shade_color);
    glUniform4f(g->tn_rim, mt->rim_color[0], mt->rim_color[1], mt->rim_color[2], mt->rim_strength);
    glUniform4f(g->tn_emis, mt->emission[0], mt->emission[1], mt->emission[2], mt->rim_power > 0.5f ? mt->rim_power : 3.0f);
    glUniform4f(g->tn_shd, mt->shading_shift, mt->shading_toony, mt->alpha_cutoff, (float)mt->alpha_mode);
    glUniform4f(g->tn_flg, mt->is_face ? 2.0f : (mt->is_skin ? 1.0f : 0.0f), (float)mt->is_hair, (float)mt->is_eye, (float)has_tex);
    glDrawElements(GL_TRIANGLES, (GLsizei)pr->index_count, GL_UNSIGNED_INT,
                   (const void *)((uintptr_t)pr->index_start * sizeof(uint32_t)));
}

static void make_ortho(float m[16], float r, float zn, float zf) {
    memset(m, 0, 64);
    m[0] = 1.0f / r; m[5] = 1.0f / r;
    m[10] = -2.0f / (zf - zn);
    m[14] = -(zf + zn) / (zf - zn);
    m[15] = 1.0f;
}

void uni_gl_render(UniGL *g, const UniModel *m, const UniAnimState *st, const UniCamera *cam) {
    if (!g || !m || !st || !cam) return;

    int gpu_skin_mode = 0;
    if (g->gpu_skin_ok && m->n_bones > 0 && m->n_bones <= UNI_GPU_MAX_BONES && st->bone_skin) {
        /* Pack column-major mat4 bone_skin into 3x vec4 row-major mat3x4 (<= 12 KB UBO!) */
        float bone_ubo[UNI_GPU_MAX_BONES * 12];
        uint32_t nb = m->n_bones;
        for (uint32_t b = 0; b < nb; b++) {
            const float *d = st->bone_skin + 16 * (size_t)b;
            float *r0 = bone_ubo + b * 4;
            float *r1 = bone_ubo + (UNI_GPU_MAX_BONES + b) * 4;
            float *r2 = bone_ubo + (UNI_GPU_MAX_BONES * 2 + b) * 4;
            r0[0] = d[0]; r0[1] = d[4]; r0[2] = d[8];  r0[3] = d[12];
            r1[0] = d[1]; r1[1] = d[5]; r1[2] = d[9];  r1[3] = d[13];
            r2[0] = d[2]; r2[1] = d[6]; r2[2] = d[10]; r2[3] = d[14];
        }
        glBindBuffer(GL_UNIFORM_BUFFER, g->ubo_bones);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr)(nb * 4 * sizeof(float)), bone_ubo);
        glBufferSubData(GL_UNIFORM_BUFFER, (GLintptr)(UNI_GPU_MAX_BONES * 4 * sizeof(float)),
                        (GLsizeiptr)(nb * 4 * sizeof(float)), bone_ubo + UNI_GPU_MAX_BONES * 4);
        glBufferSubData(GL_UNIFORM_BUFFER, (GLintptr)(UNI_GPU_MAX_BONES * 8 * sizeof(float)),
                        (GLsizeiptr)(nb * 4 * sizeof(float)), bone_ubo + UNI_GPU_MAX_BONES * 8);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
        glBindBufferBase(GL_UNIFORM_BUFFER, 1, g->ubo_bones);

        if (st->any_morph && st->morphed_pos) {
            gpu_skin_mode = 2; /* GPU skins morphed_pos + rest_nrm */
            for (uint32_t v = 0; v < g->n_verts; v++) {
                float *o = g->dyn_vb + 6 * (size_t)v;
                memcpy(o, st->morphed_pos + 3 * (size_t)v, 12);
            }
            glBindBuffer(GL_ARRAY_BUFFER, g->vb_dyn);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)g->n_verts * 6 * sizeof(float)), NULL, GL_STREAM_DRAW);
            glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)((size_t)g->n_verts * 6 * sizeof(float)), g->dyn_vb);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
        } else {
            gpu_skin_mode = 1; /* Pure GPU hardware skinning: ZERO per-frame VBO upload! */
        }
    } else {
        for (uint32_t v = 0; v < g->n_verts; v++) {
            float *o = g->dyn_vb + 6*(size_t)v;
            memcpy(o,     st->skinned_pos + 3*(size_t)v, 12);
            memcpy(o + 3, st->skinned_nrm + 3*(size_t)v, 12);
        }
        glBindBuffer(GL_ARRAY_BUFFER, g->vb_dyn);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)g->n_verts * 6 * sizeof(float)), NULL, GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)((size_t)g->n_verts * 6 * sizeof(float)), g->dyn_vb);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    float aspect = (g->w > 0 && g->h > 0) ? (float)g->w / (float)g->h : 1.0f;
    float eye[3], view[16], vp[16];
    uni_cam_compute_vp(cam, aspect, eye, view, vp);

    float right[3] = {view[0], view[4], view[8]};
    float cam_up[3] = {view[1], view[5], view[9]};
    float cam_fwd[3] = {view[2], view[6], view[10]};
    float light[3];
    if (g->custom_light) {
        float az = g->light_azim * (float)M_PI / 180.0f;
        float el = g->light_elev * (float)M_PI / 180.0f;
        float cel = cosf(el);
        light[0] = sinf(az) * cel;
        light[1] = sinf(el);
        light[2] = cosf(az) * cel;
    } else {
        light[0] = right[0]*0.38f + cam_up[0]*0.48f + cam_fwd[0]*0.79f;
        light[1] = right[1]*0.38f + cam_up[1]*0.48f + cam_fwd[1]*0.79f;
        light[2] = right[2]*0.38f + cam_up[2]*0.48f + cam_fwd[2]*0.79f;
    }
    um_v3_norm(light);

    /* Orthographic Light View-Projection for 2K self-shadow map */
    float lcenter[3] = {0.0f, 0.85f, 0.0f};
    float leye[3] = {lcenter[0] + light[0]*3.0f, lcenter[1] + light[1]*3.0f, lcenter[2] + light[2]*3.0f};
    float lup[3] = {0.0f, 1.0f, 0.0f};
    if (fabsf(light[1]) > 0.95f) { lup[1] = 0.0f; lup[2] = 1.0f; }
    float lview[16], lproj[16], lvp[16];
    um_m4_lookat(lview, leye, lcenter, lup);
    make_ortho(lproj, 1.25f, 0.5f, 6.0f);
    um_m4_mul(lvp, lproj, lview);

    /* Pass 0: 2K Shadow Depth Map */
    if (g->shadow_fbo && g->shadow_tex) {
        glBindFramebuffer(GL_FRAMEBUFFER, g->shadow_fbo);
        glViewport(0, 0, g->shadow_size, g->shadow_size);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
        glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
        glClearDepthf(1.0f); glClear(GL_DEPTH_BUFFER_BIT);
        glUseProgram(g->prog_shadow);
        glUniformMatrix4fv(g->sh_lvp, 1, GL_FALSE, lvp);
        if (g->sh_gskin >= 0) glUniform1i(g->sh_gskin, gpu_skin_mode);
        glBindVertexArray(g->vao_mesh);
        for (uint32_t i = 0; i < m->n_prims; i++) {
            const UniPrim *pr = &m->prims[i];
            if (pr->index_count == 0 || m->materials[pr->material].alpha_mode == UNI_ALPHA_BLEND) continue;
            if (pr->material < UNI_MAX_MAT && g->mat_hidden[pr->material]) continue;
            glDrawElements(GL_TRIANGLES, (GLsizei)pr->index_count, GL_UNSIGNED_INT,
                           (const void *)((uintptr_t)pr->index_start * sizeof(uint32_t)));
        }
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }

    /* Pass 1: Supersampled Offscreen Main Render (MSAA if supported) */
    int rw = g->rw > 0 ? g->rw : g->w, rh = g->rh > 0 ? g->rh : g->h;
    glBindFramebuffer(GL_FRAMEBUFFER, g->msaa_samples >= 2 ? g->msaa_fbo : g->res_fbo);
    glViewport(0, 0, rw, rh);
    glClearColor(0.0f, 0.0f, 0.0f, g->bg_theme == 3 ? 0.0f : 1.0f);
    glClearDepthf(1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glFrontFace(GL_CCW);

    if (g->bg_theme != 3) {
        /* Exact Robin studio backdrop colors (linear space, sRGB encoded in CAS resolve pass) */
        static const float TOP[3][4] = {
            {0.036f, 0.053f, 0.106f, 1.0f}, /* 0: Robin Studio Slate */
            {0.890f, 0.905f, 0.940f, 1.0f}, /* 1: Studio Light */
            {0.088f, 0.044f, 0.128f, 1.0f}  /* 2: Sakura Night */
        };
        static const float BOT[3][4] = {
            {0.026f, 0.039f, 0.080f, 1.0f},
            {0.760f, 0.790f, 0.855f, 1.0f},
            {0.055f, 0.028f, 0.085f, 1.0f}
        };
        int ti = (g->bg_theme >= 0 && g->bg_theme < 3) ? g->bg_theme : 0;
        glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
        glUseProgram(g->prog_bg);
        glUniform4fv(g->bg_top, 1, TOP[ti]);
        glUniform4fv(g->bg_bot, 1, BOT[ti]);
        glBindVertexArray(g->vao_empty);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);

    if (g->show_floor) {
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE);
        glUseProgram(g->prog_floor);
        glUniformMatrix4fv(g->fl_vp, 1, GL_FALSE, vp);
        glUniform1f(g->fl_y, 0.001f);
        float fc[4] = {0.14f, 0.48f, 0.92f, g->bg_theme == 1 ? 0.48f : 0.85f};
        glUniform4fv(g->fl_col, 1, fc);
        glBindVertexArray(g->vao_empty);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    }

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g->shadow_tex ? g->shadow_tex : g->tex_white);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, g->tex_wet ? g->tex_wet : g->tex_white);

    glUseProgram(g->prog_toon);
    if (g->ubo_fluid) glBindBufferBase(GL_UNIFORM_BUFFER, 0, g->ubo_fluid);
    glUniformMatrix4fv(g->tn_vp, 1, GL_FALSE, vp);
    glUniformMatrix4fv(g->tn_lvp, 1, GL_FALSE, lvp);
    glUniform3fv(g->tn_cam, 1, eye);
    glUniform3fv(g->tn_light, 1, light);
    glUniform1i(g->tn_shtex, 1);
    glUniform1f(g->tn_shon, g->shadow_tex ? 1.0f : 0.0f);
    if (g->tn_wet >= 0) glUniform1i(g->tn_wet, 2);
    if (g->tn_liq >= 0) glUniform4fv(g->tn_liq, 1, g->liquid_rgba);
    if (g->tn_wcfg >= 0) glUniform4f(g->tn_wcfg, g->wet_active ? 1.0f : 0.0f, g->leg_x[0], g->leg_x[1], g->leg_z[1]);
    if (g->tn_bnds >= 0) glUniform4fv(g->tn_bnds, 1, g->body_bounds);
    if (g->tn_stcfg >= 0) glUniform4f(g->tn_stcfg, g->stock_enabled ? 1.0f : 0.0f, g->stock_denier, g->stock_l, g->stock_r);
    if (g->tn_stcol >= 0) glUniform4f(g->tn_stcol, g->stock_rgb[0], g->stock_rgb[1], g->stock_rgb[2], (float)g->stock_style);
    if (g->tn_gskin >= 0) glUniform1i(g->tn_gskin, gpu_skin_mode);
    glBindVertexArray(g->vao_mesh);
    for (uint32_t i = 0; i < m->n_prims; i++) {
        const UniPrim *pr = &m->prims[i];
        if (pr->index_count == 0 || m->materials[pr->material].alpha_mode == UNI_ALPHA_BLEND) continue;
        if (pr->material < UNI_MAX_MAT && g->mat_hidden[pr->material]) continue;
        draw_prim_toon(g, m, pr);
    }

    if (g->show_outline) {
        glEnable(GL_CULL_FACE); glCullFace(GL_FRONT);
        glUseProgram(g->prog_outline);
        glUniformMatrix4fv(g->ol_vp, 1, GL_FALSE, vp);
        glUniform3fv(g->ol_cam, 1, eye);
        if (g->ol_gskin >= 0) glUniform1i(g->ol_gskin, gpu_skin_mode);
        for (uint32_t i = 0; i < m->n_prims; i++) {
            const UniPrim *pr = &m->prims[i];
            const UniMaterial *mt = &m->materials[pr->material];
            if (pr->index_count == 0 || mt->outline_width <= 0.0001f || mt->alpha_mode == UNI_ALPHA_BLEND) continue;
            if (pr->material < UNI_MAX_MAT && g->mat_hidden[pr->material]) continue;
            int ti = mt->base_tex;
            int has_tex = (ti >= 0 && ti < UNI_MAX_TEX && g->tex[ti] != 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, has_tex ? g->tex[ti] : g->tex_white);
            glUniform1i(g->ol_tex, 0);
            glUniform1f(g->ol_w, mt->outline_width);
            glUniform4f(g->ol_col, mt->outline_color[0], mt->outline_color[1], mt->outline_color[2], 1.0f);
            glUniform4f(g->ol_flg, mt->is_face ? 2.0f : (mt->is_skin ? 1.0f : 0.0f), (float)mt->is_hair, (float)mt->is_eye, (float)has_tex);
            glUniform4f(g->ol_shd, mt->shading_shift, mt->shading_toony, mt->alpha_cutoff, (float)mt->alpha_mode);
            glDrawElements(GL_TRIANGLES, (GLsizei)pr->index_count, GL_UNSIGNED_INT,
                           (const void *)((uintptr_t)pr->index_start * sizeof(uint32_t)));
        }
    }

    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glUseProgram(g->prog_toon);
    glUniformMatrix4fv(g->tn_vp, 1, GL_FALSE, vp);
    glUniformMatrix4fv(g->tn_lvp, 1, GL_FALSE, lvp);
    glUniform3fv(g->tn_cam, 1, eye);
    glUniform3fv(g->tn_light, 1, light);
    glUniform1i(g->tn_shtex, 1);
    glUniform1f(g->tn_shon, g->shadow_tex ? 1.0f : 0.0f);
    if (g->tn_wet >= 0) glUniform1i(g->tn_wet, 2);
    if (g->tn_liq >= 0) glUniform4fv(g->tn_liq, 1, g->liquid_rgba);
    if (g->tn_wcfg >= 0) glUniform4f(g->tn_wcfg, g->wet_active ? 1.0f : 0.0f, g->leg_x[0], g->leg_x[1], g->leg_z[1]);
    if (g->tn_bnds >= 0) glUniform4fv(g->tn_bnds, 1, g->body_bounds);
    if (g->tn_stcfg >= 0) glUniform4f(g->tn_stcfg, g->stock_enabled ? 1.0f : 0.0f, g->stock_denier, g->stock_l, g->stock_r);
    if (g->tn_stcol >= 0) glUniform4f(g->tn_stcol, g->stock_rgb[0], g->stock_rgb[1], g->stock_rgb[2], (float)g->stock_style);
    if (g->tn_gskin >= 0) glUniform1i(g->tn_gskin, gpu_skin_mode);
    for (uint32_t i = 0; i < m->n_prims; i++) {
        const UniPrim *pr = &m->prims[i];
        const UniMaterial *mt = &m->materials[pr->material];
        if (pr->index_count == 0 || mt->alpha_mode != UNI_ALPHA_BLEND || mt->base_color[3] <= 0.001f) continue;
        if (pr->material < UNI_MAX_MAT && g->mat_hidden[pr->material]) continue;
        draw_prim_toon(g, m, pr);
    }

    /* 3D Airborne Splash Crown & Falling Drip Teardrops */
    if (g->air_count > 0 && g->prog_drop) {
        if (!g->vao_air) {
            glGenVertexArrays(1, &g->vao_air);
            glGenBuffers(1, &g->vb_air);
            glBindVertexArray(g->vao_air);
            glBindBuffer(GL_ARRAY_BUFFER, g->vb_air);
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
        float cf[3] = { -cam_fwd[0], -cam_fwd[1], -cam_fwd[2] };
        int n = g->air_count > 96 ? 96 : g->air_count;
        int out_v = 0;
        for (int i = 0; i < n; i++) {
            const float *p = g->air_pts + i * 8;
            float px = p[0], py = p[1], pz = p[2];
            float vx = p[3], vy = p[4], vz = p[5];
            float rad = p[6] * 1.45f;
            float alpha = p[7];
            float spd = sqrtf(vx * vx + vy * vy + vz * vz);
            float upx = cam_up[0], upy = cam_up[1], upz = cam_up[2];
            if (spd > 0.08f) {
                float tx = -vx / spd, ty = -vy / spd, tz = -vz / spd;
                float dtf = tx * cf[0] + ty * cf[1] + tz * cf[2];
                tx -= cf[0] * dtf; ty -= cf[1] * dtf; tz -= cf[2] * dtf;
                float tl = sqrtf(tx * tx + ty * ty + tz * tz);
                if (tl > 0.05f) { upx = tx / tl; upy = ty / tl; upz = tz / tl; }
            }
            float rtx = upy * cf[2] - upz * cf[1];
            float rty = upz * cf[0] - upx * cf[2];
            float rtz = upx * cf[1] - upy * cf[0];
            float rl = sqrtf(rtx * rtx + rty * rty + rtz * rtz);
            if (rl > 1e-5f) { rtx /= rl; rty /= rl; rtz /= rl; }
            else { rtx = right[0]; rty = right[1]; rtz = right[2]; }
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
        glUseProgram(g->prog_drop);
        if (g->dr_vp >= 0) glUniformMatrix4fv(g->dr_vp, 1, GL_FALSE, vp);
        if (g->dr_liq >= 0) glUniform4fv(g->dr_liq, 1, g->liquid_rgba);
        glBindVertexArray(g->vao_air);
        glBindBuffer(GL_ARRAY_BUFFER, g->vb_air);
        glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(out_v * 6 * sizeof(float)), vbuf);
        glDrawArrays(GL_TRIANGLES, 0, out_v);
    }
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, 0);

    /* Pass 2: MSAA Blit + SSAA Downscale + CAS Crisp Sharpen + Anime Bloom + Studio DOF + sRGB OETF */
    if (g->msaa_samples >= 2) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g->msaa_fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g->res_fbo);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glBlitFramebuffer(0, 0, rw, rh, 0, 0, rw, rh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, g->w, g->h);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g->res_tex);
    glUseProgram(g->prog_resolve);
    glUniform1i(g->rs_tex, 0);
    float eff_scale = g->w > 0 ? ((float)rw / (float)g->w) : 1.0f;
    glUniform4f(g->rs_cfg, g->sharpen, eff_scale, g->bg_theme == 3 ? 1.0f : 0.0f, 0.0f);
    if (g->rs_pfx >= 0) {
        float vig = g->bg_theme == 3 ? 0.0f : (0.10f + 0.16f * g->dof);
        glUniform4f(g->rs_pfx, g->bloom, g->dof, g->light_temp, vig);
    }
    glBindVertexArray(g->vao_empty);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
}

void uni_gl_set_mat_visible(UniGL *g, int mat_idx, int visible) {
    if (!g || mat_idx < 0 || mat_idx >= UNI_MAX_MAT) return;
    g->mat_hidden[mat_idx] = visible ? 0 : 1;
}

int uni_gl_mat_visible(const UniGL *g, int mat_idx) {
    if (!g || mat_idx < 0 || mat_idx >= UNI_MAX_MAT) return 1;
    return g->mat_hidden[mat_idx] ? 0 : 1;
}

void uni_gl_set_liquid_wet_tex(UniGL *g, int w, int h, const uint8_t *rgba, int active) {
    if (!g) return;
    g->wet_active = active ? 1 : 0;
    if (!rgba || w <= 0 || h <= 0) return;
    if (!g->tex_wet) glGenTextures(1, &g->tex_wet);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, g->tex_wet);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void uni_gl_set_liquid_params(UniGL *g, float r, float g_col, float b, float opacity) {
    if (!g) return;
    g->liquid_rgba[0] = um_clampf(r, 0.0f, 1.0f);
    g->liquid_rgba[1] = um_clampf(g_col, 0.0f, 1.0f);
    g->liquid_rgba[2] = um_clampf(b, 0.0f, 1.0f);
    g->liquid_rgba[3] = um_clampf(opacity, 0.0f, 1.0f);
}

void uni_gl_set_liquid_bounds(UniGL *g, float y_foot, float y_hip, float y_top, float leg_x_hi, float leg_x_lo) {
    if (!g) return;
    g->body_bounds[0] = y_foot;
    g->body_bounds[1] = y_hip;
    g->body_bounds[2] = y_top;
    g->body_bounds[3] = g->leg_z[0];
    g->leg_x[0] = leg_x_hi;
    g->leg_x[1] = leg_x_lo;
}

void uni_gl_set_leg_z(UniGL *g, float leg_z_hi, float leg_z_lo) {
    if (!g) return;
    g->leg_z[0] = leg_z_hi;
    g->leg_z[1] = leg_z_lo;
    g->body_bounds[3] = leg_z_hi;
}

void uni_gl_set_liquid_particles(UniGL *g, int count, const float *pts_8f) {
    if (!g) return;
    if (!pts_8f || count <= 0) { g->air_count = 0; return; }
    if (count > 96) count = 96;
    memcpy(g->air_pts, pts_8f, (size_t)count * 8 * sizeof(float));
    g->air_count = count;
}

void uni_gl_set_fluid_ubo(UniGL *g, const float *ubo_776f) {
    if (!g || !g->ubo_fluid || !ubo_776f) return;
    glBindBuffer(GL_UNIFORM_BUFFER, g->ubo_fluid);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, (GLsizeiptr)(776 * sizeof(float)), ubo_776f);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void uni_gl_set_stocking(UniGL *g, int enabled, float r, float g_col, float b,
                         float denier, int style, float left_lvl, float right_lvl) {
    if (!g) return;
    g->stock_enabled = enabled ? 1 : 0;
    g->stock_rgb[0] = um_clampf(r, 0.0f, 1.0f);
    g->stock_rgb[1] = um_clampf(g_col, 0.0f, 1.0f);
    g->stock_rgb[2] = um_clampf(b, 0.0f, 1.0f);
    g->stock_denier = um_clampf(denier, 0.0f, 1.0f);
    int st_clean = style % 10;
    g->stock_style = st_clean < 0 ? 0 : (st_clean > 7 ? 7 : st_clean);
    g->stock_l = um_clampf(left_lvl, 0.0f, 1.0f);
    g->stock_r = um_clampf(right_lvl, 0.0f, 1.0f);
}

void uni_gl_set_studio_lighting(UniGL *g, float azim_deg, float elev_deg,
                                float temp, float bloom, float dof) {
    if (!g) return;
    g->light_azim = azim_deg;
    g->light_elev = um_clampf(elev_deg, -20.0f, 85.0f);
    g->light_temp = (temp > 1.5f) ? 2.0f : um_clampf(temp, -1.0f, 1.0f);
    g->bloom = um_clampf(bloom, 0.0f, 1.0f);
    g->dof = um_clampf(dof, 0.0f, 1.0f);
    g->custom_light = 1;
}
#else
UniGL *uni_gl_create(const UniModel *m, int width, int height, char *err, size_t errlen) {
    (void)m; (void)width; (void)height; set_err(err, errlen, "headless stub"); return NULL;
}
void uni_gl_destroy(UniGL *g) { free(g); }
void uni_gl_resize(UniGL *g, int w, int h) { (void)g; (void)w; (void)h; }
void uni_gl_set_texture_rgba(UniGL *g, int ti, int w, int h, int s, const uint8_t *p) { (void)g; (void)ti; (void)w; (void)h; (void)s; (void)p; }
void uni_gl_set_background(UniGL *g, int t, int f, int o) { (void)g; (void)t; (void)f; (void)o; }
void uni_gl_set_quality(UniGL *g, float rs, float sh, int ss) { (void)g; (void)rs; (void)sh; (void)ss; }
void uni_gl_set_mat_visible(UniGL *g, int mat_idx, int visible) { (void)g; (void)mat_idx; (void)visible; }
int  uni_gl_mat_visible(const UniGL *g, int mat_idx) { (void)g; (void)mat_idx; return 1; }
void uni_gl_set_liquid_wet_tex(UniGL *g, int w, int h, const uint8_t *rgba, int active) { (void)g; (void)w; (void)h; (void)rgba; (void)active; }
void uni_gl_set_liquid_params(UniGL *g, float r, float g_col, float b, float opacity) { (void)g; (void)r; (void)g_col; (void)b; (void)opacity; }
void uni_gl_set_liquid_bounds(UniGL *g, float yf, float yh, float yt, float lx0, float lx1) { (void)g; (void)yf; (void)yh; (void)yt; (void)lx0; (void)lx1; }
void uni_gl_set_leg_z(UniGL *g, float lz0, float lz1) { (void)g; (void)lz0; (void)lz1; }
void uni_gl_set_liquid_particles(UniGL *g, int count, const float *pts_8f) { (void)g; (void)count; (void)pts_8f; }
void uni_gl_set_fluid_ubo(UniGL *g, const float *ubo_776f) { (void)g; (void)ubo_776f; }
void uni_gl_set_stocking(UniGL *g, int en, float r, float gc, float b, float d, int st, float ll, float rl) {
    (void)g; (void)en; (void)r; (void)gc; (void)b; (void)d; (void)st; (void)ll; (void)rl;
}
void uni_gl_set_studio_lighting(UniGL *g, float az, float el, float t, float bl, float df) {
    (void)g; (void)az; (void)el; (void)t; (void)bl; (void)df;
}
void uni_gl_render(UniGL *g, const UniModel *m, const UniAnimState *st, const UniCamera *cam) { (void)g; (void)m; (void)st; (void)cam; }
#endif

void uni_cam_fit(UniCamera *c, const UniModel *m, float aspect) {
    if (!c || !m) return;
    memset(c, 0, sizeof *c);
    c->fov_deg = 34.0f;
    float h = m->bounds_max[1] - m->bounds_min[1];
    if (h < 0.2f) h = 1.65f;
    float w = fminf(m->bounds_max[0] - m->bounds_min[0], h * 1.15f);
    float asp = aspect > 0.1f ? aspect : 0.5625f;
    float th = tanf(c->fov_deg * 0.5f * (float)M_PI / 180.0f);
    float dy = (h * 0.56f) / th;
    float dx = (w * 0.65f) / (th * asp);
    c->dist_full = fmaxf(fmaxf(dy, dx) * 1.12f, 2.55f);
    c->dist_face = fmaxf(0.42f / (th * fminf(1.0f, asp)), 0.72f);
    c->center_y  = m->bounds_min[1] + h * 0.50f;
    c->face_y    = m->head_y > 0.1f ? m->head_y : (m->bounds_min[1] + h * 0.85f);
    c->yaw = 0.0f;
    c->pitch = 0.04f;
    c->zoom = 0.0f;
}

void uni_cam_step(UniCamera *c, float dt) {
    if (!c || dt <= 0.0f) return;
    if ((fabsf(c->sp_rem[0]) + fabsf(c->sp_rem[1]) + fabsf(c->sp_rem[2]) +
         fabsf(c->sp_vel[0]) + fabsf(c->sp_vel[1]) + fabsf(c->sp_vel[2])) <= 1e-5f) return;
    const float w = 22.0f;
    float fdt = dt > 0.05f ? 0.05f : (dt < 0.0005f ? 0.0005f : dt);
    float e = expf(-w * fdt);
    float applied[3] = { 0.0f, 0.0f, 0.0f };
    for (int i = 0; i < 3; i++) {
        float x = c->sp_rem[i], v = c->sp_vel[i];
        float b = v + w * x;
        float xn = (x + b * fdt) * e;
        float vn = (v - b * w * fdt) * e;
        if (fabsf(xn) < 1e-5f && fabsf(vn) < 1e-4f) { xn = 0.0f; vn = 0.0f; }
        applied[i] = x - xn;
        c->sp_rem[i] = xn;
        c->sp_vel[i] = vn;
    }
    if (applied[0] != 0.0f) c->yaw   = remainderf(c->yaw + applied[0], 2.0f * (float)M_PI);
    if (applied[1] != 0.0f) c->pitch = remainderf(c->pitch + applied[1], 2.0f * (float)M_PI);
    if (applied[2] != 0.0f) c->zoom  = um_clampf(c->zoom + applied[2], -2.2f, 4.0f);
}

void uni_cam_preset(UniCamera *c, int p) {
    if (!c) return;
    c->pan[0] = 0.0f; c->pan[1] = 0.0f;
    c->pan_world[0] = c->pan_world[1] = c->pan_world[2] = 0.0f;
    c->pan_world_active = 0;
    c->sp_rem[0] = c->sp_rem[1] = c->sp_rem[2] = 0.0f;
    c->sp_vel[0] = c->sp_vel[1] = c->sp_vel[2] = 0.0f;
    if (p == 0)      { c->yaw = 0.0f;         c->pitch = 0.04f;  c->zoom = 0.0f; }
    else if (p == 1) { c->yaw = 0.0f;         c->pitch = 0.02f;  c->zoom = 0.48f; }
    else if (p == 2) { c->yaw = 0.0f;         c->pitch = 0.00f;  c->zoom = 0.92f; }
    else if (p == 3) { c->yaw = (float)M_PI;  c->pitch = 0.05f;  c->zoom = 0.0f; }
    else if (p == 4) { c->yaw = 1.5707963f;   c->pitch = 0.02f;  c->zoom = 0.0f; }
    else if (p == 5) { c->yaw = 0.0f;         c->pitch = 1.15f;  c->zoom = 0.15f; }
    else if (p == 6) { c->yaw = 0.0f;         c->pitch = -0.82f; c->zoom = 0.20f; }
}
