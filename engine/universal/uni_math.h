/* uni_math.h: Self-contained C11 3D vector, quaternion (w,x,y,z), and column-major mat4 helpers. */
#ifndef ANYDOLL_UNI_MATH_H
#define ANYDOLL_UNI_MATH_H

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline float um_clampf(float x, float lo, float hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}

static inline float um_v3_dot(const float a[3], const float b[3]) {
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}

static inline void um_v3_cross(float o[3], const float a[3], const float b[3]) {
    float x = a[1]*b[2] - a[2]*b[1];
    float y = a[2]*b[0] - a[0]*b[2];
    float z = a[0]*b[1] - a[1]*b[0];
    o[0] = x; o[1] = y; o[2] = z;
}

static inline float um_v3_len(const float a[3]) {
    return sqrtf(um_v3_dot(a, a));
}

static inline float um_v3_norm(float a[3]) {
    float l = um_v3_len(a);
    if (l > 1e-8f) { float inv = 1.0f / l; a[0] *= inv; a[1] *= inv; a[2] *= inv; }
    return l;
}

static inline void um_q_id(float q[4]) { q[0] = 1.0f; q[1] = q[2] = q[3] = 0.0f; }

static inline void um_q_norm(float q[4]) {
    float l = sqrtf(q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3]);
    if (l > 1e-8f) { float inv = 1.0f / l; q[0] *= inv; q[1] *= inv; q[2] *= inv; q[3] *= inv; }
    else { um_q_id(q); }
}

static inline void um_q_conj(float o[4], const float q[4]) {
    o[0] = q[0]; o[1] = -q[1]; o[2] = -q[2]; o[3] = -q[3];
}

static inline void um_q_mul(float o[4], const float a[4], const float b[4]) {
    float w = a[0]*b[0] - a[1]*b[1] - a[2]*b[2] - a[3]*b[3];
    float x = a[0]*b[1] + a[1]*b[0] + a[2]*b[3] - a[3]*b[2];
    float y = a[0]*b[2] - a[1]*b[3] + a[2]*b[0] + a[3]*b[1];
    float z = a[0]*b[3] + a[1]*b[2] - a[2]*b[1] + a[3]*b[0];
    o[0] = w; o[1] = x; o[2] = y; o[3] = z;
}

static inline void um_q_axis_angle(float q[4], float ax, float ay, float az, float rad) {
    float v[3] = {ax, ay, az};
    if (um_v3_norm(v) < 1e-8f) { um_q_id(q); return; }
    float h = rad * 0.5f, s = sinf(h);
    q[0] = cosf(h); q[1] = v[0]*s; q[2] = v[1]*s; q[3] = v[2]*s;
}

static inline void um_q_euler_yxz(float q[4], float yaw_y, float pitch_x, float roll_z) {
    float qy[4], qx[4], qz[4], tmp[4];
    um_q_axis_angle(qy, 0, 1, 0, yaw_y);
    um_q_axis_angle(qx, 1, 0, 0, pitch_x);
    um_q_axis_angle(qz, 0, 0, 1, roll_z);
    um_q_mul(tmp, qy, qx);
    um_q_mul(q, tmp, qz);
    um_q_norm(q);
}

static inline void um_q_from_to(float q[4], const float from[3], const float to[3]) {
    float a[3] = {from[0], from[1], from[2]}, b[3] = {to[0], to[1], to[2]};
    if (um_v3_norm(a) < 1e-8f || um_v3_norm(b) < 1e-8f) { um_q_id(q); return; }
    float d = um_v3_dot(a, b);
    if (d > 0.99999f) { um_q_id(q); return; }
    if (d < -0.99999f) {
        float ortho[3] = { fabsf(a[0]) < 0.8f ? 1.0f : 0.0f, fabsf(a[0]) < 0.8f ? 0.0f : 1.0f, 0.0f };
        float ax[3]; um_v3_cross(ax, a, ortho); um_v3_norm(ax);
        q[0] = 0.0f; q[1] = ax[0]; q[2] = ax[1]; q[3] = ax[2];
        return;
    }
    float cr[3]; um_v3_cross(cr, a, b);
    q[0] = 1.0f + d; q[1] = cr[0]; q[2] = cr[1]; q[3] = cr[2];
    um_q_norm(q);
}

static inline void um_q_rot_v3(float o[3], const float q[4], const float v[3]) {
    float qv[3] = {q[1], q[2], q[3]}, t[3], c[3];
    um_v3_cross(t, qv, v);
    t[0] *= 2.0f; t[1] *= 2.0f; t[2] *= 2.0f;
    um_v3_cross(c, qv, t);
    o[0] = v[0] + q[0]*t[0] + c[0];
    o[1] = v[1] + q[0]*t[1] + c[1];
    o[2] = v[2] + q[0]*t[2] + c[2];
}

static inline void um_m4_id(float m[16]) {
    memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static inline void um_m4_mul(float o[16], const float a[16], const float b[16]) {
    float r[16];
    for (int c = 0; c < 4; c++) {
        for (int row = 0; row < 4; row++) {
            r[c*4 + row] = a[0*4 + row]*b[c*4 + 0] + a[1*4 + row]*b[c*4 + 1]
                         + a[2*4 + row]*b[c*4 + 2] + a[3*4 + row]*b[c*4 + 3];
        }
    }
    memcpy(o, r, sizeof r);
}

static inline void um_m4_trs(float m[16], const float t[3], const float q0[4], const float s[3]) {
    float q[4] = {q0[0], q0[1], q0[2], q0[3]};
    um_q_norm(q);
    float w = q[0], x = q[1], y = q[2], z = q[3];
    float xx = x*x, yy = y*y, zz = z*z;
    float xy = x*y, xz = x*z, yz = y*z;
    float wx = w*x, wy = w*y, wz = w*z;

    m[0]  = (1.0f - 2.0f*(yy + zz)) * s[0];
    m[1]  = (2.0f*(xy + wz))        * s[0];
    m[2]  = (2.0f*(xz - wy))        * s[0];
    m[3]  = 0.0f;

    m[4]  = (2.0f*(xy - wz))        * s[1];
    m[5]  = (1.0f - 2.0f*(xx + zz)) * s[1];
    m[6]  = (2.0f*(yz + wx))        * s[1];
    m[7]  = 0.0f;

    m[8]  = (2.0f*(xz + wy))        * s[2];
    m[9]  = (2.0f*(yz - wx))        * s[2];
    m[10] = (1.0f - 2.0f*(xx + yy)) * s[2];
    m[11] = 0.0f;

    m[12] = t[0]; m[13] = t[1]; m[14] = t[2]; m[15] = 1.0f;
}

static inline void um_m4_pt(float o[3], const float m[16], const float p[3]) {
    float x = m[0]*p[0] + m[4]*p[1] + m[8]*p[2]  + m[12];
    float y = m[1]*p[0] + m[5]*p[1] + m[9]*p[2]  + m[13];
    float z = m[2]*p[0] + m[6]*p[1] + m[10]*p[2] + m[14];
    o[0] = x; o[1] = y; o[2] = z;
}

static inline void um_m4_vec(float o[3], const float m[16], const float v[3]) {
    float x = m[0]*v[0] + m[4]*v[1] + m[8]*v[2];
    float y = m[1]*v[0] + m[5]*v[1] + m[9]*v[2];
    float z = m[2]*v[0] + m[6]*v[1] + m[10]*v[2];
    o[0] = x; o[1] = y; o[2] = z;
}

static inline void um_m4_to_quat(float q[4], const float m[16]) {
    float c0[3] = {m[0], m[1], m[2]};
    float c1[3] = {m[4], m[5], m[6]};
    float c2[3] = {m[8], m[9], m[10]};
    um_v3_norm(c0); um_v3_norm(c1); um_v3_norm(c2);
    float m00 = c0[0], m10 = c0[1], m20 = c0[2];
    float m01 = c1[0], m11 = c1[1], m21 = c1[2];
    float m02 = c2[0], m12 = c2[1], m22 = c2[2];
    float tr = m00 + m11 + m22;
    if (tr > 0.0f) {
        float s = sqrtf(tr + 1.0f) * 2.0f;
        q[0] = 0.25f * s;
        q[1] = (m21 - m12) / s;
        q[2] = (m02 - m20) / s;
        q[3] = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        float s = sqrtf(1.0f + m00 - m11 - m22) * 2.0f;
        q[0] = (m21 - m12) / s;
        q[1] = 0.25f * s;
        q[2] = (m01 + m10) / s;
        q[3] = (m02 + m20) / s;
    } else if (m11 > m22) {
        float s = sqrtf(1.0f + m11 - m00 - m22) * 2.0f;
        q[0] = (m02 - m20) / s;
        q[1] = (m01 + m10) / s;
        q[2] = 0.25f * s;
        q[3] = (m12 + m21) / s;
    } else {
        float s = sqrtf(1.0f + m22 - m00 - m11) * 2.0f;
        q[0] = (m10 - m01) / s;
        q[1] = (m02 + m20) / s;
        q[2] = (m12 + m21) / s;
        q[3] = 0.25f * s;
    }
    um_q_norm(q);
}

static inline void um_m4_inv(float out[16], const float m[16]) {
    double a[4][8];
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            a[r][c] = (double)m[c*4 + r];
            a[r][4 + c] = (r == c) ? 1.0 : 0.0;
        }
    }
    for (int c = 0; c < 4; c++) {
        int p = c;
        for (int r = c + 1; r < 4; r++)
            if (fabs(a[r][c]) > fabs(a[p][c])) p = r;
        if (p != c) {
            for (int k = 0; k < 8; k++) { double t = a[c][k]; a[c][k] = a[p][k]; a[p][k] = t; }
        }
        double d = fabs(a[c][c]) > 1e-20 ? a[c][c] : 1e-20;
        for (int k = 0; k < 8; k++) a[c][k] /= d;
        for (int r = 0; r < 4; r++) {
            if (r != c && a[r][c] != 0.0) {
                double f = a[r][c];
                for (int k = 0; k < 8; k++) a[r][k] -= f * a[c][k];
            }
        }
    }
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            out[c*4 + r] = (float)a[r][4 + c];
}

static inline void um_m4_decompose(const float m[16], float t[3], float q[4], float s[3]) {
    t[0] = m[12]; t[1] = m[13]; t[2] = m[14];
    float c0[3] = {m[0], m[1], m[2]};
    float c1[3] = {m[4], m[5], m[6]};
    float c2[3] = {m[8], m[9], m[10]};
    s[0] = um_v3_len(c0); s[1] = um_v3_len(c1); s[2] = um_v3_len(c2);
    if (s[0] < 1e-7f) s[0] = 1.0f;
    if (s[1] < 1e-7f) s[1] = 1.0f;
    if (s[2] < 1e-7f) s[2] = 1.0f;
    /* Check determinant sign for reflection */
    float cr[3]; um_v3_cross(cr, c0, c1);
    if (um_v3_dot(cr, c2) < 0.0f) s[0] = -s[0];
    float rot[16]; um_m4_id(rot);
    for (int i = 0; i < 3; i++) {
        rot[i]     = m[i]     / s[0];
        rot[4 + i] = m[4 + i] / s[1];
        rot[8 + i] = m[8 + i] / s[2];
    }
    um_m4_to_quat(q, rot);
}

static inline void um_m4_perspective(float m[16], float fovy_rad, float aspect, float zn, float zf) {
    memset(m, 0, 16 * sizeof(float));
    float f = 1.0f / tanf(fovy_rad * 0.5f);
    m[0]  = f / (aspect > 1e-4f ? aspect : 1.0f);
    m[5]  = f;
    m[10] = (zf + zn) / (zn - zf);
    m[11] = -1.0f;
    m[14] = (2.0f * zf * zn) / (zn - zf);
}

static inline void um_m4_lookat(float m[16], const float eye[3], const float center[3], const float up[3]) {
    float f[3] = {center[0]-eye[0], center[1]-eye[1], center[2]-eye[2]};
    um_v3_norm(f);
    float s[3]; um_v3_cross(s, f, up); um_v3_norm(s);
    float u[3]; um_v3_cross(u, s, f);
    um_m4_id(m);
    m[0] = s[0];  m[4] = s[1];  m[8]  = s[2];  m[12] = -um_v3_dot(s, eye);
    m[1] = u[0];  m[5] = u[1];  m[9]  = u[2];  m[13] = -um_v3_dot(u, eye);
    m[2] = -f[0]; m[6] = -f[1]; m[10] = -f[2]; m[14] =  um_v3_dot(f, eye);
}

#endif /* ANYDOLL_UNI_MATH_H */
