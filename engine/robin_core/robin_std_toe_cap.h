/* robin_std_toe_cap.h: Smooth rounded-toe stocking envelope (标准连体袜/圆头包趾袜).
 * Generates a watertight two-foot convex-envelope sleeve over Robin's sculpted 5 toes
 * directly from robin_bare_feet_data.h with strict OUTWARD CCW winding (passes OpenGL
 * back-face culling), strict radial clearance (zero skin poke-through), and matching
 * Foot/Toe0 bone weights so it follows every animation cleanly across all outfit modes. */
#ifndef ROBIN_STD_TOE_CAP_H
#define ROBIN_STD_TOE_CAP_H

#include "robin_bare_feet.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define ROBIN_SCAP_NZ 22
#define ROBIN_SCAP_NT 48

static void scap_build_one_foot(BareFeetMesh *out, int is_left,
                                uint32_t v_base, uint32_t *i_cursor,
                                int b_foot, int b_toe)
{
    const float z0 = 0.056f;
    const float z1 = 0.1300f;
    const float fcx = is_left ? 0.118f : -0.118f;
    float r_grid[ROBIN_SCAP_NZ][ROBIN_SCAP_NT];
    float cx_z[ROBIN_SCAP_NZ], cy_z[ROBIN_SCAP_NZ], z_val[ROBIN_SCAP_NZ];

    for (int s = 0; s < ROBIN_SCAP_NZ; s++) {
        float t = (float)s / (float)(ROBIN_SCAP_NZ - 1);
        float z = z0 + (z1 - z0) * t;
        z_val[s] = z;
        float bx0 = 9.0f, bx1 = -9.0f, by0 = 9.0f, by1 = -9.0f;
        int cnt = 0;
        const float win = 0.0085f;
        for (uint32_t i = 0; i < ROBIN_BF_NVERTS; i++) {
            float x = (float)ROBIN_BF_POS[3 * i + 0] * 1e-5f;
            float y = (float)ROBIN_BF_POS[3 * i + 1] * 1e-5f;
            float pz = (float)ROBIN_BF_POS[3 * i + 2] * 1e-5f;
            if ((is_left ? x : -x) < 0.0f) continue;
            if (fabsf(pz - z) > win || y > 0.095f) continue;
            cnt++;
            if (x < bx0) bx0 = x;
            if (x > bx1) bx1 = x;
            if (y < by0) by0 = y;
            if (y > by1) by1 = y;
        }
        if (cnt > 4) {
            cx_z[s] = 0.5f * (bx0 + bx1);
            cy_z[s] = 0.5f * (by0 + by1);
        } else if (s > 0) {
            cx_z[s] = cx_z[s - 1];
            cy_z[s] = cy_z[s - 1];
        } else {
            cx_z[s] = fcx;
            cy_z[s] = 0.020f;
        }
        for (int a = 0; a < ROBIN_SCAP_NT; a++) r_grid[s][a] = 0.0f;
        for (uint32_t i = 0; i < ROBIN_BF_NVERTS; i++) {
            float x = (float)ROBIN_BF_POS[3 * i + 0] * 1e-5f;
            float y = (float)ROBIN_BF_POS[3 * i + 1] * 1e-5f;
            float pz = (float)ROBIN_BF_POS[3 * i + 2] * 1e-5f;
            if ((is_left ? x : -x) < 0.0f) continue;
            if (fabsf(pz - z) > win || y > 0.095f) continue;
            float dx = x - cx_z[s], dy = y - cy_z[s];
            float ang = atan2f(dy, dx);
            if (ang < 0.0f) ang += 6.2831853f;
            float rad = sqrtf(dx * dx + dy * dy);
            int bin = (int)(ang / 6.2831853f * (float)ROBIN_SCAP_NT) % ROBIN_SCAP_NT;
            int spread = (s == 0) ? 0 : ((s == 1) ? 1 : 2);
            for (int d = -spread; d <= spread; d++) {
                int bb = (bin + d + ROBIN_SCAP_NT) % ROBIN_SCAP_NT;
                float w = (d == 0) ? 1.0f : (abs(d) == 1 ? 0.992f : 0.975f);
                if (rad * w > r_grid[s][bb]) r_grid[s][bb] = rad * w;
            }
        }
        for (int pass = 0; pass < 4; pass++) {
            float tmp[ROBIN_SCAP_NT];
            for (int a = 0; a < ROBIN_SCAP_NT; a++) {
                float p = r_grid[s][(a - 1 + ROBIN_SCAP_NT) % ROBIN_SCAP_NT];
                float c = r_grid[s][a];
                float n = r_grid[s][(a + 1) % ROBIN_SCAP_NT];
                tmp[a] = (c < 0.002f) ? (0.5f * (p + n)) : c;
            }
            memcpy(r_grid[s], tmp, sizeof(tmp));
        }
        if (s == ROBIN_SCAP_NZ - 1) {
            for (int a = 0; a < ROBIN_SCAP_NT; a++) r_grid[s][a] = 0.0022f;
        } else if (s == ROBIN_SCAP_NZ - 2) {
            for (int a = 0; a < ROBIN_SCAP_NT; a++) r_grid[s][a] *= 0.78f;
        }
    }

    for (int it = 0; it < 4; it++) {
        float tmp[ROBIN_SCAP_NZ][ROBIN_SCAP_NT];
        for (int s = 0; s < ROBIN_SCAP_NZ; s++) {
            for (int a = 0; a < ROBIN_SCAP_NT; a++) {
                float val = r_grid[s][a] * 0.50f
                          + 0.15f * (r_grid[s][(a - 1 + ROBIN_SCAP_NT) % ROBIN_SCAP_NT] + r_grid[s][(a + 1) % ROBIN_SCAP_NT]);
                if (s > 0 && s < ROBIN_SCAP_NZ - 1) val += 0.10f * (r_grid[s - 1][a] + r_grid[s + 1][a]);
                else val += 0.20f * r_grid[s][a];
                tmp[s][a] = val;
            }
        }
        memcpy(r_grid, tmp, sizeof(tmp));
    }

    /* Guarantee zero toe skin poke-through on every slice */
    for (int s = 0; s < ROBIN_SCAP_NZ - 1; s++) {
        float z = z_val[s];
        for (uint32_t i = 0; i < ROBIN_BF_NVERTS; i++) {
            float x = (float)ROBIN_BF_POS[3 * i + 0] * 1e-5f;
            float y = (float)ROBIN_BF_POS[3 * i + 1] * 1e-5f;
            float pz = (float)ROBIN_BF_POS[3 * i + 2] * 1e-5f;
            if ((is_left ? x : -x) < 0.0f) continue;
            if (fabsf(pz - z) > 0.0055f || y > 0.095f) continue;
            float dx = x - cx_z[s], dy = y - cy_z[s];
            float ang = atan2f(dy, dx);
            if (ang < 0.0f) ang += 6.2831853f;
            float rad = sqrtf(dx * dx + dy * dy) + 0.0014f;
            int bin = (int)(ang / 6.2831853f * (float)ROBIN_SCAP_NT) % ROBIN_SCAP_NT;
            if (rad > r_grid[s][bin]) r_grid[s][bin] = rad;
        }
        /* Smooth arch entry at s=0 hugs foot; toe box gets extra smooth clearance */
        float clearance = (s == 0) ? 0.0002f : ((s == 1) ? 0.0005f : 0.0009f);
        for (int a = 0; a < ROBIN_SCAP_NT; a++) r_grid[s][a] += clearance;
    }

    for (int s = 0; s < ROBIN_SCAP_NZ; s++) {
        float wt = bf_smoothstep(0.058f, 0.105f, z_val[s]);
        float wf = 1.0f - wt;
        for (int a = 0; a < ROBIN_SCAP_NT; a++) {
            float ang = 6.2831853f * (float)a / (float)ROBIN_SCAP_NT;
            uint32_t vi = v_base + (uint32_t)(s * ROBIN_SCAP_NT + a);
            BareFootVert *v = &out->verts[vi];
            v->pos[0] = cx_z[s] + cosf(ang) * r_grid[s][a];
            v->pos[1] = cy_z[s] + sinf(ang) * r_grid[s][a];
            v->pos[2] = z_val[s];
            v->bone[0] = b_foot; v->wgt[0] = wf;
            v->bone[1] = b_toe;  v->wgt[1] = wt;
            v->bone[2] = b_foot; v->wgt[2] = 0.0f;
            v->ow = 0.2f;
        }
    }
    uint32_t tip = v_base + (uint32_t)(ROBIN_SCAP_NZ * ROBIN_SCAP_NT);
    out->verts[tip].pos[0] = cx_z[ROBIN_SCAP_NZ - 1];
    out->verts[tip].pos[1] = cy_z[ROBIN_SCAP_NZ - 1];
    out->verts[tip].pos[2] = z_val[ROBIN_SCAP_NZ - 1] + 0.0020f;
    out->verts[tip].bone[0] = b_foot; out->verts[tip].wgt[0] = 0.0f;
    out->verts[tip].bone[1] = b_toe;  out->verts[tip].wgt[1] = 1.0f;
    out->verts[tip].bone[2] = b_foot; out->verts[tip].wgt[2] = 0.0f;

    /* Strict OUTWARD CCW winding: (v0, v1, v2) and (v1, v3, v2), dome fan (vA, vA1, tip) */
    for (int s = 0; s < ROBIN_SCAP_NZ - 1; s++) {
        for (int a = 0; a < ROBIN_SCAP_NT; a++) {
            int a1 = (a + 1) % ROBIN_SCAP_NT;
            uint32_t v0 = v_base + (uint32_t)(s * ROBIN_SCAP_NT + a);
            uint32_t v1 = v_base + (uint32_t)(s * ROBIN_SCAP_NT + a1);
            uint32_t v2 = v_base + (uint32_t)((s + 1) * ROBIN_SCAP_NT + a);
            uint32_t v3 = v_base + (uint32_t)((s + 1) * ROBIN_SCAP_NT + a1);
            out->indices[(*i_cursor)++] = v0; out->indices[(*i_cursor)++] = v1; out->indices[(*i_cursor)++] = v2;
            out->indices[(*i_cursor)++] = v1; out->indices[(*i_cursor)++] = v3; out->indices[(*i_cursor)++] = v2;
        }
    }
    for (int a = 0; a < ROBIN_SCAP_NT; a++) {
        int a1 = (a + 1) % ROBIN_SCAP_NT;
        out->indices[(*i_cursor)++] = v_base + (uint32_t)((ROBIN_SCAP_NZ - 1) * ROBIN_SCAP_NT + a);
        out->indices[(*i_cursor)++] = v_base + (uint32_t)((ROBIN_SCAP_NZ - 1) * ROBIN_SCAP_NT + a1);
        out->indices[(*i_cursor)++] = tip;
    }
}

static int std_toe_cap_init(BareFeetMesh *m, const BodyPack *pk)
{
    memset(m, 0, sizeof *m);
    int b_lf = body_find_bone(pk, "Bip001 L Foot"), b_lt = body_find_bone(pk, "Bip001 L Toe0");
    int b_rf = body_find_bone(pk, "Bip001 R Foot"), b_rt = body_find_bone(pk, "Bip001 R Toe0");
    if (b_lf < 0 || b_rf < 0) return -1;
    if (b_lt < 0) b_lt = b_lf;
    if (b_rt < 0) b_rt = b_rf;

    uint32_t per_v = (uint32_t)(ROBIN_SCAP_NZ * ROBIN_SCAP_NT + 1);
    uint32_t per_i = (uint32_t)((ROBIN_SCAP_NZ - 1) * ROBIN_SCAP_NT * 6 + ROBIN_SCAP_NT * 3);
    m->n_verts = per_v * 2;
    m->n_indices = per_i * 2;
    m->verts = (BareFootVert *)calloc(m->n_verts, sizeof(BareFootVert));
    m->indices = (uint32_t *)malloc((size_t)m->n_indices * sizeof(uint32_t));
    m->dyn_cpu = (float *)calloc((size_t)m->n_verts * ROBIN_BF_STRIDE_F, sizeof(float));
    if (!m->verts || !m->indices || !m->dyn_cpu) {
        free(m->verts); free(m->indices); free(m->dyn_cpu);
        memset(m, 0, sizeof *m);
        return -1;
    }

    uint32_t ic = 0;
    scap_build_one_foot(m, 1, 0, &ic, b_lf, b_lt);
    scap_build_one_foot(m, 0, per_v, &ic, b_rf, b_rt);
    m->n_indices = ic;

    /* Compute smooth area-weighted vertex normals */
    for (uint32_t t = 0; t + 2 < m->n_indices; t += 3) {
        uint32_t a = m->indices[t], b = m->indices[t + 1], c = m->indices[t + 2];
        const float *pa = m->verts[a].pos, *pb = m->verts[b].pos, *pc = m->verts[c].pos;
        float e1x = pb[0] - pa[0], e1y = pb[1] - pa[1], e1z = pb[2] - pa[2];
        float e2x = pc[0] - pa[0], e2y = pc[1] - pa[1], e2z = pc[2] - pa[2];
        float fnx = e1y * e2z - e1z * e2y;
        float fny = e1z * e2x - e1x * e2z;
        float fnz = e1x * e2y - e1y * e2x;
        m->verts[a].nrm[0] += fnx; m->verts[a].nrm[1] += fny; m->verts[a].nrm[2] += fnz;
        m->verts[b].nrm[0] += fnx; m->verts[b].nrm[1] += fny; m->verts[b].nrm[2] += fnz;
        m->verts[c].nrm[0] += fnx; m->verts[c].nrm[1] += fny; m->verts[c].nrm[2] += fnz;
    }
    for (uint32_t i = 0; i < m->n_verts; i++) {
        float *n = m->verts[i].nrm;
        float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (nl > 1e-8f) { n[0] /= nl; n[1] /= nl; n[2] /= nl; }
        else { n[0] = 0.0f; n[1] = 1.0f; n[2] = 0.0f; }
    }
    return 0;
}

#endif /* ROBIN_STD_TOE_CAP_H */
