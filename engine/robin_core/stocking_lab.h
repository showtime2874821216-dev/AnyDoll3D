/*
 * stocking_lab.h — Full-Modality Hybrid Eulerian-Lagrangian Fluid & Droplet Lab (v2)
 *
 * Pure C11 physically-based surface fluid engine combining:
 *   1) Eulerian Dual-Reservoir Surface PDE (256x128 3-region atlas: Right Leg, Left Leg, Torso)
 *      - Capillary absorption inside fabric pores / skin micro-texture (2.4x anisotropic vertical wicking)
 *      - Thin trailing liquid film with surface-tension smoothing & evaporation / Stay-Wet mode
 *   2) Lagrangian Beaded Droplet & Rivulet Dynamics (160 live droplets)
 *      - Furmidge contact-angle hysteresis pinning criterion (Wang, Mucha & Turk SIGGRAPH 2005)
 *      - Wet-track slip reduction (rivulet channeling along pre-wetted paths)
 *      - Stokes/lubrication viscous drag (large drops & low-viscosity fluids accelerate faster)
 *      - Pairwise mass- & momentum-conserving droplet coalescence (merging triggers unpinning)
 *      - Velocity-driven teardrop elongation, organic micro-weave meandering, and trailing film deposition
 *      - Seamless torso -> leg transfer and bottom-edge pinch-off into 3D falling drips
 *   3) 3D Ballistic Airborne Splash Crown & Falling Drip Particles (96 live 3D particles)
 *      - Impact splash bursts, ankle/hem pinch-off drips, and continuous Drizzle/Rain mode
 *      - Slow-motion time scaling (0.25x) for real-time fluid inspection
 *
 * Texture Layout (RGBA8, 256 x 128):
 *   cols [  0.. 63]: Right Leg (x < 0, y in [y_foot, y_hip], periodic azimuth)
 *   cols [ 64..127]: Left  Leg (x >= 0, y in [y_foot, y_hip], periodic azimuth)
 *   cols [128..255]: Torso / Upper Body (y in [y_hip_lo, y_top], periodic azimuth)
 *   Channels:
 *     R = capillary wetness saturation [0..1]
 *     G = liquid surface thickness (max of thin film & 3D teardrop bead dome) [0..1]
 *     B = horizontal 3D meniscus/dome slope dh/du mapped to [0..1] (0.5 = flat)
 *     A = vertical   3D meniscus/dome slope dh/dv mapped to [0..1] (0.5 = flat)
 */
#ifndef ROBIN_STOCKING_LAB_H
#define ROBIN_STOCKING_LAB_H

#include <math.h>
#include <stdint.h>
#include <string.h>

enum {
    SLAB_LEG_U         = 64,
    SLAB_TORSO_U       = 128,
    SLAB_W             = 256, /* 0..63 R-leg, 64..127 L-leg, 128..255 seamless full-body outer (y_foot..y_top) */
    SLAB_H             = 128,
    SLAB_N             = SLAB_W * SLAB_H,
    SLAB_MAX_DROPS     = 160,
    SLAB_MAX_GPU_DROPS = 64,
    SLAB_MAX_AIR       = 96,
    SLAB_UBO_FLOATS    = (2 + SLAB_MAX_GPU_DROPS * 3) * 4, /* 776 floats = 3104 bytes std140 */
    SLAB_PROF_NY       = 32,
    SLAB_PROF_HY       = 16,
    SLAB_PROF_NT       = 24,
    SLAB_NUM_ZONES     = 7  /* 0=Hips/Skirt, 1=Spine2/Chest, 2=Head, 3=L_Thigh, 4=R_Thigh, 5=L_Calf, 6=R_Calf */
};

typedef struct StockingLabLiquidParams {
    float flow;            /* Single splash volume in ml [0.2 .. 60.0], default 4.5 */
    float spread;          /* Splash footprint radius in metres [0.006 .. 0.100], default 0.032 */
    float viscosity;       /* Relative viscosity [1.0 .. 8.0], default 1.4 (water) */
    float surface_tension; /* Relative surface tension [0.3 .. 1.5], default 1.0 */
    float absorption;      /* Capillary wicking/absorption speed [0.2 .. 3.0], default 1.0 */
    float evaporation;     /* Drying rate [0.0 .. 3.0]; 0.0 = Stay Wet, default 0.45 */
    float color[3];        /* Liquid tint sRGB [0..1], default clear/white (1,1,1) */
    float opacity;         /* Liquid optical opacity at 2mm [0.0 .. 1.0], default 0.07 (water) */
} StockingLabLiquidParams;

typedef struct SlabBodyBounds {
    float y_foot;          /* Bottom of feet (m), Robin=0.00 */
    float y_hip;           /* Top of legs / waist (m), Robin=0.96 */
    float y_top;           /* Top of head/shoulders (m), Robin=1.64 */
    float leg_x_hi;        /* |x| leg center at hip (m), Universal ~0.08 */
    float leg_x_lo;        /* |x| leg center at ankle (m), Universal ~0.09 */
    float leg_z_hi;        /* z leg center at hip (m), Universal ~0.00 */
    float leg_z_lo;        /* z leg center at ankle (m), Universal ~0.00 */
    float torso_r;         /* Approx torso radius (m), ~0.125 */
    int   use_robin_curve; /* 1 = exact 8-knot Robin leg centerline, 0 = generic humanoid */
} SlabBodyBounds;

typedef struct SlabDroplet {
    uint8_t active;
    uint8_t region;        /* 0=Right leg, 1=Left leg, 2=Full-body outer */
    uint8_t pinned;        /* 1=pinned by contact-angle hysteresis */
    uint8_t _pad;
    float   u, v;          /* region UV: u in [0,1), v in [0,1] */
    float   vu, vv;        /* tangential surface velocity (m/s); vv < 0 slides downward */
    float   mass;          /* droplet volume in mm^3 [0.4 .. 95.0] */
    float   radius;        /* footprint radius (m) [0.0020 .. 0.0155] */
    float   stretch;       /* teardrop elongation [1.0 .. 3.4] */
    float   wobble;        /* surface tension oscillation after impact/coalescence */
    float   meander_ph;    /* organic meandering phase */
    float   meander_frq;   /* meandering spatial frequency (rad/m) */
    float   age;           /* seconds */
} SlabDroplet;

/* Analytical 3D vector surface droplet evaluated per-pixel in GLES3 fragment shaders (infinite resolution!) */
typedef struct SlabDrop3D {
    uint8_t active;
    uint8_t layer;         /* 0=leg/stocking, 1=outer dress/skirt/torso, 2=face/head/mouth */
    uint8_t pinned;        /* 1=contact-angle hysteresis pinned */
    uint8_t in_mouth;      /* 1=pooled inside/on open lower lip cavity */
    uint8_t bone_zone;     /* 0..6 bone zone for rest->posed strand transform */
    uint8_t _pad3[3];
    float   pos[3];        /* exact 3D armature/rest Y-up surface position (m) */
    float   nrm[3];        /* exact 3D outward surface normal (unit) */
    float   vel[3];        /* tangential 3D surface velocity (m/s) */
    float   tail_dir[3];   /* unit upward surface wake direction */
    float   tail_len;      /* trailing wet rivulet length (m) [0..0.14] */
    float   mass;          /* volume in mm^3 [0.8 .. 110.0] */
    float   radius;        /* dome radius (m) [0.0022 .. 0.0145] */
    float   stretch;       /* velocity teardrop elongation [1.0 .. 3.5] */
    float   meander_ph;    /* organic meandering phase */
    float   age;           /* seconds */
} SlabDrop3D;

typedef struct SlabAirDrop {
    uint8_t active;
    uint8_t kind;          /* 0=splash burst, 1=falling drip, 2=drizzle streak */
    uint8_t _pad[2];
    float   pos[3];        /* armature Y-up position (m) */
    float   vel[3];        /* armature Y-up velocity (m/s) */
    float   radius;        /* visual radius (m) */
    float   life;          /* remaining life (s) */
    float   max_life;      /* initial life (s) */
} SlabAirDrop;

typedef struct StockingLab {
    StockingLabLiquidParams params;
    SlabBodyBounds bounds;
    float   absorbed[SLAB_N];
    float   free_film[SLAB_N];
    float   sat[SLAB_N];
    float   film[SLAB_N];
    float   bead_h[SLAB_N];
    float   bead_gu[SLAB_N];
    float   bead_gv[SLAB_N];
    float   tmp_a[SLAB_N];
    float   tmp_f[SLAB_N];
    uint8_t rgba_tex[SLAB_N * 4];
    SlabDroplet drops[SLAB_MAX_DROPS];
    SlabDrop3D  drops3d[SLAB_MAX_GPU_DROPS];
    SlabAirDrop air[SLAB_MAX_AIR];
    int     n_active_drops;
    int     n_active_drops3d;
    int     n_active_air;
    int     rain_enabled;
    int     slow_mo;
    int     skirt_on;      /* 1=outer dress/skirt active (flows down flared outer skirt cone to hem!) */
    float   mouth_open;    /* live mouth opening [0..1] */
    float   mouth_wetness; /* wet cavity/lower-lip gloss [0..1] */
    float   mouth_pos[3];  /* REST-space 3D mouth center (matches v_rest in shaders & SlabDrop3D) */
    float   mouth_posed[3];/* POSED-space 3D mouth center (for 3D airborne/strand rendering only) */
    float   head_axes[9];  /* POSED-space head orthonormal basis: right[0..2], up[3..5], fwd[6..8] */
    int     mouth_posed_valid;
    float   grav_dir[3];   /* unit world gravity direction (gyroscope-coupled, default 0,-1,0) */
    float   zone_grav[4][3]; /* bone-local rest-space gravity for [0=torso,1=head,2=L_leg,3=R_leg] */
    int     zone_grav_valid;
    float   zone_xform[SLAB_NUM_ZONES][16]; /* rest->posed 4x4 column-major bone matrices for strands */
    int     zone_xform_valid;
    /* Real-mesh polar radius lookup tables built at load time (zero runtime mesh search) */
    int     has_profile;
    float   r_leg_r[SLAB_PROF_NY][SLAB_PROF_NT];
    float   r_leg_l[SLAB_PROF_NY][SLAB_PROF_NT];
    float   r_outer[SLAB_PROF_NY][SLAB_PROF_NT];
    float   r_head[SLAB_PROF_HY][SLAB_PROF_NT];
    float   y_skirt_hem;
    float   y_chin;
    float   head_center[3];
    float   rain_accum;
    float   accum_dt;
    float   retained_ml;
    float   injected_ml;
    float   evaporated_ml;
    int     active;
    uint32_t rng_state;
    uint32_t tex_version;
    uint32_t ubo_version;
} StockingLab;

static inline float slab_clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float slab_smoothstep(float e0, float e1, float x)
{
    float d = e1 - e0;
    float t = slab_clampf(fabsf(d) > 1e-6f ? (x - e0) / d : 0.0f, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline float slab_randf(StockingLab *lab)
{
    uint32_t x = lab->rng_state ? lab->rng_state : 0xA3C59AC3u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    lab->rng_state = x;
    return (float)(x & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

/* Exact 8-knot measured BareBodyMesh rest-pose leg centerline (<1.5mm error) matching draw_gl.c */
static inline void slab_robin_leg_center_xz(float y, float *out_abs_x, float *out_z)
{
    float t0 = slab_clampf((y - 0.06f) / 0.10f, 0.0f, 1.0f);
    float cx = 0.115f + (0.121f - 0.115f) * t0;
    float cz = 0.016f + (0.003f - 0.016f) * t0;
    float s1 = slab_smoothstep(0.16f, 0.26f, y); cx += (0.126f - cx) * s1; cz += (-0.009f - cz) * s1;
    float s2 = slab_smoothstep(0.26f, 0.36f, y); cx += (0.125f - cx) * s2; cz += (-0.015f - cz) * s2;
    float s3 = slab_smoothstep(0.36f, 0.42f, y); cx += (0.116f - cx) * s3; cz += (-0.010f - cz) * s3;
    float s4 = slab_smoothstep(0.42f, 0.52f, y); cx += (0.096f - cx) * s4; cz += ( 0.014f - cz) * s4;
    float s5 = slab_smoothstep(0.52f, 0.62f, y); cx += (0.092f - cx) * s5; cz += ( 0.013f - cz) * s5;
    float s6 = slab_smoothstep(0.62f, 0.74f, y); cx += (0.086f - cx) * s6; cz += ( 0.008f - cz) * s6;
    float s7 = slab_smoothstep(0.74f, 0.82f, y); cx += (0.080f - cx) * s7; cz += (-0.010f - cz) * s7;
    *out_abs_x = cx;
    *out_z = cz;
}

static inline void slab_leg_center_xz_b(const SlabBodyBounds *b, float y, float *out_abs_x, float *out_z)
{
    if (!b || b->use_robin_curve) {
        slab_robin_leg_center_xz(y, out_abs_x, out_z);
        return;
    }
    float leg_h = fmaxf(b->y_hip - b->y_foot, 0.25f);
    float t = slab_clampf((y - b->y_foot) / leg_h, 0.0f, 1.0f);
    *out_abs_x = b->leg_x_lo + (b->leg_x_hi - b->leg_x_lo) * t;
    *out_z     = b->leg_z_lo + (b->leg_z_hi - b->leg_z_lo) * t;
}

static inline float slab_region_height_m(const SlabBodyBounds *b, int region)
{
    float leg_h = fmaxf(b->y_hip - b->y_foot, 0.25f);
    if (region < 2) return leg_h;
    float y_lo = b->y_hip - leg_h * 0.08f;
    return fmaxf(b->y_top - y_lo, 0.30f);
}

static inline float slab_region_radius_m(const SlabBodyBounds *b, int region, float v)
{
    if (region == 2) {
        float tr = b->torso_r > 0.04f ? b->torso_r : 0.125f;
        /* Slightly narrower at waist (v~0.25) and head (v>0.82), fuller at chest (v~0.52) */
        if (v < 0.30f) return tr * (1.05f - 0.18f * slab_smoothstep(0.0f, 0.30f, v));
        if (v < 0.65f) return tr * (0.87f + 0.18f * slab_smoothstep(0.30f, 0.55f, v));
        return tr * (1.05f - 0.28f * slab_smoothstep(0.65f, 0.95f, v));
    }
    float leg_h = fmaxf(b->y_hip - b->y_foot, 0.25f);
    float scale = leg_h / 0.96f;
    float y_norm = slab_clampf(v, 0.0f, 1.0f) * 0.96f;
    float r;
    if (y_norm < 0.14f) r = 0.036f;
    else if (y_norm < 0.32f) r = 0.036f + 0.016f * slab_smoothstep(0.14f, 0.32f, y_norm);
    else if (y_norm < 0.48f) r = 0.052f - 0.004f * slab_smoothstep(0.32f, 0.48f, y_norm);
    else if (y_norm < 0.76f) r = 0.048f + 0.026f * slab_smoothstep(0.48f, 0.76f, y_norm);
    else r = 0.074f + 0.016f * slab_smoothstep(0.76f, 0.88f, y_norm);
    return r * scale;
}

static inline int slab_region_col0(int region)
{
    return (region == 0) ? 0 : ((region == 1) ? SLAB_LEG_U : (SLAB_LEG_U * 2));
}

static inline int slab_region_cols(int region)
{
    return (region == 2) ? SLAB_TORSO_U : SLAB_LEG_U;
}

/* Maps rest-space point -> region (0=R leg, 1=L leg, 2=Full-body seamless outer y_foot..y_top) */
static inline void slab_rest_to_surface_uv_layer(const SlabBodyBounds *b, const float rest[3], int force_outer,
                                                 int *out_region, float *out_u, float *out_v)
{
    float leg_h = fmaxf(b->y_hip - b->y_foot, 0.25f);
    if (!force_outer && rest[1] <= b->y_hip) {
        int leg = (rest[0] >= 0.0f) ? 1 : 0;
        float sgn = leg ? 1.0f : -1.0f;
        float ry = slab_clampf(rest[1], b->y_foot, b->y_hip);
        float cx, cz;
        slab_leg_center_xz_b(b, ry, &cx, &cz);
        float tx = rest[0] - sgn * cx;
        float tz = rest[2] - cz;
        float u = atan2f(tz, tx) * 0.159154943f + 0.5f;
        if (u < 0.0f) u += 1.0f;
        if (u >= 1.0f) u -= 1.0f;
        *out_region = leg;
        *out_u = u;
        *out_v = slab_clampf((ry - b->y_foot) / leg_h, 0.0f, 0.999f);
    } else {
        float full_h = fmaxf(b->y_top - b->y_foot, 0.50f);
        float u = atan2f(rest[2], rest[0]) * 0.159154943f + 0.5f;
        if (u < 0.0f) u += 1.0f;
        if (u >= 1.0f) u -= 1.0f;
        *out_region = 2;
        *out_u = u;
        *out_v = slab_clampf((rest[1] - b->y_foot) / full_h, 0.0f, 0.999f);
    }
}

static inline void slab_rest_to_surface_uv(const SlabBodyBounds *b, const float rest[3],
                                           int *out_region, float *out_u, float *out_v)
{
    slab_rest_to_surface_uv_layer(b, rest, 0, out_region, out_u, out_v);
}

/* Reconstructs approximate 3D surface point from (region, u, v) for ankle drips & drizzle particles */
static inline void slab_surface_uv_to_pos(const SlabBodyBounds *b, int region, float u, float v, float out_pos[3])
{
    float ang = (u - 0.5f) * 6.28318530f;
    float r = slab_region_radius_m(b, region, v);
    if (region < 2) {
        float leg_h = fmaxf(b->y_hip - b->y_foot, 0.25f);
        float y = b->y_foot + slab_clampf(v, 0.0f, 1.0f) * leg_h;
        float cx, cz;
        slab_leg_center_xz_b(b, y, &cx, &cz);
        float sgn = (region == 1) ? 1.0f : -1.0f;
        out_pos[0] = sgn * cx + cosf(ang) * r;
        out_pos[1] = y;
        out_pos[2] = cz + sinf(ang) * r;
    } else {
        float full_h = fmaxf(b->y_top - b->y_foot, 0.50f);
        float y = b->y_foot + slab_clampf(v, 0.0f, 1.0f) * full_h;
        if (y < b->y_hip) r = fmaxf(r, 0.125f + (b->y_hip - y) * 0.52f); /* outer flared skirt cone */
        out_pos[0] = cosf(ang) * r;
        out_pos[1] = y;
        out_pos[2] = sinf(ang) * r;
    }
}

static inline uint8_t slab_classify_bone_zone(const SlabBodyBounds *b, uint8_t layer, const float rest_pos[3])
{
    if (layer == 2) return 2; /* Head */
    if (layer == 1) {
        return (rest_pos[1] < b->y_hip + 0.02f) ? 0 : 1; /* 0=Hips/Skirt, 1=Spine2/Chest */
    }
    float y_knee = b->y_foot + (b->y_hip - b->y_foot) * 0.52f;
    int is_left = (rest_pos[0] >= 0.0f) ? 1 : 0;
    if (rest_pos[1] >= y_knee) return (uint8_t)(is_left ? 3 : 4); /* L/R Thigh */
    return (uint8_t)(is_left ? 5 : 6); /* L/R Calf */
}

static inline void slab_xform_pt(const float M[16], const float p[3], float out[3])
{
    out[0] = M[0]*p[0] + M[4]*p[1] + M[8]*p[2]  + M[12];
    out[1] = M[1]*p[0] + M[5]*p[1] + M[9]*p[2]  + M[13];
    out[2] = M[2]*p[0] + M[6]*p[1] + M[10]*p[2] + M[14];
}

static inline float slab_sample_profile(const float *tbl, int ny, int nt,
                                        float ty, float theta,
                                        float *out_dr_dty, float *out_dr_dth)
{
    float fy = slab_clampf(ty, 0.0f, 1.0f) * (float)(ny - 1);
    int y0 = (int)floorf(fy);
    if (y0 >= ny - 1) y0 = ny - 2;
    if (y0 < 0) y0 = 0;
    int y1 = y0 + 1;
    float wy = fy - (float)y0;

    float u = theta * 0.159154943f + 0.5f;
    u -= floorf(u);
    float ft = u * (float)nt;
    int t0 = ((int)floorf(ft)) % nt;
    if (t0 < 0) t0 += nt;
    int t1 = (t0 + 1) % nt;
    float wt = ft - floorf(ft);

    float v00 = tbl[y0 * nt + t0], v01 = tbl[y0 * nt + t1];
    float v10 = tbl[y1 * nt + t0], v11 = tbl[y1 * nt + t1];
    float r0 = v00 + (v01 - v00) * wt;
    float r1 = v10 + (v11 - v10) * wt;
    float r  = r0 + (r1 - r0) * wy;
    if (out_dr_dty) *out_dr_dty = (r1 - r0) * (float)(ny - 1);
    if (out_dr_dth) {
        int tm = (t0 + nt - 1) % nt;
        float rm = tbl[y0 * nt + tm] * (1.0f - wy) + tbl[y1 * nt + tm] * wy;
        float rp = tbl[y0 * nt + t1] * (1.0f - wy) + tbl[y1 * nt + t1] * wy;
        *out_dr_dth = (rp - rm) * ((float)nt / (2.0f * 6.28318530f));
    }
    return r;
}

static inline void slab_fill_and_smooth_profile(float *tbl, int ny, int nt, float fallback_min, float fallback_max)
{
    /* Fill empty theta bins from nearest populated azimuth in same Y row */
    for (int yi = 0; yi < ny; yi++) {
        float row_sum = 0.0f;
        int row_cnt = 0;
        for (int ti = 0; ti < nt; ti++) {
            float v = tbl[yi * nt + ti];
            if (v > 1e-4f) { row_sum += v; row_cnt++; }
        }
        if (row_cnt > 0 && row_cnt < nt) {
            float avg = row_sum / (float)row_cnt;
            for (int ti = 0; ti < nt; ti++) {
                if (tbl[yi * nt + ti] <= 1e-4f) {
                    float best = avg;
                    for (int d = 1; d <= nt / 2; d++) {
                        float a = tbl[yi * nt + ((ti + d) % nt)];
                        float b = tbl[yi * nt + ((ti + nt - d) % nt)];
                        if (a > 1e-4f && b > 1e-4f) { best = 0.5f * (a + b); break; }
                        if (a > 1e-4f) { best = a; break; }
                        if (b > 1e-4f) { best = b; break; }
                    }
                    tbl[yi * nt + ti] = best;
                }
            }
        }
    }
    /* Fill empty Y rows from nearest populated Y row */
    for (int yi = 0; yi < ny; yi++) {
        if (tbl[yi * nt] > 1e-4f) continue;
        int src = -1;
        for (int d = 1; d < ny; d++) {
            if (yi - d >= 0 && tbl[(yi - d) * nt] > 1e-4f) { src = yi - d; break; }
            if (yi + d < ny && tbl[(yi + d) * nt] > 1e-4f) { src = yi + d; break; }
        }
        for (int ti = 0; ti < nt; ti++) {
            tbl[yi * nt + ti] = (src >= 0) ? tbl[src * nt + ti] : fallback_min;
        }
    }
    /* Light 3-tap azimuth smoothing so surface normal gradient is smooth & noise-free */
    float tmp[SLAB_PROF_NT];
    for (int yi = 0; yi < ny; yi++) {
        for (int ti = 0; ti < nt; ti++) {
            float v0 = tbl[yi * nt + ((ti + nt - 1) % nt)];
            float v1 = tbl[yi * nt + ti];
            float v2 = tbl[yi * nt + ((ti + 1) % nt)];
            tmp[ti] = slab_clampf(0.22f * v0 + 0.56f * v1 + 0.22f * v2, fallback_min, fallback_max);
        }
        for (int ti = 0; ti < nt; ti++) tbl[yi * nt + ti] = tmp[ti];
    }
}

/* Sample true rest-pose mesh contour into compact polar radius lookup tables (all modalities) */
static void stocking_lab_build_profile(StockingLab *lab, const float *rest_pts, uint32_t n_pts, int is_robin)
{
    if (!lab || !rest_pts || n_pts < 3) return;
    memset(lab->r_leg_r, 0, sizeof(lab->r_leg_r));
    memset(lab->r_leg_l, 0, sizeof(lab->r_leg_l));
    memset(lab->r_outer, 0, sizeof(lab->r_outer));
    memset(lab->r_head,  0, sizeof(lab->r_head));

    float yf = lab->bounds.y_foot, yh = lab->bounds.y_hip, yt = lab->bounds.y_top;
    float lh = fmaxf(yh - yf, 0.25f);
    float th = fmaxf(yt - yh, 0.25f);
    float y_neck = yh + th * 0.54f;
    float scale = fmaxf((yt - yf) / 1.64f, 0.35f);

    /* Estimate true head center & chin from vertices above y_neck */
    float hx_sum = 0.0f, hy_min = yt, hy_max = y_neck, hz_sum = 0.0f;
    int h_cnt = 0;
    for (uint32_t i = 0; i < n_pts; i++) {
        const float *p = rest_pts + (size_t)i * 3;
        if (p[1] < y_neck || p[1] > yt) continue;
        float r = hypotf(p[0], p[2]);
        if (r > 0.14f * scale) continue; /* skip hair/wings/halo */
        hx_sum += p[0]; hz_sum += p[2]; h_cnt++;
        if (p[1] < hy_min) hy_min = p[1];
        if (p[1] > hy_max) hy_max = p[1];
    }
    if (is_robin) {
        lab->head_center[0] = 0.0f;
        lab->head_center[1] = 1.402f;
        lab->head_center[2] = -0.015f;
        lab->y_chin = 1.326f;
    } else if (h_cnt >= 8) {
        lab->head_center[0] = hx_sum / (float)h_cnt;
        lab->head_center[1] = 0.5f * (hy_min + hy_max);
        lab->head_center[2] = hz_sum / (float)h_cnt - 0.010f * scale;
        lab->y_chin = fmaxf(hy_min, y_neck);
    } else {
        lab->head_center[0] = 0.0f;
        lab->head_center[1] = y_neck + (yt - y_neck) * 0.45f;
        lab->head_center[2] = 0.0f;
        lab->y_chin = y_neck;
    }

    float max_skirt_r = 0.34f * scale;
    float max_torso_r = 0.23f * scale;
    float max_leg_r   = 0.125f * scale;
    float skirt_min_y = yh;

    for (uint32_t i = 0; i < n_pts; i++) {
        const float *p = rest_pts + (size_t)i * 3;
        float x = p[0], y = p[1], z = p[2];
        if (!isfinite(x) || !isfinite(y) || !isfinite(z)) continue;

        /* 1. Leg profiles (below y_hip) */
        if (y >= yf && y <= yh) {
            int leg = (x >= 0.0f) ? 1 : 0;
            float cx, cz;
            slab_leg_center_xz_b(&lab->bounds, y, &cx, &cz);
            float tx = x - (leg ? cx : -cx), tz = z - cz;
            float rl = hypotf(tx, tz);
            if (rl > 0.015f * scale && rl < max_leg_r) {
                float ty = (y - yf) / lh;
                int yi = (int)slab_clampf(floorf(ty * (float)SLAB_PROF_NY), 0.0f, (float)(SLAB_PROF_NY - 1));
                float u = atan2f(tz, tx) * 0.159154943f + 0.5f;
                u -= floorf(u);
                int ti = ((int)floorf(u * (float)SLAB_PROF_NT)) % SLAB_PROF_NT;
                float *dst = leg ? &lab->r_leg_l[yi][ti] : &lab->r_leg_r[yi][ti];
                if (rl > *dst) *dst = rl;
            }
        }

        /* 2. Outer body / skirt profile (y_foot .. y_neck), filtering outstretched arms & far hair */
        if (y >= yf && y <= y_neck) {
            float r = hypotf(x, z);
            float r_cap = (y < yh) ? max_skirt_r : max_torso_r;
            /* Above waist, exclude side arms (|x| > 0.18*scale) so torso profile hugs chest/waist */
            if (y >= yh - 0.04f * scale && fabsf(x) > 0.18f * scale) continue;
            if (r > 0.03f * scale && r < r_cap) {
                float ty = (y - yf) / fmaxf(y_neck - yf, 0.30f);
                int yi = (int)slab_clampf(floorf(ty * (float)SLAB_PROF_NY), 0.0f, (float)(SLAB_PROF_NY - 1));
                float u = atan2f(z, x) * 0.159154943f + 0.5f;
                u -= floorf(u);
                int ti = ((int)floorf(u * (float)SLAB_PROF_NT)) % SLAB_PROF_NT;
                if (r > lab->r_outer[yi][ti]) lab->r_outer[yi][ti] = r;
                /* Track lowest Y where front/back outer skirt extends beyond bare legs */
                if (y < yh && y > yf + lh * 0.45f && z > 0.12f * scale && r > 0.16f * scale) {
                    if (y < skirt_min_y) skirt_min_y = y;
                }
            }
        }

        /* 3. Head/face profile (y_chin .. y_top) */
        if (y >= lab->y_chin && y <= yt) {
            float dx = x - lab->head_center[0];
            float dz = z - lab->head_center[2];
            float rh = hypotf(dx, dz);
            if (rh > 0.02f * scale && rh < 0.125f * scale) {
                float ty = (y - lab->y_chin) / fmaxf(yt - lab->y_chin, 0.10f);
                int yi = (int)slab_clampf(floorf(ty * (float)SLAB_PROF_HY), 0.0f, (float)(SLAB_PROF_HY - 1));
                float u = atan2f(dz, dx) * 0.159154943f + 0.5f;
                u -= floorf(u);
                int ti = ((int)floorf(u * (float)SLAB_PROF_NT)) % SLAB_PROF_NT;
                if (rh > lab->r_head[yi][ti]) lab->r_head[yi][ti] = rh;
            }
        }
    }

    slab_fill_and_smooth_profile(&lab->r_leg_r[0][0], SLAB_PROF_NY, SLAB_PROF_NT, 0.028f * scale, max_leg_r);
    slab_fill_and_smooth_profile(&lab->r_leg_l[0][0], SLAB_PROF_NY, SLAB_PROF_NT, 0.028f * scale, max_leg_r);
    slab_fill_and_smooth_profile(&lab->r_outer[0][0], SLAB_PROF_NY, SLAB_PROF_NT, 0.075f * scale, max_skirt_r);
    slab_fill_and_smooth_profile(&lab->r_head[0][0],  SLAB_PROF_HY, SLAB_PROF_NT, 0.042f * scale, 0.125f * scale);

    if (skirt_min_y < yh - 0.06f * scale) {
        lab->y_skirt_hem = slab_clampf(skirt_min_y + 0.008f * scale, yf + lh * 0.52f, yh - 0.05f * scale);
    } else {
        lab->y_skirt_hem = yf + lh * (is_robin ? 0.65f : 0.62f);
    }
    lab->has_profile = 1;
}


static inline float slab_film_cap_factor(float visc, float st)
{
    float vn = slab_clampf((visc - 1.0f) / 7.0f, 0.0f, 1.0f);
    float e = (0.00125f + 0.00675f * powf(vn, 1.35f)) * (0.85f + 0.15f * slab_clampf(st, 0.2f, 2.0f));
    return slab_clampf(e / 0.0080f, 0.16f, 1.0f);
}

static inline float slab_drop_radius_from_mass(float mass, float st)
{
    /* Physical spherical-cap footprint radius r ~ c * V^(1/3); higher surface tension -> tighter dome */
    float r = 0.00245f * cbrtf(fmaxf(mass, 0.15f)) * (1.14f - 0.16f * slab_clampf(st, 0.3f, 1.5f));
    return slab_clampf(r, 0.0021f, 0.0155f);
}

static inline float slab_drop_radius_visc(float mass, float st, float visc)
{
    float vn = slab_clampf((visc - 1.0f) / 7.0f, 0.0f, 1.0f);
    return slab_clampf(slab_drop_radius_from_mass(mass, st) * (1.0f + 0.24f * vn), 0.0021f, 0.0175f);
}

static inline void slab_spawn_air_drop(StockingLab *lab, uint8_t kind,
                                       const float pos[3], const float vel[3],
                                       float radius, float max_life)
{
    if (!lab) return;
    int slot = -1;
    float min_life = 1e9f;
    for (int i = 0; i < SLAB_MAX_AIR; i++) {
        if (!lab->air[i].active) { slot = i; break; }
        if (lab->air[i].life < min_life) { min_life = lab->air[i].life; slot = i; }
    }
    if (slot < 0) return;
    SlabAirDrop *a = &lab->air[slot];
    a->active = 1;
    a->kind = kind;
    a->pos[0] = pos[0]; a->pos[1] = pos[1]; a->pos[2] = pos[2];
    a->vel[0] = vel[0]; a->vel[1] = vel[1]; a->vel[2] = vel[2];
    a->radius = slab_clampf(radius, 0.0018f, 0.0085f);
    a->life = max_life;
    a->max_life = max_life;
}

static inline void slab_spawn_surface_drop(StockingLab *lab, int region, float u, float v,
                                           float mass, float vu, float vv, int pinned)
{
    if (!lab || mass < 0.35f) return;
    u = u - floorf(u);
    v = slab_clampf(v, 0.015f, 0.985f);

    /* Check immediate coalescence with any nearby droplet in same region */
    float r_new = slab_drop_radius_from_mass(mass, lab->params.surface_tension);
    float circ = 6.28318530f * slab_region_radius_m(&lab->bounds, region, v);
    float reg_h = slab_region_height_m(&lab->bounds, region);
    for (int i = 0; i < SLAB_MAX_DROPS; i++) {
        SlabDroplet *d = &lab->drops[i];
        if (!d->active || d->region != region) continue;
        float du = u - d->u;
        if (du > 0.5f) du -= 1.0f;
        if (du < -0.5f) du += 1.0f;
        float dx = du * circ;
        float dy = (v - d->v) * reg_h;
        float merge_r = (d->radius + r_new) * 0.85f;
        if (dx * dx + dy * dy < merge_r * merge_r) {
            float m_tot = fminf(d->mass + mass, 95.0f);
            float inv = 1.0f / fmaxf(m_tot, 1e-4f);
            d->vu = (d->vu * d->mass + vu * mass) * inv;
            d->vv = (d->vv * d->mass + vv * mass) * inv;
            d->mass = m_tot;
            d->radius = slab_drop_radius_from_mass(m_tot, lab->params.surface_tension);
            d->wobble = 1.0f;
            if (!pinned) d->pinned = 0;
            return;
        }
    }

    int slot = -1;
    float smallest = 1e9f;
    for (int i = 0; i < SLAB_MAX_DROPS; i++) {
        if (!lab->drops[i].active) { slot = i; break; }
        if (lab->drops[i].mass < smallest) { smallest = lab->drops[i].mass; slot = i; }
    }
    if (slot < 0) return;
    SlabDroplet *d = &lab->drops[slot];
    d->active = 1;
    d->region = (uint8_t)region;
    d->pinned = (uint8_t)(pinned ? 1 : 0);
    d->u = u;
    d->v = v;
    d->vu = vu;
    d->vv = vv;
    d->mass = slab_clampf(mass, 0.4f, 95.0f);
    d->radius = r_new;
    d->stretch = 1.0f;
    d->wobble = 0.8f;
    d->meander_ph = slab_randf(lab) * 6.28318530f;
    d->meander_frq = 22.0f + slab_randf(lab) * 26.0f;
    d->age = 0.0f;
}

/* Splat analytical 3D teardrop droplet domes + meniscus gradients into rgba_tex (256 x 128) */
static void stocking_lab_pack_texture(StockingLab *lab)
{
    if (!lab) return;
    memset(lab->bead_h,  0, sizeof(lab->bead_h));
    memset(lab->bead_gu, 0, sizeof(lab->bead_gu));
    memset(lab->bead_gv, 0, sizeof(lab->bead_gv));

    /* 1. Analytically splat all live Lagrangian surface droplets with crisp contact-angle domes */
    float st = slab_clampf(lab->params.surface_tension, 0.3f, 1.5f);
    for (int di = 0; di < SLAB_MAX_DROPS; di++) {
        const SlabDroplet *d = &lab->drops[di];
        if (!d->active || d->mass < 0.25f) continue;
        int reg = d->region;
        int col0 = slab_region_col0(reg);
        int ncols = slab_region_cols(reg);
        float reg_h = slab_region_height_m(&lab->bounds, reg);
        float circ = 6.28318530f * slab_region_radius_m(&lab->bounds, reg, d->v);
        float cell_h = reg_h / (float)SLAB_H;
        float cell_w = circ / (float)ncols;

        float r_m = d->radius * (1.0f + 0.08f * sinf(d->age * 24.0f) * d->wobble);
        float stretch = slab_clampf(d->stretch, 1.0f, 3.4f);
        /* Higher surface tension + larger mass -> taller, plumper convex dome */
        float dome_peak = slab_clampf((0.46f + 0.42f * cbrtf(d->mass / 16.0f)) * (0.78f + 0.24f * st), 0.32f, 1.0f);

        int r_cen = (int)floorf(d->v * (float)SLAB_H);
        int c_cen = (int)floorf(d->u * (float)ncols);
        int dr_dn = (int)ceilf((r_m * 1.35f) / fmaxf(cell_h, 0.001f)) + 1;
        int dr_up = (int)ceilf((r_m * (stretch + 0.45f)) / fmaxf(cell_h, 0.001f)) + 1;
        int dc_m  = (int)ceilf((r_m * 1.35f) / fmaxf(cell_w, 0.001f)) + 1;
        if (dc_m > ncols / 2) dc_m = ncols / 2;

        for (int dr = -dr_dn; dr <= dr_up; dr++) {
            int rr = r_cen + dr;
            if (rr < 0 || rr >= SLAB_H) continue;
            float dy = (((float)rr + 0.5f) / (float)SLAB_H - d->v) * reg_h;
            /* Asymmetric teardrop profile: plump spherical head below (dy < 0), tapered tail above (dy > 0) */
            float ly;
            float width_scale = 1.0f;
            if (dy >= 0.0f) {
                ly = dy / (r_m * stretch);
                width_scale = 1.0f - 0.40f * slab_smoothstep(0.0f, 1.0f, ly);
            } else {
                ly = dy / r_m;
            }
            if (fabsf(ly) >= 1.05f) continue;

            for (int dc = -dc_m; dc <= dc_m; dc++) {
                int cc = (c_cen + dc + ncols * 4) % ncols;
                float du = (((float)cc + 0.5f) / (float)ncols - d->u);
                if (du > 0.5f) du -= 1.0f;
                if (du < -0.5f) du += 1.0f;
                float dx = du * circ;
                float lx = dx / fmaxf(r_m * width_scale, 0.001f);
                float q2 = lx * lx + ly * ly;
                if (q2 >= 1.0f) continue;

                /* Steep-contact-angle spherical cap height h = peak * (1 - q^2)^0.62 */
                float omq = 1.0f - q2;
                float h = dome_peak * powf(omq, 0.62f);
                /* Exact analytical surface normal slope (dh/dx, dh/dy) */
                float slope_k = 1.24f * dome_peak * powf(fmaxf(omq, 0.025f), -0.38f);
                float gu = -lx * slope_k;
                float gv = -ly * slope_k / (dy >= 0.0f ? stretch : 1.0f);

                int idx = rr * SLAB_W + col0 + cc;
                if (h > lab->bead_h[idx]) {
                    /* Smooth max-blend when overlapping droplets coalesce */
                    float prev = lab->bead_h[idx];
                    float blend = prev > 1e-4f ? slab_clampf(h / (h + prev), 0.5f, 1.0f) : 1.0f;
                    lab->bead_h[idx]  = fminf(1.0f, h + prev * 0.18f);
                    lab->bead_gu[idx] = lab->bead_gu[idx] * (1.0f - blend) + gu * blend;
                    lab->bead_gv[idx] = lab->bead_gv[idx] * (1.0f - blend) + gv * blend;
                }
            }
        }
    }

    /* 2. Pack Eulerian saturation + film + Lagrangian 3D droplet domes into RGBA8 */
    for (int reg = 0; reg < 3; reg++) {
        int col0 = slab_region_col0(reg);
        int ncols = slab_region_cols(reg);
        for (int r = 0; r < SLAB_H; r++) {
            int rm = (r > 0) ? (r - 1) : 0;
            int rp = (r + 1 < SLAB_H) ? (r + 1) : (SLAB_H - 1);
            for (int c = 0; c < ncols; c++) {
                int cm = (c + ncols - 1) % ncols;
                int cp = (c + 1) % ncols;
                int idx  = r * SLAB_W + col0 + c;
                int idxl = r * SLAB_W + col0 + cm;
                int idxr = r * SLAB_W + col0 + cp;
                int idxd = rm * SLAB_W + col0 + c;
                int idxu = rp * SLAB_W + col0 + c;

                float s = slab_clampf(lab->sat[idx], 0.0f, 1.0f);
                float f = slab_clampf(lab->film[idx], 0.0f, 1.0f);
                float bh = slab_clampf(lab->bead_h[idx], 0.0f, 1.0f);

                /* Combine thin trailing film with plump 3D beaded droplets */
                float total_f = slab_clampf(fmaxf(f * 0.72f, bh) + fminf(f, bh) * 0.22f, 0.0f, 1.0f);
                float fgu = (lab->film[idxr] - lab->film[idxl]) * 2.6f;
                float fgv = (lab->film[idxu] - lab->film[idxd]) * 2.6f;
                float bw = slab_smoothstep(0.03f, 0.22f, bh);
                float gu = slab_clampf(fgu * (1.0f - bw) + lab->bead_gu[idx] * bw, -1.0f, 1.0f);
                float gv = slab_clampf(fgv * (1.0f - bw) + lab->bead_gv[idx] * bw, -1.0f, 1.0f);

                uint8_t *px = lab->rgba_tex + (size_t)idx * 4;
                px[0] = (uint8_t)(int)(s * 255.0f + 0.5f);
                px[1] = (uint8_t)(int)(total_f * 255.0f + 0.5f);
                px[2] = (uint8_t)(int)((gu * 0.5f + 0.5f) * 255.0f + 0.5f);
                px[3] = (uint8_t)(int)((gv * 0.5f + 0.5f) * 255.0f + 0.5f);
            }
        }
    }
    lab->tex_version++;
}

static void stocking_lab_set_bounds(StockingLab *lab, float y_foot, float y_hip, float y_top,
                                    float leg_x_hi, float leg_x_lo, float torso_r, int use_robin_curve)
{
    if (!lab) return;
    float h = fmaxf(y_top - y_foot, 0.50f);
    lab->bounds.y_foot = y_foot;
    lab->bounds.y_hip  = slab_clampf(y_hip, y_foot + h * 0.35f, y_foot + h * 0.72f);
    lab->bounds.y_top  = y_foot + h;
    lab->bounds.leg_x_hi = slab_clampf(leg_x_hi, 0.025f, 0.25f);
    lab->bounds.leg_x_lo = slab_clampf(leg_x_lo, 0.025f, 0.25f);
    lab->bounds.torso_r  = slab_clampf(torso_r, 0.05f, 0.35f);
    lab->bounds.use_robin_curve = use_robin_curve ? 1 : 0;
}

static void stocking_lab_set_leg_z(StockingLab *lab, float leg_z_hi, float leg_z_lo)
{
    if (!lab) return;
    lab->bounds.leg_z_hi = slab_clampf(leg_z_hi, -0.15f, 0.15f);
    lab->bounds.leg_z_lo = slab_clampf(leg_z_lo, -0.15f, 0.15f);
}

static void stocking_lab_set_scene_state(StockingLab *lab, int skirt_on,
                                         float mouth_open, const float mouth_pos[3])
{
    if (!lab) return;
    lab->skirt_on = skirt_on ? 1 : 0;
    lab->mouth_open = slab_clampf(mouth_open, 0.0f, 1.0f);
    if (mouth_pos) {
        lab->mouth_pos[0] = mouth_pos[0];
        lab->mouth_pos[1] = mouth_pos[1];
        lab->mouth_pos[2] = mouth_pos[2];
        if (!lab->mouth_posed_valid) {
            lab->mouth_posed[0] = mouth_pos[0];
            lab->mouth_posed[1] = mouth_pos[1];
            lab->mouth_posed[2] = mouth_pos[2];
        }
    }
}

static void stocking_lab_set_scene_state_ex(StockingLab *lab, int skirt_on,
                                            float mouth_open,
                                            const float mouth_rest[3],
                                            const float mouth_posed[3],
                                            const float head_axes[9])
{
    if (!lab) return;
    lab->skirt_on = skirt_on ? 1 : 0;
    lab->mouth_open = slab_clampf(mouth_open, 0.0f, 1.0f);
    if (mouth_rest) {
        lab->mouth_pos[0] = mouth_rest[0];
        lab->mouth_pos[1] = mouth_rest[1];
        lab->mouth_pos[2] = mouth_rest[2];
    }
    if (mouth_posed) {
        lab->mouth_posed[0] = mouth_posed[0];
        lab->mouth_posed[1] = mouth_posed[1];
        lab->mouth_posed[2] = mouth_posed[2];
        lab->mouth_posed_valid = 1;
    }
    if (head_axes) {
        memcpy(lab->head_axes, head_axes, sizeof(lab->head_axes));
    }
}

static void stocking_lab_set_zone_xforms(StockingLab *lab, const float xforms[SLAB_NUM_ZONES][16])
{
    if (!lab || !xforms) return;
    memcpy(lab->zone_xform, xforms, sizeof(lab->zone_xform));
    lab->zone_xform_valid = 1;
}

static void stocking_lab_dry(StockingLab *lab)
{
    if (!lab) return;
    memset(lab->absorbed, 0, sizeof(lab->absorbed));
    memset(lab->free_film, 0, sizeof(lab->free_film));
    memset(lab->sat, 0, sizeof(lab->sat));
    memset(lab->film, 0, sizeof(lab->film));
    memset(lab->drops, 0, sizeof(lab->drops));
    memset(lab->drops3d, 0, sizeof(lab->drops3d));
    memset(lab->air, 0, sizeof(lab->air));
    lab->n_active_drops = 0;
    lab->n_active_drops3d = 0;
    lab->n_active_air = 0;
    lab->mouth_wetness = 0.0f;
    lab->accum_dt = 0.0f;
    lab->rain_accum = 0.0f;
    lab->retained_ml = 0.0f;
    lab->injected_ml = 0.0f;
    lab->evaporated_ml = 0.0f;
    lab->active = lab->rain_enabled ? 1 : 0;
    lab->ubo_version++;
    stocking_lab_pack_texture(lab);
}

static void stocking_lab_init(StockingLab *lab)
{
    if (!lab) return;
    memset(lab, 0, sizeof(*lab));
    lab->params.flow            = 4.5f;
    lab->params.spread          = 0.032f;
    lab->params.viscosity       = 1.4f; /* Realistic fluid water flow default */
    lab->params.surface_tension = 1.0f;
    lab->params.absorption      = 1.0f;
    lab->params.evaporation     = 0.45f;
    lab->params.color[0]        = 1.0f;
    lab->params.color[1]        = 1.0f;
    lab->params.color[2]        = 1.0f;
    lab->params.opacity         = 0.07f;
    lab->skirt_on               = 1;
    lab->mouth_pos[0]           = 0.0f;
    lab->mouth_pos[1]           = 1.354f;
    lab->mouth_pos[2]           = 0.0655f;
    lab->mouth_posed[0]         = 0.0f;
    lab->mouth_posed[1]         = 1.354f;
    lab->mouth_posed[2]         = 0.0655f;
    lab->head_axes[0] = 1.0f; lab->head_axes[4] = 1.0f; lab->head_axes[8] = 1.0f;
    lab->y_skirt_hem            = 0.625f;
    lab->y_chin                 = 1.326f;
    lab->head_center[0] = 0.0f; lab->head_center[1] = 1.402f; lab->head_center[2] = -0.015f;
    lab->grav_dir[0]            = 0.0f;
    lab->grav_dir[1]            = -1.0f;
    lab->grav_dir[2]            = 0.0f;
    for (int z = 0; z < 4; z++) {
        lab->zone_grav[z][0] = 0.0f;
        lab->zone_grav[z][1] = -1.0f;
        lab->zone_grav[z][2] = 0.0f;
    }
    lab->zone_grav_valid        = 0;
    lab->rng_state              = 0x243F6A88u;
    stocking_lab_set_bounds(lab, 0.0f, 0.96f, 1.64f, 0.086f, 0.120f, 0.128f, 1);
    lab->ubo_version = 1;
    stocking_lab_pack_texture(lab);
}

static void stocking_lab_set_gravity(StockingLab *lab, float gx, float gy)
{
    if (!lab) return;
    /* Couple phone tilt (gx: lateral tilt, gy: pitch tilt) smoothly into 3D gravity vector */
    float tx = slab_clampf(gx, -1.5f, 1.5f) * 0.72f;
    float ty = -1.0f + slab_clampf(gy, -0.8f, 0.8f) * 0.28f;
    float tz = slab_clampf(gy, -1.2f, 1.2f) * 0.48f;
    if (ty > -0.25f) ty = -0.25f;
    float len = sqrtf(tx * tx + ty * ty + tz * tz);
    if (len > 1e-4f) {
        lab->grav_dir[0] = tx / len;
        lab->grav_dir[1] = ty / len;
        lab->grav_dir[2] = tz / len;
    } else {
        lab->grav_dir[0] = 0.0f; lab->grav_dir[1] = -1.0f; lab->grav_dir[2] = 0.0f;
    }
}

static void stocking_lab_set_zone_gravity(StockingLab *lab, const float zone_grav[4][3])
{
    if (!lab || !zone_grav) return;
    for (int z = 0; z < 4; z++) {
        float x = zone_grav[z][0], y = zone_grav[z][1], zz = zone_grav[z][2];
        float len = sqrtf(x * x + y * y + zz * zz);
        if (len > 1e-4f) {
            lab->zone_grav[z][0] = x / len;
            lab->zone_grav[z][1] = y / len;
            lab->zone_grav[z][2] = zz / len;
        } else {
            lab->zone_grav[z][0] = lab->grav_dir[0];
            lab->zone_grav[z][1] = lab->grav_dir[1];
            lab->zone_grav[z][2] = lab->grav_dir[2];
        }
    }
    lab->zone_grav_valid = 1;
}

static void stocking_lab_set_liquid(StockingLab *lab,
                                    float flow, float spread, float viscosity,
                                    float surface_tension, float absorption, float evaporation,
                                    float r, float g, float b, float opacity)
{
    if (!lab) return;
    lab->params.flow            = slab_clampf(flow, 0.2f, 60.0f);
    lab->params.spread          = slab_clampf(spread, 0.006f, 0.100f);
    lab->params.viscosity       = slab_clampf(viscosity, 1.0f, 8.0f);
    lab->params.surface_tension = slab_clampf(surface_tension, 0.3f, 1.5f);
    lab->params.absorption      = slab_clampf(absorption, 0.2f, 3.0f);
    lab->params.evaporation     = slab_clampf(evaporation, 0.0f, 3.0f);
    lab->params.color[0]        = slab_clampf(r, 0.0f, 1.0f);
    lab->params.color[1]        = slab_clampf(g, 0.0f, 1.0f);
    lab->params.color[2]        = slab_clampf(b, 0.0f, 1.0f);
    lab->params.opacity         = slab_clampf(opacity, 0.0f, 1.0f);
}

static void stocking_lab_set_sim_modes(StockingLab *lab, int rain_enabled, int slow_mo)
{
    if (!lab) return;
    lab->rain_enabled = rain_enabled ? 1 : 0;
    lab->slow_mo = slow_mo ? 1 : 0;
    if (lab->rain_enabled) lab->active = 1;
}

static inline void slab_spawn_drop3d(StockingLab *lab, uint8_t layer,
                                     const float pos[3], const float nrm[3],
                                     float mass, const float vel[3], uint8_t pinned)
{
    if (!lab) return;
    int slot = -1;
    float best_score = 1e9f;
    for (int i = 0; i < SLAB_MAX_GPU_DROPS; i++) {
        if (!lab->drops3d[i].active) { slot = i; break; }
        /* Recycle oldest/smallest pinned bead when full */
        float sc = lab->drops3d[i].mass - lab->drops3d[i].age * 1.4f + (lab->drops3d[i].pinned ? 0.0f : 6.0f);
        if (sc < best_score) { best_score = sc; slot = i; }
    }
    if (slot < 0) return;
    SlabDrop3D *d = &lab->drops3d[slot];
    d->active = 1;
    d->layer = layer;
    d->pinned = pinned;
    d->in_mouth = 0;
    d->bone_zone = slab_classify_bone_zone(&lab->bounds, layer, pos);
    d->pos[0] = pos[0]; d->pos[1] = pos[1]; d->pos[2] = pos[2];
    float nl = sqrtf(nrm[0]*nrm[0] + nrm[1]*nrm[1] + nrm[2]*nrm[2]);
    if (nl > 1e-5f) { d->nrm[0] = nrm[0]/nl; d->nrm[1] = nrm[1]/nl; d->nrm[2] = nrm[2]/nl; }
    else { d->nrm[0] = 0.0f; d->nrm[1] = 0.1f; d->nrm[2] = 1.0f; }
    d->vel[0] = vel ? vel[0] : 0.0f;
    d->vel[1] = vel ? vel[1] : 0.0f;
    d->vel[2] = vel ? vel[2] : 0.0f;
    /* Upward surface tangent vector for teardrop tail */
    float uy = 1.0f - d->nrm[1] * d->nrm[1];
    float ux = -d->nrm[0] * d->nrm[1], uz = -d->nrm[2] * d->nrm[1];
    float ul = sqrtf(ux*ux + uy*uy + uz*uz);
    if (ul > 0.08f) { d->tail_dir[0] = ux/ul; d->tail_dir[1] = uy/ul; d->tail_dir[2] = uz/ul; }
    else { d->tail_dir[0] = 0.0f; d->tail_dir[1] = 1.0f; d->tail_dir[2] = 0.0f; }
    d->tail_len = 0.0f;
    d->mass = slab_clampf(mass, 0.8f, 110.0f);
    d->radius = slab_clampf(slab_drop_radius_visc(d->mass, lab->params.surface_tension, lab->params.viscosity) * (layer == 2 ? 0.72f : 0.94f),
                            0.0020f, layer == 2 ? 0.0105f : 0.0165f);
    d->stretch = 1.0f;
    d->meander_ph = slab_randf(lab) * 6.28318530f;
    d->age = 0.0f;
    lab->ubo_version++;
}

/* Layer-aware impact splash:
 * surface_layer: 0 = leg/stocking, 1 = outer dress/skirt/torso, 2 = head/face/mouth */
static float stocking_lab_splash_surface_ex(StockingLab *lab,
                                            const float rest[3], const float rest_nrm[3],
                                            const float world_pos[3], const float world_nrm[3],
                                            int surface_layer, float volume_mul)
{
    if (!lab || !rest) return 0.0f;
    float vol = lab->params.flow * slab_clampf(volume_mul, 0.05f, 4.0f);
    if (vol <= 0.0f) return 0.0f;

    int force_outer = (surface_layer >= 1) ? 1 : 0;
    int reg = 0;
    float u0 = 0.5f, v0 = 0.5f;
    slab_rest_to_surface_uv_layer(&lab->bounds, rest, force_outer, &reg, &u0, &v0);
    int col0 = slab_region_col0(reg);
    int ncols = slab_region_cols(reg);
    float rad = slab_clampf(lab->params.spread, 0.008f, 0.100f) * (surface_layer == 2 ? 0.55f : 1.0f);
    float reg_h = (reg == 2) ? fmaxf(lab->bounds.y_top - lab->bounds.y_foot, 0.50f) : slab_region_height_m(&lab->bounds, reg);
    float circ = 6.28318530f * slab_region_radius_m(&lab->bounds, reg, v0);
    float cell_h = reg_h / (float)SLAB_H;
    float cell_w = circ / (float)ncols;

    float rot = sinf(rest[0] * 47.0f + rest[1] * 23.0f + rest[2] * 71.0f) * 2.2f;
    float cr = cosf(rot), sr = sinf(rot);
    float lobe_mix = slab_clampf((rad - 0.008f) / 0.012f, 0.0f, 1.0f);
    float cap_f = slab_film_cap_factor(lab->params.viscosity, lab->params.surface_tension);

    int r_center = (int)floorf(v0 * (float)SLAB_H);
    int c_center = (int)floorf(u0 * (float)ncols);
    int dr_max = (int)ceilf((rad * 1.45f) / fmaxf(cell_h, 0.001f)) + 1;
    int dc_max = (int)ceilf((rad * 1.45f) / fmaxf(cell_w, 0.001f)) + 1;
    if (dc_max > ncols / 2) dc_max = ncols / 2;

    float w_sum = 0.0f;
    for (int dr = -dr_max; dr <= dr_max; dr++) {
        int rr = r_center + dr;
        if (rr < 0 || rr >= SLAB_H) continue;
        float dy = ((float)rr + 0.5f - v0 * (float)SLAB_H) * cell_h;
        for (int dc = -dc_max; dc <= dc_max; dc++) {
            int cc = (c_center + dc + ncols * 4) % ncols;
            float dx = ((float)dc / (float)ncols) * circ;
            float d = sqrtf(dx * dx + dy * dy) / rad;
            if (d >= 1.25f) continue;
            float p_base = (d < 1.0f) ? (1.0f - d * d) * (1.0f - d * d) : 0.0f;
            float lx = dx / rad, ly = dy / rad;
            float vx = lx * cr - ly * sr;
            float vy = lx * sr + ly * cr;
            float o1 = fmaxf(0.0f, 1.0f - ((vx + 0.25f) * (vx + 0.25f) + (vy - 0.15f) * (vy - 0.15f)) / (0.65f * 0.65f));
            float o2 = fmaxf(0.0f, 1.0f - ((vx - 0.45f) * (vx - 0.45f) + (vy + 0.16f) * (vy + 0.16f)) / (0.46f * 0.46f));
            float o3 = fmaxf(0.0f, 1.0f - ((vx + 0.14f) * (vx + 0.14f) + (vy + 0.52f) * (vy + 0.52f)) / (0.40f * 0.40f));
            float z = p_base * (1.0f - lobe_mix)
                    + lobe_mix * (0.12f * p_base + powf(o1, 0.8f) + 0.80f * powf(o2, 0.8f) + 0.35f * powf(o3, 0.8f));
            if (z > 1e-4f) {
                lab->tmp_f[rr * SLAB_W + col0 + cc] = z;
                w_sum += z;
            }
        }
    }

    float deposited = 0.0f;
    if (w_sum > 1e-6f) {
        float total_units = vol * 2.10f;
        for (int dr = -dr_max; dr <= dr_max; dr++) {
            int rr = r_center + dr;
            if (rr < 0 || rr >= SLAB_H) continue;
            for (int dc = -dc_max; dc <= dc_max; dc++) {
                int cc = (c_center + dc + ncols * 4) % ncols;
                int idx = rr * SLAB_W + col0 + cc;
                float w = lab->tmp_f[idx];
                if (w <= 0.0f) continue;
                lab->tmp_f[idx] = 0.0f;
                float add = total_units * (w / w_sum) * (float)(dr_max + dc_max + 2) * 0.42f;
                float abs_add = fminf(add * 0.42f, fmaxf(0.0f, 1.0f - lab->absorbed[idx]));
                lab->absorbed[idx] += abs_add;
                float free_add = fminf((add - abs_add) * 0.30f, fmaxf(0.0f, cap_f * 0.65f - lab->free_film[idx]));
                lab->free_film[idx] += free_add;
                lab->sat[idx] = slab_clampf(lab->absorbed[idx], 0.0f, 1.0f);
                lab->film[idx] = slab_clampf(lab->free_film[idx] / fmaxf(cap_f, 0.16f), 0.0f, 1.0f);
                deposited += abs_add + free_add;
            }
        }
    } else {
        memset(lab->tmp_f, 0, sizeof(lab->tmp_f));
    }

    /* Spawn discrete Lagrangian surface beads: 3..7 heavy mobile runners + 6..14 pinned satellite beads */
    int n_runners = (int)slab_clampf(3.0f + vol * 0.55f, 2.0f, 7.0f);
    int n_sats    = (int)slab_clampf(6.0f + vol * 0.95f, 4.0f, 14.0f);
    float du_rad = rad / fmaxf(circ, 0.08f);
    float dv_rad = rad / fmaxf(reg_h, 0.20f);
    for (int k = 0; k < n_runners; k++) {
        float ang = (float)k * (6.28318530f / (float)n_runners) + slab_randf(lab) * 1.1f;
        float r_fr = 0.15f + slab_randf(lab) * 0.72f;
        float du = cosf(ang) * du_rad * r_fr;
        float dv = sinf(ang) * dv_rad * r_fr - dv_rad * 0.20f;
        float m = (10.0f + slab_randf(lab) * 14.0f) * slab_clampf(0.55f + vol * 0.14f, 0.6f, 2.4f);
        float v_init = -(0.03f + slab_randf(lab) * 0.06f) / powf(lab->params.viscosity, 0.6f);
        slab_spawn_surface_drop(lab, reg, u0 + du, v0 + dv, m, (slab_randf(lab) - 0.5f) * 0.028f, v_init, 0);
    }
    for (int k = 0; k < n_sats; k++) {
        float ang = slab_randf(lab) * 6.28318530f;
        float r_fr = 0.35f + slab_randf(lab) * 1.05f;
        float du = cosf(ang) * du_rad * r_fr;
        float dv = sinf(ang) * dv_rad * r_fr;
        float m = 1.4f + slab_randf(lab) * 4.8f;
        slab_spawn_surface_drop(lab, reg, u0 + du, v0 + dv, m, 0.0f, 0.0f, 1);
    }

    /* Spawn 3D ballistic splash crown particles flying off the impact point */
    float wp[3], wn[3];
    if (world_pos) { wp[0] = world_pos[0]; wp[1] = world_pos[1]; wp[2] = world_pos[2]; }
    else slab_surface_uv_to_pos(&lab->bounds, reg, u0, v0, wp);
    if (world_nrm) { wn[0] = world_nrm[0]; wn[1] = world_nrm[1]; wn[2] = world_nrm[2]; }
    else { wn[0] = 0.0f; wn[1] = 0.15f; wn[2] = 1.0f; }
    float nl = sqrtf(wn[0] * wn[0] + wn[1] * wn[1] + wn[2] * wn[2]);
    if (nl > 1e-5f) { wn[0] /= nl; wn[1] /= nl; wn[2] /= nl; }
    else { wn[0] = 0.0f; wn[1] = 0.0f; wn[2] = 1.0f; }

    /* Tangent basis around impact normal for radial crown spray */
    float t1[3] = { -wn[2], 0.0f, wn[0] };
    float t1l = sqrtf(t1[0] * t1[0] + t1[2] * t1[2]);
    if (t1l < 1e-4f) { t1[0] = 1.0f; t1[1] = 0.0f; t1[2] = 0.0f; }
    else { t1[0] /= t1l; t1[2] /= t1l; }
    float t2[3] = {
        wn[1] * t1[2] - wn[2] * t1[1],
        wn[2] * t1[0] - wn[0] * t1[2],
        wn[0] * t1[1] - wn[1] * t1[0]
    };
    int n_air = (int)slab_clampf(6.0f + vol * 1.4f, 4.0f, 16.0f);
    float spd_scale = 1.0f / powf(lab->params.viscosity, 0.35f);
    for (int k = 0; k < n_air; k++) {
        float ang = (float)k * (6.28318530f / (float)n_air) + slab_randf(lab) * 0.45f;
        float ca = cosf(ang), sa = sinf(ang);
        float sp_n = (0.28f + slab_randf(lab) * 0.52f) * spd_scale;
        float sp_t = (0.32f + slab_randf(lab) * 0.68f) * spd_scale;
        float p0[3] = {
            wp[0] + wn[0] * 0.004f + (t1[0] * ca + t2[0] * sa) * 0.005f,
            wp[1] + wn[1] * 0.004f + (t1[1] * ca + t2[1] * sa) * 0.005f,
            wp[2] + wn[2] * 0.004f + (t1[2] * ca + t2[2] * sa) * 0.005f
        };
        float v_air[3] = {
            wn[0] * sp_n + (t1[0] * ca + t2[0] * sa) * sp_t,
            wn[1] * sp_n + (t1[1] * ca + t2[1] * sa) * sp_t + 0.25f * spd_scale,
            wn[2] * sp_n + (t1[2] * ca + t2[2] * sa) * sp_t
        };
        float ar = 0.0020f + slab_randf(lab) * 0.0026f;
        slab_spawn_air_drop(lab, 0, p0, v_air, ar, 0.42f + slab_randf(lab) * 0.38f);
    }

    /* Build REST-space surface normal & tangent basis strictly for REST-space SlabDrop3D */
    float rn[3];
    if (rest_nrm) { rn[0] = rest_nrm[0]; rn[1] = rest_nrm[1]; rn[2] = rest_nrm[2]; }
    else { rn[0] = wn[0]; rn[1] = wn[1]; rn[2] = wn[2]; }
    float rnl = sqrtf(rn[0]*rn[0] + rn[1]*rn[1] + rn[2]*rn[2]);
    if (rnl > 1e-5f) { rn[0] /= rnl; rn[1] /= rnl; rn[2] /= rnl; }
    else { rn[0] = 0.0f; rn[1] = 0.10f; rn[2] = 0.995f; }
    float rt1[3] = { -rn[2], 0.0f, rn[0] };
    float rt1l = sqrtf(rt1[0]*rt1[0] + rt1[2]*rt1[2]);
    if (rt1l < 1e-4f) { rt1[0] = 1.0f; rt1[1] = 0.0f; rt1[2] = 0.0f; }
    else { rt1[0] /= rt1l; rt1[2] /= rt1l; }
    float rt2[3] = {
        rn[1]*rt1[2] - rn[2]*rt1[1],
        rn[2]*rt1[0] - rn[0]*rt1[2],
        rn[0]*rt1[1] - rn[1]*rt1[0]
    };

    /* Spawn rich multi-scale infinite-resolution 3D analytical GPU surface droplets in REST space */
    int n3d_run = (int)slab_clampf(4.0f + vol * 0.55f, 3.0f, 8.0f);
    int n3d_sat = (int)slab_clampf(5.0f + vol * 0.70f, 4.0f, 10.0f);
    float scatter_r = rad * (surface_layer == 2 ? 0.55f : 0.88f);
    float vn_sp = slab_clampf((lab->params.viscosity - 1.0f) / 7.0f, 0.0f, 1.0f);
    for (int k = 0; k < n3d_run; k++) {
        float ang = (float)k * (6.28318530f / (float)n3d_run) + slab_randf(lab) * 0.9f;
        float rr = scatter_r * (0.10f + slab_randf(lab) * 0.62f);
        float ca = cosf(ang), sa = sinf(ang);
        float dp[3] = {
            rest[0] + (rt1[0]*ca + rt2[0]*sa) * rr,
            rest[1] + (rt1[1]*ca + rt2[1]*sa) * rr,
            rest[2] + (rt1[2]*ca + rt2[2]*sa) * rr
        };
        /* Viscous splashes produce plumper coalescing beads so heavy drops creep instead of freezing */
        float m = ((surface_layer == 2 ? 5.2f : 12.0f) + slab_randf(lab) * (surface_layer == 2 ? 8.5f : 16.0f)) * (1.0f + 0.35f * vn_sp);
        float v0_3[3] = { 0.0f, -(0.024f + slab_randf(lab) * 0.040f) * expf(-3.2f * vn_sp), 0.0f };
        slab_spawn_drop3d(lab, (uint8_t)surface_layer, dp, rn, m, v0_3, 0);
    }
    for (int k = 0; k < n3d_sat; k++) {
        float ang = slab_randf(lab) * 6.28318530f;
        float rr = scatter_r * (0.28f + slab_randf(lab) * 1.05f);
        float ca = cosf(ang), sa = sinf(ang);
        float dp[3] = {
            rest[0] + (rt1[0]*ca + rt2[0]*sa) * rr,
            rest[1] + (rt1[1]*ca + rt2[1]*sa) * rr,
            rest[2] + (rt1[2]*ca + rt2[2]*sa) * rr
        };
        float m = (surface_layer == 2 ? 1.0f : 1.8f) + slab_randf(lab) * 3.8f;
        slab_spawn_drop3d(lab, (uint8_t)surface_layer, dp, rn, m, NULL, 1);
    }
    /* Open-mouth splash cavity intake: wet inner mouth & lower lip immediately when splashed near open mouth */
    if (surface_layer == 2 && lab->mouth_open > 0.12f) {
        float dxm = rest[0] - lab->mouth_pos[0];
        float dym = rest[1] - lab->mouth_pos[1];
        float dzm = rest[2] - lab->mouth_pos[2];
        if (dxm*dxm + dym*dym + dzm*dzm < 0.085f * 0.085f) {
            lab->mouth_wetness = slab_clampf(lab->mouth_wetness + 0.55f * lab->mouth_open, 0.0f, 1.0f);
            for (int lm = 0; lm < 2; lm++) {
                float lip_p[3] = { lab->mouth_pos[0] + (lm == 0 ? -0.006f : 0.007f) + (slab_randf(lab) - 0.5f) * 0.006f,
                                   lab->mouth_pos[1] - 0.007f - lm * 0.004f, lab->mouth_pos[2] + 0.004f };
                float lip_n[3] = { 0.0f, -0.08f, 1.0f };
                float lip_v[3] = { 0.0f, -(0.010f + 0.008f * lm) / powf(lab->params.viscosity, 0.6f), 0.0f };
                slab_spawn_drop3d(lab, 2, lip_p, lip_n, 7.5f + lm * 3.0f, lip_v, 0);
            }
        }
    }

    lab->injected_ml += vol;
    lab->retained_ml += deposited * 0.0012f + vol * 0.12f;
    lab->active = 1;
    lab->ubo_version++;
    stocking_lab_pack_texture(lab);
    return deposited > 0.0f ? deposited : vol * 0.2f;
}

static inline float stocking_lab_splash_surface(StockingLab *lab, const float rest[3],
                                                const float world_pos[3], const float world_nrm[3],
                                                int surface_layer, float volume_mul)
{
    return stocking_lab_splash_surface_ex(lab, rest, world_nrm, world_pos, world_nrm, surface_layer, volume_mul);
}

static float stocking_lab_splash_world_ex(StockingLab *lab, const float rest[3], const float rest_nrm[3],
                                          const float world_pos[3], const float world_nrm[3],
                                          float volume_mul)
{
    if (!lab || !rest) return 0.0f;
    float y_neck = lab->bounds.y_hip + (lab->bounds.y_top - lab->bounds.y_hip) * 0.54f;
    int layer = 0;
    if (rest[1] >= y_neck) {
        layer = 2; /* Head / Face / Mouth */
    } else if (rest[1] > lab->bounds.y_hip) {
        layer = 1; /* Upper torso / bodice */
    } else if (lab->skirt_on) {
        float cx, cz;
        int leg = (rest[0] >= 0.0f) ? 1 : 0;
        slab_leg_center_xz_b(&lab->bounds, rest[1], &cx, &cz);
        float dx = rest[0] - (leg ? cx : -cx), dz = rest[2] - cz;
        float r_leg = sqrtf(dx*dx + dz*dz);
        float y_hem = lab->has_profile ? lab->y_skirt_hem : (lab->bounds.y_foot + (lab->bounds.y_hip - lab->bounds.y_foot) * 0.62f);
        if (rest[1] >= y_hem && r_leg > 0.105f) layer = 1; /* Outer flared skirt surface! */
    }
    return stocking_lab_splash_surface_ex(lab, rest, rest_nrm, world_pos, world_nrm, layer, volume_mul);
}

static inline float stocking_lab_splash_world(StockingLab *lab, const float rest[3],
                                              const float world_pos[3], const float world_nrm[3],
                                              float volume_mul)
{
    return stocking_lab_splash_world_ex(lab, rest, world_nrm, world_pos, world_nrm, volume_mul);
}

static inline float stocking_lab_splash(StockingLab *lab, const float rest[3], float volume_mul)
{
    return stocking_lab_splash_world(lab, rest, NULL, NULL, volume_mul);
}

/* One-tap showcase splash burst adapted automatically to current model's bounding box */
static void stocking_lab_splash_demo(StockingLab *lab)
{
    if (!lab) return;
    float yf = lab->bounds.y_foot;
    float yh = lab->bounds.y_hip;
    float yt = lab->bounds.y_top;
    float lh = fmaxf(yh - yf, 0.30f);
    float th = fmaxf(yt - yh, 0.30f);
    float lx = lab->bounds.use_robin_curve ? 0.088f : lab->bounds.leg_x_hi;
    float lr = slab_region_radius_m(&lab->bounds, 1, 0.68f);
    float tr = lab->bounds.torso_r > 0.04f ? lab->bounds.torso_r : 0.12f;

    const float n_fwd[3] = { 0.0f, 0.10f, 1.0f };
    const float p1[3] = {  lx + 0.008f, yf + lh * 0.42f, lr * 0.85f }; /* Left shin/knee */
    const float p2[3] = { -lx - 0.010f, yf + lh * 0.34f, lr * 0.78f }; /* Right shin */
    const float p3[3] = { -0.025f,      yh + th * 0.24f, tr * 0.92f }; /* Upper chest / bodice -> flows onto outer skirt */
    stocking_lab_splash_surface(lab, p1, p1, n_fwd, 0, 1.15f);
    stocking_lab_splash_surface(lab, p2, p2, n_fwd, 0, 1.05f);
    stocking_lab_splash_surface(lab, p3, p3, n_fwd, 1, 1.10f);
    if (!lab->skirt_on) {
        const float p_th[3] = { lx + 0.006f, yf + lh * 0.68f, lr * 0.92f };
        stocking_lab_splash_surface(lab, p_th, p_th, n_fwd, 0, 1.15f);
    } else {
        /* Outer flared skirt front panel showcase */
        const float p_sk[3] = { 0.045f, yf + lh * 0.80f, 0.205f };
        const float n_sk[3] = { 0.18f, 0.36f, 0.91f };
        stocking_lab_splash_surface(lab, p_sk, p_sk, n_sk, 1, 1.05f);
    }
}

/* Fixed-timestep 60 Hz Hybrid Eulerian-Lagrangian Fluid + Droplet + 3D Particle step */
static int stocking_lab_step(StockingLab *lab, float dt)
{
    if (!lab || (!lab->active && !lab->rain_enabled) || dt <= 0.0f) return 0;
    float eff_dt = dt * (lab->slow_mo ? 0.25f : 1.0f);
    const float Da = 1.0f / 60.0f;
    lab->accum_dt = fminf(lab->accum_dt + eff_dt, Da * 4.0f);
    int changed = 0;

    float visc = slab_clampf(lab->params.viscosity, 1.0f, 8.0f);
    float st   = slab_clampf(lab->params.surface_tension, 0.3f, 1.5f);
    float absp = slab_clampf(lab->params.absorption, 0.2f, 3.0f);
    float evap = slab_clampf(lab->params.evaporation, 0.0f, 3.0f);
    float cap_f = slab_film_cap_factor(visc, st);

    /* Eulerian rates per 60 Hz substep */
    float k_abs    = 1.0f - expf(-Da * 3.2f * absp / visc);
    float diff_u   = slab_clampf(Da * 0.14f * st * absp / visc, 0.0f, 0.14f);
    float diff_v   = slab_clampf(diff_u * 2.40f, 0.0f, 0.20f);
    float spread_f = slab_clampf(Da * 0.16f / (visc * fmaxf(st, 0.3f)), 0.0f, 0.14f);
    float grav_f   = slab_clampf(Da * 2.20f / (powf(visc, 0.85f) * powf(fmaxf(visc / 1.4f, 1.0f), 0.8f) * (0.65f + 0.35f * st)), 0.0f, 0.45f);
    float hold_thr = 0.065f * st;
    float dry_free = 1.0f - expf(-Da * 0.024f * evap);
    float dry_abs  = 1.0f - expf(-Da * 0.014f * evap);

    while (lab->accum_dt + 1e-6f >= Da) {
        lab->accum_dt -= Da;

        /* 0. Continuous Drizzle / Rain spawner */
        if (lab->rain_enabled) {
            lab->rain_accum += Da * 9.5f;
            while (lab->rain_accum >= 1.0f) {
                lab->rain_accum -= 1.0f;
                int reg = (slab_randf(lab) < 0.72f) ? (slab_randf(lab) < 0.5f ? 0 : 1) : 2;
                if (lab->bounds.use_robin_curve && reg == 2 && slab_randf(lab) < 0.5f) {
                    reg = slab_randf(lab) < 0.5f ? 0 : 1;
                }
                /* Bias azimuth toward front-facing half so user sees lively rivulets immediately */
                float u_r = 0.58f + slab_randf(lab) * 0.34f;
                if (slab_randf(lab) < 0.22f) u_r = slab_randf(lab);
                float v_r = (reg < 2) ? (0.38f + slab_randf(lab) * 0.54f) : (0.15f + slab_randf(lab) * 0.60f);
                float m_r = 3.2f + slab_randf(lab) * 6.8f;
                slab_spawn_surface_drop(lab, reg, u_r, v_r, m_r, 0.0f, -0.015f, 1);

                /* Deposit small capillary spot on impact */
                int col0 = slab_region_col0(reg), ncols = slab_region_cols(reg);
                int rr = slab_clampf(v_r * (float)SLAB_H, 0.0f, (float)(SLAB_H - 1));
                int cc = ((int)floorf(u_r * (float)ncols) + ncols) % ncols;
                int idx = rr * SLAB_W + col0 + cc;
                lab->absorbed[idx] = fminf(1.0f, lab->absorbed[idx] + 0.32f);
                lab->free_film[idx] = fminf(cap_f, lab->free_film[idx] + 0.14f);

                /* Spawn matching 3D analytical surface bead + airborne rain streak */
                float rp[3];
                slab_surface_uv_to_pos(&lab->bounds, reg, u_r, v_r, rp);
                float rn[3] = { rp[0], 0.14f, rp[2] };
                if (reg < 2) {
                    float cx_r, cz_r;
                    slab_leg_center_xz_b(&lab->bounds, rp[1], &cx_r, &cz_r);
                    rn[0] = rp[0] - (reg == 1 ? cx_r : -cx_r);
                    rn[2] = rp[2] - cz_r;
                }
                uint8_t dlayer = (reg < 2) ? 0 : ((rp[1] > lab->bounds.y_hip + (lab->bounds.y_top - lab->bounds.y_hip) * 0.56f) ? 2 : 1);
                slab_spawn_drop3d(lab, dlayer, rp, rn, m_r * 1.15f, NULL, m_r < 5.5f ? 1 : 0);
                rp[1] += 0.06f + slab_randf(lab) * 0.06f; /* short impact streak: never floats away from the surface */
                float rv[3] = { (slab_randf(lab) - 0.5f) * 0.06f, -1.65f - slab_randf(lab) * 0.55f, (slab_randf(lab) - 0.5f) * 0.06f };
                slab_spawn_air_drop(lab, 2, rp, rv, 0.0020f, 0.07f);
                lab->active = 1;
                changed = 1;
            }
        }

        /* 1. Step Lagrangian surface droplets (Furmidge hysteresis + Stokes drag + meandering + wet trail) */
        int active_drops = 0;
        for (int i = 0; i < SLAB_MAX_DROPS; i++) {
            SlabDroplet *d = &lab->drops[i];
            if (!d->active) continue;
            d->age += Da;
            d->wobble *= expf(-Da * 7.5f);

            int reg = d->region;
            int col0 = slab_region_col0(reg);
            int ncols = slab_region_cols(reg);
            float reg_h = slab_region_height_m(&lab->bounds, reg);
            float circ = 6.28318530f * slab_region_radius_m(&lab->bounds, reg, d->v);
            int rr = (int)slab_clampf(d->v * (float)SLAB_H, 0.0f, (float)(SLAB_H - 1));
            int cc = ((int)floorf(d->u * (float)ncols) + ncols * 4) % ncols;
            int c_l = (cc + ncols - 1) % ncols;
            int c_r = (cc + 1) % ncols;
            int idx = rr * SLAB_W + col0 + cc;
            float local_sat = lab->absorbed[idx];

            /* Wet-track slip reduction: pre-wetted paths have up to 62% lower contact-angle hysteresis */
            float slip = 1.0f - 0.62f * slab_clampf(local_sat, 0.0f, 1.0f);
            float m_crit = (3.4f + 4.8f * st) * slip * (0.68f + 0.32f * slab_clampf(visc / 3.5f, 0.25f, 2.2f)) * powf(fmaxf(visc / 1.4f, 1.0f), 0.95f);
            d->radius = slab_drop_radius_from_mass(d->mass, st);

            if (d->pinned) {
                d->vu = 0.0f;
                d->vv = 0.0f;
                d->stretch += (1.0f - d->stretch) * fminf(Da * 10.0f, 1.0f);
                if (d->mass > m_crit) {
                    d->pinned = 0;
                    d->vv = -0.022f / powf(visc, 0.55f);
                }
            } else {
                /* Gravity vs dynamic pinning + Stokes/lubrication viscous drag + gyroscope tilt */
                float g_tan = 8.85f * fmaxf(-lab->grav_dir[1], 0.35f); /* m/s^2 effective tangential gravity along limb/torso */
                float excess = 1.0f - (m_crit * 0.52f) / fmaxf(d->mass, 0.2f);
                float drag = (3.6f * powf(visc, 1.22f) * powf(fmaxf(visc / 1.4f, 1.0f), 0.7f)) / fmaxf(d->radius * 100.0f, 0.24f);
                float av = -g_tan * slab_clampf(excess, -0.35f, 1.0f) - drag * d->vv;

                /* Organic meandering + gentle capillary attraction + lateral gyroscope tilt */
                float sat_grad = lab->absorbed[rr * SLAB_W + col0 + c_r] - lab->absorbed[rr * SLAB_W + col0 + c_l];
                float spd = fabsf(d->vv);
                float g_lat = lab->grav_dir[0] * 4.8f * slab_clampf(excess, 0.0f, 1.0f);
                float au = sinf(d->v * reg_h * d->meander_frq + d->meander_ph) * 0.55f * fminf(spd * 4.0f, 1.0f)
                         + sat_grad * 0.32f + g_lat - (drag * 1.25f) * d->vu;

                d->vv = slab_clampf(d->vv + av * Da, -0.58f / powf(visc, 0.55f) * powf(fminf(1.4f / visc, 1.0f), 1.4f), 0.02f);
                d->vu = slab_clampf(d->vu + au * Da, -0.24f, 0.24f);

                d->v += (d->vv * Da) / fmaxf(reg_h, 0.20f);
                d->u += (d->vu * Da) / fmaxf(circ, 0.08f);
                d->u -= floorf(d->u);

                /* Elongate into teardrop proportional to velocity */
                float target_stretch = 1.0f + slab_clampf(fabsf(d->vv) * (6.2f + 1.6f * visc), 0.0f, 2.35f);
                d->stretch += (target_stretch - d->stretch) * fminf(Da * 12.0f, 1.0f);

                /* Deposit glistening wet capillary trail + thin film along wake */
                float dist_m = sqrtf(d->vu * d->vu + d->vv * d->vv) * Da;
                if (dist_m > 1e-5f) {
                    int nrr = (int)slab_clampf(d->v * (float)SLAB_H, 0.0f, (float)(SLAB_H - 1));
                    int ncc = ((int)floorf(d->u * (float)ncols) + ncols * 4) % ncols;
                    int nidx = nrr * SLAB_W + col0 + ncc;
                    float trail_add = slab_clampf(dist_m * (24.0f + 12.0f * absp), 0.0f, 0.35f);
                    lab->absorbed[nidx] = fminf(1.0f, lab->absorbed[nidx] + trail_add * 0.85f);
                    lab->free_film[nidx] = fminf(cap_f, lab->free_film[nidx] + trail_add * 0.38f * cap_f);
                    /* Shed trail mass */
                    d->mass -= dist_m * (12.0f + 14.0f * absp) * (0.45f + 0.55f * (1.0f - local_sat));
                }

                /* Re-pin if droplet thinned below threshold & slowed down */
                if (d->mass < m_crit * 0.72f && fabsf(d->vv) < 0.020f) {
                    d->pinned = 1;
                    d->vu = 0.0f;
                    d->vv = 0.0f;
                }
            }

            /* Slow evaporation of stationary/moving droplets */
            if (evap > 1e-4f) {
                d->mass -= Da * 0.14f * evap * (0.4f + 0.6f * (d->radius * 100.0f));
            }
            if (d->mass < 0.35f) {
                d->active = 0;
                changed = 1;
                continue;
            }

            /* Region boundary transitions: Torso -> Legs, Leg bottom -> 3D falling drip! */
            if (d->v < 0.015f) {
                if (reg == 2) {
                    /* Transfer smoothly from torso waist onto Left or Right leg */
                    float ang = (d->u - 0.5f) * 6.28318530f;
                    int next_leg = (cosf(ang) >= 0.0f) ? 1 : 0;
                    d->region = (uint8_t)next_leg;
                    d->v = 0.965f;
                    d->u = 0.5f + sinf(ang) * 0.24f;
                    d->u -= floorf(d->u);
                } else {
                    /* Detach from ankle/hem into free-falling 3D drip particle */
                    float dp[3];
                    slab_surface_uv_to_pos(&lab->bounds, reg, d->u, 0.02f, dp);
                    float dv_air[3] = { d->vu * 0.35f, fminf(d->vv, -0.18f), 0.02f };
                    slab_spawn_air_drop(lab, 1, dp, dv_air, fminf(d->radius * 0.72f, 0.0055f), 0.75f);
                    d->active = 0;
                    changed = 1;
                    continue;
                }
            } else if (d->v > 0.985f) {
                d->v = 0.985f;
                if (d->vv > 0.0f) d->vv = 0.0f;
            }

            active_drops++;
            changed = 1;
        }

        /* 2. Pairwise droplet coalescence (merging creates sudden realistic bursts of sliding flow!) */
        for (int i = 0; i < SLAB_MAX_DROPS; i++) {
            SlabDroplet *a = &lab->drops[i];
            if (!a->active) continue;
            float reg_h = slab_region_height_m(&lab->bounds, a->region);
            float circ = 6.28318530f * slab_region_radius_m(&lab->bounds, a->region, a->v);
            for (int j = i + 1; j < SLAB_MAX_DROPS; j++) {
                SlabDroplet *b = &lab->drops[j];
                if (!b->active || b->region != a->region) continue;
                float du = b->u - a->u;
                if (du > 0.5f) du -= 1.0f;
                if (du < -0.5f) du += 1.0f;
                float dx = du * circ;
                float dy = (b->v - a->v) * reg_h;
                float mr = (a->radius + b->radius) * 0.92f;
                if (dx * dx + dy * dy < mr * mr) {
                    float m_tot = fminf(a->mass + b->mass, 95.0f);
                    float inv = 1.0f / fmaxf(m_tot, 1e-4f);
                    a->u = a->u + du * (b->mass * inv);
                    a->u -= floorf(a->u);
                    a->v = a->v + (b->v - a->v) * (b->mass * inv);
                    a->vu = (a->vu * a->mass + b->vu * b->mass) * inv;
                    a->vv = (a->vv * a->mass + b->vv * b->mass) * inv;
                    a->mass = m_tot;
                    a->radius = slab_drop_radius_from_mass(m_tot, st);
                    a->wobble = 1.0f;
                    if (!b->pinned) a->pinned = 0;
                    b->active = 0;
                    active_drops--;
                    changed = 1;
                }
            }
        }
        lab->n_active_drops = active_drops;

        /* 3. Step 3D ballistic airborne splash & falling drip particles */
        int active_air = 0;
        for (int i = 0; i < SLAB_MAX_AIR; i++) {
            SlabAirDrop *a = &lab->air[i];
            if (!a->active) continue;
            a->life -= Da;
            if (a->life <= 0.0f) { a->active = 0; changed = 1; continue; }
            a->vel[0] += 9.81f * lab->grav_dir[0] * Da;
            a->vel[1] += 9.81f * lab->grav_dir[1] * Da;
            a->vel[2] += 9.81f * lab->grav_dir[2] * Da;
            a->pos[0] += a->vel[0] * Da;
            a->pos[1] += a->vel[1] * Da;
            a->pos[2] += a->vel[2] * Da;
            if (a->pos[1] < lab->bounds.y_foot - 0.02f) {
                a->active = 0;
                changed = 1;
                continue;
            }
            active_air++;
            changed = 1;
        }
        lab->n_active_air = active_air;

        /* 4. Eulerian capillary uptake + anisotropic wicking + thin-film gravity flow */
        for (int i = 0; i < SLAB_N; i++) {
            float f = lab->free_film[i];
            float a = lab->absorbed[i];
            if (f > 1e-6f && a < 1.0f) {
                float room = 1.0f - a;
                float take = fminf(room, f * k_abs * (0.35f + 0.65f * room));
                lab->free_film[i] = f - take;
                lab->absorbed[i]  = a + take;
            }
            lab->tmp_a[i] = lab->absorbed[i];
            lab->tmp_f[i] = lab->free_film[i];
        }

        for (int reg = 0; reg < 3; reg++) {
            int col0 = slab_region_col0(reg);
            int ncols = slab_region_cols(reg);
            for (int r = 0; r < SLAB_H; r++) {
                int rm = (r > 0) ? (r - 1) : 0;
                int rp = (r + 1 < SLAB_H) ? (r + 1) : (SLAB_H - 1);
                for (int c = 0; c < ncols; c++) {
                    int cm = (c + ncols - 1) % ncols;
                    int cp = (c + 1) % ncols;
                    int idx  = r * SLAB_W + col0 + c;
                    int idxl = r * SLAB_W + col0 + cm;
                    int idxr = r * SLAB_W + col0 + cp;
                    int idxd = rm * SLAB_W + col0 + c;
                    int idxu = rp * SLAB_W + col0 + c;

                    float a0 = lab->absorbed[idx];
                    float f0 = lab->free_film[idx];
                    if (a0 <= 1e-6f && f0 <= 1e-6f &&
                        lab->absorbed[idxl] <= 1e-6f && lab->absorbed[idxr] <= 1e-6f &&
                        lab->absorbed[idxd] <= 1e-6f && lab->absorbed[idxu] <= 1e-6f &&
                        lab->free_film[idxl] <= 1e-6f && lab->free_film[idxr] <= 1e-6f &&
                        lab->free_film[idxu] <= 1e-6f) {
                        continue;
                    }

                    float da = diff_u * (lab->absorbed[idxl] + lab->absorbed[idxr] - 2.0f * a0)
                             + diff_v * (lab->absorbed[idxd] + lab->absorbed[idxu] - 2.0f * a0);
                    float na = slab_clampf(a0 + da, 0.0f, 1.0f);

                    float df_lat = spread_f * (lab->free_film[idxl] + lab->free_film[idxr] - 2.0f * f0);
                    float f_above = (r + 1 < SLAB_H) ? lab->free_film[idxu] : 0.0f;
                    float ex_above = fmaxf(0.0f, f_above - hold_thr);
                    float ex_self  = fmaxf(0.0f, f0 - hold_thr);
                    float inflow  = (r + 1 < SLAB_H) ? (ex_above * grav_f * sqrtf(slab_clampf(ex_above * 2.5f, 0.0f, 1.0f))) : 0.0f;
                    float outflow = (r > 0)          ? (ex_self  * grav_f * sqrtf(slab_clampf(ex_self  * 2.5f, 0.0f, 1.0f))) : (f0 * 0.22f);
                    float nf = slab_clampf(f0 + df_lat + inflow - outflow, 0.0f, cap_f * 1.15f);

                    lab->tmp_a[idx] = na;
                    lab->tmp_f[idx] = nf;
                }
            }
        }

        /* 3b. Step 64 3D analytical surface droplets (True-Mesh Conformal Profile + Monotonic Viscous Rheology) */
        int active_drops3d = 0;
        {
            float yf = lab->bounds.y_foot, yh = lab->bounds.y_hip, yt = lab->bounds.y_top;
            float lh = fmaxf(yh - yf, 0.25f);
            float th = fmaxf(yt - yh, 0.25f);
            float y_neck = yh + th * 0.54f;
            float y_hem = lab->has_profile ? lab->y_skirt_hem : (yf + lh * 0.62f);
            float y_chin = lab->has_profile ? lab->y_chin : (lab->mouth_pos[1] - 0.032f);
            float mx = lab->mouth_pos[0], my = lab->mouth_pos[1], mz = lab->mouth_pos[2];
            float vn = slab_clampf((visc - 1.0f) / 7.0f, 0.0f, 1.0f);
            float dry_d3 = evap > 1e-4f ? (Da * 0.025f * evap * (1.0f - 0.55f * vn)) : 0.0f;
            if (evap > 1e-4f) lab->mouth_wetness = fmaxf(0.0f, lab->mouth_wetness - Da * 0.022f * evap * (1.0f - 0.50f * vn));
            for (int i = 0; i < SLAB_MAX_GPU_DROPS; i++) {
                SlabDrop3D *d = &lab->drops3d[i];
                if (!d->active) continue;
                d->age += Da;
                if (dry_d3 > 0.0f) {
                    d->mass -= dry_d3 * 3.2f;
                    if (d->mass < 0.45f) { d->active = 0; changed = 1; continue; }
                }
                /* Strictly monotonic yield mass: small beads pin at high visc, heavy beads creep slowly (never frozen dead) */
                float m_crit_base = (d->layer == 2 ? 2.4f : 3.0f) + 2.8f * st;
                float m_crit = m_crit_base * (1.0f + 1.45f * powf(vn, 0.85f));
                d->radius = slab_clampf(slab_drop_radius_visc(d->mass, st, visc) * (d->layer == 2 ? 0.72f : 0.94f),
                                        0.0020f, d->layer == 2 ? 0.0105f : 0.0165f);
                if (d->pinned) {
                    d->vel[0] = d->vel[1] = d->vel[2] = 0.0f;
                    d->stretch += (1.0f - d->stretch) * fminf(Da * 10.0f, 1.0f);
                    if (d->mass > m_crit) {
                        d->pinned = 0;
                        d->vel[1] = -0.022f * expf(-2.6f * vn);
                    }
                } else {
                    /* Project bone-bound pose-coupled & gyroscope-tilted gravity onto droplet tangent plane */
                    int z_idx = (d->layer == 2) ? 1 : ((d->layer == 1) ? 0 : (d->pos[0] >= 0.0f ? 2 : 3));
                    const float *gv = lab->zone_grav_valid ? lab->zone_grav[z_idx] : lab->grav_dir;
                    float g0x = 9.81f * gv[0], g0y = 9.81f * gv[1], g0z = 9.81f * gv[2];
                    float gn = g0x * d->nrm[0] + g0y * d->nrm[1] + g0z * d->nrm[2];
                    float gtx = g0x - gn * d->nrm[0];
                    float gty = g0y - gn * d->nrm[1];
                    float gtz = g0z - gn * d->nrm[2];
                    float excess = slab_clampf(1.0f - (m_crit * 0.55f) / fmaxf(d->mass, 0.2f), -0.15f, 1.0f);
                    /* Strictly monotonic viscous drag & terminal velocity across visc 1.0 -> 8.0 */
                    float drag = (2.8f + 54.0f * powf(vn, 1.55f)) / fmaxf(d->radius * 100.0f, 0.22f);
                    float vmax = (d->layer == 2 ? 0.22f : 0.34f) * expf(-3.45f * vn);
                    /* Gentle organic horizontal meandering perpendicular to gravity & normal */
                    float sx = d->nrm[2], sz = -d->nrm[0];
                    float sl = hypotf(sx, sz);
                    if (sl > 1e-4f) { sx /= sl; sz /= sl; } else { sx = 1.0f; sz = 0.0f; }
                    float m_lat = sinf(d->pos[1] * 38.0f + d->meander_ph) * (0.34f * (1.0f - 0.70f * vn));
                    d->vel[0] += (gtx * excess + sx * m_lat - drag * d->vel[0]) * Da;
                    d->vel[1] += (gty * excess - drag * d->vel[1]) * Da;
                    d->vel[2] += (gtz * excess + sz * m_lat - drag * d->vel[2]) * Da;
                    /* Remove normal component of velocity so drop slides strictly on surface */
                    float vn_dot = d->vel[0]*d->nrm[0] + d->vel[1]*d->nrm[1] + d->vel[2]*d->nrm[2];
                    d->vel[0] -= vn_dot * d->nrm[0];
                    d->vel[1] -= vn_dot * d->nrm[1];
                    d->vel[2] -= vn_dot * d->nrm[2];
                    float spd = sqrtf(d->vel[0]*d->vel[0] + d->vel[1]*d->vel[1] + d->vel[2]*d->vel[2]);
                    if (spd > vmax && spd > 1e-5f) {
                        float sc = vmax / spd;
                        d->vel[0] *= sc; d->vel[1] *= sc; d->vel[2] *= sc;
                        spd = vmax;
                    }
                    d->pos[0] += d->vel[0] * Da;
                    d->pos[1] += d->vel[1] * Da;
                    d->pos[2] += d->vel[2] * Da;

                    /* Real-mesh conformal geometry projection by layer (zero centimeter-scale proxy drift!) */
                    if (d->layer == 1) {
                        if (lab->skirt_on && d->pos[1] <= y_hem) {
                            /* Pinch off right at the real measured skirt hem into posed-space falling drip */
                            float drip_p[3] = { d->pos[0], d->pos[1], d->pos[2] };
                            if (lab->zone_xform_valid) slab_xform_pt(lab->zone_xform[d->bone_zone], d->pos, drip_p);
                            float drip_v[3] = { d->vel[0] * 0.45f, d->vel[1] - 0.10f, d->vel[2] * 0.45f };
                            slab_spawn_air_drop(lab, 1, drip_p, drip_v, fmaxf(d->radius * 0.55f, 0.0024f), 0.65f);
                            d->active = 0; changed = 1; continue;
                        } else if (!lab->skirt_on && d->pos[1] <= yh) {
                            d->layer = 0;
                        } else if (lab->has_profile) {
                            float ang = atan2f(d->pos[2], d->pos[0]);
                            float r_cur = hypotf(d->pos[0], d->pos[2]);
                            float ty = slab_clampf((d->pos[1] - yf) / fmaxf(y_neck - yf, 0.30f), 0.0f, 1.0f);
                            float dr_dty = 0.0f, dr_dth = 0.0f;
                            float r_tgt = slab_sample_profile(&lab->r_outer[0][0], SLAB_PROF_NY, SLAB_PROF_NT, ty, ang, &dr_dty, &dr_dth);
                            float r_new = r_cur + (r_tgt - r_cur) * fminf(Da * 18.0f, 1.0f);
                            float ca = cosf(ang), sa = sinf(ang);
                            d->pos[0] = ca * r_new;
                            d->pos[2] = sa * r_new;
                            float dr_dy = dr_dty / fmaxf(y_neck - yf, 0.30f);
                            float nx = ca, ny = -dr_dy, nz = sa;
                            float nl = sqrtf(nx*nx + ny*ny + nz*nz);
                            if (nl > 1e-4f) { d->nrm[0] = nx/nl; d->nrm[1] = ny/nl; d->nrm[2] = nz/nl; }
                        } else if (lab->skirt_on && d->pos[1] < yh) {
                            float ang = atan2f(d->pos[2], d->pos[0]);
                            float r_cur = hypotf(d->pos[0], d->pos[2]);
                            float r_cone = fmaxf(lab->bounds.torso_r, 0.125f) + (yh - d->pos[1]) * 0.36f;
                            float r_new = r_cur + (r_cone - r_cur) * fminf(Da * 14.0f, 1.0f);
                            d->pos[0] = cosf(ang) * r_new;
                            d->pos[2] = sinf(ang) * r_new;
                            d->nrm[0] = cosf(ang) * 0.94f; d->nrm[1] = 0.34f; d->nrm[2] = sinf(ang) * 0.94f;
                        }
                    } else if (d->layer == 2) {
                        /* Head / Face / Lips conformal profile */
                        float hcx = lab->head_center[0], hcy = lab->head_center[1], hcz = lab->head_center[2];
                        if (lab->has_profile) {
                            float dx = d->pos[0] - hcx, dz = d->pos[2] - hcz;
                            float r_cur = hypotf(dx, dz);
                            float ang = atan2f(dz, dx);
                            float ty = slab_clampf((d->pos[1] - y_chin) / fmaxf(yt - y_chin, 0.10f), 0.0f, 1.0f);
                            float dr_dty = 0.0f, dr_dth = 0.0f;
                            float r_tgt = slab_sample_profile(&lab->r_head[0][0], SLAB_PROF_HY, SLAB_PROF_NT, ty, ang, &dr_dty, &dr_dth);
                            if (r_cur > 1e-4f) {
                                float r_new = r_cur + (r_tgt - r_cur) * fminf(Da * 18.0f, 1.0f);
                                float ca = cosf(ang), sa = sinf(ang);
                                d->pos[0] = hcx + ca * r_new;
                                d->pos[2] = hcz + sa * r_new;
                                float dr_dy = dr_dty / fmaxf(yt - y_chin, 0.10f);
                                float nx = ca, ny = -dr_dy, nz = sa;
                                float nl = sqrtf(nx*nx + ny*ny + nz*nz);
                                if (nl > 1e-4f) { d->nrm[0] = nx/nl; d->nrm[1] = ny/nl; d->nrm[2] = nz/nl; }
                            }
                        } else {
                            float dx = d->pos[0] - hcx, dy = d->pos[1] - hcy, dz = d->pos[2] - hcz;
                            float r_e = sqrtf((dx/0.078f)*(dx/0.078f) + (dy/0.095f)*(dy/0.095f) + (dz/0.082f)*(dz/0.082f));
                            if (r_e > 0.25f) {
                                float pull = 1.0f + (1.0f / r_e - 1.0f) * fminf(Da * 12.0f, 1.0f);
                                d->pos[0] = hcx + dx * pull; d->pos[1] = hcy + dy * pull; d->pos[2] = hcz + dz * pull;
                                float nx = dx / (0.078f*0.078f), ny = dy / (0.095f*0.095f), nz = dz / (0.082f*0.082f);
                                float nl = sqrtf(nx*nx + ny*ny + nz*nz);
                                if (nl > 1e-4f) { d->nrm[0] = nx/nl; d->nrm[1] = ny/nl; d->nrm[2] = nz/nl; }
                            }
                        }
                        /* Open-mouth cavity intake & lower-lip pooling (strictly in REST space) */
                        if (lab->mouth_open > 0.14f && fabsf(d->pos[0] - mx) < 0.024f &&
                            fabsf(d->pos[1] - my) < 0.020f && d->pos[2] > mz - 0.025f) {
                            lab->mouth_wetness = slab_clampf(lab->mouth_wetness + Da * 0.65f * lab->mouth_open, 0.0f, 1.0f);
                            if (!d->in_mouth) {
                                d->in_mouth = 1;
                                d->vel[0] *= 0.25f; d->vel[1] *= 0.25f; d->vel[2] *= 0.25f;
                                d->pos[1] = my - 0.008f;
                            }
                        }
                        /* Chin bottom pinch-off -> falls onto collarbone/chest (layer 1) */
                        if (d->pos[1] <= y_chin - 0.004f) {
                            float drip_p[3] = { d->pos[0], d->pos[1], d->pos[2] };
                            if (lab->zone_xform_valid) slab_xform_pt(lab->zone_xform[2], d->pos, drip_p);
                            float drip_v[3] = { d->vel[0] * 0.35f, d->vel[1] - 0.10f, d->vel[2] * 0.35f };
                            slab_spawn_air_drop(lab, 1, drip_p, drip_v, fmaxf(d->radius * 0.52f, 0.0022f), 0.55f);
                            float chest_y = yh + th * 0.34f;
                            float chest_r = lab->has_profile
                                ? slab_sample_profile(&lab->r_outer[0][0], SLAB_PROF_NY, SLAB_PROF_NT,
                                                      slab_clampf((chest_y - yf) / fmaxf(y_neck - yf, 0.30f), 0.0f, 1.0f),
                                                      1.5707963f, NULL, NULL)
                                : fmaxf(lab->bounds.torso_r * 0.86f, 0.095f);
                            float chest_p[3] = { d->pos[0] * 0.85f, chest_y, chest_r };
                            float chest_n[3] = { 0.0f, 0.22f, 0.97f };
                            float chest_v[3] = { 0.0f, -0.022f * expf(-3.2f * vn), 0.0f };
                            slab_spawn_drop3d(lab, 1, chest_p, chest_n, d->mass * 0.72f, chest_v, 0);
                            d->active = 0; changed = 1; continue;
                        }
                    } else {
                        /* Layer 0: Real-mesh Leg / Stocking conformal slide + capillary wet-track deposit */
                        if (d->pos[1] <= yf + 0.055f) {
                            float drip_p[3] = { d->pos[0], d->pos[1], d->pos[2] };
                            if (lab->zone_xform_valid) slab_xform_pt(lab->zone_xform[d->bone_zone], d->pos, drip_p);
                            float drip_v[3] = { d->vel[0] * 0.45f, d->vel[1] - 0.12f, d->vel[2] * 0.45f };
                            slab_spawn_air_drop(lab, 1, drip_p, drip_v, fmaxf(d->radius * 0.55f, 0.0024f), 0.55f);
                            d->active = 0; changed = 1; continue;
                        }
                        int leg = (d->pos[0] >= 0.0f) ? 1 : 0;
                        float sgn = leg ? 1.0f : -1.0f;
                        float cx, cz;
                        slab_leg_center_xz_b(&lab->bounds, d->pos[1], &cx, &cz);
                        float tx = d->pos[0] - sgn * cx, tz = d->pos[2] - cz;
                        float rl = hypotf(tx, tz);
                        float v_leg = slab_clampf((d->pos[1] - yf) / lh, 0.0f, 0.999f);
                        if (rl > 1e-4f) {
                            float ang = atan2f(tz, tx);
                            float r_leg, dr_dy = 0.0f;
                            if (lab->has_profile) {
                                float dr_dty = 0.0f;
                                r_leg = slab_sample_profile(leg ? &lab->r_leg_l[0][0] : &lab->r_leg_r[0][0],
                                                            SLAB_PROF_NY, SLAB_PROF_NT, v_leg, ang, &dr_dty, NULL);
                                dr_dy = dr_dty / lh;
                            } else {
                                r_leg = slab_region_radius_m(&lab->bounds, leg, v_leg);
                            }
                            float rn_t = rl + (r_leg - rl) * fminf(Da * 18.0f, 1.0f);
                            float ca = tx / rl, sa = tz / rl;
                            d->pos[0] = sgn * cx + ca * rn_t;
                            d->pos[2] = cz + sa * rn_t;
                            float nx = ca, ny = -dr_dy, nz = sa;
                            float nl = sqrtf(nx*nx + ny*ny + nz*nz);
                            if (nl > 1e-4f) { d->nrm[0] = nx/nl; d->nrm[1] = ny/nl; d->nrm[2] = nz/nl; }
                        }
                        /* Deposit capillary wet trail into leg stocking atlas so white stockings turn sheer */
                        int lreg = 0; float lu = 0.5f, lv = 0.5f;
                        slab_rest_to_surface_uv_layer(&lab->bounds, d->pos, 0, &lreg, &lu, &lv);
                        int lr_i = (int)slab_clampf(lv * (float)SLAB_H, 0.0f, (float)(SLAB_H - 1));
                        int lc_i = ((int)floorf(lu * (float)SLAB_LEG_U) + SLAB_LEG_U * 4) % SLAB_LEG_U;
                        int lidx = lr_i * SLAB_W + slab_region_col0(lreg) + lc_i;
                        lab->absorbed[lidx] = fminf(1.0f, lab->absorbed[lidx] + Da * 2.4f * absp / (1.0f + 1.5f * vn));
                    }

                    d->bone_zone = slab_classify_bone_zone(&lab->bounds, d->layer, d->pos);

                    /* Update wake tail direction & viscosity-coupled teardrop stretch (creeping thick drops grow rich trails!) */
                    float tail_spd_thr = 0.006f * (1.0f - 0.80f * vn);
                    if (spd > tail_spd_thr) {
                        float tx_u = -d->vel[0] / spd, ty_u = -d->vel[1] / spd, tz_u = -d->vel[2] / spd;
                        d->tail_dir[0] = d->tail_dir[0] * 0.72f + tx_u * 0.28f;
                        d->tail_dir[1] = d->tail_dir[1] * 0.72f + ty_u * 0.28f;
                        d->tail_dir[2] = d->tail_dir[2] * 0.72f + tz_u * 0.28f;
                        float tdl = sqrtf(d->tail_dir[0]*d->tail_dir[0] + d->tail_dir[1]*d->tail_dir[1] + d->tail_dir[2]*d->tail_dir[2]);
                        if (tdl > 1e-4f) { d->tail_dir[0]/=tdl; d->tail_dir[1]/=tdl; d->tail_dir[2]/=tdl; }
                        d->tail_len = fminf(0.14f, d->tail_len + spd * Da * (0.85f + 2.40f * vn));
                    } else {
                        d->tail_len = fmaxf(0.0f, d->tail_len - Da * (0.030f * (1.0f - 0.85f * vn)));
                    }
                    float tgt_s = 1.0f + slab_clampf(spd * (6.5f + 28.0f * vn) + vn * 0.42f, 0.0f, 2.75f);
                    d->stretch += (tgt_s - d->stretch) * fminf(Da * (12.0f - 6.0f * vn), 1.0f);
                    /* Lose tiny trail mass; re-pin if too light */
                    d->mass -= spd * Da * (0.65f + 0.30f * absp) * (1.0f - 0.50f * vn);
                    if (d->mass < 0.75f) { d->active = 0; changed = 1; continue; }
                    if (spd < 0.0020f * (1.0f - 0.5f * vn) && d->mass < m_crit * 0.68f) d->pinned = 1;
                    changed = 1;
                }
                active_drops3d++;
            }
            /* Pairwise 3D coalescence within same surface layer (slower viscous merging at high visc) */
            for (int i = 0; i < SLAB_MAX_GPU_DROPS; i++) {
                SlabDrop3D *a = &lab->drops3d[i];
                if (!a->active) continue;
                for (int j = i + 1; j < SLAB_MAX_GPU_DROPS; j++) {
                    SlabDrop3D *b = &lab->drops3d[j];
                    if (!b->active || b->layer != a->layer) continue;
                    float dx = a->pos[0] - b->pos[0], dy = a->pos[1] - b->pos[1], dz = a->pos[2] - b->pos[2];
                    float rm = (a->radius + b->radius) * (1.16f - 0.14f * vn);
                    if (dx*dx + dy*dy + dz*dz < rm * rm) {
                        float tot = a->mass + b->mass;
                        for (int k = 0; k < 3; k++) {
                            a->pos[k] = (a->pos[k]*a->mass + b->pos[k]*b->mass) / tot;
                            a->vel[k] = (a->vel[k]*a->mass + b->vel[k]*b->mass) / tot;
                        }
                        a->mass = fminf(tot, 110.0f);
                        a->radius = slab_clampf(slab_drop_radius_visc(a->mass, st, visc) * (a->layer == 2 ? 0.72f : 0.94f),
                                                0.0020f, a->layer == 2 ? 0.0105f : 0.0165f);
                        a->bone_zone = slab_classify_bone_zone(&lab->bounds, a->layer, a->pos);
                        a->pinned = 0;
                        b->active = 0;
                        active_drops3d--;
                        changed = 1;
                    }
                }
            }
            lab->n_active_drops3d = active_drops3d;
            if (changed) lab->ubo_version++;
        }

        float total_ret = 0.0f;
        for (int i = 0; i < SLAB_N; i++) {
            float a = lab->tmp_a[i];
            float f = lab->tmp_f[i];
            if (evap > 1e-4f) {
                float lost = f * dry_free + a * dry_abs;
                f *= (1.0f - dry_free);
                a *= (1.0f - dry_abs);
                lab->evaporated_ml += lost * 0.0012f;
                if (a + f < 0.0018f) { a = 0.0f; f = 0.0f; }
            }
            lab->absorbed[i] = a;
            lab->free_film[i] = f;
            float ns = slab_clampf(a, 0.0f, 1.0f);
            float nf = slab_clampf(f / fmaxf(cap_f, 0.16f), 0.0f, 1.0f);
            if (fabsf(ns - lab->sat[i]) > 1e-4f || fabsf(nf - lab->film[i]) > 1e-4f) changed = 1;
            lab->sat[i] = ns;
            lab->film[i] = nf;
            total_ret += a + f;
        }
        float drop_ml = 0.0f;
        for (int i = 0; i < SLAB_MAX_DROPS; i++) if (lab->drops[i].active) drop_ml += lab->drops[i].mass * 0.001f;
        for (int i = 0; i < SLAB_MAX_GPU_DROPS; i++) if (lab->drops3d[i].active) drop_ml += lab->drops3d[i].mass * 0.001f;
        lab->retained_ml = total_ret * 0.0012f + drop_ml;
        if (total_ret < 1e-4f && active_drops == 0 && active_drops3d == 0 && active_air == 0 &&
            lab->mouth_wetness < 1e-3f && !lab->rain_enabled) {
            lab->active = 0;
            changed = 1;
            break;
        }
    }

    if (changed) stocking_lab_pack_texture(lab);
    return changed;
}

/* Pack active 3D analytical surface droplets + open-mouth state into exact std140 GPU UBO (776 floats = 3104 B) */
static int stocking_lab_pack_gpu_ubo(const StockingLab *lab, float out_776f[SLAB_UBO_FLOATS])
{
    if (!out_776f) return 0;
    memset(out_776f, 0, sizeof(float) * SLAB_UBO_FLOATS);
    if (!lab) return 0;
    int cnt = 0;
    float *p0_base = out_776f + 8;
    float *p1_base = out_776f + 8 + SLAB_MAX_GPU_DROPS * 4;
    float *p2_base = out_776f + 8 + SLAB_MAX_GPU_DROPS * 8;
    for (int i = 0; i < SLAB_MAX_GPU_DROPS && cnt < SLAB_MAX_GPU_DROPS; i++) {
        const SlabDrop3D *d = &lab->drops3d[i];
        if (!d->active) continue;
        float *o0 = p0_base + cnt * 4;
        float *o1 = p1_base + cnt * 4;
        float *o2 = p2_base + cnt * 4;
        o0[0] = d->pos[0]; o0[1] = d->pos[1]; o0[2] = d->pos[2];
        /* Sign of radius encodes layer: <0 = leg/stocking (layer 0), >0 = outer body/skirt/face (layer 1/2) */
        o0[3] = (d->layer == 0) ? -d->radius : d->radius;
        o1[0] = d->nrm[0]; o1[1] = d->nrm[1]; o1[2] = d->nrm[2]; o1[3] = d->stretch;
        o2[0] = d->tail_dir[0]; o2[1] = d->tail_dir[1]; o2[2] = d->tail_dir[2]; o2[3] = d->tail_len;
        cnt++;
    }
    out_776f[0] = (float)cnt;
    out_776f[1] = lab->mouth_open;
    out_776f[2] = lab->mouth_wetness;
    out_776f[3] = lab->skirt_on ? 1.0f : 0.0f;
    out_776f[4] = lab->mouth_pos[0];
    out_776f[5] = lab->mouth_pos[1];
    out_776f[6] = lab->mouth_pos[2];
    out_776f[7] = slab_clampf((lab->params.viscosity - 1.0f) / 7.0f, 0.0f, 1.0f); /* visc_n for shader optics */
    return cnt;
}

/* Fluid 2.0: Generate glossy 3D viscous catenary liquid strands strictly in POSED/WORLD space!
 * Mouth strands follow live posed mouth_posed + head_axes; skirt/body strands transform d->pos via zone_xform. */
static int stocking_lab_pack_strands(const StockingLab *lab, float *out_8f, int start_cnt, int max_cnt)
{
    if (!lab || !out_8f || start_cnt >= max_cnt) return start_cnt;
    int cnt = start_cnt;
    float visc = slab_clampf(lab->params.viscosity, 1.0f, 8.0f);
    float vn = slab_clampf((visc - 1.0f) / 7.0f, 0.0f, 1.0f);
    float visc_k = slab_smoothstep(1.25f, 4.5f, visc);

    /* 1. Wet Open-Mouth Silky Catenary Strands (Upper Lip <-> Lower Lip + Lower Lip -> Chin) */
    if (lab->mouth_open > 0.14f && lab->mouth_wetness > 0.14f) {
        const float *mp = lab->mouth_posed_valid ? lab->mouth_posed : lab->mouth_pos;
        const float *hx = lab->head_axes + 0;
        const float *hy = lab->head_axes + 3;
        const float *hz = lab->head_axes + 6;
        float open_h = 0.005f + 0.010f * lab->mouth_open;
        /* Place strand right at the lip opening (+1.5mm forward along head fwd) */
        float mx = mp[0] + hz[0] * 0.0015f;
        float my = mp[1] + hz[1] * 0.0015f;
        float mz = mp[2] + hz[2] * 0.0015f;
        float alpha_m = slab_clampf(lab->mouth_wetness * 1.15f, 0.25f, 0.96f);
        int n_strands = (lab->mouth_wetness > 0.35f || visc >= 1.8f) ? 2 : 1;
        for (int s = 0; s < n_strands; s++) {
            float ox = (n_strands == 1) ? 0.0f : (s == 0 ? -0.0045f : 0.0052f);
            float p0[3] = {
                mx + hx[0]*ox + hy[0]*(open_h * 0.44f),
                my + hx[1]*ox + hy[1]*(open_h * 0.44f),
                mz + hx[2]*ox + hy[2]*(open_h * 0.44f)
            };
            float p1[3] = {
                mx + hx[0]*(ox * 0.85f) - hy[0]*(open_h * 0.50f) + hz[0]*0.0015f,
                my + hx[1]*(ox * 0.85f) - hy[1]*(open_h * 0.50f) + hz[1]*0.0015f,
                mz + hx[2]*(ox * 0.85f) - hy[2]*(open_h * 0.50f) + hz[2]*0.0015f
            };
            int segs = 10;
            for (int k = 0; k < segs && cnt < max_cnt; k++) {
                float t = ((float)k + 0.5f) / (float)segs;
                float pinch = 1.0f - (0.58f - 0.14f * vn) * sinf(t * 3.14159265f);
                float sag = sinf(t * 3.14159265f) * 0.0012f;
                float *o = out_8f + (cnt++) * 8;
                o[0] = p0[0] + (p1[0] - p0[0]) * t + hz[0] * sag;
                o[1] = p0[1] + (p1[1] - p0[1]) * t + hz[1] * sag;
                o[2] = p0[2] + (p1[2] - p0[2]) * t + hz[2] * sag;
                o[3] = (p1[0] - p0[0]) * 65.0f;
                o[4] = (p1[1] - p0[1]) * 65.0f;
                o[5] = (p1[2] - p0[2]) * 65.0f;
                o[6] = (0.00095f + 0.00045f * visc_k) * pinch;
                o[7] = alpha_m * (0.76f + 0.24f * pinch);
            }
        }
        /* Continuous hanging viscous filament from wet lower lip hugging receding chin */
        if ((visc >= 1.80f || lab->mouth_wetness > 0.42f) && cnt + 12 <= max_cnt) {
            float drop_len = 0.015f + 0.018f * slab_clampf(visc_k * 0.70f + lab->mouth_wetness * 0.45f, 0.0f, 1.0f);
            float p0[3] = {
                mx + hx[0]*0.0012f - hy[0]*(open_h * 0.46f) + hz[0]*0.0015f,
                my + hx[1]*0.0012f - hy[1]*(open_h * 0.46f) + hz[1]*0.0015f,
                mz + hx[2]*0.0012f - hy[2]*(open_h * 0.46f) + hz[2]*0.0015f
            };
            float p1[3] = {
                p0[0] - hy[0]*drop_len - hz[0]*(drop_len * 0.36f) + lab->grav_dir[0]*drop_len*0.25f,
                p0[1] - hy[1]*drop_len - hz[1]*(drop_len * 0.36f),
                p0[2] - hy[2]*drop_len - hz[2]*(drop_len * 0.36f)
            };
            int segs = 12;
            for (int k = 0; k < segs && cnt < max_cnt; k++) {
                float t = ((float)k + 0.5f) / (float)segs;
                float bulb = (k == segs - 1) ? (1.75f + 0.35f * vn) : (1.0f - 0.50f * sinf(t * 3.14159265f));
                float *o = out_8f + (cnt++) * 8;
                o[0] = p0[0] + (p1[0] - p0[0]) * t;
                o[1] = p0[1] + (p1[1] - p0[1]) * t;
                o[2] = p0[2] + (p1[2] - p0[2]) * t;
                o[3] = (p1[0] - p0[0]) * 52.0f;
                o[4] = (p1[1] - p0[1]) * 52.0f;
                o[5] = (p1[2] - p0[2]) * 52.0f;
                o[6] = (0.00100f + 0.00050f * visc_k) * bulb;
                o[7] = alpha_m * (k == segs - 1 ? 0.96f : 0.80f);
            }
        }
    }

    /* 2. Viscous Hanging Strands from Wet Outer Skirt Hem or Heavy Creeping Beads (transformed to POSED space!) */
    if (lab->active && (visc >= 1.85f || lab->n_active_drops3d >= 8)) {
        float y_hem = lab->has_profile ? lab->y_skirt_hem : (lab->bounds.y_foot + (lab->bounds.y_hip - lab->bounds.y_foot) * 0.62f);
        int hem_strands = 0;
        for (int i = 0; i < SLAB_MAX_GPU_DROPS && hem_strands < 3 && cnt + 9 <= max_cnt; i++) {
            const SlabDrop3D *d = &lab->drops3d[i];
            if (!d->active || d->mass < 7.0f) continue;
            int near_hem = (lab->skirt_on && d->layer == 1 && d->pos[1] >= y_hem - 0.01f && d->pos[1] < y_hem + 0.08f);
            int thick_drop = (visc >= 2.60f && d->mass > 14.0f && !d->pinned && d->layer != 2);
            if (!near_hem && !thick_drop) continue;
            /* Dynamic stretching & necking cycle before break-off */
            float rate = 0.55f - 0.35f * vn;
            float phase = fmodf(d->age * rate + (float)i * 0.37f, 1.0f);
            float stretch_f = 0.35f + 0.65f * slab_smoothstep(0.0f, 0.88f, phase);
            float fade_snap = 1.0f - slab_smoothstep(0.88f, 1.0f, phase);
            if (fade_snap < 0.05f) continue;
            float max_slen = near_hem ? (0.022f + 0.032f * visc_k) : (0.014f + 0.022f * visc_k);
            float slen = max_slen * stretch_f;
            float p0[3] = { d->pos[0], d->pos[1], d->pos[2] };
            if (lab->zone_xform_valid && d->bone_zone < SLAB_NUM_ZONES) {
                slab_xform_pt(lab->zone_xform[d->bone_zone], d->pos, p0);
            }
            float p1[3] = {
                p0[0] + lab->grav_dir[0] * slen * 0.55f,
                p0[1] + lab->grav_dir[1] * slen,
                p0[2] + lab->grav_dir[2] * slen * 0.55f
            };
            int segs = 9;
            for (int k = 0; k < segs && cnt < max_cnt; k++) {
                float t = ((float)k + 0.5f) / (float)segs;
                float neck = 0.50f + 0.28f * stretch_f;
                float bulb = (k == segs - 1) ? (1.70f + 0.35f * vn) : (1.0f - neck * sinf(t * 3.14159265f));
                if (bulb < 0.22f) bulb = 0.22f;
                float *o = out_8f + (cnt++) * 8;
                o[0] = p0[0] + (p1[0] - p0[0]) * t;
                o[1] = p0[1] + (p1[1] - p0[1]) * t;
                o[2] = p0[2] + (p1[2] - p0[2]) * t;
                o[3] = (p1[0] - p0[0]) * 52.0f;
                o[4] = (p1[1] - p0[1]) * 52.0f;
                o[5] = (p1[2] - p0[2]) * 52.0f;
                o[6] = (0.00110f + 0.00050f * visc_k) * bulb;
                o[7] = (k == segs - 1 ? 0.95f : 0.76f) * fade_snap;
            }
            hem_strands++;
        }
    }
    return cnt;
}

#endif /* ROBIN_STOCKING_LAB_H */
