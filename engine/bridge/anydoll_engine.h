/* anydoll_engine.h: Unified pure-C11 dual-pipeline 3D character engine facade (v3.0.0).
 * Seamlessly runs BOTH:
 *  - Mode A: Native Robin-in-C ZZZ 4-map PBR-Toon CharPack (.pack + look.side + WebP/PNG/RTEX)
 *  - Mode B: Universal Anime Doll Engine (direct .vrm 0.x/1.0, .glb 2.0, .pmx 2.0/2.1, .vmd motion, built-in demo)
 */
#ifndef ANYDOLL_ENGINE_H
#define ANYDOLL_ENGINE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum AnyDollMode {
    ANYDOLL_MODE_NONE = 0,
    ANYDOLL_MODE_UNIVERSAL = 1,
    ANYDOLL_MODE_ROBIN_PACK = 2
} AnyDollMode;

#define ANYDOLL_HANDLE_COUNT 21
#define ANYDOLL_TOOL_MOVE    0
#define ANYDOLL_TOOL_ROTATE  1
#define ANYDOLL_AXIS_FREE    0
#define ANYDOLL_AXIS_X       1
#define ANYDOLL_AXIS_Y       2
#define ANYDOLL_AXIS_Z       3

typedef struct AnyDollEngine AnyDollEngine;

AnyDollEngine *anydoll_create(void);
void           anydoll_destroy(AnyDollEngine *e);

/* Model & Motion Loading */
int  anydoll_load_demo(AnyDollEngine *e, char *err, size_t errlen);
int  anydoll_load_glb_vrm(AnyDollEngine *e, const char *path, char *err, size_t errlen);
int  anydoll_load_pmx(AnyDollEngine *e, const char *path, char *err, size_t errlen);
int  anydoll_load_robin_pack(AnyDollEngine *e, const char *pack_path, const char *look_side_path, char *err, size_t errlen);
int  anydoll_load_vmd(AnyDollEngine *e, const char *vmd_path, char *err, size_t errlen);
void anydoll_stop_vmd(AnyDollEngine *e);
int  anydoll_has_vmd(const AnyDollEngine *e);
int  anydoll_load_motion_lib(AnyDollEngine *e, const char *umo_path);

/* GL Lifecycle */
int  anydoll_gl_init(AnyDollEngine *e, int width, int height, int gpu_tier, char *err, size_t errlen);
void anydoll_gl_resize(AnyDollEngine *e, int width, int height);
void anydoll_gl_release(AnyDollEngine *e);
void anydoll_step_and_render(AnyDollEngine *e, double dt);

/* Texture Introspection & Upload */
int            anydoll_texture_count(const AnyDollEngine *e);
const char    *anydoll_texture_name(const AnyDollEngine *e, int idx);
int            anydoll_texture_is_srgb(const AnyDollEngine *e, int idx);
const uint8_t *anydoll_texture_embedded(const AnyDollEngine *e, int idx, size_t *out_len);
void           anydoll_upload_texture_rgba(AnyDollEngine *e, int idx, int w, int h, int is_srgb, const uint8_t *rgba);

/* Unrestricted 6-DOF Camera & 1:1 Wallpaper Sync */
void anydoll_orbit(AnyDollEngine *e, float dx_px, float dy_px);
void anydoll_pan(AnyDollEngine *e, float dx_px, float dy_px);
void anydoll_zoom(AnyDollEngine *e, float delta);
void anydoll_preset(AnyDollEngine *e, int preset_0_to_3);
void anydoll_reset_cam(AnyDollEngine *e);
void anydoll_get_camera(const AnyDollEngine *e, float out5[5]);
void anydoll_set_camera(AnyDollEngine *e, float yaw, float pitch, float zoom, float pan_x, float pan_y);

/* Direct On-Model 3D Drag-to-Pose & 2-Bone CCD IK (works on BOTH Robin & Universal!) */
int  anydoll_get_pose_handles(const AnyDollEngine *e, float *out_xyv, int max_handles);

/* Detail selectable node projection (10 fingers or 10 toes) for on-model picking */
#define ANYDOLL_DETAIL_FINGERS 1
#define ANYDOLL_DETAIL_TOES    2
int  anydoll_get_detail_handles(const AnyDollEngine *e, int group, float *out_xyv, int max_handles);
int  anydoll_get_gizmo_axes(const AnyDollEngine *e, int handle_id, float out_10[10]);
void anydoll_transform_handle(AnyDollEngine *e, int handle_id, int tool_mode, int axis,
                              float norm_x, float norm_y, float dx_px, float dy_px);
void anydoll_drag_handle(AnyDollEngine *e, int handle_id, float norm_x, float norm_y, float dx_px, float dy_px);
void anydoll_twist_handle(AnyDollEngine *e, int handle_id, float roll_rad);
void anydoll_clear_direct_pose(AnyDollEngine *e);
int  anydoll_export_pose(const AnyDollEngine *e, float *out_buf, int max_floats);
int  anydoll_import_pose(AnyDollEngine *e, const float *buf, int count);

/* Custom Looping Keyframe Animation Studio (.adanim JSON save/load) */
void anydoll_anim_clear(AnyDollEngine *e);
int  anydoll_anim_capture_key(AnyDollEngine *e, float time_sec, int easing);
int  anydoll_anim_delete_key(AnyDollEngine *e, int key_idx);
int  anydoll_anim_dup_key(AnyDollEngine *e, int src_idx, float dst_time_sec);
int  anydoll_anim_key_count(const AnyDollEngine *e);
int  anydoll_anim_get_keys(const AnyDollEngine *e, float *out_times, int *out_easings, int max_keys);
void anydoll_anim_seek(AnyDollEngine *e, float time_sec);
void anydoll_anim_set_playback(AnyDollEngine *e, int active, int playing, int loop_mode, float duration_sec, float speed);
void anydoll_anim_get_state(const AnyDollEngine *e, float out6[6]);
int  anydoll_anim_save_json(AnyDollEngine *e, const char *name, char *out_buf, size_t cap);
int  anydoll_anim_load_json(AnyDollEngine *e, const char *json_str);
int  anydoll_anim_load_preset(AnyDollEngine *e, int preset_id);

/* Real-Time Tactile Touch & Cloth/Hair/Skirt Finger-Grab Physics */
int  anydoll_touch_at(AnyDollEngine *e, float norm_x, float norm_y);
int  anydoll_grab_drag(AnyDollEngine *e, float norm_x, float norm_y, float dx_px, float dy_px);
int  anydoll_peel_drag(AnyDollEngine *e, float norm_x, float norm_y, float dx_px, float dy_px);
void anydoll_set_stocking(AnyDollEngine *e, int enabled, float r, float g, float b,
                          float denier, int style, float left_lvl, float right_lvl);
void anydoll_get_stocking(const AnyDollEngine *e, float out8[8]);
void anydoll_set_garment_peel(AnyDollEngine *e, float outer_peel, float skirt_peel);
void anydoll_get_garment_peel(const AnyDollEngine *e, float out2[2]);
int  anydoll_tear_stocking(AnyDollEngine *e, float norm_x, float norm_y, float dx_px, float dy_px);
void anydoll_clear_stocking_tears(AnyDollEngine *e);
void anydoll_preset_stocking_tears(AnyDollEngine *e, int preset);
int  anydoll_stocking_tear_count(const AnyDollEngine *e);
void anydoll_set_stocking_physics(AnyDollEngine *e, float stiffness, float toughness,
                                  float run_tendency, float tension, float adhesion, int pull_wrinkles);
void anydoll_get_stocking_physics(const AnyDollEngine *e, float out6[6]);
int  anydoll_stocking_grab_begin(AnyDollEngine *e, float norm_x, float norm_y);
int  anydoll_stocking_grab_move(AnyDollEngine *e, float norm_x, float norm_y);
void anydoll_stocking_grab_end(AnyDollEngine *e);
void anydoll_set_stocking_liquid(AnyDollEngine *e,
                                 float flow, float spread, float viscosity,
                                 float surface_tension, float absorption, float evaporation,
                                 float r, float g, float b, float opacity);
void anydoll_get_stocking_liquid(const AnyDollEngine *e, float out10[10]);
int  anydoll_stocking_splash_at(AnyDollEngine *e, float norm_x, float norm_y);
void anydoll_stocking_splash_demo(AnyDollEngine *e);
void anydoll_stocking_dry_all(AnyDollEngine *e);
float anydoll_stocking_wet_ml(const AnyDollEngine *e);
void anydoll_set_stocking_liquid_modes(AnyDollEngine *e, int rain_enabled, int slow_mo);
int  anydoll_stocking_active_drops(const AnyDollEngine *e);
int  anydoll_hold_begin(AnyDollEngine *e, float norm_x, float norm_y);
int  anydoll_hold_move(AnyDollEngine *e, float norm_x, float norm_y);
void anydoll_hold_end(AnyDollEngine *e);
void anydoll_swipe_impulse(AnyDollEngine *e, float dx_px, float dy_px);
void anydoll_trigger_mood(AnyDollEngine *e, int mood_0_to_6);
void anydoll_trigger_gesture(AnyDollEngine *e, int gesture_idx);
void anydoll_tap_react(AnyDollEngine *e);
void anydoll_set_action_preset(AnyDollEngine *e, int preset_idx, int hold_loop);
int  anydoll_clip_count(const AnyDollEngine *e);
const char *anydoll_clip_name(const AnyDollEngine *e, int idx);
int  anydoll_face_count(const AnyDollEngine *e);
const char *anydoll_face_name(const AnyDollEngine *e, int idx);
void anydoll_play_face(AnyDollEngine *e, int idx);
void anydoll_set_paused(AnyDollEngine *e, int paused);

/* Material / Sub-Mesh Layer Visibility Inspector (standard 3D viewer layer toggles) */
int         anydoll_part_count(const AnyDollEngine *e);
const char *anydoll_part_name(const AnyDollEngine *e, int idx);
int         anydoll_part_visible(const AnyDollEngine *e, int idx);
void        anydoll_set_part_visible(AnyDollEngine *e, int idx, int visible);
void        anydoll_reset_parts(AnyDollEngine *e);

/* Pose & Expression Studio Sliders */
void  anydoll_set_manual_bone(AnyDollEngine *e, int human_slot, float yaw_rad, float pitch_rad, float roll_rad);
void  anydoll_set_manual_expr(AnyDollEngine *e, int expr_slot, float weight);
float anydoll_get_manual_expr(const AnyDollEngine *e, int expr_slot);
void  anydoll_reset_manual_expr(AnyDollEngine *e);
void  anydoll_set_eye_gaze(AnyDollEngine *e, int lock, float yaw_rad, float pitch_rad,
                           float head_follow, float converge);
void  anydoll_get_eye_gaze(const AnyDollEngine *e, float out5[5]);
void  anydoll_set_manual_hips_y(AnyDollEngine *e, float y_meters);
void  anydoll_set_pose_lock(AnyDollEngine *e, int lock);
void  anydoll_reset_manual(AnyDollEngine *e);

/* Full Palm / 30-Finger & Foot / Toe Independent Control (side: 0=Left, 1=Right, 2=Both) */
void  anydoll_set_hand_preset(AnyDollEngine *e, int side, int preset_id);
void  anydoll_set_hand_grip(AnyDollEngine *e, int side, float curl, float spread);
void  anydoll_set_finger(AnyDollEngine *e, int side, int finger_0_to_4, float curl, float spread);
void  anydoll_set_wrist(AnyDollEngine *e, int side, float pitch_rad, float yaw_rad, float roll_rad);
void  anydoll_get_hand_state(const AnyDollEngine *e, int side, float out14[14]);
void  anydoll_reset_hand(AnyDollEngine *e, int side);
void  anydoll_set_toe_preset(AnyDollEngine *e, int side, int preset_id);
void  anydoll_set_toe(AnyDollEngine *e, int side, float curl, float spread, float big_toe_curl, float ball_pitch);
void  anydoll_get_toe_state(const AnyDollEngine *e, int side, float out5[5]);
void  anydoll_reset_toe(AnyDollEngine *e, int side);

/* One-Click Left-Right Pose Mirroring (bitmask: 1=Body, 2=Hands, 4=Toes, 8=Face, 15=All) */
#define ANYDOLL_MIRROR_BODY   1
#define ANYDOLL_MIRROR_HANDS  2
#define ANYDOLL_MIRROR_TOES   4
#define ANYDOLL_MIRROR_FACE   8
#define ANYDOLL_MIRROR_ALL   15
void  anydoll_mirror_pose(AnyDollEngine *e, int scope_mask);

/* Quality, Sensors, Studio Lighting & Options */
void anydoll_set_quality(AnyDollEngine *e, int quality_level, float sharpen);
void anydoll_set_studio_lighting(AnyDollEngine *e, float azim_deg, float elev_deg,
                                 float temp, float bloom, float dof);
void anydoll_get_studio_lighting(const AnyDollEngine *e, float out5[5]);
void anydoll_set_gyro(AnyDollEngine *e, float gx, float gy);
void anydoll_set_look(AnyDollEngine *e, float yaw_rad, float pitch_rad);
void anydoll_set_options(AnyDollEngine *e, int bg_theme, int show_floor, int show_outline,
                         int physics_on, int auto_blink, int look_on);

/* Diagnostics */
AnyDollMode anydoll_mode(const AnyDollEngine *e);
void        anydoll_summary(const AnyDollEngine *e, char *buf, size_t cap);

#ifdef __cplusplus
}
#endif
#endif /* ANYDOLL_ENGINE_H */
