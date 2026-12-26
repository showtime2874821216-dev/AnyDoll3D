/* draw_gl.h: Universal adaptive OpenGL 3.3 Core / OpenGL ES 3.0 / WebGL2 renderer for Robin. */
#ifndef ROBIN_DRAW_GL_H
#define ROBIN_DRAW_GL_H

#include <stddef.h>
#include <stdint.h>

#include "geom.h"
#include "gpu_profile.h"
#include "modular_layers.h"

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
int         draw_gl_modular_count(const DrawGL *d);
const char *draw_gl_modular_name(const DrawGL *d, int idx);
int         draw_gl_modular_visible(const DrawGL *d, int idx);
void        draw_gl_set_modular_visible(DrawGL *d, int idx, int visible);
void        draw_gl_reset_modular(DrawGL *d);
void        draw_gl_set_stockings(DrawGL *d, const StockingState *s);
void        draw_gl_get_stockings(const DrawGL *d, StockingState *s);
void        draw_gl_apply_stocking_preset(DrawGL *d, int preset);
void        draw_gl_set_stocking_pull(DrawGL *d, float left_h, float right_h);

/* Renders one frame. When pose_dirty == 0 and light is unchanged, skips CPU geometry,
 * dynamic VBO upload, and the shadow pass (0% CPU geometry / 0% shadow cost when paused). */
int  draw_gl_frame(DrawGL *d, const BodyPack *pk, const BodyFrame *fr, const DrawView *v, int pose_dirty);

const RobinGpuCaps    *draw_gl_caps(const DrawGL *d);
const RobinGpuProfile *draw_gl_profile(const DrawGL *d);

#ifdef __cplusplus
}
#endif
#endif /* ROBIN_DRAW_GL_H */
