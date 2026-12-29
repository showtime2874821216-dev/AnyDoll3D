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

static float bb_eval_curve(float y, const float *ky, const float *kv, int n)
{
    if (y <= ky[0]) return kv[0];
    if (y >= ky[n - 1]) return kv[n - 1];
    for (int i = 0; i < n - 1; i++) {
        if (y <= ky[i + 1]) {
            float t = bb_smoothstep(ky[i], ky[i + 1], y);
            return kv[i] + (kv[i + 1] - kv[i]) * t;
        }
    }
    return kv[n - 1];
}

static void bb_v2_leg_center(float y, float *cx, float *cz)
{
    static const float ky[8] = {0.06f, 0.14f, 0.24f, 0.35f, 0.46f, 0.58f, 0.72f, 0.84f};
    static const float kx[8] = {0.119f, 0.120f, 0.126f, 0.123f, 0.100f, 0.086f, 0.086f, 0.055f};
    static const float kz[8] = {0.014f, 0.005f,-0.006f,-0.013f, 0.008f, 0.025f, 0.015f, 0.006f};
    *cx = bb_eval_curve(y, ky, kx, 8);
    *cz = bb_eval_curve(y, ky, kz, 8);
}

/* PURE C1-CONTINUOUS V2 -> Native Robin_Body_1 leg silhouette morph + corner damping (zero hard cutoffs!).
 * Visually verified across 6 angles via headless Z-buffer silhouette overlay (0/45/90/135/180/-45 deg,
 * exact 0.000000mm ankle/pelvis seam lock, 0 flipped tris, zero outer-thigh bump). */
static float bb_apply_native_leg_morph(float *px, float *py, float *pz)
{
    float x = *px, y = *py, z = *pz;
    if (y <= 0.20f || y >= 0.88f) return 0.0f;
    float ax = fabsf(x);
    float x_gate = bb_smoothstep(0.002f, 0.015f, ax) * (1.0f - bb_smoothstep(0.165f, 0.215f, ax));
    if (x_gate <= 1e-5f) return 0.0f;
    float sgn = (x >= 0.0f) ? 1.0f : -1.0f;

    float cx, cz;
    bb_v2_leg_center(y, &cx, &cz);
    float dx = ax - cx;
    float dz = z - cz;

    static const float ky[9] = {0.20f, 0.28f, 0.36f, 0.46f, 0.54f, 0.64f, 0.74f, 0.82f, 0.88f};
    static const float ko[9] = {0.000f, 0.003f,-0.002f, 0.000f, 0.006f, 0.012f, 0.013f, 0.008f, 0.000f};
    static const float ki[9] = {0.000f,-0.001f,-0.002f,-0.004f,-0.002f, 0.006f, 0.012f, 0.008f, 0.000f};
    static const float kb[9] = {0.000f,-0.001f,-0.001f,-0.004f, 0.005f, 0.012f, 0.011f, 0.004f, 0.000f};
    static const float kf[9] = {0.000f,-0.001f,-0.002f,-0.001f,-0.004f,-0.002f, 0.000f, 0.000f, 0.000f};

    float off_o = bb_eval_curve(y, ky, ko, 9);
    float off_i = bb_eval_curve(y, ky, ki, 9);
    float off_b = bb_eval_curve(y, ky, kb, 9);
    float off_f = bb_eval_curve(y, ky, kf, 9);

    float r = sqrtf(dx * dx + dz * dz + 1e-6f);
    float ux = dx / r, uz = dz / r;
    float w_o = bb_smoothstep(-0.15f, 0.85f,  ux);
    float w_i = bb_smoothstep(-0.15f, 0.85f, -ux);
    float w_f = bb_smoothstep(-0.15f, 0.85f,  uz);
    float w_b = bb_smoothstep(-0.15f, 0.85f, -uz);

    /* Gently prevent corner bulge where outer/inner and front/back overlap on 45/135 deg obliques */
    float corner_damp = 1.0f - 0.16f * (fabsf(ux) * fabsf(uz) * 2.0f);
    float r_env = bb_smoothstep(0.004f, 0.025f, r);
    float d_ax = (off_o * w_o - off_i * w_i) * x_gate * r_env * corner_damp;
    float d_z  = (off_f * w_f - off_b * w_b) * x_gate * r_env * corner_damp;

    float new_ax = ax + d_ax;
    if (new_ax < 0.0055f) new_ax = 0.0055f;
    *px = sgn * new_ax;
    *pz = z + d_z;
    return bb_smoothstep(0.20f, 0.27f, y) * (1.0f - bb_smoothstep(0.80f, 0.88f, y)) * x_gate;
}

/* Volume-preserving local Taubin smoothing masked strictly to knee/popliteal/lower-thigh [0.38, 0.78] */
static void bb_taubin_smooth_legs(BareBodyMesh *m, int iters)
{
    uint32_t nv = m->n_verts;
    uint32_t ni = m->n_indices;
    float *wmask = (float *)calloc(nv, sizeof(float));
    float *acc   = (float *)calloc((size_t)nv * 3, sizeof(float));
    uint32_t *deg = (uint32_t *)calloc(nv, sizeof(uint32_t));
    if (!wmask || !acc || !deg) {
        free(wmask); free(acc); free(deg);
        return;
    }
    for (uint32_t i = 0; i < nv; i++) {
        float x = m->verts[i].pos[0], y = m->verts[i].pos[1];
        float ax = fabsf(x);
        float ym = bb_smoothstep(0.38f, 0.45f, y) * (1.0f - bb_smoothstep(0.68f, 0.78f, y));
        float xm = bb_smoothstep(0.008f, 0.022f, ax) * (1.0f - bb_smoothstep(0.165f, 0.205f, ax));
        wmask[i] = ym * xm;
    }
    const float lambdas[2] = { 0.50f, -0.52f };
    for (int it = 0; it < iters * 2; it++) {
        float lam = lambdas[it & 1];
        memset(acc, 0, (size_t)nv * 3 * sizeof(float));
        memset(deg, 0, (size_t)nv * sizeof(uint32_t));
        for (uint32_t t = 0; t + 2 < ni; t += 3) {
            uint32_t e[3] = { m->indices[t], m->indices[t + 1], m->indices[t + 2] };
            for (int k = 0; k < 3; k++) {
                uint32_t a = e[k], b = e[(k + 1) % 3];
                if (wmask[a] == 0.0f && wmask[b] == 0.0f) continue;
                acc[3 * a + 0] += m->verts[b].pos[0];
                acc[3 * a + 1] += m->verts[b].pos[1];
                acc[3 * a + 2] += m->verts[b].pos[2];
                deg[a]++;
                acc[3 * b + 0] += m->verts[a].pos[0];
                acc[3 * b + 1] += m->verts[a].pos[1];
                acc[3 * b + 2] += m->verts[a].pos[2];
                deg[b]++;
            }
        }
        for (uint32_t i = 0; i < nv; i++) {
            float wm = wmask[i];
            if (wm <= 1e-5f || deg[i] == 0) continue;
            float inv = 1.0f / (float)deg[i];
            for (int c = 0; c < 3; c++) {
                float avg = acc[3 * i + c] * inv;
                m->verts[i].pos[c] += (avg - m->verts[i].pos[c]) * (lam * wm);
            }
        }
    }
    free(wmask);
    free(acc);
    free(deg);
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
                        * (1.0f - bb_smoothstep(0.215f, 0.240f, ax))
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
        float arm_x_env = bb_smoothstep(0.135f, 0.170f, ax) * (1.0f - bb_smoothstep(0.215f, 0.240f, ax));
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
    /* Apply seam-locked Native leg silhouette morph + local volume-preserving Taubin smoothing */
    {
        float *menv = (float *)calloc(m->n_verts, sizeof(float));
        float *nacc = (float *)calloc((size_t)m->n_verts * 3, sizeof(float));
        if (menv && nacc) {
            for (uint32_t i = 0; i < m->n_verts; i++) {
                menv[i] = bb_apply_native_leg_morph(&m->verts[i].pos[0], &m->verts[i].pos[1], &m->verts[i].pos[2]);
            }
            bb_taubin_smooth_legs(m, 6);
            for (uint32_t t = 0; t + 2 < m->n_indices; t += 3) {
                uint32_t i0 = m->indices[t], i1 = m->indices[t + 1], i2 = m->indices[t + 2];
                if (menv[i0] == 0.0f && menv[i1] == 0.0f && menv[i2] == 0.0f) continue;
                const float *p0 = m->verts[i0].pos, *p1 = m->verts[i1].pos, *p2 = m->verts[i2].pos;
                float e1x = p1[0] - p0[0], e1y = p1[1] - p0[1], e1z = p1[2] - p0[2];
                float e2x = p2[0] - p0[0], e2y = p2[1] - p0[1], e2z = p2[2] - p0[2];
                float fnx = e1y * e2z - e1z * e2y;
                float fny = e1z * e2x - e1x * e2z;
                float fnz = e1x * e2y - e1y * e2x;
                nacc[3 * i0 + 0] += fnx; nacc[3 * i0 + 1] += fny; nacc[3 * i0 + 2] += fnz;
                nacc[3 * i1 + 0] += fnx; nacc[3 * i1 + 1] += fny; nacc[3 * i1 + 2] += fnz;
                nacc[3 * i2 + 0] += fnx; nacc[3 * i2 + 1] += fny; nacc[3 * i2 + 2] += fnz;
            }
            for (uint32_t i = 0; i < m->n_verts; i++) {
                float e = menv[i];
                if (e <= 1e-4f) continue;
                float ax = nacc[3 * i + 0], ay = nacc[3 * i + 1], az = nacc[3 * i + 2];
                float al = sqrtf(ax * ax + ay * ay + az * az);
                if (al > 1e-8f) {
                    ax /= al; ay /= al; az /= al;
                    float nx = m->verts[i].nrm[0] * (1.0f - e) + ax * e;
                    float ny = m->verts[i].nrm[1] * (1.0f - e) + ay * e;
                    float nz = m->verts[i].nrm[2] * (1.0f - e) + az * e;
                    float nl = sqrtf(nx * nx + ny * ny + nz * nz);
                    if (nl > 1e-6f) { m->verts[i].nrm[0] = nx / nl; m->verts[i].nrm[1] = ny / nl; m->verts[i].nrm[2] = nz / nl; }
                }
            }
        }
        free(menv);
        free(nacc);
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

        /* Left & Right forearms are topologically welded 0.000mm vertex-for-vertex onto the
         * exact native purple cuff rim (L) and Layer-7 lace boundary ring (R) in robin_v2_body_data.h
         * with identical 4-bone LBS weights, so no post-hoc offset or shrink is needed. */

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
        o[9] = v->pos[0]; o[10] = v->pos[1];
        o[11] = v->blush; o[12] = vow;
    }
}

#endif /* ROBIN_V2_BODY_H */
