/* hand_toe_pose.h: Pure-C11 stb-style full palm, 30-finger, and foot/toe posing engine.
 * Supports independent Left / Right / Both hand & finger control, 9 ergonomic hand presets,
 * single-palm wrist posing, and independent Left / Right / Both foot & toe posing
 * across BOTH Robin (.pack Biped rig) and Universal (VRM 0.x/1.0, GLB, PMX 2.0/2.1, Demo). */
#ifndef ANYDOLL_HAND_TOE_POSE_H
#define ANYDOLL_HAND_TOE_POSE_H

#include <math.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ANYDOLL_SIDE_LEFT  = 0,
    ANYDOLL_SIDE_RIGHT = 1,
    ANYDOLL_SIDE_BOTH  = 2
};

enum {
    ANYDOLL_HAND_PRESET_NATURAL = 0, /* 自然微曲 */
    ANYDOLL_HAND_PRESET_OPEN    = 1, /* 五指张开 */
    ANYDOLL_HAND_PRESET_FIST    = 2, /* 握拳 */
    ANYDOLL_HAND_PRESET_PEACE   = 3, /* 比耶 (V) */
    ANYDOLL_HAND_PRESET_THUMBS  = 4, /* 点赞 */
    ANYDOLL_HAND_PRESET_POINT   = 5, /* 食指指点 */
    ANYDOLL_HAND_PRESET_OK      = 6, /* OK 手势 */
    ANYDOLL_HAND_PRESET_ELEGANT = 7, /* 兰花指 / 优雅 */
    ANYDOLL_HAND_PRESET_HEART   = 8, /* 比心 */
    ANYDOLL_HAND_PRESET_COUNT   = 9
};

enum {
    ANYDOLL_TOE_PRESET_NATURAL  = 0, /* 自然放松 */
    ANYDOLL_TOE_PRESET_CURL     = 1, /* 脚趾蜷缩 */
    ANYDOLL_TOE_PRESET_UP       = 2, /* 脚趾上翘 */
    ANYDOLL_TOE_PRESET_TIPTOE   = 3, /* 踮脚芭蕾 */
    ANYDOLL_TOE_PRESET_SPREAD   = 4, /* 舒展张趾 */
    ANYDOLL_TOE_PRESET_COUNT    = 5
};

typedef struct HandPoseState {
    float finger_curl[5];    /* 0=Thumb, 1=Index, 2=Middle, 3=Ring, 4=Pinky; [-0.35..1.0] */
    float finger_spread[5];  /* [-1.0..1.0] splay angle per finger */
    float wrist_euler[3];    /* [pitch, yaw, roll] radians */
    int   preset_id;         /* ANYDOLL_HAND_PRESET_* */
    int   active;            /* 1 if any manual hand/finger control is applied */
    int   wrist_active;      /* 1 if wrist_euler was explicitly driven by Hand Studio */
} HandPoseState;

typedef struct ToePoseState {
    float curl;              /* [-1.0..1.0] negative=up/dorsiflex, positive=curl down */
    float spread;            /* [-1.0..1.0] toe splay/roll */
    float big_toe_curl;      /* [-1.0..1.0] independent big toe / medial bias */
    float ball_pitch;        /* [-1.0..1.0] forefoot/ankle tiptoe pitch */
    int   preset_id;         /* ANYDOLL_TOE_PRESET_* */
    int   active;            /* 1 if any manual toe/foot control is applied */
    int   ball_active;       /* 1 if ball_pitch was explicitly driven by Toe Studio */
} ToePoseState;

static inline float htp_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline void htp_q_ident(float q[4]) {
    q[0] = 1.0f; q[1] = q[2] = q[3] = 0.0f;
}

static inline void htp_q_axis(float q[4], float ax, float ay, float az, float ang) {
    float l = sqrtf(ax*ax + ay*ay + az*az);
    if (l < 1e-6f || fabsf(ang) < 1e-6f) { htp_q_ident(q); return; }
    float ha = 0.5f * ang, s = sinf(ha) / l;
    q[0] = cosf(ha); q[1] = ax * s; q[2] = ay * s; q[3] = az * s;
}

static inline void htp_q_mul(float out[4], const float a[4], const float b[4]) {
    float r[4] = {
        a[0]*b[0] - a[1]*b[1] - a[2]*b[2] - a[3]*b[3],
        a[0]*b[1] + a[1]*b[0] + a[2]*b[3] - a[3]*b[2],
        a[0]*b[2] - a[1]*b[3] + a[2]*b[0] + a[3]*b[1],
        a[0]*b[3] + a[1]*b[2] - a[2]*b[1] + a[3]*b[0]
    };
    float n = sqrtf(r[0]*r[0] + r[1]*r[1] + r[2]*r[2] + r[3]*r[3]);
    if (n > 1e-6f) { float inv = 1.0f / n; for (int i = 0; i < 4; i++) out[i] = r[i] * inv; }
    else htp_q_ident(out);
}

static inline void htp_hand_reset(HandPoseState *h) {
    if (!h) return;
    memset(h, 0, sizeof *h);
}

static inline void htp_toe_reset(ToePoseState *t) {
    if (!t) return;
    memset(t, 0, sizeof *t);
}

static inline void htp_hand_apply_preset(HandPoseState *h, int preset_id) {
    if (!h) return;
    if (preset_id < 0 || preset_id >= ANYDOLL_HAND_PRESET_COUNT) preset_id = 0;
    h->preset_id = preset_id;
    switch (preset_id) {
    case ANYDOLL_HAND_PRESET_NATURAL:
        htp_hand_reset(h);
        return;
    case ANYDOLL_HAND_PRESET_OPEN: {
        const float c[5] = { -0.18f, -0.22f, -0.22f, -0.20f, -0.18f };
        const float s[5] = {  0.55f,  0.45f,  0.00f, -0.35f, -0.65f };
        memcpy(h->finger_curl, c, sizeof c);
        memcpy(h->finger_spread, s, sizeof s);
        break;
    }
    case ANYDOLL_HAND_PRESET_FIST: {
        const float c[5] = { 0.72f, 0.96f, 0.98f, 0.98f, 0.95f };
        const float s[5] = { -0.25f, -0.05f, 0.00f, 0.05f, 0.10f };
        memcpy(h->finger_curl, c, sizeof c);
        memcpy(h->finger_spread, s, sizeof s);
        break;
    }
    case ANYDOLL_HAND_PRESET_PEACE: {
        const float c[5] = { 0.65f, -0.16f, -0.16f, 0.92f, 0.94f };
        const float s[5] = { -0.20f, 0.55f, -0.45f, 0.00f, 0.00f };
        memcpy(h->finger_curl, c, sizeof c);
        memcpy(h->finger_spread, s, sizeof s);
        break;
    }
    case ANYDOLL_HAND_PRESET_THUMBS: {
        const float c[5] = { -0.24f, 0.95f, 0.98f, 0.98f, 0.95f };
        const float s[5] = { 0.65f, 0.00f, 0.00f, 0.00f, 0.00f };
        memcpy(h->finger_curl, c, sizeof c);
        memcpy(h->finger_spread, s, sizeof s);
        break;
    }
    case ANYDOLL_HAND_PRESET_POINT: {
        const float c[5] = { 0.62f, -0.18f, 0.92f, 0.95f, 0.95f };
        const float s[5] = { -0.15f, 0.05f, 0.00f, 0.00f, 0.00f };
        memcpy(h->finger_curl, c, sizeof c);
        memcpy(h->finger_spread, s, sizeof s);
        break;
    }
    case ANYDOLL_HAND_PRESET_OK: {
        const float c[5] = { 0.58f, 0.72f, 0.08f, 0.02f, -0.05f };
        const float s[5] = { -0.22f, -0.15f, 0.18f, -0.12f, -0.35f };
        memcpy(h->finger_curl, c, sizeof c);
        memcpy(h->finger_spread, s, sizeof s);
        break;
    }
    case ANYDOLL_HAND_PRESET_ELEGANT: {
        const float c[5] = { 0.32f, 0.12f, 0.48f, 0.52f, -0.08f };
        const float s[5] = { -0.10f, 0.25f, 0.00f, -0.12f, -0.45f };
        memcpy(h->finger_curl, c, sizeof c);
        memcpy(h->finger_spread, s, sizeof s);
        break;
    }
    case ANYDOLL_HAND_PRESET_HEART: {
        const float c[5] = { 0.42f, 0.56f, 0.90f, 0.94f, 0.94f };
        const float s[5] = { -0.38f, -0.28f, 0.00f, 0.00f, 0.00f };
        memcpy(h->finger_curl, c, sizeof c);
        memcpy(h->finger_spread, s, sizeof s);
        break;
    }
    default:
        break;
    }
    h->active = 1;
}

static inline void htp_toe_apply_preset(ToePoseState *t, int preset_id) {
    if (!t) return;
    if (preset_id < 0 || preset_id >= ANYDOLL_TOE_PRESET_COUNT) preset_id = 0;
    t->preset_id = preset_id;
    switch (preset_id) {
    case ANYDOLL_TOE_PRESET_NATURAL:
        htp_toe_reset(t);
        return;
    case ANYDOLL_TOE_PRESET_CURL:
        t->curl = 0.85f; t->spread = -0.20f; t->big_toe_curl = 0.70f; t->ball_pitch = 0.15f;
        break;
    case ANYDOLL_TOE_PRESET_UP:
        t->curl = -0.82f; t->spread = 0.25f; t->big_toe_curl = -0.90f; t->ball_pitch = -0.20f;
        break;
    case ANYDOLL_TOE_PRESET_TIPTOE:
        t->curl = -0.55f; t->spread = 0.10f; t->big_toe_curl = -0.45f; t->ball_pitch = 0.88f;
        break;
    case ANYDOLL_TOE_PRESET_SPREAD:
        t->curl = -0.20f; t->spread = 0.90f; t->big_toe_curl = -0.35f; t->ball_pitch = 0.05f;
        break;
    default:
        break;
    }
    t->active = 1;
    t->ball_active = 1;
}

/* Compute local bone quaternion for Robin Biped finger phalanx (finger 0..4, phalanx 0..2).
 * Verified against Robin rest matrices (R_R = [Mx*X_L, Mx*Y_L, -Mx*Z_L]):
 *   - Local Z is already inverted between Left (-Z_arm) and Right (+Z_arm), so +local Z curls
 *     toward the palm on BOTH Left and Right hands!
 *   - Local X and Y reflect with +Mx, so spread (X) and thumb opposition (Y) flip sign on Right.
 */
static inline void htp_robin_finger_quat(int is_right, int finger, int phalanx,
                                         float curl, float spread, float out_q[4]) {
    static const float PHALANX_SCALE[5][3] = {
        { 0.55f, 0.72f, 0.80f }, /* Thumb */
        { 0.95f, 1.12f, 0.78f }, /* Index */
        { 1.00f, 1.15f, 0.80f }, /* Middle */
        { 0.98f, 1.14f, 0.78f }, /* Ring */
        { 0.92f, 1.08f, 0.75f }, /* Pinky */
    };
    float c = htp_clampf(curl, -0.35f, 1.0f);
    float s = htp_clampf(spread, -1.0f, 1.0f);
    float curl_rad = c * 1.18f * PHALANX_SCALE[finger][phalanx];

    float q_curl[4], q_spread[4], q_opp[4];
    htp_q_axis(q_curl, 0.0f, 0.0f, 1.0f, curl_rad);

    if (phalanx == 0) {
        /* Proximal knuckle gets spread + slight thumb opposition */
        float sp_rad = s * (finger == 0 ? 0.52f : 0.34f);
        htp_q_axis(q_spread, 1.0f, 0.0f, 0.0f, (is_right ? -1.0f : 1.0f) * sp_rad);
        if (finger == 0) {
            /* Natural thumb opposition across palm when curling */
            float opp_rad = c * 0.42f * (is_right ? -1.0f : 1.0f);
            htp_q_axis(q_opp, 0.0f, 1.0f, 0.0f, opp_rad);
            float qt[4];
            htp_q_mul(qt, q_spread, q_opp);
            htp_q_mul(out_q, qt, q_curl);
        } else {
            htp_q_mul(out_q, q_spread, q_curl);
        }
    } else {
        memcpy(out_q, q_curl, 16);
    }
}

/* Compute local bone quaternion for Robin Bip001 L/R Toe0 (Z axis = right-to-left: -Z curls down, +Z lifts up) */
static inline void htp_robin_toe_quat(int is_right, const ToePoseState *t, float out_q[4]) {
    if (!t || !t->active) { htp_q_ident(out_q); return; }
    float c = htp_clampf(t->curl * 0.72f + t->big_toe_curl * 0.28f, -1.0f, 1.0f);
    float sp = htp_clampf(t->spread, -1.0f, 1.0f);
    float pitch_rad = -c * 0.62f; /* -0.62 rad curls down, +0.62 rad dorsiflexes up */
    float roll_rad  = sp * 0.22f * (is_right ? -1.0f : 1.0f);
    float qp[4], qr[4];
    htp_q_axis(qp, 0.0f, 0.0f, 1.0f, pitch_rad);
    htp_q_axis(qr, 1.0f, 0.0f, 0.0f, roll_rad);
    htp_q_mul(out_q, qp, qr);
}

/* Compute Robin Bip001 L/R Hand wrist override quaternion (local Z already mirrored across L/R, X/Y flip sign) */
static inline void htp_robin_wrist_quat(int is_right, const HandPoseState *h, float out_q[4]) {
    if (!h) { htp_q_ident(out_q); return; }
    float p = htp_clampf(h->wrist_euler[0], -1.25f, 1.25f);
    float y = htp_clampf(h->wrist_euler[1], -0.95f, 0.95f);
    float r = htp_clampf(h->wrist_euler[2], -1.45f, 1.45f);
    float sgn = is_right ? -1.0f : 1.0f;
    float qp[4], qy[4], qr[4], qt[4];
    htp_q_axis(qp, 0.0f, 0.0f, 1.0f, p);
    htp_q_axis(qy, 1.0f, 0.0f, 0.0f, sgn * y);
    htp_q_axis(qr, 0.0f, 1.0f, 0.0f, sgn * r);
    htp_q_mul(qt, qp, qy);
    htp_q_mul(out_q, qt, qr);
}

#ifdef __cplusplus
}
#endif
#endif /* ANYDOLL_HAND_TOE_POSE_H */
