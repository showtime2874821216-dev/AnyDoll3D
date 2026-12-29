/* skirt_touch.c: local skirt give around resting hands/forearms, tapered leg capsule anti-penetration
 * (KawaiiPhysics + XPBD 1-ring neighbor draping), and real-time finger hold-pinning. */
#include "skirt_touch.h"
#include "rmath.h"

#include <stdio.h>

enum { CAP_MAX = 40, WRIST_MAX = 4, PALM_STRIPS = 4, FIT_MIN_POINTS = 6 };

#define WRIST_RADIUS_Q 0.50
#define WRIST_NEAR0    0.015
#define WRIST_NEAR1    0.025
#define FIT_RADIUS_Q   0.85
#define FIT_END_LO     0.02
#define FIT_END_HI     0.98
#define MARGIN         0.003
#define SOFT           0.006
#define FADE_SIDE      0.012
#define FADE_FAR       0.008
#define VETO_SIDE      0.004
#define VETO_UP        0.002
#define DMAX           0.012
#define KNEE           0.003
#define STEP_MAX       0.0019
#define GATE_V0        0.05
#define GATE_V1        0.12
#define GATE_FALL      0.5
#define GATE_RISE      (1.0 / 30.0)

/* Leg-skirt tapered capsule anti-penetration + double-layer (outer/inner) separation constants */
#define SKIRT_LEG_MARGIN_INNER 0.0040
#define SKIRT_LEG_MARGIN_OUTER 0.0215
#define SKIRT_LEG_SOFT         0.0180
#define SKIRT_LEG_PASSES       3

typedef struct {
    int bone;
    float a[3], b[3], r;
} Capsule;

typedef struct {
    int ok, hand_bone, thigh, calf, nc, nw;
    Capsule c[CAP_MAX], w[WRIST_MAX];
    float palm[3];
    double gate, prev_loc[3];
    int have_prev;
    double A[CAP_MAX][3], B[CAP_MAX][3], WA[WRIST_MAX][3], WB[WRIST_MAX][3], n[3], P[3], reach;
} Hand;

typedef struct {
    int ok;
    int thigh, calf, foot;
    double r_hip, r_knee, r_ankle;
} LegCol;

struct SkirtTouch {
    int npt, fore;
    uint32_t *pt, *ring0, *ring;
    float *disp, *hv;
    double *dh;
    Hand h[2], f[2];
    /* Tapered leg collision + double-layer margin + XPBD 1-ring draping buffers */
    LegCol leg[2];
    float *leg_disp, *leg_tmp, *pin_w, *layer_margin;
    /* Direct finger hold-pinning state (armature space) */
    int hold_on;
    float hold_anchor[3], hold_target[3], hold_cur[3], hold_vel[3];
    float hold_radius;
};

static double smooth01(double e0, double e1, double x)
{
    double t = r_clampd((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

static void xform(const float *M, const double *x, double *y)
{
    for (int r = 0; r < 3; r++) y[r] = M[r] * x[0] + M[4 + r] * x[1] + M[8 + r] * x[2] + M[12 + r];
}

static void xform_d(const double *M, const double *x, double *y)
{
    for (int r = 0; r < 3; r++) y[r] = M[r] * x[0] + M[4 + r] * x[1] + M[8 + r] * x[2] + M[12 + r];
}

static int inv_affine(const float *M, double *I)
{
    double a = M[0], b = M[4], c = M[8], d = M[1], e = M[5], f = M[9], g = M[2], h = M[6], k = M[10];
    double A = e * k - f * h, B = -(d * k - f * g), C = d * h - e * g;
    double det = a * A + b * B + c * C;
    if (fabs(det) < 1e-18) return 0;
    double id = 1.0 / det;
    double R[3][3] = {
        {A * id, -(b * k - c * h) * id, (b * f - c * e) * id},
        {B * id, (a * k - c * g) * id, -(a * f - c * d) * id},
        {C * id, -(a * h - b * g) * id, (a * e - b * d) * id}
    };
    for (int r = 0; r < 3; r++) {
        for (int col = 0; col < 3; col++) I[col * 4 + r] = R[r][col];
        I[12 + r] = -(R[r][0] * M[12] + R[r][1] * M[13] + R[r][2] * M[14]);
        I[r * 4 + 3] = 0.0;
    }
    I[15] = 1.0;
    return 1;
}

static void eig3(const double S[3][3], double w[3], double V[3][3])
{
    double A[3][3];
    memcpy(A, S, sizeof A);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) V[i][j] = (i == j);
    for (int sweep = 0; sweep < 60; sweep++) {
        if (A[0][1] * A[0][1] + A[0][2] * A[0][2] + A[1][2] * A[1][2] < 1e-30) break;
        for (int p = 0; p < 2; p++)
            for (int q = p + 1; q < 3; q++) {
                if (fabs(A[p][q]) < 1e-300) continue;
                double th = (A[q][q] - A[p][p]) / (2.0 * A[p][q]);
                double t = (th >= 0.0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1.0));
                double c = 1.0 / sqrt(t * t + 1.0), s = t * c;
                for (int k = 0; k < 3; k++) {
                    double kp = A[k][p], kq = A[k][q];
                    A[k][p] = c * kp - s * kq; A[k][q] = s * kp + c * kq;
                }
                for (int k = 0; k < 3; k++) {
                    double pk = A[p][k], qk = A[q][k];
                    A[p][k] = c * pk - s * qk; A[q][k] = s * pk + c * qk;
                }
                for (int k = 0; k < 3; k++) {
                    double kp = V[k][p], kq = V[k][q];
                    V[k][p] = c * kp - s * kq; V[k][q] = s * kp + c * kq;
                }
            }
    }
    for (int i = 0; i < 3; i++) w[i] = A[i][i];
    for (int i = 0; i < 2; i++)
        for (int j = i + 1; j < 3; j++)
            if (w[j] > w[i]) {
                double x = w[i]; w[i] = w[j]; w[j] = x;
                for (int k = 0; k < 3; k++) { x = V[k][i]; V[k][i] = V[k][j]; V[k][j] = x; }
            }
}

static int cmp_dbl(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static double quant(double *v, int n, double q)
{
    if (n <= 0) return 0.0;
    qsort(v, (size_t)n, sizeof(double), cmp_dbl);
    int i = (int)floor(q * (n - 1) + 0.5);
    return v[i < 0 ? 0 : i >= n ? n - 1 : i];
}

static int dominant_bone(const BodyPack *pk, uint32_t p)
{
    int K = (int)pk->max_infl, best = -1;
    float bw = 0.0f;
    for (int i = 0; i < K; i++) {
        uint16_t b = pk->pt_bone[(size_t)p * K + i];
        float w = pk->pt_wgt[(size_t)p * K + i];
        if (b != BODY_NO_BONE && w > bw) { bw = w; best = b; }
    }
    return best;
}

static int part_of(const BodyPack *pk, const char *key, const char *name)
{
    size_t len = 0, nl = strlen(name);
    const char *v = body_setting(pk, key, &len);
    if (!v) return -1;
    const char *e = v + len, *p = v;
    for (int idx = 0; p < e; ) {
        if (*p == '"') {
            const char *q = p + 1;
            while (q < e && *q != '"') q++;
            if ((size_t)(q - p - 1) == nl && memcmp(p + 1, name, nl) == 0) return idx;
            idx++;
            p = q + 1;
        } else {
            p++;
        }
    }
    return -1;
}

static void pts_cov_eig(const BodyPack *pk, const uint32_t *pts, int n, const double m[3], double V[3][3])
{
    double S[3][3] = {{0}}, w[3];
    for (int i = 0; i < n; i++) {
        double d[3];
        for (int k = 0; k < 3; k++) d[k] = pk->pt_pos[3 * (size_t)pts[i] + k] - m[k];
        for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) S[a][b] += d[a] * d[b];
    }
    eig3(S, w, V);
}

static void fit_capsule(const BodyPack *pk, const uint32_t *pts, int n, const double *u_in, double rq, int bone,
                        Capsule *c, double *scratch)
{
    double m[3] = {0};
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 3; k++) m[k] += pk->pt_pos[3 * (size_t)pts[i] + k];
    for (int k = 0; k < 3; k++) m[k] /= n;

    double u[3];
    if (u_in) {
        memcpy(u, u_in, sizeof u);
    } else {
        double V[3][3];
        pts_cov_eig(pk, pts, n, m, V);
        for (int k = 0; k < 3; k++) u[k] = V[k][0];
    }
    double *t = scratch, *rho = scratch + n;
    for (int i = 0; i < n; i++) {
        double d[3];
        for (int k = 0; k < 3; k++) d[k] = pk->pt_pos[3 * (size_t)pts[i] + k] - m[k];
        t[i] = v3d_dot(d, u);
        double q[3] = {d[0] - t[i] * u[0], d[1] - t[i] * u[1], d[2] - t[i] * u[2]};
        rho[i] = v3d_len(q);
    }
    double r = quant(rho, n, rq);
    double t0 = quant(t, n, FIT_END_LO), t1 = t[(int)floor(FIT_END_HI * (n - 1) + 0.5)];
    double mid = 0.5 * (t0 + t1), half = fmax(0.0, 0.5 * (t1 - t0) - 0.5 * r);
    c->bone = bone;
    c->r = (float)r;
    for (int k = 0; k < 3; k++) {
        c->a[k] = (float)(m[k] + (mid - half) * u[k]);
        c->b[k] = (float)(m[k] + (mid + half) * u[k]);
    }
}

static void seg_perp(const double p[3], const double a[3], const double b[3], double out[3])
{
    double ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, ap[3] = {p[0] - a[0], p[1] - a[1], p[2] - a[2]};
    double l2 = v3d_dot(ab, ab), t = r_clampd(l2 > 1e-18 ? v3d_dot(ap, ab) / l2 : 0.0, 0.0, 1.0);
    for (int k = 0; k < 3; k++) out[k] = ap[k] - t * ab[k];
}

static double seg_dist(const double *p, const double *a, const double *b)
{
    double d[3];
    seg_perp(p, a, b, d);
    return v3d_len(d);
}

static void fit_leg_collider(const BodyPack *pk, int mesh, const uint8_t *part, int skirt_part,
                             int side, const Hand *hand, LegCol *lg)
{
    memset(lg, 0, sizeof *lg);
    lg->thigh = hand->thigh;
    lg->calf  = hand->calf;
    const char *pre = side ? "Bip001 R" : "Bip001 L";
    char nm[64];
    snprintf(nm, sizeof nm, "%s Foot", pre);
    lg->foot = body_find_bone(pk, nm);
    lg->r_hip   = 0.082;
    lg->r_knee  = 0.058;
    lg->r_ankle = 0.044;
    if (lg->thigh < 0 || lg->calf < 0) return;

    double hip[3], knee[3], ankle[3];
    for (int k = 0; k < 3; k++) {
        hip[k]  = pk->bones[lg->thigh].head[k];
        knee[k] = pk->bones[lg->calf].head[k];
        ankle[k] = (lg->foot >= 0) ? pk->bones[lg->foot].head[k] : pk->bones[lg->calf].tail[k];
    }
    double th_ab[3] = {knee[0] - hip[0], knee[1] - hip[1], knee[2] - hip[2]};
    double cf_ab[3] = {ankle[0] - knee[0], ankle[1] - knee[1], ankle[2] - knee[2]};
    double th_l2 = v3d_dot(th_ab, th_ab);
    double cf_l2 = v3d_dot(cf_ab, cf_ab);
    if (th_l2 < 1e-6 || cf_l2 < 1e-6) { lg->ok = 1; return; }

    const BodyMesh *me = &pk->meshes[mesh];
    double *rh = malloc(sizeof(double) * (me->n_points + 1));
    double *rk = malloc(sizeof(double) * (me->n_points + 1));
    double *ra = malloc(sizeof(double) * (me->n_points + 1));
    if (rh && rk && ra) {
        int nh = 0, nk = 0, na = 0;
        for (uint32_t p = me->point0; p < me->point0 + me->n_points; p++) {
            if (part[p] == skirt_part) continue;
            int b = dominant_bone(pk, p);
            if (b < 0) continue;
            const char *bn = body_str(pk, pk->bones[b].name);
            int is_th = (b == lg->thigh) || (strncmp(bn, pre, 8) == 0 && strstr(bn, "Thigh"));
            int is_cf = (b == lg->calf)  || (strncmp(bn, pre, 8) == 0 && strstr(bn, "Calf"));
            if (!is_th && !is_cf) continue;
            double pt[3] = { pk->pt_pos[3 * (size_t)p + 0], pk->pt_pos[3 * (size_t)p + 1], pk->pt_pos[3 * (size_t)p + 2] };
            if (is_th) {
                double ap[3] = {pt[0] - hip[0], pt[1] - hip[1], pt[2] - hip[2]};
                double t = v3d_dot(ap, th_ab) / th_l2;
                if (t >= 0.12 && t <= 1.05) {
                    double perp[3] = {ap[0] - t * th_ab[0], ap[1] - t * th_ab[1], ap[2] - t * th_ab[2]};
                    double r = v3d_len(perp);
                    if (t <= 0.48) rh[nh++] = r;
                    else if (t >= 0.72) rk[nk++] = r;
                }
            } else if (is_cf) {
                double ap[3] = {pt[0] - knee[0], pt[1] - knee[1], pt[2] - knee[2]};
                double t = v3d_dot(ap, cf_ab) / cf_l2;
                if (t >= 0.0 && t <= 0.92) {
                    double perp[3] = {ap[0] - t * cf_ab[0], ap[1] - t * cf_ab[1], ap[2] - t * cf_ab[2]};
                    double r = v3d_len(perp);
                    if (t <= 0.25) rk[nk++] = r;
                    else if (t >= 0.45) ra[na++] = r;
                }
            }
        }
        if (nh >= 8) lg->r_hip   = r_clampd(quant(rh, nh, 0.94), 0.068, 0.118);
        if (nk >= 8) lg->r_knee  = r_clampd(quant(rk, nk, 0.94), 0.052, 0.088);
        if (na >= 8) lg->r_ankle = r_clampd(quant(ra, na, 0.90), 0.038, 0.070);
    }
    free(rh); free(rk); free(ra);
    lg->ok = 1;
}

static int fit_hand(const BodyPack *pk, int mesh, int side, Hand *h, char *err, size_t errlen)
{
    const char *pre = side ? "Bip001 R" : "Bip001 L";
    char nm[64];
    snprintf(nm, sizeof nm, "%s Hand", pre);  h->hand_bone = body_find_bone(pk, nm);
    snprintf(nm, sizeof nm, "%s Thigh", pre); h->thigh = body_find_bone(pk, nm);
    snprintf(nm, sizeof nm, "%s Calf", pre);  h->calf = body_find_bone(pk, nm);
    if (h->hand_bone < 0 || h->thigh < 0 || h->calf < 0) {
        snprintf(err, errlen, "skirt_touch: missing %s Hand / Thigh / Calf", pre);
        return -1;
    }
    const BodyMesh *me = &pk->meshes[mesh];
    uint32_t *all = malloc(sizeof(uint32_t) * (me->n_points + 1));
    uint32_t *grp = malloc(sizeof(uint32_t) * (me->n_points + 1));
    int *dom = malloc(sizeof(int) * (me->n_points + 1));
    double *scratch = malloc(sizeof(double) * 2 * (me->n_points + 1));
    if (!all || !grp || !dom || !scratch) {
        free(all); free(grp); free(dom); free(scratch);
        snprintf(err, errlen, "skirt_touch: out of memory");
        return -1;
    }
    int n = 0;
    for (uint32_t p = me->point0; p < me->point0 + me->n_points; p++) {
        int b = dominant_bone(pk, p);
        if (b < 0) continue;
        const char *d = body_str(pk, pk->bones[b].name);
        if (strncmp(d, pre, 8) == 0 && (strstr(d, "Hand") || strstr(d, "Finger"))) {
            dom[n] = b; all[n++] = p;
        }
    }
    int ng = 0;
    for (int i = 0; i < n; i++) if (dom[i] == h->hand_bone) grp[ng++] = all[i];
    double pm[3] = {0};
    for (int i = 0; i < ng; i++)
        for (int k = 0; k < 3; k++) pm[k] += pk->pt_pos[3 * (size_t)grp[i] + k];
    for (int k = 0; k < 3; k++) {
        pm[k] = ng ? pm[k] / ng : pk->bones[h->hand_bone].head[k];
        h->palm[k] = (float)pm[k];
    }
    if (ng >= FIT_MIN_POINTS * PALM_STRIPS) {
        double V[3][3];
        pts_cov_eig(pk, grp, ng, pm, V);
        double e3[3] = {V[0][2], V[1][2], V[2][2]};
        const BodyBone *bb = &pk->bones[h->hand_bone];
        double ax[3] = {bb->tail[0] - bb->head[0], bb->tail[1] - bb->head[1], bb->tail[2] - bb->head[2]};
        double a3 = v3d_dot(ax, e3);
        double u[3] = {ax[0] - a3 * e3[0], ax[1] - a3 * e3[1], ax[2] - a3 * e3[2]}, v[3];
        v3d_norm(u);
        v3d_cross(v, e3, u);
        double *vc = scratch;
        for (int i = 0; i < ng; i++) {
            double d[3];
            for (int k = 0; k < 3; k++) d[k] = pk->pt_pos[3 * (size_t)grp[i] + k] - pm[k];
            vc[i] = v3d_dot(d, v);
        }
        double *tmp = malloc(sizeof(double) * (size_t)ng);
        memcpy(tmp, vc, sizeof(double) * (size_t)ng);
        double v0 = quant(tmp, ng, 0.02), v1 = quant(tmp, ng, 0.98);
        free(tmp);
        uint32_t *sb = malloc(sizeof(uint32_t) * (size_t)ng);
        double *sc = malloc(sizeof(double) * 2 * (size_t)ng);
        for (int s = 0; s < PALM_STRIPS && sb && sc && h->nc < CAP_MAX; s++) {
            double lo = v0 + (v1 - v0) * s / PALM_STRIPS, hi = v0 + (v1 - v0) * (s + 1) / PALM_STRIPS;
            int m = 0;
            for (int i = 0; i < ng; i++)
                if ((vc[i] >= lo || s == 0) && (vc[i] < hi || s == PALM_STRIPS - 1)) sb[m++] = grp[i];
            if (m >= FIT_MIN_POINTS)
                fit_capsule(pk, sb, m, u, FIT_RADIUS_Q, h->hand_bone, &h->c[h->nc++], sc);
        }
        free(sb); free(sc);
    } else if (ng >= FIT_MIN_POINTS) {
        fit_capsule(pk, grp, ng, NULL, FIT_RADIUS_Q, h->hand_bone, &h->c[h->nc++], scratch);
    }
    for (uint32_t b = 0; b < pk->n_bones && h->nc < CAP_MAX; b++) {
        if ((int)b == h->hand_bone) continue;
        int m = 0;
        for (int i = 0; i < n; i++) if (dom[i] == (int)b) grp[m++] = all[i];
        if (m >= FIT_MIN_POINTS)
            fit_capsule(pk, grp, m, NULL, FIT_RADIUS_Q, (int)b, &h->c[h->nc++], scratch);
    }
    const BodyBone *hb = &pk->bones[h->hand_bone];
    double hax[3] = {hb->tail[0] - hb->head[0], hb->tail[1] - hb->head[1], hb->tail[2] - hb->head[2]};
    if (v3d_norm(hax) <= 1e-12) hax[0] = 1.0;
    for (uint32_t b = 0; b < pk->n_bones && h->nw < WRIST_MAX; b++) {
        if ((int)b == h->hand_bone || pk->bones[b].parent != h->hand_bone ||
            strstr(body_str(pk, pk->bones[b].name), "Finger")) continue;
        int m = 0;
        for (uint32_t p = me->point0; p < me->point0 + me->n_points; p++)
            if (dominant_bone(pk, p) == (int)b) grp[m++] = p;
        if (m >= FIT_MIN_POINTS)
            fit_capsule(pk, grp, m, hax, WRIST_RADIUS_Q, (int)b, &h->w[h->nw++], scratch);
    }
    free(all); free(grp); free(dom); free(scratch);
    h->ok = h->nc > 0;
    h->gate = 1.0;
    return 0;
}

static void fit_fore(const BodyPack *pk, int mesh, int side, const Hand *hand, Hand *f)
{
    memset(f, 0, sizeof *f);
    const char *pre = side ? "Bip001 R" : "Bip001 L", *skn = side ? "Skn_R" : "Skn_L";
    char nm[64];
    snprintf(nm, sizeof nm, "%s Forearm", pre);
    int fb = body_find_bone(pk, nm);
    if (fb < 0 || hand->hand_bone < 0 || hand->thigh < 0 || hand->calf < 0) return;
    f->hand_bone = fb; f->thigh = hand->thigh; f->calf = hand->calf;

    const BodyMesh *me = &pk->meshes[mesh];
    uint32_t *all = malloc(sizeof(uint32_t) * (me->n_points + 1));
    uint32_t *grp = malloc(sizeof(uint32_t) * (me->n_points + 1));
    int *dom = malloc(sizeof(int) * (me->n_points + 1));
    double *scratch = malloc(sizeof(double) * 2 * (me->n_points + 1));
    if (!all || !grp || !dom || !scratch) { free(all); free(grp); free(dom); free(scratch); return; }

    int n = 0;
    for (uint32_t p = me->point0; p < me->point0 + me->n_points; p++) {
        int b = dominant_bone(pk, p);
        if (b < 0) continue;
        const char *d = body_str(pk, pk->bones[b].name);
        if ((strncmp(d, pre, 8) == 0 || strncmp(d, skn, 5) == 0) && (strstr(d, "ForeArm") || strstr(d, "Forearm"))) {
            dom[n] = b; all[n++] = p;
        }
    }
    const float *h0 = pk->bones[fb].head, *h1 = pk->bones[hand->hand_bone].head;
    double u[3] = {h1[0] - h0[0], h1[1] - h0[1], h1[2] - h0[2]}, pm[3] = {0};
    if (v3d_norm(u) <= 1e-12) u[0] = 1.0;
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 3; k++) pm[k] += pk->pt_pos[3 * (size_t)all[i] + k];
    for (int k = 0; k < 3; k++) f->palm[k] = (float)(n ? pm[k] / n : h0[k]);
    for (uint32_t b = 0; b < pk->n_bones && f->nc < CAP_MAX; b++) {
        int m = 0;
        for (int i = 0; i < n; i++) if (dom[i] == (int)b) grp[m++] = all[i];
        if (m >= FIT_MIN_POINTS)
            fit_capsule(pk, grp, m, u, FIT_RADIUS_Q, (int)b, &f->c[f->nc++], scratch);
    }
    free(all); free(grp); free(dom); free(scratch);
    f->ok = f->nc > 0;
    f->gate = 1.0;
}

static int build_ring(const BodyPack *pk, int mesh, SkirtTouch *st)
{
    const BodyMesh *me = &pk->meshes[mesh];
    int32_t *idx = malloc(sizeof(int32_t) * (me->n_points + 1));
    st->ring0 = calloc((size_t)st->npt + 1, sizeof(uint32_t));
    st->hv = calloc(2 * (size_t)st->npt + 1, sizeof(float));
    st->dh = calloc(2 * (size_t)st->npt + 1, sizeof(double));
    st->leg_disp     = calloc(3 * (size_t)st->npt + 3, sizeof(float));
    st->leg_tmp      = calloc(3 * (size_t)st->npt + 3, sizeof(float));
    st->pin_w        = calloc((size_t)st->npt + 1, sizeof(float));
    st->layer_margin = calloc((size_t)st->npt + 1, sizeof(float));
    if (!idx || !st->ring0 || !st->hv || !st->dh || !st->leg_disp || !st->leg_tmp || !st->pin_w || !st->layer_margin) {
        free(idx);
        return -1;
    }
    for (uint32_t p = 0; p < me->n_points; p++) idx[p] = -1;
    for (int i = 0; i < st->npt; i++) idx[st->pt[i] - me->point0] = i;

    /* Compute vertical mobility weight per skirt vertex (armature Y-up: waist anchored, lower hem free to drape) */
    double ymin = 1e9, ymax = -1e9;
    for (int i = 0; i < st->npt; i++) {
        double y = pk->pt_pos[3 * (size_t)st->pt[i] + 1];
        if (y < ymin) ymin = y;
        if (y > ymax) ymax = y;
    }
    double yspan = fmax(ymax - ymin, 0.05);
    for (int i = 0; i < st->npt; i++) {
        double y = pk->pt_pos[3 * (size_t)st->pt[i] + 1];
        double top_frac = r_clampd((ymax - y) / yspan, 0.0, 1.0);
        st->pin_w[i] = (float)smooth01(0.02, 0.24, top_frac);
    }

    for (int pass = 0; pass < 2; pass++) {
        uint32_t *fill = NULL;
        if (pass == 1) {
            for (int i = 0; i < st->npt; i++) st->ring0[i + 1] += st->ring0[i];
            st->ring = malloc(sizeof(uint32_t) * ((size_t)st->ring0[st->npt] + 1));
            fill = calloc((size_t)st->npt + 1, sizeof(uint32_t));
            if (!st->ring || !fill) { free(fill); free(idx); return -1; }
        }
        for (uint32_t t = 0; t < me->n_tris; t++) {
            const uint32_t *tv = pk->tris + 3 * (size_t)(me->tri0 + t);
            int q[3];
            for (int c = 0; c < 3; c++) q[c] = idx[pk->vt_point[me->vert0 + tv[c]]];
            if (q[0] < 0 || q[1] < 0 || q[2] < 0) continue;
            for (int c = 0; c < 3; c++)
                for (int e = 1; e < 3; e++) {
                    int a = q[c], b = q[(c + e) % 3];
                    if (pass == 0) st->ring0[a + 1]++;
                    else st->ring[st->ring0[a] + fill[a]++] = (uint32_t)b;
                }
        }
        free(fill);
    }

    /* Classify outer white skirt vs inner purple lining using rest-pose radial normal & cylindrical envelope */
    {
        float *vn = calloc(3 * (size_t)st->npt + 3, sizeof(float));
        if (vn) {
            for (uint32_t t = 0; t < me->n_tris; t++) {
                const uint32_t *tv = pk->tris + 3 * (size_t)(me->tri0 + t);
                int q[3];
                for (int c = 0; c < 3; c++) q[c] = idx[pk->vt_point[me->vert0 + tv[c]]];
                if (q[0] < 0 || q[1] < 0 || q[2] < 0) continue;
                const float *a = pk->pt_pos + 3 * (size_t)st->pt[q[0]];
                const float *b = pk->pt_pos + 3 * (size_t)st->pt[q[1]];
                const float *c = pk->pt_pos + 3 * (size_t)st->pt[q[2]];
                float e1[3] = {b[0]-a[0], b[1]-a[1], b[2]-a[2]};
                float e2[3] = {c[0]-a[0], c[1]-a[1], c[2]-a[2]};
                float fn[3] = {
                    e1[1]*e2[2] - e1[2]*e2[1],
                    e1[2]*e2[0] - e1[0]*e2[2],
                    e1[0]*e2[1] - e1[1]*e2[0]
                };
                for (int k = 0; k < 3; k++) {
                    vn[3 * (size_t)q[k] + 0] += fn[0];
                    vn[3 * (size_t)q[k] + 1] += fn[1];
                    vn[3 * (size_t)q[k] + 2] += fn[2];
                }
            }
            /* Compute skirt axis center (cx, cz) from pelvis or skirt mean */
            double cx = 0.0, cz = 0.0;
            int pb = body_find_bone(pk, "Bip001 Pelvis");
            if (pb >= 0) {
                cx = pk->bones[pb].head[0];
                cz = pk->bones[pb].head[2];
            } else {
                for (int i = 0; i < st->npt; i++) {
                    cx += pk->pt_pos[3 * (size_t)st->pt[i] + 0];
                    cz += pk->pt_pos[3 * (size_t)st->pt[i] + 2];
                }
                if (st->npt > 0) { cx /= st->npt; cz /= st->npt; }
            }
            /* Build 16 (height) x 32 (azimuth) outer-shell max radius grid */
            enum { NY = 16, NT = 32 };
            double rmax[NY][NT];
            for (int iy = 0; iy < NY; iy++)
                for (int it = 0; it < NT; it++) rmax[iy][it] = 0.0;
            for (int i = 0; i < st->npt; i++) {
                const float *p = pk->pt_pos + 3 * (size_t)st->pt[i];
                double rx = p[0] - cx, rz = p[2] - cz;
                double r = sqrt(rx*rx + rz*rz);
                const float *n = vn + 3 * (size_t)i;
                double nl = sqrt((double)n[0]*n[0] + (double)n[1]*n[1] + (double)n[2]*n[2]) + 1e-12;
                double ndot = (r > 1e-5) ? ((n[0]*rx + n[2]*rz) / (nl * r)) : 1.0;
                if (ndot < -0.15) continue; /* only outward-facing vertices define the outer envelope */
                int iy = (int)floor(r_clampd((p[1] - ymin) / yspan, 0.0, 0.9999) * NY);
                double ang = atan2(rx, rz); /* [-pi, pi] */
                int it = (int)floor(((ang + 3.14159265358979323846) / (2.0 * 3.14159265358979323846)) * NT);
                if (it < 0) it = 0;
                if (it >= NT) it = NT - 1;
                if (r > rmax[iy][it]) rmax[iy][it] = r;
            }
            /* Assign per-vertex layered margin: outer white skirt gets OUTER margin, inner lining gets INNER margin */
            for (int i = 0; i < st->npt; i++) {
                const float *p = pk->pt_pos + 3 * (size_t)st->pt[i];
                double rx = p[0] - cx, rz = p[2] - cz;
                double r = sqrt(rx*rx + rz*rz);
                const float *n = vn + 3 * (size_t)i;
                double nl = sqrt((double)n[0]*n[0] + (double)n[1]*n[1] + (double)n[2]*n[2]) + 1e-12;
                double ndot = (r > 1e-5) ? ((n[0]*rx + n[2]*rz) / (nl * r)) : 1.0;
                int iy = (int)floor(r_clampd((p[1] - ymin) / yspan, 0.0, 0.9999) * NY);
                double ang = atan2(rx, rz);
                int it = (int)floor(((ang + 3.14159265358979323846) / (2.0 * 3.14159265358979323846)) * NT);
                if (it < 0) it = 0;
                if (it >= NT) it = NT - 1;
                /* Local outer envelope across immediate azimuth neighbors to avoid bin-edge jumps */
                double env = rmax[iy][it];
                double env_l = rmax[iy][(it + NT - 1) % NT];
                double env_r = rmax[iy][(it + 1) % NT];
                if (env_l > env) env = env_l;
                if (env_r > env) env = env_r;
                double depth = env - r;
                if (ndot < 0.08) {
                    /* Inward-facing or tangent lining/backface: strictly inner layer */
                    st->layer_margin[i] = (float)SKIRT_LEG_MARGIN_INNER;
                } else {
                    /* Strict outer-vs-inner separation: anything recessed > 2mm inside outer shell is inner lining */
                    double t_in = smooth01(0.0015, 0.0045, depth);
                    st->layer_margin[i] = (float)(SKIRT_LEG_MARGIN_OUTER * (1.0 - t_in) +
                                                  SKIRT_LEG_MARGIN_INNER * t_in);
                }
            }
            free(vn);
        } else {
            for (int i = 0; i < st->npt; i++) st->layer_margin[i] = (float)SKIRT_LEG_MARGIN_OUTER;
        }
    }
    free(idx);
    return 0;
}

SkirtTouch *skirt_touch_create(const BodyPack *pk, char *err, size_t errlen)
{
    int mesh = -1;
    size_t slen = 0;
    const char *sv = body_setting(pk, "skirt.mesh", &slen);
    if (sv && slen > 0) {
        char mname[128] = "";
        const char *q = memchr(sv, '"', slen);
        const char *e = q ? memchr(q + 1, '"', slen - (size_t)(q + 1 - sv)) : NULL;
        if (e && (size_t)(e - q - 1) < sizeof mname) {
            memcpy(mname, q + 1, (size_t)(e - q - 1));
            mname[e - q - 1] = '\0';
            mesh = body_find_mesh(pk, mname);
        }
    }
    if (mesh < 0) mesh = body_find_mesh(pk, "Robin_Body_1");
    if (mesh < 0) {
        for (uint32_t m = 0; m < pk->n_meshes; m++) {
            const char *mn = body_str(pk, pk->meshes[m].name);
            if (strstr(mn, "Body") || strstr(mn, "Skirt") || strstr(mn, "skirt")) { mesh = (int)m; break; }
        }
    }
    const BodyArray *ap = body_find_array(pk, "point_part");
    int ps = part_of(pk, "dynamics.part_names", "skirt");
    if (mesh < 0 || !ap || ap->dtype != BODY_ARRAY_U8 || ap->shape[0] != pk->n_points || ps < 0) {
        snprintf(err, errlen, "skirt_touch: missing body mesh, point_part, or skirt part");
        return NULL;
    }
    SkirtTouch *st = calloc(1, sizeof *st);
    if (!st) { snprintf(err, errlen, "skirt_touch: out of memory"); return NULL; }
    const uint8_t *part = pk->array_data + ap->offset;
    const BodyMesh *me = &pk->meshes[mesh];
    st->pt = malloc(sizeof(uint32_t) * (me->n_points + 1));
    st->disp = calloc(3 * (size_t)(me->n_points + 1), sizeof(float));
    if (!st->pt || !st->disp) { skirt_touch_free(st); snprintf(err, errlen, "skirt_touch: out of memory"); return NULL; }
    for (uint32_t p = me->point0; p < me->point0 + me->n_points; p++)
        if (part[p] == ps) st->pt[st->npt++] = p;
    for (int s = 0; s < 2; s++)
        if (fit_hand(pk, mesh, s, &st->h[s], err, errlen) != 0) { skirt_touch_free(st); return NULL; }
    for (int s = 0; s < 2; s++) fit_fore(pk, mesh, s, &st->h[s], &st->f[s]);
    for (int s = 0; s < 2; s++) fit_leg_collider(pk, mesh, part, ps, s, &st->h[s], &st->leg[s]);
    if (build_ring(pk, mesh, st) != 0) {
        skirt_touch_free(st);
        snprintf(err, errlen, "skirt_touch: out of memory");
        return NULL;
    }
    st->hold_radius = 0.14f;
    return st;
}

void skirt_touch_free(SkirtTouch *st)
{
    if (!st) return;
    free(st->pt); free(st->disp); free(st->ring0); free(st->ring); free(st->hv); free(st->dh);
    free(st->leg_disp); free(st->leg_tmp); free(st->pin_w); free(st->layer_margin);
    free(st);
}

int skirt_touch_forearm(SkirtTouch *st, int on)
{
    if (on && (!st->f[0].ok || !st->f[1].ok)) return -1;
    st->fore = on != 0;
    for (int s = 0; s < 2; s++) { st->f[s].gate = 1.0; st->f[s].have_prev = 0; }
    return 0;
}

void skirt_touch_set_hold(SkirtTouch *st, int active, const float anchor_arm[3],
                          const float pull_arm[3], float radius)
{
    if (!st) return;
    st->hold_on = active ? 1 : 0;
    if (active && anchor_arm && pull_arm) {
        for (int k = 0; k < 3; k++) {
            st->hold_anchor[k] = anchor_arm[k];
            st->hold_target[k] = pull_arm[k];
        }
        st->hold_radius = radius > 0.04f ? radius : 0.14f;
    } else {
        st->hold_target[0] = st->hold_target[1] = st->hold_target[2] = 0.0f;
    }
}

static void bounds(double hA, double dh, double Lp2, double tc, double dp2, double r, double rr, double *lo, double *hi)
{
    double kap = rr / r, dhs = dh * kap;
    double R2 = rr * rr - dp2, R = R2 > 0.0 ? sqrt(R2) : 0.0, Lp = sqrt(Lp2);
    double t0 = 0.0, t1 = 1.0, tlo, thi;
    if (Lp > 1e-9) {
        t0 = fmax(0.0, tc - R / Lp);
        t1 = fmin(1.0, tc + R / Lp);
        double L = sqrt(Lp2 + dhs * dhs), u = L > 1e-12 ? dhs * R / L : 0.0;
        tlo = tc - u / Lp;
        thi = tc + u / Lp;
    } else {
        tlo = dh > 0.0 ? 0.0 : 1.0;
        thi = dh > 0.0 ? 1.0 : 0.0;
    }
    tlo = r_clampd(tlo, t0, t1);
    thi = r_clampd(thi, t0, t1);
    double q0 = rr * rr - (dp2 + (tlo - tc) * (tlo - tc) * Lp2);
    double q1 = rr * rr - (dp2 + (thi - tc) * (thi - tc) * Lp2);
    *lo = hA + tlo * dh - (r / rr) * sqrt(q0 > 0.0 ? q0 : 0.0);
    *hi = hA + thi * dh + (r / rr) * sqrt(q1 > 0.0 ? q1 : 0.0);
}

static double cap_term(const Hand *h, const double *x, double hx, const double *A, const double *B, double r, double *veto)
{
    double rr = r + FADE_SIDE;
    double E[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]}, dh = v3d_dot(E, h->n);
    double Ep[3] = {E[0] - dh * h->n[0], E[1] - dh * h->n[1], E[2] - dh * h->n[2]}, Lp2 = v3d_dot(Ep, Ep);
    double w[3] = {x[0] - A[0], x[1] - A[1], x[2] - A[2]}, wh = v3d_dot(w, h->n);
    double wp[3] = {w[0] - wh * h->n[0], w[1] - wh * h->n[1], w[2] - wh * h->n[2]};
    double tc = Lp2 > 1e-18 ? v3d_dot(wp, Ep) / Lp2 : 0.0;
    double pp[3] = {wp[0] - tc * Ep[0], wp[1] - tc * Ep[1], wp[2] - tc * Ep[2]}, dp2 = v3d_dot(pp, pp);
    double tcl = r_clampd(tc, 0.0, 1.0);
    double delta = sqrt(dp2 + (tc - tcl) * (tc - tcl) * Lp2);
    double hA = v3d_dot(A, h->n);
    if (delta < r + VETO_SIDE) {
        double lo_r, top = hA + tcl * dh;
        if (delta < r) bounds(hA, dh, Lp2, tc, dp2, r, r, &lo_r, &top);
        *veto *= 1.0 - (1.0 - smooth01(r, r + VETO_SIDE, delta)) * smooth01(top - VETO_UP, top + VETO_UP, hx);
    }
    if (delta >= rr) return 0.0;
    double lo, hi;
    bounds(hA, dh, Lp2, tc, dp2, r, rr, &lo, &hi);
    double side = 1.0 - smooth01(r, rr, delta);
    double far = 1.0 - smooth01(hi - FADE_FAR, hi, hx);
    double s = hx - lo + MARGIN;
    double sp = s <= -SOFT ? 0.0 : s + SOFT * exp(-(s + SOFT) / SOFT);
    double cp = sp <= DMAX - KNEE ? sp : DMAX - KNEE * exp(-(sp - (DMAX - KNEE)) / KNEE);
    return side * far * cp;
}

static double hand_field(const Hand *h, const double *x, double *veto_out)
{
    double hx = v3d_dot(x, h->n), best = 0.0, veto = 1.0;
    for (int k = 0; k < h->nc; k++)
        best = fmax(best, cap_term(h, x, hx, h->A[k], h->B[k], h->c[k].r, &veto));
    for (int k = 0; k < h->nw; k++) {
        double D = cap_term(h, x, hx, h->WA[k], h->WB[k], h->w[k].r, &veto);
        if (D <= best) continue;
        double dmin = 1e9;
        for (int q = 0; q < h->nc; q++) dmin = fmin(dmin, seg_dist(x, h->A[q], h->B[q]) - h->c[q].r);
        best = fmax(best, D * (1.0 - smooth01(WRIST_NEAR0, WRIST_NEAR1, dmin)));
    }
    if (veto_out) *veto_out = veto;
    return veto * best;
}

static double cap_reach(const Capsule *c, const double *A, const double *B, const double *P)
{
    double r = c->r, rr = r + FADE_SIDE, ext = sqrt(rr * rr + (r + MARGIN + SOFT) * (r + MARGIN + SOFT));
    double da[3] = {A[0] - P[0], A[1] - P[1], A[2] - P[2]};
    double db[3] = {B[0] - P[0], B[1] - P[1], B[2] - P[2]};
    return fmax(v3d_len(da), v3d_len(db)) + ext;
}

static void pose_caps(const Capsule *cs, int n, const BodyFrame *fr, double (*A)[3], double (*B)[3], const double *P, double *reach)
{
    for (int k = 0; k < n; k++) {
        const float *M = fr->deform + 16 * (size_t)cs[k].bone;
        double a[3] = {cs[k].a[0], cs[k].a[1], cs[k].a[2]}, b[3] = {cs[k].b[0], cs[k].b[1], cs[k].b[2]};
        xform(M, a, A[k]); xform(M, b, B[k]);
        *reach = fmax(*reach, cap_reach(&cs[k], A[k], B[k], P));
    }
}

static void pose_hand(Hand *h, const BodyFrame *fr, double dt)
{
    double pr[3] = {h->palm[0], h->palm[1], h->palm[2]}, reach = 0.0;
    xform(fr->deform + 16 * (size_t)h->hand_bone, pr, h->P);
    pose_caps(h->c, h->nc, fr, h->A, h->B, h->P, &reach);
    pose_caps(h->w, h->nw, fr, h->WA, h->WB, h->P, &reach);
    h->reach = reach + 0.001;

    const float *T = fr->pose + 16 * (size_t)h->thigh, *K = fr->pose + 16 * (size_t)h->calf;
    double tp[3] = {T[12], T[13], T[14]}, kp[3] = {K[12], K[13], K[14]}, nn[3];
    seg_perp(h->P, tp, kp, nn);
    double nl = v3d_len(nn);
    for (int k = 0; k < 3; k++) h->n[k] = nl > 1e-9 ? nn[k] / nl : (k == 0 ? 1.0 : 0.0);

    if (dt > 0.0) {
        double I[16], loc[3];
        if (inv_affine(T, I)) {
            xform_d(I, h->P, loc);
            double v = 0.0;
            if (h->have_prev) {
                double q[3]; xform(T, h->prev_loc, q);
                double d[3] = {h->P[0] - q[0], h->P[1] - q[1], h->P[2] - q[2]};
                v = v3d_len(d) / dt;
            }
            memcpy(h->prev_loc, loc, sizeof loc); h->have_prev = 1;
            double want = 1.0 - smooth01(GATE_V0, GATE_V1, v), k = dt * 60.0;
            h->gate += r_clampd(want - h->gate, -GATE_FALL * k, GATE_RISE * k);
        }
    }
}

static void side_push(double Dh, const double *mh, double Df, const double *mf, double *want)
{
    if (Df <= 0.0 && Dh <= 0.0) return;
    double c = fmax(v3d_dot(mh, mf), 0.0);
    if (Df <= 0.0 || Dh * c >= Df) {
        for (int k = 0; k < 3; k++) want[k] += Dh * mh[k];
        return;
    }
    if (Dh <= 0.0 || Df * c >= Dh || 1.0 - c * c < 1e-9) {
        for (int k = 0; k < 3; k++) want[k] += Df * mf[k];
        return;
    }
    double wv[3];
    for (int k = 0; k < 3; k++) wv[k] = mf[k] - c * mh[k];
    double wl = v3d_len(wv), g = (Df - Dh * c) / wl;
    double gmax = DMAX * DMAX - Dh * Dh;
    gmax = gmax > 0.0 ? sqrt(gmax) : 0.0;
    if (g > gmax) g = gmax;
    for (int k = 0; k < 3; k++) want[k] += Dh * mh[k] + g * wv[k] / wl;
}

static inline int in_reach(const Hand *h, const double x[3])
{
    double dx[3] = {x[0] - h->P[0], x[1] - h->P[1], x[2] - h->P[2]};
    return v3d_dot(dx, dx) < h->reach * h->reach;
}

/* Tapered capsule SDF push-out with directional anti-tunneling (MagicaCloth Collider Penetration style):
 * When a leg is raised (thigh/calf tilted horizontally), skirt vertices MUST NEVER be pushed downward
 * underneath the leg (which splits the skirt open around the knee). If a vertex is below the limb axis,
 * project it UP AND OVER the top/front of the capsule along escape_up! */
static int tapered_cap_push(const double p[3], const double A[3], const double B[3],
                            double rA, double rB, double soft_shell, double out_push[3])
{
    double ab[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]};
    double ap[3] = {p[0] - A[0], p[1] - A[1], p[2] - A[2]};
    double l2 = v3d_dot(ab, ab);
    double t = l2 > 1e-12 ? r_clampd(v3d_dot(ap, ab) / l2, 0.0, 1.0) : 0.0;
    double diff[3] = {ap[0] - t * ab[0], ap[1] - t * ab[1], ap[2] - t * ab[2]};
    double dist = v3d_len(diff);
    double r = rA + t * (rB - rA);
    if (dist >= r + soft_shell) return 0;

    /* Detect raised limb: ab_unit.y > -0.82 means leg is lifted >= ~35 deg from vertical */
    double ab_len = sqrt(l2);
    double ab_y = ab_len > 1e-6 ? (ab[1] / ab_len) : -1.0;
    double lift_k = smooth01(-0.88, -0.35, ab_y);

    double n[3];
    if (dist > 1e-7) {
        n[0] = diff[0] / dist; n[1] = diff[1] / dist; n[2] = diff[2] / dist;
    } else {
        n[0] = 0.0; n[1] = 0.65; n[2] = 0.76;
        v3d_norm(n);
    }

    /* Anti-curtain-split guard: if leg is lifted and vertex is on the underside (n.y < 0.15),
     * project UP & OUTWARD over the top of the thigh instead of pushing downward under the knee! */
    if (lift_k > 0.05 && dist < r && n[1] < 0.15) {
        double esc[3] = { ab[0] * 0.25 + n[0] * 0.35, 0.85, ab[2] * 0.25 + n[2] * 0.35 };
        if (esc[2] < 0.15 && ab[2] > 0.05) esc[2] = 0.35;
        v3d_norm(esc);
        double proj = v3d_dot(diff, esc);
        double perp2 = fmax(0.0, dist * dist - proj * proj);
        double exit_s = -proj + sqrt(fmax(0.0, r * r - perp2)) + soft_shell * 0.28;
        /* Blend smoothly with standard radial push by lift_k */
        double rad_mag = (r - dist) + soft_shell * 0.28;
        for (int k = 0; k < 3; k++) {
            out_push[k] = (1.0 - lift_k) * (n[k] * rad_mag) + lift_k * (esc[k] * exit_s);
        }
        return 1;
    }

    double push_mag = 0.0;
    if (dist < r) {
        push_mag = (r - dist) + soft_shell * 0.28;
    } else if (soft_shell > 1e-6) {
        double u = 1.0 - (dist - r) / soft_shell;
        push_mag = soft_shell * 0.28 * u * u;
    }
    if (push_mag <= 1e-7) return 0;
    /* Add upward drape lift along +Y when pushed horizontally by a raised leg */
    double horiz = sqrt(n[0] * n[0] + n[2] * n[2]);
    out_push[0] = n[0] * push_mag;
    out_push[1] = n[1] * push_mag + horiz * push_mag * (0.16 + 0.30 * lift_k);
    out_push[2] = n[2] * push_mag;
    return 1;
}

static void apply_leg_and_hold(SkirtTouch *st, const BodyFrame *fr, double dt)
{
    if (!st || st->npt <= 0 || !st->leg_disp || !st->leg_tmp) return;
    float *pos = fr->pos;

    /* 1. Step finger hold-pinning spring-damper */
    if (dt > 0.0) {
        float fdt = (float)r_clampd(dt, 0.001, 0.04);
        float stiff = st->hold_on ? 190.0f : 120.0f;
        float damp  = st->hold_on ? 24.0f  : 14.5f;
        for (int k = 0; k < 3; k++) {
            float err = st->hold_target[k] - st->hold_cur[k];
            float acc = stiff * err - damp * st->hold_vel[k];
            st->hold_vel[k] += acc * fdt;
            st->hold_cur[k] += st->hold_vel[k] * fdt;
        }
        float cur2 = st->hold_cur[0]*st->hold_cur[0] + st->hold_cur[1]*st->hold_cur[1] + st->hold_cur[2]*st->hold_cur[2];
        float vel2 = st->hold_vel[0]*st->hold_vel[0] + st->hold_vel[1]*st->hold_vel[1] + st->hold_vel[2]*st->hold_vel[2];
        if (!st->hold_on && cur2 < 1e-8f && vel2 < 1e-7f) {
            st->hold_cur[0] = st->hold_cur[1] = st->hold_cur[2] = 0.0f;
            st->hold_vel[0] = st->hold_vel[1] = st->hold_vel[2] = 0.0f;
        }
    }

    int has_hold = (fabsf(st->hold_cur[0]) + fabsf(st->hold_cur[1]) + fabsf(st->hold_cur[2])) > 1e-5f;
    if (has_hold) {
        float rad = st->hold_radius > 0.04f ? st->hold_radius : 0.14f;
        float inv2s2 = 1.0f / (2.0f * (rad * 0.52f) * (rad * 0.52f));
        float r2max = (rad * 1.65f) * (rad * 1.65f);
        for (int i = 0; i < st->npt; i++) {
            float *pf = pos + 3 * (size_t)st->pt[i];
            float dx = pf[0] - st->hold_anchor[0];
            float dy = pf[1] - st->hold_anchor[1];
            float dz = pf[2] - st->hold_anchor[2];
            float d2 = dx*dx + dy*dy + dz*dz;
            if (d2 >= r2max) continue;
            float w = expf(-d2 * inv2s2) * (0.25f + 0.75f * st->pin_w[i]);
            pf[0] += st->hold_cur[0] * w;
            pf[1] += st->hold_cur[1] * w;
            pf[2] += st->hold_cur[2] * w;
        }
    }

    /* 2. Build live tapered leg capsules (left & right thigh + calf) */
    double hip[2][3], knee[2][3], ankle[2][3];
    int leg_ok[2] = {0, 0};
    for (int s = 0; s < 2; s++) {
        const LegCol *lg = &st->leg[s];
        if (!lg->ok || lg->thigh < 0 || lg->calf < 0) continue;
        const float *T = fr->pose + 16 * (size_t)lg->thigh;
        const float *K = fr->pose + 16 * (size_t)lg->calf;
        for (int k = 0; k < 3; k++) {
            hip[s][k]  = T[12 + k];
            knee[s][k] = K[12 + k];
        }
        if (lg->foot >= 0) {
            const float *F = fr->pose + 16 * (size_t)lg->foot;
            for (int k = 0; k < 3; k++) ankle[s][k] = F[12 + k];
        } else {
            for (int k = 0; k < 3; k++) ankle[s][k] = knee[s][k] + (knee[s][k] - hip[s][k]) * 0.92;
        }
        leg_ok[s] = 1;
    }
    if (!leg_ok[0] && !leg_ok[1]) return;

    /* 3. Compute raw tapered-capsule SDF push-out per skirt vertex */
    int any_hit = 0;
    for (int i = 0; i < st->npt; i++) {
        const float *pf = pos + 3 * (size_t)st->pt[i];
        double p[3] = {pf[0], pf[1], pf[2]};
        double want[3] = {0.0, 0.0, 0.0};
        double lm = st->layer_margin ? (double)st->layer_margin[i] : SKIRT_LEG_MARGIN_OUTER;
        double soft_s = (lm < 0.010) ? (SKIRT_LEG_SOFT * 0.45) : SKIRT_LEG_SOFT;
        for (int s = 0; s < 2; s++) {
            if (!leg_ok[s]) continue;
            const LegCol *lg = &st->leg[s];
            double dp[3];
            if (tapered_cap_push(p, hip[s], knee[s],
                                 lg->r_hip + lm, lg->r_knee + lm,
                                 soft_s, dp)) {
                want[0] += dp[0]; want[1] += dp[1]; want[2] += dp[2];
                any_hit = 1;
            }
            if (tapered_cap_push(p, knee[s], ankle[s],
                                 lg->r_knee + lm, lg->r_ankle + lm,
                                 soft_s * 0.85, dp)) {
                want[0] += dp[0]; want[1] += dp[1]; want[2] += dp[2];
                any_hit = 1;
            }
        }
        float *ld = st->leg_disp + 3 * (size_t)i;
        if (dt > 0.0) {
            double wlen = v3d_len(want);
            double clen = sqrt((double)ld[0]*ld[0] + (double)ld[1]*ld[1] + (double)ld[2]*ld[2]);
            /* Instant outward push to prevent clipping; smooth spring settle on release */
            double alpha = (wlen >= clen) ? 1.0 : (1.0 - exp(-fmax(dt, 0.016) * 18.0));
            for (int k = 0; k < 3; k++) ld[k] = (float)(ld[k] + (want[k] - ld[k]) * alpha);
        } else {
            for (int k = 0; k < 3; k++) ld[k] = (float)want[k];
        }
    }

    if (!any_hit) {
        /* Decay residual leg displacement smoothly if legs are no longer pressing skirt */
        int any_rem = 0;
        for (int i = 0; i < st->npt; i++) {
            float *ld = st->leg_disp + 3 * (size_t)i;
            if (fabsf(ld[0]) + fabsf(ld[1]) + fabsf(ld[2]) > 1e-5f) {
                any_rem = 1;
                float *pf = pos + 3 * (size_t)st->pt[i];
                pf[0] += ld[0]; pf[1] += ld[1]; pf[2] += ld[2];
            } else {
                ld[0] = ld[1] = ld[2] = 0.0f;
            }
        }
        if (!any_rem) return;
        return;
    }

    /* 4. XPBD-style 1-ring neighbor draping relaxation (3 Jacobi passes) */
    for (int pass = 0; pass < SKIRT_LEG_PASSES; pass++) {
        for (int i = 0; i < st->npt; i++) {
            uint32_t j0 = st->ring0[i], j1 = st->ring0[i + 1];
            const float *cur = st->leg_disp + 3 * (size_t)i;
            float *dst = st->leg_tmp + 3 * (size_t)i;
            if (j1 <= j0) {
                dst[0] = cur[0]; dst[1] = cur[1]; dst[2] = cur[2];
                continue;
            }
            float sx = 0.0f, sy = 0.0f, sz = 0.0f;
            float inv = 1.0f / (float)(j1 - j0);
            for (uint32_t j = j0; j < j1; j++) {
                const float *nb = st->leg_disp + 3 * (size_t)st->ring[j];
                sx += nb[0]; sy += nb[1]; sz += nb[2];
            }
            float mob = 0.25f + 0.75f * st->pin_w[i];
            dst[0] = (0.56f * cur[0] + 0.44f * sx * inv) * mob;
            dst[1] = (0.56f * cur[1] + 0.44f * sy * inv) * mob;
            dst[2] = (0.56f * cur[2] + 0.44f * sz * inv) * mob;
        }
        memcpy(st->leg_disp, st->leg_tmp, 3 * (size_t)st->npt * sizeof(float));
    }

    /* 5. Apply smoothed draping + final hard capsule SDF projection so ZERO penetration remains */
    for (int i = 0; i < st->npt; i++) {
        float *pf = pos + 3 * (size_t)st->pt[i];
        float *ld = st->leg_disp + 3 * (size_t)i;
        double p[3] = {pf[0] + ld[0], pf[1] + ld[1], pf[2] + ld[2]};
        double lm = st->layer_margin ? (double)st->layer_margin[i] : SKIRT_LEG_MARGIN_OUTER;
        for (int s = 0; s < 2; s++) {
            if (!leg_ok[s]) continue;
            const LegCol *lg = &st->leg[s];
            double dp[3];
            if (tapered_cap_push(p, hip[s], knee[s],
                                 lg->r_hip + lm, lg->r_knee + lm,
                                 0.0, dp)) {
                p[0] += dp[0]; p[1] += dp[1]; p[2] += dp[2];
                ld[0] += (float)dp[0]; ld[1] += (float)dp[1]; ld[2] += (float)dp[2];
            }
            if (tapered_cap_push(p, knee[s], ankle[s],
                                 lg->r_knee + lm, lg->r_ankle + lm,
                                 0.0, dp)) {
                p[0] += dp[0]; p[1] += dp[1]; p[2] += dp[2];
                ld[0] += (float)dp[0]; ld[1] += (float)dp[1]; ld[2] += (float)dp[2];
            }
        }
        pf[0] = (float)p[0];
        pf[1] = (float)p[1];
        pf[2] = (float)p[2];
    }
}

void skirt_touch_apply(SkirtTouch *st, const BodyPack *pk, BodyFrame *fr, double dt)
{
    (void)pk;
    float *pos = fr->pos;
    if (dt <= 0.0) {
        for (int i = 0; i < st->npt; i++) {
            const float *d = st->disp + 3 * (size_t)i;
            if (d[0] != 0.0f || d[1] != 0.0f || d[2] != 0.0f)
                for (int k = 0; k < 3; k++) pos[3 * (size_t)st->pt[i] + k] += d[k];
        }
        apply_leg_and_hold(st, fr, 0.0);
        return;
    }
    for (int s = 0; s < 2; s++) if (st->h[s].ok) pose_hand(&st->h[s], fr, dt);
    if (st->fore) {
        for (int s = 0; s < 2; s++) if (st->f[s].ok) pose_hand(&st->f[s], fr, dt);
        for (int i = 0; i < st->npt; i++) {
            const float *pf = pos + 3 * (size_t)st->pt[i];
            double x[3] = {pf[0], pf[1], pf[2]};
            for (int s = 0; s < 2; s++) {
                const Hand *h = &st->h[s];
                double Dh = 0.0, hveto = 1.0;
                if (h->ok && in_reach(h, x))
                    Dh = h->gate > 0.0 ? hand_field(h, x, &hveto) * h->gate : (hand_field(h, x, &hveto), 0.0);
                st->dh[2 * (size_t)i + s] = Dh;
                st->hv[2 * (size_t)i + s] = (float)hveto;
            }
        }
    }

    double kstep = STEP_MAX * fmin(dt * 60.0, 4.0);
    for (int i = 0; i < st->npt; i++) {
        float *pf = pos + 3 * (size_t)st->pt[i], *d = st->disp + 3 * (size_t)i;
        double x[3] = {pf[0], pf[1], pf[2]}, want[3] = {0};
        if (!st->fore) {
            for (int s = 0; s < 2; s++) {
                const Hand *h = &st->h[s];
                if (!h->ok || h->gate <= 0.0 || !in_reach(h, x)) continue;
                double D = hand_field(h, x, NULL) * h->gate;
                if (D > 0.0) for (int k = 0; k < 3; k++) want[k] -= D * h->n[k];
            }
        } else {
            for (int s = 0; s < 2; s++) {
                const Hand *h = &st->h[s], *f = &st->f[s];
                double Dh = st->dh[2 * (size_t)i + s], Df = 0.0;
                if (f->ok && f->gate > 0.0 && in_reach(f, x)) {
                    Df = hand_field(f, x, NULL) * f->gate;
                    if (Df > 0.0) {
                        double v = st->hv[2 * (size_t)i + s];
                        for (uint32_t j = st->ring0[i]; j < st->ring0[i + 1]; j++)
                            v = fmin(v, (double)st->hv[2 * (size_t)st->ring[j] + s]);
                        Df *= v;
                    }
                }
                double mh[3] = {-h->n[0], -h->n[1], -h->n[2]}, mf[3] = {-f->n[0], -f->n[1], -f->n[2]};
                side_push(Dh, mh, Df, mf, want);
            }
        }
        double wl = v3d_len(want);
        if (wl > DMAX) for (int k = 0; k < 3; k++) want[k] *= DMAX / wl;
        double ch[3] = {want[0] - d[0], want[1] - d[1], want[2] - d[2]}, cl = v3d_len(ch);
        if (cl > 0.0) {
            if (cl > kstep) {
                for (int k = 0; k < 3; k++) d[k] = (float)(d[k] + ch[k] * (kstep / cl));
            } else {
                for (int k = 0; k < 3; k++) d[k] = (float)want[k];
            }
        }
        if (d[0] != 0.0f || d[1] != 0.0f || d[2] != 0.0f)
            for (int k = 0; k < 3; k++) pf[k] += d[k];
    }

    apply_leg_and_hold(st, fr, dt);
}

int skirt_touch_points(const SkirtTouch *st, const uint32_t **pts, const float **disp)
{
    if (pts) *pts = st->pt;
    if (disp) *disp = st->disp;
    return st->npt;
}
