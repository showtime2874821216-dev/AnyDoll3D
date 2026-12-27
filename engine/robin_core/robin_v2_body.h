/* Clean-room Robin v2 nude body.
 *
 * Only fresh donor geometry is consumed here.  The old bare-body header is
 * deliberately not included: none of its height cuts, mirrored neck patch,
 * centroid fans, attractive-point welds, or post-hoc weight patches can run.
 */
#ifndef ROBIN_V2_BODY_H
#define ROBIN_V2_BODY_H

#include "body.h"
#include "robin_v2_body_data.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define ROBIN_BB_STRIDE_F 13u
#define ROBIN_BB_NVERTS ROBIN_V2_NVERTS
#define ROBIN_BB_NINDICES ROBIN_V2_NINDICES
/* Legacy diagnostic code compiles these names but v2 has no artificial weld. */
#define ROBIN_BB_NKEEP 0u
#define ROBIN_BB_NSEAM 0u
static const uint16_t ROBIN_BB_KEEP_VT[1] = {0};
static const uint16_t ROBIN_BB_SEAM_BB_IDX[1] = {0};
static const uint16_t ROBIN_BB_SEAM_ROBIN_VT[1] = {0};

typedef struct BareBodyVert {
    float pos[3], nrm[3], uv[2], blush, ow;
    int16_t bone[4];
    float wgt[4];
} BareBodyVert;

typedef struct BareBodyMesh {
    BareBodyVert *verts;
    uint32_t n_verts, *indices, n_indices;
    float *dyn_cpu;
    uint32_t *nbr, *nbr_off;
} BareBodyMesh;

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
        v->pos[0] = (float)ROBIN_V2_POS[3 * i + 0] * 1e-5f;
        v->pos[1] = (float)ROBIN_V2_POS[3 * i + 1] * 1e-5f;
        v->pos[2] = (float)ROBIN_V2_POS[3 * i + 2] * 1e-5f;
        float nx = (float)ROBIN_V2_NRM[3 * i + 0] / 127.0f;
        float ny = (float)ROBIN_V2_NRM[3 * i + 1] / 127.0f;
        float nz = (float)ROBIN_V2_NRM[3 * i + 2] / 127.0f;
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-5f) { nx /= nl; ny /= nl; nz /= nl; }
        else { nx = 0.0f; ny = 1.0f; nz = 0.0f; }
        v->nrm[0] = nx; v->nrm[1] = ny; v->nrm[2] = nz;
        v->uv[0] = (float)ROBIN_V2_UV[2 * i + 0] / 65535.0f;
        v->uv[1] = (float)ROBIN_V2_UV[2 * i + 1] / 65535.0f;
        /* Dedicated v2-atlas marker.  This is carried by a_blush/v_uv.z, not
         * by adding 1 to U: ROBIN_V2_UV is uint16 [0,1], so a >1 sentinel
         * overflowed and sampled the original outfit texture on the body. */
        v->blush = 1.0f;
        /* An inverted hull at welded joints reads as a black wedge.  The clean
         * donor surface already has continuous geometry; do not extrude it. */
        v->ow = 0.0f;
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
    free(m->nbr); free(m->nbr_off);
    memset(m, 0, sizeof *m);
}

static void bare_body_skin(BareBodyMesh *m, const BodyPack *pk,
                           const BodyFrame *fr, const float *robin_dyn)
{
    (void)robin_dyn;
    if (!m || !m->verts || !m->dyn_cpu || !fr || !fr->deform) return;
    const float *D = fr->deform;
    for (uint32_t i = 0; i < m->n_verts; i++) {
        const BareBodyVert *v = &m->verts[i];
        float px = 0.0f, py = 0.0f, pz = 0.0f;
        float nx = 0.0f, ny = 0.0f, nz = 0.0f;
        for (int k = 0; k < 4; k++) {
            const float w = v->wgt[k];
            const int b = v->bone[k];
            if (w <= 1e-6f || b < 0 || (uint32_t)b >= pk->n_bones) continue;
            const float *M = D + 16 * (size_t)b;
            px += w * (M[0] * v->pos[0] + M[4] * v->pos[1] + M[8] * v->pos[2] + M[12]);
            py += w * (M[1] * v->pos[0] + M[5] * v->pos[1] + M[9] * v->pos[2] + M[13]);
            pz += w * (M[2] * v->pos[0] + M[6] * v->pos[1] + M[10] * v->pos[2] + M[14]);
            nx += w * (M[0] * v->nrm[0] + M[4] * v->nrm[1] + M[8] * v->nrm[2]);
            ny += w * (M[1] * v->nrm[0] + M[5] * v->nrm[1] + M[9] * v->nrm[2]);
            nz += w * (M[2] * v->nrm[0] + M[6] * v->nrm[1] + M[10] * v->nrm[2]);
        }
        const float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-6f) { nx /= nl; ny /= nl; nz /= nl; }
        float *o = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i;
        o[0] = px; o[1] = py; o[2] = pz;
        o[3] = nx; o[4] = ny; o[5] = nz;
        o[6] = nx; o[7] = ny; o[8] = nz;
        o[9] = v->uv[0]; o[10] = v->uv[1];
        o[11] = v->blush; o[12] = 0.0f;
    }
}

static int bare_body_keep_vert(uint32_t vt) { (void)vt; return 0; }

#endif
