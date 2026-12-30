/* robin_std_feet.h: Unified continuous watertight manifold rounded-toe stocking mesh
 * (标准连体袜 / 圆头包趾袜) for ALL outfit modes:
 * - draw_feet (原生脱鞋漏足): robin_std_feet_data.h welded bit-exact onto Robin's calf seam.
 * - draw_body (裸体 / 下半身脱鞋): robin_v2_body + welded rounded-toe dome (0 open edges!).
 * Replaces the disconnected sleeve & per-pixel cut completely.
 */
#ifndef ROBIN_STD_FEET_H
#define ROBIN_STD_FEET_H

#include "robin_bare_feet.h"
#include "robin_v2_body.h"
#include "robin_std_feet_data.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Bit-exact match with robin_bare_feet.h ankle/foot/toe bone weights so draw_feet
 * bare skin and standard stocking deform identically with zero ankle/Achilles poke-through. */
static void sf_assign_foot_weights(BareFootVert *v, float px, float py, float pz,
                                   int b_lc, int b_rc, int b_lf, int b_lt, int b_rf, int b_rt)
{
    int is_left = (px >= 0.0f);
    int bc = is_left ? b_lc : b_rc;
    int bf = is_left ? b_lf : b_rf;
    int bt = is_left ? b_lt : b_rt;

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

static int std_feet_init(BareFeetMesh *m, const BodyPack *pk)
{
    memset(m, 0, sizeof *m);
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

    m->n_verts   = ROBIN_SF_NVERTS;
    m->n_indices = ROBIN_SF_NINDICES;
    m->verts     = (BareFootVert *)calloc(m->n_verts, sizeof(BareFootVert));
    m->indices   = (uint32_t *)malloc((size_t)m->n_indices * sizeof(uint32_t));
    m->dyn_cpu   = (float *)calloc((size_t)m->n_verts * ROBIN_BF_STRIDE_F, sizeof(float));
    if (!m->verts || !m->indices || !m->dyn_cpu) {
        free(m->verts); free(m->indices); free(m->dyn_cpu);
        memset(m, 0, sizeof *m);
        return -1;
    }

    for (uint32_t i = 0; i < m->n_indices; i++) m->indices[i] = (uint32_t)ROBIN_SF_IDX[i];

    for (uint32_t i = 0; i < m->n_verts; i++) {
        BareFootVert *v = &m->verts[i];
        float px = (float)ROBIN_SF_POS[3 * i + 0] * 1e-5f;
        float py = (float)ROBIN_SF_POS[3 * i + 1] * 1e-5f;
        float pz = (float)ROBIN_SF_POS[3 * i + 2] * 1e-5f;
        float nx = (float)ROBIN_SF_NRM[3 * i + 0] / 127.0f;
        float ny = (float)ROBIN_SF_NRM[3 * i + 1] / 127.0f;
        float nz = (float)ROBIN_SF_NRM[3 * i + 2] / 127.0f;
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-5f) { nx /= nl; ny /= nl; nz /= nl; } else { nx = 0; ny = 1; nz = 0; }

        v->pos[0] = px; v->pos[1] = py; v->pos[2] = pz;
        v->nrm[0] = nx; v->nrm[1] = ny; v->nrm[2] = nz;
        v->uv[0]  = (float)ROBIN_SF_UV[2 * i + 0] / 65535.0f;
        v->uv[1]  = (float)ROBIN_SF_UV[2 * i + 1] / 65535.0f;
        v->blush  = 0.0f;
        v->ow     = 1.0f;
    }

    /* Apply identical seam-pinned ankle Taubin fairing so stocking matches bare skin with 0 poke-through */
    bf_smooth_ankle_band(m, ROBIN_SF_SEAM_BF_IDX, ROBIN_SF_NSEAM, 18);

    for (uint32_t i = 0; i < m->n_verts; i++) {
        BareFootVert *v = &m->verts[i];
        sf_assign_foot_weights(v, v->pos[0], v->pos[1], v->pos[2], b_lc, b_rc, b_lf, b_lt, b_rf, b_rt);
    }
    return 0;
}

static void std_feet_skin(BareFeetMesh *m, const BodyPack *pk, const BodyFrame *fr, const float *robin_dyn)
{
    if (!m || !m->verts || !m->dyn_cpu || !fr || !fr->deform) return;
    bare_feet_skin(m, pk, fr, NULL);
    if (robin_dyn) {
        for (uint32_t s = 0; s < ROBIN_SF_NSEAM; s++) {
            uint32_t fi = (uint32_t)ROBIN_SF_SEAM_BF_IDX[s];
            uint32_t rv = (uint32_t)ROBIN_SF_SEAM_ROBIN_VT[s];
            if (fi < m->n_verts && rv < pk->n_verts) {
                const float *rd = robin_dyn + 13 * (size_t)rv;
                float *o = m->dyn_cpu + ROBIN_BF_STRIDE_F * (size_t)fi;
                o[0] = rd[0];  o[1] = rd[1];  o[2] = rd[2];
                o[3] = rd[3];  o[4] = rd[4];  o[5] = rd[5];
                o[6] = rd[10]; o[7] = rd[11]; o[8] = rd[12];
            }
        }
    }
}

static int std_dome_init(BareFeetMesh *m, const BodyPack *pk)
{
    memset(m, 0, sizeof *m);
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

    m->n_verts   = ROBIN_SF_DOME_NVERTS;
    m->n_indices = 0;
    m->verts     = (BareFootVert *)calloc(m->n_verts, sizeof(BareFootVert));
    m->dyn_cpu   = (float *)calloc((size_t)m->n_verts * ROBIN_BF_STRIDE_F, sizeof(float));
    if (!m->verts || !m->dyn_cpu) {
        free(m->verts); free(m->dyn_cpu);
        memset(m, 0, sizeof *m);
        return -1;
    }

    for (uint32_t i = 0; i < m->n_verts; i++) {
        BareFootVert *v = &m->verts[i];
        float px = (float)ROBIN_SF_DOME_POS[3 * i + 0] * 1e-5f;
        float py = (float)ROBIN_SF_DOME_POS[3 * i + 1] * 1e-5f;
        float pz = (float)ROBIN_SF_DOME_POS[3 * i + 2] * 1e-5f;
        float nx = (float)ROBIN_SF_DOME_NRM[3 * i + 0] / 127.0f;
        float ny = (float)ROBIN_SF_DOME_NRM[3 * i + 1] / 127.0f;
        float nz = (float)ROBIN_SF_DOME_NRM[3 * i + 2] / 127.0f;
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-5f) { nx /= nl; ny /= nl; nz /= nl; } else { nx = 0; ny = 1; nz = 0; }

        v->pos[0] = px; v->pos[1] = py; v->pos[2] = pz;
        v->nrm[0] = nx; v->nrm[1] = ny; v->nrm[2] = nz;
        v->uv[0]  = 0.5f; v->uv[1] = 0.5f;
        v->blush  = 0.0f; v->ow = 1.0f;
        sf_assign_foot_weights(v, px, py, pz, b_lc, b_rc, b_lf, b_lt, b_rf, b_rt);
    }
    return 0;
}

static int std_body_stock_build_indices(const BareBodyMesh *body, int lower_only,
                                        uint32_t **out_ib, uint32_t *out_nidx)
{
    if (!body || !body->indices || body->n_indices == 0 || !out_ib || !out_nidx) return -1;
    uint32_t n_tris = body->n_indices / 3u;
    uint8_t *drop = (uint8_t *)calloc(n_tris, 1);
    if (!drop) return -1;
    for (uint32_t i = 0; i < ROBIN_SF_V2_NDROP; i++) {
        uint32_t ti = (uint32_t)ROBIN_SF_V2_DROP_TRIS[i];
        if (ti < n_tris) drop[ti] = 1;
    }

    uint32_t cap = body->n_indices + ROBIN_SF_DOME_NINDICES;
    uint32_t *ib = (uint32_t *)malloc((size_t)cap * sizeof(uint32_t));
    if (!ib) { free(drop); return -1; }

    uint32_t nc = 0;
    for (uint32_t t = 0; t < n_tris; t++) {
        if (drop[t]) continue;
        uint32_t i0 = body->indices[3 * t + 0];
        uint32_t i1 = body->indices[3 * t + 1];
        uint32_t i2 = body->indices[3 * t + 2];
        if (lower_only) {
            float y0 = body->verts[i0].pos[1];
            float y1 = body->verts[i1].pos[1];
            float y2 = body->verts[i2].pos[1];
            if (y0 > 0.96f && y1 > 0.96f && y2 > 0.96f) continue;
        }
        ib[nc++] = i0; ib[nc++] = i1; ib[nc++] = i2;
    }
    free(drop);

    /* Append welded rounded-toe dome triangles referencing body vertices (<ROBIN_V2_NVERTS)
     * and dome vertices (remapped to >= body->n_verts when legs are subdivided). */
    uint32_t dome_base = body->n_verts;
    for (uint32_t i = 0; i < ROBIN_SF_DOME_NINDICES; i++) {
        uint32_t idx = (uint32_t)ROBIN_SF_DOME_V2_IDX[i];
        if (idx >= ROBIN_V2_NVERTS) idx = dome_base + (idx - ROBIN_V2_NVERTS);
        ib[nc++] = idx;
    }
    *out_ib = ib;
    *out_nidx = nc;
    return 0;
}

#endif /* ROBIN_STD_FEET_H */
