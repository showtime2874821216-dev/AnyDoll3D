/* robin_bare_feet.h: Procedural anime-proportioned skinned 3D bare-foot mesh (left + right with 5 toes each)
 * for Robin when shoes are toggled off. Coordinates are in Robin armature space (+Y up, +X left, +Z front). */
#ifndef ROBIN_BARE_FEET_H
#define ROBIN_BARE_FEET_H

#include "body.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct BareFootVert {
    float pos[3];
    float nrm[3];
    float blush;      /* 0..1 subtle rosy tint on toes/heel/arch */
    int32_t bone[2];  /* BodyPack bone indices */
    float wgt[2];
} BareFootVert;

typedef struct BareFeetMesh {
    BareFootVert *verts;
    uint32_t n_verts, cap_verts;
    uint32_t *indices;
    uint32_t n_indices, cap_indices;
    float *dyn_cpu;   /* n_verts * 7 floats: pos(3), nrm(3), blush(1) */
} BareFeetMesh;

static void bf_push_v(BareFeetMesh *m, float x, float y, float z, float nx, float ny, float nz,
                      float blush, int b0, float w0, int b1, float w1) {
    if (m->n_verts >= m->cap_verts) {
        uint32_t nc = m->cap_verts ? m->cap_verts * 2 : 512;
        BareFootVert *nv = (BareFootVert *)realloc(m->verts, (size_t)nc * sizeof(BareFootVert));
        if (!nv) return;
        m->verts = nv; m->cap_verts = nc;
    }
    float nl = sqrtf(nx*nx + ny*ny + nz*nz);
    if (nl > 1e-6f) { nx /= nl; ny /= nl; nz /= nl; } else { nx = 0; ny = 1; nz = 0; }
    BareFootVert *v = &m->verts[m->n_verts++];
    v->pos[0] = x; v->pos[1] = y; v->pos[2] = z;
    v->nrm[0] = nx; v->nrm[1] = ny; v->nrm[2] = nz;
    v->blush = blush;
    v->bone[0] = b0; v->bone[1] = b1;
    v->wgt[0] = w0;  v->wgt[1] = w1;
}

static void bf_push_tri(BareFeetMesh *m, uint32_t a, uint32_t b, uint32_t c) {
    if (m->n_indices + 3 > m->cap_indices) {
        uint32_t nc = m->cap_indices ? m->cap_indices * 2 : 1024;
        uint32_t *ni = (uint32_t *)realloc(m->indices, (size_t)nc * sizeof(uint32_t));
        if (!ni) return;
        m->indices = ni; m->cap_indices = nc;
    }
    m->indices[m->n_indices++] = a;
    m->indices[m->n_indices++] = b;
    m->indices[m->n_indices++] = c;
}

/* Append a smooth lofted tube (rings x segs) with optional end cap, mirrored by side (+1 left, -1 right) */
static void bf_add_toe(BareFeetMesh *m, float side, float cx, float cy, float cz,
                       float len, float rx, float ry, float yaw_deg, int b_foot, int b_toe) {
    const int rings = 6, segs = 10;
    float yaw = yaw_deg * (float)(M_PI / 180.0) * side;
    float cs = cosf(yaw), sn = sinf(yaw);
    uint32_t base = m->n_verts;
    for (int r = 0; r <= rings; r++) {
        float u = (float)r / (float)rings; /* 0 = root, 1 = tip */
        float profile = (u < 0.72f) ? (1.0f - 0.14f * u) : cosf((u - 0.72f) / 0.28f * (float)(M_PI * 0.48));
        if (profile < 0.06f) profile = 0.06f;
        float lz = u * len;
        float droop = -0.0045f * u * u;
        float cur_rx = rx * profile;
        float cur_ry = ry * profile;
        float blush = 0.25f + 0.55f * u;
        float wt = 0.75f + 0.25f * u;
        for (int s = 0; s < segs; s++) {
            float a = (float)s / (float)segs * (float)(2.0 * M_PI);
            float lx = cosf(a) * cur_rx;
            float ly = sinf(a) * cur_ry;
            if (ly < 0.0f) ly *= 0.80f; /* slightly flatter pad underside */
            float px = cx + (lx * cs + lz * sn);
            float py = cy + ly + droop;
            float pz = cz + (-lx * sn + lz * cs);
            float nxl = cosf(a) / (cur_rx + 1e-4f);
            float nyl = sinf(a) / (cur_ry + 1e-4f);
            float nzl = (u > 0.72f) ? (u - 0.72f) * 3.5f : 0.0f;
            float nx = nxl * cs + nzl * sn;
            float nz = -nxl * sn + nzl * cs;
            bf_push_v(m, px, py, pz, nx, nyl, nz, blush, b_toe, wt, b_foot, 1.0f - wt);
        }
    }
    for (int r = 0; r < rings; r++) {
        for (int s = 0; s < segs; s++) {
            int s1 = (s + 1) % segs;
            uint32_t v00 = base + (uint32_t)(r * segs + s);
            uint32_t v01 = base + (uint32_t)(r * segs + s1);
            uint32_t v10 = base + (uint32_t)((r + 1) * segs + s);
            uint32_t v11 = base + (uint32_t)((r + 1) * segs + s1);
            bf_push_tri(m, v00, v10, v01);
            bf_push_tri(m, v01, v10, v11);
        }
    }
    /* Tip cap */
    uint32_t tip = m->n_verts;
    float tlz = len + 0.0015f;
    bf_push_v(m, cx + tlz * sn, cy - 0.0045f, cz + tlz * cs, sn, 0.0f, cs, 0.85f, b_toe, 1.0f, b_foot, 0.0f);
    uint32_t last_ring = base + (uint32_t)(rings * segs);
    for (int s = 0; s < segs; s++) {
        bf_push_tri(m, last_ring + (uint32_t)s, tip, last_ring + (uint32_t)((s + 1) % segs));
    }
}

static void bf_build_one_foot(BareFeetMesh *m, float side, int b_calf, int b_foot, int b_toe) {
    /* 1. Ankle cuff + lower shin taper seamlessly overlapping Robin's bare ankle (y = 0.158 down to y = 0.072) */
    const int a_rings = 7, a_segs = 18;
    const float ax_c = 0.118f * side;
    uint32_t a_base = m->n_verts;
    for (int r = 0; r <= a_rings; r++) {
        float u = (float)r / (float)a_rings; /* 0 = top shin (y=0.158), 1 = lower ankle (y=0.064) */
        float y = 0.158f - u * 0.094f;
        float zc = 0.002f + u * 0.014f;
        /* Subtle narrowing at the ankle joint then widening gently into heel/instep */
        float narrow = 1.0f - 0.14f * sinf(u * (float)M_PI);
        float rx = 0.0218f * narrow + 0.0035f * u * u;
        float rz = 0.0255f * narrow + 0.0080f * u * u;
        float w_calf = (u < 0.55f) ? (1.0f - u / 0.55f) : 0.0f;
        float w_foot = 1.0f - w_calf;
        for (int s = 0; s < a_segs; s++) {
            float ang = (float)s / (float)a_segs * (float)(2.0 * M_PI);
            float ca = cosf(ang), sa = sinf(ang);
            float px = ax_c + ca * rx;
            float pz = zc + sa * rz;
            bf_push_v(m, px, y, pz, ca / rx, 0.08f, sa / rz, 0.10f * u, b_foot, w_foot, b_calf, w_calf);
        }
    }
    for (int r = 0; r < a_rings; r++) {
        for (int s = 0; s < a_segs; s++) {
            int s1 = (s + 1) % a_segs;
            uint32_t v00 = a_base + (uint32_t)(r * a_segs + s);
            uint32_t v01 = a_base + (uint32_t)(r * a_segs + s1);
            uint32_t v10 = a_base + (uint32_t)((r + 1) * a_segs + s);
            uint32_t v11 = a_base + (uint32_t)((r + 1) * a_segs + s1);
            bf_push_tri(m, v00, v01, v10);
            bf_push_tri(m, v01, v11, v10);
        }
    }

    /* 2. Sculpted anime foot body: heel (z=-0.028) -> high slender instep -> forefoot ball (z=+0.100) */
    static const struct { float z, cy, rx, ry, xshift, arch, wtoe, blush; } SEC[] = {
        /* z       cy      rx      ry      xshift   arch    wtoe   blush */
        { -0.027f, 0.028f, 0.014f, 0.017f,  0.000f, 0.000f, 0.00f, 0.35f }, /* back of heel */
        { -0.016f, 0.032f, 0.021f, 0.025f,  0.000f, 0.000f, 0.00f, 0.28f }, /* heel */
        {  0.002f, 0.039f, 0.023f, 0.033f,  0.000f, 0.004f, 0.00f, 0.16f }, /* under ankle */
        {  0.022f, 0.038f, 0.023f, 0.030f, -0.001f, 0.011f, 0.05f, 0.12f }, /* high arch */
        {  0.044f, 0.032f, 0.025f, 0.024f, -0.001f, 0.009f, 0.20f, 0.14f }, /* mid instep */
        {  0.066f, 0.024f, 0.028f, 0.018f, -0.002f, 0.004f, 0.48f, 0.20f }, /* forefoot */
        {  0.086f, 0.018f, 0.030f, 0.014f, -0.002f, 0.001f, 0.78f, 0.30f }, /* ball of foot */
        {  0.100f, 0.015f, 0.027f, 0.011f, -0.002f, 0.000f, 0.92f, 0.42f }, /* toe base */
    };
    const int nsec = (int)(sizeof SEC / sizeof SEC[0]);
    const int f_segs = 18;
    uint32_t f_base = m->n_verts;
    for (int r = 0; r < nsec; r++) {
        float z = SEC[r].z;
        float cy = SEC[r].cy;
        float rx = SEC[r].rx;
        float ry = SEC[r].ry;
        float cx = (0.118f + SEC[r].xshift) * side;
        for (int s = 0; s < f_segs; s++) {
            float a = (float)s / (float)f_segs * (float)(2.0 * M_PI);
            float ca = cosf(a), sa = sinf(a);
            float lx = ca * rx;
            float ly = sa * ry;
            /* Flatten sole gently and lift medial arch */
            if (sa < 0.0f) {
                ly *= 0.68f;
                /* Medial side is x*side < 0 (inner edge of foot) */
                float medial = (ca * side < 0.0f) ? (-ca * side) : 0.0f;
                ly += SEC[r].arch * medial;
            }
            float px = cx + lx;
            float py = cy + ly;
            if (py < 0.003f) py = 0.003f;
            float nx = ca / rx;
            float ny = sa / ry;
            float nz = (r == 0) ? -0.6f : ((r == nsec - 1) ? 0.5f : 0.0f);
            bf_push_v(m, px, py, z, nx, ny, nz, SEC[r].blush, b_foot, 1.0f - SEC[r].wtoe, b_toe, SEC[r].wtoe);
        }
    }
    for (int r = 0; r < nsec - 1; r++) {
        for (int s = 0; s < f_segs; s++) {
            int s1 = (s + 1) % f_segs;
            uint32_t v00 = f_base + (uint32_t)(r * f_segs + s);
            uint32_t v01 = f_base + (uint32_t)(r * f_segs + s1);
            uint32_t v10 = f_base + (uint32_t)((r + 1) * f_segs + s);
            uint32_t v11 = f_base + (uint32_t)((r + 1) * f_segs + s1);
            bf_push_tri(m, v00, v10, v01);
            bf_push_tri(m, v01, v10, v11);
        }
    }
    /* Heel cap & front cap */
    uint32_t hcap = m->n_verts;
    bf_push_v(m, 0.118f * side, 0.027f, -0.032f, 0.0f, 0.0f, -1.0f, 0.42f, b_foot, 1.0f, b_toe, 0.0f);
    for (int s = 0; s < f_segs; s++) {
        bf_push_tri(m, hcap, f_base + (uint32_t)s, f_base + (uint32_t)((s + 1) % f_segs));
    }
    uint32_t tcap = m->n_verts;
    bf_push_v(m, 0.116f * side, 0.015f, 0.104f, 0.0f, 0.0f, 1.0f, 0.48f, b_toe, 1.0f, b_foot, 0.0f);
    uint32_t f_last = f_base + (uint32_t)((nsec - 1) * f_segs);
    for (int s = 0; s < f_segs; s++) {
        bf_push_tri(m, f_last + (uint32_t)s, tcap, f_last + (uint32_t)((s + 1) % f_segs));
    }

    /* 3. Five individually sculpted anime toes (big toe medial -> pinky toe lateral) */
    static const struct { float x_off, z_off, len, rx, ry, yaw; } TOES[5] = {
        { -0.0180f, 0.097f, 0.033f, 0.0086f, 0.0074f, -3.5f }, /* Big toe (medial) */
        { -0.0065f, 0.099f, 0.031f, 0.0062f, 0.0060f, -1.0f }, /* 2nd toe */
        {  0.0038f, 0.097f, 0.027f, 0.0057f, 0.0056f,  1.5f }, /* 3rd toe */
        {  0.0130f, 0.093f, 0.022f, 0.0052f, 0.0052f,  4.5f }, /* 4th toe */
        {  0.0210f, 0.087f, 0.017f, 0.0046f, 0.0046f,  8.0f }, /* Pinky toe (lateral) */
    };
    for (int i = 0; i < 5; i++) {
        float cx = (0.116f + TOES[i].x_off) * side;
        bf_add_toe(m, side, cx, 0.0135f, TOES[i].z_off, TOES[i].len, TOES[i].rx, TOES[i].ry, TOES[i].yaw, b_foot, b_toe);
    }
}

static int bare_feet_init(BareFeetMesh *m, const BodyPack *pk) {
    memset(m, 0, sizeof *m);
    int b_lc = body_find_bone(pk, "Bip001 L Calf"), b_lf = body_find_bone(pk, "Bip001 L Foot"), b_lt = body_find_bone(pk, "Bip001 L Toe0");
    int b_rc = body_find_bone(pk, "Bip001 R Calf"), b_rf = body_find_bone(pk, "Bip001 R Foot"), b_rt = body_find_bone(pk, "Bip001 R Toe0");
    if (b_lf < 0 || b_rf < 0) return -1;
    if (b_lc < 0) b_lc = b_lf; if (b_lt < 0) b_lt = b_lf;
    if (b_rc < 0) b_rc = b_rf; if (b_rt < 0) b_rt = b_rf;

    bf_build_one_foot(m,  1.0f, b_lc, b_lf, b_lt); /* Left foot (+X) */
    bf_build_one_foot(m, -1.0f, b_rc, b_rf, b_rt); /* Right foot (-X) */

    m->dyn_cpu = (float *)calloc((size_t)m->n_verts * 7, sizeof(float));
    if (!m->dyn_cpu) { free(m->verts); free(m->indices); memset(m, 0, sizeof *m); return -1; }
    return 0;
}

static void bare_feet_free(BareFeetMesh *m) {
    if (!m) return;
    free(m->verts); free(m->indices); free(m->dyn_cpu);
    memset(m, 0, sizeof *m);
}

static void bare_feet_skin(BareFeetMesh *m, const BodyPack *pk, const BodyFrame *fr) {
    if (!m || !m->verts || !m->dyn_cpu || !fr || !fr->deform) return;
    const float *D = fr->deform;
    for (uint32_t i = 0; i < m->n_verts; i++) {
        const BareFootVert *v = &m->verts[i];
        float px = 0, py = 0, pz = 0, nx = 0, ny = 0, nz = 0;
        for (int k = 0; k < 2; k++) {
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
        float *o = m->dyn_cpu + 7 * (size_t)i;
        o[0] = px; o[1] = py; o[2] = pz;
        o[3] = nx; o[4] = ny; o[5] = nz;
        o[6] = v->blush;
    }
}

#endif /* ROBIN_BARE_FEET_H */
