/* robin_bare_body.h: complete 1.51 Arm+Body shell; its neck ring tucks under the native jaw.
 * No collar weld is drawn (NSEAM=0). 4-bone skinning onto robin.pack twist/chest/finger
 * bones, plus a permanent bone-level fix so feet/toes follow Foot/Toe0 (see bake script). */
#ifndef ROBIN_BARE_BODY_H
#define ROBIN_BARE_BODY_H

#include "body.h"
#include "robin_bare_body_data.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define ROBIN_BB_STRIDE_F 13u /* pos(3), nrm(3), sdir(3), uv(2), blush(1), ow(1) */
#define ROBIN_BB_NECK_PATCH_VERTS 312u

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

typedef struct { uint32_t u, v; } RobinCapEdge;
static int robin_cap_edge_cmp(const void *a, const void *b) {
    const RobinCapEdge *x = (const RobinCapEdge *)a, *y = (const RobinCapEdge *)b;
    if (x->u != y->u) return x->u < y->u ? -1 : 1;
    return x->v < y->v ? -1 : (x->v > y->v ? 1 : 0);
}
static int robin_cap_lower_arm(const char *n) {
    return n && (strstr(n, "ForeArm") || strstr(n, "Forearm") || strstr(n, "Hand") ||
                 strstr(n, "Finger") || strstr(n, "Elbow"));
}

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
            /* v3.9.5: fade the inverted hull out smoothly from the waist upward;
             * a hull at the clavicle crease reads as a dark horizontal shelf line. */
            if (v->pos[1] > 1.02f) {
                float uy = (v->pos[1] - 1.02f) / 0.14f;
                if (uy > 1.0f) uy = 1.0f;
                uy = uy * uy * (3.0f - 2.0f * uy);
                if (uy > hide) hide = uy;
            }
            v->ow = 0.502f * (1.0f - hide);
            /* Feet keep a short hull. A calf-width outline crosses the toe gaps
             * and the coincident back faces show through as brown clumps. */
            if (v->pos[1] < 0.175f) {
                float foot = 1.0f;
                if (v->pos[1] > 0.080f) foot = (0.175f - v->pos[1]) / 0.095f;
                if (foot < 0.0f) foot = 0.0f;
                if (foot > 1.0f) foot = 1.0f;
                v->ow *= 1.0f - 0.75f * foot;
            }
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
    /* v3.9.30: the 1.51 Body/脖子 islands were authored for a model whose high
     * collar covers the front of the throat.  Once the collar is removed, the
     * rear half-tube remains but low side views see straight through the open
     * front.  Complete that real anatomical volume with a smooth, outward
     * facing elliptical tube tucked into the trapezius below and the jaw
     * above.  It uses the native porcelain swatch and blends Neck -> Head with
     * the same Spine2 base weights as the surrounding graft. */
    {
        enum { NECKP_SEG = 24, NECKP_RINGS = 14 };
        static const float ring[NECKP_RINGS][4] = {
            /* y, z-center, x-radius, z-radius */
            {1.175f,  0.028f, 0.070f, 0.070f},
            {1.195f,  0.035f, 0.066f, 0.062f},
            {1.220f,  0.042f, 0.062f, 0.057f},
            {1.245f,  0.047f, 0.060f, 0.053f},
            {1.265f,  0.049f, 0.056f, 0.050f},
            {1.282f,  0.048f, 0.052f, 0.048f},
            {1.298f,  0.043f, 0.049f, 0.047f},
            {1.314f,  0.032f, 0.047f, 0.046f},
            {1.330f,  0.016f, 0.046f, 0.045f},
            {1.346f,  0.000f, 0.046f, 0.044f},
            {1.360f, -0.010f, 0.048f, 0.043f},
            {1.375f, -0.012f, 0.050f, 0.042f},
            {1.390f, -0.010f, 0.051f, 0.041f},
            {1.405f, -0.008f, 0.048f, 0.039f}
        };
        const uint32_t basev = m->n_verts;
        const uint32_t addv = (uint32_t)(NECKP_SEG * NECKP_RINGS);
        const uint32_t addi = (uint32_t)((NECKP_RINGS - 1) * NECKP_SEG * 6);
        BareBodyVert *nv = (BareBodyVert *)realloc(m->verts, (size_t)(basev + addv) * sizeof(BareBodyVert));
        uint32_t *ni = (uint32_t *)realloc(m->indices, (size_t)(m->n_indices + addi) * sizeof(uint32_t));
        if (nv && ni) {
            m->verts = nv;
            m->indices = ni;
            for (uint32_t r = 0; r < NECKP_RINGS; r++) {
                float t = (ring[r][0] - ring[0][0]) / (ring[NECKP_RINGS - 1][0] - ring[0][0]);
                float ts = t * t * (3.0f - 2.0f * t);
                float hs = t <= 0.30f ? 0.0f : (t >= 0.84f ? 1.0f : (t - 0.30f) / 0.54f);
                hs = hs * hs * (3.0f - 2.0f * hs);
                float sp = t >= 0.42f ? 0.0f : (0.42f - t) / 0.42f;
                sp = sp * sp * (3.0f - 2.0f * sp) * 0.45f;
                float wneck = 1.0f - sp - hs;
                if (wneck < 0.0f) wneck = 0.0f;
                for (int s = 0; s < NECKP_SEG; s++) {
                    float a = 6.28318530718f * (float)s / (float)NECKP_SEG;
                    float sa = sinf(a), ca = cosf(a);
                    BareBodyVert *v = &m->verts[basev + (uint32_t)r * NECKP_SEG + (uint32_t)s];
                    memset(v, 0, sizeof *v);
                    v->pos[0] = ring[r][2] * sa;
                    v->pos[1] = ring[r][0];
                    v->pos[2] = ring[r][1] + ring[r][3] * ca;
                    /* Ellipse gradient; the slight upward flare follows the neck. */
                    float ax = sa / ring[r][2];
                    float az = ca / ring[r][3];
                    float al = sqrtf(ax * ax + az * az);
                    v->nrm[0] = ax / al;
                    v->nrm[1] = 0.10f + 0.08f * ts;
                    v->nrm[2] = az / al;
                    float nl = sqrtf(v->nrm[0] * v->nrm[0] + v->nrm[1] * v->nrm[1] + v->nrm[2] * v->nrm[2]);
                    v->nrm[0] /= nl; v->nrm[1] /= nl; v->nrm[2] /= nl;
                    /* Plain-body UV island (< 1.0): v3.9.30 routes it through the
                     * natural FS_BODY skin path together with the 1.51 chest. */
                    v->uv[0] = 0.3110246f;
                    v->uv[1] = 0.7298695f;
                    v->blush = 0.0f;
                    v->ow = 0.0f;
                    v->bone[0] = 78; v->bone[1] = 79; v->bone[2] = 33; v->bone[3] = -1;
                    v->wgt[0] = wneck; v->wgt[1] = hs; v->wgt[2] = sp; v->wgt[3] = 0.0f;
                }
            }
            uint32_t in = m->n_indices;
            for (uint32_t r = 0; r + 1 < NECKP_RINGS; r++) {
                for (int s = 0; s < NECKP_SEG; s++) {
                    uint32_t a = basev + r * NECKP_SEG + (uint32_t)s;
                    uint32_t b = basev + r * NECKP_SEG + (uint32_t)((s + 1) % NECKP_SEG);
                    uint32_t c = a + NECKP_SEG, d = b + NECKP_SEG;
                    m->indices[in++] = a; m->indices[in++] = b; m->indices[in++] = c;
                    m->indices[in++] = b; m->indices[in++] = d; m->indices[in++] = c;
                }
            }
            m->n_verts += addv;
            m->n_indices = in;
            float *nd = (float *)realloc(m->dyn_cpu, (size_t)m->n_verts * ROBIN_BB_STRIDE_F * sizeof(float));
            if (nd) m->dyn_cpu = nd;
        }
    }

    /* v3.9.28: neck mirror fill. The 1.51 neck shell only occupies z <= 0.023; the other side
     * of the throat is an open hole in 3/4 side views. Add a z-mirrored copy of the neck
     * triangles so both sides of the throat are covered. */
    {
        uint8_t *sel = (uint8_t *)calloc(m->n_verts, 1);
        if (sel) {
            uint32_t addv = 0, addt = 0;
            for (uint32_t i = 0; i < m->n_verts; i++) {
                const BareBodyVert *v = &m->verts[i];
                if (i < 14896u && v->pos[1] > 1.26f && fabsf(v->pos[0]) < 0.060f) { sel[i] = 1; addv++; }
            }
            for (uint32_t t = 0; t + 2 < m->n_indices; t += 3)
                if (sel[m->indices[t]] && sel[m->indices[t+1]] && sel[m->indices[t+2]]) addt++;
            if (addv && addt) {
                BareBodyVert *nv = (BareBodyVert *)malloc((size_t)(m->n_verts + addv) * sizeof(BareBodyVert));
                uint32_t *ni = (uint32_t *)malloc((size_t)(m->n_indices + 3 * addt) * sizeof(uint32_t));
                uint32_t *map = (uint32_t *)malloc((size_t)m->n_verts * sizeof(uint32_t));
                if (nv && ni && map) {
                    memcpy(nv, m->verts, (size_t)m->n_verts * sizeof(BareBodyVert));
                    memcpy(ni, m->indices, (size_t)m->n_indices * sizeof(uint32_t));
                    for (uint32_t i = 0; i < m->n_verts; i++) map[i] = UINT32_MAX;
                    uint32_t vn = m->n_verts, in = m->n_indices;
                    for (uint32_t i = 0; i < m->n_verts; i++) if (sel[i]) {
                        map[i] = vn;
                        nv[vn] = m->verts[i];
                        nv[vn].pos[2] = -nv[vn].pos[2];
                        nv[vn].nrm[2] = -nv[vn].nrm[2];
                        vn++;
                    }
                    for (uint32_t t = 0; t + 2 < m->n_indices; t += 3) {
                        uint32_t a = m->indices[t], b = m->indices[t+1], c = m->indices[t+2];
                        if (sel[a] && sel[b] && sel[c]) { ni[in++] = map[c]; ni[in++] = map[b]; ni[in++] = map[a]; }
                    }
                    free(m->verts); free(m->indices);
                    m->verts = nv; m->n_verts = vn;
                    m->indices = ni; m->n_indices = in;
                    float *nd = (float *)realloc(m->dyn_cpu, (size_t)m->n_verts * ROBIN_BB_STRIDE_F * sizeof(float));
                    if (nd) m->dyn_cpu = nd;
                } else { free(nv); free(ni); }
                free(map);
            }
            free(sel);
        }
    }

    /* v3.9.28: cap the 1.51 arm-cut boundary loops (all-3 lower-arm triangles are removed in
     * rebuild_outfit_ib). Without a lid those cuts are open holes from inner/side views. */
    if (0 && pk && pk->n_bones > 0) { /* v3.9.29: cap disabled (nbl now 36 but cap not visible in sy90; rework later) */
        uint32_t ncap = 0;
        RobinCapEdge *ed = (RobinCapEdge *)malloc((size_t)m->n_indices * sizeof(RobinCapEdge));
        int *par = (int *)malloc(14896 * sizeof(int));
        uint32_t *bl = (uint32_t *)malloc(m->n_indices * sizeof(uint32_t));
        if (ed && par && bl) {
            uint32_t ne = 0, nbl = 0;
            for (uint32_t i = 0; i < 14896; i++) par[i] = (int)i;
            for (uint32_t t = 0; t + 2 < m->n_indices; t += 3) {
                uint32_t a = m->indices[t], b = m->indices[t+1], c = m->indices[t+2];
                if (a >= 14896 || b >= 14896 || c >= 14896) continue;
                uint32_t vv[3] = {a, b, c}; int all = 1;
                for (int j = 0; j < 3 && all; j++) {
                    int hit = 0;
                    for (int k = 0; k < 4; k++) {
                        int bb = m->verts[vv[j]].bone[k];
                        if (m->verts[vv[j]].wgt[k] > 0.02f && bb >= 0 && bb < (int)pk->n_bones &&
                            robin_cap_lower_arm(body_str(pk, pk->bones[bb].name))) { hit = 1; break; }
                    }
                    if (!hit) all = 0;
                }
                if (all) continue; /* these are the removed arm triangles */
                uint32_t v[3] = {a, b, c};
                for (int j = 0; j < 3; j++) { ed[ne].u = v[j]; ed[ne].v = v[(j+1)%3]; ne++; }
            }
            qsort(ed, ne, sizeof(RobinCapEdge), robin_cap_edge_cmp);
            /* v3.9.29 FIX: boundary edges must be counted undirected. The v3.9.28 lookup
             * compared (v,u) against the next sorted row, but the array is sorted by u so
             * the reverse edge is never adjacent -> almost every edge became "boundary" and
             * the cap block produced a sheet of garbage (the "gown" in far views). */
            {
              RobinCapEdge *un = (RobinCapEdge *)malloc((size_t)ne * sizeof(RobinCapEdge));
              if (un) {
                for (uint32_t i = 0; i < ne; i++) {
                    uint32_t a = ed[i].u, b = ed[i].v;
                    un[i].u = a < b ? a : b; un[i].v = a < b ? b : a;
                }
                qsort(un, ne, sizeof(RobinCapEdge), robin_cap_edge_cmp);
                for (uint32_t i = 0; i < ne;) {
                    uint32_t j = i + 1;
                    while (j < ne && un[j].u == un[i].u && un[j].v == un[i].v) j++;
                    if (j - i == 1) {
                        uint32_t p = un[i].u, q = un[i].v;
                        uint32_t lo = 0, hi = ne;
                        while (lo < hi) { uint32_t mid = (lo + hi) >> 1;
                            if (ed[mid].u < p || (ed[mid].u == p && ed[mid].v < q)) lo = mid + 1; else hi = mid; }
                        if (lo < ne && ed[lo].u == p && ed[lo].v == q) bl[nbl++] = lo;
                        else { lo = 0; hi = ne;
                            while (lo < hi) { uint32_t mid = (lo + hi) >> 1;
                                if (ed[mid].u < q || (ed[mid].u == q && ed[mid].v < p)) lo = mid + 1; else hi = mid; }
                            if (lo < ne && ed[lo].u == q && ed[lo].v == p) bl[nbl++] = lo;
                        }
                    }
                    i = j;
                }
                free(un);
              }
            }
            if (nbl > 0) {
                RobinCapEdge *be = (RobinCapEdge *)malloc((size_t)nbl * sizeof(RobinCapEdge));
                if (be) {
                    for (uint32_t i = 0; i < nbl; i++) { be[i] = ed[bl[i]]; }
                    /* group boundary verts into loops (union) */
                    int *g = (int *)malloc(14896 * sizeof(int));
                    if (g) {
                        for (int i = 0; i < 14896; i++) g[i] = i;
                        for (uint32_t i = 0; i < nbl; i++) {
                            int a = (int)be[i].u, b = (int)be[i].v;
                            while (g[a] != a) a = g[a];
                            while (g[b] != b) b = g[b];
                            if (a != b) g[b] = a;
                        }
                        /* collect unique boundary verts */
                        uint32_t *bv = (uint32_t *)malloc((size_t)nbl * 2 * sizeof(uint32_t));
                        if (bv) {
                            uint32_t nbv = 0;
                            for (uint32_t i = 0; i < nbl; i++) {
                                uint32_t vv[2] = {be[i].u, be[i].v};
                                for (int q = 0; q < 2; q++) {
                                    int seen = 0;
                                    for (uint32_t j = 0; j < nbv; j++) if (bv[j] == vv[q]) { seen = 1; break; }
                                    if (!seen) bv[nbv++] = vv[q];
                                }
                            }
                            /* one centroid vertex per loop */
                            int *cid = (int *)malloc(14896 * sizeof(int));
                            if (cid) {
                                for (int i = 0; i < 14896; i++) cid[i] = -1;
                                BareBodyVert *nv = (BareBodyVert *)malloc((size_t)(m->n_verts + nbv) * sizeof(BareBodyVert));
                                uint32_t *ni = (uint32_t *)malloc((size_t)(m->n_indices + nbl * 3) * sizeof(uint32_t));
                                if (nv && ni) {
                                    memcpy(nv, m->verts, (size_t)m->n_verts * sizeof(BareBodyVert));
                                    memcpy(ni, m->indices, (size_t)m->n_indices * sizeof(uint32_t));
                                    uint32_t vn = m->n_verts, in = m->n_indices;
                                    for (uint32_t i = 0; i < nbv; i++) {
                                        int r = (int)bv[i]; while (g[r] != r) r = g[r];
                                        if (cid[r] < 0) {
                                            float sx = 0, sy = 0, sz = 0, snx = 0, sny = 0, snz = 0; int cnt = 0;
                                            for (uint32_t j = 0; j < nbv; j++) {
                                                int rj = (int)bv[j]; while (g[rj] != rj) rj = g[rj];
                                                if (rj != r) continue;
                                                const float *q = m->verts[bv[j]].pos;
                                                sx += q[0]; sy += q[1]; sz += q[2];
                                                snx += m->verts[bv[j]].nrm[0]; sny += m->verts[bv[j]].nrm[1]; snz += m->verts[bv[j]].nrm[2]; cnt++;
                                            }
                                            if (cnt > 0) {
                                                cid[r] = (int)vn;
                                                nv[vn] = m->verts[bv[i]];
                                                nv[vn].pos[0] = sx / (float)cnt; nv[vn].pos[1] = sy / (float)cnt; nv[vn].pos[2] = sz / (float)cnt;
                                                { float nl = sqrtf(snx*snx + sny*sny + snz*snz); if (nl > 1e-6f) { nv[vn].nrm[0] = snx/nl; nv[vn].nrm[1] = sny/nl; nv[vn].nrm[2] = snz/nl; } else { nv[vn].nrm[0] = 0; nv[vn].nrm[1] = 1; nv[vn].nrm[2] = 0; } }
                                                vn++;
                                                ncap++;
                                            }
                                        }
                                        (void)0;
                                    }
                                    for (uint32_t i = 0; i < nbl; i++) {
                                        uint32_t a = be[i].u, b = be[i].v;
                                        int r = (int)a; while (g[r] != r) r = g[r];
                                        int c = cid[r];
                                        if (c < 0) continue;
                                        ni[in++] = b; ni[in++] = a; ni[in++] = (uint32_t)c; /* reversed winding + centroid */
                                    }
                                    free(m->verts); free(m->indices);
                                    m->verts = nv; m->n_verts = vn;
                                    m->indices = ni; m->n_indices = in;
                                    float *nd = (float *)realloc(m->dyn_cpu, (size_t)m->n_verts * ROBIN_BB_STRIDE_F * sizeof(float));
                                    if (nd) m->dyn_cpu = nd;
                                } else { free(nv); free(ni); }
                                free(cid);
                            }
                            free(bv);
                        }
                        free(g);
                    }
                    free(be);
                }
            }
        }
        free(ed); free(par); free(bl);
        (void)ncap;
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
        /* All texture atlases are uploaded in standard GL flipped (bottom-origin) order;
         * the baked porcelain UV was sampled bottom-origin too, so no extra V flip. */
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
        /* Blend graft normals into the welded rim so the join does not shade
         * as a curved crease. Positions stay on the native collar. */
        if (m->nbr && m->nbr_off) {
            int *dist = (int *)malloc((size_t)m->n_verts * sizeof(int));
            uint32_t *queue = (uint32_t *)malloc((size_t)m->n_verts * sizeof(uint32_t));
            if (dist && queue) {
                for (uint32_t i = 0; i < m->n_verts; i++) dist[i] = -1;
                uint32_t qh = 0, qt = 0;
                for (uint32_t s = 0; s < ROBIN_BB_NSEAM; s++) {
                    uint32_t gi = (uint32_t)ROBIN_BB_SEAM_BB_IDX[s];
                    if (gi >= m->n_verts || dist[gi] == 0) continue;
                    dist[gi] = 0;
                    queue[qt++] = gi;
                }
                while (qh < qt) {
                    uint32_t i = queue[qh++];
                    if (dist[i] >= 3) continue;
                    for (uint32_t k = m->nbr_off[i]; k < m->nbr_off[i + 1]; k++) {
                        uint32_t j = m->nbr[k];
                        if (j >= m->n_verts || dist[j] >= 0) continue;
                        dist[j] = dist[i] + 1;
                        queue[qt++] = j;
                    }
                }
                for (int iter = 0; iter < 4; iter++) {
                    for (uint32_t i = 0; i < m->n_verts; i++) {
                        if (dist[i] < 1 || dist[i] > 3 || m->verts[i].pos[1] < 1.240f) continue;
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
                        float t = 0.55f * (1.0f - (float)(dist[i] - 1) / 3.0f);
                        float nx = o[3] * (1.0f - t) + (sx / (float)n) * t;
                        float ny = o[4] * (1.0f - t) + (sy / (float)n) * t;
                        float nz = o[5] * (1.0f - t) + (sz / (float)n) * t;
                        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
                        if (nl > 1e-6f) { o[3] = nx / nl; o[4] = ny / nl; o[5] = nz / nl; }
                        o[6] = o[3]; o[7] = o[4]; o[8] = o[5];
                    }
                    for (uint32_t s = 0; s < ROBIN_BB_NSEAM; s++) {
                        uint32_t gi = (uint32_t)ROBIN_BB_SEAM_BB_IDX[s];
                        uint32_t rv = (uint32_t)ROBIN_BB_SEAM_ROBIN_VT[s];
                        if (gi < m->n_verts && rv < pk->n_verts) {
                            const float *rd = robin_dyn + 13 * (size_t)rv;
                            float *o = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)gi;
                            o[3] = rd[3]; o[4] = rd[4]; o[5] = rd[5];
                            o[6] = rd[10]; o[7] = rd[11]; o[8] = rd[12];
                        }
                    }
                }
            }
            free(dist); free(queue);
        }
        if (0 && m->nbr && m->nbr_off) {
            uint8_t *seam = (uint8_t *)calloc(m->n_verts, 1);
            int *dist = (int *)malloc((size_t)m->n_verts * sizeof(int));
            uint32_t *queue = (uint32_t *)malloc((size_t)m->n_verts * sizeof(uint32_t));
            float *next = (float *)malloc((size_t)m->n_verts * 3 * sizeof(float));
            if (seam && dist && queue && next) {
                for (uint32_t i = 0; i < m->n_verts; i++) dist[i] = -1;
                uint32_t qh = 0, qt = 0;
                for (uint32_t s = 0; s < ROBIN_BB_NSEAM; s++) {
                    uint32_t gi = (uint32_t)ROBIN_BB_SEAM_BB_IDX[s];
                    if (gi >= m->n_verts || seam[gi]) continue;
                    seam[gi] = 1;
                    dist[gi] = 0;
                    queue[qt++] = gi;
                }
                while (qh < qt) {
                    uint32_t i = queue[qh++];
                    if (dist[i] >= 4) continue;
                    for (uint32_t k = m->nbr_off[i]; k < m->nbr_off[i + 1]; k++) {
                        uint32_t j = m->nbr[k];
                        if (j >= m->n_verts || dist[j] >= 0) continue;
                        dist[j] = dist[i] + 1;
                        queue[qt++] = j;
                    }
                }
                for (int ring = 1; ring <= 4; ring++) {
                    for (uint32_t i = 0; i < m->n_verts; i++) {
                        float *o = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i;
                        next[3 * i + 0] = o[0];
                        next[3 * i + 1] = o[1];
                        next[3 * i + 2] = o[2];
                        if (dist[i] != ring || m->verts[i].pos[1] < 1.230f) continue;
                        float ax = 0.f, ay = 0.f, az = 0.f;
                        uint32_t n = 0;
                        for (uint32_t k = m->nbr_off[i]; k < m->nbr_off[i + 1]; k++) {
                            uint32_t j = m->nbr[k];
                            if (j >= m->n_verts) continue;
                            const float *q = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)j;
                            ax += q[0]; ay += q[1]; az += q[2];
                            n++;
                        }
                        if (!n) continue;
                        float t = 0.42f * (1.0f - (float)(ring - 1) / 4.0f);
                        next[3 * i + 0] = o[0] * (1.0f - t) + (ax / (float)n) * t;
                        next[3 * i + 1] = o[1] * (1.0f - t) + (ay / (float)n) * t;
                        next[3 * i + 2] = o[2] * (1.0f - t) + (az / (float)n) * t;
                    }
                    for (uint32_t i = 0; i < m->n_verts; i++) {
                        if (dist[i] < 1 || dist[i] > 4) continue;
                        float *o = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i;
                        o[0] = next[3 * i + 0];
                        o[1] = next[3 * i + 1];
                        o[2] = next[3 * i + 2];
                    }
                }
                /* Rebuild normals on the relaxed neck so the weld shades as one surface. */
                for (uint32_t i = 0; i < m->n_verts; i++) {
                    if (dist[i] < 1 || dist[i] > 4) continue;
                    float *o = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i;
                    o[3] = o[4] = o[5] = 0.f;
                }
                for (uint32_t t = 0; t + 2 < m->n_indices; t += 3) {
                    uint32_t ia = m->indices[t], ib = m->indices[t + 1], ic = m->indices[t + 2];
                    if (ia >= m->n_verts || ib >= m->n_verts || ic >= m->n_verts) continue;
                    if (dist[ia] < 0 && dist[ib] < 0 && dist[ic] < 0) continue;
                    const float *a = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)ia;
                    const float *b = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)ib;
                    const float *c = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)ic;
                    float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
                    float e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
                    float nx = e1[1] * e2[2] - e1[2] * e2[1];
                    float ny = e1[2] * e2[0] - e1[0] * e2[2];
                    float nz = e1[0] * e2[1] - e1[1] * e2[0];
                    uint32_t ids[3] = { ia, ib, ic };
                    for (int k = 0; k < 3; k++) {
                        if (dist[ids[k]] < 1 || dist[ids[k]] > 4) continue;
                        float *o = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)ids[k];
                        o[3] += nx; o[4] += ny; o[5] += nz;
                    }
                }
                for (uint32_t i = 0; i < m->n_verts; i++) {
                    if (dist[i] < 1 || dist[i] > 4) continue;
                    float *o = m->dyn_cpu + ROBIN_BB_STRIDE_F * (size_t)i;
                    float nl = sqrtf(o[3] * o[3] + o[4] * o[4] + o[5] * o[5]);
                    if (nl > 1e-6f) { o[3] /= nl; o[4] /= nl; o[5] /= nl; }
                    o[6] = o[3]; o[7] = o[4]; o[8] = o[5];
                }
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
            free(seam); free(dist); free(queue); free(next);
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
