/* robin_physics.h: Real-time XPBD / Verlet multi-body & soft-tissue physics engine for Robin.
 *
 * Replaces simple harmonic spring oscillators with a fixed-substep (4x) XPBD/Verlet solver:
 *  1. Head & Neck rigid-inertial dynamics (linear/angular inertia, gravity tilt, cone limits)
 *  2. Hair, Wings & Skirt/Cloth XPBD particle chains with inextensible distance constraints,
 *     bending compliance, aerodynamic drag, and live body-capsule collision projection
 *  3. Coupled 3D viscoelastic soft-body dynamics for Breasts (L/R) and Glutes (L/R) with
 *     volume-preserving squash-and-stretch
 *  4. Full-body anatomical muscle simulation (Thighs, Calves, Abdomen, UpperArms/Deltoids)
 *     combining inertial soft-tissue dynamics with real-time joint-flexion muscle bulge
 *  5. Dual-path output: drives BOTH native robin.pack secondary bones (clothed/outer modes)
 *     AND exposes RobinSoftBodyState for vertex-level bare-body deformation across all 5
 *     undress states with seam-locked zero-clipping envelopes.
 */
#ifndef ROBIN_PHYSICS_H
#define ROBIN_PHYSICS_H

#include "body.h"
#include "rmath.h"
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ROBIN_PHYS_SUBSTEPS     4
#define ROBIN_PHYS_MAX_CAPSULES 12
#define ROBIN_PHYS_SOFT_COUNT   11

/* Soft-body / muscle node indices */
enum {
    RPHYS_BREAST_L = 0,
    RPHYS_BREAST_R = 1,
    RPHYS_GLUTE_L  = 2,
    RPHYS_GLUTE_R  = 3,
    RPHYS_ABDOMEN  = 4,
    RPHYS_THIGH_L  = 5,
    RPHYS_THIGH_R  = 6,
    RPHYS_CALF_L   = 7,
    RPHYS_CALF_R   = 8,
    RPHYS_ARM_L    = 9,
    RPHYS_ARM_R    = 10
};

/* Chain particle group tags */
enum {
    RPHYS_GRP_NONE  = 0,
    RPHYS_GRP_HAIR  = 1,
    RPHYS_GRP_CLOTH = 2,
    RPHYS_GRP_WING  = 3
};

/* Lightweight solved soft-tissue & muscle state consumed by bare_body_skin() */
typedef struct RobinSoftBodyState {
    int   enabled;
    int   active;              /* 1 when any soft-body displacement or muscle bulge is non-trivial */
    float chest_disp[2][3];    /* L/R breast armature-local displacement (m) */
    float chest_squash[2][3];  /* L/R breast volume-preserving strain (dx, dy, dz) */
    float glute_disp[2][3];    /* L/R glute armature-local displacement (m) */
    float glute_squash[2][3];  /* L/R glute volume-preserving strain */
    float belly_disp[3];       /* Abdomen displacement (m) */
    float belly_squash[3];     /* Abdomen strain */
    float thigh_disp[2][3];    /* L/R thigh soft-tissue displacement (m) */
    float thigh_bulge[2];      /* L/R quadriceps/hamstring flexion bulge [0..1] */
    float calf_disp[2][3];     /* L/R calf soft-tissue displacement (m) */
    float calf_bulge[2];       /* L/R gastrocnemius flexion bulge [0..1] */
    float arm_disp[2][3];      /* L/R upper-arm/deltoid displacement (m) */
    float arm_bulge[2];        /* L/R bicep/deltoid flexion bulge [0..1] */
} RobinSoftBodyState;

typedef struct RobinCapsule {
    int   bone;
    float local_a[3], local_b[3];
    float world_a[3], world_b[3]; /* armature-local posed endpoints */
    float radius;
    uint8_t mask;                 /* bit0=hair/wing, bit1=cloth */
} RobinCapsule;

typedef struct RobinXpbdNode {
    int     bone;
    int     parent_node;          /* -1 for pinned root particle */
    int     depth;
    uint8_t group;                /* RPHYS_GRP_HAIR / CLOTH / WING */
    float   rest_len;
    float   inv_mass;
    float   compliance;           /* XPBD bending/shape-matching compliance */
    float   drag;
    float   max_ang;              /* max angular deflection per segment (rad) */
    float   pos[3];               /* current armature-local position */
    float   prev_pos[3];          /* previous substep position */
    float   vel[3];               /* velocity (m/s) */
    float   ext_imp[3];           /* pending touch/drag velocity impulse (m/s) */
    float   rest_dir[3];          /* unit bone direction in parent rest frame */
} RobinXpbdNode;

typedef struct RobinSoftNode {
    int   anchor_bone;
    float rest_center[3];         /* armature-local rest center (m) */
    float mass;                   /* effective tissue mass (kg) */
    float stiffness;              /* Kelvin-Voigt spring constant k (N/m) */
    float damping;                /* viscoelastic damping c (N*s/m) */
    float max_disp;               /* anatomical tissue displacement limit (m) */
    float grav_scale;             /* gravity sag coupling [0..1] */
    float inertia_scale;          /* inertial lag coupling */
    float disp[3];                /* current displacement in armature-local space (m) */
    float vel[3];                 /* current tissue velocity (m/s) */
    float prev_anchor[3];         /* previous anchor position in armature-local space */
    float prev_anchor_vel[3];     /* previous anchor velocity */
    float pending_imp[3];         /* queued touch/swipe impulse (m/s) */
    int   anchor_init;
} RobinSoftNode;

typedef struct RobinHeadPhys {
    int   neck_bone;
    int   head_bone;
    int   spine2_bone;
    float ang[3];                 /* inertial pitch/yaw/roll offset (rad) in local head space */
    float ang_vel[3];             /* angular velocity (rad/s) */
    float prev_pos[3];            /* previous Spine2 armature-local position */
    float prev_vel[3];            /* previous Spine2 velocity */
    float pending_torq[3];        /* queued angular impulse (rad/s) */
    int   init;
} RobinHeadPhys;

typedef struct RobinPhysWorld {
    int   initialized;
    int   enabled;
    int   active;                 /* 1 if any particle/node is moving or deflected */

    /* Gravity vector in world space (Z-up) and armature-local space (Y-up) */
    float gyro_x, gyro_y;         /* normalized tilt [-1..1] */
    float grav_arm[3];            /* current gravity in armature-local space (m/s^2) */
    float grav_rest[3];           /* rest gravity (0, -9.81, 0) */

    /* Subsystem 1: Head & Neck inertial dynamics */
    RobinHeadPhys head;

    /* Subsystem 2: XPBD Hair, Wings & Skirt/Cloth particle chains */
    RobinXpbdNode *nodes;
    int            n_nodes;
    int           *bone_to_node;  /* pk->n_bones -> node index or -1 */
    uint32_t       n_bones;

    /* Live body collision capsules */
    RobinCapsule   caps[ROBIN_PHYS_MAX_CAPSULES];
    int            n_caps;

    /* Subsystem 3 & 4: Soft-body (breasts, glutes) & full-body muscle nodes */
    RobinSoftNode  soft[ROBIN_PHYS_SOFT_COUNT];

    /* Cached native secondary bone indices for clothed/outer modes */
    int b_chest_l, b_chest_r;
    int b_chest_cj_l[4], b_chest_cj_r[4];
    int b_pelvis_l[4], b_pelvis_r[4];
    int b_thigh_shake_l, b_thigh_shake_r;
    int b_calf_shake_l, b_calf_shake_r;

    /* Core limb bones for anatomical joint-flexion muscle bulge */
    int b_pelvis, b_spine1, b_spine2;
    int b_l_thigh, b_l_calf, b_r_thigh, b_r_calf;
    int b_l_uarm, b_l_farm, b_r_uarm, b_r_farm;
    float rest_knee_dot[2];
    float rest_elbow_dot[2];
    float rest_hip_dot[2];

    /* Published soft-tissue state for bare_body_skin() */
    RobinSoftBodyState state;
} RobinPhysWorld;

/* -------------------------------------------------------------------------- */
/* Internal math helpers                                                      */
/* -------------------------------------------------------------------------- */

static inline float rphys_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float rphys_v3len(const float v[3]) {
    return sqrtf(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
}

static inline float rphys_v3dot(const float a[3], const float b[3]) {
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}

static inline void rphys_v3cross(float o[3], const float a[3], const float b[3]) {
    o[0] = a[1]*b[2] - a[2]*b[1];
    o[1] = a[2]*b[0] - a[0]*b[2];
    o[2] = a[0]*b[1] - a[1]*b[0];
}

static inline void rphys_xform_pt(float out[3], const float M[16], const float p[3]) {
    out[0] = M[0]*p[0] + M[4]*p[1] + M[8]*p[2]  + M[12];
    out[1] = M[1]*p[0] + M[5]*p[1] + M[9]*p[2]  + M[13];
    out[2] = M[2]*p[0] + M[6]*p[1] + M[10]*p[2] + M[14];
}

static inline void rphys_xform_dir(float out[3], const float M[16], const float v[3]) {
    out[0] = M[0]*v[0] + M[4]*v[1] + M[8]*v[2];
    out[1] = M[1]*v[0] + M[5]*v[1] + M[9]*v[2];
    out[2] = M[2]*v[0] + M[6]*v[1] + M[10]*v[2];
}

static inline void rphys_xform_dir_T(float out[3], const float M[16], const float v[3]) {
    out[0] = M[0]*v[0] + M[1]*v[1] + M[2]*v[2];
    out[1] = M[4]*v[0] + M[5]*v[1] + M[6]*v[2];
    out[2] = M[8]*v[0] + M[9]*v[1] + M[10]*v[2];
}

static inline void rphys_qmul(float out[4], const float a[4], const float b[4]) {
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

static inline void rphys_q_axis_ang(float q[4], const float ax[3], float ang) {
    float l = rphys_v3len(ax);
    if (l < 1e-6f || fabsf(ang) < 1e-6f) { q[0] = 1.0f; q[1] = q[2] = q[3] = 0.0f; return; }
    float ha = 0.5f * ang, s = sinf(ha) / l;
    q[0] = cosf(ha); q[1] = ax[0]*s; q[2] = ax[1]*s; q[3] = ax[2]*s;
}

static inline void rphys_q_between(float q[4], const float a0[3], const float b0[3], float max_ang) {
    float la = rphys_v3len(a0), lb = rphys_v3len(b0);
    if (la < 1e-6f || lb < 1e-6f) { q[0] = 1.0f; q[1] = q[2] = q[3] = 0.0f; return; }
    float a[3] = { a0[0]/la, a0[1]/la, a0[2]/la };
    float b[3] = { b0[0]/lb, b0[1]/lb, b0[2]/lb };
    float d = rphys_clampf(rphys_v3dot(a, b), -1.0f, 1.0f);
    float ang = acosf(d);
    if (ang < 1e-5f) { q[0] = 1.0f; q[1] = q[2] = q[3] = 0.0f; return; }
    if (ang > max_ang) ang = max_ang;
    float ax[3];
    rphys_v3cross(ax, a, b);
    if (rphys_v3len(ax) < 1e-6f) { q[0] = 1.0f; q[1] = q[2] = q[3] = 0.0f; return; }
    rphys_q_axis_ang(q, ax, ang);
}

static inline int rphys_has_ci(const char *hay, const char *ndl) {
    if (!hay || !ndl) return 0;
    size_t nl = strlen(ndl);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i]) {
            char c1 = p[i], c2 = ndl[i];
            if (c1 >= 'A' && c1 <= 'Z') c1 += 32;
            if (c2 >= 'A' && c2 <= 'Z') c2 += 32;
            if (c1 != c2) break;
            i++;
        }
        if (i == nl) return 1;
    }
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Initialization & Teardown                                                  */
/* -------------------------------------------------------------------------- */

static void rphys_add_capsule(RobinPhysWorld *w, int bone,
                              float ax, float ay, float az,
                              float bx, float by, float bz,
                              float radius, uint8_t mask) {
    if (bone < 0 || w->n_caps >= ROBIN_PHYS_MAX_CAPSULES) return;
    RobinCapsule *c = &w->caps[w->n_caps++];
    c->bone = bone;
    c->local_a[0] = ax; c->local_a[1] = ay; c->local_a[2] = az;
    c->local_b[0] = bx; c->local_b[1] = by; c->local_b[2] = bz;
    c->radius = radius;
    c->mask = mask;
}

static void rphys_init_soft_node(RobinSoftNode *n, int bone,
                                 float cx, float cy, float cz,
                                 float mass, float freq_hz, float zeta,
                                 float max_disp, float grav_scale, float inertia_scale) {
    memset(n, 0, sizeof *n);
    n->anchor_bone = bone;
    n->rest_center[0] = cx; n->rest_center[1] = cy; n->rest_center[2] = cz;
    n->mass = mass;
    float omega = 2.0f * 3.14159265f * freq_hz;
    n->stiffness = mass * omega * omega;
    n->damping = 2.0f * zeta * mass * omega;
    n->max_disp = max_disp;
    n->grav_scale = grav_scale;
    n->inertia_scale = inertia_scale;
}

static float rphys_rest_bone_dot(const BodyPack *pk, int b0, int b1) {
    if (b0 < 0 || b1 < 0) return 1.0f;
    float d0[3] = {
        pk->bones[b0].tail[0] - pk->bones[b0].head[0],
        pk->bones[b0].tail[1] - pk->bones[b0].head[1],
        pk->bones[b0].tail[2] - pk->bones[b0].head[2]
    };
    float d1[3] = {
        pk->bones[b1].tail[0] - pk->bones[b1].head[0],
        pk->bones[b1].tail[1] - pk->bones[b1].head[1],
        pk->bones[b1].tail[2] - pk->bones[b1].head[2]
    };
    float l0 = rphys_v3len(d0), l1 = rphys_v3len(d1);
    if (l0 < 1e-5f || l1 < 1e-5f) return 1.0f;
    return rphys_clampf(rphys_v3dot(d0, d1) / (l0 * l1), -1.0f, 1.0f);
}

static int robin_phys_init(RobinPhysWorld *w, const BodyPack *pk) {
    memset(w, 0, sizeof *w);
    if (!pk || pk->n_bones == 0) return -1;
    w->enabled = 1;
    w->n_bones = pk->n_bones;
    w->grav_rest[0] = 0.0f; w->grav_rest[1] = -9.81f; w->grav_rest[2] = 0.0f;
    w->grav_arm[0]  = 0.0f; w->grav_arm[1]  = -9.81f; w->grav_arm[2]  = 0.0f;

    /* Locate core skeleton bones */
    w->b_pelvis  = body_find_bone(pk, "Bip001 Pelvis");
    w->b_spine1  = body_find_bone(pk, "Bip001 Spine1");
    w->b_spine2  = body_find_bone(pk, "Bip001 Spine2");
    w->b_l_thigh = body_find_bone(pk, "Bip001 L Thigh");
    w->b_l_calf  = body_find_bone(pk, "Bip001 L Calf");
    w->b_r_thigh = body_find_bone(pk, "Bip001 R Thigh");
    w->b_r_calf  = body_find_bone(pk, "Bip001 R Calf");
    w->b_l_uarm  = body_find_bone(pk, "Bip001 L UpperArm");
    w->b_l_farm  = body_find_bone(pk, "Bip001 L Forearm");
    w->b_r_uarm  = body_find_bone(pk, "Bip001 R UpperArm");
    w->b_r_farm  = body_find_bone(pk, "Bip001 R Forearm");

    w->head.neck_bone   = body_find_bone(pk, "Bip001 Neck");
    w->head.head_bone   = body_find_bone(pk, "Bip001 Head");
    w->head.spine2_bone = w->b_spine2;

    /* Locate native secondary soft-tissue & muscle bones */
    w->b_chest_l = body_find_bone(pk, "Skn_L_Chest");
    w->b_chest_r = body_find_bone(pk, "Skn_R_Chest");
    for (int i = 0; i < 4; i++) {
        char nm[48];
        snprintf(nm, sizeof nm, "Skn_L_Chest_Cj_0%d", i + 1); w->b_chest_cj_l[i] = body_find_bone(pk, nm);
        snprintf(nm, sizeof nm, "Skn_R_Chest_Cj_0%d", i + 1); w->b_chest_cj_r[i] = body_find_bone(pk, nm);
        snprintf(nm, sizeof nm, "Skn_L_Pelvis_0%d",   i + 1); w->b_pelvis_l[i]   = body_find_bone(pk, nm);
        snprintf(nm, sizeof nm, "Skn_R_Pelvis_0%d",   i + 1); w->b_pelvis_r[i]   = body_find_bone(pk, nm);
    }
    w->b_thigh_shake_l = body_find_bone(pk, "Skn_L_Thigh_Shake");
    w->b_thigh_shake_r = body_find_bone(pk, "Skn_R_Thigh_Shake");
    w->b_calf_shake_l  = body_find_bone(pk, "Skn_L_Calf_Shake");
    w->b_calf_shake_r  = body_find_bone(pk, "Skn_R_Calf_Shake");

    /* Rest-pose joint dot products for physiological flexion muscle bulge */
    w->rest_knee_dot[0]  = rphys_rest_bone_dot(pk, w->b_l_thigh, w->b_l_calf);
    w->rest_knee_dot[1]  = rphys_rest_bone_dot(pk, w->b_r_thigh, w->b_r_calf);
    w->rest_elbow_dot[0] = rphys_rest_bone_dot(pk, w->b_l_uarm,  w->b_l_farm);
    w->rest_elbow_dot[1] = rphys_rest_bone_dot(pk, w->b_r_uarm,  w->b_r_farm);
    w->rest_hip_dot[0]   = rphys_rest_bone_dot(pk, w->b_pelvis,  w->b_l_thigh);
    w->rest_hip_dot[1]   = rphys_rest_bone_dot(pk, w->b_pelvis,  w->b_r_thigh);

    /* Initialize 11 anatomical viscoelastic soft-body & muscle nodes */
    rphys_init_soft_node(&w->soft[RPHYS_BREAST_L], w->b_spine2,   0.0646f, 1.1577f,  0.0912f, 0.35f, 3.6f, 0.34f, 0.022f, 0.55f, 1.35f);
    rphys_init_soft_node(&w->soft[RPHYS_BREAST_R], w->b_spine2,  -0.0645f, 1.1577f,  0.0910f, 0.35f, 3.6f, 0.34f, 0.022f, 0.55f, 1.35f);
    rphys_init_soft_node(&w->soft[RPHYS_GLUTE_L],  w->b_pelvis,   0.0721f, 0.8166f, -0.0579f, 0.55f, 4.2f, 0.42f, 0.017f, 0.42f, 1.15f);
    rphys_init_soft_node(&w->soft[RPHYS_GLUTE_R],  w->b_pelvis,  -0.0721f, 0.8167f, -0.0579f, 0.55f, 4.2f, 0.42f, 0.017f, 0.42f, 1.15f);
    rphys_init_soft_node(&w->soft[RPHYS_ABDOMEN],  w->b_spine1,   0.0000f, 0.9497f,  0.0558f, 0.60f, 4.8f, 0.48f, 0.011f, 0.25f, 0.85f);
    rphys_init_soft_node(&w->soft[RPHYS_THIGH_L],  w->b_l_thigh,  0.0862f, 0.6509f,  0.0182f, 0.80f, 5.0f, 0.45f, 0.014f, 0.30f, 1.00f);
    rphys_init_soft_node(&w->soft[RPHYS_THIGH_R],  w->b_r_thigh, -0.0862f, 0.6509f,  0.0182f, 0.80f, 5.0f, 0.45f, 0.014f, 0.30f, 1.00f);
    rphys_init_soft_node(&w->soft[RPHYS_CALF_L],   w->b_l_calf,   0.1219f, 0.2370f, -0.0030f, 0.45f, 5.8f, 0.48f, 0.010f, 0.22f, 0.90f);
    rphys_init_soft_node(&w->soft[RPHYS_CALF_R],   w->b_r_calf,  -0.1219f, 0.2370f, -0.0030f, 0.45f, 5.8f, 0.48f, 0.010f, 0.22f, 0.90f);
    rphys_init_soft_node(&w->soft[RPHYS_ARM_L],    w->b_l_uarm,   0.2121f, 1.0995f, -0.0333f, 0.35f, 6.2f, 0.50f, 0.009f, 0.20f, 0.85f);
    rphys_init_soft_node(&w->soft[RPHYS_ARM_R],    w->b_r_uarm,  -0.2121f, 1.0995f, -0.0333f, 0.35f, 6.2f, 0.50f, 0.009f, 0.20f, 0.85f);

    /* Body collision capsules (in bone-local coordinates; mask bit0=hair/wing, bit1=cloth) */
    rphys_add_capsule(w, w->head.head_bone, 0.0f, 0.04f, -0.01f,  0.0f, 0.14f, -0.01f, 0.098f, 1);
    rphys_add_capsule(w, w->head.neck_bone, 0.0f, 0.00f,  0.00f,  0.0f, 0.08f,  0.00f, 0.052f, 1);
    rphys_add_capsule(w, w->b_spine2,       0.0f,-0.02f,  0.01f,  0.0f, 0.14f,  0.01f, 0.105f, 3);
    rphys_add_capsule(w, w->b_spine1,       0.0f, 0.00f,  0.00f,  0.0f, 0.12f,  0.00f, 0.090f, 3);
    rphys_add_capsule(w, w->b_pelvis,       0.0f,-0.04f,  0.00f,  0.0f, 0.07f,  0.00f, 0.112f, 2);
    rphys_add_capsule(w, w->b_l_uarm,       0.0f, 0.02f,  0.00f,  0.0f, 0.20f,  0.00f, 0.048f, 1);
    rphys_add_capsule(w, w->b_r_uarm,       0.0f, 0.02f,  0.00f,  0.0f, 0.20f,  0.00f, 0.048f, 1);
    rphys_add_capsule(w, w->b_l_thigh,      0.0f, 0.04f,  0.00f,  0.0f, 0.34f,  0.00f, 0.074f, 2);
    rphys_add_capsule(w, w->b_r_thigh,      0.0f, 0.04f,  0.00f,  0.0f, 0.34f,  0.00f, 0.074f, 2);

    /* Auto-discover XPBD particle chains (Hair, Wings, Skirt/Cloth/Ribbon/Sleeve) */
    w->bone_to_node = (int *)malloc(sizeof(int) * pk->n_bones);
    if (!w->bone_to_node) return -1;
    for (uint32_t b = 0; b < pk->n_bones; b++) w->bone_to_node[b] = -1;

    uint8_t *bgrp = (uint8_t *)calloc(pk->n_bones, 1);
    if (!bgrp) { free(w->bone_to_node); w->bone_to_node = NULL; return -1; }
    int count = 0;
    for (uint32_t b = 0; b < pk->n_bones; b++) {
        const char *bn = body_str(pk, pk->bones[b].name);
        uint8_t g = RPHYS_GRP_NONE;
        if (rphys_has_ci(bn, "Hair") || rphys_has_ci(bn, "Bang")) g = RPHYS_GRP_HAIR;
        else if (rphys_has_ci(bn, "Wing")) g = RPHYS_GRP_WING;
        else if (rphys_has_ci(bn, "Skirt") || rphys_has_ci(bn, "Ribbon") || rphys_has_ci(bn, "Sleeve") ||
                 rphys_has_ci(bn, "Dress") || rphys_has_ci(bn, "Cloth")  || rphys_has_ci(bn, "Bow") ||
                 rphys_has_ci(bn, "Belt")  || rphys_has_ci(bn, "Tail")) g = RPHYS_GRP_CLOTH;
        if (g != RPHYS_GRP_NONE && pk->bones[b].parent >= 0) {
            bgrp[b] = g;
            count++;
        }
    }

    w->nodes = (RobinXpbdNode *)calloc((size_t)(count > 0 ? count : 1), sizeof(RobinXpbdNode));
    if (!w->nodes) { free(bgrp); free(w->bone_to_node); w->bone_to_node = NULL; return -1; }

    int ni = 0;
    for (uint32_t b = 0; b < pk->n_bones; b++) {
        if (bgrp[b] == RPHYS_GRP_NONE) continue;
        RobinXpbdNode *nd = &w->nodes[ni];
        nd->bone = (int)b;
        nd->group = bgrp[b];
        int pb = pk->bones[b].parent;
        nd->parent_node = (pb >= 0 && (uint32_t)pb < pk->n_bones) ? w->bone_to_node[pb] : -1;
        nd->depth = (nd->parent_node >= 0) ? (w->nodes[nd->parent_node].depth + 1) : 0;

        float d[3] = {
            pk->bones[b].tail[0] - pk->bones[b].head[0],
            pk->bones[b].tail[1] - pk->bones[b].head[1],
            pk->bones[b].tail[2] - pk->bones[b].head[2]
        };
        float blen = rphys_v3len(d);
        if (blen < 0.015f) blen = 0.04f;
        nd->rest_len = blen;
        nd->pos[0] = pk->bones[b].tail[0];
        nd->pos[1] = pk->bones[b].tail[1];
        nd->pos[2] = pk->bones[b].tail[2];
        memcpy(nd->prev_pos, nd->pos, sizeof nd->pos);

        /* Physically-tuned XPBD parameters per group and chain depth */
        float depth_t = rphys_clampf((float)nd->depth / 6.0f, 0.0f, 1.0f);
        if (nd->group == RPHYS_GRP_HAIR) {
            nd->inv_mass   = 1.0f / (0.045f * (1.0f - 0.55f * depth_t));
            nd->compliance = 0.016f + 0.032f * depth_t; /* supple hair flow */
            nd->drag       = 3.8f;
            nd->max_ang    = nd->depth == 0 ? 0.30f : (nd->depth == 1 ? 0.24f : 0.19f);
        } else if (nd->group == RPHYS_GRP_WING) {
            nd->inv_mass   = 1.0f / 0.055f;
            nd->compliance = 0.010f + 0.018f * depth_t;
            nd->drag       = 4.8f;
            nd->max_ang    = 0.24f;
        } else { /* RPHYS_GRP_CLOTH */
            nd->inv_mass   = 1.0f / (0.070f * (1.0f - 0.45f * depth_t));
            nd->compliance = 0.012f + 0.024f * depth_t;
            nd->drag       = 5.2f;
            nd->max_ang    = nd->depth == 0 ? 0.24f : (nd->depth == 1 ? 0.18f : 0.14f);
        }

        w->bone_to_node[b] = ni++;
    }
    w->n_nodes = ni;
    free(bgrp);
    w->initialized = 1;
    w->state.enabled = 1;
    return 0;
}

static void robin_phys_free(RobinPhysWorld *w) {
    if (!w) return;
    free(w->nodes);
    free(w->bone_to_node);
    memset(w, 0, sizeof *w);
}

/* -------------------------------------------------------------------------- */
/* External Force / Impulse / Gyro Inputs                                     */
/* -------------------------------------------------------------------------- */

static void robin_phys_set_gyro(RobinPhysWorld *w, float gx, float gy) {
    if (!w || !w->initialized) return;
    w->gyro_x = rphys_clampf(gx, -1.0f, 1.0f);
    w->gyro_y = rphys_clampf(gy, -1.0f, 1.0f);
    /* Armature-local Y-up gravity tilted by device orientation */
    float g[3] = { w->gyro_x * 6.5f, -9.81f, w->gyro_y * 6.5f };
    float gl = rphys_v3len(g);
    if (gl > 1e-4f) {
        float sc = 9.81f / gl;
        w->grav_arm[0] = g[0] * sc;
        w->grav_arm[1] = g[1] * sc;
        w->grav_arm[2] = g[2] * sc;
    }
    w->active = 1;
}

/* Inject a 3D world-space velocity impulse into a soft-body / muscle node */
static void robin_phys_impulse_soft_world(RobinPhysWorld *w, const BodyFrame *fr,
                                          int soft_idx, const float imp_world[3]) {
    if (!w || !w->initialized || !w->enabled || !fr) return;
    if (soft_idx < 0 || soft_idx >= ROBIN_PHYS_SOFT_COUNT) return;
    float imp_arm[3];
    rphys_xform_dir_T(imp_arm, fr->arm_world, imp_world);
    for (int k = 0; k < 3; k++) {
        w->soft[soft_idx].pending_imp[k] = rphys_clampf(
            w->soft[soft_idx].pending_imp[k] + imp_arm[k], -2.8f, 2.8f);
    }
    w->active = 1;
}

/* Inject a world-space torque impulse into Head & Neck dynamics */
static void robin_phys_impulse_head_world(RobinPhysWorld *w, const BodyPack *pk,
                                          const BodyFrame *fr, const float axis_world[3], float omega_rad_s) {
    if (!w || !w->initialized || !w->enabled || !pk || !fr || w->head.head_bone < 0) return;
    float bw[16];
    body_bone_world(pk, fr, w->head.head_bone, bw);
    float ax_loc[3];
    rphys_xform_dir_T(ax_loc, bw, axis_world);
    float l = rphys_v3len(ax_loc);
    if (l < 1e-5f) return;
    float s = omega_rad_s / l;
    for (int k = 0; k < 3; k++) {
        w->head.pending_torq[k] = rphys_clampf(w->head.pending_torq[k] + ax_loc[k] * s, -5.5f, 5.5f);
    }
    w->active = 1;
}

/* Inject a world-space velocity impulse into an XPBD chain bone */
static void robin_phys_impulse_chain_world(RobinPhysWorld *w, const BodyFrame *fr,
                                           int bone_idx, const float imp_world[3]) {
    if (!w || !w->initialized || !w->enabled || !fr || !w->bone_to_node) return;
    if (bone_idx < 0 || (uint32_t)bone_idx >= w->n_bones) return;
    int ni = w->bone_to_node[bone_idx];
    if (ni < 0 || ni >= w->n_nodes) return;
    float imp_arm[3];
    rphys_xform_dir_T(imp_arm, fr->arm_world, imp_world);
    for (int k = 0; k < 3; k++) {
        w->nodes[ni].ext_imp[k] = rphys_clampf(w->nodes[ni].ext_imp[k] + imp_arm[k], -4.0f, 4.0f);
    }
    w->active = 1;
}

/* Inject a global inertial swipe impulse across head, hair, chest, glutes & muscles */
static void robin_phys_swipe_world(RobinPhysWorld *w, const BodyPack *pk,
                                   const BodyFrame *fr, const float vel_world[3]) {
    if (!w || !w->initialized || !w->enabled || !pk || !fr) return;
    float v_arm[3];
    rphys_xform_dir_T(v_arm, fr->arm_world, vel_world);
    /* Breasts & glutes respond strongly; muscles subtly */
    for (int i = 0; i < ROBIN_PHYS_SOFT_COUNT; i++) {
        float sc = (i <= RPHYS_BREAST_R) ? 0.55f : (i <= RPHYS_GLUTE_R ? 0.42f : 0.25f);
        for (int k = 0; k < 3; k++) {
            w->soft[i].pending_imp[k] = rphys_clampf(w->soft[i].pending_imp[k] + v_arm[k] * sc, -2.5f, 2.5f);
        }
    }
    /* Hair & skirt chains receive physical swipe momentum */
    for (int i = 0; i < w->n_nodes; i++) {
        float sc = (w->nodes[i].group == RPHYS_GRP_HAIR) ? 0.65f : 0.45f;
        for (int k = 0; k < 3; k++) {
            w->nodes[i].ext_imp[k] = rphys_clampf(w->nodes[i].ext_imp[k] + v_arm[k] * sc, -3.5f, 3.5f);
        }
    }
    /* Head receives gentle inertial torque */
    float up[3] = { 0.0f, 0.0f, 1.0f }, ax[3];
    rphys_v3cross(ax, up, vel_world);
    float mag = rphys_v3len(ax);
    if (mag > 1e-4f) {
        robin_phys_impulse_head_world(w, pk, fr, ax, rphys_clampf(mag * 1.4f, -3.0f, 3.0f));
    }
    w->active = 1;
}

/* -------------------------------------------------------------------------- */
/* Substep Solvers                                                            */
/* -------------------------------------------------------------------------- */

static void rphys_update_capsules(RobinPhysWorld *w, const BodyFrame *fr) {
    for (int c = 0; c < w->n_caps; c++) {
        RobinCapsule *cap = &w->caps[c];
        const float *M = fr->pose + 16 * (size_t)cap->bone;
        rphys_xform_pt(cap->world_a, M, cap->local_a);
        rphys_xform_pt(cap->world_b, M, cap->local_b);
    }
}

static void rphys_project_capsule(float p[3], const RobinCapsule *cap, float p_rad) {
    float ab[3] = {
        cap->world_b[0] - cap->world_a[0],
        cap->world_b[1] - cap->world_a[1],
        cap->world_b[2] - cap->world_a[2]
    };
    float ap[3] = {
        p[0] - cap->world_a[0],
        p[1] - cap->world_a[1],
        p[2] - cap->world_a[2]
    };
    float ab2 = rphys_v3dot(ab, ab);
    float t = ab2 > 1e-9f ? rphys_clampf(rphys_v3dot(ap, ab) / ab2, 0.0f, 1.0f) : 0.0f;
    float closest[3] = {
        cap->world_a[0] + t * ab[0],
        cap->world_a[1] + t * ab[1],
        cap->world_a[2] + t * ab[2]
    };
    float d[3] = { p[0] - closest[0], p[1] - closest[1], p[2] - closest[2] };
    float dist = rphys_v3len(d);
    float min_r = cap->radius + p_rad;
    if (dist < min_r && dist > 1e-6f) {
        float push = (min_r - dist) / dist;
        p[0] += d[0] * push;
        p[1] += d[1] * push;
        p[2] += d[2] * push;
    }
}

static void rphys_step_head(RobinPhysWorld *w, const BodyPack *pk, BodyFrame *fr, float dt) {
    RobinHeadPhys *hp = &w->head;
    if (hp->head_bone < 0 || hp->spine2_bone < 0) return;

    const float *M = fr->pose + 16 * (size_t)hp->spine2_bone;
    float cur_pos[3] = { M[12], M[13], M[14] };
    float acc_arm[3] = { 0.0f, 0.0f, 0.0f };
    if (hp->init && dt > 1e-5f) {
        float vel[3] = {
            (cur_pos[0] - hp->prev_pos[0]) / dt,
            (cur_pos[1] - hp->prev_pos[1]) / dt,
            (cur_pos[2] - hp->prev_pos[2]) / dt
        };
        for (int k = 0; k < 3; k++) {
            float a = (vel[k] - hp->prev_vel[k]) / dt;
            acc_arm[k] = rphys_clampf(a, -18.0f, 18.0f);
            hp->prev_vel[k] = hp->prev_vel[k] * 0.4f + vel[k] * 0.6f;
        }
    } else {
        hp->prev_vel[0] = hp->prev_vel[1] = hp->prev_vel[2] = 0.0f;
        hp->init = 1;
    }
    memcpy(hp->prev_pos, cur_pos, sizeof cur_pos);

    /* Transform inertial & gravity-delta torque into head-local frame */
    float dg[3] = {
        w->grav_arm[0] - w->grav_rest[0],
        w->grav_arm[1] - w->grav_rest[1],
        w->grav_arm[2] - w->grav_rest[2]
    };
    float f_arm[3] = { -acc_arm[0] * 0.35f + dg[0] * 0.12f, -acc_arm[1] * 0.25f + dg[1] * 0.12f, -acc_arm[2] * 0.35f + dg[2] * 0.12f };
    const float *Mh = fr->pose + 16 * (size_t)hp->head_bone;
    float f_loc[3];
    rphys_xform_dir_T(f_loc, Mh, f_arm);

    /* Apply pending touch torque impulse */
    for (int k = 0; k < 3; k++) {
        hp->ang_vel[k] += hp->pending_torq[k];
        hp->pending_torq[k] = 0.0f;
    }

    /* 4-substep symplectic angular integration with neck viscoelastic torque */
    float h = dt / (float)ROBIN_PHYS_SUBSTEPS;
    const float k_neck = 52.0f, c_neck = 11.5f;
    const float lim[3] = { 0.26f, 0.30f, 0.20f };
    for (int s = 0; s < ROBIN_PHYS_SUBSTEPS; s++) {
        /* Inertial pitch (X) from Z accel, roll (Z) from -X accel */
        float ext_t[3] = { f_loc[2] * 1.15f, 0.0f, -f_loc[0] * 1.05f };
        for (int k = 0; k < 3; k++) {
            float alpha = ext_t[k] - k_neck * hp->ang[k] - c_neck * hp->ang_vel[k];
            hp->ang_vel[k] += alpha * h;
            hp->ang[k]     += hp->ang_vel[k] * h;
            if (hp->ang[k] > lim[k])  { hp->ang[k] =  lim[k]; hp->ang_vel[k] *= 0.35f; }
            if (hp->ang[k] < -lim[k]) { hp->ang[k] = -lim[k]; hp->ang_vel[k] *= 0.35f; }
        }
    }

    /* Apply inertial head/neck orientation to fr->chan */
    float mag = rphys_v3len(hp->ang);
    if (mag > 1e-4f) {
        float ax[3] = { hp->ang[0]/mag, hp->ang[1]/mag, hp->ang[2]/mag };
        if (hp->neck_bone >= 0) {
            float qn[4];
            rphys_q_axis_ang(qn, ax, mag * 0.35f);
            float *cq = fr->chan + 10 * hp->neck_bone + 3;
            rphys_qmul(cq, cq, qn);
        }
        float qh[4];
        rphys_q_axis_ang(qh, ax, mag * 0.65f);
        float *cq = fr->chan + 10 * hp->head_bone + 3;
        rphys_qmul(cq, cq, qh);
        w->active = 1;
    }
    (void)pk;
}

static void rphys_step_soft_and_muscles(RobinPhysWorld *w, const BodyPack *pk, BodyFrame *fr, float dt) {
    float h = dt / (float)ROBIN_PHYS_SUBSTEPS;
    float dg[3] = {
        w->grav_arm[0] - w->grav_rest[0],
        w->grav_arm[1] - w->grav_rest[1],
        w->grav_arm[2] - w->grav_rest[2]
    };

    /* 1. Compute live anchor accelerations & integrate all 11 soft-body/muscle nodes */
    float acc_arr[ROBIN_PHYS_SOFT_COUNT][3];
    for (int i = 0; i < ROBIN_PHYS_SOFT_COUNT; i++) {
        RobinSoftNode *n = &w->soft[i];
        acc_arr[i][0] = acc_arr[i][1] = acc_arr[i][2] = 0.0f;
        if (n->anchor_bone < 0) continue;

        /* Current armature-local position of this tissue's anatomical rest center */
        const float *D = fr->deform + 16 * (size_t)n->anchor_bone;
        float cur_p[3];
        rphys_xform_pt(cur_p, D, n->rest_center);

        if (n->anchor_init && dt > 1e-5f) {
            float v[3] = {
                (cur_p[0] - n->prev_anchor[0]) / dt,
                (cur_p[1] - n->prev_anchor[1]) / dt,
                (cur_p[2] - n->prev_anchor[2]) / dt
            };
            /* Reject teleport spikes (e.g., clip switches) */
            float dv = sqrtf((v[0]-n->prev_anchor_vel[0])*(v[0]-n->prev_anchor_vel[0]) +
                             (v[1]-n->prev_anchor_vel[1])*(v[1]-n->prev_anchor_vel[1]) +
                             (v[2]-n->prev_anchor_vel[2])*(v[2]-n->prev_anchor_vel[2]));
            if (dv < 12.0f) {
                for (int k = 0; k < 3; k++) {
                    acc_arr[i][k] = rphys_clampf((v[k] - n->prev_anchor_vel[k]) / dt, -22.0f, 22.0f);
                }
            }
            for (int k = 0; k < 3; k++) {
                n->prev_anchor_vel[k] = n->prev_anchor_vel[k] * 0.35f + rphys_clampf(v[k], -6.0f, 6.0f) * 0.65f;
            }
        } else {
            n->prev_anchor_vel[0] = n->prev_anchor_vel[1] = n->prev_anchor_vel[2] = 0.0f;
            n->anchor_init = 1;
        }
        memcpy(n->prev_anchor, cur_p, sizeof cur_p);

        /* Inject queued touch/poke/swipe momentum impulses */
        for (int k = 0; k < 3; k++) {
            n->vel[k] += n->pending_imp[k];
            n->pending_imp[k] = 0.0f;
        }
    }

    /* 4-substep symplectic viscoelastic soft-body integration with L/R bilateral coupling */
    for (int s = 0; s < ROBIN_PHYS_SUBSTEPS; s++) {
        for (int i = 0; i < ROBIN_PHYS_SOFT_COUNT; i++) {
            RobinSoftNode *n = &w->soft[i];
            if (n->anchor_bone < 0) continue;

            float ulen = rphys_v3len(n->disp);
            float ratio = ulen / fmaxf(n->max_disp, 1e-4f);
            /* Nonlinear tissue stiffening near anatomical collagen limit */
            float k_eff = n->stiffness * (1.0f + 2.8f * ratio * ratio);
            float inv_m = 1.0f / fmaxf(n->mass, 0.05f);

            /* Bilateral tissue coupling between L/R breasts and L/R glutes */
            float coup[3] = { 0.0f, 0.0f, 0.0f };
            if (i == RPHYS_BREAST_L || i == RPHYS_BREAST_R) {
                const RobinSoftNode *o = &w->soft[i == RPHYS_BREAST_L ? RPHYS_BREAST_R : RPHYS_BREAST_L];
                for (int k = 0; k < 3; k++) coup[k] = 0.16f * n->stiffness * (o->disp[k] - n->disp[k]);
            } else if (i == RPHYS_GLUTE_L || i == RPHYS_GLUTE_R) {
                const RobinSoftNode *o = &w->soft[i == RPHYS_GLUTE_L ? RPHYS_GLUTE_R : RPHYS_GLUTE_L];
                for (int k = 0; k < 3; k++) coup[k] = 0.14f * n->stiffness * (o->disp[k] - n->disp[k]);
            }

            for (int k = 0; k < 3; k++) {
                float f_ext = -n->mass * acc_arr[i][k] * n->inertia_scale
                              + n->mass * dg[k] * n->grav_scale * 0.18f;
                float f_int = -k_eff * n->disp[k] - n->damping * n->vel[k] + coup[k];
                float a_tot = (f_ext + f_int) * inv_m;
                n->vel[k] += a_tot * h;
                n->disp[k] += n->vel[k] * h;
            }

            /* Hard anatomical safety sphere */
            ulen = rphys_v3len(n->disp);
            if (ulen > n->max_disp && ulen > 1e-6f) {
                float sc = n->max_disp / ulen;
                for (int k = 0; k < 3; k++) {
                    n->disp[k] *= sc;
                    n->vel[k]  *= 0.45f;
                }
            }
        }
    }

    /* 2. Compute physiological joint-flexion muscle contraction bulge from live pose */
    float knee_b[2] = { 0.0f, 0.0f }, elbow_b[2] = { 0.0f, 0.0f }, hip_b[2] = { 0.0f, 0.0f };
    int pairs_k[2][2] = { { w->b_l_thigh, w->b_l_calf }, { w->b_r_thigh, w->b_r_calf } };
    int pairs_e[2][2] = { { w->b_l_uarm,  w->b_l_farm }, { w->b_r_uarm,  w->b_r_farm } };
    int pairs_h[2][2] = { { w->b_pelvis,  w->b_l_thigh }, { w->b_pelvis, w->b_r_thigh } };
    for (int side = 0; side < 2; side++) {
        if (pairs_k[side][0] >= 0 && pairs_k[side][1] >= 0) {
            const float *m0 = fr->pose + 16 * (size_t)pairs_k[side][0];
            const float *m1 = fr->pose + 16 * (size_t)pairs_k[side][1];
            float d = rphys_clampf(m0[4]*m1[4] + m0[5]*m1[5] + m0[6]*m1[6], -1.0f, 1.0f);
            knee_b[side] = rphys_clampf((w->rest_knee_dot[side] - d) * 0.95f, 0.0f, 1.0f);
        }
        if (pairs_e[side][0] >= 0 && pairs_e[side][1] >= 0) {
            const float *m0 = fr->pose + 16 * (size_t)pairs_e[side][0];
            const float *m1 = fr->pose + 16 * (size_t)pairs_e[side][1];
            float d = rphys_clampf(m0[4]*m1[4] + m0[5]*m1[5] + m0[6]*m1[6], -1.0f, 1.0f);
            elbow_b[side] = rphys_clampf((w->rest_elbow_dot[side] - d) * 0.95f, 0.0f, 1.0f);
        }
        if (pairs_h[side][0] >= 0 && pairs_h[side][1] >= 0) {
            const float *m0 = fr->pose + 16 * (size_t)pairs_h[side][0];
            const float *m1 = fr->pose + 16 * (size_t)pairs_h[side][1];
            float d = rphys_clampf(m0[4]*m1[4] + m0[5]*m1[5] + m0[6]*m1[6], -1.0f, 1.0f);
            hip_b[side] = rphys_clampf(fabsf(w->rest_hip_dot[side] - d) * 0.85f, 0.0f, 1.0f);
        }
    }

    /* 3. Publish RobinSoftBodyState (for bare_body_skin across all 5 undress states) */
    RobinSoftBodyState *st = &w->state;
    st->enabled = w->enabled;
    int any_soft = 0;

    for (int s = 0; s < 2; s++) {
        const RobinSoftNode *br = &w->soft[RPHYS_BREAST_L + s];
        const RobinSoftNode *gl = &w->soft[RPHYS_GLUTE_L  + s];
        const RobinSoftNode *th = &w->soft[RPHYS_THIGH_L  + s];
        const RobinSoftNode *ca = &w->soft[RPHYS_CALF_L   + s];
        const RobinSoftNode *ar = &w->soft[RPHYS_ARM_L    + s];

        for (int k = 0; k < 3; k++) {
            st->chest_disp[s][k] = br->disp[k];
            st->glute_disp[s][k] = gl->disp[k];
            st->thigh_disp[s][k] = th->disp[k];
            st->calf_disp[s][k]  = ca->disp[k];
            st->arm_disp[s][k]   = ar->disp[k];
        }
        /* Volume-preserving squash & stretch strain (compression along Z expands X & Y) */
        float b_sz = rphys_clampf(br->disp[2] / 0.075f, -0.22f, 0.22f);
        float b_sy = rphys_clampf(br->disp[1] / 0.080f, -0.20f, 0.20f);
        st->chest_squash[s][0] = -0.45f * (b_sz + b_sy);
        st->chest_squash[s][1] =  b_sy - 0.35f * b_sz;
        st->chest_squash[s][2] =  b_sz - 0.35f * b_sy;

        float g_sz = rphys_clampf(-gl->disp[2] / 0.085f, -0.18f, 0.18f);
        float g_sy = rphys_clampf( gl->disp[1] / 0.090f, -0.16f, 0.16f);
        st->glute_squash[s][0] = -0.42f * (g_sz + g_sy);
        st->glute_squash[s][1] =  g_sy - 0.30f * g_sz;
        st->glute_squash[s][2] =  g_sz - 0.30f * g_sy;

        st->thigh_bulge[s] = rphys_clampf(0.55f * knee_b[s] + 0.45f * hip_b[s], 0.0f, 1.0f);
        st->calf_bulge[s]  = knee_b[s];
        st->arm_bulge[s]   = elbow_b[s];

        if (rphys_v3len(br->disp) > 5e-5f || rphys_v3len(br->vel) > 5e-4f ||
            rphys_v3len(gl->disp) > 5e-5f || rphys_v3len(gl->vel) > 5e-4f ||
            rphys_v3len(th->disp) > 5e-5f || rphys_v3len(ca->disp) > 5e-5f ||
            rphys_v3len(ar->disp) > 5e-5f || st->thigh_bulge[s] > 0.01f ||
            st->calf_bulge[s] > 0.01f || st->arm_bulge[s] > 0.01f) {
            any_soft = 1;
        }
    }
    const RobinSoftNode *ab = &w->soft[RPHYS_ABDOMEN];
    for (int k = 0; k < 3; k++) st->belly_disp[k] = ab->disp[k];
    float ab_sz = rphys_clampf(ab->disp[2] / 0.085f, -0.12f, 0.12f);
    st->belly_squash[0] = -0.40f * ab_sz;
    st->belly_squash[1] = -0.25f * ab_sz;
    st->belly_squash[2] =  ab_sz;
    if (rphys_v3len(ab->disp) > 5e-5f || rphys_v3len(ab->vel) > 5e-4f) any_soft = 1;
    st->active = any_soft;
    if (any_soft) w->active = 1;

    /* 4. Drive native robin.pack secondary bones (clothed / outer / inner-bare modes) */
    int chest_bones[2] = { w->b_chest_l, w->b_chest_r };
    for (int s = 0; s < 2; s++) {
        const RobinSoftNode *br = &w->soft[RPHYS_BREAST_L + s];
        int cb = chest_bones[s];
        if (cb >= 0) {
            const float *M = fr->pose + 16 * (size_t)cb;
            float dl[3];
            rphys_xform_dir_T(dl, M, br->disp);
            float *ch = fr->chan + 10 * cb;
            ch[0] += dl[0] * 0.85f;
            ch[1] += dl[1] * 0.85f;
            ch[2] += dl[2] * 0.85f;
            /* Rotational swing proportional to tangential displacement */
            float ax[3] = { -br->disp[1] * 14.0f, br->disp[0] * 12.0f, 0.0f };
            float al = rphys_v3len(ax);
            if (al > 1e-4f) {
                float dq[4];
                rphys_q_axis_ang(dq, ax, rphys_clampf(al, 0.0f, 0.22f));
                rphys_qmul(ch + 3, ch + 3, dq);
            }
            /* Volume-preserving squash-stretch scale */
            ch[7] *= (1.0f + st->chest_squash[s][0] * 0.45f);
            ch[8] *= (1.0f + st->chest_squash[s][1] * 0.45f);
            ch[9] *= (1.0f + st->chest_squash[s][2] * 0.45f);
        }
        /* Secondary chest jiggle sub-bones (Skn_L/R_Chest_Cj_01..04) */
        const int *cj = (s == 0) ? w->b_chest_cj_l : w->b_chest_cj_r;
        for (int j = 0; j < 4; j++) {
            if (cj[j] < 0) continue;
            const float *M = fr->pose + 16 * (size_t)cj[j];
            float dl[3];
            rphys_xform_dir_T(dl, M, br->disp);
            float *ch = fr->chan + 10 * cj[j];
            ch[0] += dl[0] * 0.45f;
            ch[1] += dl[1] * 0.45f;
            ch[2] += dl[2] * 0.45f;
        }
        /* Native glute / pelvis soft-tissue bones (Skn_L/R_Pelvis_01..04) */
        const RobinSoftNode *gl = &w->soft[RPHYS_GLUTE_L + s];
        const int *pb = (s == 0) ? w->b_pelvis_l : w->b_pelvis_r;
        for (int j = 0; j < 4; j++) {
            if (pb[j] < 0) continue;
            const float *M = fr->pose + 16 * (size_t)pb[j];
            float dl[3];
            rphys_xform_dir_T(dl, M, gl->disp);
            float *ch = fr->chan + 10 * pb[j];
            ch[0] += dl[0] * 0.65f;
            ch[1] += dl[1] * 0.65f;
            ch[2] += dl[2] * 0.65f;
            ch[7] *= (1.0f + st->glute_squash[s][0] * 0.35f);
            ch[8] *= (1.0f + st->glute_squash[s][1] * 0.35f);
            ch[9] *= (1.0f + st->glute_squash[s][2] * 0.35f);
        }
        /* Native thigh & calf muscle-shake bones */
        int tsb = (s == 0) ? w->b_thigh_shake_l : w->b_thigh_shake_r;
        if (tsb >= 0) {
            const RobinSoftNode *th = &w->soft[RPHYS_THIGH_L + s];
            const float *M = fr->pose + 16 * (size_t)tsb;
            float dl[3];
            rphys_xform_dir_T(dl, M, th->disp);
            float *ch = fr->chan + 10 * tsb;
            ch[0] += dl[0] * 0.75f; ch[1] += dl[1] * 0.75f; ch[2] += dl[2] * 0.75f;
            float mb = 1.0f + st->thigh_bulge[s] * 0.065f;
            ch[7] *= mb; ch[9] *= mb;
        }
        int csb = (s == 0) ? w->b_calf_shake_l : w->b_calf_shake_r;
        if (csb >= 0) {
            const RobinSoftNode *ca = &w->soft[RPHYS_CALF_L + s];
            const float *M = fr->pose + 16 * (size_t)csb;
            float dl[3];
            rphys_xform_dir_T(dl, M, ca->disp);
            float *ch = fr->chan + 10 * csb;
            ch[0] += dl[0] * 0.75f; ch[1] += dl[1] * 0.75f; ch[2] += dl[2] * 0.75f;
            float mb = 1.0f + st->calf_bulge[s] * 0.075f;
            ch[7] *= mb; ch[9] *= mb;
        }
    }
    (void)pk;
}

static void rphys_step_xpbd_chains(RobinPhysWorld *w, const BodyPack *pk, BodyFrame *fr, float dt) {
    if (w->n_nodes <= 0) return;

    /* Compute animated head & target tail positions for each chain node from live pose */
    float h = dt / (float)ROBIN_PHYS_SUBSTEPS;
    float dg[3] = {
        w->grav_arm[0] - w->grav_rest[0],
        w->grav_arm[1] - w->grav_rest[1],
        w->grav_arm[2] - w->grav_rest[2]
    };

    /* Inject queued external touch/drag/swipe impulses */
    for (int i = 0; i < w->n_nodes; i++) {
        RobinXpbdNode *nd = &w->nodes[i];
        for (int k = 0; k < 3; k++) {
            nd->vel[k] += nd->ext_imp[k];
            nd->ext_imp[k] = 0.0f;
        }
    }

    /* 4 XPBD substeps */
    for (int s = 0; s < ROBIN_PHYS_SUBSTEPS; s++) {
        for (int i = 0; i < w->n_nodes; i++) {
            RobinXpbdNode *nd = &w->nodes[i];
            const float *M = fr->pose + 16 * (size_t)nd->bone;
            float head[3] = { M[12], M[13], M[14] };
            float anim_tail[3] = {
                M[12] + M[4] * nd->rest_len,
                M[13] + M[5] * nd->rest_len,
                M[14] + M[6] * nd->rest_len
            };

            /* First-frame snap to rest/animated pose */
            float init_d[3] = { nd->pos[0] - anim_tail[0], nd->pos[1] - anim_tail[1], nd->pos[2] - anim_tail[2] };
            if (rphys_v3len(init_d) > 0.45f) {
                memcpy(nd->pos, anim_tail, sizeof anim_tail);
                memcpy(nd->prev_pos, anim_tail, sizeof anim_tail);
                nd->vel[0] = nd->vel[1] = nd->vel[2] = 0.0f;
                continue;
            }

            /* 1. Symplectic prediction with gravity delta & aerodynamic drag */
            memcpy(nd->prev_pos, nd->pos, sizeof nd->pos);
            float damp = expf(-nd->drag * h);
            float g_scale = (nd->group == RPHYS_GRP_HAIR) ? 0.55f : 0.35f;
            for (int k = 0; k < 3; k++) {
                nd->vel[k] = nd->vel[k] * damp + dg[k] * g_scale * h;
                nd->pos[k] += nd->vel[k] * h;
            }

            /* 2. XPBD shape-matching / bending compliance toward animated target */
            float alpha = nd->compliance / fmaxf(h * h, 1e-6f);
            float w_pull = 1.0f / (1.0f + alpha * nd->inv_mass);
            w_pull = rphys_clampf(w_pull, 0.04f, 0.55f);
            for (int k = 0; k < 3; k++) {
                nd->pos[k] += (anim_tail[k] - nd->pos[k]) * w_pull;
            }

            /* 3. XPBD inextensible distance constraint to live parent joint */
            float anchor[3];
            if (nd->parent_node >= 0) {
                memcpy(anchor, w->nodes[nd->parent_node].pos, sizeof anchor);
            } else {
                memcpy(anchor, head, sizeof anchor);
            }
            float dd[3] = { nd->pos[0] - anchor[0], nd->pos[1] - anchor[1], nd->pos[2] - anchor[2] };
            float dl = rphys_v3len(dd);
            if (dl > 1e-6f) {
                float sc = nd->rest_len / dl;
                nd->pos[0] = anchor[0] + dd[0] * sc;
                nd->pos[1] = anchor[1] + dd[1] * sc;
                nd->pos[2] = anchor[2] + dd[2] * sc;
            } else {
                memcpy(nd->pos, anim_tail, sizeof anim_tail);
            }

            /* 4. Live body-capsule collision projection */
            uint8_t cmask = (nd->group == RPHYS_GRP_CLOTH) ? 2 : 1;
            float p_rad = (nd->group == RPHYS_GRP_HAIR) ? 0.012f : 0.015f;
            for (int c = 0; c < w->n_caps; c++) {
                if ((w->caps[c].mask & cmask) == 0) continue;
                rphys_project_capsule(nd->pos, &w->caps[c], p_rad);
            }

            /* Re-project distance after collision so bone never stretches */
            dd[0] = nd->pos[0] - anchor[0]; dd[1] = nd->pos[1] - anchor[1]; dd[2] = nd->pos[2] - anchor[2];
            dl = rphys_v3len(dd);
            if (dl > 1e-6f) {
                float sc = nd->rest_len / dl;
                nd->pos[0] = anchor[0] + dd[0] * sc;
                nd->pos[1] = anchor[1] + dd[1] * sc;
                nd->pos[2] = anchor[2] + dd[2] * sc;
            }

            /* 5. Update Verlet velocity with anti-explosion clamp */
            for (int k = 0; k < 3; k++) {
                nd->vel[k] = rphys_clampf((nd->pos[k] - nd->prev_pos[k]) / h, -5.0f, 5.0f);
            }
        }
    }

    /* Bake solved XPBD chain orientations back into bone local quaternions */
    for (int i = 0; i < w->n_nodes; i++) {
        RobinXpbdNode *nd = &w->nodes[i];
        const float *M = fr->pose + 16 * (size_t)nd->bone;
        float anchor[3];
        if (nd->parent_node >= 0) memcpy(anchor, w->nodes[nd->parent_node].pos, sizeof anchor);
        else { anchor[0] = M[12]; anchor[1] = M[13]; anchor[2] = M[14]; }

        float anim_dir[3]   = { M[4], M[5], M[6] };
        float solved_dir[3] = { nd->pos[0] - anchor[0], nd->pos[1] - anchor[1], nd->pos[2] - anchor[2] };

        /* Transform both into bone's local frame (where anim_dir == (0,1,0)) */
        float sd_loc[3];
        rphys_xform_dir_T(sd_loc, M, solved_dir);
        float ad_loc[3] = { 0.0f, 1.0f, 0.0f };
        float dq[4];
        rphys_q_between(dq, ad_loc, sd_loc, nd->max_ang);
        if (fabsf(1.0f - dq[0]) > 1e-6f) {
            float *cq = fr->chan + 10 * nd->bone + 3;
            rphys_qmul(cq, cq, dq);
            w->active = 1;
        }
        (void)anim_dir;
    }
    (void)pk;
}

/* Main per-frame physics step: call right after base animation & direct pose overrides */
static int robin_phys_step(RobinPhysWorld *w, const BodyPack *pk, BodyFrame *fr, double dt_in) {
    if (!w || !w->initialized || !pk || !fr || !fr->pose || !fr->deform) return 0;
    if (!w->enabled) {
        w->state.enabled = 0;
        w->state.active = 0;
        w->active = 0;
        return 0;
    }
    float dt = (float)r_clampd(dt_in, 0.0, 0.04);
    if (dt < 1e-5f) dt = 1.0f / 60.0f;

    w->active = 0;

    /* 1. Step Head & Neck rigid-inertial dynamics first (so head motion feeds hair!) */
    rphys_step_head(w, pk, fr, dt);

    /* Recompute FK if head moved so capsules & hair roots see exact head pose */
    if (w->active) body_pose(pk, fr);

    /* 2. Update live body collision capsules */
    rphys_update_capsules(w, fr);

    /* 3. Step XPBD hair, wings & skirt/cloth chains with capsule collision */
    rphys_step_xpbd_chains(w, pk, fr, dt);

    /* 4. Step 11 viscoelastic soft-body & muscle nodes + joint-flexion bulge */
    rphys_step_soft_and_muscles(w, pk, fr, dt);

    return w->active;
}

#ifdef __cplusplus
}
#endif
#endif /* ROBIN_PHYSICS_H */
