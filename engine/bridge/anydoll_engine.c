/* anydoll_engine.c: Unified dual-engine orchestrator v2.0.0 (Robin-in-C ZZZ Native + Universal VRM/GLB/PMX/VMD). */
#include "anydoll_engine.h"
#include "../robin_core/body.h"
#include "../robin_core/live_app.h"
#include "../robin_core/draw_gl.h"
#include "../universal/anydoll_types.h"
#include "../universal/uni_gl.h"
#include "../universal/uni_math.h"
#include "../universal/vmd_loader.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char *const UNI_PRESET_NAMES[12] = {
    "自然待机", "挥手打招呼", "乖巧点头", "开心欢呼",
    "害羞低头", "托腮思考", "优雅鞠躬", "叉腰俏皮",
    "乖巧坐姿", "歪头卖萌", "节奏律动", "标准 T-Pose"
};

static const char *const UNI_FACE_NAMES[7] = {
    "自然", "开心", "温柔", "生气", "委屈", "惊讶", "嘟嘴/张口"
};

struct AnyDollEngine {
    AnyDollMode mode;
    int width, height;
    int gpu_tier;
    int gl_ready;

    /* Options & Quality */
    int   bg_theme;      /* 0=Cyber Dark, 1=Studio Light, 2=Sakura Night, 3=Transparent */
    int   show_floor;
    int   show_outline;
    int   physics_on;
    int   auto_blink;
    int   look_on;
    int   quality_level; /* 0=Standard(1.0x/1K), 1=HD(1.25x/2K), 2=2K Ultra(1.5x/4K+CAS) */
    float sharpen;       /* [0..1] CAS sharpness */
    int   paused;
    int   tap_counter;

    /* Mode A: Robin-in-C native pack */
    BodyPack robin_pk;
    uint8_t *robin_look_side;
    size_t   robin_look_len;
    LiveApp  robin_app;
    int      robin_app_ready;
    DrawGL  *robin_gl;

    /* Mode B: Universal model + optional VMD dance */
    UniModel     uni_model;
    UniAnimState uni_anim;
    UniCamera    uni_cam;
    UniGL       *uni_gl;
    VmdMotion    vmd;
    int          has_vmd;
};

static void set_err(char *err, size_t n, const char *msg) {
    if (err && n) snprintf(err, n, "%s", msg ? msg : "");
}

static void apply_quality_internal(AnyDollEngine *e) {
    if (!e) return;
    int q = e->quality_level;
    if (q < 0) q = 0;
    if (q > 2) q = 2;
    float scale = (q == 0) ? 1.0f : (q == 1 ? 1.25f : 1.50f);
    int sh_sz   = (q == 0) ? 1024 : (q == 1 ? 2048  : 4096);
    float sharp = um_clampf(e->sharpen, 0.0f, 1.0f);

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_gl) {
        RobinGpuTier tier = (q == 0) ? ROBIN_GPU_MEDIUM : (q == 1 ? ROBIN_GPU_HIGH : ROBIN_GPU_ULTRA);
        draw_gl_set_tier(e->robin_gl, tier);
        draw_gl_set_crispness(e->robin_gl, scale, sharp);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_gl) {
        uni_gl_set_quality(e->uni_gl, scale, sharp, sh_sz);
    }
}

static void unload_current(AnyDollEngine *e) {
    anydoll_gl_release(e);
    if (e->has_vmd) {
        vmd_free(&e->vmd);
        e->has_vmd = 0;
    }
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        if (e->robin_app_ready) { live_app_free(&e->robin_app); e->robin_app_ready = 0; }
        body_free(&e->robin_pk);
        free(e->robin_look_side); e->robin_look_side = NULL; e->robin_look_len = 0;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_free(&e->uni_anim);
        uni_model_free(&e->uni_model);
    }
    e->mode = ANYDOLL_MODE_NONE;
}

AnyDollEngine *anydoll_create(void) {
    AnyDollEngine *e = calloc(1, sizeof(AnyDollEngine));
    if (!e) return NULL;
    e->width = 1080; e->height = 1920;
    e->gpu_tier = ROBIN_GPU_AUTO;
    e->bg_theme = 0;
    e->show_floor = 1;
    e->show_outline = 1;
    e->physics_on = 1;
    e->auto_blink = 1;
    e->look_on = 1;
    e->quality_level = 2; /* Default 2K Ultra Crisp on flagship phones */
    e->sharpen = 0.60f;
    return e;
}

void anydoll_destroy(AnyDollEngine *e) {
    if (!e) return;
    unload_current(e);
    free(e);
}

static void apply_robin_bg(AnyDollEngine *e) {
    if (!e->robin_gl) return;
    static const float BG[4][4] = {
        {0.035f, 0.052f, 0.105f, 1.0f}, /* 0: Cyber Dark */
        {0.945f, 0.948f, 0.962f, 1.0f}, /* 1: Studio Light */
        {0.090f, 0.045f, 0.130f, 1.0f}, /* 2: Sakura Night */
        {0.000f, 0.000f, 0.000f, 0.0f}  /* 3: Transparent */
    };
    int t = (e->bg_theme >= 0 && e->bg_theme < 4) ? e->bg_theme : 0;
    draw_gl_set_background(e->robin_gl, BG[t][0], BG[t][1], BG[t][2], BG[t][3], e->show_floor);
}

static int finalize_universal(AnyDollEngine *e, char *err, size_t errlen) {
    if (uni_anim_init(&e->uni_anim, &e->uni_model) != 0) {
        uni_model_free(&e->uni_model);
        set_err(err, errlen, "OOM universal anim state");
        return -1;
    }
    e->uni_anim.physics_enabled = e->physics_on;
    e->uni_anim.auto_blink = e->auto_blink;
    e->uni_anim.look_enabled = e->look_on;
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;
    uni_cam_fit(&e->uni_cam, &e->uni_model, asp);
    uni_anim_step(&e->uni_anim, &e->uni_model, 0.016);
    e->mode = ANYDOLL_MODE_UNIVERSAL;
    if (e->gl_ready) {
        return anydoll_gl_init(e, e->width, e->height, e->gpu_tier, err, errlen);
    }
    return 0;
}

int anydoll_load_demo(AnyDollEngine *e, char *err, size_t errlen) {
    if (!e) return -1;
    int was_gl = e->gl_ready;
    unload_current(e);
    e->gl_ready = was_gl;
    if (uni_build_demo_mascot(&e->uni_model, err, errlen) != 0) return -1;
    return finalize_universal(e, err, errlen);
}

int anydoll_load_glb_vrm(AnyDollEngine *e, const char *path, char *err, size_t errlen) {
    if (!e || !path) return -1;
    int was_gl = e->gl_ready;
    unload_current(e);
    e->gl_ready = was_gl;
    if (uni_load_glb_vrm_file(&e->uni_model, path, err, errlen) != 0) return -1;
    return finalize_universal(e, err, errlen);
}

int anydoll_load_pmx(AnyDollEngine *e, const char *path, char *err, size_t errlen) {
    if (!e || !path) return -1;
    int was_gl = e->gl_ready;
    unload_current(e);
    e->gl_ready = was_gl;
    if (uni_load_pmx_file(&e->uni_model, path, err, errlen) != 0) return -1;
    return finalize_universal(e, err, errlen);
}

int anydoll_load_robin_pack(AnyDollEngine *e, const char *pack_path, const char *look_side_path, char *err, size_t errlen) {
    if (!e || !pack_path) return -1;
    int was_gl = e->gl_ready;
    unload_current(e);
    e->gl_ready = was_gl;

    if (body_load(&e->robin_pk, pack_path, err, errlen) != 0) return -1;
    if (look_side_path && look_side_path[0]) {
        FILE *f = fopen(look_side_path, "rb");
        if (f) {
            fseek(f, 0, SEEK_END);
            long sz = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (sz > 64) {
                e->robin_look_side = malloc((size_t)sz);
                if (e->robin_look_side && fread(e->robin_look_side, 1, (size_t)sz, f) == (size_t)sz) {
                    e->robin_look_len = (size_t)sz;
                } else {
                    free(e->robin_look_side); e->robin_look_side = NULL; e->robin_look_len = 0;
                }
            }
            fclose(f);
        }
    }

    double asp = (e->width > 0 && e->height > 0) ? (double)e->width / (double)e->height : 0.5625;
    if (live_app_init(&e->robin_app, &e->robin_pk, 1, e->auto_blink, asp, err, errlen) != 0) {
        body_free(&e->robin_pk);
        free(e->robin_look_side); e->robin_look_side = NULL; e->robin_look_len = 0;
        return -1;
    }
    e->robin_app.look_cam = e->look_on;
    e->robin_app.paused = e->paused;
    e->robin_app_ready = 1;
    e->mode = ANYDOLL_MODE_ROBIN_PACK;
    if (e->gl_ready) {
        return anydoll_gl_init(e, e->width, e->height, e->gpu_tier, err, errlen);
    }
    return 0;
}

int anydoll_load_vmd(AnyDollEngine *e, const char *vmd_path, char *err, size_t errlen) {
    if (!e || !vmd_path) { set_err(err, errlen, "invalid VMD path"); return -1; }
    if (e->mode != ANYDOLL_MODE_UNIVERSAL) {
        set_err(err, errlen, "VMD 舞蹈动作仅支持 VRM / GLB / PMX 通用模型");
        return -1;
    }
    VmdMotion next;
    memset(&next, 0, sizeof next);
    if (vmd_load_file(&next, vmd_path, err, errlen) != 0) return -1;
    if (e->has_vmd) vmd_free(&e->vmd);
    e->vmd = next;
    e->has_vmd = 1;
    e->uni_anim.vmd = &e->vmd;
    e->uni_anim.vmd_time = 0.0;
    e->uni_anim.vmd_playing = 1;
    e->uni_anim.vmd_loop = 1;
    e->uni_anim.manual_pose_lock = 0;
    return 0;
}

void anydoll_stop_vmd(AnyDollEngine *e) {
    if (!e) return;
    e->uni_anim.vmd = NULL;
    e->uni_anim.vmd_playing = 0;
    e->uni_anim.vmd_time = 0.0;
    if (e->has_vmd) {
        vmd_free(&e->vmd);
        e->has_vmd = 0;
    }
}

int anydoll_has_vmd(const AnyDollEngine *e) {
    return (e && e->has_vmd && e->uni_anim.vmd_playing) ? 1 : 0;
}

int anydoll_gl_init(AnyDollEngine *e, int width, int height, int gpu_tier, char *err, size_t errlen) {
    if (!e) return -1;
    anydoll_gl_release(e);
    e->width = width > 0 ? width : 1;
    e->height = height > 0 ? height : 1;
    e->gpu_tier = gpu_tier;
    e->gl_ready = 1;

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        RobinGpuTier init_tier = (e->quality_level == 0) ? ROBIN_GPU_MEDIUM
                               : (e->quality_level == 1 ? ROBIN_GPU_HIGH : ROBIN_GPU_ULTRA);
        e->robin_gl = draw_gl_create(&e->robin_pk, e->robin_look_side, e->robin_look_len,
                                     e->width, e->height, init_tier, NULL, err, errlen);
        if (!e->robin_gl) return -1;
        apply_robin_bg(e);
        apply_quality_internal(e);
        live_app_resize(&e->robin_app, (double)e->width / (double)e->height);
        return 0;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        e->uni_gl = uni_gl_create(&e->uni_model, e->width, e->height, err, errlen);
        if (!e->uni_gl) return -1;
        uni_gl_set_background(e->uni_gl, e->bg_theme, e->show_floor, e->show_outline);
        apply_quality_internal(e);
        uni_cam_fit(&e->uni_cam, &e->uni_model, (float)e->width / (float)e->height);
        return 0;
    }
    return 0;
}

void anydoll_gl_resize(AnyDollEngine *e, int width, int height) {
    if (!e || width <= 0 || height <= 0) return;
    e->width = width; e->height = height;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_gl) {
        draw_gl_resize(e->robin_gl, width, height);
        live_app_resize(&e->robin_app, (double)width / (double)height);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_gl) {
        uni_gl_resize(e->uni_gl, width, height);
        float asp = (float)width / (float)height;
        float old_yaw = e->uni_cam.yaw, old_pitch = e->uni_cam.pitch, old_zoom = e->uni_cam.zoom;
        float old_px = e->uni_cam.pan[0], old_py = e->uni_cam.pan[1];
        uni_cam_fit(&e->uni_cam, &e->uni_model, asp);
        e->uni_cam.yaw = old_yaw; e->uni_cam.pitch = old_pitch; e->uni_cam.zoom = old_zoom;
        e->uni_cam.pan[0] = old_px; e->uni_cam.pan[1] = old_py;
    }
}

void anydoll_gl_release(AnyDollEngine *e) {
    if (!e) return;
    if (e->robin_gl) { draw_gl_destroy(e->robin_gl); e->robin_gl = NULL; }
    if (e->uni_gl)   { uni_gl_destroy(e->uni_gl); e->uni_gl = NULL; }
    e->gl_ready = 0;
}

void anydoll_step_and_render(AnyDollEngine *e, double dt) {
    if (!e || !e->gl_ready) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_gl && e->robin_app_ready) {
        double asp = (double)e->width / (double)(e->height > 0 ? e->height : 1);
        live_app_step(&e->robin_app, dt, asp);
        draw_gl_frame(e->robin_gl, &e->robin_pk, &e->robin_app.fr, &e->robin_app.view, e->robin_app.pose_dirty);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_gl) {
        uni_anim_step(&e->uni_anim, &e->uni_model, e->paused ? 0.0 : dt);
        uni_gl_render(e->uni_gl, &e->uni_model, &e->uni_anim, &e->uni_cam);
    }
}

int anydoll_texture_count(const AnyDollEngine *e) {
    if (!e) return 0;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) return (int)e->robin_pk.n_textures;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL)  return (int)e->uni_model.n_textures;
    return 0;
}

const char *anydoll_texture_name(const AnyDollEngine *e, int idx) {
    if (!e || idx < 0) return "";
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && (uint32_t)idx < e->robin_pk.n_textures)
        return body_str(&e->robin_pk, e->robin_pk.textures[idx].file);
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && (uint32_t)idx < e->uni_model.n_textures)
        return e->uni_model.textures[idx].name;
    return "";
}

int anydoll_texture_is_srgb(const AnyDollEngine *e, int idx) {
    if (!e || idx < 0) return 1;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && (uint32_t)idx < e->robin_pk.n_textures)
        return (e->robin_pk.textures[idx].flags & BODY_TEX_SRGB) != 0;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && (uint32_t)idx < e->uni_model.n_textures)
        return e->uni_model.textures[idx].is_srgb != 0;
    return 1;
}

const uint8_t *anydoll_texture_embedded(const AnyDollEngine *e, int idx, size_t *out_len) {
    if (out_len) *out_len = 0;
    if (!e || idx < 0) return NULL;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && (uint32_t)idx < e->uni_model.n_textures) {
        if (out_len) *out_len = e->uni_model.textures[idx].embedded_size;
        return e->uni_model.textures[idx].embedded;
    }
    return NULL;
}

void anydoll_upload_texture_rgba(AnyDollEngine *e, int idx, int w, int h, int is_srgb, const uint8_t *rgba) {
    if (!e || !rgba || w <= 0 || h <= 0) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_gl) {
        draw_gl_set_texture_rgba(e->robin_gl, idx, w, h, is_srgb, rgba);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL && e->uni_gl) {
        uni_gl_set_texture_rgba(e->uni_gl, idx, w, h, is_srgb, rgba);
    }
}

/* -------------------------------------------------------------------------- */
/* Camera & 1:1 Wallpaper Sync                                                */
/* -------------------------------------------------------------------------- */

void anydoll_orbit(AnyDollEngine *e, float dx_px, float dy_px) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_orbit_delta(&e->robin_app, dx_px, dy_px);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        e->uni_cam.yaw   = fmodf(e->uni_cam.yaw - dx_px * 0.0065f, 2.0f * (float)M_PI);
        e->uni_cam.pitch = um_clampf(e->uni_cam.pitch + dy_px * 0.0055f, -1.15f, 1.15f);
    }
}

void anydoll_pan(AnyDollEngine *e, float dx_px, float dy_px) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_pan_delta(&e->robin_app, dx_px, dy_px, e->height);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        float scale = 1.6f / (float)(e->height > 0 ? e->height : 1000);
        e->uni_cam.pan[0] = um_clampf(e->uni_cam.pan[0] - dx_px * scale, -1.2f, 1.2f);
        e->uni_cam.pan[1] = um_clampf(e->uni_cam.pan[1] + dy_px * scale, -1.0f, 1.0f);
    }
}

void anydoll_zoom(AnyDollEngine *e, float delta) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_zoom_delta(&e->robin_app, delta);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        e->uni_cam.zoom = um_clampf(e->uni_cam.zoom + delta * 0.08f, 0.0f, 1.0f);
    }
}

void anydoll_preset(AnyDollEngine *e, int p) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_preset(&e->robin_app, p);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_cam_preset(&e->uni_cam, p);
    }
}

void anydoll_reset_cam(AnyDollEngine *e) {
    anydoll_preset(e, 0);
}

void anydoll_get_camera(const AnyDollEngine *e, float out5[5]) {
    if (!out5) return;
    memset(out5, 0, 5 * sizeof(float));
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        const DrawOrbit *o = &e->robin_app.cam.o;
        out5[0] = o->yaw;
        out5[1] = o->pitch;
        out5[2] = o->zoom;
        out5[3] = o->pan[0];
        out5[4] = o->pan[1];
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        out5[0] = e->uni_cam.yaw;
        out5[1] = e->uni_cam.pitch;
        out5[2] = e->uni_cam.zoom;
        out5[3] = e->uni_cam.pan[0];
        out5[4] = e->uni_cam.pan[1];
    }
}

void anydoll_set_camera(AnyDollEngine *e, float yaw, float pitch, float zoom, float pan_x, float pan_y) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        e->robin_app.cam.easing = 0;
        e->robin_app.cam.o.yaw    = yaw;
        e->robin_app.cam.o.pitch  = um_clampf(pitch, -1.45f, 1.45f);
        e->robin_app.cam.o.zoom   = um_clampf(zoom, 0.0f, 1.0f);
        e->robin_app.cam.o.pan[0] = pan_x;
        e->robin_app.cam.o.pan[1] = pan_y;
        e->robin_app.dirty = 1;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        e->uni_cam.yaw    = yaw;
        e->uni_cam.pitch  = um_clampf(pitch, -1.15f, 1.15f);
        e->uni_cam.zoom   = um_clampf(zoom, 0.0f, 1.0f);
        e->uni_cam.pan[0] = um_clampf(pan_x, -1.2f, 1.2f);
        e->uni_cam.pan[1] = um_clampf(pan_y, -1.0f, 1.0f);
    }
}

/* -------------------------------------------------------------------------- */
/* 3D Bone Hit-Zone Interactive Touch Raycast                                 */
/* -------------------------------------------------------------------------- */

static int project_uni_point(const float vp[16], const float p[3], float *out_sx, float *out_sy) {
    float cx = vp[0]*p[0] + vp[4]*p[1] + vp[8]*p[2]  + vp[12];
    float cy = vp[1]*p[0] + vp[5]*p[1] + vp[9]*p[2]  + vp[13];
    float cw = vp[3]*p[0] + vp[7]*p[1] + vp[11]*p[2] + vp[15];
    if (cw <= 0.05f) return 0;
    *out_sx = 0.5f * (cx / cw + 1.0f);
    *out_sy = 0.5f * (1.0f - cy / cw);
    return 1;
}

static int project_robin_point(const DrawView *v, float aspect, const float p[3], float *out_sx, float *out_sy) {
    const float *M = v->cam;
    float dx = p[0] - M[12], dy = p[1] - M[13], dz = p[2] - M[14];
    float cx = dx*M[0] + dy*M[1] + dz*M[2];
    float cy = dx*M[4] + dy*M[5] + dz*M[6];
    float cz = -(dx*M[8] + dy*M[9] + dz*M[10]);
    if (cz <= 0.05f || v->tan_half_y <= 1e-5f || aspect <= 1e-5f) return 0;
    float ndc_x = cx / (cz * v->tan_half_y * aspect);
    float ndc_y = cy / (cz * v->tan_half_y);
    *out_sx = 0.5f * (ndc_x + 1.0f);
    *out_sy = 0.5f * (1.0f - ndc_y);
    return 1;
}

int anydoll_touch_at(AnyDollEngine *e, float norm_x, float norm_y) {
    if (!e) return UNI_ZONE_NONE;
    float asp = (e->width > 0 && e->height > 0) ? (float)e->width / (float)e->height : 0.5625f;

    if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        float eye[3], view[16], vp[16];
        uni_cam_compute_vp(&e->uni_cam, asp, eye, view, vp);

        typedef struct { int slot; float y_off; UniTouchZone zone; float radius; } Probe;
        static const Probe PROBES[] = {
            { UNI_H_HEAD,        0.13f, UNI_ZONE_HEAD,  0.15f }, /* top of head: 摸头 */
            { UNI_H_HEAD,        0.02f, UNI_ZONE_FACE,  0.12f }, /* face/cheek: 戳脸 */
            { UNI_H_NECK,        0.02f, UNI_ZONE_FACE,  0.10f },
            { UNI_H_L_HAND,      0.00f, UNI_ZONE_HAND,  0.14f },
            { UNI_H_R_HAND,      0.00f, UNI_ZONE_HAND,  0.14f },
            { UNI_H_L_LOWER_ARM, 0.00f, UNI_ZONE_HAND,  0.12f },
            { UNI_H_R_LOWER_ARM, 0.00f, UNI_ZONE_HAND,  0.12f },
            { UNI_H_UPPER_CHEST, 0.00f, UNI_ZONE_TORSO, 0.16f },
            { UNI_H_CHEST,       0.00f, UNI_ZONE_TORSO, 0.16f },
            { UNI_H_SPINE,       0.00f, UNI_ZONE_TORSO, 0.15f },
            { UNI_H_HIPS,       -0.05f, UNI_ZONE_LEGS,  0.18f },
            { UNI_H_L_UPPER_LEG, 0.00f, UNI_ZONE_LEGS,  0.17f },
            { UNI_H_R_UPPER_LEG, 0.00f, UNI_ZONE_LEGS,  0.17f },
            { UNI_H_L_LOWER_LEG, 0.00f, UNI_ZONE_LEGS,  0.16f },
            { UNI_H_R_LOWER_LEG, 0.00f, UNI_ZONE_LEGS,  0.16f },
        };

        UniTouchZone best_zone = UNI_ZONE_NONE;
        float best_score = 1e9f;
        float best_dx = 0.0f, best_dy = 0.0f;
        float zoom_boost = 1.0f + e->uni_cam.zoom * 0.65f;

        for (size_t i = 0; i < sizeof(PROBES) / sizeof(PROBES[0]); i++) {
            int bi = e->uni_model.human_bone[PROBES[i].slot];
            if (bi < 0 || !e->uni_anim.bone_world) continue;
            const float *bw = e->uni_anim.bone_world + (size_t)bi * 16;
            float wp[3] = { bw[12], bw[13] + PROBES[i].y_off, bw[14] };
            float sx, sy;
            if (!project_uni_point(vp, wp, &sx, &sy)) continue;
            float dx = (norm_x - sx) * asp;
            float dy = (norm_y - sy);
            float dist = sqrtf(dx*dx + dy*dy);
            float rad = PROBES[i].radius * zoom_boost;
            if (dist < rad) {
                float score = dist / rad;
                if (score < best_score) {
                    best_score = score;
                    best_zone = PROBES[i].zone;
                    best_dx = norm_x - sx;
                    best_dy = norm_y - sy;
                }
            }
        }

        if (best_zone != UNI_ZONE_NONE) {
            float rel_x = um_clampf(best_dx * 6.0f, -1.0f, 1.0f);
            float rel_y = um_clampf(best_dy * 6.0f, -1.0f, 1.0f);
            uni_anim_touch_zone(&e->uni_anim, best_zone, rel_x, rel_y);
        }
        return (int)best_zone;
    }

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.fr.pose) {
        typedef struct { const char *bone; float z_off; UniTouchZone zone; float radius; } RProbe;
        static const RProbe RPROBES[] = {
            { "Bip001 Head",     0.15f, UNI_ZONE_HEAD,  0.15f },
            { "Bip001 Head",     0.03f, UNI_ZONE_FACE,  0.13f },
            { "Head",            0.15f, UNI_ZONE_HEAD,  0.15f },
            { "Head",            0.03f, UNI_ZONE_FACE,  0.13f },
            { "Bip001 L Hand",   0.00f, UNI_ZONE_HAND,  0.14f },
            { "Bip001 R Hand",   0.00f, UNI_ZONE_HAND,  0.14f },
            { "Bip001 Spine2",   0.00f, UNI_ZONE_TORSO, 0.16f },
            { "Bip001 Spine1",   0.00f, UNI_ZONE_TORSO, 0.16f },
            { "Bip001 Pelvis",  -0.06f, UNI_ZONE_LEGS,  0.19f },
            { "Bip001 L Thigh",  0.00f, UNI_ZONE_LEGS,  0.18f },
            { "Bip001 R Thigh",  0.00f, UNI_ZONE_LEGS,  0.18f },
            { "Bip001 L Calf",   0.00f, UNI_ZONE_LEGS,  0.16f },
            { "Bip001 R Calf",   0.00f, UNI_ZONE_LEGS,  0.16f },
        };

        UniTouchZone best_zone = UNI_ZONE_NONE;
        float best_score = 1e9f;
        float zoom_boost = 1.0f + e->robin_app.cam.o.zoom * 0.65f;

        for (size_t i = 0; i < sizeof(RPROBES) / sizeof(RPROBES[0]); i++) {
            int bi = body_find_bone(&e->robin_pk, RPROBES[i].bone);
            if (bi < 0) continue;
            float bw[16];
            body_bone_world(&e->robin_pk, &e->robin_app.fr, bi, bw);
            float wp[3] = { bw[12], bw[13], bw[14] + RPROBES[i].z_off };
            float sx, sy;
            if (!project_robin_point(&e->robin_app.view, asp, wp, &sx, &sy)) continue;
            float dx = (norm_x - sx) * asp;
            float dy = (norm_y - sy);
            float dist = sqrtf(dx*dx + dy*dy);
            float rad = RPROBES[i].radius * zoom_boost;
            if (dist < rad) {
                float score = dist / rad;
                if (score < best_score) {
                    best_score = score;
                    best_zone = RPROBES[i].zone;
                }
            }
        }

        if (best_zone != UNI_ZONE_NONE && e->robin_app.m) {
            switch (best_zone) {
            case UNI_ZONE_HEAD:
                live_app_mood(&e->robin_app, 1); /* cheerful */
                motion_blink(e->robin_app.m);
                break;
            case UNI_ZONE_FACE:
                live_app_mood(&e->robin_app, 2); /* warm/shy */
                motion_blink(e->robin_app.m);
                break;
            case UNI_ZONE_HAND:
                live_app_mood(&e->robin_app, 1);
                if (live_app_gesture_count(&e->robin_app) > 0) {
                    int n = live_app_gesture_count(&e->robin_app);
                    live_app_select_gesture(&e->robin_app, e->tap_counter++ % n);
                    live_app_gesture_play(&e->robin_app, 0);
                }
                break;
            case UNI_ZONE_TORSO:
                live_app_mood(&e->robin_app, 5); /* surprised */
                break;
            case UNI_ZONE_LEGS:
                live_app_mood(&e->robin_app, 4); /* concerned/shy */
                break;
            default: break;
            }
            e->robin_app.dirty = 1;
        }
        return (int)best_zone;
    }

    return UNI_ZONE_NONE;
}

void anydoll_swipe_impulse(AnyDollEngine *e, float dx_px, float dy_px) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        float scale = 0.032f;
        float ix = um_clampf(dx_px * scale, -3.5f, 3.5f);
        float iy = um_clampf(-dy_px * scale * 0.55f, -2.0f, 2.0f);
        float iz = um_clampf(fabsf(dx_px) * 0.008f, 0.0f, 1.5f);
        uni_anim_add_spring_impulse(&e->uni_anim, ix, iy, iz);
    }
}

/* -------------------------------------------------------------------------- */
/* Moods, Gestures, Clips, Faces & Pose Studio                                */
/* -------------------------------------------------------------------------- */

void anydoll_trigger_mood(AnyDollEngine *e, int m) {
    if (!e || m < 0 || m > 6) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_mood(&e->robin_app, m);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_trigger_mood(&e->uni_anim, (UniMood)m, 3.2);
    }
}

void anydoll_trigger_gesture(AnyDollEngine *e, int g) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        live_app_select_gesture(&e->robin_app, g);
        live_app_gesture_play(&e->robin_app, 0);
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_set_action_preset(&e->uni_anim, (g % 11) + 1, 0);
    }
}

void anydoll_tap_react(AnyDollEngine *e) {
    if (!e) return;
    static const int TAP_MOODS[4] = {UNI_MOOD_CHEERFUL, UNI_MOOD_WARM, UNI_MOOD_SURPRISED, UNI_MOOD_CONCERNED};
    int m = TAP_MOODS[e->tap_counter++ % 4];
    anydoll_trigger_mood(e, m);
}

void anydoll_set_action_preset(AnyDollEngine *e, int preset_idx, int hold_loop) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.m) {
        int n = live_app_gesture_count(&e->robin_app);
        if (preset_idx < 0 || n <= 0) {
            motion_idle(e->robin_app.m);
        } else {
            live_app_select_gesture(&e->robin_app, preset_idx % n);
            live_app_gesture_play(&e->robin_app, hold_loop ? 1 : 0);
        }
        e->robin_app.dirty = 1;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        if (preset_idx >= 0) {
            /* Switching to a built-in action pauses VMD playback so the user sees their chosen pose immediately */
            e->uni_anim.vmd_playing = 0;
            uni_anim_set_action_preset(&e->uni_anim, preset_idx, hold_loop);
        }
    }
}

int anydoll_clip_count(const AnyDollEngine *e) {
    if (!e) return 0;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready)
        return live_app_gesture_count(&e->robin_app);
    if (e->mode == ANYDOLL_MODE_UNIVERSAL)
        return 12;
    return 0;
}

const char *anydoll_clip_name(const AnyDollEngine *e, int idx) {
    if (!e || idx < 0) return "";
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready)
        return live_app_gesture_name(&e->robin_app, idx);
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && idx < 12)
        return UNI_PRESET_NAMES[idx];
    return "";
}

int anydoll_face_count(const AnyDollEngine *e) {
    if (!e) return 0;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready)
        return e->robin_app.n_face;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL)
        return 7;
    return 0;
}

const char *anydoll_face_name(const AnyDollEngine *e, int idx) {
    if (!e || idx < 0) return "";
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        if (idx >= e->robin_app.n_face) return "";
        const char *raw = body_str(&e->robin_pk, e->robin_pk.clips[e->robin_app.face[idx]].name);
        const char *tag = strstr(raw, "_Facial_");
        return tag ? (tag + 8) : raw;
    }
    if (e->mode == ANYDOLL_MODE_UNIVERSAL && idx < 7)
        return UNI_FACE_NAMES[idx];
    return "";
}

void anydoll_play_face(AnyDollEngine *e, int idx) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready && e->robin_app.m) {
        if (idx < 0 || idx >= e->robin_app.n_face) {
            e->robin_app.face_cur = e->robin_app.n_face;
            motion_face(e->robin_app.m, NULL, -1, -1);
        } else {
            e->robin_app.face_cur = idx;
            const char *raw = body_str(&e->robin_pk, e->robin_pk.clips[e->robin_app.face[idx]].name);
            motion_face(e->robin_app.m, raw, -1, -1);
        }
        e->robin_app.dirty = 1;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        if (idx < 0) {
            uni_anim_trigger_mood(&e->uni_anim, UNI_MOOD_CALM, 0.1);
        } else {
            uni_anim_trigger_mood(&e->uni_anim, (UniMood)(idx % 7), 8.0);
        }
    }
}

void anydoll_set_paused(AnyDollEngine *e, int paused) {
    if (!e) return;
    e->paused = paused ? 1 : 0;
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK && e->robin_app_ready) {
        e->robin_app.paused = e->paused;
        e->robin_app.dirty = 1;
    }
}

void anydoll_set_manual_bone(AnyDollEngine *e, int human_slot, float yaw_rad, float pitch_rad, float roll_rad) {
    if (!e || e->mode != ANYDOLL_MODE_UNIVERSAL) return;
    uni_anim_set_manual_bone(&e->uni_anim, human_slot, yaw_rad, pitch_rad, roll_rad);
}

void anydoll_set_manual_expr(AnyDollEngine *e, int expr_slot, float weight) {
    if (!e || e->mode != ANYDOLL_MODE_UNIVERSAL) return;
    uni_anim_set_manual_expr(&e->uni_anim, expr_slot, weight);
}

void anydoll_set_manual_hips_y(AnyDollEngine *e, float y_meters) {
    if (!e || e->mode != ANYDOLL_MODE_UNIVERSAL) return;
    e->uni_anim.manual_hips_y = um_clampf(y_meters, -0.8f, 0.8f);
}

void anydoll_set_pose_lock(AnyDollEngine *e, int lock) {
    if (!e || e->mode != ANYDOLL_MODE_UNIVERSAL) return;
    e->uni_anim.manual_pose_lock = lock ? 1 : 0;
}

void anydoll_reset_manual(AnyDollEngine *e) {
    if (!e || e->mode != ANYDOLL_MODE_UNIVERSAL) return;
    uni_anim_reset_manual(&e->uni_anim);
}

void anydoll_set_quality(AnyDollEngine *e, int quality_level, float sharpen) {
    if (!e) return;
    e->quality_level = quality_level < 0 ? 0 : (quality_level > 2 ? 2 : quality_level);
    if (sharpen >= 0.0f) e->sharpen = um_clampf(sharpen, 0.0f, 1.0f);
    apply_quality_internal(e);
}

void anydoll_set_gyro(AnyDollEngine *e, float gx, float gy) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_set_gyro(&e->uni_anim, gx, gy);
    }
}

void anydoll_set_look(AnyDollEngine *e, float yaw_rad, float pitch_rad) {
    if (!e) return;
    if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        uni_anim_set_look(&e->uni_anim, yaw_rad, pitch_rad);
    }
}

void anydoll_set_options(AnyDollEngine *e, int bg_theme, int show_floor, int show_outline,
                         int physics_on, int auto_blink, int look_on) {
    if (!e) return;
    e->bg_theme = bg_theme;
    e->show_floor = show_floor ? 1 : 0;
    e->show_outline = show_outline ? 1 : 0;
    e->physics_on = physics_on ? 1 : 0;
    e->auto_blink = auto_blink ? 1 : 0;
    e->look_on = look_on ? 1 : 0;

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        apply_robin_bg(e);
        if (e->robin_app_ready) {
            e->robin_app.blinks = e->auto_blink;
            e->robin_app.look_cam = e->look_on;
            if (!e->look_on && e->robin_app.m) motion_look_at(e->robin_app.m, NULL);
        }
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        if (e->uni_gl) uni_gl_set_background(e->uni_gl, e->bg_theme, e->show_floor, e->show_outline);
        e->uni_anim.physics_enabled = e->physics_on;
        e->uni_anim.auto_blink = e->auto_blink;
        e->uni_anim.look_enabled = e->look_on;
    }
}

AnyDollMode anydoll_mode(const AnyDollEngine *e) {
    return e ? e->mode : ANYDOLL_MODE_NONE;
}

void anydoll_summary(const AnyDollEngine *e, char *buf, size_t cap) {
    if (!buf || !cap) return;
    if (!e || e->mode == ANYDOLL_MODE_NONE) { snprintf(buf, cap, "未加载模型"); return; }
    static const char *const QN[3] = {"1080P", "超清1.25x", "2K超清"};
    const char *qn = QN[(e->quality_level >= 0 && e->quality_level <= 2) ? e->quality_level : 2];
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        snprintf(buf, cap, "ZZZ 原生管线 (%s) | %u 顶点 · %u 骨骼 · %u 动作",
                 qn, e->robin_pk.n_verts, e->robin_pk.n_bones, e->robin_pk.n_clips);
    } else {
        static const char *const FMT[] = {"Unknown", "Demo", "GLB 2.0", "VRM 0.x", "VRM 1.0", "MMD PMX"};
        int mapped = 0;
        for (int i = 0; i < UNI_H_COUNT; i++) if (e->uni_model.human_bone[i] >= 0) mapped++;
        int f = (int)e->uni_model.format;
        const char *fn = (f >= 0 && f <= 5) ? FMT[f] : "3D";
        if (e->has_vmd && e->uni_anim.vmd_playing) {
            snprintf(buf, cap, "%s (%s · %s · VMD舞蹈中)", e->uni_model.title, fn, qn);
        } else {
            snprintf(buf, cap, "%s (%s · %s) | %u 顶点 · %d人形 · %u物理",
                     e->uni_model.title, fn, qn, e->uni_model.n_verts, mapped, e->uni_model.n_springs);
        }
    }
}
