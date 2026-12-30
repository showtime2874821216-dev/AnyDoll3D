/*
 * stocking_lab.h — Upgraded C11 Stocking Fluid, Capillary Wetness & Hosiery Lab Engine
 *
 * Adapted and upgraded from the open fabric-tear.vercel.app ("丝袜布料实验室") dual-reservoir
 * capillary-absorption & pooled-liquid-film PDE model for real-time mobile GLES3 rendering.
 *
 * Architecture:
 *  - Dual-leg cylindrical surface grid: 2 legs x (64 azimuth x 96 height) = 128 x 96 cells.
 *    Right leg (rx < 0): col in [0..63], periodic in azimuth.
 *    Left  leg (rx >= 0): col in [64..127], periodic in azimuth.
 *    Height row in [0..95] maps rest-space y in [0.00m .. 0.96m] (1.0 cm per row).
 *  - Dual liquid reservoirs per cell:
 *      1) absorbed[i]: capillary water bound inside nylon yarn pores -> drives wet darkening,
 *         pale-yarn wet transparency (+40% skin show-through), and subdued pore specular.
 *      2) free_film[i]: pooled liquid film resting on top of the weave -> flows under gravity,
 *         forms hanging drips & rivulets, and drives curved-meniscus glossy liquid highlights
 *         and tinted liquid opacity (water / milk / honey / rose syrup).
 *  - Packs RGBA8 texture (128x96) for GLES3 FS_STOCKING:
 *      R = capillary saturation [0..1]
 *      G = pooled liquid film normalized depth [0..1]
 *      B = horizontal meniscus slope d(film)/du mapped to [0..1] (0.5 = flat)
 *      A = vertical   meniscus slope d(film)/dv mapped to [0..1] (0.5 = flat)
 */
#ifndef ROBIN_STOCKING_LAB_H
#define ROBIN_STOCKING_LAB_H

#include <math.h>
#include <stdint.h>
#include <string.h>

enum {
    SLAB_LEG_U = 64,
    SLAB_W     = 128, /* 0..63 = right leg (x < 0), 64..127 = left leg (x >= 0) */
    SLAB_H     = 96,  /* row 0 = y 0.00m, row 95 = y 0.95m */
    SLAB_N     = SLAB_W * SLAB_H
};

typedef struct StockingLabLiquidParams {
    float flow;            /* Single splash volume in ml [0.2 .. 50.0], default 3.5 */
    float spread;          /* Splash footprint radius in metres [0.006 .. 0.100], default 0.028 */
    float viscosity;       /* Relative viscosity [1.0 .. 8.0], default 2.2 */
    float surface_tension; /* Relative surface tension [0.3 .. 1.5], default 1.0 */
    float absorption;      /* Capillary wicking/absorption speed [0.2 .. 3.0], default 1.0 */
    float evaporation;     /* Drying rate [0.0 .. 3.0]; 0.0 = Stay Wet, default 0.6 */
    float color[3];        /* Liquid tint sRGB [0..1], default white/clear (1,1,1) */
    float opacity;         /* Liquid optical opacity at 2mm [0.0 .. 1.0], default 0.08 (water) */
} StockingLabLiquidParams;

typedef struct StockingLab {
    StockingLabLiquidParams params;
    float   absorbed[SLAB_N];
    float   free_film[SLAB_N];
    float   sat[SLAB_N];
    float   film[SLAB_N];
    float   tmp_a[SLAB_N];
    float   tmp_f[SLAB_N];
    uint8_t rgba_tex[SLAB_N * 4];
    float   accum_dt;
    float   retained_ml;
    float   injected_ml;
    float   evaporated_ml;
    int     active;
    uint32_t tex_version;
} StockingLab;

static inline float slab_clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float slab_smoothstep(float e0, float e1, float x)
{
    float t = slab_clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/* Exact same 8-knot Robin leg centerline as FS_STOCKING legCenterXZ(ry) */
static inline void slab_leg_center_xz(float y, float *out_abs_x, float *out_z)
{
    float t0 = slab_clampf((y - 0.06f) / 0.08f, 0.0f, 1.0f);
    float cx = 0.119f + (0.120f - 0.119f) * t0;
    float cz = 0.014f + (0.005f - 0.014f) * t0;
    float s1 = slab_smoothstep(0.14f, 0.24f, y); cx += (0.126f - cx) * s1; cz += (-0.006f - cz) * s1;
    float s2 = slab_smoothstep(0.24f, 0.35f, y); cx += (0.123f - cx) * s2; cz += (-0.013f - cz) * s2;
    float s3 = slab_smoothstep(0.35f, 0.46f, y); cx += (0.100f - cx) * s3; cz += ( 0.008f - cz) * s3;
    float s4 = slab_smoothstep(0.46f, 0.58f, y); cx += (0.086f - cx) * s4; cz += ( 0.025f - cz) * s4;
    float s5 = slab_smoothstep(0.58f, 0.72f, y); cx += (0.086f - cx) * s5; cz += ( 0.015f - cz) * s5;
    float s6 = slab_smoothstep(0.72f, 0.84f, y); cx += (0.055f - cx) * s6; cz += ( 0.006f - cz) * s6;
    *out_abs_x = cx;
    *out_z = cz;
}

/* Approximate leg radius at height y (metres) for accurate physical arc-length scaling */
static inline float slab_leg_radius(float y)
{
    if (y < 0.14f) return 0.036f;
    if (y < 0.32f) return 0.036f + 0.016f * slab_smoothstep(0.14f, 0.32f, y);
    if (y < 0.48f) return 0.052f - 0.004f * slab_smoothstep(0.32f, 0.48f, y);
    if (y < 0.76f) return 0.048f + 0.026f * slab_smoothstep(0.48f, 0.76f, y);
    return 0.074f + 0.016f * slab_smoothstep(0.76f, 0.88f, y);
}

/* Maps rest-space point (rx, ry, rz) -> leg index (0=Right rx<0, 1=Left rx>=0), azimuth [0..1), height [0..1) */
static inline void slab_rest_to_leg_uv(const float rest[3], int *out_leg, float *out_u, float *out_v)
{
    int leg = (rest[0] >= 0.0f) ? 1 : 0;
    float sgn = leg ? 1.0f : -1.0f;
    float ry = slab_clampf(rest[1], 0.0f, 0.955f);
    float cx, cz;
    slab_leg_center_xz(ry, &cx, &cz);
    float tx = rest[0] - sgn * cx;
    float tz = rest[2] - cz;
    float ang = atan2f(tz, tx); /* [-pi, +pi] */
    float u = ang * 0.159154943f + 0.5f; /* [0, 1] */
    if (u < 0.0f) u += 1.0f;
    if (u >= 1.0f) u -= 1.0f;
    *out_leg = leg;
    *out_u = u;
    *out_v = slab_clampf(ry / 0.96f, 0.0f, 0.999f);
}

/* Film capacity fraction N7(viscosity, surfaceTension) from fabric-tear.vercel.app */
static inline float slab_film_cap_factor(float visc, float st)
{
    float vn = slab_clampf((visc - 1.0f) / 7.0f, 0.0f, 1.0f);
    float e = (0.00125f + 0.00675f * powf(vn, 1.35f)) * (0.85f + 0.15f * slab_clampf(st, 0.2f, 2.0f));
    float cap = e / 0.0080f;
    return slab_clampf(cap, 0.14f, 1.0f);
}

static void stocking_lab_pack_texture(StockingLab *lab)
{
    if (!lab) return;
    for (int leg = 0; leg < 2; leg++) {
        int col0 = leg * SLAB_LEG_U;
        for (int r = 0; r < SLAB_H; r++) {
            int rm = (r > 0) ? (r - 1) : 0;
            int rp = (r + 1 < SLAB_H) ? (r + 1) : (SLAB_H - 1);
            for (int c = 0; c < SLAB_LEG_U; c++) {
                int cm = (c + SLAB_LEG_U - 1) % SLAB_LEG_U;
                int cp = (c + 1) % SLAB_LEG_U;
                int idx  = r * SLAB_W + col0 + c;
                int idxl = r * SLAB_W + col0 + cm;
                int idxr = r * SLAB_W + col0 + cp;
                int idxd = rm * SLAB_W + col0 + c;
                int idxu = rp * SLAB_W + col0 + c;

                float s = slab_clampf(lab->sat[idx], 0.0f, 1.0f);
                float f = slab_clampf(lab->film[idx], 0.0f, 1.0f);
                /* Smooth meniscus slope gradient in [-1..+1] */
                float gu = slab_clampf((lab->film[idxr] - lab->film[idxl]) * 2.8f, -1.0f, 1.0f);
                float gv = slab_clampf((lab->film[idxu] - lab->film[idxd]) * 2.8f, -1.0f, 1.0f);

                uint8_t *px = lab->rgba_tex + (size_t)idx * 4;
                px[0] = (uint8_t)(int)(s * 255.0f + 0.5f);
                px[1] = (uint8_t)(int)(f * 255.0f + 0.5f);
                px[2] = (uint8_t)(int)((gu * 0.5f + 0.5f) * 255.0f + 0.5f);
                px[3] = (uint8_t)(int)((gv * 0.5f + 0.5f) * 255.0f + 0.5f);
            }
        }
    }
    lab->tex_version++;
}

static void stocking_lab_dry(StockingLab *lab)
{
    if (!lab) return;
    memset(lab->absorbed, 0, sizeof(lab->absorbed));
    memset(lab->free_film, 0, sizeof(lab->free_film));
    memset(lab->sat, 0, sizeof(lab->sat));
    memset(lab->film, 0, sizeof(lab->film));
    lab->accum_dt = 0.0f;
    lab->retained_ml = 0.0f;
    lab->injected_ml = 0.0f;
    lab->evaporated_ml = 0.0f;
    lab->active = 0;
    stocking_lab_pack_texture(lab);
}

static void stocking_lab_init(StockingLab *lab)
{
    if (!lab) return;
    memset(lab, 0, sizeof(*lab));
    lab->params.flow            = 4.0f;
    lab->params.spread          = 0.032f;
    lab->params.viscosity       = 2.2f;
    lab->params.surface_tension = 1.0f;
    lab->params.absorption      = 1.0f;
    lab->params.evaporation     = 0.5f;
    lab->params.color[0]        = 1.0f;
    lab->params.color[1]        = 1.0f;
    lab->params.color[2]        = 1.0f;
    lab->params.opacity         = 0.08f; /* Clear water default */
    stocking_lab_pack_texture(lab);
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

/* Organic 3-lobe splash deposition (direct port of fabric-tear.vercel.app I7.findFootprint + depositSurface) */
static float stocking_lab_splash(StockingLab *lab, const float rest[3], float volume_mul)
{
    if (!lab || !rest) return 0.0f;
    float vol = lab->params.flow * slab_clampf(volume_mul, 0.05f, 4.0f);
    if (vol <= 0.0f) return 0.0f;

    int leg = 0;
    float u0 = 0.5f, v0 = 0.5f;
    slab_rest_to_leg_uv(rest, &leg, &u0, &v0);
    float rad = slab_clampf(lab->params.spread, 0.008f, 0.100f);
    float leg_r = slab_leg_radius(rest[1]);
    float circ = 6.28318530f * leg_r;
    float cell_h = 0.96f / (float)SLAB_H;
    float cell_w = circ / (float)SLAB_LEG_U;

    /* Deterministic organic splash orientation from hit point */
    float rot = sinf(rest[0] * 47.0f + rest[1] * 23.0f + rest[2] * 71.0f) * 2.2f;
    float cr = cosf(rot), sr = sinf(rot);
    float lobe_mix = slab_clampf((rad - 0.008f) / 0.012f, 0.0f, 1.0f);
    float cap_f = slab_film_cap_factor(lab->params.viscosity, lab->params.surface_tension);

    int col0 = leg * SLAB_LEG_U;
    int r_center = (int)floorf(v0 * (float)SLAB_H);
    int c_center = (int)floorf(u0 * (float)SLAB_LEG_U);
    int dr_max = (int)ceilf((rad * 1.45f) / cell_h) + 1;
    int dc_max = (int)ceilf((rad * 1.45f) / fmaxf(cell_w, 0.002f)) + 1;
    if (dc_max > SLAB_LEG_U / 2) dc_max = SLAB_LEG_U / 2;

    float w_sum = 0.0f;
    for (int dr = -dr_max; dr <= dr_max; dr++) {
        int rr = r_center + dr;
        if (rr < 0 || rr >= SLAB_H) continue;
        float dy = ((float)rr + 0.5f - v0 * (float)SLAB_H) * cell_h;
        for (int dc = -dc_max; dc <= dc_max; dc++) {
            int cc = (c_center + dc + SLAB_LEG_U * 4) % SLAB_LEG_U;
            float du = (float)dc / (float)SLAB_LEG_U;
            float dx = du * circ;
            float d = sqrtf(dx * dx + dy * dy) / rad;
            if (d >= 1.25f) continue;
            float p_base = (d < 1.0f) ? (1.0f - d * d) * (1.0f - d * d) : 0.0f;
            float lx = dx / rad, ly = dy / rad;
            float vx = lx * cr - ly * sr;
            float vy = lx * sr + ly * cr;
            /* 3 organic splash sub-lobes (identical geometry to Cheems's findFootprint) */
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

    if (w_sum <= 1e-6f) {
        memset(lab->tmp_f, 0, sizeof(lab->tmp_f));
        return 0.0f;
    }

    /* Scale ml -> per-cell dimensionless reservoir units (1.0 = full saturation/film capacity) */
    float total_units = vol * 2.20f;
    float deposited = 0.0f;
    for (int dr = -dr_max; dr <= dr_max; dr++) {
        int rr = r_center + dr;
        if (rr < 0 || rr >= SLAB_H) continue;
        for (int dc = -dc_max; dc <= dc_max; dc++) {
            int cc = (c_center + dc + SLAB_LEG_U * 4) % SLAB_LEG_U;
            int idx = rr * SLAB_W + col0 + cc;
            float w = lab->tmp_f[idx];
            if (w <= 0.0f) continue;
            lab->tmp_f[idx] = 0.0f;
            float add = total_units * (w / w_sum) * (float)(dr_max + dc_max + 2) * 0.45f;
            /* Instant partial absorption into top fibres + pooled free surface film */
            float abs_add = fminf(add * 0.35f, fmaxf(0.0f, 1.0f - lab->absorbed[idx]));
            lab->absorbed[idx] += abs_add;
            float free_add = fminf(add - abs_add, fmaxf(0.0f, cap_f * 1.15f - lab->free_film[idx]));
            lab->free_film[idx] += free_add;
            lab->sat[idx] = slab_clampf(lab->absorbed[idx], 0.0f, 1.0f);
            lab->film[idx] = slab_clampf(lab->free_film[idx] / fmaxf(cap_f, 0.14f), 0.0f, 1.0f);
            deposited += abs_add + free_add;
        }
    }

    if (deposited > 0.0f) {
        lab->injected_ml += vol;
        lab->active = 1;
        stocking_lab_pack_texture(lab);
    }
    return deposited;
}

/* One-tap showcase splash across thighs & calf so user immediately sees wet darkening, sheen & drips */
static void stocking_lab_splash_demo(StockingLab *lab)
{
    if (!lab) return;
    const float p1[3] = {  0.092f, 0.645f,  0.068f }; /* Left front thigh */
    const float p2[3] = { -0.105f, 0.590f,  0.058f }; /* Right outer-front thigh */
    const float p3[3] = {  0.118f, 0.335f,  0.036f }; /* Left front calf */
    stocking_lab_splash(lab, p1, 1.25f);
    stocking_lab_splash(lab, p2, 1.10f);
    stocking_lab_splash(lab, p3, 0.90f);
}

/* Fixed-timestep 30 Hz dual-reservoir capillary + gravity-flow + drying PDE step */
static int stocking_lab_step(StockingLab *lab, float dt)
{
    if (!lab || !lab->active || dt <= 0.0f) return 0;
    const float Da = 1.0f / 30.0f;
    lab->accum_dt = fminf(lab->accum_dt + dt, Da * 4.0f);
    int changed = 0;

    float visc = slab_clampf(lab->params.viscosity, 1.0f, 8.0f);
    float st   = slab_clampf(lab->params.surface_tension, 0.3f, 1.5f);
    float absp = slab_clampf(lab->params.absorption, 0.2f, 3.0f);
    float evap = slab_clampf(lab->params.evaporation, 0.0f, 3.0f);
    float cap_f = slab_film_cap_factor(visc, st);

    float k_abs = 1.0f - expf(-Da * 4.2f * absp / visc);
    /* Anisotropic capillary wicking: 2.6x stronger vertically along knitted wales */
    float diff_u = slab_clampf(Da * 0.16f * st * absp / visc, 0.0f, 0.18f);
    float diff_v = slab_clampf(diff_u * 2.40f, 0.0f, 0.24f);
    /* Free surface lateral spread + gravity-driven downward rivulet flow */
    float spread_f = slab_clampf(Da * 0.22f / (visc * fmaxf(st, 0.3f)), 0.0f, 0.18f);
    float grav_f   = slab_clampf(Da * 1.45f / (powf(visc, 0.72f) * (0.65f + 0.35f * st)), 0.0f, 0.42f);
    float hold_thr = 0.075f * st; /* Contact-angle pinning threshold before droplet begins running down */
    float dry_free = 1.0f - expf(-Da * 0.024f * evap);
    float dry_abs  = 1.0f - expf(-Da * 0.014f * evap);

    while (lab->accum_dt + 1e-6f >= Da) {
        lab->accum_dt -= Da;

        /* 1. Local free -> absorbed capillary uptake */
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

        /* 2. Conservative transport across each leg's periodic cylinder */
        for (int leg = 0; leg < 2; leg++) {
            int col0 = leg * SLAB_LEG_U;
            for (int r = 0; r < SLAB_H; r++) {
                int rm = (r > 0) ? (r - 1) : 0;
                int rp = (r + 1 < SLAB_H) ? (r + 1) : (SLAB_H - 1);
                for (int c = 0; c < SLAB_LEG_U; c++) {
                    int cm = (c + SLAB_LEG_U - 1) % SLAB_LEG_U;
                    int cp = (c + 1) % SLAB_LEG_U;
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

                    /* Capillary diffusion of absorbed saturation */
                    float da = diff_u * (lab->absorbed[idxl] + lab->absorbed[idxr] - 2.0f * a0)
                             + diff_v * (lab->absorbed[idxd] + lab->absorbed[idxu] - 2.0f * a0);
                    float na = slab_clampf(a0 + da, 0.0f, 1.0f);

                    /* Free liquid lateral surface-tension spread */
                    float df_lat = spread_f * (lab->free_film[idxl] + lab->free_film[idxr] - 2.0f * f0);

                    /* Gravity flow strictly downhill (row + 1 -> row -> row - 1) when above pinning threshold */
                    float f_above = (r + 1 < SLAB_H) ? lab->free_film[idxu] : 0.0f;
                    float ex_above = fmaxf(0.0f, f_above - hold_thr);
                    float ex_self  = fmaxf(0.0f, f0 - hold_thr);
                    float inflow  = (r + 1 < SLAB_H) ? (ex_above * grav_f * sqrtf(slab_clampf(ex_above * 2.5f, 0.0f, 1.0f))) : 0.0f;
                    float outflow = (r > 0)          ? (ex_self  * grav_f * sqrtf(slab_clampf(ex_self  * 2.5f, 0.0f, 1.0f))) : (f0 * 0.20f);
                    float nf = slab_clampf(f0 + df_lat + inflow - outflow, 0.0f, cap_f * 1.20f);

                    lab->tmp_a[idx] = na;
                    lab->tmp_f[idx] = nf;
                }
            }
        }

        /* 3. Commit, evaporate, and check remaining active moisture */
        float total_ret = 0.0f;
        for (int i = 0; i < SLAB_N; i++) {
            float a = lab->tmp_a[i];
            float f = lab->tmp_f[i];
            if (evap > 1e-4f) {
                float lost = f * dry_free + a * dry_abs;
                f *= (1.0f - dry_free);
                a *= (1.0f - dry_abs);
                lab->evaporated_ml += lost * 0.002f;
                if (a + f < 0.0018f) { a = 0.0f; f = 0.0f; }
            }
            lab->absorbed[i] = a;
            lab->free_film[i] = f;
            float ns = slab_clampf(a, 0.0f, 1.0f);
            float nf = slab_clampf(f / fmaxf(cap_f, 0.14f), 0.0f, 1.0f);
            if (fabsf(ns - lab->sat[i]) > 1e-4f || fabsf(nf - lab->film[i]) > 1e-4f) changed = 1;
            lab->sat[i] = ns;
            lab->film[i] = nf;
            total_ret += a + f;
        }
        lab->retained_ml = total_ret * 0.0025f;
        if (total_ret < 1e-4f) {
            lab->active = 0;
            changed = 1;
            break;
        }
    }

    if (changed) stocking_lab_pack_texture(lab);
    return changed;
}

#endif /* ROBIN_STOCKING_LAB_H */
