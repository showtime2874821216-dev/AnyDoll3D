/* live_app.h: portable pure-C11 live character controller (v3.0: free 6-DOF cam, direct IK pose, spring grab, full clips). */
#ifndef ROBIN_LIVE_APP_H
#define ROBIN_LIVE_APP_H

#include <stddef.h>
#include <stdint.h>
#include "body.h"
#include "motion.h"
#include "skirt_touch.h"
#include "pupil.h"
#include "geom.h"
#include "robin_physics.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum RobinKey {
    ROBIN_KEY_NONE = 0,
    ROBIN_KEY_ESC, ROBIN_KEY_LEFT, ROBIN_KEY_RIGHT, ROBIN_KEY_ENTER,
    ROBIN_KEY_G, ROBIN_KEY_U, ROBIN_KEY_SPACE, ROBIN_KEY_P,
    ROBIN_KEY_H, ROBIN_KEY_J, ROBIN_KEY_K, ROBIN_KEY_O,
    ROBIN_KEY_1, ROBIN_KEY_2, ROBIN_KEY_3, ROBIN_KEY_4,
    ROBIN_KEY_5, ROBIN_KEY_6, ROBIN_KEY_7,
    ROBIN_KEY_BACKSPACE, ROBIN_KEY_X, ROBIN_KEY_I, ROBIN_KEY_L,
    ROBIN_KEY_B, ROBIN_KEY_A, ROBIN_KEY_F, ROBIN_KEY_M, ROBIN_KEY_T,
    ROBIN_KEY_F1, ROBIN_KEY_F2, ROBIN_KEY_F3, ROBIN_KEY_F4,
    ROBIN_KEY_HOME, ROBIN_KEY_R, ROBIN_KEY_0
} RobinKey;

enum { ROBIN_CAM_FULL = 0, ROBIN_CAM_WAIST = 1, ROBIN_CAM_FACE = 2, ROBIN_CAM_BEHIND = 3 };

typedef struct LiveCam {
    DrawOrbit o;
    float sole, top, zw, pw, fit_w, fit_h, fit_d;
    float from[5], to[5], fo[3], head0[3];
    float sp_rem[3], sp_vel[3];   /* critically-damped spring inertia residual & velocity (yaw, pitch, zoom) */
    double t0, dur;
    int easing, follow, head;
} LiveCam;

typedef struct LiveApp {
    const BodyPack *pk;
    Motion *m;
    Pupil *pu;
    BodyFrame fr, full;           /* fr: active pose; full: lazily allocated if eye switches on */
    DrawView view;
    LiveCam cam;
    float sole, top, ground, th, off[3];
    int in_place, look_cam, blinks, mouth_on;
    float look_yaw_ov, look_pitch_ov;
    float cur_look_yaw, cur_look_pitch;
    float cur_eye_yaw, cur_eye_pitch;
    double look_ov_until;
    uint32_t brng;
    double t, cam_t, next_blink, mouth_t0;
    long steps;
    int *mkey, *face, n_face, face_cur;
    float *mval, *sk_save;
    int pu_all, sq_on, gl_on, eye[4];
    SkirtTouch *st_hand, *st_fore;
    int sk_hand, sk_fore, sel, paused, dirty, closed, repose;
    int pose_dirty;               /* 1 when fr->pos changed; 0 on camera-only redraw while paused */

    /* v3.0 Direct On-Model Pose & IK Overrides (per bone quaternion (w,x,y,z) + root offset) */
    float *bone_q_ov;             /* n_bones * 4, initialized to identity (1,0,0,0) */
    uint8_t *bone_ov_used;        /* n_bones */
    float hips_pos_ov[3];         /* world/local pelvis shift */
    int has_bone_ov;

    /* v3.9.90+ Granular Facial Shape-Key Overrides & Persistent Eye Gaze Lock */
    float *shape_ov;              /* n_shapes, [0..1.2] manual blendshape overrides */
    uint8_t *shape_ov_used;       /* n_shapes */
    int has_shape_ov;
    int manual_eye_shape_active;  /* 1 = suppress auto-blink while manual eye shape is active */
    int eye_gaze_lock;            /* 1 = persistent manual eye gaze override */
    float manual_eye_yaw;         /* radians (-0.75..+0.75) */
    float manual_eye_pitch;       /* radians (-0.45..+0.45) */
    float manual_eye_head_follow; /* [0..1] 0=eyes only, 1=head follows */
    float manual_eye_converge;    /* [-0.35..+0.35] inward/outward eye convergence */

    /* v4.0 Real-Time XPBD/Verlet Multi-Body, Soft-Tissue & Full-Body Muscle Physics */
    RobinPhysWorld phys;

    /* v3.0 Direct Raw Clip Player (unlocks all 20+ full-body animations in robin.pack) */
    int raw_clip_idx;             /* -1 = normal motion state machine */
    double raw_clip_t;
    int raw_clip_loop;
} LiveApp;

int live_app_init(LiveApp *a, const BodyPack *pk, int in_place, int auto_blinks,
                  double aspect, char *err, size_t errlen);
void live_app_free(LiveApp *a);
void live_app_resize(LiveApp *a, double aspect);
int live_app_step(LiveApp *a, double dt, double aspect);
void live_app_key(LiveApp *a, int key, int shift_down);
void live_app_orbit_delta(LiveApp *a, float dx_px, float dy_px);
void live_app_pan_delta(LiveApp *a, float dx_px, float dy_px, int viewport_h);
void live_app_zoom_delta(LiveApp *a, float notches);
void live_app_preset(LiveApp *a, int preset_0_to_3);
void live_app_mood(LiveApp *a, int mood_0_to_6);
void live_app_gesture_play(LiveApp *a, int hold_forever);
void live_app_play_raw_clip(LiveApp *a, int clip_idx, int loop);
void live_app_add_bone_world_rot(LiveApp *a, int bone_idx, const float axis_world[3], float angle_rad);
void live_app_add_spring_impulse(LiveApp *a, int bone_idx, const float axis_world[3], float vel_rad_s, float disp_rad);
void live_app_set_gyro(LiveApp *a, float gx, float gy);
void live_app_set_look(LiveApp *a, float yaw_rad, float pitch_rad);
void live_app_set_physics(LiveApp *a, int enabled);
void live_app_phys_impulse_soft(LiveApp *a, int soft_idx, const float imp_world[3]);
void live_app_phys_impulse_head(LiveApp *a, const float axis_world[3], float omega_rad_s);
void live_app_phys_impulse_chain(LiveApp *a, int bone_idx, const float imp_world[3]);
void live_app_phys_swipe(LiveApp *a, const float vel_world[3]);
void live_app_set_skirt_hold(LiveApp *a, int active, const float anchor_arm[3],
                             const float pull_arm[3], float radius);
void live_app_clear_bone_overrides(LiveApp *a);
void live_app_set_shape_override(LiveApp *a, int shape_idx, float weight);
void live_app_clear_shape_overrides(LiveApp *a);
void live_app_set_eye_gaze(LiveApp *a, int lock, float yaw_rad, float pitch_rad,
                           float head_follow, float converge);
void live_app_repose_now(LiveApp *a);
void live_app_status_text(const LiveApp *a, char *buf, size_t cap);
const char *live_app_selected_gesture(const LiveApp *a);
int live_app_gesture_count(const LiveApp *a);
const char *live_app_gesture_name(const LiveApp *a, int idx);
void live_app_select_gesture(LiveApp *a, int idx);

#ifdef __cplusplus
}
#endif
#endif
