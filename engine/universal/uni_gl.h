/* uni_gl.h: OpenGL ES 3.0 / OpenGL 3.3 2K Crisp Renderer for Universal VRM / GLB / PMX / Demo models. */
#ifndef ANYDOLL_UNI_GL_H
#define ANYDOLL_UNI_GL_H

#include "anydoll_types.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct UniGL UniGL;

typedef struct UniCamera {
    float yaw;          /* radians around Y (unrestricted 360) */
    float pitch;        /* radians (unrestricted 360 gimbal-free) */
    float zoom;         /* -2.2..4.0 macro to wide */
    float pan[2];       /* x, y meters (compat) */
    float pan_world[3]; /* 3D world-space orbit pivot offset */
    int   pan_world_active;
    float sp_rem[3];    /* critically-damped spring residual (yaw, pitch, zoom) */
    float sp_vel[3];    /* critically-damped spring velocity (yaw, pitch, zoom) */
    float dist_full;
    float dist_face;
    float center_y;
    float face_y;
    float fov_deg;
} UniCamera;

void   uni_cam_step(UniCamera *c, float dt);

UniGL *uni_gl_create(const UniModel *m, int width, int height, char *err, size_t errlen);
void   uni_gl_destroy(UniGL *g);
void   uni_gl_resize(UniGL *g, int width, int height);
void   uni_gl_set_texture_rgba(UniGL *g, int tex_idx, int w, int h, int is_srgb, const uint8_t *rgba);
void   uni_gl_set_background(UniGL *g, int theme_id, int show_floor, int show_outline);
void   uni_gl_set_quality(UniGL *g, float render_scale, float sharpen, int shadow_size);
void   uni_gl_set_mat_visible(UniGL *g, int mat_idx, int visible);
int    uni_gl_mat_visible(const UniGL *g, int mat_idx);
void   uni_gl_set_liquid_wet_tex(UniGL *g, int w, int h, const uint8_t *rgba, int active);
void   uni_gl_set_liquid_params(UniGL *g, float r, float g_col, float b, float opacity);
void   uni_gl_set_liquid_bounds(UniGL *g, float y_foot, float y_hip, float y_top, float leg_x_hi, float leg_x_lo);
void   uni_gl_set_liquid_particles(UniGL *g, int count, const float *pts_8f);
void   uni_gl_set_leg_z(UniGL *g, float leg_z_hi, float leg_z_lo);
void   uni_gl_set_fluid_ubo(UniGL *g, const float *ubo_776f);
void   uni_gl_set_stocking(UniGL *g, int enabled, float r, float g_col, float b,
                           float denier, int style, float left_lvl, float right_lvl);
void   uni_gl_set_studio_lighting(UniGL *g, float azim_deg, float elev_deg,
                                  float temp, float bloom, float dof);
void   uni_gl_render(UniGL *g, const UniModel *m, const UniAnimState *st, const UniCamera *cam);

void   uni_cam_fit(UniCamera *c, const UniModel *m, float aspect);
void   uni_cam_preset(UniCamera *c, int preset_0_to_3);
void   uni_cam_compute_vp(const UniCamera *cam, float aspect, float out_eye[3], float out_view[16], float out_vp[16]);

#ifdef __cplusplus
}
#endif
#endif /* ANYDOLL_UNI_GL_H */
