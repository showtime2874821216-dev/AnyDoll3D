/* Clean-room Robin v2 bare body mesh, LBS skinning, and real-time soft-tissue/muscle deformation.
 *
 * Consumes only the manifold-audited clean-room bare body geometry in
 * robin_v2_body_data.h.  Original head, face, eyes, hair, halo, wings,
 * choker, and both gloved hands remain untouched native robin.pack meshes.
 */
#ifndef ROBIN_V2_BODY_H
#define ROBIN_V2_BODY_H

#include "body.h"
#include "robin_physics.h"
#include "robin_v2_body_data.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define ROBIN_BB_STRIDE_F 13u
#define ROBIN_BB_NVERTS ROBIN_V2_NVERTS
#define ROBIN_BB_NINDICES ROBIN_V2_NINDICES

typedef struct BareBodyVert {
    float pos[3], nrm[3], uv[2], blush, ow;
    int16_t bone[4];
    float wgt[4];
    /* Precomputed anatomical soft-tissue & muscle deformation weights [0..1] */
    float w_breast[2];
    float w_glute[2];
    float w_belly;
    float w_thigh[2];
    float w_calf[2];
    float w_arm[2];
} BareBodyVert;

typedef struct BareBodyMesh {
    BareBodyVert *verts;
    uint32_t n_verts, *indices, n_indices;
    float *dyn_cpu;
} BareBodyMesh;

static float bb_smoothstep(float e0, float e1, float x)
{
    float t = (x - e0) / (e1 - e0);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

static float bb_ellipsoid_w(float px, float py, float pz,
                            float cx, float cy, float cz,
                            float rx, float ry, float rz)
{
    float dx = (px - cx) / rx;
    float dy = (py - cy) / ry;
    float dz = (pz - cz) / rz;
    float r2 = dx * dx + dy * dy + dz * dz;
    if (r2 >= 1.0f) return 0.0f;
    float u = 1.0f - r2;
    return u * u;
}

static int bare_body_init(BareBodyMesh *m, const BodyPack *pk)
{
    (void)pk;
    memset(m, 0, sizeof *m);
    m->n_verts = ROBIN_V2_NVERTS;
    m->n_indices = ROBIN_V2_NINDICES;
    m->verts = (BareBodyVert *)calloc(m->n_verts, sizeof(BareBodyVert));
    m->indices = (uint32_t *)malloc((size_t)m->n_indices * sizeof(uint32_t));
    m->dyn_cpu = (float *)calloc((size_t)m->n_verts * ROBIN_BB_STRIDE_F, sizeof(float));
    if (!m->verts || !m->indices || !m->dyn_cpu) {
        free(m->verts); free(m->indices); free(m->dyn_cpu);
        memset(m, 0, sizeof *m);
        return -1;
    }
    for (uint32_t i = 0; i < m->n_indices; i++) m->indices[i] = ROBIN_V2_IDX[i];
    for (uint32_t i = 0; i < m->n_verts; i++) {
        BareBodyVert *v = &m->verts[i];
        float px = (float)ROBIN_V2_POS[3 * i + 0] * 1e-5f;
        float py = (float)ROBIN_V2_POS[3 * i + 1] * 1e-5f;
        float pz = (float)ROBIN_V2_POS[3 * i + 2] * 1e-5f;
        v->pos[0] = px; v->pos[1] = py; v->pos[2] = pz;
        float nx = (float)ROBIN_V2_NRM[3 * i + 0] / 127.0f;
        float ny = (float)ROBIN_V2_NRM[3 * i + 1] / 127.0f;
        float nz = (float)ROBIN_V2_NRM[3 * i + 2] / 127.0f;
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-5f) { nx /= nl; ny /= nl; nz /= nl; }
        else { nx = 0.0f; ny = 1.0f; nz = 0.0f; }
        v->nrm[0] = nx; v->nrm[1] = ny; v->nrm[2] = nz;
        v->uv[0] = (float)ROBIN_V2_UV[2 * i + 0] / 65535.0f;
        v->uv[1] = (float)ROBIN_V2_UV[2 * i + 1] / 65535.0f;
        /* Marker v_uv.z = 1.0f selects porcelain skin texel in FS_BARE_BODY & FS_FEET_OUTLINE.
         * Inverted-hull outline width matches native Robin skin (0.502f), smoothly tapered:
         *  - Toes (py < 0.048, pz > 0.068): down to 0.14f to prevent inter-toe hull self-penetration.
         *  - Armpit fold (py in [1.11, 1.24], |px| in [0.095, 0.175], pz < 0.03): down to 0.16f.
         *  - Neck choker tuck (py > 1.262): down to 0.0f so zero outline pokes behind the collar.
         *  - Gloved wrist overlap (|px| > 0.315): down to 0.0f. */
        v->blush = 1.0f;
        float ow = 0.502f;
        float ax = fabsf(px);

        /* Foot & toe outline taper */
        float toe_t = bb_smoothstep(0.065f, 0.098f, pz) * (1.0f - bb_smoothstep(0.028f, 0.052f, py));
        ow = ow + (0.140f - ow) * toe_t;

        /* Tight armpit crease taper */
        float pit_y = bb_smoothstep(1.105f, 1.155f, py) * (1.0f - bb_smoothstep(1.205f, 1.245f, py));
        float pit_x = bb_smoothstep(0.090f, 0.118f, ax) * (1.0f - bb_smoothstep(0.155f, 0.185f, ax));
        float pit_z = 1.0f - bb_smoothstep(0.005f, 0.035f, pz);
        float pit_t = pit_y * pit_x * pit_z;
        ow = ow + (0.160f - ow) * pit_t;

        /* Neck choker tuck taper to 0 */
        float neck_r = sqrtf(px * px + (pz + 0.020f) * (pz + 0.020f));
        float neck_t = bb_smoothstep(1.258f, 1.280f, py) * (1.0f - bb_smoothstep(0.062f, 0.082f, neck_r));
        ow *= (1.0f - neck_t);

        /* Gloved wrist overlap taper to 0 */
        if (py > 0.78f && py < 1.22f && ax > 0.315f) {
            float wt = bb_smoothstep(0.315f, 0.340f, ax);
            ow *= (1.0f - wt);
        }

        v->ow = ow;

        /* Precompute anatomical soft-tissue & muscle masks (seam-locked at neck/wrists/feet) */
        float seam_lock = (1.0f - bb_smoothstep(1.225f, 1.250f, py))
                        * (1.0f - bb_smoothstep(0.275f, 0.305f, ax))
                        * bb_smoothstep(0.115f, 0.155f, py);

        /* Breasts (L: +X, R: -X), front-only (z > 0.020) */
        float front_chest = bb_smoothstep(0.020f, 0.058f, pz);
        v->w_breast[0] = bb_ellipsoid_w(px, py, pz,  0.0646f, 1.1577f,  0.0912f, 0.072f, 0.082f, 0.078f) * front_chest * seam_lock;
        v->w_breast[1] = bb_ellipsoid_w(px, py, pz, -0.0645f, 1.1577f,  0.0910f, 0.072f, 0.082f, 0.078f) * front_chest * seam_lock;

        /* Glutes (L: +X, R: -X), rear-only (z < -0.015), fades to 0 below y=0.925 waist seam */
        float rear_glute = (1.0f - bb_smoothstep(-0.045f, -0.012f, pz)) * (1.0f - bb_smoothstep(0.890f, 0.925f, py));
        v->w_glute[0] = bb_ellipsoid_w(px, py, pz,  0.0721f, 0.8166f, -0.0579f, 0.095f, 0.115f, 0.085f) * rear_glute;
        v->w_glute[1] = bb_ellipsoid_w(px, py, pz, -0.0721f, 0.8167f, -0.0579f, 0.095f, 0.115f, 0.085f) * rear_glute;

        /* Abdomen / Waist soft tissue */
        float front_ab = bb_smoothstep(0.012f, 0.045f, pz);
        v->w_belly = bb_ellipsoid_w(px, py, pz, 0.0f, 0.9497f, 0.0558f, 0.095f, 0.090f, 0.072f) * front_ab * seam_lock;

        /* Thighs (quadriceps + hamstring muscle belly, y in [0.46, 0.78]) */
        float thigh_y = bb_smoothstep(0.45f, 0.54f, py) * (1.0f - bb_smoothstep(0.73f, 0.80f, py));
        v->w_thigh[0] = thigh_y * bb_smoothstep(0.012f, 0.045f, px);
        v->w_thigh[1] = thigh_y * bb_smoothstep(0.012f, 0.045f, -px);

        /* Calves (gastrocnemius muscle belly, y in [0.14, 0.43]) */
        float calf_y = bb_smoothstep(0.14f, 0.21f, py) * (1.0f - bb_smoothstep(0.37f, 0.43f, py));
        v->w_calf[0] = calf_y * bb_smoothstep(0.018f, 0.055f, px);
        v->w_calf[1] = calf_y * bb_smoothstep(0.018f, 0.055f, -px);

        /* Upper arms / Deltoids (y in [1.03, 1.23], |x| in [0.14, 0.28]) */
        float arm_y = bb_smoothstep(1.02f, 1.07f, py) * (1.0f - bb_smoothstep(1.20f, 1.24f, py));
        float arm_x_env = bb_smoothstep(0.135f, 0.170f, ax) * (1.0f - bb_smoothstep(0.255f, 0.290f, ax));
        v->w_arm[0] = (px > 0.0f) ? (arm_y * arm_x_env * seam_lock) : 0.0f;
        v->w_arm[1] = (px < 0.0f) ? (arm_y * arm_x_env * seam_lock) : 0.0f;

        float ws = 0.0f;
        for (int k = 0; k < 4; k++) {
            v->bone[k] = ROBIN_V2_BONE[4 * i + k];
            v->wgt[k] = (float)ROBIN_V2_WGT[4 * i + k] / 255.0f;
            ws += v->wgt[k];
        }
        if (ws > 1e-6f) for (int k = 0; k < 4; k++) v->wgt[k] /= ws;
        else { v->bone[0] = 0; v->wgt[0] = 1.0f; }
    }
    return 0;
}

static void bare_body_free(BareBodyMesh *m)
{
    if (!m) return;
    free(m->verts); free(m->indices); free(m->dyn_cpu);
    memset(m, 0, sizeof *m);
}

static void bare_body_skin(BareBodyMesh *m, const BodyPack *pk,
                           const BodyFrame *fr, const RobinSoftBodyState *phys,
                           int lower_only, int omit_bare_feet)
{
    if (!m || !m->verts || !m->dyn_cpu || !fr || !fr->deform) return;
    const float *D = fr->deform;
    const int use_phys = (phys && phys->enabled && phys->active) ? 1 : 0;

    static const float BREAST_C[2][3] = { { 0.0646f, 1.1577f,  0.0912f }, { -0.0645f, 1.1577f,  0.0910f } };
    static const float GLUTE_C[2][3]  = { { 0.0721f, 0.8166f, -0.0579f }, { -0.0721f, 0.8167f, -0.0579f } };

    for (uint32_t i = 0; i < m->n_verts; i++) {
        const BareBodyVert *v = &m->verts[i];

        /* Apply pre-LBS volume-preserving squash-stretch & physiological muscle bulge in rest frame */
        float vx = v->pos[0], vy = v->pos[1], vz = v->pos[2];
        float vnx = v->nrm[0], vny = v->nrm[1], vnz = v->nrm[2];
        float vow = v->ow;
        float post_dx = 0.0f, post_dy = 0.0f, post_dz = 0.0f;

        /* Watertight under-bodice torso recess (when OUTER top is worn):
         * Keeps the entire torso watertight up to y=1.285 (zero open belly or lower-back gap)
         * while tucking the chest/breasts cleanly inside the opaque bodice even during motion. */
        if (lower_only && vy > 1.010f) {
            float t_up = bb_smoothstep(1.010f, 1.085f, vy);
            float shrink = t_up * 0.10f;
            float cz = 0.008f;
            vx *= (1.0f - shrink);
            vz = cz + (vz - cz) * (1.0f - shrink);
            vow *= (1.0f - bb_smoothstep(1.015f, 1.050f, vy));
        }

        /* High-heel ankle conformity (when native shoes & ankle straps are worn):
         * Smoothly aligns lower-calf vertices to the exact native ankle cross-section and
         * tucks inside the purple ankle straps with zero seam, zero step, and zero strap clipping. */
        if (omit_bare_feet && vy < 0.265f) {
            if (vx < 0.0f && vy < 0.240f) {
                /* Right ankle: native strap y=[0.155, 0.178], native leg starts y=0.172 */
                float t = 1.0f - bb_smoothstep(0.168f, 0.235f, vy);
                float t_strap = 1.0f - bb_smoothstep(0.168f, 0.192f, vy);
                float cx = -0.1235f, cz = 0.0032f;
                float s = 1.0f - (0.04f * t + 0.06f * t_strap);
                vx = cx + (vx - cx) * s;
                vz = cz + (vz - cz) * s + 0.0028f * t;
                vow *= bb_smoothstep(0.168f, 0.186f, vy);
            } else if (vx > 0.0f && vy < 0.225f) {
                /* Left ankle: 1-piece unbroken bare leg down through tall cross-strap (y=[0.127,0.199])
                 * directly into purple high-heel pump (y=[-0.003,0.102]) with zero seam/cup rim. */
                float t_strap = (1.0f - bb_smoothstep(0.185f, 0.220f, vy)) * bb_smoothstep(0.095f, 0.125f, vy);
                float t_pump  = 1.0f - bb_smoothstep(0.085f, 0.125f, vy);
                float cx = 0.1210f, cz = 0.0040f + 0.0100f * t_pump;
                float s = 1.0f - (0.06f * t_strap + 0.13f * t_pump);
                vx = cx + (vx - cx) * s;
                vz = cz + (vz - cz) * s + 0.0085f * t_pump;
                vow *= bb_smoothstep(0.090f, 0.130f, vy);
            }
        }

        /* Watertight wrist/forearm conformity inside native gloves (脱外套 & 全脱):
         * - Right wrist (x < -0.345): tucks bare wrist tip cleanly inside pearl bracelet & white glove.
         * - Left forearm (x > 0.305): tucks bare forearm cleanly inside lace glove & purple star cuff. */
        /* Seamless shoulder-to-native-arm handoff (|x| in [0.150, 0.205], y in [1.02, 1.22]):
         * Native bare arms + complete gloves (comp 9506/9952) start at |x|=0.160; smoothly align
         * bare_body upper-arm stub into the native upper-arm centerline with zero gap or step. */
        if (!lower_only && vy > 0.880f && vy < 1.180f) {
            if (vx > 0.305f) {
                /* Left arm: continuous bare_body from shoulder & elbow all the way into the solid
                 * purple star cuff (comp 10190 at x=[0.310, 0.320]); gently tuck wrist tip inside cuff. */
                float t = bb_smoothstep(0.305f, 0.322f, vx);
                float cy = 0.990f - (vx - 0.312f) * 1.25f;
                float cz = -0.029f;
                float s = 1.0f - 0.14f * t;
                vy = cy + (vy - cy) * s;
                vz = cz + (vz - cz) * s;
                vow *= (1.0f - t);
            } else if (vx < -0.195f) {
                /* Right arm: exact flush handoff into native comp 9506 (at |x|=[0.22,0.23],
                 * BB_r=0.0279 == NAT_r=0.0279, dcy=-0.0028, dcz=+0.0030). No pre-seam shrink! */
                float ax = -vx;
                float t_align = bb_smoothstep(0.195f, 0.220f, ax);
                float t_tuck  = bb_smoothstep(0.228f, 0.236f, ax);
                float cy = 1.0797f - (ax - 0.225f) * 1.10f;
                float cz = -0.0341f;
                float s = 1.0f - 0.08f * t_tuck;
                vy = cy + (vy - cy) * s - 0.0028f * t_align;
                vz = cz + (vz - cz) * s + 0.0030f * t_align;
                vow *= (1.0f - bb_smoothstep(0.220f, 0.232f, ax));
            }
        }

        if (use_phys) {
            if (!lower_only) {
                /* Breasts L/R: inertial displacement + volume-preserving squash-and-stretch */
                for (int s = 0; s < 2; s++) {
                    float wb = v->w_breast[s];
                    if (wb > 1e-4f) {
                        vx += wb * (vx - BREAST_C[s][0]) * phys->chest_squash[s][0];
                        vy += wb * (vy - BREAST_C[s][1]) * phys->chest_squash[s][1];
                        vz += wb * (vz - BREAST_C[s][2]) * phys->chest_squash[s][2];
                        post_dx += wb * phys->chest_disp[s][0];
                        post_dy += wb * phys->chest_disp[s][1];
                        post_dz += wb * phys->chest_disp[s][2];
                        /* Subtle shading normal shift with soft-tissue bounce */
                        vnx += wb * phys->chest_disp[s][0] * 3.5f;
                        vny += wb * phys->chest_disp[s][1] * 3.5f;
                    }
                }
                /* Abdomen soft tissue */
                if (v->w_belly > 1e-4f) {
                    float wa = v->w_belly;
                    vx += wa * vx * phys->belly_squash[0];
                    vy += wa * (vy - 0.95f) * phys->belly_squash[1];
                    vz += wa * (vz - 0.056f) * phys->belly_squash[2];
                    post_dx += wa * phys->belly_disp[0];
                    post_dy += wa * phys->belly_disp[1];
                    post_dz += wa * phys->belly_disp[2];
                }
                /* Upper-arm / deltoid soft tissue + elbow-flexion bicep bulge */
                for (int s = 0; s < 2; s++) {
                    float wr = v->w_arm[s];
                    if (wr > 1e-4f) {
                        float bulge = wr * phys->arm_bulge[s] * 0.0045f;
                        vx += vnx * bulge; vy += vny * bulge; vz += vnz * bulge;
                        post_dx += wr * phys->arm_disp[s][0] * 0.70f;
                        post_dy += wr * phys->arm_disp[s][1] * 0.70f;
                        post_dz += wr * phys->arm_disp[s][2] * 0.70f;
                    }
                }
            }

            /* Glutes L/R: inertial displacement + volume-preserving squash-and-stretch */
            for (int s = 0; s < 2; s++) {
                float wg = v->w_glute[s];
                if (wg > 1e-4f) {
                    vx += wg * (vx - GLUTE_C[s][0]) * phys->glute_squash[s][0];
                    vy += wg * (vy - GLUTE_C[s][1]) * phys->glute_squash[s][1];
                    vz += wg * (vz - GLUTE_C[s][2]) * phys->glute_squash[s][2];
                    post_dx += wg * phys->glute_disp[s][0];
                    post_dy += wg * phys->glute_disp[s][1];
                    post_dz += wg * phys->glute_disp[s][2];
                    vnx += wg * phys->glute_disp[s][0] * 2.8f;
                    vny += wg * phys->glute_disp[s][1] * 2.8f;
                }
            }

            /* Thighs L/R: quadriceps/hamstring flexion bulge + soft-tissue secondary inertia */
            for (int s = 0; s < 2; s++) {
                float wt = v->w_thigh[s];
                if (wt > 1e-4f) {
                    float bulge = wt * phys->thigh_bulge[s] * 0.0055f;
                    vx += vnx * bulge; vy += vny * bulge; vz += vnz * bulge;
                    post_dx += wt * phys->thigh_disp[s][0] * 0.75f;
                    post_dy += wt * phys->thigh_disp[s][1] * 0.75f;
                    post_dz += wt * phys->thigh_disp[s][2] * 0.75f;
                }
            }

            /* Calves L/R: gastrocnemius flexion bulge + soft-tissue secondary inertia */
            for (int s = 0; s < 2; s++) {
                float wc = v->w_calf[s];
                if (wc > 1e-4f) {
                    float bulge = wc * phys->calf_bulge[s] * 0.0050f;
                    vx += vnx * bulge; vy += vny * bulge; vz += vnz * bulge;
                    post_dx += wc * phys->calf_disp[s][0] * 0.75f;
                    post_dy += wc * phys->calf_disp[s][1] * 0.75f;
                    post_dz += wc * phys->calf_disp[s][2] * 0.75f;
                }
            }
        }

        float px = 0.0f, py = 0.0f, pz = 0.0f;
        float nx = 0.0f, ny = 0.0f, nz = 0.0f;
        for (int k = 0; k < 4; k++) {
            const float w = v->wgt[k];
            const int b = v->bone[k];
            if (w <= 1e-6f || b < 0 || (uint32_t)b >= pk->n_bones) continue;
            const float *M = D + 16 * (size_t)b;
            px += w * (M[0] * vx + M[4] * vy + M[8] * vz + M[12]);
            py += w * (M[1] * vx + M[5] * vy + M[9] * vz + M[13]);
            pz += w * (M[2] * vx + M[6] * vy + M[10] * vz + M[14]);
            nx += w * (M[0] * vnx + M[4] * vny + M[8] * vnz);
            ny += w * (M[1] * vnx + M[5] * vny + M[9] * vnz);
            nz += w * (M[2] * vnx + M[6] * vny + M[10] * vnz);
        }
        px += post_dx;
        py += post_dy;
        pz += post_dz;
        const float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-6f) { nx /= nl; ny /= nl; nz /= nl; }
        float *o = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i;
        o[0] = px; o[1] = py; o[2] = pz;
        o[3] = nx; o[4] = ny; o[5] = nz;
        o[6] = nx; o[7] = ny; o[8] = nz;
        o[9] = v->uv[0]; o[10] = v->uv[1];
        o[11] = v->blush; o[12] = vow;
    }
}

#endif /* ROBIN_V2_BODY_H */
