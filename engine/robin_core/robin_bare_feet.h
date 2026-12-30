/* robin_bare_feet.h: Watertight topologically-stitched 3D bare-foot mesh welded directly onto
 * Robin's exact Comp 1840 (R) & Comp 2183 (L) calf boundary loops with live bit-exact pos/nrm/sdir
 * seam sync, Skn_L/R_Calf_Adv skinning, and per-vertex UV0 transfer. */
#ifndef ROBIN_BARE_FEET_H
#define ROBIN_BARE_FEET_H

#include "body.h"
#include "robin_bare_feet_data.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define ROBIN_BF_STRIDE_F 13u /* pos(3), nrm(3), sdir(3), uv(2), blush(1), ow(1) = 52 bytes */

typedef struct BareFootVert {
    float pos[3];
    float nrm[3];
    float uv[2];
    float blush;
    float ow;
    int32_t bone[3];
    float wgt[3];
} BareFootVert;

typedef struct BareFeetMesh {
    BareFootVert *verts;
    uint32_t n_verts;
    uint32_t *indices;
    uint32_t n_indices;
    float *dyn_cpu; /* n_verts * 13 floats: pos(3), nrm(3), sdir(3), uv(2), blush(1), ow(1) */
} BareFeetMesh;

static float bf_smoothstep(float e0, float e1, float x) {
    float t = (x - e0) / (e1 - e0);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

/* Volume-preserving seam-pinned Taubin smoothing + normal fairing across the ankle-above-heel band.
 * Eliminates the 50-86 deg Achilles/malleolus polygonal creases right above the heel while keeping
 * the top calf seam ring bit-exact (0.000mm drift) and leaving heel pad, sole, arch & toes untouched. */
static void bf_smooth_ankle_band(BareFeetMesh *m, const uint16_t *seam_idx, uint32_t n_seam, int iters) {
    if (!m || !m->verts || !m->indices || m->n_verts == 0 || m->n_indices < 3) return;
    uint32_t nv = m->n_verts, ni = m->n_indices;
    uint8_t  *is_seam = (uint8_t *)calloc(nv, 1);
    float    *wmask   = (float *)calloc(nv, sizeof(float));
    float    *acc     = (float *)calloc((size_t)nv * 3, sizeof(float));
    float    *wsum    = (float *)calloc(nv, sizeof(float));
    if (!is_seam || !wmask || !acc || !wsum) {
        free(is_seam); free(wmask); free(acc); free(wsum);
        return;
    }
    for (uint32_t s = 0; s < n_seam; s++) {
        uint32_t fi = (uint32_t)seam_idx[s];
        if (fi < nv) is_seam[fi] = 1;
    }

    /* Smooth mask: 0 below heel top (y<0.064), full [1.0] across ankle-above-heel joint, 0 on pinned seam ring */
    for (uint32_t i = 0; i < nv; i++) {
        if (is_seam[i]) { wmask[i] = 0.0f; continue; }
        float px = m->verts[i].pos[0];
        float py = m->verts[i].pos[1];
        float pz = m->verts[i].pos[2];
        float seam_y = (px >= 0.0f) ? 0.2044f : 0.1748f;
        /* Slightly lower start on rear Achilles (z < 0) to smooth right down to the upper heel curve */
        float y_lo = (pz < 0.0f) ? 0.064f : 0.078f;
        float y_hi = (pz < 0.0f) ? 0.094f : 0.106f;
        float ym = bf_smoothstep(y_lo, y_hi, py);
        if (py > seam_y + 0.005f) ym = 0.0f;
        wmask[i] = ym;
    }

    /* 1. Volume-preserving Taubin smoothing (lambda=+0.50, mu=-0.52) kills all high-frequency kinks & creases
     *    while keeping natural ankle circumference and tangent continuity into the pinned calf seam. */
    const float lambdas[2] = { 0.50f, -0.52f };
    for (int it = 0; it < iters * 2; it++) {
        float lam = lambdas[it & 1];
        memset(acc, 0, (size_t)nv * 3 * sizeof(float));
        memset(wsum, 0, (size_t)nv * sizeof(float));
        for (uint32_t t = 0; t + 2 < ni; t += 3) {
            uint32_t e[3] = { m->indices[t], m->indices[t + 1], m->indices[t + 2] };
            for (int k = 0; k < 3; k++) {
                uint32_t a = e[k], b = e[(k + 1) % 3];
                if (a >= nv || b >= nv) continue;
                if (wmask[a] <= 1e-5f && wmask[b] <= 1e-5f) continue;
                /* Give slightly higher weight to seam ring anchors so adjacent ring aligns smoothly to calf */
                float wa = is_seam[b] ? 1.35f : 1.0f;
                float wb = is_seam[a] ? 1.35f : 1.0f;
                acc[3 * a + 0] += m->verts[b].pos[0] * wa;
                acc[3 * a + 1] += m->verts[b].pos[1] * wa;
                acc[3 * a + 2] += m->verts[b].pos[2] * wa;
                wsum[a] += wa;
                acc[3 * b + 0] += m->verts[a].pos[0] * wb;
                acc[3 * b + 1] += m->verts[a].pos[1] * wb;
                acc[3 * b + 2] += m->verts[a].pos[2] * wb;
                wsum[b] += wb;
            }
        }
        for (uint32_t i = 0; i < nv; i++) {
            float wm = wmask[i];
            if (wm <= 1e-5f || wsum[i] <= 1e-5f) continue;
            float inv = 1.0f / wsum[i];
            for (int c = 0; c < 3; c++) {
                float avg = acc[3 * i + c] * inv;
                m->verts[i].pos[c] += (avg - m->verts[i].pos[c]) * (lam * wm);
            }
        }
    }

    /* 2. Recompute exact area-weighted outward vertex normals on the faired ankle surface */
    memset(acc, 0, (size_t)nv * 3 * sizeof(float));
    for (uint32_t t = 0; t + 2 < ni; t += 3) {
        uint32_t i0 = m->indices[t], i1 = m->indices[t + 1], i2 = m->indices[t + 2];
        if (i0 >= nv || i1 >= nv || i2 >= nv) continue;
        const float *p0 = m->verts[i0].pos, *p1 = m->verts[i1].pos, *p2 = m->verts[i2].pos;
        float e1x = p1[0] - p0[0], e1y = p1[1] - p0[1], e1z = p1[2] - p0[2];
        float e2x = p2[0] - p0[0], e2y = p2[1] - p0[1], e2z = p2[2] - p0[2];
        float nx = e1y * e2z - e1z * e2y;
        float ny = e1z * e2x - e1x * e2z;
        float nz = e1x * e2y - e1y * e2x;
        acc[3 * i0 + 0] += nx; acc[3 * i0 + 1] += ny; acc[3 * i0 + 2] += nz;
        acc[3 * i1 + 0] += nx; acc[3 * i1 + 1] += ny; acc[3 * i1 + 2] += nz;
        acc[3 * i2 + 0] += nx; acc[3 * i2 + 1] += ny; acc[3 * i2 + 2] += nz;
    }
    for (uint32_t i = 0; i < nv; i++) {
        float wm = wmask[i];
        if (wm <= 1e-5f) continue; /* keep pinned seam normals & untouched lower-foot normals */
        float nx = acc[3 * i + 0], ny = acc[3 * i + 1], nz = acc[3 * i + 2];
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-7f) {
            nx /= nl; ny /= nl; nz /= nl;
            /* Blend smoothly with baked normal across the lower mask boundary */
            float bx = m->verts[i].nrm[0] * (1.0f - wm) + nx * wm;
            float by = m->verts[i].nrm[1] * (1.0f - wm) + ny * wm;
            float bz = m->verts[i].nrm[2] * (1.0f - wm) + nz * wm;
            float bl = sqrtf(bx * bx + by * by + bz * bz);
            if (bl > 1e-7f) {
                m->verts[i].nrm[0] = bx / bl;
                m->verts[i].nrm[1] = by / bl;
                m->verts[i].nrm[2] = bz / bl;
            }
        }
    }

    /* 3. Gentle normal-only Laplacian pass across ankle-to-calf transition for silky specular & crease lines */
    for (int it = 0; it < 3; it++) {
        memset(acc, 0, (size_t)nv * 3 * sizeof(float));
        memset(wsum, 0, (size_t)nv * sizeof(float));
        for (uint32_t t = 0; t + 2 < ni; t += 3) {
            uint32_t e[3] = { m->indices[t], m->indices[t + 1], m->indices[t + 2] };
            for (int k = 0; k < 3; k++) {
                uint32_t a = e[k], b = e[(k + 1) % 3];
                if (a >= nv || b >= nv) continue;
                if (wmask[a] <= 1e-5f && wmask[b] <= 1e-5f) continue;
                acc[3 * a + 0] += m->verts[b].nrm[0];
                acc[3 * a + 1] += m->verts[b].nrm[1];
                acc[3 * a + 2] += m->verts[b].nrm[2];
                wsum[a] += 1.0f;
                acc[3 * b + 0] += m->verts[a].nrm[0];
                acc[3 * b + 1] += m->verts[a].nrm[1];
                acc[3 * b + 2] += m->verts[a].nrm[2];
                wsum[b] += 1.0f;
            }
        }
        for (uint32_t i = 0; i < nv; i++) {
            float wm = wmask[i];
            if (wm <= 1e-5f || wsum[i] <= 1e-5f) continue;
            float inv = 1.0f / wsum[i];
            float nx = m->verts[i].nrm[0] + (acc[3 * i + 0] * inv - m->verts[i].nrm[0]) * (0.45f * wm);
            float ny = m->verts[i].nrm[1] + (acc[3 * i + 1] * inv - m->verts[i].nrm[1]) * (0.45f * wm);
            float nz = m->verts[i].nrm[2] + (acc[3 * i + 2] * inv - m->verts[i].nrm[2]) * (0.45f * wm);
            float nl = sqrtf(nx * nx + ny * ny + nz * nz);
            if (nl > 1e-7f) {
                m->verts[i].nrm[0] = nx / nl;
                m->verts[i].nrm[1] = ny / nl;
                m->verts[i].nrm[2] = nz / nl;
            }
        }
    }

    free(is_seam); free(wmask); free(acc); free(wsum);
}

static int bare_feet_init(BareFeetMesh *m, const BodyPack *pk) {
    memset(m, 0, sizeof *m);
    /* Use Robin's exact calf-twist skinning bones (Skn_L/R_Calf_Adv) so posed calves & ankles never diverge! */
    int b_lc = body_find_bone(pk, "Skn_L_Calf_Adv");
    if (b_lc < 0) b_lc = body_find_bone(pk, "Bip001 L Calf");
    int b_rc = body_find_bone(pk, "Skn_R_Calf_Adv");
    if (b_rc < 0) b_rc = body_find_bone(pk, "Bip001 R Calf");
    int b_lf = body_find_bone(pk, "Bip001 L Foot"), b_lt = body_find_bone(pk, "Bip001 L Toe0");
    int b_rf = body_find_bone(pk, "Bip001 R Foot"), b_rt = body_find_bone(pk, "Bip001 R Toe0");
    if (b_lf < 0 || b_rf < 0) return -1;
    if (b_lc < 0) b_lc = b_lf;
    if (b_lt < 0) b_lt = b_lf;
    if (b_rc < 0) b_rc = b_rf;
    if (b_rt < 0) b_rt = b_rf;

    m->n_verts   = ROBIN_BF_NVERTS;
    m->n_indices = ROBIN_BF_NINDICES;
    m->verts     = (BareFootVert *)calloc(m->n_verts, sizeof(BareFootVert));
    m->indices   = (uint32_t *)malloc((size_t)m->n_indices * sizeof(uint32_t));
    m->dyn_cpu   = (float *)calloc((size_t)m->n_verts * ROBIN_BF_STRIDE_F, sizeof(float));
    if (!m->verts || !m->indices || !m->dyn_cpu) {
        free(m->verts); free(m->indices); free(m->dyn_cpu);
        memset(m, 0, sizeof *m);
        return -1;
    }

    for (uint32_t i = 0; i < m->n_indices; i++) m->indices[i] = (uint32_t)ROBIN_BF_IDX[i];

    for (uint32_t i = 0; i < m->n_verts; i++) {
        BareFootVert *v = &m->verts[i];
        float px = (float)ROBIN_BF_POS[3*i + 0] * 1e-5f;
        float py = (float)ROBIN_BF_POS[3*i + 1] * 1e-5f;
        float pz = (float)ROBIN_BF_POS[3*i + 2] * 1e-5f;
        float nx = (float)ROBIN_BF_NRM[3*i + 0] / 127.0f;
        float ny = (float)ROBIN_BF_NRM[3*i + 1] / 127.0f;
        float nz = (float)ROBIN_BF_NRM[3*i + 2] / 127.0f;
        float nl = sqrtf(nx*nx + ny*ny + nz*nz);
        if (nl > 1e-5f) { nx /= nl; ny /= nl; nz /= nl; } else { nx = 0; ny = 1; nz = 0; }

        v->pos[0] = px; v->pos[1] = py; v->pos[2] = pz;
        v->nrm[0] = nx; v->nrm[1] = ny; v->nrm[2] = nz;
        v->uv[0]  = (float)ROBIN_BF_UV[2*i + 0] / 65535.0f;
        v->uv[1]  = (float)ROBIN_BF_UV[2*i + 1] / 65535.0f;

        /* Subtle anime rosy tint strictly on toe tips & heel (0% at ankle/instep for seamless leg match) */
        float toe_b  = bf_smoothstep(0.072f, 0.122f, pz) * (1.0f - bf_smoothstep(0.022f, 0.048f, py));
        float heel_b = bf_smoothstep(-0.010f, -0.034f, pz) * (1.0f - bf_smoothstep(0.018f, 0.045f, py));
        v->blush = toe_b * 0.55f + heel_b * 0.30f;
        if (v->blush > 1.0f) v->blush = 1.0f;

        /* Watertight seam: match Robin's exact 0.502 outline width across calf/ankle, delicate 0.28 on toes */
        float toe_ow = bf_smoothstep(0.065f, 0.098f, pz) * (1.0f - bf_smoothstep(0.028f, 0.052f, py));
        v->ow = 0.502f + (0.140f - 0.502f) * toe_ow;
    }

    /* Fair ankle-above-heel band BEFORE assigning skinning weights so weights match the smoothed joint! */
    bf_smooth_ankle_band(m, ROBIN_BF_SEAM_BF_IDX, ROBIN_BF_NSEAM, 18);

    for (uint32_t i = 0; i < m->n_verts; i++) {
        BareFootVert *v = &m->verts[i];
        float px = v->pos[0], py = v->pos[1], pz = v->pos[2];
        int is_left = (px >= 0.0f);
        int bc = is_left ? b_lc : b_rc;
        int bf = is_left ? b_lf : b_rf;
        int bt = is_left ? b_lt : b_rt;

        /* Wide, gradual calf-to-foot blend straddling Bip001 L/R Foot pivot (y=0.110m).
         * The top seam ring is overwritten bit-exact from the live calf, so the bridge stays welded. */
        float w_calf = bf_smoothstep(0.082f, 0.162f, py);
        float w_toe  = bf_smoothstep(0.058f, 0.105f, pz) * (1.0f - w_calf);
        float w_foot = 1.0f - w_calf - w_toe;
        if (w_foot < 0.0f) w_foot = 0.0f;
        float wsum = w_calf + w_foot + w_toe;
        if (wsum > 1e-5f) { w_calf /= wsum; w_foot /= wsum; w_toe /= wsum; } else { w_foot = 1.0f; }

        v->bone[0] = bc; v->wgt[0] = w_calf;
        v->bone[1] = bf; v->wgt[1] = w_foot;
        v->bone[2] = bt; v->wgt[2] = w_toe;
    }
    return 0;
}

static void bare_feet_free(BareFeetMesh *m) {
    if (!m) return;
    free(m->verts); free(m->indices); free(m->dyn_cpu);
    memset(m, 0, sizeof *m);
}

static void bare_feet_skin(BareFeetMesh *m, const BodyPack *pk, const BodyFrame *fr, const float *robin_dyn) {
    if (!m || !m->verts || !m->dyn_cpu || !fr || !fr->deform) return;
    const float *D = fr->deform;
    for (uint32_t i = 0; i < m->n_verts; i++) {
        const BareFootVert *v = &m->verts[i];
        float px = 0, py = 0, pz = 0, nx = 0, ny = 0, nz = 0;
        for (int k = 0; k < 3; k++) {
            float w = v->wgt[k];
            int b = v->bone[k];
            if (w <= 1e-5f || b < 0 || (uint32_t)b >= pk->n_bones) continue;
            const float *M = D + 16 * (size_t)b;
            px += w * (M[0]*v->pos[0] + M[4]*v->pos[1] + M[8]*v->pos[2] + M[12]);
            py += w * (M[1]*v->pos[0] + M[5]*v->pos[1] + M[9]*v->pos[2] + M[13]);
            pz += w * (M[2]*v->pos[0] + M[6]*v->pos[1] + M[10]*v->pos[2] + M[14]);
            nx += w * (M[0]*v->nrm[0] + M[4]*v->nrm[1] + M[8]*v->nrm[2]);
            ny += w * (M[1]*v->nrm[0] + M[5]*v->nrm[1] + M[9]*v->nrm[2]);
            nz += w * (M[2]*v->nrm[0] + M[6]*v->nrm[1] + M[10]*v->nrm[2]);
        }
        float nl = sqrtf(nx*nx + ny*ny + nz*nz);
        if (nl > 1e-6f) { nx /= nl; ny /= nl; nz /= nl; }

        float *o = m->dyn_cpu + ROBIN_BF_STRIDE_F * (size_t)i;
        o[0]  = px; o[1]  = py; o[2]  = pz;
        o[3]  = nx; o[4]  = ny; o[5]  = nz;
        o[6]  = nx; o[7]  = ny; o[8]  = nz; /* smooth outline direction = surface normal on feet */
        o[9]  = v->uv[0];
        o[10] = v->uv[1];
        o[11] = v->blush;
        o[12] = v->ow;
    }

    /* Bit-exact live seam welding: copy pos, nrm, and sdir directly from Robin's live skinned calf vertices */
    if (robin_dyn) {
        for (uint32_t s = 0; s < ROBIN_BF_NSEAM; s++) {
            uint32_t fi = (uint32_t)ROBIN_BF_SEAM_BF_IDX[s];
            uint32_t rv = (uint32_t)ROBIN_BF_SEAM_ROBIN_VT[s];
            if (fi < m->n_verts && rv < pk->n_verts) {
                const float *rd = robin_dyn + 13 * (size_t)rv;
                float *o = m->dyn_cpu + ROBIN_BF_STRIDE_F * (size_t)fi;
                o[0] = rd[0];  o[1] = rd[1];  o[2] = rd[2];
                o[3] = rd[3];  o[4] = rd[4];  o[5] = rd[5];
                o[6] = rd[10]; o[7] = rd[11]; o[8] = rd[12];
                /* UV stays on the baked seam values, which already match calf UV0. */
            }
        }
    }
}

#endif /* ROBIN_BARE_FEET_H */
