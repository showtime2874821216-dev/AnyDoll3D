/* vmd_loader.h: Pure-C11 MMD Vocaloid Motion Data (.vmd) parser & universal humanoid retargeter. */
#ifndef ANYDOLL_VMD_LOADER_H
#define ANYDOLL_VMD_LOADER_H

#include "anydoll_types.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct VmdBoneKey {
    uint32_t frame;
    float pos[3];      /* right-handed meters (converted from MMD units) */
    float quat[4];     /* right-handed (w, x, y, z) world-aligned delta */
    uint8_t interp[16];/* MMD native cubic Bezier params: [X/Y/Z/R x1, y1, x2, y2] in 0..127 */
} VmdBoneKey;

typedef struct VmdMorphKey {
    uint32_t frame;
    float weight;
} VmdMorphKey;

typedef struct VmdBoneTrack {
    VmdBoneKey *keys;
    uint32_t count;
    uint32_t cap;
} VmdBoneTrack;

typedef struct VmdMorphTrack {
    VmdMorphKey *keys;
    uint32_t count;
    uint32_t cap;
} VmdMorphTrack;

typedef struct VmdMotion {
    char name[64];
    uint32_t max_frame;
    VmdBoneTrack  bones[UNI_H_COUNT];
    VmdMorphTrack morphs[UNI_E_COUNT];
    int has_hips_pos;
} VmdMotion;

int  vmd_load_mem(VmdMotion *v, const uint8_t *buf, size_t len, char *err, size_t errlen);
int  vmd_load_file(VmdMotion *v, const char *path, char *err, size_t errlen);
void vmd_free(VmdMotion *v);

/* Evaluate MMD native cubic Bezier interpolation curve (control points in 0..127) at t in [0,1]. */
float vmd_eval_bezier(float t, uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2);

/* Sample bone rotation delta (w,x,y,z) and optional hips translation at 30fps time_sec. Returns 1 if track exists. */
int   vmd_sample_bone(const VmdMotion *v, UniHumanBone slot, double time_sec, int loop, float out_q[4], float out_pos[3]);
float vmd_sample_morph(const VmdMotion *v, UniExprSlot slot, double time_sec, int loop);

#ifdef __cplusplus
}
#endif
#endif /* ANYDOLL_VMD_LOADER_H */
