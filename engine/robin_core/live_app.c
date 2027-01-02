/* live_app.c: portable pure-C11 live character controller. */
#include "live_app.h"
#include "rmath.h"
#include <stdio.h>

#define ORBIT_RAD_PER_PX 0.006f
#define ZOOM_PER_NOTCH 0.08f
#define CAM_EASE_S 0.6
#define MOUTH_SYL_S 0.22
#define MOUTH_REST_S 0.30

static const char *const MOUTH_KEYS[5] = {
    "Fac_Mth_AaTalk", "Fac_Mth_Ee", "Fac_Mth_Ii", "Fac_Mth_Uu", "Fac_Mth_UuOo"
};
static const float VOWEL_W[5][5] = {
    {1.0f,0,0,0,0}, {0.55f,0.35f,0,0,0}, {0,0,0.9f,0,0}, {0.2f,0,0,0,0.9f}, {0,0,0,0.6f,0.4f}
};
static const char *const EYE_BONES[4] = {
    "Skn_L_Eye", "Skn_R_Eye", "Skn_L_Highlights", "Skn_R_Highlights"
};
static const char *const MOOD_KEYS[7] = {
    "calm", "warm", "cheerful", "serious", "urgent", "concerned", "surprised"
};

static double urand(uint32_t *r) { *r = *r * 1664525u + 1013904223u; return (double)(*r >> 8) / 16777216.0; }
static void set_err(char *e, size_t n, const char *m) { if (e && n) snprintf(e, n, "%s", m ? m : ""); }

static int idle_clip(const BodyPack *pk) {
    size_t len = 0; const char *v = body_setting(pk, "motion_preview.IDLE", &len);
    char nm[160] = "";
    if (v) {
        const char *q = memchr(v, '"', len), *e = q ? memchr(q + 1, '"', len - (size_t)(q + 1 - v)) : NULL;
        if (e && (size_t)(e - q - 1) < sizeof nm) { memcpy(nm, q + 1, (size_t)(e - q - 1)); nm[e - q - 1] = '\0'; }
    }
    return nm[0] ? body_find_clip(pk, nm) : -1;
}

static void live_place(LiveApp *a, BodyFrame *fr, int track_off) {
    float tm[3] = { fr->arm_world[12], fr->arm_world[13], fr->arm_world[14] };
    if (a->in_place) {
        const float *rl = a->pk->info->rest_loc;
        float t[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, rl[0],rl[1],rl[2],1 }, tmp[16];
        body_mat4_mul(tmp, a->pk->info->arm_parent, t);
        body_mat4_mul(fr->arm_world, tmp, a->pk->info->arm_rs);
    }
    fr->arm_world[14] -= a->ground;
    if (track_off) for (int k = 0; k < 3; k++) a->off[k] = tm[k] - fr->arm_world[12 + k];
}

static void frame_finish(const BodyPack *pk, BodyFrame *fr) { body_skin(pk, fr); body_attach_world(pk, fr); }

static void live_pre(LiveApp *a, const float *campos) {
    int direct_gaze_active = a->eye_gaze_lock || (a->t < a->look_ov_until) ||
        (fabsf(a->cur_look_yaw) > 1e-2f || fabsf(a->cur_look_pitch) > 1e-2f ||
         fabsf(a->cur_eye_yaw)  > 1e-2f || fabsf(a->cur_eye_pitch)  > 1e-2f);
    if (direct_gaze_active) {
        /* Sole-authority direct gaze in live_app.c: suspend motion_look_at to prevent double eye rotation */
        motion_look_at(a->m, NULL);
    } else if (a->look_cam && campos) {
        float p[3] = { campos[0] + a->off[0], campos[1] + a->off[1], campos[2] + a->off[2] };
        motion_look_at(a->m, p);
    }
    if (a->blinks && !a->manual_eye_shape_active && a->t + 1e-9 >= a->next_blink) {
        int r = motion_blink(a->m);
        a->next_blink = a->t + (r == 0 ? 2.5 + 4.0 * urand(&a->brng) : 0.5);
    }
    if (a->mouth_on) {
        double tau = a->t - a->mouth_t0, ph = fmod(tau < 0.0 ? 0.0 : tau, 5.0 * MOUTH_SYL_S + MOUTH_REST_S);
        memset(a->mval, 0, sizeof(float) * a->pk->n_shapes);
        if (ph < 5.0 * MOUTH_SYL_S) {
            int v = (int)(ph / MOUTH_SYL_S); if (v > 4) v = 4;
            double s = sin(M_PI * (ph - v * MOUTH_SYL_S) / MOUTH_SYL_S); float env = (float)(s * s);
            for (uint32_t i = 0; i < a->pk->n_shapes; i++)
                if (a->mkey[i] >= 0) a->mval[i] = VOWEL_W[v][a->mkey[i]] * env;
        }
        motion_mouth(a->m, a->mval, 1);
    }
}

static void live_out(LiveApp *a) {
    motion_step(a->m, 0.0, &a->fr);
    if (!a->pu || (!a->sq_on && !a->gl_on)) return;
    if (!a->full.chan && body_frame_init(&a->full, a->pk) != 0) return;
    pupil_step(a->pu, a->m, 0.0, &a->full);
    for (int k = 0; k < 4; k++) {
        int b = a->eye[k]; if (b < 0) continue;
        float *d = a->fr.chan + 10 * b; const float *s = a->full.chan + 10 * b;
        if (a->gl_on) memcpy(d + 3, s + 3, 16);
        if (a->sq_on) memcpy(d + 7, s + 7, 12);
    }
    body_pose(a->pk, &a->fr);
}

static void app_skirt(LiveApp *a, double dt) {
    SkirtTouch *show = a->sk_fore ? a->st_fore : a->sk_hand ? a->st_hand : NULL;
    SkirtTouch *both[2] = { a->st_hand, a->st_fore };
    if (dt > 0.0) for (int i = 0; i < 2; i++) {
        if (!both[i] || both[i] == show) continue;
        const uint32_t *pts; const float *disp;
        int n = skirt_touch_points(both[i], &pts, &disp);
        for (int k = 0; k < n; k++) memcpy(a->sk_save + 3*(size_t)k, a->fr.pos + 3*(size_t)pts[k], 12);
        skirt_touch_apply(both[i], a->pk, &a->fr, dt);
        for (int k = 0; k < n; k++) memcpy(a->fr.pos + 3*(size_t)pts[k], a->sk_save + 3*(size_t)k, 12);
    }
    if (show) skirt_touch_apply(show, a->pk, &a->fr, dt);
}

static void q_mul4(float out[4], const float a[4], const float b[4]) {
    float r[4] = {
        a[0]*b[0] - a[1]*b[1] - a[2]*b[2] - a[3]*b[3],
        a[0]*b[1] + a[1]*b[0] + a[2]*b[3] - a[3]*b[2],
        a[0]*b[2] - a[1]*b[3] + a[2]*b[0] + a[3]*b[1],
        a[0]*b[3] + a[1]*b[2] - a[2]*b[1] + a[3]*b[0]
    };
    float n = sqrtf(r[0]*r[0] + r[1]*r[1] + r[2]*r[2] + r[3]*r[3]);
    if (n > 1e-6f) { float s = 1.0f / n; for (int i = 0; i < 4; i++) out[i] = r[i] * s; }
    else { out[0] = 1.0f; out[1] = out[2] = out[3] = 0.0f; }
}

static void q_from_axis_ang(float q[4], const float ax[3], float ang) {
    float l = sqrtf(ax[0]*ax[0] + ax[1]*ax[1] + ax[2]*ax[2]);
    if (l < 1e-6f || fabsf(ang) < 1e-6f) { q[0] = 1.0f; q[1] = q[2] = q[3] = 0.0f; return; }
    float ha = 0.5f * ang, s = sinf(ha) / l;
    q[0] = cosf(ha); q[1] = ax[0]*s; q[2] = ax[1]*s; q[3] = ax[2]*s;
}

static void apply_direct_overlays(LiveApp *a, double dt) {
    if (!a || !a->pk) return;
    uint32_t nb = a->pk->n_bones;
    int touched = 0;

    if (a->has_bone_ov && a->bone_q_ov && a->bone_ov_used) {
        for (uint32_t b = 0; b < nb; b++) {
            if (!a->bone_ov_used[b]) continue;
            float *cq = a->fr.chan + 10 * b + 3;
            q_mul4(cq, cq, a->bone_q_ov + 4 * b);
            touched = 1;
        }
        if (fabsf(a->hips_pos_ov[0]) > 1e-5f || fabsf(a->hips_pos_ov[1]) > 1e-5f || fabsf(a->hips_pos_ov[2]) > 1e-5f) {
            int pb = body_find_bone(a->pk, "Bip001 Pelvis");
            if (pb < 0) pb = body_find_bone(a->pk, "Bip001");
            if (pb >= 0) {
                a->fr.chan[10 * pb + 0] += a->hips_pos_ov[0];
                a->fr.chan[10 * pb + 1] += a->hips_pos_ov[1];
                a->fr.chan[10 * pb + 2] += a->hips_pos_ov[2];
                touched = 1;
            }
        }
    }

    /* Sensitive eye tracking + smooth head turn + persistent manual eye gaze lock */
    {
        int gazing = a->eye_gaze_lock || (a->t < a->look_ov_until);
        float goal_hy = a->eye_gaze_lock ? (a->manual_eye_yaw * a->manual_eye_head_follow)
                                         : (gazing ? a->look_yaw_ov : 0.0f);
        float goal_hp = a->eye_gaze_lock ? (a->manual_eye_pitch * a->manual_eye_head_follow)
                                         : (gazing ? a->look_pitch_ov : 0.0f);
        float goal_ey = a->eye_gaze_lock ? a->manual_eye_yaw
                                         : (gazing ? a->look_yaw_ov : 0.0f);
        float goal_ep = a->eye_gaze_lock ? a->manual_eye_pitch
                                         : (gazing ? a->look_pitch_ov : 0.0f);
        double dte = r_clampd(dt, 0.001, 0.05);
        /* Asymmetric dynamics: head turns naturally (6.0) and eases back slowly (1.75); eyes dart fast (18.5) */
        float k_head = a->eye_gaze_lock ? 1.0f : (1.0f - expf((float)(-dte * (gazing ? 6.0 : 1.75))));
        float k_eye  = a->eye_gaze_lock ? 1.0f : (1.0f - expf((float)(-dte * (gazing ? 18.5 : 5.5))));
        a->cur_look_yaw   += (goal_hy - a->cur_look_yaw)   * k_head;
        a->cur_look_pitch += (goal_hp - a->cur_look_pitch) * k_head;
        a->cur_eye_yaw    += (goal_ey - a->cur_eye_yaw)    * k_eye;
        a->cur_eye_pitch  += (goal_ep - a->cur_eye_pitch)  * k_eye;
        float conv = a->eye_gaze_lock ? a->manual_eye_converge : 0.0f;
        if (fabsf(a->cur_look_yaw) > 1e-3f || fabsf(a->cur_look_pitch) > 1e-3f ||
            fabsf(a->cur_eye_yaw)  > 1e-3f || fabsf(a->cur_eye_pitch)  > 1e-3f ||
            fabsf(conv) > 1e-3f) {
            const float *M = a->view.cam;
            float cam_r[3] = { M[0], M[1], M[2] };
            float cam_u[3] = { M[4], M[5], M[6] };
            if (fabsf(a->cur_look_yaw) > 1e-3f || fabsf(a->cur_look_pitch) > 1e-3f) {
                const char *gaze_bones[2] = { "Bip001 Neck", "Bip001 Head" };
                const float gaze_w[2]     = { 0.25f,         0.48f };
                for (int gi = 0; gi < 2; gi++) {
                    int gb = body_find_bone(a->pk, gaze_bones[gi]);
                    if (gb < 0) continue;
                    float bw[16];
                    body_bone_world(a->pk, &a->fr, gb, bw);
                    float ax_y[3] = {
                        bw[0]*cam_u[0] + bw[1]*cam_u[1] + bw[2]*cam_u[2],
                        bw[4]*cam_u[0] + bw[5]*cam_u[1] + bw[6]*cam_u[2],
                        bw[8]*cam_u[0] + bw[9]*cam_u[1] + bw[10]*cam_u[2]
                    };
                    float ax_p[3] = {
                        bw[0]*cam_r[0] + bw[1]*cam_r[1] + bw[2]*cam_r[2],
                        bw[4]*cam_r[0] + bw[5]*cam_r[1] + bw[6]*cam_r[2],
                        bw[8]*cam_r[0] + bw[9]*cam_r[1] + bw[10]*cam_r[2]
                    };
                    float qy[4], qp[4];
                    q_from_axis_ang(qy, ax_y,  a->cur_look_yaw * gaze_w[gi]);
                    q_from_axis_ang(qp, ax_p, -a->cur_look_pitch * gaze_w[gi]);
                    float *cq = a->fr.chan + 10 * gb + 3;
                    q_mul4(cq, cq, qy);
                    q_mul4(cq, cq, qp);
                    touched = 1;
                }
            }
            /* Orbital-clamped direct eye tracking with forward anti-burial compensation.
             * Note: Skn_L/R_Highlights are children of Skn_L/R_Eye in Robin's rig, so only
             * drive the parent eye bones (avoiding double-rotation of highlights). Because
             * Hoyoverse-style iris cards pivot ~5.3 cm behind the cornea, large rotations
             * pull the card behind the sclera; clamp to an elliptical socket boundary and
             * compensate chordal Z-recession along the cornea forward axis. */
            if (fabsf(a->cur_eye_yaw) > 1e-3f || fabsf(a->cur_eye_pitch) > 1e-3f || fabsf(conv) > 1e-3f) {
                if (touched) body_pose(a->pk, &a->fr);
                const char *eye_bones[4] = { "Skn_L_Eye", "Skn_R_Eye", "Eye_L", "Eye_R" };
                for (int ei = 0; ei < 4; ei++) {
                    int eb = body_find_bone(a->pk, eye_bones[ei]);
                    if (eb < 0) continue;
                    int is_skn = (ei < 2);
                    int is_left = (ei == 0 || ei == 2);
                    /* Responsive initial gain with smooth tanh saturation into elliptical orbital bounds */
                    float max_y  = is_skn ? 0.092f : 0.240f;
                    float max_pu = is_skn ? 0.052f : 0.160f;
                    float max_pd = is_skn ? 0.055f : 0.160f;
                    float eye_in_yaw = a->cur_eye_yaw + (is_left ? -conv : conv);
                    float ey_y = max_y * tanhf(eye_in_yaw * (is_skn ? 2.2f : 1.4f));
                    float max_p = (a->cur_eye_pitch >= 0.0f) ? max_pu : max_pd;
                    float ey_p = max_p * tanhf(a->cur_eye_pitch * (is_skn ? 2.2f : 1.4f));
                    /* Elliptical orbital socket clamp so diagonal gazes never clip corners */
                    float nx = ey_y / max_y;
                    float ny = ey_p / max_p;
                    float rad = sqrtf(nx * nx + ny * ny);
                    if (rad > 1.0f) {
                        ey_y /= rad;
                        ey_p /= rad;
                    }
                    float bw[16];
                    body_bone_world(a->pk, &a->fr, eb, bw);
                    float ax_y[3] = {
                        bw[0]*cam_u[0] + bw[1]*cam_u[1] + bw[2]*cam_u[2],
                        bw[4]*cam_u[0] + bw[5]*cam_u[1] + bw[6]*cam_u[2],
                        bw[8]*cam_u[0] + bw[9]*cam_u[1] + bw[10]*cam_u[2]
                    };
                    float ax_p[3] = {
                        bw[0]*cam_r[0] + bw[1]*cam_r[1] + bw[2]*cam_r[2],
                        bw[4]*cam_r[0] + bw[5]*cam_r[1] + bw[6]*cam_r[2],
                        bw[8]*cam_r[0] + bw[9]*cam_r[1] + bw[10]*cam_r[2]
                    };
                    float qy[4], qp[4];
                    q_from_axis_ang(qy, ax_y,  ey_y);
                    q_from_axis_ang(qp, ax_p, -ey_p);
                    float *cq = a->fr.chan + 10 * eb + 3;
                    q_mul4(cq, cq, qy);
                    q_mul4(cq, cq, qp);
                    /* Camera-independent anti-burial forward compensation along cornea normal (+local X
                     * for Robin Skn_L/R_Eye) so the curved iris patch never sinks behind the sclera */
                    if (is_skn) {
                        const float R_iris = 0.053f;
                        float dz = R_iris * (1.0f - cosf(ey_y) * cosf(ey_p)) + 0.00035f * rad;
                        if (dz > 0.0022f) dz = 0.0022f;
                        float *ct = a->fr.chan + 10 * eb;
                        ct[0] += dz;
                    }
                    touched = 1;
                }
            }
        }
    }

    /* Apply granular facial shape-key overrides directly onto fr.chan (after motion/blink) */
    if (a->has_shape_ov && a->shape_ov && a->shape_ov_used) {
        uint32_t sh_base = a->pk->n_bones * 10;
        for (uint32_t s = 0; s < a->pk->n_shapes; s++) {
            if (!a->shape_ov_used[s]) continue;
            a->fr.chan[sh_base + s] = r_clampf(a->shape_ov[s], 0.0f, 1.2f);
        }
    }

    if (touched) {
        body_pose(a->pk, &a->fr);
        live_place(a, &a->fr, 0);
    }

    /* Step real-time XPBD/Verlet multi-body, soft-tissue & full-body muscle physics */
    if (a->phys.initialized && a->phys.enabled && dt > 0.0) {
        if (robin_phys_step(&a->phys, a->pk, &a->fr, dt)) {
            body_pose(a->pk, &a->fr);
            live_place(a, &a->fr, 0);
        }
    }
}

static void cam_put(LiveCam *c, const float x[5]) {
    c->o.yaw = x[0];
    c->o.pitch = x[1];
    c->o.zoom = r_clampf(x[2], -2.2f, 4.0f);
    c->o.pan[0] = x[3]; c->o.pan[1] = x[4];
}

static void cam_update_waist(LiveCam *c, double th, double aspect) {
    double df = c->o.dist_full, dc = c->o.dist_face, hb = c->top - c->sole;
    double zlo = c->sole + 0.50 * hb, zhi = c->top + 0.05 * hb;
    double asp = aspect > 0.0 ? aspect : 1.0;
    double dw = fmax((zhi - zlo) / (2.0 * th), c->fit_w / (0.9 * th * asp));
    c->zw = (dw > 0.0 && df > dc) ? r_clampf((float)(log(dw / df) / log(dc / df)), 0.0f, 1.0f) : 0.0f;
    double dist = (df > 0.0 && dc > 0.0) ? df * pow(dc / df, c->zw) : df;
    double k = (df > dc) ? (df - dist) / (df - dc) : 0.0;
    c->pw = (float)(0.5 * (zlo + zhi) - (c->o.center[2] + (c->o.face[2] - c->o.center[2]) * k));
}

static void cam_preset(LiveCam *c, double now, int which, double ease) {
    c->o.pan_world[0] = c->o.pan_world[1] = c->o.pan_world[2] = 0.0f;
    c->o.pan_world_active = 0;
    c->sp_rem[0] = c->sp_rem[1] = c->sp_rem[2] = 0.0f;
    c->sp_vel[0] = c->sp_vel[1] = c->sp_vel[2] = 0.0f;
    float cur[5] = { c->o.yaw, c->o.pitch, c->o.zoom, c->o.pan[0], c->o.pan[1] };
    float zc = 0.0f, ty = 0.0f, tp = 0.0f, pan_y = 0.0f;
    if (which == ROBIN_CAM_FACE) { zc = 1.0f; }
    else if (which == ROBIN_CAM_WAIST) { zc = r_clampf(c->zw, 0.0f, 1.0f); pan_y = (c->zw > 0.0f && c->zw < 1.0f) ? c->pw : 0.0f; }
    else if (which == ROBIN_CAM_BEHIND) { ty = (float)M_PI; }
    else if (which == 4) { ty = 1.5707963f; }                    /* Right side profile */
    else if (which == 5) { tp = 1.15f; zc = 0.15f; }             /* High overhead top-down */
    else if (which == 6) { tp = -0.82f; zc = 0.20f; }            /* Dramatic low-angle look-up */
    float to[5] = { ty, tp, zc, 0.0f, pan_y };
    to[0] = cur[0] + (float)remainder(to[0] - cur[0], 2.0 * M_PI);
    to[1] = cur[1] + (float)remainder(to[1] - cur[1], 2.0 * M_PI);
    if (ease <= 0.0) { cam_put(c, to); c->easing = 0; return; }
    memcpy(c->from, cur, sizeof cur); memcpy(c->to, to, sizeof to);
    c->t0 = now; c->dur = ease; c->easing = 1;
}

/* Analytical critically-damped spring (unconditionally stable at 30..240Hz, Sketchfab-style damping) */
static int cam_spring_active(const LiveCam *c) {
    return (fabsf(c->sp_rem[0]) + fabsf(c->sp_rem[1]) + fabsf(c->sp_rem[2]) +
            fabsf(c->sp_vel[0]) + fabsf(c->sp_vel[1]) + fabsf(c->sp_vel[2])) > 1e-5f;
}

static void cam_spring_step(LiveCam *c, double dt) {
    if (!c || dt <= 0.0 || !cam_spring_active(c)) return;
    const float w = 22.0f;
    float fdt = (float)r_clampd(dt, 0.0005, 0.05);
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
    if (applied[0] != 0.0f) c->o.yaw   = remainderf(c->o.yaw + applied[0], 2.0f * (float)M_PI);
    if (applied[1] != 0.0f) c->o.pitch = remainderf(c->o.pitch + applied[1], 2.0f * (float)M_PI);
    if (applied[2] != 0.0f) c->o.zoom  = r_clampf(c->o.zoom + applied[2], -2.2f, 4.0f);
}

static void cam_view(LiveCam *c, const BodyPack *pk, const BodyFrame *fr, double aspect, double dt, DrawView *v) {
    DrawOrbit o = c->o;
    float alpha = dt > 0.0 ? (float)(1.0 - exp(-dt / 0.5)) : 0.0f, tgt[3] = {0, 0, 0};
    if (c->follow && c->head >= 0 && fr) {
        float m[16]; body_bone_world(pk, fr, c->head, m);
        for (int k = 0; k < 3; k++) tgt[k] = m[12 + k] - c->head0[k];
    }
    float s = r_clampf(o.zoom, 0.0f, 1.0f);
    for (int k = 0; k < 3; k++) { c->fo[k] += (tgt[k] - c->fo[k]) * alpha; o.center[k] += c->fo[k]*s; o.face[k] += c->fo[k]*s; }
    draw_view_orbit(pk, &o, aspect, v);
    v->floor = 1;
}

/* ------------------------------------------------------------------------------------------ */
/* Public API */

int live_app_init(LiveApp *a, const BodyPack *pk, int in_place, int auto_blinks,
                  double aspect, char *err, size_t errlen) {
    BodyFrame fit = {0};
    memset(a, 0, sizeof *a);
    a->pk = pk; a->in_place = in_place; a->cam.head = -1;
    for (int k = 0; k < 4; k++) a->eye[k] = -1;

    MotionConfig cfg; motion_config_default(&cfg);
    if (!(a->m = motion_create(pk, &cfg, err, errlen))) goto fail;
    if (body_frame_init(&a->fr, pk) != 0 || body_frame_init(&fit, pk) != 0) { set_err(err, errlen, "out of memory"); goto fail; }

    MotionLimits lim; motion_limits(a->m, &lim);
    a->ground = (float)lim.ground_m;

    body_pose(pk, &fit); frame_finish(pk, &fit);
    DrawOrbit o = {0};
    if (draw_orbit_fit(pk, &fit, 1.0, &o) != 0) { set_err(err, errlen, "missing library camera or head bone"); goto fail; }
    a->sole = o.sole_z;

    int ic = idle_clip(pk);
    if (ic >= 0) body_sample(pk, ic, 0.0, fit.chan);
    body_pose(pk, &fit); live_place(a, &fit, 0); frame_finish(pk, &fit);

    double asp = aspect > 0.0 ? aspect : 1.0;
    draw_orbit_reset(&a->cam.o); draw_orbit_fit(pk, &fit, asp, &a->cam.o);
    a->cam.sole = a->cam.o.sole_z = a->sole;

    const float *A = fit.arm_world;
    double b[2] = { cos(a->cam.o.base_yaw), sin(a->cam.o.base_yaw) }, r[2] = { -b[1], b[0] }, mx = 0.0, mz = 0.0;
    a->top = -1e9f;
    for (uint32_t p = 0; p < pk->n_points; p++) {
        const float *q = fit.pos + 3 * (size_t)p;
        double wx = (double)A[0]*q[0] + (double)A[4]*q[1] + (double)A[8]*q[2] + A[12];
        double wy = (double)A[1]*q[0] + (double)A[5]*q[1] + (double)A[9]*q[2] + A[13];
        double wz = (double)A[2]*q[0] + (double)A[6]*q[1] + (double)A[10]*q[2] + A[14];
        if ((float)wz > a->top) a->top = (float)wz;
        double ax = fabs((wx - a->cam.o.center[0])*r[0] + (wy - a->cam.o.center[1])*r[1]), az = fabs(wz - a->cam.o.center[2]);
        if (ax > mx) mx = ax; if (az > mz) mz = az;
    }
    a->cam.top = a->top; a->cam.fit_w = (float)mx; a->cam.fit_h = (float)mz;

    DrawView tv; draw_view_orbit(pk, &a->cam.o, asp, &tv);
    double th = tv.tan_half_y > 0.0f ? tv.tan_half_y : 0.2, ky = 1.0 / (0.9 * th), kx = ky / asp;
    double d_rem = (double)a->cam.o.dist_full - fmax(mz * ky, mx * kx);
    a->cam.fit_d = d_rem > 0.0 ? (float)d_rem : 0.0f;
    cam_update_waist(&a->cam, th, asp);

    a->cam.head = body_find_bone(pk, "Bip001 Head");
    if (a->cam.head < 0) a->cam.head = body_find_bone(pk, "Head");
    if (a->cam.head < 0) a->cam.head = body_find_bone(pk, "head");
    if (a->cam.head >= 0) { float m[16]; body_bone_world(pk, &fit, a->cam.head, m); memcpy(a->cam.head0, m + 12, 12); }
    body_frame_free(&fit);

    a->mkey = malloc(sizeof(int) * (pk->n_shapes + 1));
    a->mval = calloc(pk->n_shapes + 1, sizeof(float));
    a->face = malloc(sizeof(int) * (pk->n_clips + 1));
    if (!a->mkey || !a->mval || !a->face) { set_err(err, errlen, "out of memory"); goto fail; }
    for (uint32_t s = 0; s < pk->n_shapes; s++) {
        a->mkey[s] = -1;
        for (int k = 0; k < 5; k++) if (strcmp(body_str(pk, pk->shapes[s].name), MOUTH_KEYS[k]) == 0) a->mkey[s] = k;
    }
    for (uint32_t c = 0; c < pk->n_clips; c++) {
        const char *cn = body_str(pk, pk->clips[c].name);
        if (strncmp(cn, "Robin_Ani_Gal_Facial_", 21) == 0 || strstr(cn, "_Facial_") != NULL) a->face[a->n_face++] = (int)c;
    }
    a->face_cur = a->n_face;

    a->brng = cfg.seed * 2654435761u + 777u;
    a->next_blink = 1.5 + 2.0 * urand(&a->brng);
    a->blinks = auto_blinks ? 1 : 0; a->look_cam = 1;

    char e[256];
    if ((a->pu = pupil_create(pk, a->m, 1, 1, e, sizeof e)) != NULL) {
        for (int k = 0; k < 4; k++) a->eye[k] = body_find_bone(pk, EYE_BONES[k]);
        a->pu_all = 1;
    }
    if ((a->st_hand = skirt_touch_create(pk, e, sizeof e)) != NULL) {
        a->sk_hand = 1;
        a->st_fore = skirt_touch_create(pk, e, sizeof e);
        if (a->st_fore && skirt_touch_forearm(a->st_fore, 1) != 0) { skirt_touch_free(a->st_fore); a->st_fore = NULL; }
        if (a->st_fore) a->sk_fore = 1;
    }
    const uint32_t *pts; const float *disp;
    int n_sk = a->st_hand ? skirt_touch_points(a->st_hand, &pts, &disp) : 0;
    if (a->st_fore) { int nf = skirt_touch_points(a->st_fore, &pts, &disp); if (nf > n_sk) n_sk = nf; }
    if (!(a->sk_save = malloc(sizeof(float) * 3 * (size_t)(n_sk + 1)))) { set_err(err, errlen, "out of memory"); goto fail; }

    a->bone_q_ov = calloc((size_t)(pk->n_bones + 1) * 4, sizeof(float));
    a->bone_ov_used = calloc((size_t)(pk->n_bones + 1), sizeof(uint8_t));
    a->shape_ov = calloc((size_t)(pk->n_shapes + 1), sizeof(float));
    a->shape_ov_used = calloc((size_t)(pk->n_shapes + 1), sizeof(uint8_t));
    a->manual_eye_head_follow = 0.35f;
    a->raw_clip_idx = -1;
    if (!a->bone_q_ov || !a->bone_ov_used || !a->shape_ov || !a->shape_ov_used) {
        set_err(err, errlen, "out of memory"); goto fail;
    }
    for (uint32_t b = 0; b < pk->n_bones; b++) a->bone_q_ov[b * 4] = 1.0f;
    if (robin_phys_init(&a->phys, pk) != 0) { set_err(err, errlen, "out of memory"); goto fail; }

    live_out(a); live_place(a, &a->fr, 1); frame_finish(pk, &a->fr);
    cam_view(&a->cam, pk, &a->fr, asp, 0.0, &a->view);
    a->th = a->view.tan_half_y; a->view.time = (float)a->t;
    a->dirty = a->repose = a->pose_dirty = 1;
    return 0;
fail:
    body_frame_free(&fit); live_app_free(a);
    return -1;
}

void live_app_free(LiveApp *a) {
    if (!a) return;
    skirt_touch_free(a->st_hand); skirt_touch_free(a->st_fore); free(a->sk_save);
    pupil_destroy(a->pu); if (a->m) motion_destroy(a->m);
    body_frame_free(&a->fr); body_frame_free(&a->full);
    free(a->mkey); free(a->mval); free(a->face);
    robin_phys_free(&a->phys);
    free(a->bone_q_ov); free(a->bone_ov_used);
    free(a->shape_ov); free(a->shape_ov_used);
    memset(a, 0, sizeof *a);
}

void live_app_resize(LiveApp *a, double aspect) {
    if (!a || !a->pk) return;
    double asp = aspect > 0.0 ? aspect : 1.0;
    DrawOrbit t = a->cam.o; draw_orbit_reset(&t);
    DrawView v; draw_view_orbit(a->pk, &t, asp, &v);
    double th = v.tan_half_y > 0.0f ? v.tan_half_y : 0.2, ky = 1.0 / (0.9 * th), kx = ky / asp;
    a->cam.o.dist_full = (float)(a->cam.fit_d + fmax(a->cam.fit_h * ky, a->cam.fit_w * kx));
    a->cam.o.dist_face = (float)(0.16 / (th * fmin(1.0, asp)));
    cam_update_waist(&a->cam, th, asp);
    a->dirty = 1;
}

int live_app_step(LiveApp *a, double dt, double aspect) {
    if (!a || !a->pk || !a->m) return 0;
    double clamped = r_clampd(dt, 0.0, 0.25);
    a->cam_t += clamped;
    int sp_act = cam_spring_active(&a->cam);
    if (a->paused && !a->dirty && !a->cam.easing && !sp_act && !a->repose && !a->phys.active) return 0;

    double motion_dt = a->paused ? 0.0 : clamped, asp = aspect > 0.0 ? aspect : 1.0;
    if (a->cam.easing) {
        double u = (a->cam_t - a->cam.t0) / a->cam.dur;
        if (u >= 1.0) { cam_put(&a->cam, a->cam.to); a->cam.easing = 0; }
        else {
            if (u < 0.0) u = 0.0;
            float s = (float)(u * u * (3.0 - 2.0 * u)), x[5];
            for (int i = 0; i < 5; i++) x[i] = a->cam.from[i] + (a->cam.to[i] - a->cam.from[i]) * s;
            cam_put(&a->cam, x);
        }
    } else if (sp_act) {
        cam_spring_step(&a->cam, clamped);
    }
    DrawView v; cam_view(&a->cam, a->pk, &a->fr, asp, motion_dt, &v);
    a->th = v.tan_half_y;

    int need_pose = (motion_dt > 0.0) || a->repose || a->phys.active;
    if (a->raw_clip_idx >= 0 && (uint32_t)a->raw_clip_idx < a->pk->n_clips) {
        const BodyClip *cl = &a->pk->clips[a->raw_clip_idx];
        double fps = cl->fps > 1.0f ? (double)cl->fps : 30.0;
        double dur = cl->n_frames > 1 ? (double)(cl->n_frames - 1) / fps : 1.0;
        if (motion_dt > 0.0) {
            a->raw_clip_t += motion_dt;
            if (a->raw_clip_t >= dur) {
                if (a->raw_clip_loop) a->raw_clip_t = fmod(a->raw_clip_t, dur > 0.01 ? dur : 1.0);
                else { a->raw_clip_idx = -1; }
            }
        }
        if (a->raw_clip_idx >= 0) {
            body_sample(a->pk, a->raw_clip_idx, a->raw_clip_t * fps, a->fr.chan);
            body_pose(a->pk, &a->fr);
            live_place(a, &a->fr, 1);
            a->steps++; a->t += motion_dt;
            apply_direct_overlays(a, clamped);
            need_pose = 1;
        }
    } else if (motion_dt > 0.0) {
        live_pre(a, v.cam + 12);
        if (a->pu_all) { pupil_step(a->pu, a->m, motion_dt, NULL); live_out(a); }
        else pupil_step(a->pu, a->m, motion_dt, &a->fr);
        a->steps++; a->t += motion_dt;
        live_place(a, &a->fr, 1);
        apply_direct_overlays(a, clamped);
    } else if (a->repose || a->phys.active) {
        live_out(a); live_place(a, &a->fr, 1);
        apply_direct_overlays(a, clamped);
    }
    a->repose = 0;
    if (need_pose) {
        frame_finish(a->pk, &a->fr);
        robin_phys_enforce_skirt_clearance(&a->phys, a->pk, &a->fr);
        app_skirt(a, motion_dt);
    }
    a->pose_dirty = need_pose;
    v.time = (float)a->t; a->view = v; a->dirty = 0;
    return 1;
}

void live_app_orbit_delta(LiveApp *a, float dx_px, float dy_px) {
    if (!a) return;
    a->cam.easing = 0;
    /* Flip horizontal drag sign seamlessly when orbited upside-down (cos(pitch) < 0) */
    float h_sign = (cosf(a->cam.o.pitch) >= 0.0f) ? 1.0f : -1.0f;
    float dyaw = -h_sign * dx_px * ORBIT_RAD_PER_PX;
    float dpit = dy_px * ORBIT_RAD_PER_PX;
    /* 55% immediate response + 45% critically-damped spring inertia for silky Sketchfab feel */
    a->cam.o.yaw   = remainderf(a->cam.o.yaw + dyaw * 0.55f, 2.0f * (float)M_PI);
    a->cam.o.pitch = remainderf(a->cam.o.pitch + dpit * 0.55f, 2.0f * (float)M_PI);
    a->cam.sp_rem[0] = r_clampf(a->cam.sp_rem[0] + dyaw * 0.45f, -3.14f, 3.14f);
    a->cam.sp_rem[1] = r_clampf(a->cam.sp_rem[1] + dpit * 0.45f, -3.14f, 3.14f);
    a->dirty = 1;
}

void live_app_pan_delta(LiveApp *a, float dx_px, float dy_px, int viewport_h) {
    if (!a) return;
    DrawOrbit *o = &a->cam.o; a->cam.easing = 0;
    float z = r_clampf(o->zoom, -2.2f, 4.0f);
    float dist = o->dist_full * powf(o->dist_face / fmaxf(o->dist_full, 0.2f), z);
    if (dist < 0.025f) dist = 0.025f;
    float mpp = 2.0f * dist * (a->th > 0.0f ? a->th : 0.2f) / (float)(viewport_h > 0 ? viewport_h : 1);
    float p = o->pitch, yw = o->base_yaw + o->yaw;
    float cp = cosf(p), sp = sinf(p), cy = cosf(yw), sy = sinf(yw);
    float rt[3] = { -sy, cy, 0.0f };
    float up[3] = { -cy * sp, -sy * sp, cp };
    if (!o->pan_world_active) {
        double pan_mag = hypot((double)o->pan[0], (double)o->pan[1]);
        double face_w = r_clampd(z, 0.0, 1.0) * r_clampd(1.0 - pan_mag * 2.5, 0.0, 1.0);
        for (int k = 0; k < 3; k++) {
            o->pan_world[k] = (float)((o->face[k] - o->center[k]) * face_w)
                            + rt[k] * o->pan[0] + up[k] * o->pan[1];
        }
        o->pan_world_active = 1;
    }
    float sx = -dx_px * mpp, sy_p = dy_px * mpp;
    for (int k = 0; k < 3; k++) {
        o->pan_world[k] = r_clampf(o->pan_world[k] + rt[k] * sx + up[k] * sy_p, -20.0f, 20.0f);
    }
    o->pan[0] = r_clampf(o->pan[0] + sx, -20.0f, 20.0f);
    o->pan[1] = r_clampf(o->pan[1] + sy_p, -20.0f, 20.0f);
    a->dirty = 1;
}

void live_app_zoom_delta(LiveApp *a, float notches) {
    if (!a) return;
    a->cam.easing = 0;
    float dz = notches * ZOOM_PER_NOTCH;
    a->cam.o.zoom = r_clampf(a->cam.o.zoom + dz * 0.55f, -2.2f, 4.0f);
    a->cam.sp_rem[2] = r_clampf(a->cam.sp_rem[2] + dz * 0.45f, -2.0f, 2.0f);
    a->dirty = 1;
}

void live_app_preset(LiveApp *a, int p) {
    if (!a || p < 0 || p > 6) return;
    cam_preset(&a->cam, a->cam_t, p, CAM_EASE_S); a->dirty = 1;
}

void live_app_mood(LiveApp *a, int m) {
    if (!a || !a->m || m < 0 || m > 6) return;
    a->raw_clip_idx = -1;
    motion_request_mood(a->m, MOOD_KEYS[m], 2.0); a->dirty = 1;
}

void live_app_gesture_play(LiveApp *a, int hold) {
    if (!a || !a->m || motion_set_count(a->m) <= 0) return;
    a->raw_clip_idx = -1;
    motion_request(a->m, motion_set_name(a->m, a->sel), hold ? -1.0 : 2.0); a->dirty = 1;
}

void live_app_play_raw_clip(LiveApp *a, int clip_idx, int loop) {
    if (!a || !a->pk) return;
    if (clip_idx < 0 || (uint32_t)clip_idx >= a->pk->n_clips) {
        a->raw_clip_idx = -1;
        if (a->m) motion_idle(a->m);
    } else {
        a->raw_clip_idx = clip_idx;
        a->raw_clip_t = 0.0;
        a->raw_clip_loop = loop ? 1 : 0;
    }
    a->repose = 1; a->dirty = 1;
}

void live_app_add_bone_world_rot(LiveApp *a, int bone_idx, const float axis_world[3], float angle_rad) {
    if (!a || !a->pk || !a->bone_q_ov || !a->bone_ov_used) return;
    if (bone_idx < 0 || (uint32_t)bone_idx >= a->pk->n_bones) return;
    if (fabsf(angle_rad) < 1e-5f) return;
    float bw[16];
    body_bone_world(a->pk, &a->fr, bone_idx, bw);
    /* Project world rotation axis into bone's local orthonormal frame via R^T * axis_w */
    float ax_loc[3] = {
        bw[0]*axis_world[0] + bw[1]*axis_world[1] + bw[2]*axis_world[2],
        bw[4]*axis_world[0] + bw[5]*axis_world[1] + bw[6]*axis_world[2],
        bw[8]*axis_world[0] + bw[9]*axis_world[1] + bw[10]*axis_world[2]
    };
    float dq[4];
    q_from_axis_ang(dq, ax_loc, angle_rad);
    float *ov = a->bone_q_ov + 4 * bone_idx;
    q_mul4(ov, ov, dq);
    a->bone_ov_used[bone_idx] = 1;
    a->has_bone_ov = 1;
    a->repose = 1;
    a->dirty = 1;
}

void live_app_add_spring_impulse(LiveApp *a, int bone_idx, const float axis_world[3], float vel_rad_s, float disp_rad) {
    (void)disp_rad;
    if (!a || !a->pk || !a->phys.initialized) return;
    if (bone_idx < 0 || (uint32_t)bone_idx >= a->pk->n_bones) return;
    if (bone_idx == a->phys.head.head_bone || bone_idx == a->phys.head.neck_bone) {
        robin_phys_impulse_head_world(&a->phys, a->pk, &a->fr, axis_world, vel_rad_s);
    } else if (a->phys.bone_to_node && a->phys.bone_to_node[bone_idx] >= 0) {
        /* Convert angular impulse around axis_world into tangential velocity impulse at bone tip */
        float bw[16];
        body_bone_world(a->pk, &a->fr, bone_idx, bw);
        float tip_dir[3] = { bw[4], bw[5], bw[6] };
        float imp_w[3];
        rphys_v3cross(imp_w, axis_world, tip_dir);
        for (int k = 0; k < 3; k++) imp_w[k] *= vel_rad_s * 0.22f;
        robin_phys_impulse_chain_world(&a->phys, &a->fr, bone_idx, imp_w);
    } else {
        /* Route core body pokes into nearby soft-body nodes */
        float imp_w[3] = { axis_world[1] * vel_rad_s * 0.12f, -axis_world[0] * vel_rad_s * 0.12f, vel_rad_s * 0.08f };
        robin_phys_impulse_soft_world(&a->phys, &a->fr, RPHYS_BREAST_L, imp_w);
        robin_phys_impulse_soft_world(&a->phys, &a->fr, RPHYS_BREAST_R, imp_w);
    }
    a->repose = 1;
    a->dirty = 1;
}

void live_app_set_gyro(LiveApp *a, float gx, float gy) {
    if (!a || !a->phys.initialized) return;
    robin_phys_set_gyro(&a->phys, gx, gy);
    a->dirty = 1;
}

void live_app_set_look(LiveApp *a, float yaw_rad, float pitch_rad) {
    if (!a) return;
    if (fabsf(yaw_rad) < 1e-3f && fabsf(pitch_rad) < 1e-3f) {
        a->look_ov_until = 0.0;
        a->look_yaw_ov = 0.0f;
        a->look_pitch_ov = 0.0f;
    } else {
        a->look_yaw_ov   = (yaw_rad   > 0.72f ? 0.72f : (yaw_rad   < -0.72f ? -0.72f : yaw_rad));
        a->look_pitch_ov = (pitch_rad > 0.48f ? 0.48f : (pitch_rad < -0.48f ? -0.48f : pitch_rad));
        a->look_ov_until = a->t + 3.6;
    }
    a->dirty = 1;
}

void live_app_set_physics(LiveApp *a, int enabled) {
    if (!a || !a->phys.initialized) return;
    a->phys.enabled = enabled ? 1 : 0;
    a->phys.state.enabled = a->phys.enabled;
    a->repose = 1;
    a->dirty = 1;
}

void live_app_phys_impulse_soft(LiveApp *a, int soft_idx, const float imp_world[3]) {
    if (!a || !a->phys.initialized) return;
    robin_phys_impulse_soft_world(&a->phys, &a->fr, soft_idx, imp_world);
    a->repose = 1;
    a->dirty = 1;
}

void live_app_phys_impulse_head(LiveApp *a, const float axis_world[3], float omega_rad_s) {
    if (!a || !a->phys.initialized) return;
    robin_phys_impulse_head_world(&a->phys, a->pk, &a->fr, axis_world, omega_rad_s);
    a->repose = 1;
    a->dirty = 1;
}

void live_app_phys_impulse_chain(LiveApp *a, int bone_idx, const float imp_world[3]) {
    if (!a || !a->phys.initialized) return;
    robin_phys_impulse_chain_world(&a->phys, &a->fr, bone_idx, imp_world);
    a->repose = 1;
    a->dirty = 1;
}

void live_app_phys_swipe(LiveApp *a, const float vel_world[3]) {
    if (!a || !a->phys.initialized) return;
    robin_phys_swipe_world(&a->phys, a->pk, &a->fr, vel_world);
    a->repose = 1;
    a->dirty = 1;
}

void live_app_set_skirt_hold(LiveApp *a, int active, const float anchor_arm[3],
                             const float pull_arm[3], float radius) {
    if (!a) return;
    if (a->st_hand) skirt_touch_set_hold(a->st_hand, active, anchor_arm, pull_arm, radius);
    if (a->st_fore) skirt_touch_set_hold(a->st_fore, active, anchor_arm, pull_arm, radius);
    a->repose = 1;
    a->dirty = 1;
}

void live_app_clear_bone_overrides(LiveApp *a) {
    if (!a || !a->pk) return;
    if (a->bone_q_ov) {
        for (uint32_t b = 0; b < a->pk->n_bones; b++) {
            a->bone_q_ov[4 * b + 0] = 1.0f;
            a->bone_q_ov[4 * b + 1] = a->bone_q_ov[4 * b + 2] = a->bone_q_ov[4 * b + 3] = 0.0f;
        }
    }
    if (a->bone_ov_used) memset(a->bone_ov_used, 0, a->pk->n_bones);
    a->hips_pos_ov[0] = a->hips_pos_ov[1] = a->hips_pos_ov[2] = 0.0f;
    a->has_bone_ov = 0;
    a->repose = 1;
    a->dirty = 1;
}

void live_app_repose_now(LiveApp *a) {
    if (!a || !a->pk || !a->m) return;
    if (a->raw_clip_idx >= 0 && (uint32_t)a->raw_clip_idx < a->pk->n_clips) {
        const BodyClip *cl = &a->pk->clips[a->raw_clip_idx];
        double fps = cl->fps > 1.0f ? (double)cl->fps : 30.0;
        body_sample(a->pk, a->raw_clip_idx, a->raw_clip_t * fps, a->fr.chan);
        body_pose(a->pk, &a->fr);
        live_place(a, &a->fr, 0);
    } else {
        live_out(a);
        live_place(a, &a->fr, 0);
    }
    apply_direct_overlays(a, 0.0);
    frame_finish(a->pk, &a->fr);
    robin_phys_enforce_skirt_clearance(&a->phys, a->pk, &a->fr);
}

void live_app_key(LiveApp *a, int key, int shift_down) {
    if (!a || !a->m) return;
    int nset = motion_set_count(a->m);
    switch (key) {
    case ROBIN_KEY_ESC: a->closed = 1; return;
    case ROBIN_KEY_LEFT: case ROBIN_KEY_RIGHT:
        if (nset > 0) a->sel = ((a->sel + (key == ROBIN_KEY_RIGHT ? 1 : -1)) % nset + nset) % nset; break;
    case ROBIN_KEY_ENTER: case ROBIN_KEY_G:
        if (nset > 0) motion_request(a->m, motion_set_name(a->m, a->sel), shift_down ? -1.0 : 2.0); break;
    case ROBIN_KEY_U: motion_release(a->m); break;
    case ROBIN_KEY_SPACE: case ROBIN_KEY_P: a->paused = !a->paused; break;
    case ROBIN_KEY_H: case ROBIN_KEY_J:
        if (!(key == ROBIN_KEY_H ? a->st_hand : a->st_fore)) break;
        if (key == ROBIN_KEY_H) { a->sk_hand = !a->sk_hand; a->sk_fore = a->sk_fore && a->sk_hand; }
        else { a->sk_fore = !a->sk_fore; a->sk_hand = a->sk_hand || a->sk_fore; }
        a->repose = 1; break;
    case ROBIN_KEY_K: case ROBIN_KEY_O:
        if (!a->pu_all) break;
        a->sq_on ^= (key == ROBIN_KEY_K); a->gl_on ^= (key == ROBIN_KEY_O); a->repose = 1; break;
    case ROBIN_KEY_1: case ROBIN_KEY_2: case ROBIN_KEY_3: case ROBIN_KEY_4:
    case ROBIN_KEY_5: case ROBIN_KEY_6: case ROBIN_KEY_7:
        motion_request_mood(a->m, MOOD_KEYS[key - ROBIN_KEY_1], 2.0); break;
    case ROBIN_KEY_BACKSPACE: case ROBIN_KEY_X: motion_interrupt(a->m); break;
    case ROBIN_KEY_I: motion_idle(a->m); break;
    case ROBIN_KEY_L: a->look_cam = !a->look_cam; if (!a->look_cam) motion_look_at(a->m, NULL); break;
    case ROBIN_KEY_B: motion_blink(a->m); break;
    case ROBIN_KEY_A: a->blinks = !a->blinks; a->next_blink = a->t + 1.0; break;
    case ROBIN_KEY_F:
        if (a->n_face) {
            a->face_cur = (a->face_cur + 1) % (a->n_face + 1);
            motion_face(a->m, a->face_cur < a->n_face ? body_str(a->pk, a->pk->clips[a->face[a->face_cur]].name) : NULL, -1, -1);
        } break;
    case ROBIN_KEY_M: a->mouth_on = !a->mouth_on; a->mouth_t0 = a->t; if (!a->mouth_on) motion_mouth(a->m, NULL, 0); break;
    case ROBIN_KEY_T: a->cam.follow = !a->cam.follow; break;
    case ROBIN_KEY_F1: case ROBIN_KEY_F2: case ROBIN_KEY_F3: case ROBIN_KEY_F4:
        cam_preset(&a->cam, a->cam_t, key - ROBIN_KEY_F1, CAM_EASE_S); break;
    case ROBIN_KEY_HOME: case ROBIN_KEY_R: case ROBIN_KEY_0: draw_orbit_reset(&a->cam.o); a->cam.easing = 0; break;
    default: return;
    }
    a->dirty = 1;
}

void live_app_status_text(const LiveApp *a, char *buf, size_t cap) {
    static const char *const PH[5] = {"idle", "start", "loop", "end", "once"};
    if (!buf || !cap) return;
    if (!a || !a->m) { buf[0] = '\0'; return; }
    MotionStatus st; motion_status(a->m, &st);
    const char *raw_fn = a->face_cur < a->n_face ? body_str(a->pk, a->pk->clips[a->face[a->face_cur]].name) : NULL;
    const char *fn = "off";
    if (raw_fn) {
        const char *tag = strstr(raw_fn, "_Facial_");
        fn = tag ? (tag + 8) : raw_fn;
    }
    snprintf(buf, cap,
             "AnyDoll live%s | skirt hand %s, forearm %s | eye squash %s, glance %s | %s %s | next: %s | look %s | blinks %s | follow %s | face %s%s",
             a->paused ? " - PAUSED" : "", a->sk_hand ? "on" : "off", a->sk_fore ? "on" : "off",
             a->sq_on ? "on" : "off", a->gl_on ? "on" : "off",
             st.set[0] ? st.set : "idle", (st.phase >= 0 && st.phase < 5) ? PH[st.phase] : "?",
             live_app_selected_gesture(a), a->look_cam ? "on" : "off", a->blinks ? "auto" : "off",
             a->cam.follow ? "on" : "off", fn, a->mouth_on ? " | mouth test" : "");
}

int live_app_gesture_count(const LiveApp *a) { return (a && a->m) ? motion_set_count(a->m) : 0; }
const char *live_app_gesture_name(const LiveApp *a, int idx) {
    if (!a || !a->m) return "";
    int n = motion_set_count(a->m);
    return (idx >= 0 && idx < n) ? motion_set_name(a->m, idx) : "";
}
const char *live_app_selected_gesture(const LiveApp *a) { return live_app_gesture_name(a, a ? a->sel : 0); }
void live_app_select_gesture(LiveApp *a, int idx) {
    if (!a || !a->m) return;
    int n = motion_set_count(a->m); if (n <= 0) return;
    a->sel = ((idx % n) + n) % n; a->dirty = 1;
}

void live_app_set_shape_override(LiveApp *a, int shape_idx, float weight) {
    if (!a || !a->pk || !a->shape_ov || !a->shape_ov_used) return;
    if (shape_idx < 0 || (uint32_t)shape_idx >= a->pk->n_shapes) return;
    float w = r_clampf(weight, 0.0f, 1.2f);
    if (w <= 1e-4f) {
        a->shape_ov[shape_idx] = 0.0f;
        a->shape_ov_used[shape_idx] = 0;
    } else {
        a->shape_ov[shape_idx] = w;
        a->shape_ov_used[shape_idx] = 1;
    }
    int any = 0;
    for (uint32_t s = 0; s < a->pk->n_shapes; s++) {
        if (a->shape_ov_used[s]) { any = 1; break; }
    }
    a->has_shape_ov = any;
    a->repose = 1; a->dirty = 1;
}

void live_app_clear_shape_overrides(LiveApp *a) {
    if (!a || !a->pk) return;
    if (a->shape_ov) memset(a->shape_ov, 0, sizeof(float) * a->pk->n_shapes);
    if (a->shape_ov_used) memset(a->shape_ov_used, 0, sizeof(uint8_t) * a->pk->n_shapes);
    a->has_shape_ov = 0;
    a->manual_eye_shape_active = 0;
    a->repose = 1; a->dirty = 1;
}

void live_app_set_eye_gaze(LiveApp *a, int lock, float yaw_rad, float pitch_rad,
                           float head_follow, float converge) {
    if (!a) return;
    a->eye_gaze_lock = lock ? 1 : 0;
    a->manual_eye_yaw = r_clampf(yaw_rad, -0.75f, 0.75f);
    a->manual_eye_pitch = r_clampf(pitch_rad, -0.45f, 0.45f);
    a->manual_eye_head_follow = r_clampf(head_follow, 0.0f, 1.0f);
    a->manual_eye_converge = r_clampf(converge, -0.35f, 0.35f);
    a->repose = 1; a->dirty = 1;
}
