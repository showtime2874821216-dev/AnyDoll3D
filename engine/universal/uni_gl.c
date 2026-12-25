/* uni_gl.c: OpenGL ES 3.0 / OpenGL 3.3 renderer for universal VRM / GLB / PMX / Demo models. */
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

#define UNI_MAX_TEX 256

struct UniGL {
    int w, h;
    int bg_theme;     /* 0=Cyber Dark, 1=Studio Light, 2=Sakura Night, 3=Transparent */
    int show_floor;
    int show_outline;
    uint32_t n_verts;
    uint32_t n_tex;
    float *dyn_vb;    /* n_verts * 6 floats (pos3 + nrm3) */

    GLuint vao_mesh, vao_empty;
    GLuint vb_dyn, vb_uv, ib;
    GLuint tex[UNI_MAX_TEX];
    GLuint tex_white;

    GLuint prog_bg, prog_floor, prog_toon, prog_outline;
    /* Uniform locations */
    GLint bg_top, bg_bot;
    GLint fl_vp, fl_y, fl_col;
    GLint tn_vp, tn_cam, tn_light, tn_base, tn_shade, tn_rim, tn_emis, tn_shd, tn_flg, tn_tex;
    GLint ol_vp, ol_cam, ol_w, ol_col, ol_flg, ol_shd, ol_tex;
};

static void set_err(char *err, size_t n, const char *msg) {
    if (err && n) snprintf(err, n, "%s", msg ? msg : "");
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

UniGL *uni_gl_create(const UniModel *m, int width, int height, char *err, size_t errlen) {
    if (!m || m->n_verts == 0 || m->n_indices == 0) { set_err(err, errlen, "empty model"); return NULL; }
    UniGL *g = calloc(1, sizeof(UniGL));
    if (!g) { set_err(err, errlen, "OOM UniGL"); return NULL; }
    g->w = width > 0 ? width : 1;
    g->h = height > 0 ? height : 1;
    g->bg_theme = 0;
    g->show_floor = 1;
    g->show_outline = 1;
    g->n_verts = m->n_verts;
    g->n_tex = m->n_textures < UNI_MAX_TEX ? m->n_textures : UNI_MAX_TEX;
    g->dyn_vb = calloc((size_t)m->n_verts * 6, sizeof(float));
    if (!g->dyn_vb) { uni_gl_destroy(g); set_err(err, errlen, "OOM dyn_vb"); return NULL; }

    g->prog_bg      = make_prog(UNI_VS_BG, UNI_FS_BG, err, errlen);
    g->prog_floor   = make_prog(UNI_VS_FLOOR, UNI_FS_FLOOR, err, errlen);
    g->prog_toon    = make_prog(UNI_VS_SURF, UNI_FS_TOON, err, errlen);
    g->prog_outline = make_prog(UNI_VS_OUTLINE, UNI_FS_OUTLINE, err, errlen);
    if (!g->prog_bg || !g->prog_floor || !g->prog_toon || !g->prog_outline) {
        uni_gl_destroy(g); return NULL;
    }

    g->bg_top   = glGetUniformLocation(g->prog_bg, "u_bg_top");
    g->bg_bot   = glGetUniformLocation(g->prog_bg, "u_bg_bot");
    g->fl_vp    = glGetUniformLocation(g->prog_floor, "u_vp");
    g->fl_y     = glGetUniformLocation(g->prog_floor, "u_floor_y");
    g->fl_col   = glGetUniformLocation(g->prog_floor, "u_floor_col");
    g->tn_vp    = glGetUniformLocation(g->prog_toon, "u_vp");
    g->tn_cam   = glGetUniformLocation(g->prog_toon, "u_cam_pos");
    g->tn_light = glGetUniformLocation(g->prog_toon, "u_light_dir");
    g->tn_base  = glGetUniformLocation(g->prog_toon, "u_base_color");
    g->tn_shade = glGetUniformLocation(g->prog_toon, "u_shade_color");
    g->tn_rim   = glGetUniformLocation(g->prog_toon, "u_rim_color");
    g->tn_emis  = glGetUniformLocation(g->prog_toon, "u_emission");
    g->tn_shd   = glGetUniformLocation(g->prog_toon, "u_shading");
    g->tn_flg   = glGetUniformLocation(g->prog_toon, "u_flags");
    g->tn_tex   = glGetUniformLocation(g->prog_toon, "t_base");
    g->ol_vp    = glGetUniformLocation(g->prog_outline, "u_vp");
    g->ol_cam   = glGetUniformLocation(g->prog_outline, "u_cam_pos");
    g->ol_w     = glGetUniformLocation(g->prog_outline, "u_outline_w");
    g->ol_col   = glGetUniformLocation(g->prog_outline, "u_outline_col");
    g->ol_flg   = glGetUniformLocation(g->prog_outline, "u_flags");
    g->ol_shd   = glGetUniformLocation(g->prog_outline, "u_shading");
    g->ol_tex   = glGetUniformLocation(g->prog_outline, "t_base");

    glGenVertexArrays(1, &g->vao_mesh);
    glGenVertexArrays(1, &g->vao_empty);
    glGenBuffers(1, &g->vb_dyn);
    glGenBuffers(1, &g->vb_uv);
    glGenBuffers(1, &g->ib);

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

    /* Upload any pre-decoded RGBA textures (e.g., procedural demo mascot face) */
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
    if (g->prog_bg) glDeleteProgram(g->prog_bg);
    if (g->prog_floor) glDeleteProgram(g->prog_floor);
    if (g->prog_toon) glDeleteProgram(g->prog_toon);
    if (g->prog_outline) glDeleteProgram(g->prog_outline);
    if (g->vao_mesh) glDeleteVertexArrays(1, &g->vao_mesh);
    if (g->vao_empty) glDeleteVertexArrays(1, &g->vao_empty);
    if (g->vb_dyn) glDeleteBuffers(1, &g->vb_dyn);
    if (g->vb_uv) glDeleteBuffers(1, &g->vb_uv);
    if (g->ib) glDeleteBuffers(1, &g->ib);
    for (uint32_t i = 0; i < UNI_MAX_TEX; i++) if (g->tex[i]) glDeleteTextures(1, &g->tex[i]);
    if (g->tex_white) glDeleteTextures(1, &g->tex_white);
    free(g->dyn_vb);
    free(g);
}

void uni_gl_resize(UniGL *g, int width, int height) {
    if (!g) return;
    g->w = width > 0 ? width : 1;
    g->h = height > 0 ? height : 1;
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
    glUniform4f(g->tn_flg, (float)mt->is_face, (float)mt->is_hair, (float)mt->is_eye, (float)has_tex);
    glDrawElements(GL_TRIANGLES, (GLsizei)pr->index_count, GL_UNSIGNED_INT,
                   (const void *)((uintptr_t)pr->index_start * sizeof(uint32_t)));
}

void uni_gl_render(UniGL *g, const UniModel *m, const UniAnimState *st, const UniCamera *cam) {
    if (!g || !m || !st || !cam) return;

    /* Interleave skinned pos + normal into dynamic VBO */
    for (uint32_t v = 0; v < g->n_verts; v++) {
        float *o = g->dyn_vb + 6*(size_t)v;
        memcpy(o,     st->skinned_pos + 3*(size_t)v, 12);
        memcpy(o + 3, st->skinned_nrm + 3*(size_t)v, 12);
    }
    glBindBuffer(GL_ARRAY_BUFFER, g->vb_dyn);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)g->n_verts * 6 * sizeof(float)), NULL, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)((size_t)g->n_verts * 6 * sizeof(float)), g->dyn_vb);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    /* Compute orbit camera view-projection matrix */
    float aspect = (g->w > 0 && g->h > 0) ? (float)g->w / (float)g->h : 1.0f;
    float z = um_clampf(cam->zoom, 0.0f, 1.0f);
    float dist = cam->dist_full * powf(fmaxf(cam->dist_face / fmaxf(cam->dist_full, 0.2f), 0.05f), z);
    float cy = cam->center_y + (cam->face_y - cam->center_y) * z;
    float target[3] = { cam->pan[0], cy + cam->pan[1], 0.0f };
    float cp = cosf(cam->pitch), sp = sinf(cam->pitch);
    float sy = sinf(cam->yaw), cyaw = cosf(cam->yaw);
    float eye[3] = {
        target[0] + dist * cp * sy,
        target[1] + dist * sp,
        target[2] + dist * cp * cyaw
    };
    float up[3] = {0.0f, 1.0f, 0.0f};
    float view[16], proj[16], vp[16];
    um_m4_lookat(view, eye, target, up);
    um_m4_perspective(proj, (cam->fov_deg > 10.0f ? cam->fov_deg : 34.0f) * (float)M_PI / 180.0f, aspect, 0.05f, 50.0f);
    um_m4_mul(vp, proj, view);

    /* Camera-relative key light slightly upper-right front so face is always flatteringly lit */
    float right[3] = {view[0], view[4], view[8]};
    float cam_up[3] = {view[1], view[5], view[9]};
    float cam_fwd[3] = {view[2], view[6], view[10]};
    float light[3] = {
        right[0]*0.38f + cam_up[0]*0.48f + cam_fwd[0]*0.79f,
        right[1]*0.38f + cam_up[1]*0.48f + cam_fwd[1]*0.79f,
        right[2]*0.38f + cam_up[2]*0.48f + cam_fwd[2]*0.79f
    };
    um_v3_norm(light);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, g->w, g->h);
    glClearColor(0.0f, 0.0f, 0.0f, g->bg_theme == 3 ? 0.0f : 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glFrontFace(GL_CCW);

    /* Pass 0: Gradient Studio Backdrop (unless transparent) */
    if (g->bg_theme != 3) {
        static const float TOP[3][4] = {
            {0.055f, 0.085f, 0.165f, 1.0f}, /* 0: Cyber Dark */
            {0.935f, 0.945f, 0.968f, 1.0f}, /* 1: Studio Light */
            {0.125f, 0.070f, 0.175f, 1.0f}  /* 2: Sakura Night */
        };
        static const float BOT[3][4] = {
            {0.028f, 0.040f, 0.082f, 1.0f},
            {0.835f, 0.862f, 0.910f, 1.0f},
            {0.055f, 0.035f, 0.088f, 1.0f}
        };
        int ti = (g->bg_theme >= 0 && g->bg_theme < 3) ? g->bg_theme : 0;
        glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
        glUseProgram(g->prog_bg);
        glUniform4fv(g->bg_top, 1, TOP[ti]);
        glUniform4fv(g->bg_bot, 1, BOT[ti]);
        glBindVertexArray(g->vao_empty);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);

    /* Pass 1: Soft Ground Shadow Ring */
    if (g->show_floor) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glUseProgram(g->prog_floor);
        glUniformMatrix4fv(g->fl_vp, 1, GL_FALSE, vp);
        glUniform1f(g->fl_y, 0.001f);
        float fc[4] = {0.32f, 0.72f, 0.98f, g->bg_theme == 1 ? 0.55f : 0.85f};
        glUniform4fv(g->fl_col, 1, fc);
        glBindVertexArray(g->vao_empty);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    /* Pass 2: Opaque + Alpha-Cutout Surface Primitives */
    glUseProgram(g->prog_toon);
    glUniformMatrix4fv(g->tn_vp, 1, GL_FALSE, vp);
    glUniform3fv(g->tn_cam, 1, eye);
    glUniform3fv(g->tn_light, 1, light);
    glBindVertexArray(g->vao_mesh);
    for (uint32_t i = 0; i < m->n_prims; i++) {
        const UniPrim *pr = &m->prims[i];
        if (pr->index_count == 0) continue;
        if (m->materials[pr->material].alpha_mode == UNI_ALPHA_BLEND) continue;
        draw_prim_toon(g, m, pr);
    }

    /* Pass 3: Inverted-Hull Anime Outlines */
    if (g->show_outline) {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);
        glUseProgram(g->prog_outline);
        glUniformMatrix4fv(g->ol_vp, 1, GL_FALSE, vp);
        glUniform3fv(g->ol_cam, 1, eye);
        for (uint32_t i = 0; i < m->n_prims; i++) {
            const UniPrim *pr = &m->prims[i];
            const UniMaterial *mt = &m->materials[pr->material];
            if (pr->index_count == 0 || mt->outline_width <= 0.0001f || mt->alpha_mode == UNI_ALPHA_BLEND) continue;
            int ti = mt->base_tex;
            int has_tex = (ti >= 0 && ti < UNI_MAX_TEX && g->tex[ti] != 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, has_tex ? g->tex[ti] : g->tex_white);
            glUniform1i(g->ol_tex, 0);
            glUniform1f(g->ol_w, mt->outline_width);
            glUniform4f(g->ol_col, mt->outline_color[0], mt->outline_color[1], mt->outline_color[2], 1.0f);
            glUniform4f(g->ol_flg, (float)mt->is_face, (float)mt->is_hair, (float)mt->is_eye, (float)has_tex);
            glUniform4f(g->ol_shd, mt->shading_shift, mt->shading_toony, mt->alpha_cutoff, (float)mt->alpha_mode);
            glDrawElements(GL_TRIANGLES, (GLsizei)pr->index_count, GL_UNSIGNED_INT,
                           (const void *)((uintptr_t)pr->index_start * sizeof(uint32_t)));
        }
    }

    /* Pass 4: Alpha-Blend Primitives (transparent hair, ribbons, glass, eye highlights) */
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glUseProgram(g->prog_toon);
    glUniformMatrix4fv(g->tn_vp, 1, GL_FALSE, vp);
    glUniform3fv(g->tn_cam, 1, eye);
    glUniform3fv(g->tn_light, 1, light);
    for (uint32_t i = 0; i < m->n_prims; i++) {
        const UniPrim *pr = &m->prims[i];
        if (pr->index_count == 0) continue;
        if (m->materials[pr->material].alpha_mode != UNI_ALPHA_BLEND) continue;
        draw_prim_toon(g, m, pr);
    }

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
}
#else
/* Headless Linux test stub when compiling CLI unit tests without GL3 headers */
UniGL *uni_gl_create(const UniModel *m, int width, int height, char *err, size_t errlen) {
    (void)m; (void)width; (void)height; set_err(err, errlen, "headless stub"); return NULL;
}
void uni_gl_destroy(UniGL *g) { free(g); }
void uni_gl_resize(UniGL *g, int w, int h) { (void)g; (void)w; (void)h; }
void uni_gl_set_texture_rgba(UniGL *g, int ti, int w, int h, int s, const uint8_t *p) { (void)g; (void)ti; (void)w; (void)h; (void)s; (void)p; }
void uni_gl_set_background(UniGL *g, int t, int f, int o) { (void)g; (void)t; (void)f; (void)o; }
void uni_gl_render(UniGL *g, const UniModel *m, const UniAnimState *st, const UniCamera *cam) { (void)g; (void)m; (void)st; (void)cam; }
#endif

void uni_cam_fit(UniCamera *c, const UniModel *m, float aspect) {
    if (!c || !m) return;
    memset(c, 0, sizeof *c);
    c->fov_deg = 34.0f;
    float h = m->bounds_max[1] - m->bounds_min[1];
    if (h < 0.2f) h = 1.65f;
    float w = m->bounds_max[0] - m->bounds_min[0];
    float asp = aspect > 0.1f ? aspect : 0.5625f;
    float th = tanf(c->fov_deg * 0.5f * (float)M_PI / 180.0f);
    float dy = (h * 0.56f) / th;
    float dx = (w * 0.65f) / (th * asp);
    c->dist_full = fmaxf(fmaxf(dy, dx), 2.35f);
    c->dist_face = fmaxf(0.42f / (th * fminf(1.0f, asp)), 0.72f);
    c->center_y  = m->bounds_min[1] + h * 0.50f;
    c->face_y    = m->head_y > 0.1f ? m->head_y : (m->bounds_min[1] + h * 0.85f);
    c->yaw = 0.0f;
    c->pitch = 0.04f;
    c->zoom = 0.0f;
}

void uni_cam_preset(UniCamera *c, int p) {
    if (!c) return;
    c->pan[0] = 0.0f; c->pan[1] = 0.0f;
    if (p == 0) { c->yaw = 0.0f; c->pitch = 0.04f; c->zoom = 0.0f; }        /* Full */
    else if (p == 1) { c->yaw = 0.0f; c->pitch = 0.02f; c->zoom = 0.48f; }  /* Waist */
    else if (p == 2) { c->yaw = 0.0f; c->pitch = 0.00f; c->zoom = 0.92f; }  /* Face */
    else if (p == 3) { c->yaw = (float)M_PI; c->pitch = 0.05f; c->zoom = 0.0f; } /* Behind */
}
