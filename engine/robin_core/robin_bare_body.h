/* robin_bare_body.h: 1.51 Arm+Body graft welded onto robin.pack native neck/calf skin.
 * Runtime bit-exact pos/nrm/sdir seam sync from d->dyn_cpu, 4-bone skinning onto
 * robin.pack twist/chest/finger bones, and porcelain UV0 already baked per vertex. */
#ifndef ROBIN_BARE_BODY_H
#define ROBIN_BARE_BODY_H

#include "body.h"
#include "robin_bare_body_data.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define ROBIN_BB_STRIDE_F 13u /* pos(3), nrm(3), sdir(3), uv(2), blush(1), ow(1) */

typedef struct BareBodyVert {
    float pos[3];
    float nrm[3];
    float uv[2];
    float blush;
    float ow;
    int16_t bone[4];
    float wgt[4];
} BareBodyVert;

typedef struct BareBodyMesh {
    BareBodyVert *verts;
    uint32_t n_verts;
    uint32_t *indices;
    uint32_t n_indices;
    float *dyn_cpu;
    uint32_t *nbr;
    uint32_t *nbr_off;
} BareBodyMesh;

static int bare_body_init(BareBodyMesh *m, const BodyPack *pk) {
    memset(m, 0, sizeof *m);
    (void)pk;
    m->n_verts = ROBIN_BB_NVERTS;
    m->n_indices = ROBIN_BB_NINDICES;
    m->verts = (BareBodyVert *)calloc(m->n_verts, sizeof(BareBodyVert));
    m->indices = (uint32_t *)malloc((size_t)m->n_indices * sizeof(uint32_t));
    m->dyn_cpu = (float *)calloc((size_t)m->n_verts * ROBIN_BB_STRIDE_F, sizeof(float));
    if (!m->verts || !m->indices || !m->dyn_cpu) {
        free(m->verts); free(m->indices); free(m->dyn_cpu);
        memset(m, 0, sizeof *m);
        return -1;
    }
    for (uint32_t i = 0; i < m->n_indices; i++) m->indices[i] = (uint32_t)ROBIN_BB_IDX[i];
    for (uint32_t i = 0; i < m->n_verts; i++) {
        BareBodyVert *v = &m->verts[i];
        v->pos[0] = (float)ROBIN_BB_POS[3 * i + 0] * 1e-5f;
        v->pos[1] = (float)ROBIN_BB_POS[3 * i + 1] * 1e-5f;
        v->pos[2] = (float)ROBIN_BB_POS[3 * i + 2] * 1e-5f;
        float nx = (float)ROBIN_BB_NRM[3 * i + 0] / 127.0f;
        float ny = (float)ROBIN_BB_NRM[3 * i + 1] / 127.0f;
        float nz = (float)ROBIN_BB_NRM[3 * i + 2] / 127.0f;
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-5f) { nx /= nl; ny /= nl; nz /= nl; } else { nx = 0; ny = 1; nz = 0; }
        v->nrm[0] = nx; v->nrm[1] = ny; v->nrm[2] = nz;
        v->uv[0] = (float)ROBIN_BB_UV[2 * i + 0] / 65535.0f;
        v->uv[1] = (float)ROBIN_BB_UV[2 * i + 1] / 65535.0f;
        /* Same outline width as native calf skin. No blush tint: legs and feet use 0. */
        v->blush = 0.0f;
        {
            float ax = fabsf(v->pos[0]);
            /* Closed deltoid and ankle welds: a full inverted-hull outline
             * extrudes through the join and reads as a dark gap. Fade the
             * outline out across those bands; the outer silhouette stays. */
            float shoulder = 0.0f;
            if (v->pos[1] > 1.02f && v->pos[1] < 1.34f && ax > 0.055f && ax < 0.250f) {
                float ty = 1.0f;
                if (v->pos[1] < 1.08f) ty = (v->pos[1] - 1.02f) / 0.06f;
                else if (v->pos[1] > 1.28f) ty = (1.34f - v->pos[1]) / 0.06f;
                float tx = 1.0f;
                if (ax < 0.085f) tx = (ax - 0.055f) / 0.030f;
                else if (ax > 0.210f) tx = (0.250f - ax) / 0.040f;
                if (ty < 0.0f) ty = 0.0f; if (ty > 1.0f) ty = 1.0f;
                if (tx < 0.0f) tx = 0.0f; if (tx > 1.0f) tx = 1.0f;
                shoulder = ty * tx;
            }
            /* The right ankle weld sits near y=0.205. Keep the calf outline
             * off through that ring and ramp it back only above the weld. */
            float ankle = 0.0f;
            if (ax > 0.035f && ax < 0.200f && v->pos[1] < 0.310f) {
                ankle = v->pos[1] < 0.250f ? 1.0f : (0.310f - v->pos[1]) / 0.060f;
                if (ankle < 0.0f) ankle = 0.0f;
            }
            float hide = shoulder > ankle ? shoulder : ankle;
            /* The neck tube is thin. A full outline extrudes through the front
             * and reads as a vertical crease in idle. */
            float neck = 0.0f;
            if (v->pos[1] > 1.245f && v->pos[1] < 1.350f && ax < 0.050f) {
                neck = 1.0f;
                if (v->pos[1] < 1.262f) neck = (v->pos[1] - 1.245f) / 0.017f;
                else if (v->pos[1] > 1.332f) neck = (1.350f - v->pos[1]) / 0.018f;
                if (ax > 0.032f) neck *= (0.050f - ax) / 0.018f;
                if (neck < 0.0f) neck = 0.0f;
                if (neck > 1.0f) neck = 1.0f;
            }
            if (neck > hide) hide = neck;
            v->ow = 0.502f * (1.0f - hide);
        }
        float wsum = 0.0f;
        for (int k = 0; k < 4; k++) {
            v->bone[k] = ROBIN_BB_BONE[4 * i + k];
            v->wgt[k] = (float)ROBIN_BB_WGT[4 * i + k] / 255.0f;
            wsum += v->wgt[k];
        }
        if (wsum > 1e-5f) {
            for (int k = 0; k < 4; k++) v->wgt[k] /= wsum;
        } else {
            v->wgt[0] = 1.0f;
        }
    }
    /* One-ring neighbors, used to smooth the outline direction after skinning. */
    uint32_t *deg = (uint32_t *)calloc(m->n_verts, sizeof(uint32_t));
    if (!deg) return -1;
    for (uint32_t t = 0; t + 2 < m->n_indices; t += 3) {
        uint32_t a = m->indices[t], b = m->indices[t + 1], c = m->indices[t + 2];
        if (a < m->n_verts) deg[a] += 2;
        if (b < m->n_verts) deg[b] += 2;
        if (c < m->n_verts) deg[c] += 2;
    }
    m->nbr_off = (uint32_t *)malloc(((size_t)m->n_verts + 1) * sizeof(uint32_t));
    if (!m->nbr_off) { free(deg); return -1; }
    m->nbr_off[0] = 0;
    for (uint32_t i = 0; i < m->n_verts; i++) m->nbr_off[i + 1] = m->nbr_off[i] + deg[i];
    m->nbr = (uint32_t *)malloc((size_t)m->nbr_off[m->n_verts] * sizeof(uint32_t));
    uint32_t *cursor = (uint32_t *)calloc(m->n_verts, sizeof(uint32_t));
    if (!m->nbr || !cursor) { free(deg); free(cursor); return -1; }
    for (uint32_t t = 0; t + 2 < m->n_indices; t += 3) {
        uint32_t v[3] = { m->indices[t], m->indices[t + 1], m->indices[t + 2] };
        for (int k = 0; k < 3; k++) {
            uint32_t i = v[k], j = v[(k + 1) % 3], h = v[(k + 2) % 3];
            if (i >= m->n_verts) continue;
            m->nbr[m->nbr_off[i] + cursor[i]++] = j;
            m->nbr[m->nbr_off[i] + cursor[i]++] = h;
        }
    }
    free(deg); free(cursor);
    return 0;
}

static void bare_body_free(BareBodyMesh *m) {
    if (!m) return;
    free(m->verts); free(m->indices); free(m->dyn_cpu);
    free(m->nbr); free(m->nbr_off);
    memset(m, 0, sizeof *m);
}

static void bare_body_skin(BareBodyMesh *m, const BodyPack *pk, const BodyFrame *fr, const float *robin_dyn) {
    if (!m || !m->verts || !m->dyn_cpu || !fr || !fr->deform) return;
    const float *D = fr->deform;
    for (uint32_t i = 0; i < m->n_verts; i++) {
        const BareBodyVert *v = &m->verts[i];
        float px = 0, py = 0, pz = 0, nx = 0, ny = 0, nz = 0;
        for (int k = 0; k < 4; k++) {
            float w = v->wgt[k];
            int b = v->bone[k];
            if (w <= 1e-5f || b < 0 || (uint32_t)b >= pk->n_bones) continue;
            const float *M = D + 16 * (size_t)b;
            px += w * (M[0] * v->pos[0] + M[4] * v->pos[1] + M[8] * v->pos[2] + M[12]);
            py += w * (M[1] * v->pos[0] + M[5] * v->pos[1] + M[9] * v->pos[2] + M[13]);
            pz += w * (M[2] * v->pos[0] + M[6] * v->pos[1] + M[10] * v->pos[2] + M[14]);
            nx += w * (M[0] * v->nrm[0] + M[4] * v->nrm[1] + M[8] * v->nrm[2]);
            ny += w * (M[1] * v->nrm[0] + M[5] * v->nrm[1] + M[9] * v->nrm[2]);
            nz += w * (M[2] * v->nrm[0] + M[6] * v->nrm[1] + M[10] * v->nrm[2]);
        }
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-6f) { nx /= nl; ny /= nl; nz /= nl; }
        float *o = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i;
        o[0] = px; o[1] = py; o[2] = pz;
        o[3] = nx; o[4] = ny; o[5] = nz;
        o[6] = nx; o[7] = ny; o[8] = nz;
        o[9] = v->uv[0];
        o[10] = v->uv[1];
        o[11] = v->blush;
        o[12] = v->ow;
    }
    /* Smooth outline direction from the posed one-ring so a welded join cannot
     * extrude a spike. Seam sync below replaces this with the native sdir. */
    if (m->nbr && m->nbr_off) {
        for (uint32_t i = 0; i < m->n_verts; i++) {
            float *o = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i;
            float sx = o[3], sy = o[4], sz = o[5];
            uint32_t n = 1;
            for (uint32_t k = m->nbr_off[i]; k < m->nbr_off[i + 1]; k++) {
                uint32_t j = m->nbr[k];
                if (j >= m->n_verts) continue;
                const float *q = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)j;
                sx += q[3]; sy += q[4]; sz += q[5];
                n++;
            }
            float sl = sqrtf(sx * sx + sy * sy + sz * sz);
            if (sl > 1e-6f) { o[6] = sx / sl; o[7] = sy / sl; o[8] = sz / sl; }
            (void)n;
        }
    }
    if (robin_dyn) {
        for (uint32_t s = 0; s < ROBIN_BB_NSEAM; s++) {
            uint32_t gi = (uint32_t)ROBIN_BB_SEAM_BB_IDX[s];
            uint32_t rv = (uint32_t)ROBIN_BB_SEAM_ROBIN_VT[s];
            if (gi < m->n_verts && rv < pk->n_verts) {
                const float *rd = robin_dyn + 13 * (size_t)rv;
                float *o = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)gi;
                o[0] = rd[0]; o[1] = rd[1]; o[2] = rd[2];
                o[3] = rd[3]; o[4] = rd[4]; o[5] = rd[5];
                o[6] = rd[10]; o[7] = rd[11]; o[8] = rd[12];
            }
        }
    }
}

static int bare_body_keep_vert(uint32_t vt) {
    /* Linear scan is fine: 1820 keep ids, called at mesh build only. */
    for (uint32_t i = 0; i < ROBIN_BB_NKEEP; i++)
        if ((uint32_t)ROBIN_BB_KEEP_VT[i] == vt) return 1;
    return 0;
}

#endif /* ROBIN_BARE_BODY_H */
