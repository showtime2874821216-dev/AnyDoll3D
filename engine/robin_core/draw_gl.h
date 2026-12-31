/* draw_gl.h: Universal adaptive OpenGL 3.3 Core / OpenGL ES 3.0 / WebGL2 renderer for Robin. */
#ifndef ROBIN_DRAW_GL_H
#define ROBIN_DRAW_GL_H

#include <stddef.h>
#include <stdint.h>

#include "geom.h"
#include "gpu_profile.h"
#include "robin_physics.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DrawGL DrawGL;
typedef void *(*RobinGlGetProc)(const char *name);

DrawGL *draw_gl_create(const BodyPack *pk, const uint8_t *look_side_buf, size_t look_side_len,
                       int width, int height, RobinGpuTier tier, RobinGlGetProc gl_loader,
                       char *err, size_t errlen);
void draw_gl_destroy(DrawGL *d);

int  draw_gl_upload_textures_rtex(DrawGL *d, const BodyPack *pk, char *err, size_t errlen);
void draw_gl_set_texture_rgba(DrawGL *d, int tex_idx, int w, int h, int is_srgb, const uint8_t *rgba);
void draw_gl_bind_tex_for_upload(DrawGL *d, int tex_idx);
void draw_gl_finish_tex_upload(DrawGL *d, int tex_idx);
void draw_gl_set_external_tex(DrawGL *d, int tex_idx, uint32_t gl_tex_id);

int  draw_gl_resize(DrawGL *d, int width, int height);
int  draw_gl_set_tier(DrawGL *d, RobinGpuTier tier);
void draw_gl_set_background(DrawGL *d, float r, float g, float b, float a, int show_floor);
void draw_gl_set_crispness(DrawGL *d, float render_scale, float sharpen);
void draw_gl_set_mat_visible(DrawGL *d, int mat_idx, int visible);
int  draw_gl_mat_visible(const DrawGL *d, int mat_idx);
void draw_gl_set_shoes_visible(DrawGL *d, int visible);
int  draw_gl_shoes_visible(const DrawGL *d);
void draw_gl_set_clothes_visible(DrawGL *d, int visible);
int  draw_gl_clothes_visible(const DrawGL *d);
void draw_gl_set_outfit(DrawGL *d, int hide_shoes, int hide_outer, int hide_skirt);
void draw_gl_set_inner_bare(DrawGL *d, int inner_bare);
int  draw_gl_inner_bare(const DrawGL *d);
int  draw_gl_outer_visible(const DrawGL *d);
int  draw_gl_skirt_visible(const DrawGL *d);
void draw_gl_set_soft_body(DrawGL *d, const RobinSoftBodyState *state);
void draw_gl_set_stocking(DrawGL *d, int enabled, float r, float g, float b,
                          float denier, int style, float left_lvl, float right_lvl);
void draw_gl_set_garment_peel(DrawGL *d, float outer_peel, float skirt_peel);
void draw_gl_set_stocking_tears(DrawGL *d, int count, const float *pos4, const float *cfg4);
void draw_gl_set_stocking_tear_normals(DrawGL *d, int count, const float *nrm4);
void draw_gl_set_stocking_physics(DrawGL *d, float stiffness, float toughness,
                                  float run_tendency, float tension, float adhesion, int pull_wrinkles);
void draw_gl_set_stocking_pull(DrawGL *d, const float anchor_rest[3], float tent_r,
                               const float disp_world[3], float strain, const float anchor_rnrm[3]);
void draw_gl_set_stocking_wet_tex(DrawGL *d, int w, int h, const uint8_t *rgba, int active);
void draw_gl_set_stocking_liquid(DrawGL *d, float r, float g, float b, float opacity);
void draw_gl_set_liquid_particles(DrawGL *d, int count, const float *pts_8f);
void draw_gl_set_fluid_ubo(DrawGL *d, const float *ubo_776f);
void draw_gl_set_studio_lighting(DrawGL *d, float azim_deg, float elev_deg,
                                 float temp, float bloom, float dof);
int  draw_gl_pick_stocking_surface(const DrawGL *d, const float ray_o_w[3], const float ray_d_w[3],
                                   float out_world[3], float out_wnrm[3],
                                   float out_rest[3], float out_rnrm[3]);
int  draw_gl_pick_model_surface(const DrawGL *d, const float ray_o_w[3], const float ray_d_w[3],
                                float out_world[3], float out_wnrm[3],
                                float out_arm[3], float out_rest[3], float out_rnrm[3],
                                int *out_zone, int *out_is_stocking);

/* Renders one frame. When pose_dirty == 0 and light is unchanged, skips CPU geometry,
 * dynamic VBO upload, and the shadow pass (0% CPU geometry / 0% shadow cost when paused). */
int  draw_gl_frame(DrawGL *d, const BodyPack *pk, const BodyFrame *fr, const DrawView *v, int pose_dirty);

const RobinGpuCaps    *draw_gl_caps(const DrawGL *d);
const RobinGpuProfile *draw_gl_profile(const DrawGL *d);

#ifdef __cplusplus
}
#endif
#endif /* ROBIN_DRAW_GL_H */
