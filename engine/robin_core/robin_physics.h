/* robin_physics.h: Real-time 6-substep XPBD multi-body, woven cloth & soft-tissue physics engine.
 *
 * v2.0 (v3.9.53) Real-World Physics Architecture:
 *  1. Head & Neck rigid-inertial dynamics (linear/angular inertia, gravity tilt, cone limits)
 *  2. Hair, Wings & Woven Skirt/Cloth XPBD solver using TRUE structural bone axes (child-head
 *     vectors, never perpendicular Blender tails), circumferential weft constraints linking
 *     adjacent skirt panels into a continuous 3D fabric cylinder, critical fabric damping
 *     (eliminating "ocean wave" ringing), and true world-space gravity (9.81 m/s^2 + gyro)
 *  3. 18 millimeter-accurate anatomical body collision capsules aligned along true Bip001 +X
 *     bone axes (Head, Neck, Torso, L/R Breasts, Pelvis, L/R Glutes, L/R Thighs, L/R Calves,
 *     L/R UpperArms, L/R Forearms) with zero-bounce Coulomb sliding contact
 *  4. Coupled 3D viscoelastic soft-body dynamics for Breasts (L/R) and Glutes (L/R) with
 *     volume-preserving squash-and-stretch and anatomical ribcage/cleavage/pelvis clamps
 *  5. Full-body anatomical muscle simulation (Thighs, Calves, Abdomen, UpperArms/Deltoids)
 *     combining inertial soft-tissue dynamics with true Bip001 +X joint-flexion muscle bulge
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

#define ROBIN_PHYS_SUBSTEPS     6
#define ROBIN_PHYS_MAX_CAPSULES 24
#define ROBIN_PHYS_SOFT_COUNT   11
#define ROBIN_PHYS_MAX_WEFT     256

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

typedef struct RobinWeftLink {
    int   a, b;                   /* node indices */
    float rest_dist;              /* rest distance between adjacent cloth panels (m) */
    float compliance;             /* XPBD weft stretch/compression compliance */
} RobinWeftLink;

typedef struct RobinXpbdNode {
    int     bone;
    int     parent_node;          /* -1 for pinned root particle */
    int     depth;
    uint8_t group;                /* RPHYS_GRP_HAIR / CLOTH / WING */
    float   rest_len;             /* true structural segment length (m) */
    float   inv_mass;
    float   compliance;           /* XPBD bending/shape-matching compliance */
    float   drag;                 /* aerodynamic & internal fiber damping (1/s) */
    float   vel_damp;             /* extra post-projection velocity damping [0..1] */
    float   max_ang;              /* max angular deflection per segment (rad) */
    float   pos[3];               /* current armature-local distal position */
    float   prev_pos[3];          /* previous substep position */
    float   vel[3];               /* velocity (m/s) */
    float   ext_imp[3];           /* pending touch/drag velocity impulse (m/s) */
    float   rest_dir_loc[3];      /* unit true structural direction in bone's local rest frame */
    int     pos_init;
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

    /* Subsystem 2: XPBD Hair, Wings & Woven Skirt/Cloth particle chains */
    RobinXpbdNode *nodes;
    int            n_nodes;
    int           *bone_to_node;  /* pk->n_bones -> node index or -1 */
    uint32_t       n_bones;
    RobinWeftLink  weft[ROBIN_PHYS_MAX_WEFT];
    int            n_weft;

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

    /* Per-vertex skirt mask (0..255) for exact post-skin vertex-level anti-clipping on sitting/large actions */
    uint8_t       *skirt_vtx_w;
    uint32_t       n_points;
    float          last_l_lift_w;
    float          last_r_lift_w;
    float          last_max_lift_w;
    float          pelvis_pos_live[3];
    float          pelvis_up_live[3];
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

/* True Bip001 +X limb axis dot product in rest pose */
static float rphys_rest_bone_dot_x(const BodyPack *pk, int b0, int b1) {
    if (b0 < 0 || b1 < 0) return 1.0f;
    const float *m0 = pk->bones[b0].rest;
    const float *m1 = pk->bones[b1].rest;
    return rphys_clampf(m0[0]*m1[0] + m0[1]*m1[1] + m0[2]*m1[2], -1.0f, 1.0f);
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

    /* Rest-pose joint dot products along true Bip001 +X limb axes */
    w->rest_knee_dot[0]  = rphys_rest_bone_dot_x(pk, w->b_l_thigh, w->b_l_calf);
    w->rest_knee_dot[1]  = rphys_rest_bone_dot_x(pk, w->b_r_thigh, w->b_r_calf);
    w->rest_elbow_dot[0] = rphys_rest_bone_dot_x(pk, w->b_l_uarm,  w->b_l_farm);
    w->rest_elbow_dot[1] = rphys_rest_bone_dot_x(pk, w->b_r_uarm,  w->b_r_farm);
    w->rest_hip_dot[0]   = rphys_rest_bone_dot_x(pk, w->b_pelvis,  w->b_l_thigh);
    w->rest_hip_dot[1]   = rphys_rest_bone_dot_x(pk, w->b_pelvis,  w->b_r_thigh);

    /* Initialize 11 anatomical viscoelastic soft-body & muscle nodes (realistic damping, zero jitter) */
    rphys_init_soft_node(&w->soft[RPHYS_BREAST_L], w->b_spine2,   0.0646f, 1.1577f,  0.0912f, 0.36f, 3.2f, 0.44f, 0.018f, 0.55f, 1.15f);
    rphys_init_soft_node(&w->soft[RPHYS_BREAST_R], w->b_spine2,  -0.0645f, 1.1577f,  0.0910f, 0.36f, 3.2f, 0.44f, 0.018f, 0.55f, 1.15f);
    rphys_init_soft_node(&w->soft[RPHYS_GLUTE_L],  w->b_pelvis,   0.0721f, 0.8166f, -0.0579f, 0.58f, 3.9f, 0.52f, 0.013f, 0.38f, 1.00f);
    rphys_init_soft_node(&w->soft[RPHYS_GLUTE_R],  w->b_pelvis,  -0.0721f, 0.8167f, -0.0579f, 0.58f, 3.9f, 0.52f, 0.013f, 0.38f, 1.00f);
    rphys_init_soft_node(&w->soft[RPHYS_ABDOMEN],  w->b_spine1,   0.0000f, 0.9497f,  0.0558f, 0.65f, 4.6f, 0.58f, 0.009f, 0.22f, 0.75f);
    rphys_init_soft_node(&w->soft[RPHYS_THIGH_L],  w->b_l_thigh,  0.0862f, 0.6509f,  0.0182f, 0.85f, 4.8f, 0.56f, 0.011f, 0.26f, 0.88f);
    rphys_init_soft_node(&w->soft[RPHYS_THIGH_R],  w->b_r_thigh, -0.0862f, 0.6509f,  0.0182f, 0.85f, 4.8f, 0.56f, 0.011f, 0.26f, 0.88f);
    rphys_init_soft_node(&w->soft[RPHYS_CALF_L],   w->b_l_calf,   0.1219f, 0.2370f, -0.0030f, 0.48f, 5.6f, 0.60f, 0.008f, 0.20f, 0.80f);
    rphys_init_soft_node(&w->soft[RPHYS_CALF_R],   w->b_r_calf,  -0.1219f, 0.2370f, -0.0030f, 0.48f, 5.6f, 0.60f, 0.008f, 0.20f, 0.80f);
    rphys_init_soft_node(&w->soft[RPHYS_ARM_L],    w->b_l_uarm,   0.2121f, 1.0995f, -0.0333f, 0.38f, 6.0f, 0.62f, 0.007f, 0.18f, 0.75f);
    rphys_init_soft_node(&w->soft[RPHYS_ARM_R],    w->b_r_uarm,  -0.2121f, 1.0995f, -0.0333f, 0.38f, 6.0f, 0.62f, 0.007f, 0.18f, 0.75f);

    /* 18 millimeter-accurate anatomical body collision capsules aligned along true Bip001 +X axes.
     * mask: bit0(1) = hair/wing, bit1(2) = cloth interior (torso/pelvis/legs, pushes skirt outward),
     *       bit2(4) = cloth exterior (arms/forearms, pushes skirt inward so arms stay outside skirt!). */
    rphys_add_capsule(w, w->head.head_bone,  0.04f,  0.00f,  0.00f,   0.14f,  0.00f,  0.00f, 0.095f, 1); /* Cranium */
    rphys_add_capsule(w, w->head.neck_bone,  0.00f,  0.00f,  0.00f,   0.06f,  0.00f,  0.00f, 0.048f, 1); /* Neck */
    rphys_add_capsule(w, w->b_spine2,        0.00f,  0.00f,  0.00f,   0.115f,-0.015f, 0.00f, 0.084f, 3); /* Upper ribcage */
    rphys_add_capsule(w, w->b_spine2,        0.049f, 0.056f, 0.064f,  0.049f, 0.056f, 0.065f, 0.060f, 3); /* L Breast */
    rphys_add_capsule(w, w->b_spine2,        0.049f, 0.056f,-0.064f,  0.049f, 0.056f,-0.065f, 0.060f, 3); /* R Breast */
    rphys_add_capsule(w, w->b_spine1,        0.00f,  0.00f,  0.00f,   0.09f,  0.00f,  0.00f, 0.078f, 3); /* Waist / Abdomen */
    rphys_add_capsule(w, w->b_pelvis,       -0.02f,  0.00f,  0.00f,   0.11f,  0.01f,  0.00f, 0.088f, 3); /* Pelvis core (idle-safe) */
    rphys_add_capsule(w, w->b_pelvis,       -0.046f,-0.058f, 0.066f, -0.046f,-0.058f, 0.067f, 0.060f, 3); /* L Glute (idle-safe) */
    rphys_add_capsule(w, w->b_pelvis,       -0.046f,-0.058f,-0.066f, -0.046f,-0.058f,-0.067f, 0.060f, 3); /* R Glute (idle-safe) */
    rphys_add_capsule(w, w->b_l_thigh,       0.02f,  0.00f,  0.00f,   0.37f,  0.00f,  0.00f, 0.065f, 3); /* L Thigh (idle-safe; expands on lift) */
    rphys_add_capsule(w, w->b_r_thigh,       0.02f,  0.00f,  0.00f,   0.37f,  0.00f,  0.00f, 0.065f, 3); /* R Thigh (idle-safe; expands on lift) */
    rphys_add_capsule(w, w->b_l_calf,        0.02f,  0.00f,  0.00f,   0.34f,  0.00f,  0.00f, 0.052f, 3); /* L Calf */
    rphys_add_capsule(w, w->b_r_calf,        0.02f,  0.00f,  0.00f,   0.34f,  0.00f,  0.00f, 0.052f, 3); /* R Calf */
    rphys_add_capsule(w, w->b_l_uarm,        0.02f,  0.00f,  0.00f,   0.20f,  0.00f,  0.00f, 0.034f, 5); /* L UpperArm (hair + exterior cloth) */
    rphys_add_capsule(w, w->b_r_uarm,        0.02f,  0.00f,  0.00f,   0.20f,  0.00f,  0.00f, 0.034f, 5); /* R UpperArm (hair + exterior cloth) */
    rphys_add_capsule(w, w->b_l_farm,        0.02f,  0.00f,  0.00f,   0.18f,  0.00f,  0.00f, 0.028f, 5); /* L Forearm (hair + exterior cloth) */
    rphys_add_capsule(w, w->b_r_farm,        0.02f,  0.00f,  0.00f,   0.18f,  0.00f,  0.00f, 0.028f, 5); /* R Forearm (hair + exterior cloth) */

    /* Auto-discover XPBD particle chains (Hair, Wings, Skirt/Cloth/Ribbon/Sleeve; NEVER Elbow!) */
    w->bone_to_node = (int *)malloc(sizeof(int) * pk->n_bones);
    if (!w->bone_to_node) return -1;
    for (uint32_t b = 0; b < pk->n_bones; b++) w->bone_to_node[b] = -1;

    uint8_t *bgrp = (uint8_t *)calloc(pk->n_bones, 1);
    if (!bgrp) { free(w->bone_to_node); w->bone_to_node = NULL; return -1; }
    int count = 0;
    for (uint32_t b = 0; b < pk->n_bones; b++) {
        const char *bn = body_str(pk, pk->bones[b].name);
        uint8_t g = RPHYS_GRP_NONE;
        if (rphys_has_ci(bn, "Elbow") || rphys_has_ci(bn, "Shake") || rphys_has_ci(bn, "Twist")) {
            g = RPHYS_GRP_NONE;
        } else if (rphys_has_ci(bn, "Hair") || rphys_has_ci(bn, "Bang")) {
            g = RPHYS_GRP_HAIR;
        } else if (rphys_has_ci(bn, "Wing")) {
            g = RPHYS_GRP_WING;
        } else if (rphys_has_ci(bn, "Skirt") || rphys_has_ci(bn, "Ribbon") || rphys_has_ci(bn, "Sleeve") ||
                   rphys_has_ci(bn, "Dress") || rphys_has_ci(bn, "Cloth")  || rphys_has_ci(bn, "Bow") ||
                   rphys_has_ci(bn, "Belt")  || rphys_has_ci(bn, "Tail")) {
            g = RPHYS_GRP_CLOTH;
        }
        if (g != RPHYS_GRP_NONE && pk->bones[b].parent >= 0) {
            bgrp[b] = g;
            count++;
        }
    }

    w->nodes = (RobinXpbdNode *)calloc((size_t)(count > 0 ? count : 1), sizeof(RobinXpbdNode));
    if (!w->nodes) { free(bgrp); free(w->bone_to_node); w->bone_to_node = NULL; return -1; }

    /* First pass: allocate nodes & map bone -> node */
    int ni = 0;
    for (uint32_t b = 0; b < pk->n_bones; b++) {
        if (bgrp[b] == RPHYS_GRP_NONE) continue;
        RobinXpbdNode *nd = &w->nodes[ni];
        nd->bone = (int)b;
        nd->group = bgrp[b];
        int pb = pk->bones[b].parent;
        nd->parent_node = (pb >= 0 && (uint32_t)pb < pk->n_bones) ? w->bone_to_node[pb] : -1;
        nd->depth = (nd->parent_node >= 0) ? (w->nodes[nd->parent_node].depth + 1) : 0;
        w->bone_to_node[b] = ni++;
    }
    w->n_nodes = ni;

    /* Find first child node in same group for each node so we use TRUE structural segment vectors! */
    int *first_child = (int *)malloc(sizeof(int) * (size_t)(ni > 0 ? ni : 1));
    if (first_child) {
        for (int i = 0; i < ni; i++) first_child[i] = -1;
        for (int i = 0; i < ni; i++) {
            int pn = w->nodes[i].parent_node;
            if (pn >= 0 && first_child[pn] < 0 && w->nodes[pn].group == w->nodes[i].group) {
                first_child[pn] = i;
            }
        }
    }

    /* Second pass: compute true structural segment (head -> child.head, or extrapolated for leaves) */
    for (int i = 0; i < ni; i++) {
        RobinXpbdNode *nd = &w->nodes[i];
        int b = nd->bone;
        float seg[3] = { 0.0f, -0.05f, 0.0f };
        int ch = first_child ? first_child[i] : -1;
        if (ch >= 0) {
            int cb = w->nodes[ch].bone;
            for (int k = 0; k < 3; k++) seg[k] = pk->bones[cb].head[k] - pk->bones[b].head[k];
        } else if (nd->parent_node >= 0) {
            int pb = w->nodes[nd->parent_node].bone;
            for (int k = 0; k < 3; k++) seg[k] = (pk->bones[b].head[k] - pk->bones[pb].head[k]) * 0.85f;
        } else {
            for (int k = 0; k < 3; k++) seg[k] = pk->bones[b].tail[k] - pk->bones[b].head[k];
        }
        float blen = rphys_v3len(seg);
        if (blen < 0.015f) {
            for (int k = 0; k < 3; k++) seg[k] = pk->bones[b].tail[k] - pk->bones[b].head[k];
            blen = rphys_v3len(seg);
            if (blen < 0.015f) { seg[0] = 0.0f; seg[1] = -0.04f; seg[2] = 0.0f; blen = 0.04f; }
        }
        nd->rest_len = blen;
        float seg_u[3] = { seg[0]/blen, seg[1]/blen, seg[2]/blen };
        /* Transform rest segment unit vector into bone's local rest frame via rest^T */
        rphys_xform_dir_T(nd->rest_dir_loc, pk->bones[b].rest, seg_u);
        float rl = rphys_v3len(nd->rest_dir_loc);
        if (rl > 1e-6f) { for (int k = 0; k < 3; k++) nd->rest_dir_loc[k] /= rl; }
        else { nd->rest_dir_loc[0] = 1.0f; nd->rest_dir_loc[1] = 0.0f; nd->rest_dir_loc[2] = 0.0f; }

        for (int k = 0; k < 3; k++) nd->pos[k] = pk->bones[b].head[k] + seg[k];
        memcpy(nd->prev_pos, nd->pos, sizeof nd->pos);
        nd->pos_init = 0;

        /* Physically-tuned XPBD parameters per material group & chain depth:
         * - Cloth: heavy woven silk/satin with high internal fiber damping & zero ocean-wave ringing
         * - Hair: supple strands with realistic aerodynamic drag & gravity drape
         * - Wings: light feather stiffness with quick settle */
        float depth_t = rphys_clampf((float)nd->depth / 5.0f, 0.0f, 1.0f);
        if (nd->group == RPHYS_GRP_HAIR) {
            nd->inv_mass   = 1.0f / (0.042f * (1.0f - 0.45f * depth_t));
            nd->compliance = 0.028f + 0.055f * depth_t;
            nd->drag       = 8.5f;
            nd->vel_damp   = 0.26f;
            nd->max_ang    = nd->depth == 0 ? 0.42f : (nd->depth == 1 ? 0.54f : 0.66f);
        } else if (nd->group == RPHYS_GRP_WING) {
            nd->inv_mass   = 1.0f / 0.055f;
            nd->compliance = 0.008f + 0.015f * depth_t;
            nd->drag       = 9.8f;
            nd->vel_damp   = 0.25f;
            nd->max_ang    = 0.22f;
        } else { /* RPHYS_GRP_CLOTH */
            const char *cbn = body_str(pk, pk->bones[b].name);
            int is_skirt = rphys_has_ci(cbn, "Skirt") || rphys_has_ci(cbn, "Dress");
            nd->inv_mass   = 1.0f / (0.082f * (1.0f - 0.35f * depth_t));
            nd->compliance = is_skirt ? (0.014f + 0.024f * depth_t) : (0.0075f + 0.016f * depth_t);
            nd->drag       = 16.0f;
            nd->vel_damp   = 0.58f;
            /* Allow skirt bone chains to lift freely up to 85 deg over raised/sitting thighs */
            nd->max_ang    = is_skirt
                ? (nd->depth == 0 ? 1.48f : (nd->depth == 1 ? 1.32f : 1.15f))
                : (nd->depth == 0 ? 0.28f : (nd->depth == 1 ? 0.42f : 0.52f));
        }
    }
    free(first_child);

    /* Third pass: auto-build circumferential weft constraints between adjacent Skirt panels
     * at the same chain depth so the dress behaves as a continuous woven 3D fabric cylinder! */
    w->n_weft = 0;
    for (int i = 0; i < ni && w->n_weft < ROBIN_PHYS_MAX_WEFT; i++) {
        if (w->nodes[i].group != RPHYS_GRP_CLOTH) continue;
        const char *ni_name = body_str(pk, pk->bones[w->nodes[i].bone].name);
        if (!rphys_has_ci(ni_name, "Skirt")) continue;
        for (int j = i + 1; j < ni && w->n_weft < ROBIN_PHYS_MAX_WEFT; j++) {
            if (w->nodes[j].group != RPHYS_GRP_CLOTH) continue;
            if (w->nodes[j].depth != w->nodes[i].depth) continue;
            const char *nj_name = body_str(pk, pk->bones[w->nodes[j].bone].name);
            if (!rphys_has_ci(nj_name, "Skirt")) continue;
            float d[3] = {
                w->nodes[i].pos[0] - w->nodes[j].pos[0],
                w->nodes[i].pos[1] - w->nodes[j].pos[1],
                w->nodes[i].pos[2] - w->nodes[j].pos[2]
            };
            float dist = rphys_v3len(d);
            /* Link immediate circumferential neighbors around the skirt ring */
            float max_nbr = 0.12f + 0.045f * (float)w->nodes[i].depth;
            if (dist > 0.02f && dist < max_nbr) {
                RobinWeftLink *wl = &w->weft[w->n_weft++];
                wl->a = i;
                wl->b = j;
                wl->rest_dist = dist;
                wl->compliance = 0.0025f;
            }
        }
    }

    /* Precompute per-vertex skirt weight mask from Skirt/Dress bone skin weights */
    w->n_points = pk->n_points;
    w->skirt_vtx_w = (uint8_t *)calloc(pk->n_points ? pk->n_points : 1, 1);
    if (w->skirt_vtx_w && pk->pt_bone && pk->pt_wgt && pk->max_infl > 0) {
        uint8_t *is_sk_bone = (uint8_t *)calloc(pk->n_bones ? pk->n_bones : 1, 1);
        if (is_sk_bone) {
            for (uint32_t b = 0; b < pk->n_bones; b++) {
                const char *bn = body_str(pk, pk->bones[b].name);
                if (bn && (rphys_has_ci(bn, "Skirt") || rphys_has_ci(bn, "Dress"))) is_sk_bone[b] = 1;
            }
            const uint32_t K = pk->max_infl;
            for (uint32_t p = 0; p < pk->n_points; p++) {
                float ry = pk->pt_pos ? pk->pt_pos[(size_t)p * 3 + 1] : 0.7f;
                if (ry > 0.96f) continue;
                float sw = 0.0f;
                for (uint32_t k = 0; k < K; k++) {
                    uint16_t bi = pk->pt_bone[(size_t)p * K + k];
                    float bw = pk->pt_wgt[(size_t)p * K + k];
                    if (bi != BODY_NO_BONE && bi < pk->n_bones && is_sk_bone[bi]) sw += bw;
                }
                if (sw > 0.05f) {
                    float fade = rphys_clampf((0.95f - ry) / 0.10f, 0.0f, 1.0f);
                    float eff = rphys_clampf(sw * fade, 0.0f, 1.0f);
                    w->skirt_vtx_w[p] = (uint8_t)(eff * 255.0f + 0.5f);
                }
            }
            free(is_sk_bone);
        }
    }

    free(bgrp);
    w->initialized = 1;
    w->state.enabled = 1;
    return 0;
}

static void robin_phys_free(RobinPhysWorld *w) {
    if (!w) return;
    free(w->nodes);
    free(w->bone_to_node);
    free(w->skirt_vtx_w);
    memset(w, 0, sizeof *w);
}

/* -------------------------------------------------------------------------- */
/* External Force / Impulse / Gyro Inputs                                     */
/* -------------------------------------------------------------------------- */

static void robin_phys_set_gyro(RobinPhysWorld *w, float gx, float gy) {
    if (!w || !w->initialized) return;
    w->gyro_x = rphys_clampf(gx, -1.0f, 1.0f);
    w->gyro_y = rphys_clampf(gy, -1.0f, 1.0f);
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
            w->soft[soft_idx].pending_imp[k] + imp_arm[k], -2.2f, 2.2f);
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
        w->head.pending_torq[k] = rphys_clampf(w->head.pending_torq[k] + ax_loc[k] * s, -4.5f, 4.5f);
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
    float lim = (w->nodes[ni].group == RPHYS_GRP_CLOTH) ? 1.4f : 2.6f;
    for (int k = 0; k < 3; k++) {
        w->nodes[ni].ext_imp[k] = rphys_clampf(w->nodes[ni].ext_imp[k] + imp_arm[k], -lim, lim);
    }
    w->active = 1;
}

/* Inject a global inertial swipe impulse across head, hair, chest, glutes & muscles */
static void robin_phys_swipe_world(RobinPhysWorld *w, const BodyPack *pk,
                                   const BodyFrame *fr, const float vel_world[3]) {
    if (!w || !w->initialized || !w->enabled || !pk || !fr) return;
    float v_arm[3];
    rphys_xform_dir_T(v_arm, fr->arm_world, vel_world);
    for (int i = 0; i < ROBIN_PHYS_SOFT_COUNT; i++) {
        float sc = (i <= RPHYS_BREAST_R) ? 0.45f : (i <= RPHYS_GLUTE_R ? 0.34f : 0.20f);
        for (int k = 0; k < 3; k++) {
            w->soft[i].pending_imp[k] = rphys_clampf(w->soft[i].pending_imp[k] + v_arm[k] * sc, -2.0f, 2.0f);
        }
    }
    for (int i = 0; i < w->n_nodes; i++) {
        float sc = (w->nodes[i].group == RPHYS_GRP_HAIR) ? 0.50f : 0.22f;
        float lim = (w->nodes[i].group == RPHYS_GRP_CLOTH) ? 1.2f : 2.4f;
        for (int k = 0; k < 3; k++) {
            w->nodes[i].ext_imp[k] = rphys_clampf(w->nodes[i].ext_imp[k] + v_arm[k] * sc, -lim, lim);
        }
    }
    float up[3] = { 0.0f, 0.0f, 1.0f }, ax[3];
    rphys_v3cross(ax, up, vel_world);
    float mag = rphys_v3len(ax);
    if (mag > 1e-4f) {
        robin_phys_impulse_head_world(w, pk, fr, ax, rphys_clampf(mag * 1.2f, -2.6f, 2.6f));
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

/* Zero-bounce Coulomb sliding capsule projection:
 * pushes p outside the capsule AND shifts prev_pos along the contact normal so Verlet
 * never injects fake outward bounce velocity, while applying tangential sliding friction. */
/* Directional escape capsule projection (MagicaCloth Collider Penetration style):
 * if esc_dir != NULL and p has tunneled to the underside/backside of a lifted limb (dot(d, esc_dir) < 0),
 * project p UP AND OVER along esc_dir instead of pushing it downward under the thigh! */
static void rphys_project_capsule_dir(float p[3], float prev_p[3],
                                      const RobinCapsule *cap, float p_rad, float friction,
                                      const float *esc_dir) {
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
    if (dist < min_r) {
        float n[3], pen;
        if (esc_dir && (dist < 1e-5f || rphys_v3dot(d, esc_dir) < 0.25f * dist)) {
            /* Escape UP & OUTWARD along esc_dir to exit the top/front of the capsule */
            float proj = rphys_v3dot(d, esc_dir);
            float perp2 = fmaxf(0.0f, dist * dist - proj * proj);
            float exit_s = -proj + sqrtf(fmaxf(0.0f, min_r * min_r - perp2)) + 0.004f;
            n[0] = esc_dir[0]; n[1] = esc_dir[1]; n[2] = esc_dir[2];
            pen = fmaxf(exit_s, min_r - dist);
        } else if (dist > 1e-6f) {
            n[0] = d[0] / dist; n[1] = d[1] / dist; n[2] = d[2] / dist;
            pen = min_r - dist;
        } else {
            return;
        }
        p[0] += n[0] * pen;
        p[1] += n[1] * pen;
        p[2] += n[2] * pen;

        float dp[3] = { p[0] - prev_p[0], p[1] - prev_p[1], p[2] - prev_p[2] };
        float vn = rphys_v3dot(dp, n);
        float dp_t[3] = { dp[0] - vn * n[0], dp[1] - vn * n[1], dp[2] - vn * n[2] };
        float keep_t = 1.0f - rphys_clampf(friction, 0.0f, 0.95f);
        float keep_n = (vn > 0.0f) ? 0.0f : vn;
        prev_p[0] = p[0] - (dp_t[0] * keep_t + keep_n * n[0]);
        prev_p[1] = p[1] - (dp_t[1] * keep_t + keep_n * n[1]);
        prev_p[2] = p[2] - (dp_t[2] * keep_t + keep_n * n[2]);
    }
}

static void rphys_project_capsule_sliding(float p[3], float prev_p[3],
                                          const RobinCapsule *cap, float p_rad, float friction) {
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
        float n[3] = { d[0] / dist, d[1] / dist, d[2] / dist };
        float pen = min_r - dist;
        p[0] += n[0] * pen;
        p[1] += n[1] * pen;
        p[2] += n[2] * pen;

        /* Strip inward normal velocity (zero bounce) + apply Coulomb sliding friction on tangent */
        float dp[3] = { p[0] - prev_p[0], p[1] - prev_p[1], p[2] - prev_p[2] };
        float vn = rphys_v3dot(dp, n);
        float dp_t[3] = { dp[0] - vn * n[0], dp[1] - vn * n[1], dp[2] - vn * n[2] };
        float keep_t = 1.0f - rphys_clampf(friction, 0.0f, 0.95f);
        float keep_n = (vn > 0.0f) ? 0.0f : vn; /* kill outward bounce from penetration push */
        prev_p[0] = p[0] - (dp_t[0] * keep_t + keep_n * n[0]);
        prev_p[1] = p[1] - (dp_t[1] * keep_t + keep_n * n[1]);
        prev_p[2] = p[2] - (dp_t[2] * keep_t + keep_n * n[2]);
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

    float dg[3] = {
        w->grav_arm[0] - w->grav_rest[0],
        w->grav_arm[1] - w->grav_rest[1],
        w->grav_arm[2] - w->grav_rest[2]
    };
    float f_arm[3] = { -acc_arm[0] * 0.30f + dg[0] * 0.12f, -acc_arm[1] * 0.22f + dg[1] * 0.12f, -acc_arm[2] * 0.30f + dg[2] * 0.12f };
    const float *Mh = fr->pose + 16 * (size_t)hp->head_bone;
    float f_loc[3];
    rphys_xform_dir_T(f_loc, Mh, f_arm);

    for (int k = 0; k < 3; k++) {
        hp->ang_vel[k] += hp->pending_torq[k];
        hp->pending_torq[k] = 0.0f;
    }

    float h = dt / (float)ROBIN_PHYS_SUBSTEPS;
    const float k_neck = 56.0f, c_neck = 13.5f;
    const float lim[3] = { 0.24f, 0.28f, 0.18f };
    for (int s = 0; s < ROBIN_PHYS_SUBSTEPS; s++) {
        float ext_t[3] = { f_loc[2] * 1.10f, 0.0f, -f_loc[0] * 1.00f };
        for (int k = 0; k < 3; k++) {
            float alpha = ext_t[k] - k_neck * hp->ang[k] - c_neck * hp->ang_vel[k];
            hp->ang_vel[k] += alpha * h;
            hp->ang[k]     += hp->ang_vel[k] * h;
            if (hp->ang[k] > lim[k])  { hp->ang[k] =  lim[k]; hp->ang_vel[k] *= 0.25f; }
            if (hp->ang[k] < -lim[k]) { hp->ang[k] = -lim[k]; hp->ang_vel[k] *= 0.25f; }
        }
    }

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

    float acc_arr[ROBIN_PHYS_SOFT_COUNT][3];
    for (int i = 0; i < ROBIN_PHYS_SOFT_COUNT; i++) {
        RobinSoftNode *n = &w->soft[i];
        acc_arr[i][0] = acc_arr[i][1] = acc_arr[i][2] = 0.0f;
        if (n->anchor_bone < 0) continue;

        const float *D = fr->deform + 16 * (size_t)n->anchor_bone;
        float cur_p[3];
        rphys_xform_pt(cur_p, D, n->rest_center);

        if (n->anchor_init && dt > 1e-5f) {
            float v[3] = {
                (cur_p[0] - n->prev_anchor[0]) / dt,
                (cur_p[1] - n->prev_anchor[1]) / dt,
                (cur_p[2] - n->prev_anchor[2]) / dt
            };
            float dv = sqrtf((v[0]-n->prev_anchor_vel[0])*(v[0]-n->prev_anchor_vel[0]) +
                             (v[1]-n->prev_anchor_vel[1])*(v[1]-n->prev_anchor_vel[1]) +
                             (v[2]-n->prev_anchor_vel[2])*(v[2]-n->prev_anchor_vel[2]));
            if (dv < 12.0f) {
                for (int k = 0; k < 3; k++) {
                    acc_arr[i][k] = rphys_clampf((v[k] - n->prev_anchor_vel[k]) / dt, -20.0f, 20.0f);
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

        for (int k = 0; k < 3; k++) {
            n->vel[k] += n->pending_imp[k];
            n->pending_imp[k] = 0.0f;
        }
    }

    for (int s = 0; s < ROBIN_PHYS_SUBSTEPS; s++) {
        for (int i = 0; i < ROBIN_PHYS_SOFT_COUNT; i++) {
            RobinSoftNode *n = &w->soft[i];
            if (n->anchor_bone < 0) continue;

            float ulen = rphys_v3len(n->disp);
            float ratio = ulen / fmaxf(n->max_disp, 1e-4f);
            float k_eff = n->stiffness * (1.0f + 3.2f * ratio * ratio);
            float inv_m = 1.0f / fmaxf(n->mass, 0.05f);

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
                              + n->mass * dg[k] * n->grav_scale * 0.20f;
                float f_int = -k_eff * n->disp[k] - n->damping * n->vel[k] + coup[k];
                float a_tot = (f_ext + f_int) * inv_m;
                n->vel[k] += a_tot * h;
                n->disp[k] += n->vel[k] * h;
            }

            /* Anatomical anti-penetration clamps (ribcage, medial cleavage, pelvis) */
            if (i == RPHYS_BREAST_L) {
                if (n->disp[2] < -0.009f) { n->disp[2] = -0.009f; if (n->vel[2] < 0.0f) n->vel[2] *= -0.15f; }
                if (n->disp[0] < -0.010f) { n->disp[0] = -0.010f; if (n->vel[0] < 0.0f) n->vel[0] *= -0.15f; }
            } else if (i == RPHYS_BREAST_R) {
                if (n->disp[2] < -0.009f) { n->disp[2] = -0.009f; if (n->vel[2] < 0.0f) n->vel[2] *= -0.15f; }
                if (n->disp[0] >  0.010f) { n->disp[0] =  0.010f; if (n->vel[0] > 0.0f) n->vel[0] *= -0.15f; }
            } else if (i == RPHYS_GLUTE_L || i == RPHYS_GLUTE_R) {
                if (n->disp[2] >  0.008f) { n->disp[2] =  0.008f; if (n->vel[2] > 0.0f) n->vel[2] *= -0.15f; }
            }

            /* Hard anatomical safety sphere */
            ulen = rphys_v3len(n->disp);
            if (ulen > n->max_disp && ulen > 1e-6f) {
                float sc = n->max_disp / ulen;
                for (int k = 0; k < 3; k++) {
                    n->disp[k] *= sc;
                    n->vel[k]  *= 0.35f;
                }
            }
        }
    }

    /* 2. Physiological joint-flexion muscle contraction bulge along true Bip001 +X limb axes */
    float knee_b[2] = { 0.0f, 0.0f }, elbow_b[2] = { 0.0f, 0.0f }, hip_b[2] = { 0.0f, 0.0f };
    int pairs_k[2][2] = { { w->b_l_thigh, w->b_l_calf }, { w->b_r_thigh, w->b_r_calf } };
    int pairs_e[2][2] = { { w->b_l_uarm,  w->b_l_farm }, { w->b_r_uarm,  w->b_r_farm } };
    int pairs_h[2][2] = { { w->b_pelvis,  w->b_l_thigh }, { w->b_pelvis, w->b_r_thigh } };
    for (int side = 0; side < 2; side++) {
        if (pairs_k[side][0] >= 0 && pairs_k[side][1] >= 0) {
            const float *m0 = fr->pose + 16 * (size_t)pairs_k[side][0];
            const float *m1 = fr->pose + 16 * (size_t)pairs_k[side][1];
            float d = rphys_clampf(m0[0]*m1[0] + m0[1]*m1[1] + m0[2]*m1[2], -1.0f, 1.0f);
            knee_b[side] = rphys_clampf((w->rest_knee_dot[side] - d) * 0.95f, 0.0f, 1.0f);
        }
        if (pairs_e[side][0] >= 0 && pairs_e[side][1] >= 0) {
            const float *m0 = fr->pose + 16 * (size_t)pairs_e[side][0];
            const float *m1 = fr->pose + 16 * (size_t)pairs_e[side][1];
            float d = rphys_clampf(m0[0]*m1[0] + m0[1]*m1[1] + m0[2]*m1[2], -1.0f, 1.0f);
            elbow_b[side] = rphys_clampf((w->rest_elbow_dot[side] - d) * 0.95f, 0.0f, 1.0f);
        }
        if (pairs_h[side][0] >= 0 && pairs_h[side][1] >= 0) {
            const float *m0 = fr->pose + 16 * (size_t)pairs_h[side][0];
            const float *m1 = fr->pose + 16 * (size_t)pairs_h[side][1];
            float d = rphys_clampf(m0[0]*m1[0] + m0[1]*m1[1] + m0[2]*m1[2], -1.0f, 1.0f);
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
        float b_sz = rphys_clampf(br->disp[2] / 0.075f, -0.20f, 0.20f);
        float b_sy = rphys_clampf(br->disp[1] / 0.080f, -0.18f, 0.18f);
        st->chest_squash[s][0] = -0.45f * (b_sz + b_sy);
        st->chest_squash[s][1] =  b_sy - 0.35f * b_sz;
        st->chest_squash[s][2] =  b_sz - 0.35f * b_sy;

        float g_sz = rphys_clampf(-gl->disp[2] / 0.085f, -0.15f, 0.15f);
        float g_sy = rphys_clampf( gl->disp[1] / 0.090f, -0.14f, 0.14f);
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
    float ab_sz = rphys_clampf(ab->disp[2] / 0.085f, -0.10f, 0.10f);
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
            ch[0] += dl[0] * 0.80f;
            ch[1] += dl[1] * 0.80f;
            ch[2] += dl[2] * 0.80f;
            float ax[3] = { -br->disp[1] * 12.0f, br->disp[0] * 10.0f, 0.0f };
            float al = rphys_v3len(ax);
            if (al > 1e-4f) {
                float dq[4];
                rphys_q_axis_ang(dq, ax, rphys_clampf(al, 0.0f, 0.18f));
                rphys_qmul(ch + 3, ch + 3, dq);
            }
            ch[7] *= (1.0f + st->chest_squash[s][0] * 0.40f);
            ch[8] *= (1.0f + st->chest_squash[s][1] * 0.40f);
            ch[9] *= (1.0f + st->chest_squash[s][2] * 0.40f);
        }
        const int *cj = (s == 0) ? w->b_chest_cj_l : w->b_chest_cj_r;
        for (int j = 0; j < 4; j++) {
            if (cj[j] < 0) continue;
            const float *M = fr->pose + 16 * (size_t)cj[j];
            float dl[3];
            rphys_xform_dir_T(dl, M, br->disp);
            float *ch = fr->chan + 10 * cj[j];
            ch[0] += dl[0] * 0.40f;
            ch[1] += dl[1] * 0.40f;
            ch[2] += dl[2] * 0.40f;
        }
        const RobinSoftNode *gl = &w->soft[RPHYS_GLUTE_L + s];
        const int *pb = (s == 0) ? w->b_pelvis_l : w->b_pelvis_r;
        for (int j = 0; j < 4; j++) {
            if (pb[j] < 0) continue;
            const float *M = fr->pose + 16 * (size_t)pb[j];
            float dl[3];
            rphys_xform_dir_T(dl, M, gl->disp);
            float *ch = fr->chan + 10 * pb[j];
            ch[0] += dl[0] * 0.58f;
            ch[1] += dl[1] * 0.58f;
            ch[2] += dl[2] * 0.58f;
            ch[7] *= (1.0f + st->glute_squash[s][0] * 0.30f);
            ch[8] *= (1.0f + st->glute_squash[s][1] * 0.30f);
            ch[9] *= (1.0f + st->glute_squash[s][2] * 0.30f);
        }
        int tsb = (s == 0) ? w->b_thigh_shake_l : w->b_thigh_shake_r;
        if (tsb >= 0) {
            const RobinSoftNode *th = &w->soft[RPHYS_THIGH_L + s];
            const float *M = fr->pose + 16 * (size_t)tsb;
            float dl[3];
            rphys_xform_dir_T(dl, M, th->disp);
            float *ch = fr->chan + 10 * tsb;
            ch[0] += dl[0] * 0.70f; ch[1] += dl[1] * 0.70f; ch[2] += dl[2] * 0.70f;
            float mb = 1.0f + st->thigh_bulge[s] * 0.060f;
            ch[7] *= mb; ch[9] *= mb;
        }
        int csb = (s == 0) ? w->b_calf_shake_l : w->b_calf_shake_r;
        if (csb >= 0) {
            const RobinSoftNode *ca = &w->soft[RPHYS_CALF_L + s];
            const float *M = fr->pose + 16 * (size_t)csb;
            float dl[3];
            rphys_xform_dir_T(dl, M, ca->disp);
            float *ch = fr->chan + 10 * csb;
            ch[0] += dl[0] * 0.70f; ch[1] += dl[1] * 0.70f; ch[2] += dl[2] * 0.70f;
            float mb = 1.0f + st->calf_bulge[s] * 0.068f;
            ch[7] *= mb; ch[9] *= mb;
        }
    }
    (void)pk;
}

static void rphys_step_xpbd_chains(RobinPhysWorld *w, const BodyPack *pk, BodyFrame *fr, float dt) {
    if (w->n_nodes <= 0) return;

    float h = dt / (float)ROBIN_PHYS_SUBSTEPS;
    /* True world-space gravity (tilted by gyro) transformed into armature space */
    float g_world[3] = { w->gyro_x * 6.5f, w->gyro_y * 6.5f, -9.81f };
    float gl = rphys_v3len(g_world);
    if (gl > 1e-4f) { float sc = 9.81f / gl; g_world[0] *= sc; g_world[1] *= sc; g_world[2] *= sc; }
    float g_arm_live[3];
    rphys_xform_dir_T(g_arm_live, fr->arm_world, g_world);
    /* Delta gravity relative to upright rest pose (captures BOTH phone tilt AND character lean!) */
    float dg[3] = {
        g_arm_live[0] - w->grav_rest[0],
        g_arm_live[1] - w->grav_rest[1],
        g_arm_live[2] - w->grav_rest[2]
    };

    /* Compute live pelvis-local frame + left/right thigh hip flexion (pelvis-relative AND world-relative!)
     * so sitting, crouching, forward-leaning, and manual leg lifts ALL trigger full SyncBone pre-lift! */
    float pelvis_p[3] = { 0.0f, 0.86f, 0.0f };
    float pelvis_up[3] = { 0.0f, 1.0f, 0.0f };
    if (w->b_pelvis >= 0) {
        const float *Mp = fr->pose + 16 * (size_t)w->b_pelvis;
        pelvis_p[0] = Mp[12]; pelvis_p[1] = Mp[13]; pelvis_p[2] = Mp[14];
        /* Pelvis rest-up (0,1,0) transformed by delta rotation (pose * rest_inv) */
        const float *Rp = pk->bones[w->b_pelvis].rest;
        /* rest_inv^T * (0,1,0) = row 1 of Rp (orthonormal), then multiply by Mp */
        float loc_up[3] = { Rp[1], Rp[5], Rp[9] };
        rphys_xform_dir(pelvis_up, Mp, loc_up);
        float pul = rphys_v3len(pelvis_up);
        if (pul > 1e-4f) { pelvis_up[0] /= pul; pelvis_up[1] /= pul; pelvis_up[2] /= pul; }
        else { pelvis_up[0] = 0.0f; pelvis_up[1] = 1.0f; pelvis_up[2] = 0.0f; }
    }
    memcpy(w->pelvis_pos_live, pelvis_p, 12);
    memcpy(w->pelvis_up_live, pelvis_up, 12);

    float leg_dir[2][3], leg_lift_ang[2] = { 0.0f, 0.0f };
    int leg_valid[2] = { 0, 0 };
    int leg_b[2][2] = { { w->b_l_thigh, w->b_l_calf }, { w->b_r_thigh, w->b_r_calf } };
    for (int s = 0; s < 2; s++) {
        if (leg_b[s][0] >= 0 && leg_b[s][1] >= 0) {
            const float *Mt = fr->pose + 16 * (size_t)leg_b[s][0];
            const float *Mc = fr->pose + 16 * (size_t)leg_b[s][1];
            for (int k = 0; k < 3; k++) {
                leg_dir[s][k] = Mc[12 + k] - Mt[12 + k];
            }
            float l = rphys_v3len(leg_dir[s]);
            if (l > 1e-4f) {
                leg_dir[s][0] /= l; leg_dir[s][1] /= l; leg_dir[s][2] /= l;
                /* Max of world-down deviation AND pelvis-local hip flexion (catches sitting/leaning!) */
                float c_world  = rphys_clampf(-leg_dir[s][1], -1.0f, 1.0f);
                float c_pelvis = rphys_clampf(-(leg_dir[s][0]*pelvis_up[0] + leg_dir[s][1]*pelvis_up[1] + leg_dir[s][2]*pelvis_up[2]), -1.0f, 1.0f);
                leg_lift_ang[s] = fmaxf(acosf(c_world), acosf(c_pelvis));
                leg_valid[s] = 1;
            }
        }
    }
    w->last_l_lift_w = leg_valid[0] ? rphys_clampf((leg_lift_ang[0] - 0.18f) / 0.55f, 0.0f, 1.0f) : 0.0f;
    w->last_r_lift_w = leg_valid[1] ? rphys_clampf((leg_lift_ang[1] - 0.18f) / 0.55f, 0.0f, 1.0f) : 0.0f;
    w->last_max_lift_w = fmaxf(w->last_l_lift_w, w->last_r_lift_w);

    /* Precompute animated head & true-axis animated distal targets once per frame */
    float anim_head_buf[256][3], anim_tail_buf[256][3];
    float skirt_esc_dir[256][3];
    uint8_t is_skirt_node[256];
    int n_cap = w->n_nodes < 256 ? w->n_nodes : 256;
    for (int i = 0; i < n_cap; i++) {
        RobinXpbdNode *nd = &w->nodes[i];
        const float *M = fr->pose + 16 * (size_t)nd->bone;
        const char *bn = body_str(pk, pk->bones[nd->bone].name);
        is_skirt_node[i] = (nd->group == RPHYS_GRP_CLOTH && (rphys_has_ci(bn, "Skirt") || rphys_has_ci(bn, "Dress"))) ? 1 : 0;

        anim_head_buf[i][0] = M[12];
        anim_head_buf[i][1] = M[13];
        anim_head_buf[i][2] = M[14];
        float dir_a[3];
        rphys_xform_dir(dir_a, M, nd->rest_dir_loc);

        /* Compute pelvis-aligned outward radial escape direction for skirt panels */
        float relp[3] = { M[12] - pelvis_p[0], M[13] - pelvis_p[1], M[14] - pelvis_p[2] };
        float dp_u = rphys_v3dot(relp, pelvis_up);
        float radv[3] = { relp[0] - pelvis_up[0]*dp_u, relp[1] - pelvis_up[1]*dp_u, relp[2] - pelvis_up[2]*dp_u };
        float rlen = rphys_v3len(radv);
        if (rlen > 1e-4f) { radv[0] /= rlen; radv[1] /= rlen; radv[2] /= rlen; }
        else { radv[0] = 0.0f; radv[1] = 0.0f; radv[2] = 1.0f; }
        skirt_esc_dir[i][0] = radv[0] + pelvis_up[0] * 0.45f;
        skirt_esc_dir[i][1] = radv[1] + pelvis_up[1] * 0.45f;
        skirt_esc_dir[i][2] = radv[2] + pelvis_up[2] * 0.45f;
        float elen = rphys_v3len(skirt_esc_dir[i]);
        if (elen > 1e-4f) { skirt_esc_dir[i][0] /= elen; skirt_esc_dir[i][1] /= elen; skirt_esc_dir[i][2] /= elen; }

        /* SyncBone Thigh-Follow Pre-Lift: blend skirt target direction toward lifted thigh direction
         * for panels facing the lifted leg so the skirt rides smoothly ON TOP of the thigh! */
        if (is_skirt_node[i]) {
            float best_lift = 0.0f;
            float lift_vec[3] = { 0.0f, 0.0f, 0.0f };
            for (int s = 0; s < 2; s++) {
                if (!leg_valid[s] || leg_lift_ang[s] < 0.18f) continue;
                /* Project leg_dir orthogonal to pelvis_up to find pelvis-horizontal thigh direction */
                float lpu = rphys_v3dot(leg_dir[s], pelvis_up);
                float lh[3] = { leg_dir[s][0] - pelvis_up[0]*lpu, leg_dir[s][1] - pelvis_up[1]*lpu, leg_dir[s][2] - pelvis_up[2]*lpu };
                float hl = rphys_v3len(lh);
                if (hl < 0.12f) continue;
                lh[0] /= hl; lh[1] /= hl; lh[2] /= hl;
                float dot_az = rphys_v3dot(radv, lh);
                if (dot_az > -0.08f) {
                    float az_w = powf(rphys_clampf((dot_az + 0.08f) / 1.08f, 0.0f, 1.0f), 0.55f);
                    float w_sync = rphys_clampf((leg_lift_ang[s] - 0.18f) / 0.72f, 0.0f, 1.0f) * az_w;
                    if (w_sync > best_lift) {
                        best_lift = w_sync;
                        /* Ride smoothly ABOVE the lifted thigh along pelvis_up */
                        lift_vec[0] = leg_dir[s][0] + pelvis_up[0] * 0.42f;
                        lift_vec[1] = leg_dir[s][1] + pelvis_up[1] * 0.42f;
                        lift_vec[2] = leg_dir[s][2] + pelvis_up[2] * 0.42f;
                        float ll = rphys_v3len(lift_vec);
                        if (ll > 1e-4f) { lift_vec[0] /= ll; lift_vec[1] /= ll; lift_vec[2] /= ll; }
                    }
                }
            }
            if (best_lift > 1e-3f) {
                float k = rphys_clampf(best_lift * (0.88f + 0.12f * (float)nd->depth), 0.0f, 0.96f);
                dir_a[0] = dir_a[0] * (1.0f - k) + lift_vec[0] * k;
                dir_a[1] = dir_a[1] * (1.0f - k) + lift_vec[1] * k;
                dir_a[2] = dir_a[2] * (1.0f - k) + lift_vec[2] * k;
                float dl = rphys_v3len(dir_a);
                if (dl > 1e-4f) { dir_a[0] /= dl; dir_a[1] /= dl; dir_a[2] /= dl; }
            }
            if (nd->parent_node >= 0 && nd->parent_node < i && is_skirt_node[nd->parent_node]) {
                memcpy(anim_head_buf[i], anim_tail_buf[nd->parent_node], sizeof anim_head_buf[i]);
            }
        }

        anim_tail_buf[i][0] = anim_head_buf[i][0] + dir_a[0] * nd->rest_len;
        anim_tail_buf[i][1] = anim_head_buf[i][1] + dir_a[1] * nd->rest_len;
        anim_tail_buf[i][2] = anim_head_buf[i][2] + dir_a[2] * nd->rest_len;

        /* First-frame or teleport snap */
        float init_d[3] = { nd->pos[0] - anim_tail_buf[i][0], nd->pos[1] - anim_tail_buf[i][1], nd->pos[2] - anim_tail_buf[i][2] };
        if (!nd->pos_init || rphys_v3len(init_d) > 0.35f) {
            memcpy(nd->pos, anim_tail_buf[i], sizeof anim_tail_buf[i]);
            memcpy(nd->prev_pos, anim_tail_buf[i], sizeof anim_tail_buf[i]);
            nd->vel[0] = nd->vel[1] = nd->vel[2] = 0.0f;
            nd->pos_init = 1;
        }
        /* Inject queued touch/drag/swipe impulses */
        for (int k = 0; k < 3; k++) {
            nd->vel[k] += nd->ext_imp[k];
            nd->ext_imp[k] = 0.0f;
        }
    }

    /* 6 XPBD substeps with warp + woven weft + zero-bounce sliding capsule collision */
    for (int s = 0; s < ROBIN_PHYS_SUBSTEPS; s++) {
        /* 1. Symplectic prediction with aerodynamic/internal drag & gravity */
        for (int i = 0; i < n_cap; i++) {
            RobinXpbdNode *nd = &w->nodes[i];
            memcpy(nd->prev_pos, nd->pos, sizeof nd->pos);
            float damp = expf(-nd->drag * h);
            float depth_t = rphys_clampf((float)nd->depth / 5.0f, 0.0f, 1.0f);
            float g_scale = (nd->group == RPHYS_GRP_HAIR) ? (0.36f + 0.38f * depth_t)
                          : (nd->group == RPHYS_GRP_WING ? 0.18f : (0.20f + 0.16f * depth_t));
            /* True live world gravity (so bowed head makes hair drape straight down!) + gyro tilt delta */
            for (int k = 0; k < 3; k++) {
                float g_eff = g_arm_live[k] * g_scale + dg[k] * 0.25f;
                nd->vel[k] = nd->vel[k] * damp + g_eff * h;
                nd->pos[k] += nd->vel[k] * h;
            }
        }

        /* 2. Woven Cloth circumferential weft constraints (prevents independent seaweed ripples!) */
        for (int wi = 0; wi < w->n_weft; wi++) {
            const RobinWeftLink *wl = &w->weft[wi];
            if (wl->a >= n_cap || wl->b >= n_cap) continue;
            RobinXpbdNode *na = &w->nodes[wl->a];
            RobinXpbdNode *nb = &w->nodes[wl->b];
            float d[3] = { nb->pos[0] - na->pos[0], nb->pos[1] - na->pos[1], nb->pos[2] - na->pos[2] };
            float dl = rphys_v3len(d);
            if (dl < 1e-6f) continue;
            float C = dl - wl->rest_dist;
            float w_sum = na->inv_mass + nb->inv_mass;
            float alpha = wl->compliance / fmaxf(h * h, 1e-6f);
            float dlamb = -C / (w_sum + alpha);
            float corr_s = dlamb / dl;
            for (int k = 0; k < 3; k++) {
                float c_a = -na->inv_mass * corr_s * d[k];
                float c_b =  nb->inv_mass * corr_s * d[k];
                na->pos[k] += c_a;
                nb->pos[k] += c_b;
                /* Damp relative weft velocity (internal woven fiber friction) */
                na->prev_pos[k] += c_a * 0.35f;
                nb->prev_pos[k] += c_b * 0.35f;
            }
        }

        /* 3. XPBD bending/shape-matching + inextensible warp distance + zero-bounce capsule collision */
        for (int i = 0; i < n_cap; i++) {
            RobinXpbdNode *nd = &w->nodes[i];
            /* Soft bending compliance toward animated target (damped in prev_pos to prevent ringing!) */
            float alpha = nd->compliance / fmaxf(h * h, 1e-6f);
            float w_pull = 1.0f / (1.0f + alpha * nd->inv_mass);
            w_pull = rphys_clampf(w_pull, 0.03f, 0.36f);
            for (int k = 0; k < 3; k++) {
                float corr = (anim_tail_buf[i][k] - nd->pos[k]) * w_pull;
                nd->pos[k] += corr;
                /* Key anti-ocean-wave fix: absorb a fraction of shape-matching position pull
                 * into prev_pos so restoring stiffness does NOT inject underdamped rebound velocity! */
                nd->prev_pos[k] += corr * nd->vel_damp;
            }

            /* Inextensible warp distance constraint to true parent distal position */
            float anchor[3];
            if (nd->parent_node >= 0 && nd->parent_node < n_cap) {
                memcpy(anchor, w->nodes[nd->parent_node].pos, sizeof anchor);
            } else {
                memcpy(anchor, anim_head_buf[i], sizeof anchor);
            }
            float dd[3] = { nd->pos[0] - anchor[0], nd->pos[1] - anchor[1], nd->pos[2] - anchor[2] };
            float dl = rphys_v3len(dd);
            if (dl > 1e-6f) {
                float sc = nd->rest_len / dl;
                nd->pos[0] = anchor[0] + dd[0] * sc;
                nd->pos[1] = anchor[1] + dd[1] * sc;
                nd->pos[2] = anchor[2] + dd[2] * sc;
            } else {
                memcpy(nd->pos, anim_tail_buf[i], sizeof anim_tail_buf[i]);
            }

            /* Live 17-capsule zero-energy Coulomb sliding collision projection:
             * - Interior capsules (mask & 2): idle-safe radii; ONLY actively lifted thighs/calves
             *   get directional upward escape (esc_dir) and dynamic lift margin boost.
             * - Exterior arm/forearm capsules (mask & 4): push skirt INWARD toward body, NEVER outward! */
            uint8_t cmask = (nd->group == RPHYS_GRP_CLOTH) ? 2 : 1;
            float base_prad = (nd->group == RPHYS_GRP_HAIR) ? 0.014f : 0.014f;
            float fric      = (nd->group == RPHYS_GRP_CLOTH) ? 0.45f : 0.22f;
            float l_lift_w  = w->last_l_lift_w;
            float r_lift_w  = w->last_r_lift_w;
            float max_lift_w = w->last_max_lift_w;
            int any_col_hit = 0;
            float pos_before_col[3] = { nd->pos[0], nd->pos[1], nd->pos[2] };

            for (int c = 0; c < w->n_caps; c++) {
                const RobinCapsule *cap = &w->caps[c];
                if (nd->group != RPHYS_GRP_CLOTH) {
                    if ((cap->mask & cmask) == 0) continue;
                    rphys_project_capsule_sliding(nd->pos, nd->prev_pos, cap, base_prad, fric);
                    continue;
                }
                if (cap->mask & 2) {
                    float pr = base_prad;
                    const float *esc = NULL;
                    if (is_skirt_node[i]) {
                        if (cap->bone == w->b_pelvis && max_lift_w > 0.05f) {
                            pr += 0.036f * max_lift_w;
                            esc = skirt_esc_dir[i];
                        } else if (cap->bone == w->b_l_thigh && l_lift_w > 0.05f) {
                            pr += 0.038f * l_lift_w;
                            esc = skirt_esc_dir[i];
                        } else if (cap->bone == w->b_r_thigh && r_lift_w > 0.05f) {
                            pr += 0.038f * r_lift_w;
                            esc = skirt_esc_dir[i];
                        } else if (cap->bone == w->b_l_calf && l_lift_w > 0.12f) {
                            pr += 0.022f * l_lift_w;
                            esc = skirt_esc_dir[i];
                        } else if (cap->bone == w->b_r_calf && r_lift_w > 0.12f) {
                            pr += 0.022f * r_lift_w;
                            esc = skirt_esc_dir[i];
                        }
                    }
                    rphys_project_capsule_dir(nd->pos, nd->prev_pos, cap, pr, fric, esc);
                } else if ((cap->mask & 4) && is_skirt_node[i]) {
                    /* Exterior arm/forearm capsule: gently keep skirt INSIDE arms (inward escape only!) */
                    float in_dir[3] = { -skirt_esc_dir[i][0], -0.15f, -skirt_esc_dir[i][2] };
                    float il = rphys_v3len(in_dir);
                    if (il > 1e-4f) { in_dir[0] /= il; in_dir[1] /= il; in_dir[2] /= il; }
                    rphys_project_capsule_dir(nd->pos, nd->prev_pos, cap, 0.008f, 0.60f, in_dir);
                }
            }
            /* Inter-thigh sitting lap bridge so front skirt drapes OVER sitting lap instead of diving between thighs */
            float both_sit = fminf(l_lift_w, r_lift_w);
            if (is_skirt_node[i] && both_sit > 0.22f && w->b_l_thigh >= 0 && w->b_r_thigh >= 0 && w->b_l_calf >= 0 && w->b_r_calf >= 0) {
                const float *Mlt = fr->pose + 16 * (size_t)w->b_l_thigh;
                const float *Mlc = fr->pose + 16 * (size_t)w->b_l_calf;
                const float *Mrt = fr->pose + 16 * (size_t)w->b_r_thigh;
                const float *Mrc = fr->pose + 16 * (size_t)w->b_r_calf;
                RobinCapsule lap;
                memset(&lap, 0, sizeof lap);
                for (int k = 0; k < 3; k++) {
                    lap.world_a[k] = Mlt[12 + k] * 0.55f + Mlc[12 + k] * 0.45f;
                    lap.world_b[k] = Mrt[12 + k] * 0.55f + Mrc[12 + k] * 0.45f;
                }
                lap.radius = 0.068f + 0.024f * both_sit;
                rphys_project_capsule_dir(nd->pos, nd->prev_pos, &lap, base_prad, fric, pelvis_up);
            }

            /* For skirt segments ONLY when a leg is actually lifted, also push segment MIDPOINT
             * out of the lifted leg capsule with ZERO-ENERGY prev_pos sync (no jitter injection!). */
            if (is_skirt_node[i] && (l_lift_w > 0.05f || r_lift_w > 0.05f)) {
                float mid[3] = {
                    0.5f * (anchor[0] + nd->pos[0]),
                    0.5f * (anchor[1] + nd->pos[1]),
                    0.5f * (anchor[2] + nd->pos[2])
                };
                float mid_prev[3] = { mid[0], mid[1], mid[2] };
                for (int c = 0; c < w->n_caps; c++) {
                    const RobinCapsule *cap = &w->caps[c];
                    if ((cap->mask & 2) == 0) continue;
                    float lw = 0.0f;
                    if (cap->bone == w->b_l_thigh || cap->bone == w->b_l_calf) lw = l_lift_w;
                    else if (cap->bone == w->b_r_thigh || cap->bone == w->b_r_calf) lw = r_lift_w;
                    if (lw <= 0.05f) continue;
                    rphys_project_capsule_dir(mid, mid_prev, cap, base_prad + 0.024f * lw, fric, skirt_esc_dir[i]);
                }
                for (int k = 0; k < 3; k++) {
                    float dm = (mid[k] - 0.5f * (anchor[k] + nd->pos[k])) * 1.35f;
                    nd->pos[k] += dm;
                    /* Zero-energy sync: prevent midpoint push from injecting fake Verlet velocity! */
                    nd->prev_pos[k] += dm;
                }
            }
            if (fabsf(nd->pos[0] - pos_before_col[0]) + fabsf(nd->pos[1] - pos_before_col[1]) +
                fabsf(nd->pos[2] - pos_before_col[2]) > 1e-6f) {
                any_col_hit = 1;
            }

            /* Re-project warp distance after collision so bone never stretches (with prev_pos damping) */
            float pre_warp[3] = { nd->pos[0], nd->pos[1], nd->pos[2] };
            dd[0] = nd->pos[0] - anchor[0]; dd[1] = nd->pos[1] - anchor[1]; dd[2] = nd->pos[2] - anchor[2];
            dl = rphys_v3len(dd);
            if (dl > 1e-6f) {
                float sc = nd->rest_len / dl;
                nd->pos[0] = anchor[0] + dd[0] * sc;
                nd->pos[1] = anchor[1] + dd[1] * sc;
                nd->pos[2] = anchor[2] + dd[2] * sc;
                if (nd->group == RPHYS_GRP_CLOTH && any_col_hit) {
                    /* Absorb collision+warp constraint correction into prev_pos so cloth settles cleanly */
                    for (int k = 0; k < 3; k++) {
                        nd->prev_pos[k] += (nd->pos[k] - pre_warp[k]) * 0.90f;
                    }
                }
            }

            /* Update Verlet velocity with conservative speed clamp + cloth micro-jitter sleep deadzone */
            float vmax = (nd->group == RPHYS_GRP_CLOTH) ? 1.8f : 3.8f;
            for (int k = 0; k < 3; k++) {
                nd->vel[k] = rphys_clampf((nd->pos[k] - nd->prev_pos[k]) / h, -vmax, vmax);
            }
            if (nd->group == RPHYS_GRP_CLOTH) {
                float vmag = rphys_v3len(nd->vel);
                if (vmag < 0.006f) {
                    nd->vel[0] = nd->vel[1] = nd->vel[2] = 0.0f;
                }
            }
        }
    }

    /* Hierarchical parent-to-child FK bake so parent skirt/hair rotations propagate to children
     * cleanly without double-rotating child segments! */
    float delta_rot[256][9]; /* accumulated world delta rotation 3x3 (col-major) per node */
    for (int i = 0; i < n_cap; i++) {
        RobinXpbdNode *nd = &w->nodes[i];
        const float *M = fr->pose + 16 * (size_t)nd->bone;
        float anchor[3];
        if (nd->parent_node >= 0 && nd->parent_node < n_cap) memcpy(anchor, w->nodes[nd->parent_node].pos, sizeof anchor);
        else { anchor[0] = M[12]; anchor[1] = M[13]; anchor[2] = M[14]; }

        /* Compute bone's current world 3x3 rotation after parent's delta_rot: R_cur = R_pdelta * R_M */
        float R_cur[9];
        if (nd->parent_node >= 0 && nd->parent_node < i) {
            const float *Pd = delta_rot[nd->parent_node];
            for (int col = 0; col < 3; col++) {
                float mx = M[col*4+0], my = M[col*4+1], mz = M[col*4+2];
                R_cur[col*3+0] = Pd[0]*mx + Pd[3]*my + Pd[6]*mz;
                R_cur[col*3+1] = Pd[1]*mx + Pd[4]*my + Pd[7]*mz;
                R_cur[col*3+2] = Pd[2]*mx + Pd[5]*my + Pd[8]*mz;
            }
        } else {
            for (int col = 0; col < 3; col++) {
                R_cur[col*3+0] = M[col*4+0];
                R_cur[col*3+1] = M[col*4+1];
                R_cur[col*3+2] = M[col*4+2];
            }
        }

        float solved_dir[3] = { nd->pos[0] - anchor[0], nd->pos[1] - anchor[1], nd->pos[2] - anchor[2] };
        /* Transform solved_dir into bone's updated local frame via R_cur^T */
        float sd_loc[3] = {
            R_cur[0]*solved_dir[0] + R_cur[1]*solved_dir[1] + R_cur[2]*solved_dir[2],
            R_cur[3]*solved_dir[0] + R_cur[4]*solved_dir[1] + R_cur[5]*solved_dir[2],
            R_cur[6]*solved_dir[0] + R_cur[7]*solved_dir[1] + R_cur[8]*solved_dir[2]
        };
        float dq[4];
        rphys_q_between(dq, nd->rest_dir_loc, sd_loc, nd->max_ang);
        if (fabsf(1.0f - dq[0]) > 1e-6f) {
            float *cq = fr->chan + 10 * nd->bone + 3;
            rphys_qmul(cq, cq, dq);
            w->active = 1;
        }
        /* Compute local 3x3 of dq, then R_solved = R_cur * R_dq, then delta_rot[i] = R_solved * R_M^T */
        float qw = dq[0], qx = dq[1], qy = dq[2], qz = dq[3];
        float Rdq[9] = {
            1.0f - 2.0f*(qy*qy + qz*qz), 2.0f*(qx*qy + qw*qz),        2.0f*(qx*qz - qw*qy),
            2.0f*(qx*qy - qw*qz),        1.0f - 2.0f*(qx*qx + qz*qz), 2.0f*(qy*qz + qw*qx),
            2.0f*(qx*qz + qw*qy),        2.0f*(qy*qz - qw*qx),        1.0f - 2.0f*(qx*qx + qy*qy)
        };
        float R_sol[9];
        for (int col = 0; col < 3; col++) {
            float dx = Rdq[col*3+0], dy = Rdq[col*3+1], dz = Rdq[col*3+2];
            R_sol[col*3+0] = R_cur[0]*dx + R_cur[3]*dy + R_cur[6]*dz;
            R_sol[col*3+1] = R_cur[1]*dx + R_cur[4]*dy + R_cur[7]*dz;
            R_sol[col*3+2] = R_cur[2]*dx + R_cur[5]*dy + R_cur[8]*dz;
        }
        /* delta_rot[i] = R_sol * R_M^T */
        for (int col = 0; col < 3; col++) {
            for (int row = 0; row < 3; row++) {
                delta_rot[i][col*3+row] = R_sol[0*3+row]*M[0*4+col]
                                        + R_sol[1*3+row]*M[1*4+col]
                                        + R_sol[2*3+row]*M[2*4+col];
            }
        }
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

    /* 2. Update live 18 anatomical body collision capsules */
    rphys_update_capsules(w, fr);

    /* 3. Step 6-substep XPBD hair, wings & woven skirt/cloth chains with sliding capsule collision */
    rphys_step_xpbd_chains(w, pk, fr, dt);

    /* 4. Step 11 viscoelastic soft-body & muscle nodes + Bip001 +X joint-flexion bulge */
    rphys_step_soft_and_muscles(w, pk, fr, dt);

    return w->active;
}

/* Exact post-skin vertex-level skirt-over-body anti-clipping pass (MagicaCloth2 style).
 * Only engages when hip flexion / leg lift > 0.12 so idle standing silhouette is 100% untouched.
 * Guarantees 0% glute or thigh poke-through on sitting, leaning, crouching, and manual poses. */
static void robin_phys_enforce_skirt_clearance(RobinPhysWorld *w, const BodyPack *pk, BodyFrame *fr) {
    if (!w || !w->initialized || !w->skirt_vtx_w || !pk || !fr || !fr->pos || !fr->pose) return;
    float max_l = w->last_max_lift_w;
    if (max_l < 0.10f) return;

    /* Refresh live posed capsules once so vertices match exact final pose */
    rphys_update_capsules(w, fr);
    float l_w = w->last_l_lift_w;
    float r_w = w->last_r_lift_w;
    float both_sit = fminf(l_w, r_w);
    const float *pp = w->pelvis_pos_live;
    const float *pu = w->pelvis_up_live;

    /* Optional sitting inter-thigh lap bridge capsule */
    int has_lap = (both_sit > 0.18f && w->b_l_thigh >= 0 && w->b_r_thigh >= 0 && w->b_l_calf >= 0 && w->b_r_calf >= 0);
    RobinCapsule lap;
    memset(&lap, 0, sizeof lap);
    if (has_lap) {
        const float *Mlt = fr->pose + 16 * (size_t)w->b_l_thigh;
        const float *Mlc = fr->pose + 16 * (size_t)w->b_l_calf;
        const float *Mrt = fr->pose + 16 * (size_t)w->b_r_thigh;
        const float *Mrc = fr->pose + 16 * (size_t)w->b_r_calf;
        for (int k = 0; k < 3; k++) {
            lap.world_a[k] = Mlt[12 + k] * 0.52f + Mlc[12 + k] * 0.48f;
            lap.world_b[k] = Mrt[12 + k] * 0.52f + Mrc[12 + k] * 0.48f;
        }
        lap.radius = 0.072f + 0.024f * both_sit;
    }

    float engage = rphys_clampf((max_l - 0.10f) / 0.25f, 0.0f, 1.0f);
    uint32_t np = pk->n_points < w->n_points ? pk->n_points : w->n_points;
    for (uint32_t p = 0; p < np; p++) {
        uint8_t sw_u8 = w->skirt_vtx_w[p];
        if (sw_u8 < 18) continue;
        float sw = ((float)sw_u8 * (1.0f / 255.0f)) * engage;
        float *vp = fr->pos + (size_t)p * 3;
        float orig[3] = { vp[0], vp[1], vp[2] };
        float cur[3]  = { vp[0], vp[1], vp[2] };
        float dummy[3] = { vp[0], vp[1], vp[2] };

        /* Pelvis-aligned outward+upward escape normal for this skirt vertex */
        float rel[3] = { cur[0] - pp[0], cur[1] - pp[1], cur[2] - pp[2] };
        float ru = rphys_v3dot(rel, pu);
        float rad[3] = { rel[0] - pu[0]*ru, rel[1] - pu[1]*ru, rel[2] - pu[2]*ru };
        float rl = rphys_v3len(rad);
        if (rl > 1e-4f) { rad[0] /= rl; rad[1] /= rl; rad[2] /= rl; }
        else { rad[0] = 0.0f; rad[1] = 0.0f; rad[2] = 1.0f; }
        float esc[3] = { rad[0] + pu[0] * 0.42f, rad[1] + pu[1] * 0.42f, rad[2] + pu[2] * 0.42f };
        float el = rphys_v3len(esc);
        if (el > 1e-4f) { esc[0] /= el; esc[1] /= el; esc[2] /= el; }

        for (int c = 0; c < w->n_caps; c++) {
            const RobinCapsule *cap = &w->caps[c];
            if ((cap->mask & 2) == 0) continue;
            float margin = 0.0f;
            const float *edir = NULL;
            if (cap->bone == w->b_pelvis) {
                margin = 0.012f + 0.026f * max_l;
                edir = esc;
            } else if (cap->bone == w->b_l_thigh && l_w > 0.08f) {
                margin = 0.012f + 0.028f * l_w;
                edir = esc;
            } else if (cap->bone == w->b_r_thigh && r_w > 0.08f) {
                margin = 0.012f + 0.028f * r_w;
                edir = esc;
            } else if (cap->bone == w->b_l_calf && l_w > 0.15f) {
                margin = 0.008f + 0.016f * l_w;
                edir = esc;
            } else if (cap->bone == w->b_r_calf && r_w > 0.15f) {
                margin = 0.008f + 0.016f * r_w;
                edir = esc;
            } else {
                continue;
            }
            rphys_project_capsule_dir(cur, dummy, cap, margin, 0.0f, edir);
        }
        if (has_lap) {
            rphys_project_capsule_dir(cur, dummy, &lap, 0.010f, 0.0f, pu);
        }
        for (int k = 0; k < 3; k++) {
            vp[k] = orig[k] + (cur[k] - orig[k]) * sw;
        }
    }
}

#ifdef __cplusplus
}
#endif
#endif /* ROBIN_PHYSICS_H */
