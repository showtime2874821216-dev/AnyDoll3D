/* qa_undress_raster.c: CPU software rasterizer for clothes-hidden Robin frames.
 * Loads real robin.pack + look.side + Body_Map1_D, skins native mesh + 1.51 graft
 * + v3.8.9 bare feet, and writes multi-angle PNGs from real animation clips. */
#include "body.h"
#include "geom.h"
#include "live_app.h"
#include "robin_bare_feet.h"
#include "robin_bare_body.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
/* Minimal PNG writer via uncompressed PPM then convert; we emit PPM and convert with Python. */

typedef struct Img {
    int w, h;
    uint8_t *rgb;
    float *z;
} Img;

static void img_init(Img *im, int w, int h) {
    im->w = w; im->h = h;
    im->rgb = (uint8_t *)malloc((size_t)w * h * 3);
    im->z = (float *)malloc((size_t)w * h * sizeof(float));
    for (int i = 0; i < w * h; i++) {
        im->rgb[3*i] = 28; im->rgb[3*i+1] = 30; im->rgb[3*i+2] = 38;
        im->z[i] = 1e9f;
    }
}

static void img_free(Img *im) { free(im->rgb); free(im->z); }

static int write_ppm(const char *path, const Img *im) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", im->w, im->h);
    fwrite(im->rgb, 1, (size_t)im->w * im->h * 3, f);
    fclose(f);
    return 0;
}

static void sample_tex(const uint8_t *tex, int tw, int th, float u, float v, uint8_t out[3]) {
    if (!tex) { out[0] = 230; out[1] = 214; out[2] = 208; return; }
    u = u - floorf(u); v = v - floorf(v);
    int x = (int)(u * (tw - 1) + 0.5f);
    int y = (int)((1.0f - v) * (th - 1) + 0.5f);
    if (x < 0) x = 0; if (x >= tw) x = tw - 1;
    if (y < 0) y = 0; if (y >= th) y = th - 1;
    const uint8_t *p = tex + 3 * (y * tw + x);
    out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
}

static void draw_tri(Img *im, const float p0[3], const float p1[3], const float p2[3],
                     const float uv0[2], const float uv1[2], const float uv2[2],
                     const float n0[3], const uint8_t *tex, int tw, int th, int outline) {
    float minx = fminf(p0[0], fminf(p1[0], p2[0]));
    float maxx = fmaxf(p0[0], fmaxf(p1[0], p2[0]));
    float miny = fminf(p0[1], fminf(p1[1], p2[1]));
    float maxy = fmaxf(p0[1], fmaxf(p1[1], p2[1]));
    int x0 = (int)floorf(minx), x1 = (int)ceilf(maxx);
    int y0 = (int)floorf(miny), y1 = (int)ceilf(maxy);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 >= im->w) x1 = im->w - 1; if (y1 >= im->h) y1 = im->h - 1;
    float area = (p1[0]-p0[0])*(p2[1]-p0[1]) - (p1[1]-p0[1])*(p2[0]-p0[0]);
    if (fabsf(area) < 1e-6f) return;
    float inv = 1.0f / area;
    float ndot = n0[2];
    float shade = 0.42f + 0.58f * fmaxf(0.0f, ndot);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((p1[0]-px)*(p2[1]-py) - (p1[1]-py)*(p2[0]-px)) * inv;
            float w1 = ((p2[0]-px)*(p0[1]-py) - (p2[1]-py)*(p0[0]-px)) * inv;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            float z = w0*p0[2] + w1*p1[2] + w2*p2[2];
            int idx = y * im->w + x;
            if (z >= im->z[idx]) continue;
            im->z[idx] = z;
            uint8_t col[3];
            if (outline) { col[0]=18; col[1]=16; col[2]=22; }
            else {
                float u = w0*uv0[0] + w1*uv1[0] + w2*uv2[0];
                float v = w0*uv0[1] + w1*uv1[1] + w2*uv2[1];
                sample_tex(tex, tw, th, u, v, col);
                col[0] = (uint8_t)fminf(255.0f, col[0] * shade);
                col[1] = (uint8_t)fminf(255.0f, col[1] * shade);
                col[2] = (uint8_t)fminf(255.0f, col[2] * shade);
            }
            im->rgb[3*idx] = col[0]; im->rgb[3*idx+1] = col[1]; im->rgb[3*idx+2] = col[2];
        }
    }
}

static void project(const float *arm, float x, float y, float z, float yaw, float pitch,
                    float dist, float cx, float cy, float scale, float out[3]) {
    /* arm_world maps armature +Y-up into world +Z-up. Convert back to Y-up for the orbit camera. */
    float wx = arm[0]*x + arm[4]*y + arm[8]*z + arm[12];
    float wy = arm[1]*x + arm[5]*y + arm[9]*z + arm[13];
    float wz = arm[2]*x + arm[6]*y + arm[10]*z + arm[14];
    float ax = wx, ay = wz, az = -wy;
    float cyaw = cosf(yaw), syaw = sinf(yaw);
    float cp = cosf(pitch), sp = sinf(pitch);
    float x1 = ax * cyaw + az * syaw;
    float z1 = -ax * syaw + az * cyaw;
    float y1 = ay * cp - z1 * sp;
    float z2 = ay * sp + z1 * cp + dist;
    if (z2 < 0.05f) z2 = 0.05f;
    out[0] = cx + x1 * scale / z2;
    out[1] = cy - y1 * scale / z2;
    out[2] = z2;
}

static uint8_t *load_ppm_or_png_rgb(const char *path, int *w, int *h) {
    /* Prefer a sidecar .rgb raw if present; otherwise caller converts PNG via Python. */
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char magic[3] = {0};
    if (fread(magic, 1, 2, f) != 2) { fclose(f); return NULL; }
    if (magic[0] == 'P' && magic[1] == '6') {
        int maxv = 0;
        if (fscanf(f, "%d %d %d", w, h, &maxv) != 3) { fclose(f); return NULL; }
        fgetc(f);
        uint8_t *rgb = (uint8_t *)malloc((size_t)(*w) * (*h) * 3);
        if (!rgb || fread(rgb, 1, (size_t)(*w)*(*h)*3, f) != (size_t)(*w)*(*h)*3) { free(rgb); fclose(f); return NULL; }
        fclose(f);
        return rgb;
    }
    fclose(f);
    return NULL;
}

int main(int argc, char **argv) {
    const char *pack = argc > 1 ? argv[1] : "/tmp/robin_assets/robin.pack";
    const char *look = argc > 2 ? argv[2] : "/tmp/robin_assets/look.side";
    const char *texppm = argc > 3 ? argv[3] : "/tmp/robin_assets/textures/Robin_Body_Map1_D.ppm";
    const char *outdir = argc > 4 ? argv[4] : "/tmp/undress_qa";
    char cmd[512];
    snprintf(cmd, sizeof cmd, "mkdir -p '%s'", outdir);
    if (system(cmd) != 0) { /* ignore */ }

    BodyPack pk; char err[256];
    memset(&pk, 0, sizeof pk);
    if (body_load(&pk, pack, err, sizeof err)) { fprintf(stderr, "pack: %s\n", err); return 1; }

    uint8_t *lookbuf = NULL; size_t looklen = 0;
    FILE *lf = fopen(look, "rb");
    if (lf) {
        fseek(lf, 0, SEEK_END); long sz = ftell(lf); fseek(lf, 0, SEEK_SET);
        if (sz > 0) { lookbuf = malloc((size_t)sz); if (lookbuf && fread(lookbuf, 1, (size_t)sz, lf) == (size_t)sz) looklen = (size_t)sz; }
        fclose(lf);
    }

    LiveApp app;
    if (live_app_init(&app, &pk, 1, 0, 0.75, err, sizeof err)) { fprintf(stderr, "app: %s\n", err); return 1; }
    GeomScene sc;
    if (geom_scene_init(&sc, &pk, lookbuf, looklen, err, sizeof err)) { fprintf(stderr, "geom: %s\n", err); return 1; }

    BareFeetMesh feet; BareBodyMesh body;
    bare_feet_init(&feet, &pk);
    bare_body_init(&body, &pk);

    int tw=0, th=0;
    uint8_t *tex = load_ppm_or_png_rgb(texppm, &tw, &th);

    float *dyn = (float *)calloc((size_t)pk.n_verts * 13, sizeof(float));
    float *st = (float *)calloc((size_t)pk.n_verts * 16, sizeof(float));
    geom_pack_static_vb(&pk, st);
    uint8_t *keep = (uint8_t *)calloc(pk.n_verts, 1);
    if (pk.n_meshes > 0) {
        for (uint32_t i = 0; i < ROBIN_BB_NKEEP; i++) {
            uint32_t vt = (uint32_t)ROBIN_BB_KEEP_VT[i] + pk.meshes[0].vert0;
            if (vt < pk.n_verts) keep[vt] = 1;
        }
    }

    struct Shot { const char *clip; int frame; float yaw, pitch, dist; const char *name; int close; } shots[] = {
        {"Robin_Ani_Idle_Loop", 20, 0.00f, 0.08f, 2.05f, "idle_front", 0},
        {"Robin_Ani_Idle_Loop", 20, 3.14f, 0.08f, 2.05f, "idle_back", 0},
        {"Robin_Ani_Idle_Loop", 20, 1.57f, 0.05f, 2.05f, "idle_side", 0},
        {"Robin_Ani_Idle_Loop", 20, 0.70f, 0.10f, 2.00f, "idle_threeq", 0},
        {NULL, 0, 0.15f, 0.06f, 2.05f, "rest_front", 0},
        {"Robin_Ani_Idle_Loop", 20, 0.15f, -0.12f, 1.15f, "idle_neck", 1},
        {"Robin_Ani_Idle_Loop", 20, 0.55f, 0.02f, 0.95f, "idle_hip", 1},
        {"Robin_Ani_Idle_Loop", 20, 0.40f, -0.04f, 0.78f, "idle_ankle", 1},
        {"Robin_Ani_Idle_Loop", 20, 0.35f, 0.08f, 0.90f, "idle_shoulder", 1},
        {"Robin_Ani_MC_Stand_Idle01_Loop", 40, 0.15f, 0.05f, 2.30f, "stand_front", 0},
        {"Robin_Ani_Gal_Happy_Loop", 60, 0.55f, 0.12f, 2.25f, "happy_arms", 0},
        {"Robin_Ani_UI_Skill", 80, 0.40f, 0.05f, 2.30f, "skill_pose", 0},
        {"Robin_Ani_QuestStart", 120, 0.80f, 0.00f, 2.40f, "quest_dance", 0},
        {"Robin_Ani_Gal_Shy_Loop", 50, 0.30f, 0.18f, 2.10f, "shy_bend", 0},
        {"Robin_Ani_Idle_Loop", 20, 0.00f, 0.08f, 2.05f, "idle_front_nohair", 2},
    };

    for (size_t s = 0; s < sizeof shots / sizeof shots[0]; s++) {
        if (shots[s].clip) {
            int clip = body_find_clip(&pk, shots[s].clip);
            if (clip < 0) clip = body_find_clip(&pk, "Robin_Ani_Idle_Loop");
            live_app_play_raw_clip(&app, clip, 1);
            app.raw_clip_t = shots[s].frame / 60.0;
            live_app_step(&app, 0.0, 0.75);
        } else {
            live_app_play_raw_clip(&app, -1, 0);
            live_app_repose_now(&app);
        }
        geom_scene_build_vb(&sc, &pk, &app.fr, dyn);
        bare_feet_skin(&feet, &pk, &app.fr, dyn);
        bare_body_skin(&body, &pk, &app.fr, dyn);

        Img im; img_init(&im, 720, 960);
        float cx = 360.0f, cy = 520.0f;
        float scale = shots[s].close == 1 ? 1450.0f : 780.0f;
        const float *arm = app.fr.arm_world;
        /* Aim macros at the live neck / hip / ankle instead of a guessed screen Y. */
        if (shots[s].close == 1) {
            float focus[3] = {0.0f, 1.28f, 0.0f};
            if (strstr(shots[s].name, "hip")) { focus[1] = 0.88f; }
            if (strstr(shots[s].name, "ankle")) { focus[0] = 0.10f; focus[1] = 0.22f; }
            if (strstr(shots[s].name, "shoulder")) { focus[0] = 0.10f; focus[1] = 1.22f; }
            if (strstr(shots[s].name, "neck")) { focus[1] = 1.30f; focus[2] = 0.02f; }
            if (strstr(shots[s].name, "hip")) { focus[1] = 0.78f; }
            float fp[3];
            project(arm, focus[0], focus[1], focus[2], shots[s].yaw, shots[s].pitch, shots[s].dist, 360.0f, 480.0f, scale, fp);
            cx += 360.0f - fp[0];
            cy += 480.0f - fp[1];
        }

        /* native kept skin + face/hair/wings. pk.tris are mesh-local. */
        for (uint32_t m = 0; m < pk.n_meshes; m++) {
            if (m == 1) continue; /* Body_2 outfit hardware */
            if ((shots[s].close || shots[s].close == 2) && (m == 4 || m == 5)) continue; /* hair/wings hide body inspection */
            if (shots[s].close == 1 && m == 3) continue; /* face mesh covers neck macros */
            const BodyMesh *me = &pk.meshes[m];
            for (uint32_t t = 0; t < me->n_tris; t++) {
                uint32_t i0 = pk.tris[(me->tri0 + t)*3+0] + me->vert0;
                uint32_t i1 = pk.tris[(me->tri0 + t)*3+1] + me->vert0;
                uint32_t i2 = pk.tris[(me->tri0 + t)*3+2] + me->vert0;
                if (m == 0 && (!keep[i0] || !keep[i1] || !keep[i2])) continue;
                float P[3][3], UV[3][2], N[3];
                uint32_t ids[3] = {i0,i1,i2};
                for (int k = 0; k < 3; k++) {
                    const float *d = dyn + 13 * ids[k];
                    project(arm, d[0], d[1], d[2], shots[s].yaw, shots[s].pitch, shots[s].dist, cx, cy, scale, P[k]);
                    UV[k][0] = st[16 * ids[k] + 0]; UV[k][1] = st[16 * ids[k] + 1];
                }
                N[0] = dyn[13*i0+5]; N[1] = dyn[13*i0+4]; N[2] = dyn[13*i0+3];
                const uint8_t *use_tex = (m == 0) ? tex : NULL;
                draw_tri(&im, P[0], P[1], P[2], UV[0], UV[1], UV[2], N, use_tex, tw, th, 0);
            }
        }
        /* graft */
        for (uint32_t t = 0; t + 2 < body.n_indices; t += 3) {
            uint32_t i0 = body.indices[t], i1 = body.indices[t+1], i2 = body.indices[t+2];
            float P[3][3], UV[3][2], N[3];
            uint32_t ids[3] = {i0,i1,i2};
            for (int k = 0; k < 3; k++) {
                const float *d = body.dyn_cpu + 13 * ids[k];
                project(arm, d[0], d[1], d[2], shots[s].yaw, shots[s].pitch, shots[s].dist, cx, cy, scale, P[k]);
                UV[k][0] = d[9]; UV[k][1] = d[10];
            }
            N[0] = body.dyn_cpu[13*i0+5]; N[1] = body.dyn_cpu[13*i0+4]; N[2] = body.dyn_cpu[13*i0+3];
            draw_tri(&im, P[0], P[1], P[2], UV[0], UV[1], UV[2], N, tex, tw, th, 0);
        }
        /* feet */
        for (uint32_t t = 0; t + 2 < feet.n_indices; t += 3) {
            uint32_t i0 = feet.indices[t], i1 = feet.indices[t+1], i2 = feet.indices[t+2];
            float P[3][3], UV[3][2], N[3];
            uint32_t ids[3] = {i0,i1,i2};
            for (int k = 0; k < 3; k++) {
                const float *d = feet.dyn_cpu + 13 * ids[k];
                project(arm, d[0], d[1], d[2], shots[s].yaw, shots[s].pitch, shots[s].dist, cx, cy, scale, P[k]);
                UV[k][0] = d[9]; UV[k][1] = d[10];
            }
            N[0] = feet.dyn_cpu[13*i0+5]; N[1] = feet.dyn_cpu[13*i0+4]; N[2] = feet.dyn_cpu[13*i0+3];
            draw_tri(&im, P[0], P[1], P[2], UV[0], UV[1], UV[2], N, tex, tw, th, 0);
        }

        char ppm[512];
        snprintf(ppm, sizeof ppm, "%s/%s.ppm", outdir, shots[s].name);
        write_ppm(ppm, &im);
        printf("wrote %s clip=%s frame=%d\n", ppm, shots[s].clip ? shots[s].clip : "REST", shots[s].frame);
        img_free(&im);
    }

    /* seam mismatch on idle */
    {
        int clip = body_find_clip(&pk, "Robin_Ani_Idle_Loop");
        live_app_play_raw_clip(&app, clip, 1);
        app.raw_clip_t = 20.0 / 60.0;
        live_app_step(&app, 0.0, 0.75);
        geom_scene_build_vb(&sc, &pk, &app.fr, dyn);
        bare_body_skin(&body, &pk, &app.fr, dyn);
        bare_feet_skin(&feet, &pk, &app.fr, dyn);
        float maxd = 0;
        for (uint32_t s = 0; s < ROBIN_BB_NSEAM; s++) {
            uint32_t gi = ROBIN_BB_SEAM_BB_IDX[s], rv = ROBIN_BB_SEAM_ROBIN_VT[s];
            const float *a = body.dyn_cpu + 13*gi, *b = dyn + 13*rv;
            float dx=a[0]-b[0], dy=a[1]-b[1], dz=a[2]-b[2];
            float d = sqrtf(dx*dx+dy*dy+dz*dz);
            if (d > maxd) maxd = d;
        }
        float fmax = 0;
        for (uint32_t s = 0; s < ROBIN_BF_NSEAM; s++) {
            uint32_t fi = ROBIN_BF_SEAM_BF_IDX[s], rv = ROBIN_BF_SEAM_ROBIN_VT[s];
            const float *a = feet.dyn_cpu + 13*fi, *b = dyn + 13*rv;
            float dx=a[0]-b[0], dy=a[1]-b[1], dz=a[2]-b[2];
            float d = sqrtf(dx*dx+dy*dy+dz*dz);
            if (d > fmax) fmax = d;
        }
        printf("idle seam_mismatch body=%.6f feet=%.6f\n", maxd, fmax);
    }

    free(dyn); free(st); free(keep); free(tex); free(lookbuf);
    bare_feet_free(&feet); bare_body_free(&body);
    geom_scene_free(&sc); live_app_free(&app); body_free(&pk);
    return 0;
}
