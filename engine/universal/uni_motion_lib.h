/* uni_motion_lib.h: Universal Robin-authored animation library ("UMO1") loader & 30fps quaternion sampler. */
#ifndef ANYDOLL_UNI_MOTION_LIB_H
#define ANYDOLL_UNI_MOTION_LIB_H

#include "anydoll_types.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct UniMotionClip {
    char name[48];
    char label[64];
    uint32_t flags;       /* bit 0 = loop, bit 1 = idle */
    uint32_t n_frames;
    uint32_t slot_mask;
    const float *slot_q[UNI_H_COUNT]; /* n_frames * 4 (w,x,y,z) world-space delta */
    const float *hips_pos;            /* n_frames * 3 (normalized by hip height) */
} UniMotionClip;

typedef struct UniMotionLib {
    uint8_t *raw;
    size_t raw_size;
    UniMotionClip *clips;
    uint32_t n_clips;
} UniMotionLib;

int  uni_motion_lib_load_mem(UniMotionLib *lib, const uint8_t *buf, size_t len);
int  uni_motion_lib_load_file(UniMotionLib *lib, const char *path);
void uni_motion_lib_free(UniMotionLib *lib);

int         uni_motion_lib_count(const UniMotionLib *lib);
const char *uni_motion_lib_label(const UniMotionLib *lib, int idx);
int         uni_motion_lib_find(const UniMotionLib *lib, const char *substr);
double      uni_motion_lib_duration(const UniMotionLib *lib, int idx);
int         uni_motion_lib_is_loop(const UniMotionLib *lib, int idx);

/* Sample world-space rotation deltas & normalized hips translation at time_sec (30fps). Returns 1 on success. */
int uni_motion_lib_sample(const UniMotionLib *lib, int clip_idx, double time_sec, int force_loop,
                          float out_q[UNI_H_COUNT][4], uint8_t out_has[UNI_H_COUNT], float out_hips_pos[3]);

#ifdef __cplusplus
}
#endif
#endif /* ANYDOLL_UNI_MOTION_LIB_H */
