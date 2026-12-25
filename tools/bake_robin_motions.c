/* bake_robin_motions.c: offline baker. Samples Robin's authored ZZZ/HSR clips from robin.pack and exports
 * per-humanoid-slot WORLD-SPACE rotation deltas (pose * rest^-1, armature space = +Y up, +Z front) at 30 fps
 * into the compact "UMO1" asset consumed by uni_motion_lib.c, so every model (PMX/VRM/GLB) inherits Robin's real motion.
 *
 * build: gcc -std=c11 -O2 -Iengine/robin_core -Iengine/universal tools/bake_robin_motions.c engine/robin_core/body.c -lm -o bake
 * usage: bake robin.pack out.umo
 * Format (LE): "UMO1", u32 n_clips; per clip: char name[48], u32 flags(1=loop,2=idle), u32 nf, u32 slot_mask(bit per UniHumanBone);
 *   for each set slot: nf*4 f32 (w,x,y,z); then (if mask bit 0) nf*3 f32 hips offset in units of Robin hip-height. */
#include "body.h"
#include "anydoll_types.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct { UniHumanBone s; const char *n; } MAP[] = {
    {UNI_H_HIPS, "Bip001 Pelvis"}, {UNI_H_SPINE, "Bip001 Spine"}, {UNI_H_CHEST, "Bip001 Spine1"},
    {UNI_H_UPPER_CHEST, "Bip001 Spine2"}, {UNI_H_NECK, "Bip001 Neck"}, {UNI_H_HEAD, "Bip001 Head"},
    {UNI_H_L_SHOULDER, "Bip001 L Clavicle"}, {UNI_H_L_UPPER_ARM, "Bip001 L UpperArm"},
    {UNI_H_L_LOWER_ARM, "Bip001 L Forearm"}, {UNI_H_L_HAND, "Bip001 L Hand"},
    {UNI_H_R_SHOULDER, "Bip001 R Clavicle"}, {UNI_H_R_UPPER_ARM, "Bip001 R UpperArm"},
    {UNI_H_R_LOWER_ARM, "Bip001 R Forearm"}, {UNI_H_R_HAND, "Bip001 R Hand"},
    {UNI_H_L_UPPER_LEG, "Bip001 L Thigh"}, {UNI_H_L_LOWER_LEG, "Bip001 L Calf"},
    {UNI_H_L_FOOT, "Bip001 L Foot"}, {UNI_H_L_TOES, "Bip001 L Toe0"},
    {UNI_H_R_UPPER_LEG, "Bip001 R Thigh"}, {UNI_H_R_LOWER_LEG, "Bip001 R Calf"},
    {UNI_H_R_FOOT, "Bip001 R Foot"}, {UNI_H_R_TOES, "Bip001 R Toe0"},
};
#define NMAP ((int)(sizeof MAP / sizeof MAP[0]))

/* clips to bake: name substring, flags(1 loop, 2 idle) */
static const struct { const char *key; int flags; } PICK[] = {
    {"Robin_Ani_Gal_Idle", 3}, {"Robin_Ani_Idle_Loop", 3}, {"Robin_Ani_MC_Stand_Idle01_Loop", 3},
    {"Robin_Ani_Idle_AFK_Loop", 3}, {"Robin_Ani_UI_MainPage_01", 3}, {"Robin_Ani_UI_CharSel_Loop", 3},
    {"Robin_Ani_Gal_Happy_Loop", 1}, {"Robin_Ani_Gal_Shy_Loop", 1}, {"Robin_Ani_Gal_Surprise_Loop", 1},
    {"Robin_Ani_Gal_Think_Loop", 1}, {"Robin_Ani_MC_Stand_Think_Loop", 1},
    {"Robin_Ani_Gacha_Loop_02", 1}, {"Robin_Ani_Gacha_Loop", 1},
    {"Robin_Ani_UI_Skill", 1}, {"Robin_Ani_UI_Detail", 1}, {"Robin_Ani_UI_Equipment", 1},
    {"Robin_Ani_Idle_AFK", 0}, {"Robin_Ani_QuestStart", 0}, {"Robin_Ani_SwitchIn_Normal", 0},
    {"Robin_Ani_HSRTactic_SpecialSkill", 0}, {"Robin_Ani_Gacha_Start", 0}, {"Robin_Ani_UI_CharSel_Start", 0},
};

static void m2q(const float *m, float *q) { /* column-major 4x4 -> unit quat (w,x,y,z), columns normalized */
    float c0[3] = {m[0], m[1], m[2]}, c1[3] = {m[4], m[5], m[6]}, c2[3] = {m[8], m[9], m[10]};
    float *c[3] = {c0, c1, c2};
    for (int i = 0; i < 3; i++) { float l = sqrtf(c[i][0]*c[i][0]+c[i][1]*c[i][1]+c[i][2]*c[i][2]); if (l > 1e-8f) for (int k=0;k<3;k++) c[i][k]/=l; }
    float r00=c0[0], r10=c0[1], r20=c0[2], r01=c1[0], r11=c1[1], r21=c1[2], r02=c2[0], r12=c2[1], r22=c2[2];
    float tr = r00 + r11 + r22;
    if (tr > 0) { float s = sqrtf(tr + 1) * 2; q[0]=0.25f*s; q[1]=(r21-r12)/s; q[2]=(r02-r20)/s; q[3]=(r10-r01)/s; }
    else if (r00 > r11 && r00 > r22) { float s = sqrtf(1+r00-r11-r22)*2; q[0]=(r21-r12)/s; q[1]=0.25f*s; q[2]=(r01+r10)/s; q[3]=(r02+r20)/s; }
    else if (r11 > r22) { float s = sqrtf(1+r11-r00-r22)*2; q[0]=(r02-r20)/s; q[1]=(r01+r10)/s; q[2]=0.25f*s; q[3]=(r12+r21)/s; }
    else { float s = sqrtf(1+r22-r00-r11)*2; q[0]=(r10-r01)/s; q[1]=(r02+r20)/s; q[2]=(r12+r21)/s; q[3]=0.25f*s; }
    float l = sqrtf(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]); for (int i=0;i<4;i++) q[i]/=l;
}
static void qmul(float *o, const float *a, const float *b) {
    o[0]=a[0]*b[0]-a[1]*b[1]-a[2]*b[2]-a[3]*b[3]; o[1]=a[0]*b[1]+a[1]*b[0]+a[2]*b[3]-a[3]*b[2];
    o[2]=a[0]*b[2]-a[1]*b[3]+a[2]*b[0]+a[3]*b[1]; o[3]=a[0]*b[3]+a[1]*b[2]-a[2]*b[1]+a[3]*b[0];
}

int main(int argc, char **argv) {
    if (argc < 3) return 1;
    BodyPack pk; char err[256];
    if (body_load(&pk, argv[1], err, sizeof err)) { fprintf(stderr, "%s\n", err); return 1; }
    BodyFrame fr; body_frame_init(&fr, &pk);
    int bidx[NMAP]; float qrest[NMAP][4];
    for (int i = 0; i < NMAP; i++) { bidx[i] = body_find_bone(&pk, MAP[i].n); if (bidx[i] >= 0) m2q(pk.bones[bidx[i]].rest, qrest[i]); }
    int hp = bidx[0];
    float hip_h = pk.bones[hp].rest[13]; if (hip_h < 0.1f) hip_h = 1.0f;
    FILE *f = fopen(argv[2], "wb");
    fwrite("UMO1", 1, 4, f);
    uint32_t nc = 0; long ncpos = ftell(f); fwrite(&nc, 4, 1, f);
    for (size_t p = 0; p < sizeof PICK / sizeof PICK[0]; p++) {
        int ci = body_find_clip(&pk, PICK[p].key);
        if (ci < 0) continue;
        const BodyClip *c = &pk.clips[ci];
        uint32_t nf = (uint32_t)((c->n_frames - 1) * 30.0 / c->fps) + 1;
        if (nf < 2) continue;
        float *Q = malloc(sizeof(float) * 4 * nf * NMAP), *P = malloc(sizeof(float) * 3 * nf);
        float p0[3] = {0};
        for (uint32_t k = 0; k < nf; k++) {
            body_sample(&pk, ci, k * c->fps / 30.0, fr.chan); body_pose(&pk, &fr);
            for (int i = 0; i < NMAP; i++) {
                float *q = Q + 4 * ((size_t)i * nf + k);
                if (bidx[i] < 0) { q[0]=1; q[1]=q[2]=q[3]=0; continue; }
                float qp[4], qi[4] = {qrest[i][0], -qrest[i][1], -qrest[i][2], -qrest[i][3]};
                m2q(fr.pose + 16 * bidx[i], qp);
                qmul(q, qp, qi); /* world delta = pose * rest^-1 */
                if (k > 0) { float *pr = Q + 4 * ((size_t)i * nf + k - 1); if (pr[0]*q[0]+pr[1]*q[1]+pr[2]*q[2]+pr[3]*q[3] < 0) for (int a=0;a<4;a++) q[a]=-q[a]; }
            }
            const float *hpz = fr.pose + 16 * hp;
            if (k == 0) { p0[0]=hpz[12]; p0[1]=hpz[13]; p0[2]=hpz[14]; }
            P[3*k] = (hpz[12]-p0[0]) / hip_h; P[3*k+1] = (hpz[13]-p0[1]) / hip_h; P[3*k+2] = (hpz[14]-p0[2]) / hip_h;
        }
        char name[48] = {0}; snprintf(name, sizeof name, "%s", PICK[p].key + 10); /* strip "Robin_Ani_" */
        uint32_t flags = (uint32_t)PICK[p].flags, mask = 0;
        for (int i = 0; i < NMAP; i++) if (bidx[i] >= 0) mask |= 1u << MAP[i].s;
        fwrite(name, 1, 48, f); fwrite(&flags, 4, 1, f); fwrite(&nf, 4, 1, f); fwrite(&mask, 4, 1, f);
        for (int i = 0; i < NMAP; i++) if (bidx[i] >= 0) fwrite(Q + 4 * (size_t)i * nf, 4, 4 * nf, f);
        /* NOTE: slot order in file = MAP order restricted to mask; reader iterates MAP order identical via slot id ascending */
        fwrite(P, 4, 3 * nf, f);
        free(Q); free(P); nc++;
        fprintf(stderr, "baked %-40s %u frames\n", name, nf);
    }
    fseek(f, ncpos, SEEK_SET); fwrite(&nc, 4, 1, f); fclose(f);
    return 0;
}
