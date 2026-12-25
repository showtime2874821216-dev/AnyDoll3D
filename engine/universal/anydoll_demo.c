/* anydoll_demo.c: Built-in zero-copyright procedural rigged anime mascot ("Aether-Chan")
 * with full humanoid skeleton, twin-tail spring hair, blinking/smiling morphs, and painted anime face texture. */
#include "anydoll_types.h"
#include "uni_math.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Builder {
    float *pos, *nrm, *uv, *wgt;
    uint16_t *jnt;
    uint32_t nv, vcap;
    uint32_t *idx;
    uint32_t ni, icap;
    UniPrim *prims;
    uint32_t np, pcap;
} Builder;

static int b_reserve_v(Builder *b, uint32_t add) {
    if (b->nv + add <= b->vcap) return 0;
    uint32_t nc = b->vcap ? b->vcap * 2 : 1024;
    while (nc < b->nv + add) nc *= 2;
    float *p = realloc(b->pos, nc * 3 * sizeof(float));
    float *n = realloc(b->nrm, nc * 3 * sizeof(float));
    float *u = realloc(b->uv,  nc * 2 * sizeof(float));
    uint16_t *j = realloc(b->jnt, nc * 4 * sizeof(uint16_t));
    float *w = realloc(b->wgt, nc * 4 * sizeof(float));
    if (!p || !n || !u || !j || !w) return -1;
    b->pos = p; b->nrm = n; b->uv = u; b->jnt = j; b->wgt = w; b->vcap = nc;
    return 0;
}

static int b_reserve_i(Builder *b, uint32_t add) {
    if (b->ni + add <= b->icap) return 0;
    uint32_t nc = b->icap ? b->icap * 2 : 2048;
    while (nc < b->ni + add) nc *= 2;
    uint32_t *ix = realloc(b->idx, nc * sizeof(uint32_t));
    if (!ix) return -1;
    b->idx = ix; b->icap = nc;
    return 0;
}

static uint32_t add_v(Builder *b, float x, float y, float z, float nx, float ny, float nz,
                      float u, float v, uint16_t b0, float w0, uint16_t b1, float w1) {
    b_reserve_v(b, 1);
    uint32_t id = b->nv++;
    b->pos[3*id] = x; b->pos[3*id+1] = y; b->pos[3*id+2] = z;
    float nl = sqrtf(nx*nx + ny*ny + nz*nz);
    if (nl > 1e-6f) { nx /= nl; ny /= nl; nz /= nl; } else { nx = 0; ny = 1; nz = 0; }
    b->nrm[3*id] = nx; b->nrm[3*id+1] = ny; b->nrm[3*id+2] = nz;
    b->uv[2*id] = u; b->uv[2*id+1] = v;
    b->jnt[4*id] = b0; b->jnt[4*id+1] = b1; b->jnt[4*id+2] = 0; b->jnt[4*id+3] = 0;
    b->wgt[4*id] = w0; b->wgt[4*id+1] = w1; b->wgt[4*id+2] = 0; b->wgt[4*id+3] = 0;
    return id;
}

static void add_tri(Builder *b, uint32_t i0, uint32_t i1, uint32_t i2) {
    b_reserve_i(b, 3);
    b->idx[b->ni++] = i0; b->idx[b->ni++] = i1; b->idx[b->ni++] = i2;
}

static void add_ellipsoid(Builder *b, float cx, float cy, float cz, float rx, float ry, float rz,
                          int segs, int rings, uint16_t bone, int front_uv) {
    uint32_t base = b->nv;
    for (int r = 0; r <= rings; r++) {
        float v = (float)r / (float)rings;
        float phi = v * (float)M_PI;
        float sp = sinf(phi), cp = cosf(phi);
        for (int s = 0; s <= segs; s++) {
            float u = (float)s / (float)segs;
            float th = u * 2.0f * (float)M_PI;
            float nx = sp * sinf(th), ny = cp, nz = sp * cosf(th);
            float uu = front_uv ? (0.5f + nx * 0.48f) : u;
            float vv = front_uv ? (0.5f - ny * 0.48f) : v;
            add_v(b, cx + rx*nx, cy + ry*ny, cz + rz*nz, nx/rx, ny/ry, nz/rz, uu, vv, bone, 1.0f, 0, 0.0f);
        }
    }
    int row = segs + 1;
    for (int r = 0; r < rings; r++) {
        for (int s = 0; s < segs; s++) {
            uint32_t a = base + (uint32_t)(r*row + s);
            uint32_t c = a + (uint32_t)row;
            add_tri(b, a, c, a + 1);
            add_tri(b, a + 1, c, c + 1);
        }
    }
}

static void add_limb(Builder *b, float x0, float y0, float z0, float x1, float y1, float z1,
                     float r0, float r1, int segs, int steps, uint16_t bone0, uint16_t bone1) {
    float dir[3] = {x1-x0, y1-y0, z1-z0};
    float len = um_v3_len(dir);
    if (len < 1e-5f) return;
    dir[0] /= len; dir[1] /= len; dir[2] /= len;
    float ref[3] = { fabsf(dir[1]) < 0.9f ? 0.0f : 1.0f, fabsf(dir[1]) < 0.9f ? 1.0f : 0.0f, 0.0f };
    float tx[3], ty[3];
    um_v3_cross(tx, ref, dir); um_v3_norm(tx);
    um_v3_cross(ty, dir, tx);

    uint32_t base = b->nv;
    for (int k = 0; k <= steps; k++) {
        float t = (float)k / (float)steps;
        float rad = r0 + (r1 - r0) * t;
        float cx = x0 + (x1-x0)*t, cy = y0 + (y1-y0)*t, cz = z0 + (z1-z0)*t;
        float w1 = t, w0 = 1.0f - t;
        for (int s = 0; s <= segs; s++) {
            float u = (float)s / (float)segs;
            float a = u * 2.0f * (float)M_PI;
            float ca = cosf(a), sa = sinf(a);
            float nx = tx[0]*ca + ty[0]*sa;
            float ny = tx[1]*ca + ty[1]*sa;
            float nz = tx[2]*ca + ty[2]*sa;
            add_v(b, cx + nx*rad, cy + ny*rad, cz + nz*rad, nx, ny, nz, u, t, bone0, w0, bone1, w1);
        }
    }
    int row = segs + 1;
    for (int k = 0; k < steps; k++) {
        for (int s = 0; s < segs; s++) {
            uint32_t a = base + (uint32_t)(k*row + s);
            uint32_t c = a + (uint32_t)row;
            add_tri(b, a, a + 1, c);
            add_tri(b, a + 1, c + 1, c);
        }
    }
}

static void add_prim(Builder *b, uint32_t start, int32_t mat) {
    if (b->ni <= start) return;
    if (b->np >= b->pcap) {
        b->pcap = b->pcap ? b->pcap * 2 : 16;
        b->prims = realloc(b->prims, b->pcap * sizeof(UniPrim));
    }
    b->prims[b->np].index_start = start;
    b->prims[b->np].index_count = b->ni - start;
    b->prims[b->np].material = mat;
    b->np++;
}

/* Paint a crisp 256x256 anime face texture procedurally (eyes, pupils, highlights, blush, smile) */
static uint8_t *paint_anime_face(int sz) {
    uint8_t *px = malloc((size_t)sz * (size_t)sz * 4);
    if (!px) return NULL;
    for (int y = 0; y < sz; y++) {
        float fy = (float)y / (float)(sz - 1);
        for (int x = 0; x < sz; x++) {
            float fx = (float)x / (float)(sz - 1);
            /* Soft warm anime skin */
            float r = 1.00f, g = 0.90f, b = 0.85f;
            /* Soft pink cheek blush */
            float bl_l = hypotf((fx - 0.30f) * 1.4f, (fy - 0.62f) * 2.2f);
            float bl_r = hypotf((fx - 0.70f) * 1.4f, (fy - 0.62f) * 2.2f);
            float blush = fmaxf(0.0f, 1.0f - fminf(bl_l, bl_r) * 8.0f) * 0.28f;
            r = r * (1.0f - blush) + 1.0f * blush;
            g = g * (1.0f - blush) + 0.52f * blush;
            b = b * (1.0f - blush) + 0.60f * blush;

            /* Anime Eyes (symmetric around x=0.5, centered at x=0.355 and 0.645, y=0.49) */
            float ex = fabsf(fx - 0.5f) - 0.145f;
            float ey = fy - 0.49f;
            float ed = hypotf(ex / 0.068f, ey / 0.088f);
            if (ed < 1.0f) {
                /* Sclera */
                r = 0.99f; g = 0.99f; b = 1.00f;
                /* Cyan-violet gradient iris */
                float id = hypotf(ex / 0.052f, (ey - 0.006f) / 0.070f);
                if (id < 1.0f) {
                    float t = um_clampf((ey + 0.065f) / 0.13f, 0.0f, 1.0f);
                    r = 0.12f + t * 0.28f;
                    g = 0.30f + t * 0.56f;
                    b = 0.68f + t * 0.30f;
                    /* Dark pupil center */
                    if (id < 0.42f) { r *= 0.32f; g *= 0.32f; b *= 0.45f; }
                    /* Crisp anime specular star highlights */
                    float h1 = hypotf((ex + 0.016f) / 0.018f, (ey + 0.025f) / 0.018f);
                    float h2 = hypotf((ex - 0.018f) / 0.010f, (ey - 0.024f) / 0.010f);
                    if (h1 < 1.0f || h2 < 1.0f) { r = 1.0f; g = 1.0f; b = 1.0f; }
                }
                /* Upper dark eyelash arch */
                if (ey < -0.050f && fabsf(ex) < 0.072f) { r = 0.12f; g = 0.10f; b = 0.18f; }
            }
            /* Eyebrows */
            if (fabsf(ey + 0.125f - 0.08f * ex * ex) < 0.008f && fabsf(ex) < 0.055f) {
                r = 0.25f; g = 0.22f; b = 0.36f;
            }
            /* Gentle anime smile */
            float mx = fx - 0.5f, my = fy - 0.675f;
            if (fabsf(mx) < 0.050f && fabsf(my + 0.018f * (1.0f - (mx/0.050f)*(mx/0.050f))) < 0.0065f) {
                r = 0.78f; g = 0.40f; b = 0.44f;
            }
            size_t o = ((size_t)y * (size_t)sz + (size_t)x) * 4;
            px[o]     = (uint8_t)um_clampf(r * 255.0f, 0.0f, 255.0f);
            px[o + 1] = (uint8_t)um_clampf(g * 255.0f, 0.0f, 255.0f);
            px[o + 2] = (uint8_t)um_clampf(b * 255.0f, 0.0f, 255.0f);
            px[o + 3] = 255;
        }
    }
    return px;
}

int uni_build_demo_mascot(UniModel *m, char *err, size_t errlen) {
    memset(m, 0, sizeof *m);
    for (int i = 0; i < UNI_H_COUNT; i++) m->human_bone[i] = -1;
    for (int i = 0; i < UNI_E_COUNT; i++) { m->expr_morph[i] = -1; m->expr_weight_scale[i] = 1.0f; }

    m->format = UNI_FMT_DEMO;
    snprintf(m->title, sizeof m->title, "Aether-Chan (Built-in Demo)");

    /* 22-bone clean humanoid + twin-tail spring hair rig */
    enum {
        B_HIPS = 0, B_SPINE, B_CHEST, B_NECK, B_HEAD,
        B_LUA, B_LLA, B_LH, B_RUA, B_RLA, B_RH,
        B_LUL, B_LLL, B_LF, B_RUL, B_RLL, B_RF,
        B_HAIR_L1, B_HAIR_L2, B_HAIR_R1, B_HAIR_R2, B_SKIRT_F,
        B_COUNT
    };
    static const struct { const char *name; int parent; float x, y, z; } RIG[B_COUNT] = {
        {"Hips",          -1,        0.00f, 0.88f, 0.00f},
        {"Spine",         B_HIPS,    0.00f, 0.12f, 0.00f},
        {"Chest",         B_SPINE,   0.00f, 0.18f, 0.00f},
        {"Neck",          B_CHEST,   0.00f, 0.16f, 0.00f},
        {"Head",          B_NECK,    0.00f, 0.08f, 0.00f},
        {"LeftUpperArm",  B_CHEST,   0.16f, 0.12f, 0.00f},
        {"LeftLowerArm",  B_LUA,     0.22f,-0.04f, 0.00f},
        {"LeftHand",      B_LLA,     0.20f,-0.02f, 0.00f},
        {"RightUpperArm", B_CHEST,  -0.16f, 0.12f, 0.00f},
        {"RightLowerArm", B_RUA,    -0.22f,-0.04f, 0.00f},
        {"RightHand",     B_RLA,    -0.20f,-0.02f, 0.00f},
        {"LeftUpperLeg",  B_HIPS,    0.085f,-0.04f, 0.00f},
        {"LeftLowerLeg",  B_LUL,     0.00f,-0.40f, 0.00f},
        {"LeftFoot",      B_LLL,     0.00f,-0.40f, 0.00f},
        {"RightUpperLeg", B_HIPS,   -0.085f,-0.04f, 0.00f},
        {"RightLowerLeg", B_RUL,     0.00f,-0.40f, 0.00f},
        {"RightFoot",     B_RLL,     0.00f,-0.40f, 0.00f},
        {"Hair_TwinL_1",  B_HEAD,    0.13f, 0.14f,-0.05f},
        {"Hair_TwinL_2",  B_HAIR_L1, 0.06f,-0.24f,-0.04f},
        {"Hair_TwinR_1",  B_HEAD,   -0.13f, 0.14f,-0.05f},
        {"Hair_TwinR_2",  B_HAIR_R1,-0.06f,-0.24f,-0.04f},
        {"Skirt_Front",   B_HIPS,    0.00f,-0.06f, 0.00f},
    };
    m->bones = calloc(B_COUNT, sizeof(UniBone));
    m->n_bones = B_COUNT;
    for (int i = 0; i < B_COUNT; i++) {
        snprintf(m->bones[i].name, sizeof m->bones[i].name, "%s", RIG[i].name);
        m->bones[i].parent = RIG[i].parent;
        m->bones[i].rest_t[0] = RIG[i].x; m->bones[i].rest_t[1] = RIG[i].y; m->bones[i].rest_t[2] = RIG[i].z;
        um_q_id(m->bones[i].rest_q);
        m->bones[i].rest_s[0] = m->bones[i].rest_s[1] = m->bones[i].rest_s[2] = 1.0f;
    }

    /* 5 cel-shaded anime materials: 0=Face, 1=Skin, 2=Hair(Silver-Lavender), 3=Outfit(Cyber-Navy), 4=Accent(Neon-Cyan) */
    m->n_materials = 5;
    m->materials = calloc(5, sizeof(UniMaterial));
    const char *mnames[5] = {"Face_Mat", "Skin_Mat", "Hair_Mat", "Dress_Navy", "Accent_Cyan"};
    const float mcol[5][4] = {
        {1.00f, 1.00f, 1.00f, 1.0f},
        {1.00f, 0.90f, 0.85f, 1.0f},
        {0.82f, 0.84f, 0.98f, 1.0f},
        {0.16f, 0.20f, 0.34f, 1.0f},
        {0.28f, 0.86f, 0.98f, 1.0f}
    };
    for (int i = 0; i < 5; i++) {
        snprintf(m->materials[i].name, sizeof m->materials[i].name, "%s", mnames[i]);
        memcpy(m->materials[i].base_color, mcol[i], 16);
        m->materials[i].base_tex = (i == 0) ? 0 : -1;
        m->materials[i].shade_tex = m->materials[i].normal_tex = m->materials[i].matcap_tex = -1;
        m->materials[i].alpha_cutoff = 0.5f;
        m->materials[i].double_sided = (i == 2 || i == 3) ? 1 : 0;
        if (i == 4) { m->materials[i].emission[0] = 0.08f; m->materials[i].emission[1] = 0.32f; m->materials[i].emission[2] = 0.42f; }
    }

    /* Procedural face texture */
    m->n_textures = 1;
    m->textures = calloc(1, sizeof(UniTextureRef));
    snprintf(m->textures[0].name, sizeof m->textures[0].name, "demo_face_tex");
    m->textures[0].width = 256; m->textures[0].height = 256; m->textures[0].is_srgb = 1;
    m->textures[0].rgba = paint_anime_face(256);

    /* Build stylized anime geometry */
    Builder b = {0};

    /* 0: Anime Head (Face_Mat) */
    uint32_t s0 = b.ni;
    add_ellipsoid(&b, 0.0f, 1.52f, 0.0f, 0.125f, 0.138f, 0.122f, 24, 18, B_HEAD, 1);
    add_prim(&b, s0, 0);

    /* 1: Skin (Neck, Arms, Hands, Legs) */
    uint32_t s1 = b.ni;
    add_limb(&b, 0.0f, 1.32f, 0.0f, 0.0f, 1.42f, 0.0f, 0.044f, 0.040f, 14, 4, B_CHEST, B_HEAD);
    /* Left & Right Arms */
    add_limb(&b,  0.15f, 1.30f, 0.0f,  0.38f, 1.26f, 0.0f, 0.040f, 0.033f, 12, 5, B_LUA, B_LLA);
    add_limb(&b,  0.38f, 1.26f, 0.0f,  0.58f, 1.24f, 0.0f, 0.032f, 0.025f, 12, 5, B_LLA, B_LH);
    add_ellipsoid(&b,  0.60f, 1.24f, 0.0f, 0.036f, 0.026f, 0.026f, 10, 8, B_LH, 0);
    add_limb(&b, -0.15f, 1.30f, 0.0f, -0.38f, 1.26f, 0.0f, 0.040f, 0.033f, 12, 5, B_RUA, B_RLA);
    add_limb(&b, -0.38f, 1.26f, 0.0f, -0.58f, 1.24f, 0.0f, 0.032f, 0.025f, 12, 5, B_RLA, B_RH);
    add_ellipsoid(&b, -0.60f, 1.24f, 0.0f, 0.036f, 0.026f, 0.026f, 10, 8, B_RH, 0);
    /* Legs */
    add_limb(&b,  0.085f, 0.84f, 0.0f,  0.085f, 0.44f, 0.0f, 0.064f, 0.044f, 14, 6, B_LUL, B_LLL);
    add_limb(&b,  0.085f, 0.44f, 0.0f,  0.085f, 0.06f, 0.0f, 0.043f, 0.030f, 14, 6, B_LLL, B_LF);
    add_limb(&b, -0.085f, 0.84f, 0.0f, -0.085f, 0.44f, 0.0f, 0.064f, 0.044f, 14, 6, B_RUL, B_RLL);
    add_limb(&b, -0.085f, 0.44f, 0.0f, -0.085f, 0.06f, 0.0f, 0.043f, 0.030f, 14, 6, B_RLL, B_RF);
    add_prim(&b, s1, 1);

    /* 2: Hair (Crown + Bangs + Twin-Tails with Spring Physics!) */
    uint32_t s2 = b.ni;
    add_ellipsoid(&b, 0.0f, 1.56f, -0.022f, 0.142f, 0.146f, 0.135f, 20, 14, B_HEAD, 0);
    /* Front bangs */
    add_limb(&b, -0.07f, 1.64f, 0.085f, -0.095f, 1.50f, 0.115f, 0.035f, 0.012f, 8, 4, B_HEAD, B_HEAD);
    add_limb(&b,  0.00f, 1.65f, 0.092f,  0.005f, 1.52f, 0.122f, 0.038f, 0.014f, 8, 4, B_HEAD, B_HEAD);
    add_limb(&b,  0.07f, 1.64f, 0.085f,  0.095f, 1.50f, 0.115f, 0.035f, 0.012f, 8, 4, B_HEAD, B_HEAD);
    /* Twin-Tails driven by Spring Bones! */
    add_limb(&b,  0.13f, 1.56f, -0.05f,  0.19f, 1.32f, -0.09f, 0.052f, 0.036f, 12, 6, B_HAIR_L1, B_HAIR_L2);
    add_limb(&b,  0.19f, 1.32f, -0.09f,  0.22f, 1.05f, -0.10f, 0.036f, 0.012f, 12, 6, B_HAIR_L2, B_HAIR_L2);
    add_limb(&b, -0.13f, 1.56f, -0.05f, -0.19f, 1.32f, -0.09f, 0.052f, 0.036f, 12, 6, B_HAIR_R1, B_HAIR_R2);
    add_limb(&b, -0.19f, 1.32f, -0.09f, -0.22f, 1.05f, -0.10f, 0.036f, 0.012f, 12, 6, B_HAIR_R2, B_HAIR_R2);
    add_prim(&b, s2, 2);

    /* 3: Outfit (Torso + Pleated Skirt + Boots) */
    uint32_t s3 = b.ni;
    add_limb(&b, 0.0f, 0.90f, 0.0f, 0.0f, 1.15f, 0.0f, 0.095f, 0.105f, 16, 5, B_HIPS, B_SPINE);
    add_limb(&b, 0.0f, 1.15f, 0.0f, 0.0f, 1.34f, 0.0f, 0.105f, 0.125f, 16, 5, B_SPINE, B_CHEST);
    add_limb(&b, 0.0f, 0.92f, 0.0f, 0.0f, 0.64f, 0.0f, 0.105f, 0.215f, 20, 6, B_HIPS, B_SKIRT_F);
    add_ellipsoid(&b,  0.085f, 0.045f, 0.035f, 0.048f, 0.045f, 0.085f, 12, 10, B_LF, 0);
    add_ellipsoid(&b, -0.085f, 0.045f, 0.035f, 0.048f, 0.045f, 0.085f, 12, 10, B_RF, 0);
    add_prim(&b, s3, 3);

    /* 4: Neon Cyan Collar, Ribbons & Hair Ties */
    uint32_t s4 = b.ni;
    add_ellipsoid(&b,  0.13f, 1.56f, -0.05f, 0.034f, 0.034f, 0.034f, 10, 8, B_HEAD, 0);
    add_ellipsoid(&b, -0.13f, 1.56f, -0.05f, 0.034f, 0.034f, 0.034f, 10, 8, B_HEAD, 0);
    add_limb(&b, 0.0f, 1.31f, 0.0f, 0.0f, 1.36f, 0.0f, 0.128f, 0.068f, 16, 3, B_CHEST, B_NECK);
    add_limb(&b, 0.0f, 0.66f, 0.0f, 0.0f, 0.63f, 0.0f, 0.212f, 0.220f, 20, 2, B_SKIRT_F, B_SKIRT_F);
    add_prim(&b, s4, 4);

    m->n_verts = b.nv;
    m->rest_pos = b.pos; m->rest_nrm = b.nrm; m->uv = b.uv;
    m->joints = b.jnt; m->weights = b.wgt;
    m->n_indices = b.ni; m->indices = b.idx;
    m->n_prims = b.np; m->prims = b.prims;

    return uni_model_finalize(m, err, errlen);
}
