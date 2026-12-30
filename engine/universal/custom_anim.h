/* custom_anim.h: Pure-C11 custom looping keyframe animation system (.adanim JSON)
 * with shortest-path quaternion SLERP, cubic Bezier easing, and Clamp/Wrap/Ping-Pong loop modes. */
#ifndef ANYDOLL_CUSTOM_ANIM_H
#define ANYDOLL_CUSTOM_ANIM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CUSTOM_ANIM_MAX_KEYS   256
#define CUSTOM_ANIM_MAX_BONES  256

enum {
    CUSTOM_EASE_LINEAR      = 0,
    CUSTOM_EASE_EASE_IN_OUT = 1,
    CUSTOM_EASE_EASE_OUT    = 2,
    CUSTOM_EASE_EASE_IN     = 3,
    CUSTOM_EASE_OVERSHOOT   = 4,
    CUSTOM_EASE_STEP        = 5,
    CUSTOM_EASE_BEZIER      = 6
};

enum {
    CUSTOM_LOOP_CLAMP    = 0,
    CUSTOM_LOOP_WRAP     = 1,
    CUSTOM_LOOP_PINGPONG = 2
};

typedef struct CustomAnimBone {
    int   bone_id;
    float quat[4]; /* (w, x, y, z) */
} CustomAnimBone;

typedef struct CustomAnimKey {
    float           time_sec;
    int             easing;
    float           bezier[4]; /* x1, y1, x2, y2 */
    float           hips_pos[3];
    CustomAnimBone *bones;
    int             n_bones;
} CustomAnimKey;

typedef struct CustomAnimClip {
    char           name[64];
    int            rig_format;   /* 1 = Robin, 2 = Universal */
    float          fps;          /* default 30.0 */
    float          duration_sec; /* default 3.0 */
    int            loop_mode;    /* CUSTOM_LOOP_* */
    float          speed;        /* default 1.0 */
    int            active;       /* 1 when custom anim drives pose */
    int            playing;      /* 1 when advancing time */
    float          cur_time;
    int            dir;          /* +1 / -1 for ping-pong */
    CustomAnimKey *keys;
    int            count;
    int            cap;
} CustomAnimClip;

void custom_anim_init(CustomAnimClip *c);
void custom_anim_free(CustomAnimClip *c);
void custom_anim_clear(CustomAnimClip *c);

/* Insert or replace (if within 0.015s) a keyframe; returns key index or -1 on error. */
int  custom_anim_set_key(CustomAnimClip *c, float time_sec, int easing, const float bezier4[4],
                         const float hips_pos[3], const int *bone_ids, const float *quats_wxyz, int n_bones);
int  custom_anim_delete_key(CustomAnimClip *c, int idx);
int  custom_anim_dup_key(CustomAnimClip *c, int src_idx, float dst_time_sec);

/* Advance playback time according to loop_mode & speed. */
void custom_anim_step(CustomAnimClip *c, float dt);

/* Evaluate interpolated hips_pos & sparse bone quaternions at time_sec.
 * Returns number of output bones written (<= max_bones). */
int  custom_anim_eval(const CustomAnimClip *c, float time_sec,
                      float out_hips[3], int *out_bone_ids, float *out_quats_wxyz, int max_bones);

/* Serialize clip to .adanim JSON (returns byte length written, or -1 if buffer too small). */
int  custom_anim_serialize_json(const CustomAnimClip *c, char *out_buf, size_t cap);

/* Deserialize .adanim JSON into clip (returns 1 on success, 0 on parse failure). */
int  custom_anim_deserialize_json(CustomAnimClip *c, const char *json);

#ifdef __cplusplus
}
#endif
#endif /* ANYDOLL_CUSTOM_ANIM_H */
