/* custom_anim.h: Pure-C11 custom looping keyframe animation system (.adanim JSON)
 * with shortest-path quaternion SLERP, cubic Bezier easing, and Clamp/Wrap/Ping-Pong loop modes. */
#ifndef ANYDOLL_CUSTOM_ANIM_H
#define ANYDOLL_CUSTOM_ANIM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CUSTOM_ANIM_MAX_KEYS   256
#define CUSTOM_ANIM_MAX_BONES  256

enum {
    CUSTOM_EASE_LINEAR      = 0,
    CUSTOM_EASE_EASE_IN_OUT = 1,
    CUSTOM_EASE_EASE_OUT    = 2,
    CUSTOM_EASE_EASE_IN     = 3,
    CUSTOM_EASE_OVERSHOOT   = 4,
    CUSTOM_EASE_STEP        = 5,
    CUSTOM_EASE_BEZIER      = 6
};

enum {
    CUSTOM_LOOP_CLAMP    = 0,
    CUSTOM_LOOP_WRAP     = 1,
    CUSTOM_LOOP_PINGPONG = 2
};

#define CUSTOM_ANIM_MAX_EXPRS 64

typedef struct CustomAnimBone {
    int   bone_id;
    float quat[4]; /* (w, x, y, z) */
} CustomAnimBone;

typedef struct CustomAnimExpr {
    int   slot;
    float weight;
} CustomAnimExpr;

typedef struct CustomAnimKey {
    float           time_sec;
    int             easing;
    float           bezier[4]; /* x1, y1, x2, y2 */
    float           hips_pos[3];
    CustomAnimBone *bones;
    int             n_bones;
    CustomAnimExpr *exprs;
    int             n_exprs;
    int             has_gaze;
    float           gaze[4]; /* yaw, pitch, head_follow, converge */
} CustomAnimKey;

typedef struct CustomAnimClip {
    char           name[64];
    int            rig_format;   /* 1 = Robin, 2 = Universal */
    float          fps;          /* default 30.0 */
    float          duration_sec; /* default 3.0 */
    int            loop_mode;    /* CUSTOM_LOOP_* */
    float          speed;        /* default 1.0 */
    int            active;       /* 1 when custom anim drives pose */
    int            playing;      /* 1 when advancing time */
    float          cur_time;
    int            dir;          /* +1 / -1 for ping-pong */
    CustomAnimKey *keys;
    int            count;
    int            cap;
} CustomAnimClip;

void custom_anim_init(CustomAnimClip *c);
void custom_anim_free(CustomAnimClip *c);
void custom_anim_clear(CustomAnimClip *c);

/* Insert or replace (if within 0.015s) a keyframe; returns key index or -1 on error. */
int  custom_anim_set_key(CustomAnimClip *c, float time_sec, int easing, const float bezier4[4],
                         const float hips_pos[3], const int *bone_ids, const float *quats_wxyz, int n_bones);
int  custom_anim_delete_key(CustomAnimClip *c, int idx);
int  custom_anim_dup_key(CustomAnimClip *c, int src_idx, float dst_time_sec);

/* Advance playback time according to loop_mode & speed. */
void custom_anim_step(CustomAnimClip *c, float dt);

/* Evaluate interpolated hips_pos & sparse bone quaternions at time_sec.
 * Returns number of output bones written (<= max_bones). */
int  custom_anim_set_key_face(CustomAnimClip *c, int key_idx,
                              const int *expr_slots, const float *expr_weights, int n_exprs,
                              int has_gaze, const float gaze4[4]);
int  custom_anim_has_face_track(const CustomAnimClip *c);
int  custom_anim_eval(const CustomAnimClip *c, float time_sec,
                      float out_hips[3], int *out_bone_ids, float *out_quats_wxyz, int max_bones);
int  custom_anim_eval_face(const CustomAnimClip *c, float time_sec,
                           int *out_slots, float *out_weights, int max_exprs,
                           int *out_has_gaze, float out_gaze4[4]);

/* Serialize clip to .adanim JSON (returns byte length written, or -1 if buffer too small). */
int  custom_anim_serialize_json(const CustomAnimClip *c, char *out_buf, size_t cap);

/* Deserialize .adanim JSON into clip (returns 1 on success, 0 on parse failure). */
int  custom_anim_deserialize_json(CustomAnimClip *c, const char *json);

#ifdef __cplusplus
}
#endif
#endif /* ANYDOLL_CUSTOM_ANIM_H */

#ifdef CUSTOM_ANIM_IMPLEMENTATION
/* custom_anim.c: Pure-C11 custom looping keyframe animation engine (.adanim JSON). */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static float ca_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static void ca_preset_bezier(int easing, float out[4]) {
    switch (easing) {
        case CUSTOM_EASE_EASE_IN_OUT: out[0] = 0.42f; out[1] = 0.00f; out[2] = 0.58f; out[3] = 1.00f; break;
        case CUSTOM_EASE_EASE_OUT:    out[0] = 0.00f; out[1] = 0.00f; out[2] = 0.58f; out[3] = 1.00f; break;
        case CUSTOM_EASE_EASE_IN:     out[0] = 0.42f; out[1] = 0.00f; out[2] = 1.00f; out[3] = 1.00f; break;
        case CUSTOM_EASE_OVERSHOOT:   out[0] = 0.34f; out[1] = 1.45f; out[2] = 0.64f; out[3] = 1.00f; break;
        default:                      out[0] = 0.00f; out[1] = 0.00f; out[2] = 1.00f; out[3] = 1.00f; break;
    }
}

/* Cubic Bezier easing solver (MMD / CSS cubic-bezier(x1,y1,x2,y2)) via Newton-Raphson */
static float ca_eval_bezier(float x, float x1, float y1, float x2, float y2) {
    if (x <= 0.0f) return 0.0f;
    if (x >= 1.0f) return 1.0f;
    float u = x;
    for (int it = 0; it < 6; it++) {
        float iu = 1.0f - u;
        float bx = 3.0f * iu * iu * u * x1 + 3.0f * iu * u * u * x2 + u * u * u;
        float dx = 3.0f * iu * iu * x1 + 6.0f * iu * u * (x2 - x1) + 3.0f * u * u * (1.0f - x2);
        float err = bx - x;
        if (fabsf(err) < 1e-5f || fabsf(dx) < 1e-6f) break;
        u = ca_clampf(u - err / dx, 0.0f, 1.0f);
    }
    float iu = 1.0f - u;
    return 3.0f * iu * iu * u * y1 + 3.0f * iu * u * u * y2 + u * u * u;
}

static float ca_apply_easing(float t, int easing, const float bez[4]) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    if (easing == CUSTOM_EASE_STEP) return 0.0f;
    if (easing == CUSTOM_EASE_LINEAR) return t;
    float b[4];
    if (easing == CUSTOM_EASE_BEZIER) {
        memcpy(b, bez, sizeof b);
    } else {
        ca_preset_bezier(easing, b);
    }
    return ca_eval_bezier(t, b[0], b[1], b[2], b[3]);
}

static void ca_qslerp(float out[4], const float a[4], const float b_in[4], float t) {
    float b[4] = { b_in[0], b_in[1], b_in[2], b_in[3] };
    float dot = a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3];
    if (dot < 0.0f) {
        dot = -dot;
        b[0] = -b[0]; b[1] = -b[1]; b[2] = -b[2]; b[3] = -b[3];
    }
    if (dot > 0.9995f) {
        for (int i = 0; i < 4; i++) out[i] = a[i] + (b[i] - a[i]) * t;
    } else {
        float theta = acosf(ca_clampf(dot, -1.0f, 1.0f));
        float st = sinf(theta);
        float s0 = sinf((1.0f - t) * theta) / st;
        float s1 = sinf(t * theta) / st;
        for (int i = 0; i < 4; i++) out[i] = s0 * a[i] + s1 * b[i];
    }
    float n = sqrtf(out[0]*out[0] + out[1]*out[1] + out[2]*out[2] + out[3]*out[3]);
    if (n > 1e-6f) { float inv = 1.0f / n; for (int i = 0; i < 4; i++) out[i] *= inv; }
    else { out[0] = 1.0f; out[1] = out[2] = out[3] = 0.0f; }
}

static void ca_free_key(CustomAnimKey *k) {
    if (!k) return;
    free(k->bones);
    k->bones = NULL;
    k->n_bones = 0;
    free(k->exprs);
    k->exprs = NULL;
    k->n_exprs = 0;
    k->has_gaze = 0;
    k->gaze[0] = k->gaze[1] = k->gaze[2] = k->gaze[3] = 0.0f;
}

void custom_anim_init(CustomAnimClip *c) {
    if (!c) return;
    memset(c, 0, sizeof *c);
    snprintf(c->name, sizeof c->name, "Custom Loop");
    c->rig_format = 1;
    c->fps = 30.0f;
    c->duration_sec = 3.0f;
    c->loop_mode = CUSTOM_LOOP_WRAP;
    c->speed = 1.0f;
    c->dir = 1;
}

void custom_anim_clear(CustomAnimClip *c) {
    if (!c) return;
    for (int i = 0; i < c->count; i++) ca_free_key(&c->keys[i]);
    c->count = 0;
    c->active = 0;
    c->playing = 0;
    c->cur_time = 0.0f;
    c->dir = 1;
}

void custom_anim_free(CustomAnimClip *c) {
    if (!c) return;
    custom_anim_clear(c);
    free(c->keys);
    c->keys = NULL;
    c->cap = 0;
}

static void ca_sort_keys(CustomAnimClip *c) {
    for (int i = 1; i < c->count; i++) {
        CustomAnimKey tmp = c->keys[i];
        int j = i - 1;
        while (j >= 0 && c->keys[j].time_sec > tmp.time_sec) {
            c->keys[j + 1] = c->keys[j];
            j--;
        }
        c->keys[j + 1] = tmp;
    }
}

int custom_anim_set_key(CustomAnimClip *c, float time_sec, int easing, const float bezier4[4],
                        const float hips_pos[3], const int *bone_ids, const float *quats_wxyz, int n_bones) {
    if (!c) return -1;
    if (time_sec < 0.0f) time_sec = 0.0f;
    if (n_bones < 0) n_bones = 0;
    if (n_bones > CUSTOM_ANIM_MAX_BONES) n_bones = CUSTOM_ANIM_MAX_BONES;

    int idx = -1;
    for (int i = 0; i < c->count; i++) {
        if (fabsf(c->keys[i].time_sec - time_sec) < 0.015f) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        if (c->count >= CUSTOM_ANIM_MAX_KEYS) return -1;
        if (c->count >= c->cap) {
            int ncap = c->cap ? c->cap * 2 : 16;
            if (ncap > CUSTOM_ANIM_MAX_KEYS) ncap = CUSTOM_ANIM_MAX_KEYS;
            CustomAnimKey *nk = (CustomAnimKey *)realloc(c->keys, (size_t)ncap * sizeof(CustomAnimKey));
            if (!nk) return -1;
            c->keys = nk;
            c->cap = ncap;
        }
        idx = c->count++;
        memset(&c->keys[idx], 0, sizeof(CustomAnimKey));
    } else {
        ca_free_key(&c->keys[idx]);
    }

    CustomAnimKey *k = &c->keys[idx];
    k->time_sec = time_sec;
    k->easing = (easing >= CUSTOM_EASE_LINEAR && easing <= CUSTOM_EASE_BEZIER) ? easing : CUSTOM_EASE_EASE_IN_OUT;
    if (bezier4) {
        memcpy(k->bezier, bezier4, sizeof k->bezier);
    } else {
        ca_preset_bezier(k->easing, k->bezier);
    }
    if (hips_pos) {
        k->hips_pos[0] = hips_pos[0];
        k->hips_pos[1] = hips_pos[1];
        k->hips_pos[2] = hips_pos[2];
    }
    if (n_bones > 0 && bone_ids && quats_wxyz) {
        k->bones = (CustomAnimBone *)malloc((size_t)n_bones * sizeof(CustomAnimBone));
        if (!k->bones) { k->n_bones = 0; return -1; }
        for (int i = 0; i < n_bones; i++) {
            k->bones[i].bone_id = bone_ids[i];
            k->bones[i].quat[0] = quats_wxyz[4 * i + 0];
            k->bones[i].quat[1] = quats_wxyz[4 * i + 1];
            k->bones[i].quat[2] = quats_wxyz[4 * i + 2];
            k->bones[i].quat[3] = quats_wxyz[4 * i + 3];
        }
        k->n_bones = n_bones;
    }
    if (time_sec > c->duration_sec) c->duration_sec = time_sec;
    ca_sort_keys(c);
    for (int i = 0; i < c->count; i++) {
        if (fabsf(c->keys[i].time_sec - time_sec) < 0.015f) return i;
    }
    return c->count - 1;
}

int custom_anim_delete_key(CustomAnimClip *c, int idx) {
    if (!c || idx < 0 || idx >= c->count) return 0;
    ca_free_key(&c->keys[idx]);
    for (int i = idx; i + 1 < c->count; i++) c->keys[i] = c->keys[i + 1];
    c->count--;
    if (c->count == 0) { c->playing = 0; c->active = 0; }
    return 1;
}

int custom_anim_dup_key(CustomAnimClip *c, int src_idx, float dst_time_sec) {
    if (!c || src_idx < 0 || src_idx >= c->count) return -1;
    const CustomAnimKey *sk = &c->keys[src_idx];
    int ids[CUSTOM_ANIM_MAX_BONES];
    float qs[CUSTOM_ANIM_MAX_BONES * 4];
    int nb = sk->n_bones > CUSTOM_ANIM_MAX_BONES ? CUSTOM_ANIM_MAX_BONES : sk->n_bones;
    for (int i = 0; i < nb; i++) {
        ids[i] = sk->bones[i].bone_id;
        memcpy(&qs[4 * i], sk->bones[i].quat, 4 * sizeof(float));
    }
    float bez[4], hips[3];
    memcpy(bez, sk->bezier, sizeof bez);
    memcpy(hips, sk->hips_pos, sizeof hips);
    int eas = sk->easing;
    int eslots[CUSTOM_ANIM_MAX_EXPRS];
    float ewgts[CUSTOM_ANIM_MAX_EXPRS];
    int ne = sk->n_exprs < CUSTOM_ANIM_MAX_EXPRS ? sk->n_exprs : CUSTOM_ANIM_MAX_EXPRS;
    for (int i = 0; i < ne; i++) { eslots[i] = sk->exprs[i].slot; ewgts[i] = sk->exprs[i].weight; }
    int hg = sk->has_gaze;
    float gz[4] = { sk->gaze[0], sk->gaze[1], sk->gaze[2], sk->gaze[3] };
    int dst_idx = custom_anim_set_key(c, dst_time_sec, eas, bez, hips, ids, qs, nb);
    if (dst_idx >= 0 && (ne > 0 || hg)) {
        custom_anim_set_key_face(c, dst_idx, eslots, ewgts, ne, hg, gz);
    }
    return dst_idx;
}

void custom_anim_step(CustomAnimClip *c, float dt) {
    if (!c || !c->playing || c->count <= 0) return;
    float dur = c->duration_sec > 0.05f ? c->duration_sec : 1.0f;
    float spd = ca_clampf(c->speed, 0.1f, 4.0f);
    float d = dt * spd;
    if (c->loop_mode == CUSTOM_LOOP_PINGPONG) {
        if (c->dir == 0) c->dir = 1;
        c->cur_time += d * (float)c->dir;
        if (c->cur_time >= dur) {
            c->cur_time = dur - (c->cur_time - dur);
            if (c->cur_time < 0.0f) c->cur_time = 0.0f;
            c->dir = -1;
        } else if (c->cur_time <= 0.0f) {
            c->cur_time = -c->cur_time;
            if (c->cur_time > dur) c->cur_time = dur;
            c->dir = 1;
        }
    } else if (c->loop_mode == CUSTOM_LOOP_WRAP) {
        c->cur_time += d;
        while (c->cur_time >= dur) c->cur_time -= dur;
        if (c->cur_time < 0.0f) c->cur_time = 0.0f;
    } else { /* CUSTOM_LOOP_CLAMP */
        c->cur_time += d;
        if (c->cur_time >= dur) {
            c->cur_time = dur;
            c->playing = 0;
        }
    }
}

static const float *ca_find_bone_q(const CustomAnimKey *k, int bone_id) {
    for (int i = 0; i < k->n_bones; i++) {
        if (k->bones[i].bone_id == bone_id) return k->bones[i].quat;
    }
    return NULL;
}

int custom_anim_eval(const CustomAnimClip *c, float time_sec,
                     float out_hips[3], int *out_bone_ids, float *out_quats_wxyz, int max_bones) {
    if (!c || c->count <= 0 || !out_hips || !out_bone_ids || !out_quats_wxyz || max_bones <= 0) return 0;
    float dur = c->duration_sec > 0.05f ? c->duration_sec : 1.0f;
    if (time_sec < 0.0f) time_sec = 0.0f;
    if (time_sec > dur) time_sec = dur;

    const CustomAnimKey *ka = &c->keys[0];
    const CustomAnimKey *kb = &c->keys[0];
    float u = 0.0f;

    if (c->count == 1) {
        ka = kb = &c->keys[0];
        u = 0.0f;
    } else if (time_sec <= c->keys[0].time_sec) {
        if (c->loop_mode == CUSTOM_LOOP_WRAP && c->keys[0].time_sec > 1e-4f) {
            ka = &c->keys[c->count - 1];
            kb = &c->keys[0];
            float span = (dur - ka->time_sec) + kb->time_sec;
            float elapsed = (dur - ka->time_sec) + time_sec;
            u = span > 1e-5f ? ca_clampf(elapsed / span, 0.0f, 1.0f) : 0.0f;
        } else {
            ka = kb = &c->keys[0];
            u = 0.0f;
        }
    } else if (time_sec >= c->keys[c->count - 1].time_sec) {
        if (c->loop_mode == CUSTOM_LOOP_WRAP) {
            ka = &c->keys[c->count - 1];
            kb = &c->keys[0];
            float span = (dur - ka->time_sec) + kb->time_sec;
            float elapsed = time_sec - ka->time_sec;
            u = span > 1e-5f ? ca_clampf(elapsed / span, 0.0f, 1.0f) : 0.0f;
        } else {
            ka = kb = &c->keys[c->count - 1];
            u = 0.0f;
        }
    } else {
        for (int i = 0; i + 1 < c->count; i++) {
            if (time_sec >= c->keys[i].time_sec && time_sec <= c->keys[i + 1].time_sec) {
                ka = &c->keys[i];
                kb = &c->keys[i + 1];
                float span = kb->time_sec - ka->time_sec;
                u = span > 1e-5f ? ca_clampf((time_sec - ka->time_sec) / span, 0.0f, 1.0f) : 0.0f;
                break;
            }
        }
    }

    float t = (ka == kb) ? 0.0f : ca_apply_easing(u, ka->easing, ka->bezier);
    for (int i = 0; i < 3; i++) {
        out_hips[i] = ka->hips_pos[i] + (kb->hips_pos[i] - ka->hips_pos[i]) * t;
    }

    /* Union of bone_ids across ka and kb (missing bone treated as identity quat) */
    const float q_id[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
    int out_n = 0;
    for (int i = 0; i < ka->n_bones && out_n < max_bones; i++) {
        int bid = ka->bones[i].bone_id;
        const float *qb = ca_find_bone_q(kb, bid);
        out_bone_ids[out_n] = bid;
        ca_qslerp(&out_quats_wxyz[4 * out_n], ka->bones[i].quat, qb ? qb : q_id, t);
        out_n++;
    }
    if (kb != ka) {
        for (int i = 0; i < kb->n_bones && out_n < max_bones; i++) {
            int bid = kb->bones[i].bone_id;
            if (ca_find_bone_q(ka, bid) != NULL) continue;
            out_bone_ids[out_n] = bid;
            ca_qslerp(&out_quats_wxyz[4 * out_n], q_id, kb->bones[i].quat, t);
            out_n++;
        }
    }
    return out_n;
}

int custom_anim_set_key_face(CustomAnimClip *c, int key_idx,
                             const int *expr_slots, const float *expr_weights, int n_exprs,
                             int has_gaze, const float gaze4[4]) {
    if (!c || key_idx < 0 || key_idx >= c->count) return 0;
    CustomAnimKey *k = &c->keys[key_idx];
    free(k->exprs);
    k->exprs = NULL;
    k->n_exprs = 0;
    if (n_exprs > CUSTOM_ANIM_MAX_EXPRS) n_exprs = CUSTOM_ANIM_MAX_EXPRS;
    if (n_exprs > 0 && expr_slots && expr_weights) {
        k->exprs = (CustomAnimExpr *)malloc((size_t)n_exprs * sizeof(CustomAnimExpr));
        if (!k->exprs) return 0;
        for (int i = 0; i < n_exprs; i++) {
            k->exprs[i].slot = expr_slots[i];
            k->exprs[i].weight = ca_clampf(expr_weights[i], 0.0f, 1.0f);
        }
        k->n_exprs = n_exprs;
    }
    k->has_gaze = has_gaze ? 1 : 0;
    if (has_gaze && gaze4) memcpy(k->gaze, gaze4, 16);
    else memset(k->gaze, 0, 16);
    return 1;
}

int custom_anim_has_face_track(const CustomAnimClip *c) {
    if (!c) return 0;
    for (int i = 0; i < c->count; i++) {
        if (c->keys[i].n_exprs > 0 || c->keys[i].has_gaze) return 1;
    }
    return 0;
}

static float ca_find_expr_w(const CustomAnimKey *k, int slot) {
    for (int i = 0; i < k->n_exprs; i++) {
        if (k->exprs[i].slot == slot) return k->exprs[i].weight;
    }
    return 0.0f;
}

int custom_anim_eval_face(const CustomAnimClip *c, float time_sec,
                          int *out_slots, float *out_weights, int max_exprs,
                          int *out_has_gaze, float out_gaze4[4]) {
    if (out_has_gaze) *out_has_gaze = 0;
    if (out_gaze4) { out_gaze4[0] = out_gaze4[1] = out_gaze4[3] = 0.0f; out_gaze4[2] = 0.35f; }
    if (!c || c->count <= 0) return 0;

    float dur = c->duration_sec > 0.05f ? c->duration_sec : 0.05f;
    if (time_sec < 0.0f) time_sec = 0.0f;
    if (time_sec > dur) time_sec = dur;

    const CustomAnimKey *ka = &c->keys[0];
    const CustomAnimKey *kb = &c->keys[0];
    float u = 0.0f;

    if (c->count == 1) {
        ka = kb = &c->keys[0]; u = 0.0f;
    } else if (time_sec <= c->keys[0].time_sec) {
        if (c->loop_mode == CUSTOM_LOOP_WRAP && c->keys[0].time_sec > 1e-4f) {
            ka = &c->keys[c->count - 1]; kb = &c->keys[0];
            float span = (dur - ka->time_sec) + kb->time_sec;
            float elapsed = (dur - ka->time_sec) + time_sec;
            u = span > 1e-5f ? ca_clampf(elapsed / span, 0.0f, 1.0f) : 0.0f;
        } else { ka = kb = &c->keys[0]; u = 0.0f; }
    } else if (time_sec >= c->keys[c->count - 1].time_sec) {
        if (c->loop_mode == CUSTOM_LOOP_WRAP) {
            ka = &c->keys[c->count - 1]; kb = &c->keys[0];
            float span = (dur - ka->time_sec) + kb->time_sec;
            float elapsed = time_sec - ka->time_sec;
            u = span > 1e-5f ? ca_clampf(elapsed / span, 0.0f, 1.0f) : 0.0f;
        } else { ka = kb = &c->keys[c->count - 1]; u = 0.0f; }
    } else {
        for (int i = 0; i + 1 < c->count; i++) {
            if (time_sec >= c->keys[i].time_sec && time_sec <= c->keys[i + 1].time_sec) {
                ka = &c->keys[i]; kb = &c->keys[i + 1];
                float span = kb->time_sec - ka->time_sec;
                u = span > 1e-5f ? ca_clampf((time_sec - ka->time_sec) / span, 0.0f, 1.0f) : 0.0f;
                break;
            }
        }
    }

    float t = (ka == kb) ? 0.0f : ca_apply_easing(u, ka->easing, ka->bezier);
    int out_n = 0;
    for (int i = 0; i < ka->n_exprs && out_n < max_exprs; i++) {
        int sl = ka->exprs[i].slot;
        float wb = ca_find_expr_w(kb, sl);
        out_slots[out_n] = sl;
        out_weights[out_n] = ka->exprs[i].weight + (wb - ka->exprs[i].weight) * t;
        out_n++;
    }
    if (kb != ka) {
        for (int i = 0; i < kb->n_exprs && out_n < max_exprs; i++) {
            int sl = kb->exprs[i].slot;
            int seen = 0;
            for (int j = 0; j < ka->n_exprs; j++) if (ka->exprs[j].slot == sl) { seen = 1; break; }
            if (seen) continue;
            out_slots[out_n] = sl;
            out_weights[out_n] = kb->exprs[i].weight * t;
            out_n++;
        }
    }
    int gaze_active = (t <= 1e-4f) ? (ka->has_gaze != 0)
                    : (t >= 1.0f - 1e-4f ? (kb->has_gaze != 0) : (ka->has_gaze || kb->has_gaze));
    if (gaze_active) {
        if (out_has_gaze) *out_has_gaze = 1;
        if (out_gaze4) {
            float ga[4] = { ka->has_gaze ? ka->gaze[0] : 0.0f, ka->has_gaze ? ka->gaze[1] : 0.0f,
                            ka->has_gaze ? ka->gaze[2] : 0.35f, ka->has_gaze ? ka->gaze[3] : 0.0f };
            float gb[4] = { kb->has_gaze ? kb->gaze[0] : 0.0f, kb->has_gaze ? kb->gaze[1] : 0.0f,
                            kb->has_gaze ? kb->gaze[2] : 0.35f, kb->has_gaze ? kb->gaze[3] : 0.0f };
            for (int i = 0; i < 4; i++) out_gaze4[i] = ga[i] + (gb[i] - ga[i]) * t;
        }
    }
    return out_n;
}

/* -------------------------------------------------------------------------- */
/* Zero-dependency .adanim JSON serializer & deserializer                     */
/* -------------------------------------------------------------------------- */

static int ca_append(char *buf, size_t cap, size_t *pos, const char *s) {
    size_t l = strlen(s);
    if (*pos + l >= cap) return 0;
    memcpy(buf + *pos, s, l);
    *pos += l;
    buf[*pos] = '\0';
    return 1;
}

int custom_anim_serialize_json(const CustomAnimClip *c, char *out_buf, size_t cap) {
    if (!c || !out_buf || cap < 128) return -1;
    size_t pos = 0;
    out_buf[0] = '\0';
    char tmp[256];
    char safe_name[64];
    size_t sn = 0;
    for (size_t i = 0; c->name[i] && sn + 1 < sizeof safe_name; i++) {
        char ch = c->name[i];
        if (ch == '"' || ch == '\\' || (unsigned char)ch < 0x20) ch = '_';
        safe_name[sn++] = ch;
    }
    safe_name[sn] = '\0';

    int ver = custom_anim_has_face_track(c) ? 2 : 1;
    snprintf(tmp, sizeof tmp,
             "{\"format\":\"adanim\",\"version\":%d,\"name\":\"%s\",\"rig\":%d,"
             "\"fps\":%.2f,\"duration\":%.4f,\"loop\":%d,\"speed\":%.3f,\"keys\":[",
             ver, safe_name, c->rig_format, c->fps, c->duration_sec, c->loop_mode, c->speed);
    if (!ca_append(out_buf, cap, &pos, tmp)) return -1;

    for (int i = 0; i < c->count; i++) {
        const CustomAnimKey *k = &c->keys[i];
        snprintf(tmp, sizeof tmp,
                 "%s{\"t\":%.4f,\"e\":%d,\"bz\":[%.3f,%.3f,%.3f,%.3f],"
                 "\"h\":[%.5f,%.5f,%.5f],\"b\":[",
                 i > 0 ? "," : "", k->time_sec, k->easing,
                 k->bezier[0], k->bezier[1], k->bezier[2], k->bezier[3],
                 k->hips_pos[0], k->hips_pos[1], k->hips_pos[2]);
        if (!ca_append(out_buf, cap, &pos, tmp)) return -1;
        for (int j = 0; j < k->n_bones; j++) {
            snprintf(tmp, sizeof tmp, "%s[%d,%.5f,%.5f,%.5f,%.5f]",
                     j > 0 ? "," : "", k->bones[j].bone_id,
                     k->bones[j].quat[0], k->bones[j].quat[1],
                     k->bones[j].quat[2], k->bones[j].quat[3]);
            if (!ca_append(out_buf, cap, &pos, tmp)) return -1;
        }
        if (!ca_append(out_buf, cap, &pos, "]")) return -1;
        if (k->n_exprs > 0) {
            if (!ca_append(out_buf, cap, &pos, ",\"f\":[")) return -1;
            for (int j = 0; j < k->n_exprs; j++) {
                snprintf(tmp, sizeof tmp, "%s[%d,%.4f]", j > 0 ? "," : "", k->exprs[j].slot, k->exprs[j].weight);
                if (!ca_append(out_buf, cap, &pos, tmp)) return -1;
            }
            if (!ca_append(out_buf, cap, &pos, "]")) return -1;
        }
        if (k->has_gaze) {
            snprintf(tmp, sizeof tmp, ",\"g\":[%.4f,%.4f,%.4f,%.4f]",
                     k->gaze[0], k->gaze[1], k->gaze[2], k->gaze[3]);
            if (!ca_append(out_buf, cap, &pos, tmp)) return -1;
        }
        if (!ca_append(out_buf, cap, &pos, "}")) return -1;
    }
    if (!ca_append(out_buf, cap, &pos, "]}")) return -1;
    return (int)pos;
}

static const char *ca_skip_ws(const char *p) {
    while (p && *p && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
    return p;
}

static const char *ca_find_field(const char *start, const char *end, const char *key) {
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    size_t pl = strlen(pat);
    for (const char *p = start; p && p + pl < end; p++) {
        if (memcmp(p, pat, pl) == 0) {
            p = ca_skip_ws(p + pl);
            if (*p == ':') return ca_skip_ws(p + 1);
        }
    }
    return NULL;
}

static int ca_parse_float(const char *p, float *out, const char **next) {
    if (!p) return 0;
    p = ca_skip_ws(p);
    char *endp = NULL;
    float v = strtof(p, &endp);
    if (endp == p) return 0;
    *out = v;
    if (next) *next = endp;
    return 1;
}

int custom_anim_deserialize_json(CustomAnimClip *c, const char *json) {
    if (!c || !json) return 0;
    size_t jlen = strlen(json);
    const char *jend = json + jlen;
    if (!strstr(json, "\"adanim\"")) return 0;

    custom_anim_clear(c);
    const char *p;
    if ((p = ca_find_field(json, jend, "name")) != NULL && *p == '"') {
        p++;
        size_t ni = 0;
        while (*p && *p != '"' && ni + 1 < sizeof c->name) c->name[ni++] = *p++;
        c->name[ni] = '\0';
    }
    float fv = 0.0f;
    if ((p = ca_find_field(json, jend, "rig")) != NULL && ca_parse_float(p, &fv, NULL)) c->rig_format = (int)(fv + 0.5f);
    if ((p = ca_find_field(json, jend, "fps")) != NULL && ca_parse_float(p, &fv, NULL)) c->fps = ca_clampf(fv, 10.0f, 120.0f);
    if ((p = ca_find_field(json, jend, "duration")) != NULL && ca_parse_float(p, &fv, NULL)) c->duration_sec = ca_clampf(fv, 0.2f, 120.0f);
    if ((p = ca_find_field(json, jend, "loop")) != NULL && ca_parse_float(p, &fv, NULL)) c->loop_mode = (int)(fv + 0.5f);
    if ((p = ca_find_field(json, jend, "speed")) != NULL && ca_parse_float(p, &fv, NULL)) c->speed = ca_clampf(fv, 0.1f, 4.0f);

    const char *kp = ca_find_field(json, jend, "keys");
    if (!kp || *kp != '[') return 0;
    kp++;

    int ids[CUSTOM_ANIM_MAX_BONES];
    float qs[CUSTOM_ANIM_MAX_BONES * 4];
    while (kp < jend) {
        kp = ca_skip_ws(kp);
        if (*kp == ']' || *kp == '\0') break;
        if (*kp == ',') { kp++; continue; }
        if (*kp != '{') break;
        /* Find matching '}' for this keyframe object */
        const char *obj_start = kp;
        int depth = 0;
        while (kp < jend) {
            if (*kp == '{') depth++;
            else if (*kp == '}') { depth--; if (depth == 0) { kp++; break; } }
            kp++;
        }
        const char *obj_end = kp;

        float t_sec = 0.0f;
        int easing = CUSTOM_EASE_EASE_IN_OUT;
        float bez[4] = { 0.42f, 0.0f, 0.58f, 1.0f };
        float hips[3] = { 0.0f, 0.0f, 0.0f };
        if ((p = ca_find_field(obj_start, obj_end, "t")) != NULL) ca_parse_float(p, &t_sec, NULL);
        if ((p = ca_find_field(obj_start, obj_end, "e")) != NULL && ca_parse_float(p, &fv, NULL)) easing = (int)(fv + 0.5f);
        if ((p = ca_find_field(obj_start, obj_end, "bz")) != NULL && *p == '[') {
            p++;
            for (int k = 0; k < 4; k++) {
                if (ca_parse_float(p, &bez[k], &p)) { p = ca_skip_ws(p); if (*p == ',') p++; }
            }
        }
        if ((p = ca_find_field(obj_start, obj_end, "h")) != NULL && *p == '[') {
            p++;
            for (int k = 0; k < 3; k++) {
                if (ca_parse_float(p, &hips[k], &p)) { p = ca_skip_ws(p); if (*p == ',') p++; }
            }
        }
        int nb = 0;
        if ((p = ca_find_field(obj_start, obj_end, "b")) != NULL && *p == '[') {
            p++;
            while (p < obj_end && nb < CUSTOM_ANIM_MAX_BONES) {
                p = ca_skip_ws(p);
                if (*p == ']') break;
                if (*p == ',') { p++; continue; }
                if (*p != '[') break;
                p++;
                float bvals[5] = { 0.0f, 1.0f, 0.0f, 0.0f, 0.0f };
                int ok = 1;
                for (int k = 0; k < 5; k++) {
                    if (!ca_parse_float(p, &bvals[k], &p)) { ok = 0; break; }
                    p = ca_skip_ws(p);
                    if (*p == ',') p++;
                }
                while (p < obj_end && *p != ']') p++;
                if (*p == ']') p++;
                if (ok) {
                    ids[nb] = (int)(bvals[0] + (bvals[0] >= 0.0f ? 0.5f : -0.5f));
                    qs[4 * nb + 0] = bvals[1];
                    qs[4 * nb + 1] = bvals[2];
                    qs[4 * nb + 2] = bvals[3];
                    qs[4 * nb + 3] = bvals[4];
                    nb++;
                }
            }
        }
        int kidx = custom_anim_set_key(c, t_sec, easing, bez, hips, ids, qs, nb);
        if (kidx >= 0) {
            int eslots[CUSTOM_ANIM_MAX_EXPRS];
            float ewgts[CUSTOM_ANIM_MAX_EXPRS];
            int ne = 0, hg = 0;
            float gz[4] = { 0.0f, 0.0f, 0.35f, 0.0f };
            if ((p = ca_find_field(obj_start, obj_end, "f")) != NULL && *p == '[') {
                p++;
                while (p < obj_end && ne < CUSTOM_ANIM_MAX_EXPRS) {
                    p = ca_skip_ws(p);
                    if (*p == ']') break;
                    if (*p == ',') { p++; continue; }
                    if (*p != '[') break;
                    p++;
                    float sf = 0.0f, wf = 0.0f;
                    if (ca_parse_float(p, &sf, &p)) {
                        p = ca_skip_ws(p); if (*p == ',') p++;
                        if (ca_parse_float(p, &wf, &p)) {
                            eslots[ne] = (int)(sf + (sf >= 0.0f ? 0.5f : -0.5f));
                            ewgts[ne] = wf;
                            ne++;
                        }
                    }
                    while (p < obj_end && *p != ']') p++;
                    if (*p == ']') p++;
                }
            }
            if ((p = ca_find_field(obj_start, obj_end, "g")) != NULL && *p == '[') {
                p++;
                int ok_g = 1;
                for (int gi = 0; gi < 4; gi++) {
                    if (!ca_parse_float(p, &gz[gi], &p)) { ok_g = 0; break; }
                    p = ca_skip_ws(p); if (*p == ',') p++;
                }
                if (ok_g) hg = 1;
            }
            if (ne > 0 || hg) {
                custom_anim_set_key_face(c, kidx, eslots, ewgts, ne, hg, gz);
            }
        }
    }
    return c->count > 0 ? 1 : 0;
}

#endif /* CUSTOM_ANIM_IMPLEMENTATION */
