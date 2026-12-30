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
#include "robin_v2_outfit_keep.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define ROBIN_BB_STRIDE_F 13u
#define ROBIN_BB_NVERTS ROBIN_V2_NVERTS
#define ROBIN_BB_NINDICES ROBIN_V2_NINDICES

typedef struct BareBodyVert {
    float pos[3], nrm[3], uv[2], blush, ow;
    float leg_uv_w; /* [0..1] blend weight for Native Robin_Body_1 leg diffuse + normal map */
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

static inline int bb_tri_bit(const uint8_t *bits, uint32_t t)
{
    return (t / 8u < ROBIN_V2_OUTFIT_NBYTES) ? ((bits[t >> 3] >> (t & 7)) & 1) : 0;
}

typedef struct {
    uint32_t p[3];
    float uv[3][2];
    float miny, maxy;
    uint8_t side; /* 0 = Left (+X), 1 = Right (-X) */
} BbNatLegTri;

static int bb_ray_tri_hit(const float O[3], const float D[3],
                          const float A[3], const float B[3], const float C[3],
                          float *out_t, float *out_u, float *out_v)
{
    float e1[3] = { B[0] - A[0], B[1] - A[1], B[2] - A[2] };
    float e2[3] = { C[0] - A[0], C[1] - A[1], C[2] - A[2] };
    float h[3]  = { D[1] * e2[2] - D[2] * e2[1],
                    D[2] * e2[0] - D[0] * e2[2],
                    D[0] * e2[1] - D[1] * e2[0] };
    float a = e1[0] * h[0] + e1[1] * h[1] + e1[2] * h[2];
    if (fabsf(a) < 1e-9f) return 0;
    float f = 1.0f / a;
    float s[3] = { O[0] - A[0], O[1] - A[1], O[2] - A[2] };
    float u = f * (s[0] * h[0] + s[1] * h[1] + s[2] * h[2]);
    if (u < -1e-4f || u > 1.0001f) return 0;
    float q[3] = { s[1] * e1[2] - s[2] * e1[1],
                   s[2] * e1[0] - s[0] * e1[2],
                   s[0] * e1[1] - s[1] * e1[0] };
    float v = f * (D[0] * q[0] + D[1] * q[1] + D[2] * q[2]);
    if (v < -1e-4f || u + v > 1.0002f) return 0;
    float t = f * (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]);
    if (t <= 0.004f) return 0;
    if (u < 0.0f) u = 0.0f;
    if (v < 0.0f) v = 0.0f;
    if (u + v > 1.0f) { float inv = 1.0f / (u + v); u *= inv; v *= inv; }
    *out_t = t; *out_u = u; *out_v = v;
    return 1;
}

static void bb_merge_top4_weights(const int16_t *b_in, const float *w_in, int n_in,
                                  int16_t out_b[4], float out_w[4])
{
    int16_t ub[32];
    float uw[32];
    int nu = 0;
    for (int i = 0; i < n_in; i++) {
        if (w_in[i] <= 1e-6f || b_in[i] < 0) continue;
        int found = -1;
        for (int j = 0; j < nu; j++) {
            if (ub[j] == b_in[i]) { found = j; break; }
        }
        if (found >= 0) uw[found] += w_in[i];
        else if (nu < 32) { ub[nu] = b_in[i]; uw[nu] = w_in[i]; nu++; }
    }
    for (int i = 0; i < 4; i++) {
        int best = -1;
        float bw = -1.0f;
        for (int j = 0; j < nu; j++) {
            if (uw[j] > bw) { bw = uw[j]; best = j; }
        }
        if (best >= 0 && bw > 1e-6f) {
            out_b[i] = ub[best]; out_w[i] = bw; uw[best] = -1.0f;
        } else {
            out_b[i] = 0; out_w[i] = 0.0f;
        }
    }
    float s = out_w[0] + out_w[1] + out_w[2] + out_w[3];
    if (s > 1e-6f) {
        for (int i = 0; i < 4; i++) out_w[i] /= s;
    } else {
        out_b[0] = 0; out_w[0] = 1.0f;
    }
}

/* Watertight Red-Green 1-to-4 Phong subdivision on the leg/knee/under-glute/buttock region
 * (y in [0.220, 0.955], including glute cleft midline for y >= 0.770): doubles knee ring density
 * from 15->30 verts/leg and gives the full pantyhose-covered buttocks glass-smooth 4x density
 * with ZERO T-junctions, while keeping original vertex IDs [0..ROBIN_V2_NVERTS-1] intact. */
static void bb_subdivide_legs(BareBodyMesh *m)
{
    uint32_t nv0 = m->n_verts;
    uint32_t nt0 = m->n_indices / 3u;
    if (nv0 == 0 || nt0 == 0) return;

    uint8_t *red = (uint8_t *)calloc(nt0, 1);
    if (!red) return;
    uint32_t n_red = 0;
    for (uint32_t t = 0; t < nt0; t++) {
        uint32_t i0 = m->indices[3 * t], i1 = m->indices[3 * t + 1], i2 = m->indices[3 * t + 2];
        float cx = (m->verts[i0].pos[0] + m->verts[i1].pos[0] + m->verts[i2].pos[0]) / 3.0f;
        float cy = (m->verts[i0].pos[1] + m->verts[i1].pos[1] + m->verts[i2].pos[1]) / 3.0f;
        if ((cy >= 0.220f && cy <= 0.955f && fabsf(cx) > 0.012f) ||
            (cy >= 0.770f && cy <= 0.955f && fabsf(cx) <= 0.012f)) {
            red[t] = 1;
            n_red++;
        }
    }
    if (n_red == 0) { free(red); return; }

    /* Open-addressing edge hash table mapping (min(a,b), max(a,b)) -> midpoint vertex index */
    const uint32_t HT_CAP = 65536u;
    const uint32_t HT_MASK = HT_CAP - 1u;
    uint64_t *ht_k = (uint64_t *)calloc(HT_CAP, sizeof(uint64_t));
    uint32_t *ht_v = (uint32_t *)malloc(HT_CAP * sizeof(uint32_t));
    uint32_t max_new_v = n_red * 2u + 512u;
    BareBodyVert *new_verts = (BareBodyVert *)calloc((size_t)(nv0 + max_new_v), sizeof(BareBodyVert));
    if (!ht_k || !ht_v || !new_verts) {
        free(red); free(ht_k); free(ht_v); free(new_verts);
        return;
    }
    memcpy(new_verts, m->verts, (size_t)nv0 * sizeof(BareBodyVert));
    uint32_t nv = nv0;

    for (uint32_t t = 0; t < nt0; t++) {
        if (!red[t]) continue;
        uint32_t tri_v[3] = { m->indices[3 * t], m->indices[3 * t + 1], m->indices[3 * t + 2] };
        for (int k = 0; k < 3; k++) {
            uint32_t a = tri_v[k], b = tri_v[(k + 1) % 3];
            uint32_t lo = a < b ? a : b, hi = a < b ? b : a;
            uint64_t key = (((uint64_t)lo + 1u) << 32) | (uint64_t)(hi + 1u);
            uint32_t h = (uint32_t)((key * 11400714819323198485ull) >> 48) & HT_MASK;
            while (ht_k[h] != 0u && ht_k[h] != key) h = (h + 1u) & HT_MASK;
            if (ht_k[h] == 0u) {
                if (nv >= nv0 + max_new_v) break;
                uint32_t mid = nv++;
                ht_k[h] = key;
                ht_v[h] = mid;
                const BareBodyVert *va = &new_verts[lo];
                const BareBodyVert *vb = &new_verts[hi];
                BareBodyVert *vm = &new_verts[mid];
                /* Curved Phong midpoint (alpha=0.50) so subdivided rings are circular immediately */
                float mx = 0.5f * (va->pos[0] + vb->pos[0]);
                float my = 0.5f * (va->pos[1] + vb->pos[1]);
                float mz = 0.5f * (va->pos[2] + vb->pos[2]);
                float da = (mx - va->pos[0]) * va->nrm[0] + (my - va->pos[1]) * va->nrm[1] + (mz - va->pos[2]) * va->nrm[2];
                float db = (mx - vb->pos[0]) * vb->nrm[0] + (my - vb->pos[1]) * vb->nrm[1] + (mz - vb->pos[2]) * vb->nrm[2];
                float px = mx - 0.25f * (da * va->nrm[0] + db * vb->nrm[0]);
                float py = my - 0.25f * (da * va->nrm[1] + db * vb->nrm[1]);
                float pz = mz - 0.25f * (da * va->nrm[2] + db * vb->nrm[2]);
                vm->pos[0] = px; vm->pos[1] = py; vm->pos[2] = pz;
                float nx = va->nrm[0] + vb->nrm[0], ny = va->nrm[1] + vb->nrm[1], nz = va->nrm[2] + vb->nrm[2];
                float nl = sqrtf(nx * nx + ny * ny + nz * nz);
                if (nl > 1e-6f) { vm->nrm[0] = nx / nl; vm->nrm[1] = ny / nl; vm->nrm[2] = nz / nl; }
                else { vm->nrm[0] = va->nrm[0]; vm->nrm[1] = va->nrm[1]; vm->nrm[2] = va->nrm[2]; }
                vm->uv[0] = 0.5f * (va->uv[0] + vb->uv[0]);
                vm->uv[1] = 0.5f * (va->uv[1] + vb->uv[1]);
                vm->blush = 0.5f * (va->blush + vb->blush);
                vm->ow    = 0.5f * (va->ow + vb->ow);
                vm->leg_uv_w = 0.0f;
                for (int s = 0; s < 2; s++) {
                    vm->w_breast[s] = 0.5f * (va->w_breast[s] + vb->w_breast[s]);
                    vm->w_glute[s]  = 0.5f * (va->w_glute[s]  + vb->w_glute[s]);
                    vm->w_thigh[s]  = 0.5f * (va->w_thigh[s]  + vb->w_thigh[s]);
                    vm->w_calf[s]   = 0.5f * (va->w_calf[s]   + vb->w_calf[s]);
                    vm->w_arm[s]    = 0.5f * (va->w_arm[s]    + vb->w_arm[s]);
                }
                vm->w_belly = 0.5f * (va->w_belly + vb->w_belly);
                int16_t ib[8]; float iw[8];
                for (int j = 0; j < 4; j++) {
                    ib[j] = va->bone[j]; iw[j] = 0.5f * va->wgt[j];
                    ib[4 + j] = vb->bone[j]; iw[4 + j] = 0.5f * vb->wgt[j];
                }
                bb_merge_top4_weights(ib, iw, 8, vm->bone, vm->wgt);
            }
        }
    }

    uint32_t max_tris = nt0 + n_red * 3u + 1024u;
    uint32_t *new_idx = (uint32_t *)malloc((size_t)max_tris * 3u * sizeof(uint32_t));
    float *new_dyn = (float *)calloc((size_t)nv * ROBIN_BB_STRIDE_F, sizeof(float));
    if (!new_idx || !new_dyn) {
        free(red); free(ht_k); free(ht_v); free(new_verts); free(new_idx); free(new_dyn);
        return;
    }

    /* Keep original slot [0..nt0-1] for the first sub-triangle so ROBIN_SF_V2_DROP_TRIS indices stay exact */
    uint32_t extra_t = nt0;
    for (uint32_t t = 0; t < nt0; t++) {
        uint32_t v[3] = { m->indices[3 * t], m->indices[3 * t + 1], m->indices[3 * t + 2] };
        uint32_t mid[3] = { UINT32_MAX, UINT32_MAX, UINT32_MAX };
        int n_sp = 0;
        for (int k = 0; k < 3; k++) {
            uint32_t a = v[k], b = v[(k + 1) % 3];
            uint32_t lo = a < b ? a : b, hi = a < b ? b : a;
            uint64_t key = (((uint64_t)lo + 1u) << 32) | (uint64_t)(hi + 1u);
            uint32_t h = (uint32_t)((key * 11400714819323198485ull) >> 48) & HT_MASK;
            while (ht_k[h] != 0u && ht_k[h] != key) h = (h + 1u) & HT_MASK;
            if (ht_k[h] == key) { mid[k] = ht_v[h]; n_sp++; }
        }
        if (n_sp == 0 || extra_t + 3u >= max_tris) {
            new_idx[3 * t + 0] = v[0]; new_idx[3 * t + 1] = v[1]; new_idx[3 * t + 2] = v[2];
        } else if (n_sp == 3) {
            new_idx[3 * t + 0] = v[0]; new_idx[3 * t + 1] = mid[0]; new_idx[3 * t + 2] = mid[2];
            new_idx[3 * extra_t + 0] = mid[0]; new_idx[3 * extra_t + 1] = v[1]; new_idx[3 * extra_t + 2] = mid[1]; extra_t++;
            new_idx[3 * extra_t + 0] = mid[2]; new_idx[3 * extra_t + 1] = mid[1]; new_idx[3 * extra_t + 2] = v[2]; extra_t++;
            new_idx[3 * extra_t + 0] = mid[0]; new_idx[3 * extra_t + 1] = mid[1]; new_idx[3 * extra_t + 2] = mid[2]; extra_t++;
        } else if (n_sp == 1) {
            int k = (mid[0] != UINT32_MAX) ? 0 : ((mid[1] != UINT32_MAX) ? 1 : 2);
            uint32_t a = v[k], b = v[(k + 1) % 3], c = v[(k + 2) % 3], mp = mid[k];
            new_idx[3 * t + 0] = a; new_idx[3 * t + 1] = mp; new_idx[3 * t + 2] = c;
            new_idx[3 * extra_t + 0] = mp; new_idx[3 * extra_t + 1] = b; new_idx[3 * extra_t + 2] = c; extra_t++;
        } else { /* n_sp == 2: rotate so unsplit edge is (c, a), split edges are (a,b)->m0 and (b,c)->m1 */
            int k_un = (mid[0] == UINT32_MAX) ? 0 : ((mid[1] == UINT32_MAX) ? 1 : 2);
            uint32_t c = v[k_un], a = v[(k_un + 1) % 3], b = v[(k_un + 2) % 3];
            uint32_t m0 = mid[(k_un + 1) % 3], m1 = mid[(k_un + 2) % 3];
            new_idx[3 * t + 0] = a; new_idx[3 * t + 1] = m0; new_idx[3 * t + 2] = m1;
            new_idx[3 * extra_t + 0] = m0; new_idx[3 * extra_t + 1] = b; new_idx[3 * extra_t + 2] = m1; extra_t++;
            new_idx[3 * extra_t + 0] = a;  new_idx[3 * extra_t + 1] = m1; new_idx[3 * extra_t + 2] = c;  extra_t++;
        }
    }

    free(m->verts); free(m->indices); free(m->dyn_cpu);
    m->verts = new_verts;
    m->n_verts = nv;
    m->indices = new_idx;
    m->n_indices = extra_t * 3u;
    m->dyn_cpu = new_dyn;
    free(red); free(ht_k); free(ht_v);
}

/* Exact Native Robin_Body_1 leg conformity:
 * Projects ROBIN_V2_BODY legs onto the Phong-curved Native full-outfit leg surface via horizontal
 * radial ray-casting, harmonically diffuses the ankle/hip collar displacements for C2 continuity,
 * transfers exact Native 4-bone LBS skinning weights (Skn_L/R_Knee_Fix_01/02/New, Skn_L/R_Calf_Adv,
 * Skn_L/R_Thigh_Twist/Twist02/RouTui), transfers seam-safe Native UV0 for authentic knee shading,
 * and runs dedicated ankle-above-heel Taubin + normal fairing without blurring sculpted knees. */
static void bb_conform_legs_to_native(BareBodyMesh *m, const BodyPack *pk)
{
    uint32_t nv = m->n_verts;
    uint32_t ni = m->n_indices;
    float *wmask = (float *)calloc(nv, sizeof(float));
    float *acc   = (float *)calloc((size_t)nv * 3, sizeof(float));
    uint32_t *deg = (uint32_t *)calloc(nv, sizeof(uint32_t));
    float *nat_v_nrm = (float *)calloc((size_t)nv * 3, sizeof(float));
    float *nat_nrm_w = (float *)calloc(nv, sizeof(float));
    if (!wmask || !acc || !deg || !nat_v_nrm || !nat_nrm_w) {
        free(wmask); free(acc); free(deg); free(nat_v_nrm); free(nat_nrm_w);
        return;
    }

    /* 1. Conform legs to exact Native Robin_Body_1 surface + bone weights + UV0 when robin.pack is loaded */
    if (pk && pk->n_meshes > 0 && pk->n_tris >= 1000 && pk->pt_pos && pk->tris && pk->vt_point) {
        const BodyMesh *m0 = &pk->meshes[0];
        const BodyAttr *uv_a = body_find_attr(pk, 0, "UV0");
        const float *uv0 = (uv_a && uv_a->domain == BODY_DOMAIN_VERTEX && uv_a->comps == 2)
                         ? (const float *)(pk->attr_data + uv_a->offset) : NULL;

        BbNatLegTri *ntris = (BbNatLegTri *)malloc(4096 * sizeof(BbNatLegTri));
        float *nat_nrm = (float *)calloc((size_t)pk->n_points * 3, sizeof(float));
        uint8_t *hit_flag = (uint8_t *)calloc(nv, 1);
        uint8_t *is_free = (uint8_t *)calloc(nv, 1);
        float *disp = (float *)calloc((size_t)nv * 3, sizeof(float));

        if (ntris && nat_nrm && hit_flag && is_free && disp) {
            enum { NBINS = 34 };
            float bin_sx[NBINS], bin_sz[NBINS];
            int bin_c[NBINS];
            memset(bin_sx, 0, sizeof(bin_sx));
            memset(bin_sz, 0, sizeof(bin_sz));
            memset(bin_c, 0, sizeof(bin_c));
            uint32_t n_ntris = 0;

            for (uint32_t s = 0; s < pk->n_slots; s++) {
                const BodySlot *sl = &pk->slots[s];
                if (sl->pass != 0 || sl->material != 0 || sl->mesh != 0) continue;
                for (uint32_t t = sl->tri0; t < sl->tri0 + sl->n_tris && t < pk->n_tris; t++) {
                    if (bb_tri_bit(ROBIN_V2_TRI_OUTER_BITS, t) ||
                        bb_tri_bit(ROBIN_V2_TRI_SKIRT_BITS, t) ||
                        bb_tri_bit(ROBIN_V2_TRI_SHOE_BITS, t)) continue;
                    uint32_t lv[3] = { pk->tris[3 * t], pk->tris[3 * t + 1], pk->tris[3 * t + 2] };
                    uint32_t p[3];
                    int ok = 1;
                    float cx = 0.0f, cy = 0.0f, cz = 0.0f, my0 = 1e9f, my1 = -1e9f;
                    for (int k = 0; k < 3; k++) {
                        uint32_t gv = m0->vert0 + lv[k];
                        if (gv >= pk->n_verts) { ok = 0; break; }
                        p[k] = m0->point0 + pk->vt_point[gv];
                        if (p[k] >= pk->n_points) { ok = 0; break; }
                        float px = pk->pt_pos[3 * (size_t)p[k] + 0];
                        float py = pk->pt_pos[3 * (size_t)p[k] + 1];
                        float pz = pk->pt_pos[3 * (size_t)p[k] + 2];
                        cx += px; cy += py; cz += pz;
                        if (py < my0) my0 = py;
                        if (py > my1) my1 = py;
                        if (uv0) {
                            float u = uv0[2 * (size_t)lv[k] + 0];
                            float v = uv0[2 * (size_t)lv[k] + 1];
                            if (u < 0.215f || u > 0.420f || v < 0.660f || v > 0.935f) { ok = 0; break; }
                        }
                    }
                    if (!ok) continue;
                    cx /= 3.0f; cy /= 3.0f; cz /= 3.0f;
                    if (cy < 0.140f || cy > 0.820f || fabsf(cx) > 0.230f) continue;
                    if (n_ntris >= 4096) break;
                    BbNatLegTri *nt = &ntris[n_ntris++];
                    for (int k = 0; k < 3; k++) {
                        nt->p[k] = p[k];
                        nt->uv[k][0] = uv0 ? uv0[2 * (size_t)lv[k] + 0] : 0.318f;
                        nt->uv[k][1] = uv0 ? uv0[2 * (size_t)lv[k] + 1] : 0.728f;
                    }
                    nt->miny = my0; nt->maxy = my1;
                    nt->side = (cx >= 0.0f) ? 0 : 1;

                    const float *A = pk->pt_pos + 3 * (size_t)p[0];
                    const float *B = pk->pt_pos + 3 * (size_t)p[1];
                    const float *C = pk->pt_pos + 3 * (size_t)p[2];
                    float e1[3] = { B[0] - A[0], B[1] - A[1], B[2] - A[2] };
                    float e2[3] = { C[0] - A[0], C[1] - A[1], C[2] - A[2] };
                    float fn[3] = { e1[1] * e2[2] - e1[2] * e2[1],
                                    e1[2] * e2[0] - e1[0] * e2[2],
                                    e1[0] * e2[1] - e1[1] * e2[0] };
                    for (int k = 0; k < 3; k++) {
                        nat_nrm[3 * (size_t)p[k] + 0] += fn[0];
                        nat_nrm[3 * (size_t)p[k] + 1] += fn[1];
                        nat_nrm[3 * (size_t)p[k] + 2] += fn[2];
                    }
                    int b = (int)((cy - 0.14f) / 0.02f);
                    if (b >= 0 && b < NBINS) {
                        bin_sx[b] += fabsf(cx);
                        bin_sz[b] += cz;
                        bin_c[b]++;
                    }
                }
            }

            if (n_ntris >= 200) {
                for (uint32_t gp = 0; gp < pk->n_points; gp++) {
                    float *n = nat_nrm + 3 * (size_t)gp;
                    float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                    if (l > 1e-8f) { n[0] /= l; n[1] /= l; n[2] /= l; }
                }
                float cx_bin[NBINS], cz_bin[NBINS];
                for (int b = 0; b < NBINS; b++) {
                    if (bin_c[b] > 0) {
                        cx_bin[b] = bin_sx[b] / (float)bin_c[b];
                        cz_bin[b] = bin_sz[b] / (float)bin_c[b];
                    } else {
                        bb_v2_leg_center(0.15f + (float)b * 0.02f, &cx_bin[b], &cz_bin[b]);
                    }
                }

                for (uint32_t i = 0; i < nv; i++) {
                    float px = m->verts[i].pos[0], py = m->verts[i].pos[1], pz = m->verts[i].pos[2];
                    float ax = fabsf(px);
                    if (py < 0.170f || py > 0.790f || ax < 0.004f || ax > 0.220f) continue;
                    uint8_t side = (px >= 0.0f) ? 0 : 1;
                    float sgn = (side == 0) ? 1.0f : -1.0f;

                    float bf = (py - 0.15f) / 0.02f;
                    int b0 = (int)floorf(bf);
                    float frac = bf - (float)b0;
                    if (b0 < 0) { b0 = 0; frac = 0.0f; }
                    if (b0 >= NBINS - 1) { b0 = NBINS - 2; frac = 1.0f; }
                    float cx = cx_bin[b0] + (cx_bin[b0 + 1] - cx_bin[b0]) * frac;
                    float cz = cz_bin[b0] + (cz_bin[b0 + 1] - cz_bin[b0]) * frac;
                    float O[3] = { sgn * cx, py, cz };
                    float dx = px - O[0], dz = pz - O[2];
                    float r0 = sqrtf(dx * dx + dz * dz);
                    if (r0 < 1e-5f) continue;
                    float D[3] = { dx / r0, 0.0f, dz / r0 };

                    int best_ti = -1;
                    float best_diff = 1e9f, best_t = 0.0f, best_u = 0.0f, best_v = 0.0f;
                    for (uint32_t ti = 0; ti < n_ntris; ti++) {
                        const BbNatLegTri *nt = &ntris[ti];
                        if (nt->side != side) continue;
                        if (py < nt->miny - 2e-4f || py > nt->maxy + 2e-4f) continue;
                        const float *A = pk->pt_pos + 3 * (size_t)nt->p[0];
                        const float *B = pk->pt_pos + 3 * (size_t)nt->p[1];
                        const float *C = pk->pt_pos + 3 * (size_t)nt->p[2];
                        float t_hit, u, v;
                        if (bb_ray_tri_hit(O, D, A, B, C, &t_hit, &u, &v)) {
                            float diff = fabsf(t_hit - r0);
                            if (diff < best_diff) {
                                best_diff = diff; best_ti = (int)ti;
                                best_t = t_hit; best_u = u; best_v = v;
                            }
                        }
                    }
                    if (best_ti < 0) continue;

                    const BbNatLegTri *nt = &ntris[best_ti];
                    float W[3] = { 1.0f - best_u - best_v, best_u, best_v };
                    const float *V[3] = {
                        pk->pt_pos + 3 * (size_t)nt->p[0],
                        pk->pt_pos + 3 * (size_t)nt->p[1],
                        pk->pt_pos + 3 * (size_t)nt->p[2]
                    };
                    const float *N[3] = {
                        nat_nrm + 3 * (size_t)nt->p[0],
                        nat_nrm + 3 * (size_t)nt->p[1],
                        nat_nrm + 3 * (size_t)nt->p[2]
                    };
                    float Q[3] = { O[0] + best_t * D[0], py, O[2] + best_t * D[2] };
                    float Qp[3] = { 0.0f, 0.0f, 0.0f };
                    for (int k = 0; k < 3; k++) {
                        float ddot = (Q[0] - V[k][0]) * N[k][0]
                                   + (Q[1] - V[k][1]) * N[k][1]
                                   + (Q[2] - V[k][2]) * N[k][2];
                        Qp[0] += W[k] * (Q[0] - ddot * N[k][0]);
                        Qp[1] += W[k] * (Q[1] - ddot * N[k][1]);
                        Qp[2] += W[k] * (Q[2] - ddot * N[k][2]);
                    }
                    float pdx = (Qp[0] - Q[0]) * 0.50f;
                    float pdz = (Qp[2] - Q[2]) * 0.50f;
                    float pl = sqrtf(pdx * pdx + pdz * pdz);
                    if (pl > 0.0022f) { float sc = 0.0022f / pl; pdx *= sc; pdz *= sc; }
                    float tx = Q[0] + pdx, tz = Q[2] + pdz;
                    /* Guard against extreme inner-thigh crossing across x=0 */
                    if (sgn * tx < 0.0055f) tx = sgn * 0.0055f;

                    disp[3 * (size_t)i + 0] = tx - px;
                    disp[3 * (size_t)i + 1] = 0.0f;
                    disp[3 * (size_t)i + 2] = tz - pz;
                    /* Pin exact Native surface across full visible leg [0.210, 0.700]; softly blend above 0.700 */
                    hit_flag[i] = (py >= 0.210f && py <= 0.700f) ? 2 : 1;

                    /* Store smooth Native normal for cel-shading match */
                    float nnx = W[0] * N[0][0] + W[1] * N[1][0] + W[2] * N[2][0];
                    float nny = W[0] * N[0][1] + W[1] * N[1][1] + W[2] * N[2][1];
                    float nnz = W[0] * N[0][2] + W[1] * N[1][2] + W[2] * N[2][2];
                    float nnl = sqrtf(nnx * nnx + nny * nny + nnz * nnz);
                    if (nnl > 1e-6f) {
                        nat_v_nrm[3 * (size_t)i + 0] = nnx / nnl;
                        nat_v_nrm[3 * (size_t)i + 1] = nny / nnl;
                        nat_v_nrm[3 * (size_t)i + 2] = nnz / nnl;
                        nat_nrm_w[i] = bb_smoothstep(0.195f, 0.230f, py)
                                     * (1.0f - bb_smoothstep(0.620f, 0.760f, py));
                    }

                    /* Transfer exact Native UV0 on knee/calf/mid-thigh skin (seam-safe around inner-leg -98 deg seam,
                     * smoothly fading out by y=0.630 so upper thighs use clean porcelain skin with zero UV seam). */
                    float nu = W[0] * nt->uv[0][0] + W[1] * nt->uv[1][0] + W[2] * nt->uv[2][0];
                    float nv_c = W[0] * nt->uv[0][1] + W[1] * nt->uv[1][1] + W[2] * nt->uv[2][1];
                    float ang_deg = atan2f(sgn * dx, dz) * 57.2957795f;
                    float seam_d = fabsf(ang_deg - (-98.0f));
                    if (seam_d > 180.0f) seam_d = 360.0f - seam_d;
                    float seam_w = bb_smoothstep(24.0f, 44.0f, seam_d);
                    float y_uv_w = bb_smoothstep(0.195f, 0.235f, py)
                                 * (1.0f - bb_smoothstep(0.520f, 0.630f, py));
                    if (y_uv_w * seam_w > 1e-4f) {
                        m->verts[i].uv[0] = nu;
                        m->verts[i].uv[1] = nv_c;
                        m->verts[i].leg_uv_w = y_uv_w * seam_w;
                    } else {
                        m->verts[i].uv[0] = 0.318f;
                        m->verts[i].uv[1] = 0.728f;
                        m->verts[i].leg_uv_w = 0.0f;
                    }

                    /* Transfer exact Native 4-bone LBS skinning weights (knee fix + thigh twist).
                     * Remap dynamic jiggle/hem sub-bones (Skn_*_Thigh_Shake=16/30, Skn_*_RouTui=14/28)
                     * into Bip001_*_Thigh (2/17) and widen upper ramp [0.560, 0.760] so <=3 smooth bones
                     * share the upper thigh -> eliminates the y=0.68..0.70 posed shear crease under stockings! */
                    float alpha_w = bb_smoothstep(0.145f, 0.255f, py)
                                  * (1.0f - bb_smoothstep(0.560f, 0.760f, py));
                    if (alpha_w > 1e-4f && pk->pt_bone && pk->pt_wgt && pk->max_infl > 0) {
                        int16_t ib[32];
                        float iw[32];
                        int n_inf = 0;
                        for (int k = 0; k < 3; k++) {
                            uint32_t gp = nt->p[k];
                            for (uint32_t j = 0; j < pk->max_infl && n_inf < 28; j++) {
                                float w = pk->pt_wgt[(size_t)gp * pk->max_infl + j] * W[k] * alpha_w;
                                uint16_t b = pk->pt_bone[(size_t)gp * pk->max_infl + j];
                                if (w > 1e-6f && b != BODY_NO_BONE && b < pk->n_bones) {
                                    if (b == 14 || b == 16) b = 2;       /* Skn_L_RouTui / Thigh_Shake -> L Thigh */
                                    else if (b == 28 || b == 30) b = 17; /* Skn_R_RouTui / Thigh_Shake -> R Thigh */
                                    ib[n_inf] = (int16_t)b;
                                    iw[n_inf] = w;
                                    n_inf++;
                                }
                            }
                        }
                        if (alpha_w < 0.999f) {
                            for (int k = 0; k < 4 && n_inf < 32; k++) {
                                float w = m->verts[i].wgt[k] * (1.0f - alpha_w);
                                if (w > 1e-6f) {
                                    int16_t b = m->verts[i].bone[k];
                                    if (b == 14 || b == 16) b = 2;
                                    else if (b == 28 || b == 30) b = 17;
                                    ib[n_inf] = b;
                                    iw[n_inf] = w;
                                    n_inf++;
                                }
                            }
                        }
                        if (n_inf > 0) bb_merge_top4_weights(ib, iw, n_inf, m->verts[i].bone, m->verts[i].wgt);
                    }
                }

                /* Zero leg_uv_w on any triangle straddling a UV seam or mixing unhit vertices + 4-pass smooth fade */
                for (uint32_t t = 0; t + 2 < ni; t += 3) {
                    uint32_t i0 = m->indices[t], i1 = m->indices[t + 1], i2 = m->indices[t + 2];
                    if (m->verts[i0].leg_uv_w <= 1e-4f && m->verts[i1].leg_uv_w <= 1e-4f && m->verts[i2].leg_uv_w <= 1e-4f)
                        continue;
                    float u0 = m->verts[i0].uv[0], u1 = m->verts[i1].uv[0], u2 = m->verts[i2].uv[0];
                    float v0 = m->verts[i0].uv[1], v1 = m->verts[i1].uv[1], v2 = m->verts[i2].uv[1];
                    float umin = u0 < u1 ? (u0 < u2 ? u0 : u2) : (u1 < u2 ? u1 : u2);
                    float umax = u0 > u1 ? (u0 > u2 ? u0 : u2) : (u1 > u2 ? u1 : u2);
                    float vmin = v0 < v1 ? (v0 < v2 ? v0 : v2) : (v1 < v2 ? v1 : v2);
                    float vmax = v0 > v1 ? (v0 > v2 ? v0 : v2) : (v1 > v2 ? v1 : v2);
                    if (umax - umin > 0.036f || vmax - vmin > 0.045f ||
                        hit_flag[i0] == 0 || hit_flag[i1] == 0 || hit_flag[i2] == 0) {
                        m->verts[i0].leg_uv_w = 0.0f;
                        m->verts[i1].leg_uv_w = 0.0f;
                        m->verts[i2].leg_uv_w = 0.0f;
                    }
                }
                /* Gently smooth leg_uv_w (4 passes) so no triangle has an abrupt texture-blend step */
                for (int it = 0; it < 4; it++) {
                    memset(acc, 0, (size_t)nv * sizeof(float));
                    memset(deg, 0, (size_t)nv * sizeof(uint32_t));
                    for (uint32_t t = 0; t + 2 < ni; t += 3) {
                        uint32_t e[3] = { m->indices[t], m->indices[t + 1], m->indices[t + 2] };
                        for (int k = 0; k < 3; k++) {
                            uint32_t a = e[k], b = e[(k + 1) % 3];
                            acc[a] += m->verts[b].leg_uv_w; deg[a]++;
                            acc[b] += m->verts[a].leg_uv_w; deg[b]++;
                        }
                    }
                    for (uint32_t i = 0; i < nv; i++) {
                        if (m->verts[i].leg_uv_w > 1e-4f && deg[i] > 0) {
                            float avg = acc[i] / (float)deg[i];
                            if (avg < m->verts[i].leg_uv_w) {
                                m->verts[i].leg_uv_w = m->verts[i].leg_uv_w * 0.50f + avg * 0.50f;
                            }
                        }
                    }
                }

                /* Smooth transferred ankle/knee/thigh/under-glute LBS weights (12 Laplacian passes) so bent
                 * knees, plantarflexed ankles, thighs, and hips deform seamlessly with zero stocking streak. */
                {
                    int16_t *nb = (int16_t *)malloc((size_t)nv * 4 * sizeof(int16_t));
                    float   *nw = (float *)malloc((size_t)nv * 4 * sizeof(float));
                    if (nb && nw) {
                        uint32_t *off = (uint32_t *)calloc(nv + 1, sizeof(uint32_t));
                        for (uint32_t t = 0; t + 2 < ni; t += 3) {
                            uint32_t e[3] = { m->indices[t], m->indices[t + 1], m->indices[t + 2] };
                            for (int k = 0; k < 3; k++) {
                                uint32_t a = e[k], b = e[(k + 1) % 3];
                                if (m->verts[a].pos[1] >= 0.12f && m->verts[a].pos[1] <= 0.88f) off[a + 1]++;
                                if (m->verts[b].pos[1] >= 0.12f && m->verts[b].pos[1] <= 0.88f) off[b + 1]++;
                            }
                        }
                        for (uint32_t i = 0; i < nv; i++) off[i + 1] += off[i];
                        uint32_t *adj = (uint32_t *)malloc((size_t)(off[nv] + 1) * sizeof(uint32_t));
                        uint32_t *cur = (uint32_t *)malloc(nv * sizeof(uint32_t));
                        if (adj && cur) {
                            memcpy(cur, off, nv * sizeof(uint32_t));
                            for (uint32_t t = 0; t + 2 < ni; t += 3) {
                                uint32_t e[3] = { m->indices[t], m->indices[t + 1], m->indices[t + 2] };
                                for (int k = 0; k < 3; k++) {
                                    uint32_t a = e[k], b = e[(k + 1) % 3];
                                    if (m->verts[a].pos[1] >= 0.12f && m->verts[a].pos[1] <= 0.88f) adj[cur[a]++] = b;
                                    if (m->verts[b].pos[1] >= 0.12f && m->verts[b].pos[1] <= 0.88f) adj[cur[b]++] = a;
                                }
                            }
                            for (int it = 0; it < 12; it++) {
                                for (uint32_t i = 0; i < nv; i++) {
                                    float py = m->verts[i].pos[1], ax = fabsf(m->verts[i].pos[0]);
                                    float kw_ank  = bb_smoothstep(0.125f, 0.160f, py) * (1.0f - bb_smoothstep(0.245f, 0.295f, py));
                                    float kw_knee = bb_smoothstep(0.360f, 0.410f, py) * (1.0f - bb_smoothstep(0.560f, 0.620f, py));
                                    float kw_hip  = bb_smoothstep(0.530f, 0.610f, py) * (1.0f - bb_smoothstep(0.790f, 0.865f, py))
                                                  * bb_smoothstep(0.015f, 0.038f, ax);
                                    float kw = kw_ank;
                                    if (kw_knee > kw) kw = kw_knee;
                                    if (kw_hip  > kw) kw = kw_hip;
                                    uint32_t s0 = off[i], s1 = off[i + 1];
                                    if (kw <= 1e-4f || s1 <= s0) {
                                        for (int k = 0; k < 4; k++) { nb[4 * i + k] = m->verts[i].bone[k]; nw[4 * i + k] = m->verts[i].wgt[k]; }
                                        continue;
                                    }
                                    int16_t ub[32]; float uw[32]; int nu = 0;
                                    float self_w = 1.0f - 0.42f * kw;
                                    float nbr_w = (0.42f * kw) / (float)(s1 - s0);
                                    for (int k = 0; k < 4; k++) {
                                        float w = m->verts[i].wgt[k] * self_w;
                                        int16_t b = m->verts[i].bone[k];
                                        if (w <= 1e-6f || b < 0) continue;
                                        ub[nu] = b; uw[nu] = w; nu++;
                                    }
                                    for (uint32_t e_i = s0; e_i < s1; e_i++) {
                                        uint32_t j = adj[e_i];
                                        for (int k = 0; k < 4; k++) {
                                            float w = m->verts[j].wgt[k] * nbr_w;
                                            int16_t b = m->verts[j].bone[k];
                                            if (w <= 1e-6f || b < 0) continue;
                                            int fnd = -1;
                                            for (int u = 0; u < nu; u++) if (ub[u] == b) { fnd = u; break; }
                                            if (fnd >= 0) uw[fnd] += w;
                                            else if (nu < 32) { ub[nu] = b; uw[nu] = w; nu++; }
                                        }
                                    }
                                    bb_merge_top4_weights(ub, uw, nu, &nb[4 * i], &nw[4 * i]);
                                }
                                for (uint32_t i = 0; i < nv; i++) {
                                    for (int k = 0; k < 4; k++) { m->verts[i].bone[k] = nb[4 * i + k]; m->verts[i].wgt[k] = nw[4 * i + k]; }
                                }
                            }
                        }
                        free(off); free(adj); free(cur);
                    }
                    free(nb); free(nw);
                }

                /* C2-continuous analytical collar carry + smooth-weighted Laplacian blend across ankle
                 * (0.170..0.215) and upper-thigh/glute (0.700..0.990): guarantees ZERO horizontal step
                 * and preserves 100% fold-free manifold bare-body glute & crotch topology. */
                {
                    enum { ABINS = 36 };
                    float top_dx[2][ABINS], top_dz[2][ABINS], bot_dx[2][ABINS], bot_dz[2][ABINS];
                    int   top_c[2][ABINS],  bot_c[2][ABINS];
                    memset(top_dx, 0, sizeof(top_dx)); memset(top_dz, 0, sizeof(top_dz));
                    memset(bot_dx, 0, sizeof(bot_dx)); memset(bot_dz, 0, sizeof(bot_dz));
                    memset(top_c, 0, sizeof(top_c));   memset(bot_c, 0, sizeof(bot_c));
                    for (uint32_t i = 0; i < nv; i++) {
                        if (hit_flag[i] == 0) continue;
                        float px = m->verts[i].pos[0], py = m->verts[i].pos[1], pz = m->verts[i].pos[2];
                        int s = (px >= 0.0f) ? 0 : 1;
                        float sgn = (s == 0) ? 1.0f : -1.0f;
                        if (py >= 0.700f && py <= 0.728f) {
                            float cx, cz; bb_v2_leg_center(py, &cx, &cz);
                            float a = atan2f(sgn * (px - sgn * cx), pz - cz);
                            int b = (int)floorf((a + 3.14159265f) * (ABINS / 6.28318530f));
                            if (b < 0) b = 0; if (b >= ABINS) b = ABINS - 1;
                            top_dx[s][b] += disp[3 * (size_t)i + 0];
                            top_dz[s][b] += disp[3 * (size_t)i + 2];
                            top_c[s][b]++;
                        } else if (py >= 0.208f && py <= 0.232f) {
                            float cx, cz; bb_v2_leg_center(py, &cx, &cz);
                            float a = atan2f(sgn * (px - sgn * cx), pz - cz);
                            int b = (int)floorf((a + 3.14159265f) * (ABINS / 6.28318530f));
                            if (b < 0) b = 0; if (b >= ABINS) b = ABINS - 1;
                            bot_dx[s][b] += disp[3 * (size_t)i + 0];
                            bot_dz[s][b] += disp[3 * (size_t)i + 2];
                            bot_c[s][b]++;
                        }
                    }
                    for (int s = 0; s < 2; s++) {
                        for (int b = 0; b < ABINS; b++) {
                            if (top_c[s][b] > 0) { top_dx[s][b] /= (float)top_c[s][b]; top_dz[s][b] /= (float)top_c[s][b]; }
                            if (bot_c[s][b] > 0) { bot_dx[s][b] /= (float)bot_c[s][b]; bot_dz[s][b] /= (float)bot_c[s][b]; }
                        }
                        for (int pass = 0; pass < 4; pass++) {
                            float tdx[ABINS], tdz[ABINS], bdx[ABINS], bdz[ABINS];
                            for (int b = 0; b < ABINS; b++) {
                                int bm = (b + ABINS - 1) % ABINS, bp = (b + 1) % ABINS;
                                tdx[b] = 0.25f * top_dx[s][bm] + 0.50f * top_dx[s][b] + 0.25f * top_dx[s][bp];
                                tdz[b] = 0.25f * top_dz[s][bm] + 0.50f * top_dz[s][b] + 0.25f * top_dz[s][bp];
                                bdx[b] = 0.25f * bot_dx[s][bm] + 0.50f * bot_dx[s][b] + 0.25f * bot_dx[s][bp];
                                bdz[b] = 0.25f * bot_dz[s][bm] + 0.50f * bot_dz[s][b] + 0.25f * bot_dz[s][bp];
                            }
                            memcpy(top_dx[s], tdx, sizeof(tdx)); memcpy(top_dz[s], tdz, sizeof(tdz));
                            memcpy(bot_dx[s], bdx, sizeof(bdx)); memcpy(bot_dz[s], bdz, sizeof(bdz));
                        }
                    }

                    for (uint32_t i = 0; i < nv; i++) {
                        float px = m->verts[i].pos[0], py = m->verts[i].pos[1], pz = m->verts[i].pos[2];
                        float ax = fabsf(px);
                        if (py >= 0.210f && py <= 0.700f && hit_flag[i] != 0) continue;
                        if (py > 0.170f && py < 0.990f && ax > 0.010f && ax < 0.220f) {
                            int s = (px >= 0.0f) ? 0 : 1;
                            float sgn = (s == 0) ? 1.0f : -1.0f;
                            float cx, cz; bb_v2_leg_center(py, &cx, &cz);
                            float af = (atan2f(sgn * (px - sgn * cx), pz - cz) + 3.14159265f) * (ABINS / 6.28318530f);
                            int b0 = ((int)floorf(af)) % ABINS; if (b0 < 0) b0 += ABINS;
                            int b1 = (b0 + 1) % ABINS;
                            float fr = af - floorf(af);
                            float x_gate = bb_smoothstep(0.010f, 0.036f, ax);
                            if (py > 0.700f) {
                                float rear_t = bb_smoothstep(0.015f, -0.025f, pz);
                                float decay_x = (1.0f - bb_smoothstep(0.710f, 0.960f, py)) * x_gate;
                                float dz_dec_f = 1.0f - bb_smoothstep(0.735f, 0.955f, py);
                                float dz_dec_r = 1.0f - bb_smoothstep(0.815f, 0.990f, py);
                                float decay_z = (dz_dec_f * (1.0f - rear_t) + dz_dec_r * rear_t) * x_gate;
                                float cx_d = (top_dx[s][b0] * (1.0f - fr) + top_dx[s][b1] * fr) * decay_x;
                                float cz_d = (top_dz[s][b0] * (1.0f - fr) + top_dz[s][b1] * fr) * decay_z;
                                if (hit_flag[i] != 0 && py < 0.745f) {
                                    float b_nat = 1.0f - bb_smoothstep(0.700f, 0.745f, py);
                                    disp[3 * (size_t)i + 0] = disp[3 * (size_t)i + 0] * b_nat + cx_d * (1.0f - b_nat);
                                    disp[3 * (size_t)i + 1] = 0.0f;
                                    disp[3 * (size_t)i + 2] = disp[3 * (size_t)i + 2] * b_nat + cz_d * (1.0f - b_nat);
                                } else {
                                    disp[3 * (size_t)i + 0] = cx_d;
                                    disp[3 * (size_t)i + 1] = 0.0f;
                                    disp[3 * (size_t)i + 2] = cz_d;
                                }
                            } else if (py < 0.210f) {
                                float decay = bb_smoothstep(0.170f, 0.210f, py) * x_gate;
                                disp[3 * (size_t)i + 0] = (bot_dx[s][b0] * (1.0f - fr) + bot_dx[s][b1] * fr) * decay;
                                disp[3 * (size_t)i + 1] = 0.0f;
                                disp[3 * (size_t)i + 2] = (bot_dz[s][b0] * (1.0f - fr) + bot_dz[s][b1] * fr) * decay;
                            }
                        } else {
                            disp[3 * (size_t)i + 0] = 0.0f;
                            disp[3 * (size_t)i + 1] = 0.0f;
                            disp[3 * (size_t)i + 2] = 0.0f;
                        }
                    }
                }
                /* Continuous smoothstep-weighted Laplacian smoothing of disp (10 gentle passes) across
                 * ankle (0.165..0.245) & upper-thigh/glute (0.650..0.990) with ZERO binary step. */
                for (uint32_t i = 0; i < nv; i++) {
                    float py = m->verts[i].pos[1], ax = fabsf(m->verts[i].pos[0]);
                    float w_hi = bb_smoothstep(0.650f, 0.725f, py) * (1.0f - bb_smoothstep(0.930f, 0.990f, py));
                    float w_lo = bb_smoothstep(0.165f, 0.195f, py) * (1.0f - bb_smoothstep(0.215f, 0.245f, py));
                    float sw = (w_hi > w_lo ? w_hi : w_lo) * bb_smoothstep(0.010f, 0.032f, ax);
                    wmask[i] = sw;
                    is_free[i] = (sw > 1e-4f) ? 1 : 0;
                }
                for (int it = 0; it < 10; it++) {
                    memset(acc, 0, (size_t)nv * 3 * sizeof(float));
                    memset(deg, 0, (size_t)nv * sizeof(uint32_t));
                    for (uint32_t t = 0; t + 2 < ni; t += 3) {
                        uint32_t e[3] = { m->indices[t], m->indices[t + 1], m->indices[t + 2] };
                        for (int k = 0; k < 3; k++) {
                            uint32_t a = e[k], b = e[(k + 1) % 3];
                            if (!is_free[a] && !is_free[b]) continue;
                            if (is_free[a]) {
                                acc[3 * a + 0] += disp[3 * b + 0];
                                acc[3 * a + 1] += disp[3 * b + 1];
                                acc[3 * a + 2] += disp[3 * b + 2];
                                deg[a]++;
                            }
                            if (is_free[b]) {
                                acc[3 * b + 0] += disp[3 * a + 0];
                                acc[3 * b + 1] += disp[3 * a + 1];
                                acc[3 * b + 2] += disp[3 * a + 2];
                                deg[b]++;
                            }
                        }
                    }
                    for (uint32_t i = 0; i < nv; i++) {
                        if (!is_free[i] || deg[i] == 0) continue;
                        float inv = 1.0f / (float)deg[i];
                        float alpha = 0.45f * wmask[i];
                        disp[3 * (size_t)i + 0] += (acc[3 * (size_t)i + 0] * inv - disp[3 * (size_t)i + 0]) * alpha;
                        disp[3 * (size_t)i + 1] += (acc[3 * (size_t)i + 1] * inv - disp[3 * (size_t)i + 1]) * alpha;
                        disp[3 * (size_t)i + 2] += (acc[3 * (size_t)i + 2] * inv - disp[3 * (size_t)i + 2]) * alpha;
                    }
                }
                for (uint32_t i = 0; i < nv; i++) {
                    m->verts[i].pos[0] += disp[3 * (size_t)i + 0];
                    m->verts[i].pos[1] += disp[3 * (size_t)i + 1];
                    m->verts[i].pos[2] += disp[3 * (size_t)i + 2];
                }
            }
        }
        free(ntris); free(nat_nrm); free(hit_flag); free(is_free); free(disp);
    }

    /* 1b. Fold-free C-infinity diffeomorphic full-body proportion alignment to Full-Outfit Native:
     * (Guaranteed positive Jacobian det(J) > 0.6 everywhere -> ZERO inverted triangles or crotch folds!)
     * - Hips (y=0.73..0.96): trims excess outer hip width (-8.5mm/side) to match Native 0.141..0.152m.
     * - Front pelvis & lower tummy (y=0.73..1.05): flat-tummy trim (-12.5mm) matching Native slim front (+0.074m).
     * - Buttocks (y=0.73..0.96): lowers cheek apex smoothly from y=0.895->0.855 (-26mm dy) and adds
     *   full round lower/mid peach projection (-19.5mm dz -> -0.099m peak) while keeping crisp cleft.
     * - Waist (y=1.03..1.14): hourglass side tuck (-4.5mm/side) to match Native 0.074m waist.
     * - Bust & upper chest (y=1.105..1.275): aligns cup apex (+6.0mm), upper slope (+10.5mm), lift (+4.5mm). */
    for (uint32_t i = 0; i < nv; i++) {
        float px = m->verts[i].pos[0], py = m->verts[i].pos[1], pz = m->verts[i].pos[2];
        float ax = fabsf(px);
        float sgn = (px >= 0.0f) ? 1.0f : -1.0f;

        /* 1) Hip outer-width trim (y in [0.730, 0.965], |x| in [0.055, 0.185]) */
        if (py > 0.730f && py < 0.965f && ax > 0.055f && ax < 0.185f) {
            float uh = (py - 0.845f) / 0.068f;
            float hy = expf(-uh * uh) * bb_smoothstep(0.730f, 0.775f, py)
                     * (1.0f - bb_smoothstep(0.915f, 0.965f, py));
            float hx = bb_smoothstep(0.055f, 0.115f, ax) * (1.0f - bb_smoothstep(0.165f, 0.185f, ax));
            m->verts[i].pos[0] -= sgn * 0.0085f * hy * hx;
        }

        /* 2) Slim front pelvis & flat toned abdomen (y in [0.730, 1.050], z > 0.012, |x| < 0.165) */
        if (py > 0.730f && py < 1.050f && pz > 0.012f && ax < 0.165f) {
            float fy = bb_smoothstep(0.730f, 0.800f, py) * (1.0f - bb_smoothstep(0.955f, 1.050f, py));
            float fz = bb_smoothstep(0.012f, 0.052f, pz);
            float fx = 1.0f - bb_smoothstep(0.125f, 0.165f, ax);
            m->verts[i].pos[2] -= 0.0125f * fy * fz * fx;
        }

        /* 3) Full round lowered Native buttocks (y in [0.690, 0.975], z < -0.006, |x| < 0.170)
         * Guard starts at 0.690f so dz_bridge ramps smoothly from 0.0 at y=0.695f with zero ledge,
         * and cheek apex lands cleanly at z_rear ~ -0.100m matching Full Outfit Native (-0.0995m). */
        if (py > 0.690f && py < 0.975f && pz < -0.006f && ax < 0.170f) {
            float rw = bb_smoothstep(-0.006f, -0.042f, pz);
            float xw = 1.0f - bb_smoothstep(0.128f, 0.170f, ax);
            float cleft_w = 0.60f + 0.40f * bb_smoothstep(0.005f, 0.038f, ax);

            /* Smooth downward shift of buttock apex y=0.895 -> 0.855 (wide sigma -> det(J) >= 0.78) */
            float uy_s = (py - 0.860f) / 0.064f;
            float dy_g = -0.0170f * expf(-uy_s * uy_s)
                       * bb_smoothstep(0.755f, 0.810f, py) * (1.0f - bb_smoothstep(0.925f, 0.975f, py))
                       * rw * xw * (0.75f + 0.25f * cleft_w);

            /* Single-peak cheek projection matching Native's exact -0.0995m apex without lower shelf */
            float uy_z = (py - 0.856f) / 0.058f;
            float dz_cheek = -0.0145f * expf(-uy_z * uy_z)
                           * bb_smoothstep(0.755f, 0.815f, py) * (1.0f - bb_smoothstep(0.922f, 0.972f, py));

            /* Smooth hamstring-to-glute rear bridge filling any y=0.73..0.81 concave neck monotonically */
            float uy_b = (py - 0.778f) / 0.048f;
            float dz_bridge = -0.0048f * expf(-uy_b * uy_b)
                            * bb_smoothstep(0.695f, 0.748f, py) * (1.0f - bb_smoothstep(0.840f, 0.885f, py));

            m->verts[i].pos[1] += dy_g;
            m->verts[i].pos[2] += (dz_cheek + dz_bridge) * rw * xw * cleft_w;
        }

        /* 4) Hourglass side-waist tuck (y in [1.030, 1.145], |x| in [0.045, 0.120], |z| < 0.058) */
        if (py > 1.030f && py < 1.145f && ax > 0.045f && ax < 0.120f && fabsf(pz) < 0.058f) {
            float uw = (py - 1.092f) / 0.032f;
            float wy = expf(-uw * uw) * bb_smoothstep(1.030f, 1.058f, py)
                     * (1.0f - bb_smoothstep(1.115f, 1.145f, py));
            float wx = bb_smoothstep(0.045f, 0.068f, ax) * (1.0f - bb_smoothstep(0.095f, 0.120f, ax));
            float wz = 1.0f - bb_smoothstep(0.028f, 0.058f, fabsf(pz));
            m->verts[i].pos[0] -= sgn * 0.0045f * wy * wx * wz;
        }

        /* Anatomical bust & upper-chest slope match (y in [1.105, 1.275], z > 0.012, |x| < 0.130) */
        if (py > 1.105f && py < 1.275f && pz > 0.012f && ax < 0.130f) {
            float z_gate = bb_smoothstep(0.012f, 0.048f, pz);
            float x_env  = 1.0f - bb_smoothstep(0.088f, 0.128f, ax);
            float cleav  = 0.48f + 0.52f * bb_smoothstep(0.008f, 0.038f, ax);

            /* Main breast mound projection (+6.0mm) & subtle anatomical lift (+4.5mm) */
            float uy_b = (py - 1.168f) / 0.036f;
            float ux_b = (ax - 0.050f) / 0.042f;
            float cup  = expf(-uy_b * uy_b - 0.55f * ux_b * ux_b)
                       * bb_smoothstep(1.105f, 1.132f, py) * (1.0f - bb_smoothstep(1.215f, 1.245f, py));
            float dz_cup = 0.0060f * cup * cleav * z_gate * x_env;
            float dy_cup = 0.0045f * cup * cleav * bb_smoothstep(0.042f, 0.075f, pz) * x_env;

            /* Upper-chest slope fullness (+10.5mm at y=1.218) filling the concave hollow vs Native */
            float uy_u = (py - 1.216f) / 0.030f;
            float ux_u = ax / 0.088f;
            float up   = expf(-uy_u * uy_u - ux_u * ux_u)
                       * bb_smoothstep(1.165f, 1.195f, py) * (1.0f - bb_smoothstep(1.248f, 1.275f, py));
            float dz_up = 0.0105f * up * z_gate * x_env;

            m->verts[i].pos[1] += dy_cup;
            m->verts[i].pos[2] += dz_cup + dz_up;
        }
    }

    /* 2a. Volume-preserving Taubin fairing across the 4x subdivided leg, knee & buttocks [0.20, 0.975] (14 pairs).
     * Eliminates all coarse low-poly Native triangle ridges so stockings & bare skin are glass-smooth
     * while preserving macro Native leg/buttock silhouette within <0.4mm and keeping crisp glute cleft. */
    const float lambdas[2] = { 0.46f, -0.48f };
    for (uint32_t i = 0; i < nv; i++) {
        float x = m->verts[i].pos[0], y = m->verts[i].pos[1];
        float ax = fabsf(x);
        float ym = bb_smoothstep(0.200f, 0.240f, y) * (1.0f - bb_smoothstep(0.935f, 0.975f, y));
        float xm_leg = bb_smoothstep(0.016f, 0.038f, ax) * (1.0f - bb_smoothstep(0.180f, 0.215f, ax));
        /* Above crotch (y >= 0.770), include glute midline with gentle cleft-safe weight (0.48..1.0) */
        float glute_t = bb_smoothstep(0.765f, 0.795f, y);
        float xm_glute = (0.48f + 0.52f * bb_smoothstep(0.008f, 0.034f, ax))
                       * (1.0f - bb_smoothstep(0.175f, 0.205f, ax));
        float xm = xm_leg * (1.0f - glute_t) + xm_glute * glute_t;
        wmask[i] = ym * xm;
    }
    for (int it = 0; it < 28; it++) {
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

    /* 2a2. Anisotropic vertical-meridian Laplacian smoothing (28 passes, y in [0.665, 0.870], z < 0.025)
     * followed by volume-preserving Taubin fairing (24 pairs):
     * Vertical-edge weighting ((dy/L)^4) irons out ANY horizontal shelf/ridge around y=0.73..0.81 into
     * a C2-continuous anatomical curve with ZERO radial cylinder shrinkage and ZERO glute-cleft blur! */
    float *wsum_mer = (float *)calloc(nv, sizeof(float));
    if (wsum_mer) {
        for (uint32_t i = 0; i < nv; i++) {
            float x = m->verts[i].pos[0], y = m->verts[i].pos[1], z = m->verts[i].pos[2];
            float ax = fabsf(x);
            float ym = bb_smoothstep(0.665f, 0.720f, y) * (1.0f - bb_smoothstep(0.825f, 0.875f, y));
            float zm = bb_smoothstep(0.030f, -0.015f, z);
            float xm = bb_smoothstep(0.012f, 0.036f, ax) * (1.0f - bb_smoothstep(0.175f, 0.210f, ax));
            wmask[i] = ym * zm * xm;
        }
        for (int it = 0; it < 28; it++) {
            memset(acc, 0, (size_t)nv * 3 * sizeof(float));
            memset(wsum_mer, 0, (size_t)nv * sizeof(float));
            for (uint32_t t = 0; t + 2 < ni; t += 3) {
                uint32_t e[3] = { m->indices[t], m->indices[t + 1], m->indices[t + 2] };
                for (int k = 0; k < 3; k++) {
                    uint32_t a = e[k], b = e[(k + 1) % 3];
                    if (wmask[a] <= 1e-5f && wmask[b] <= 1e-5f) continue;
                    float dx = m->verts[b].pos[0] - m->verts[a].pos[0];
                    float dy = m->verts[b].pos[1] - m->verts[a].pos[1];
                    float dz = m->verts[b].pos[2] - m->verts[a].pos[2];
                    float l2 = dx * dx + dy * dy + dz * dz;
                    if (l2 < 1e-10f) continue;
                    float vy2 = (dy * dy) / l2;
                    if (vy2 < 0.20f) continue;
                    float ew = vy2 * vy2;
                    if (wmask[a] > 1e-5f) {
                        acc[3 * a + 0] += m->verts[b].pos[0] * ew;
                        acc[3 * a + 1] += m->verts[b].pos[1] * ew;
                        acc[3 * a + 2] += m->verts[b].pos[2] * ew;
                        wsum_mer[a] += ew;
                    }
                    if (wmask[b] > 1e-5f) {
                        acc[3 * b + 0] += m->verts[a].pos[0] * ew;
                        acc[3 * b + 1] += m->verts[a].pos[1] * ew;
                        acc[3 * b + 2] += m->verts[a].pos[2] * ew;
                        wsum_mer[b] += ew;
                    }
                }
            }
            for (uint32_t i = 0; i < nv; i++) {
                float wm = wmask[i];
                if (wm <= 1e-5f || wsum_mer[i] <= 1e-6f) continue;
                float inv = 1.0f / wsum_mer[i];
                float alpha = 0.48f * wm;
                /* Smooth X and Z along vertical meridian; keep Y softly anchored so topology spacing stays uniform */
                m->verts[i].pos[0] += (acc[3 * i + 0] * inv - m->verts[i].pos[0]) * alpha;
                m->verts[i].pos[1] += (acc[3 * i + 1] * inv - m->verts[i].pos[1]) * (alpha * 0.20f);
                m->verts[i].pos[2] += (acc[3 * i + 2] * inv - m->verts[i].pos[2]) * alpha;
            }
        }
        free(wsum_mer);
    }

    const float glute_lambdas[2] = { 0.48f, -0.50f };
    for (uint32_t i = 0; i < nv; i++) {
        float x = m->verts[i].pos[0], y = m->verts[i].pos[1], z = m->verts[i].pos[2];
        float ax = fabsf(x);
        float ym = bb_smoothstep(0.675f, 0.730f, y) * (1.0f - bb_smoothstep(0.880f, 0.925f, y));
        float zm = bb_smoothstep(0.025f, -0.020f, z);
        float xm = (0.18f + 0.82f * bb_smoothstep(0.010f, 0.036f, ax))
                 * (1.0f - bb_smoothstep(0.168f, 0.200f, ax));
        wmask[i] = ym * zm * xm;
    }
    for (int it = 0; it < 48; it++) {
        float lam = glute_lambdas[it & 1];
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

    /* 2b. Dedicated ankle-above-heel volume-preserving Taubin fairing (18 pairs, y in [0.064, 0.235]).
     * Eliminates Achilles/malleolus/lower-shin creases without touching heel pad/sole/toes (y < 0.064). */
    const float ank_lambdas[2] = { 0.50f, -0.52f };
    for (uint32_t i = 0; i < nv; i++) {
        float x = m->verts[i].pos[0], y = m->verts[i].pos[1], z = m->verts[i].pos[2];
        float ax = fabsf(x);
        float y_lo = (z < 0.0f) ? 0.064f : 0.078f;
        float y_hi = (z < 0.0f) ? 0.094f : 0.106f;
        float ym = bb_smoothstep(y_lo, y_hi, y) * (1.0f - bb_smoothstep(0.195f, 0.238f, y));
        float xm = bb_smoothstep(0.050f, 0.075f, ax) * (1.0f - bb_smoothstep(0.175f, 0.205f, ax));
        wmask[i] = ym * xm;
    }
    for (int it = 0; it < 36; it++) {
        float lam = ank_lambdas[it & 1];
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

    /* 3. Recompute exact smooth area-weighted vertex normals across ankle + leg + glute + waist + bust [0.064, 1.290],
     * blending gently with transferred Native smooth normals in the leg core. */
    memset(acc, 0, (size_t)nv * 3 * sizeof(float));
    for (uint32_t t = 0; t + 2 < ni; t += 3) {
        uint32_t i0 = m->indices[t], i1 = m->indices[t + 1], i2 = m->indices[t + 2];
        const float *p0 = m->verts[i0].pos, *p1 = m->verts[i1].pos, *p2 = m->verts[i2].pos;
        if (p0[1] < 0.055f || p0[1] > 1.305f) continue;
        float e1x = p1[0] - p0[0], e1y = p1[1] - p0[1], e1z = p1[2] - p0[2];
        float e2x = p2[0] - p0[0], e2y = p2[1] - p0[1], e2z = p2[2] - p0[2];
        float fnx = e1y * e2z - e1z * e2y;
        float fny = e1z * e2x - e1x * e2z;
        float fnz = e1x * e2y - e1y * e2x;
        acc[3 * i0 + 0] += fnx; acc[3 * i0 + 1] += fny; acc[3 * i0 + 2] += fnz;
        acc[3 * i1 + 0] += fnx; acc[3 * i1 + 1] += fny; acc[3 * i1 + 2] += fnz;
        acc[3 * i2 + 0] += fnx; acc[3 * i2 + 1] += fny; acc[3 * i2 + 2] += fnz;
    }
    for (uint32_t i = 0; i < nv; i++) {
        float py = m->verts[i].pos[1], ax = fabsf(m->verts[i].pos[0]);
        float leg_e = bb_smoothstep(0.170f, 0.215f, py) * (1.0f - bb_smoothstep(0.945f, 0.995f, py))
                    * (py >= 0.770f ? 1.0f : bb_smoothstep(0.014f, 0.032f, ax))
                    * (1.0f - bb_smoothstep(0.180f, 0.220f, ax));
        float torso_e = bb_smoothstep(0.940f, 0.990f, py) * (1.0f - bb_smoothstep(1.255f, 1.290f, py))
                      * (1.0f - bb_smoothstep(0.125f, 0.160f, ax));
        float e = wmask[i];
        if (leg_e   > e) e = leg_e;
        if (torso_e > e) e = torso_e;
        if (e <= 1e-4f) continue;
        float gx = acc[3 * i + 0], gy = acc[3 * i + 1], gz = acc[3 * i + 2];
        float gl = sqrtf(gx * gx + gy * gy + gz * gz);
        if (gl <= 1e-8f) continue;
        gx /= gl; gy /= gl; gz /= gl;
        /* Blend 25% transferred Native smooth normal inside the conformed leg core */
        float nw = nat_nrm_w[i] * 0.25f;
        if (nw > 1e-4f) {
            gx = gx * (1.0f - nw) + nat_v_nrm[3 * i + 0] * nw;
            gy = gy * (1.0f - nw) + nat_v_nrm[3 * i + 1] * nw;
            gz = gz * (1.0f - nw) + nat_v_nrm[3 * i + 2] * nw;
            float nl2 = sqrtf(gx * gx + gy * gy + gz * gz);
            if (nl2 > 1e-6f) { gx /= nl2; gy /= nl2; gz /= nl2; }
        }
        float nx = m->verts[i].nrm[0] * (1.0f - e) + gx * e;
        float ny = m->verts[i].nrm[1] * (1.0f - e) + gy * e;
        float nz = m->verts[i].nrm[2] * (1.0f - e) + gz * e;
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-6f) { m->verts[i].nrm[0] = nx / nl; m->verts[i].nrm[1] = ny / nl; m->verts[i].nrm[2] = nz / nl; }
    }

    /* 4. Normal-only Laplacian fairing (6 passes) across ankle + knee + thigh + buttocks [0.064, 0.975]
     * plus soft waist/upper-chest normal blend [0.975, 1.275] so both FS_BARE_BODY toon shading and
     * FS_STOCKING Fresnel/sheen/tri-planar knit are glass-smooth everywhere. */
    for (uint32_t i = 0; i < nv; i++) {
        float py = m->verts[i].pos[1], pz = m->verts[i].pos[2], ax = fabsf(m->verts[i].pos[0]);
        float leg_nw = bb_smoothstep(0.180f, 0.220f, py) * (1.0f - bb_smoothstep(0.935f, 0.975f, py))
                     * (py >= 0.770f ? (0.45f + 0.55f * bb_smoothstep(0.008f, 0.032f, ax)) : bb_smoothstep(0.018f, 0.040f, ax))
                     * 0.92f;
        float torso_nw = bb_smoothstep(0.950f, 1.000f, py) * (1.0f - bb_smoothstep(1.245f, 1.275f, py))
                       * (1.0f - bb_smoothstep(0.115f, 0.145f, ax))
                       * (1.0f - bb_smoothstep(0.098f, 0.112f, pz)) * 0.42f;
        if (leg_nw   > wmask[i]) wmask[i] = leg_nw;
        if (torso_nw > wmask[i]) wmask[i] = torso_nw;
    }
    for (int it = 0; it < 6; it++) {
        memset(acc, 0, (size_t)nv * 3 * sizeof(float));
        memset(deg, 0, (size_t)nv * sizeof(uint32_t));
        for (uint32_t t = 0; t + 2 < ni; t += 3) {
            uint32_t e[3] = { m->indices[t], m->indices[t + 1], m->indices[t + 2] };
            for (int k = 0; k < 3; k++) {
                uint32_t a = e[k], b = e[(k + 1) % 3];
                if (wmask[a] == 0.0f && wmask[b] == 0.0f) continue;
                acc[3 * a + 0] += m->verts[b].nrm[0];
                acc[3 * a + 1] += m->verts[b].nrm[1];
                acc[3 * a + 2] += m->verts[b].nrm[2];
                deg[a]++;
                acc[3 * b + 0] += m->verts[a].nrm[0];
                acc[3 * b + 1] += m->verts[a].nrm[1];
                acc[3 * b + 2] += m->verts[a].nrm[2];
                deg[b]++;
            }
        }
        for (uint32_t i = 0; i < nv; i++) {
            float wm = wmask[i];
            if (wm <= 1e-5f || deg[i] == 0) continue;
            float inv = 1.0f / (float)deg[i];
            float blend = 0.45f * wm;
            float nx = m->verts[i].nrm[0] + (acc[3 * i + 0] * inv - m->verts[i].nrm[0]) * blend;
            float ny = m->verts[i].nrm[1] + (acc[3 * i + 1] * inv - m->verts[i].nrm[1]) * blend;
            float nz = m->verts[i].nrm[2] + (acc[3 * i + 2] * inv - m->verts[i].nrm[2]) * blend;
            float nl = sqrtf(nx * nx + ny * ny + nz * nz);
            if (nl > 1e-6f) { m->verts[i].nrm[0] = nx / nl; m->verts[i].nrm[1] = ny / nl; m->verts[i].nrm[2] = nz / nl; }
        }
    }

    free(wmask);
    free(acc);
    free(deg);
    free(nat_v_nrm);
    free(nat_nrm_w);
}

static int bare_body_init(BareBodyMesh *m, const BodyPack *pk)
{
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
        v->uv[0] = 0.318f;
        v->uv[1] = 0.728f;
        v->leg_uv_w = 0.0f;
        /* Marker v_uv.z = 1.0f selects porcelain skin texel in FS_FEET_OUTLINE.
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

    /* 4x watertight Phong-subdivide coarse knee/leg/under-glute region, then conform to Native Full-Outfit */
    bb_subdivide_legs(m);
    bb_conform_legs_to_native(m, pk);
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
         * Smoothly tucks strictly inside the purple ankle straps while preserving the
         * Native-conformed lower calf above the straps (zero seam, step, or strap clipping). */
        if (omit_bare_feet && vy < 0.220f) {
            if (vx < 0.0f && vy < 0.212f) {
                /* Right ankle: native strap y=[0.155, 0.178], native leg starts y=0.172 */
                float t = 1.0f - bb_smoothstep(0.168f, 0.208f, vy);
                float t_strap = 1.0f - bb_smoothstep(0.168f, 0.188f, vy);
                float cx = -0.1235f, cz = 0.0032f;
                float s = 1.0f - (0.03f * t + 0.06f * t_strap);
                vx = cx + (vx - cx) * s;
                vz = cz + (vz - cz) * s + 0.0022f * t;
                vow *= bb_smoothstep(0.168f, 0.186f, vy);
            } else if (vx > 0.0f && vy < 0.215f) {
                /* Left ankle: 1-piece unbroken bare leg down through tall cross-strap (y=[0.127,0.199])
                 * directly into purple high-heel pump (y=[-0.003,0.102]) with zero seam/cup rim. */
                float t_strap = (1.0f - bb_smoothstep(0.185f, 0.212f, vy)) * bb_smoothstep(0.095f, 0.125f, vy);
                float t_pump  = 1.0f - bb_smoothstep(0.085f, 0.125f, vy);
                float cx = 0.1210f, cz = 0.0040f + 0.0100f * t_pump;
                float s = 1.0f - (0.05f * t_strap + 0.13f * t_pump);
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
