/* anydoll_engine.c: Unified dual-engine orchestrator (Robin-in-C ZZZ Native + Universal VRM/GLB/PMX). */
#include "anydoll_engine.h"
#include "../robin_core/body.h"
#include "../robin_core/live_app.h"
#include "../robin_core/draw_gl.h"
#include "../universal/anydoll_types.h"
#include "../universal/uni_gl.h"
#include "../universal/uni_math.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct AnyDollEngine {
    AnyDollMode mode;
    int width, height;
    int gpu_tier;
    int gl_ready;

    /* Options */
    int bg_theme;      /* 0=Cyber Dark, 1=Studio Light, 2=Sakura Night, 3=Transparent */
    int show_floor;
    int show_outline;
    int physics_on;
    int auto_blink;
    int look_on;
    int tap_counter;

    /* Mode A: Robin-in-C native pack */
    BodyPack robin_pk;
    uint8_t *robin_look_side;
    size_t   robin_look_len;
    LiveApp  robin_app;
    int      robin_app_ready;
    DrawGL  *robin_gl;

    /* Mode B: Universal model */
    UniModel     uni_model;
    UniAnimState uni_anim;
    UniCamera    uni_cam;
    UniGL       *uni_gl;
};

static void set_err(char *err, size_t n, const char *msg) {
    if (err && n) snprintf(err, n, "%s", msg ? msg : "");
}

static void unload_current(AnyDollEngine *e) {
    anydoll_gl_release(e);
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
    e->robin_app_ready = 1;
    e->mode = ANYDOLL_MODE_ROBIN_PACK;
    if (e->gl_ready) {
        return anydoll_gl_init(e, e->width, e->height, e->gpu_tier, err, errlen);
    }
    return 0;
}

int anydoll_gl_init(AnyDollEngine *e, int width, int height, int gpu_tier, char *err, size_t errlen) {
    if (!e) return -1;
    anydoll_gl_release(e);
    e->width = width > 0 ? width : 1;
    e->height = height > 0 ? height : 1;
    e->gpu_tier = gpu_tier;
    e->gl_ready = 1;

    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        e->robin_gl = draw_gl_create(&e->robin_pk, e->robin_look_side, e->robin_look_len,
                                     e->width, e->height, (RobinGpuTier)gpu_tier, NULL, err, errlen);
        if (!e->robin_gl) return -1;
        apply_robin_bg(e);
        live_app_resize(&e->robin_app, (double)e->width / (double)e->height);
        return 0;
    } else if (e->mode == ANYDOLL_MODE_UNIVERSAL) {
        e->uni_gl = uni_gl_create(&e->uni_model, e->width, e->height, err, errlen);
        if (!e->uni_gl) return -1;
        uni_gl_set_background(e->uni_gl, e->bg_theme, e->show_floor, e->show_outline);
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
        uni_anim_step(&e->uni_anim, &e->uni_model, dt);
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
        uni_anim_trigger_gesture(&e->uni_anim, (g % 5) + 1, 2.8);
    }
}

void anydoll_tap_react(AnyDollEngine *e) {
    if (!e) return;
    static const int TAP_MOODS[4] = {UNI_MOOD_CHEERFUL, UNI_MOOD_WARM, UNI_MOOD_SURPRISED, UNI_MOOD_CONCERNED};
    int m = TAP_MOODS[e->tap_counter++ % 4];
    anydoll_trigger_mood(e, m);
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
    if (e->mode == ANYDOLL_MODE_ROBIN_PACK) {
        snprintf(buf, cap, "ZZZ 原生管线 | %u 顶点 · %u 骨骼 · %u 材质 · %u 动作",
                 e->robin_pk.n_verts, e->robin_pk.n_bones, e->robin_pk.n_materials, e->robin_pk.n_clips);
    } else {
        static const char *const FMT[] = {"Unknown", "Demo", "GLB 2.0", "VRM 0.x", "VRM 1.0", "MMD PMX"};
        int mapped = 0;
        for (int i = 0; i < UNI_H_COUNT; i++) if (e->uni_model.human_bone[i] >= 0) mapped++;
        int f = (int)e->uni_model.format;
        const char *fn = (f >= 0 && f <= 5) ? FMT[f] : "3D";
        snprintf(buf, cap, "%s (%s) | %u 顶点 · %u 骨骼(%d人形) · %u 物理链 · %u 表情",
                 e->uni_model.title, fn, e->uni_model.n_verts, e->uni_model.n_bones,
                 mapped, e->uni_model.n_springs, e->uni_model.n_morphs);
    }
}
