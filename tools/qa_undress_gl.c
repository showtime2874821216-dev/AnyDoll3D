/* Offscreen GLES3 render of the real Robin PBR-Toon path for undress QA. */
#include "body.h"
#include "live_app.h"
#include "draw_gl.h"

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int write_ppm(const char *path, int w, int h, const unsigned char *rgba)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; y--) {
        for (int x = 0; x < w; x++) {
            const unsigned char *p = rgba + 4 * (y * w + x);
            fputc(p[0], f); fputc(p[1], f); fputc(p[2], f);
        }
    }
    fclose(f);
    return 0;
}

static unsigned char *load_rgba_flipped(const char *name, int *w, int *h)
{
    char path[512], sp[512];
    snprintf(path, sizeof path, "/tmp/robin_tex_rgba/%s.rgba", name);
    snprintf(sp, sizeof sp, "/tmp/robin_tex_rgba/%s.rgba.size", name);
    FILE *sf = fopen(sp, "r");
    if (!sf) return NULL;
    if (fscanf(sf, "%d %d", w, h) != 2) { fclose(sf); return NULL; }
    fclose(sf);
    size_t n = (size_t)(*w) * (size_t)(*h) * 4;
    unsigned char *src = (unsigned char *)malloc(n);
    unsigned char *dst = (unsigned char *)malloc(n);
    FILE *f = fopen(path, "rb");
    if (!src || !dst || !f || fread(src, 1, n, f) != n) {
        free(src); free(dst); if (f) fclose(f); return NULL;
    }
    fclose(f);
    int stride = (*w) * 4;
    for (int y = 0; y < *h; y++)
        memcpy(dst + (size_t)y * stride, src + (size_t)(*h - 1 - y) * stride, (size_t)stride);
    free(src);
    return dst;
}

static const char *tex_stem(const char *file)
{
    const char *slash = strrchr(file, '/');
    const char *base = slash ? slash + 1 : file;
    static char stem[128];
    snprintf(stem, sizeof stem, "%s", base);
    char *dot = strrchr(stem, '.');
    if (dot) *dot = 0;
    return stem;
}

int main(int argc, char **argv)
{
    const char *outdir = argc > 1 ? argv[1] : "/tmp/undress_gl";
    char cmd[256];
    snprintf(cmd, sizeof cmd, "mkdir -p '%s'", outdir);
    if (system(cmd) != 0) {}

    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, NULL, NULL)) {
        fprintf(stderr, "egl init failed\n");
        return 1;
    }
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint cfg_attr[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24, EGL_NONE
    };
    EGLConfig cfg; EGLint ncfg = 0;
    if (!eglChooseConfig(dpy, cfg_attr, &cfg, 1, &ncfg) || ncfg < 1) {
        fprintf(stderr, "egl config failed\n");
        return 1;
    }
    const EGLint pb_attr[] = { EGL_WIDTH, 720, EGL_HEIGHT, 1280, EGL_NONE };
    EGLSurface surf = eglCreatePbufferSurface(dpy, cfg, pb_attr);
    const EGLint ctx_attr[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
    EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctx_attr);
    if (surf == EGL_NO_SURFACE || ctx == EGL_NO_CONTEXT || !eglMakeCurrent(dpy, surf, surf, ctx)) {
        fprintf(stderr, "egl context failed\n");
        return 1;
    }
    printf("GL %s\n", (const char *)glGetString(GL_VERSION));

    BodyPack pk; char err[256];
    if (body_load(&pk, "/tmp/robin_assets/robin.pack", err, sizeof err)) {
        fprintf(stderr, "pack %s\n", err); return 1;
    }
    unsigned char *look = NULL; size_t look_len = 0;
    FILE *lf = fopen("/tmp/robin_assets/look.side", "rb");
    if (lf) {
        fseek(lf, 0, SEEK_END); long sz = ftell(lf); fseek(lf, 0, SEEK_SET);
        if (sz > 0) { look = malloc((size_t)sz); if (look && fread(look, 1, (size_t)sz, lf) == (size_t)sz) look_len = (size_t)sz; }
        fclose(lf);
    }

    DrawGL *gl = draw_gl_create(&pk, look, look_len, 720, 1280, ROBIN_GPU_HIGH,
                               (RobinGlGetProc)eglGetProcAddress, err, sizeof err);
    if (!gl) { fprintf(stderr, "draw_gl %s\n", err); return 1; }
    draw_gl_set_background(gl, 0.08f, 0.10f, 0.16f, 1.0f, 0);
    draw_gl_set_outfit(gl, 1, 1, 1);

    for (uint32_t i = 0; i < pk.n_textures; i++) {
        int w = 0, h = 0;
        unsigned char *rgba = load_rgba_flipped(tex_stem(body_str(&pk, pk.textures[i].file)), &w, &h);
        if (!rgba) { fprintf(stderr, "missing tex %s\n", body_str(&pk, pk.textures[i].file)); continue; }
        int srgb = (pk.textures[i].flags & BODY_TEX_SRGB) != 0;
        draw_gl_set_texture_rgba(gl, (int)i, w, h, srgb, rgba);
        free(rgba);
    }

    LiveApp app;
    if (live_app_init(&app, &pk, 1, 0, 720.0 / 1280.0, err, sizeof err)) {
        fprintf(stderr, "app %s\n", err); return 1;
    }

    struct Shot { const char *clip; int frame; float yaw_px; float zoom; const char *name; } shots[] = {
        {"Robin_Ani_Idle_Loop", 20, 0, 0, "gl_idle_front"},
        {"Robin_Ani_Idle_Loop", 20, 180, 0, "gl_idle_side"},
        {"Robin_Ani_Idle_Loop", 20, 360, 0, "gl_idle_back"},
        {"Robin_Ani_Idle_Loop", 20, 90, 0, "gl_idle_threeq"},
        {"Robin_Ani_Idle_Loop", 20, -180, 0, "gl_idle_left"},
        {"Robin_Ani_MC_Stand_Idle01_Loop", 40, 40, 0, "gl_stand"},
        {"Robin_Ani_Gal_Happy_Loop", 60, 80, 0, "gl_happy"},
        {"Robin_Ani_Gal_Shy_Loop", 50, 40, 0, "gl_shy"},
        {"Robin_Ani_Idle_Loop", 20, 20, 6, "gl_neck"},
        {"Robin_Ani_Idle_Loop", 20, 30, 5, "gl_hands"},
        {"Robin_Ani_Idle_Loop", 20, 10, 5, "gl_chest"},
        {"Robin_Ani_Idle_Loop", 20, 20, 5, "gl_thigh"},
        {"Robin_Ani_Idle_Loop", 20, 40, 6, "gl_ankle"},
    };

    unsigned char *rgba = (unsigned char *)malloc(720 * 1280 * 4);
    for (size_t s = 0; s < sizeof shots / sizeof shots[0]; s++) {
        int clip = body_find_clip(&pk, shots[s].clip);
        live_app_play_raw_clip(&app, clip, 1);
        app.raw_clip_t = shots[s].frame / 60.0;
        live_app_preset(&app, ROBIN_CAM_FULL);
        live_app_step(&app, 0.0, 720.0 / 1280.0);
        if (shots[s].yaw_px != 0) live_app_orbit_delta(&app, shots[s].yaw_px, 0);
        if (shots[s].zoom != 0) live_app_zoom_delta(&app, shots[s].zoom);
        /* Nudge close-ups toward the named region. */
        if (strstr(shots[s].name, "neck")) live_app_pan_delta(&app, 0, -180, 1280);
        if (strstr(shots[s].name, "hands")) live_app_pan_delta(&app, -80, -40, 1280);
        if (strstr(shots[s].name, "chest")) live_app_pan_delta(&app, 0, -80, 1280);
        if (strstr(shots[s].name, "thigh")) live_app_pan_delta(&app, 0, 80, 1280);
        if (strstr(shots[s].name, "ankle")) live_app_pan_delta(&app, 0, 420, 1280);
        live_app_step(&app, 0.0, 720.0 / 1280.0);
        draw_gl_frame(gl, &pk, &app.fr, &app.view, 1);
        glFinish();
        glReadPixels(0, 0, 720, 1280, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        char path[512];
        snprintf(path, sizeof path, "%s/%s.ppm", outdir, shots[s].name);
        write_ppm(path, 720, 1280, rgba);
        printf("wrote %s\n", path);
    }

    /* Outfit checks: clothed, shoes, outer, skirt, full. */
    draw_gl_set_outfit(gl, 0, 0, 0);
    live_app_play_raw_clip(&app, body_find_clip(&pk, "Robin_Ani_Idle_Loop"), 1);
    app.raw_clip_t = 20.0 / 60.0;
    live_app_preset(&app, ROBIN_CAM_FULL);
    for (int k = 0; k < 40; k++) live_app_step(&app, 1.0 / 60.0, 720.0 / 1280.0);
    draw_gl_frame(gl, &pk, &app.fr, &app.view, 1);
    glReadPixels(0, 0, 720, 1280, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    write_ppm("/tmp/undress_gl/gl_clothed.ppm", 720, 1280, rgba);

    draw_gl_set_outfit(gl, 1, 0, 0);
    live_app_step(&app, 0.0, 720.0 / 1280.0);
    draw_gl_frame(gl, &pk, &app.fr, &app.view, 1);
    glReadPixels(0, 0, 720, 1280, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    write_ppm("/tmp/undress_gl/gl_shoes_off.ppm", 720, 1280, rgba);

    draw_gl_set_outfit(gl, 0, 1, 0);
    live_app_play_raw_clip(&app, body_find_clip(&pk, "Robin_Ani_Idle_Loop"), 1);
    app.raw_clip_t = 20.0 / 60.0;
    live_app_preset(&app, ROBIN_CAM_FULL);
    for (int k = 0; k < 40; k++) live_app_step(&app, 1.0 / 60.0, 720.0 / 1280.0);
    draw_gl_frame(gl, &pk, &app.fr, &app.view, 1);
    glReadPixels(0, 0, 720, 1280, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    write_ppm("/tmp/undress_gl/gl_outer_off.ppm", 720, 1280, rgba);

    draw_gl_set_outfit(gl, 0, 0, 1);
    live_app_preset(&app, ROBIN_CAM_FULL);
    for (int k = 0; k < 40; k++) live_app_step(&app, 1.0 / 60.0, 720.0 / 1280.0);
    draw_gl_frame(gl, &pk, &app.fr, &app.view, 1);
    glReadPixels(0, 0, 720, 1280, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    write_ppm("/tmp/undress_gl/gl_skirt_off.ppm", 720, 1280, rgba);

    draw_gl_set_outfit(gl, 1, 1, 1);
    live_app_preset(&app, ROBIN_CAM_FULL);
    for (int k = 0; k < 40; k++) live_app_step(&app, 1.0 / 60.0, 720.0 / 1280.0);
    draw_gl_frame(gl, &pk, &app.fr, &app.view, 1);
    glReadPixels(0, 0, 720, 1280, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    write_ppm("/tmp/undress_gl/gl_full.ppm", 720, 1280, rgba);

    /* Raised-arm pose: SpecialSkill lifts the arm through the deltoid join. */
    live_app_play_raw_clip(&app, body_find_clip(&pk, "Robin_Ani_HSRTactic_SpecialSkill"), 1);
    app.raw_clip_t = 36.0 / 60.0;
    live_app_preset(&app, ROBIN_CAM_FULL);
    live_app_orbit_delta(&app, 25, 0);
    for (int k = 0; k < 12; k++) live_app_step(&app, 1.0 / 60.0, 720.0 / 1280.0);
    draw_gl_frame(gl, &pk, &app.fr, &app.view, 1);
    glReadPixels(0, 0, 720, 1280, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    write_ppm("/tmp/undress_gl/gl_raised_arm.ppm", 720, 1280, rgba);

    live_app_play_raw_clip(&app, body_find_clip(&pk, "Robin_Ani_HSRTactic_SpecialSkill"), 1);
    app.raw_clip_t = 36.0 / 60.0;
    live_app_preset(&app, ROBIN_CAM_FULL);
    for (int k = 0; k < 12; k++) live_app_step(&app, 1.0 / 60.0, 720.0 / 1280.0);
    draw_gl_frame(gl, &pk, &app.fr, &app.view, 1);
    glReadPixels(0, 0, 720, 1280, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    write_ppm("/tmp/undress_gl/gl_skill_arm.ppm", 720, 1280, rgba);

    /* Side-by-side views and macros. Same camera and pose for clothed vs bare. */
    {
        struct ViewShot {
            const char *clip; int frame; int hide; float yaw_px; float pitch_px; float zoom; float pan_y; const char *name;
        } views[] = {
            {"Robin_Ani_Idle_Loop", 20, 0, 0, 0, 0, 0, "cmp_front_clothed"},
            {"Robin_Ani_Idle_Loop", 20, 1, 0, 0, 0, 0, "cmp_front_bare"},
            {"Robin_Ani_Idle_Loop", 20, 0, 262, 0, 0, 0, "cmp_side_clothed"},
            {"Robin_Ani_Idle_Loop", 20, 1, 262, 0, 0, 0, "cmp_side_bare"},
            {"Robin_Ani_Idle_Loop", 20, 0, 524, 0, 0, 0, "cmp_back_clothed"},
            {"Robin_Ani_Idle_Loop", 20, 1, 524, 0, 0, 0, "cmp_back_bare"},
            {"Robin_Ani_Idle_Loop", 20, 0, 0, 230, 0, 0, "cmp_top_clothed"},
            {"Robin_Ani_Idle_Loop", 20, 1, 0, 230, 0, 0, "cmp_top_bare"},
            {"Robin_Ani_Idle_Loop", 20, 0, 0, -230, 0, 0, "cmp_bottom_clothed"},
            {"Robin_Ani_Idle_Loop", 20, 1, 0, -230, 0, 0, "cmp_bottom_bare"},
            {"Robin_Ani_Idle_Loop", 20, 1, 0, 0, 7, 220, "macro_shoulders_idle"},
            {"Robin_Ani_HSRTactic_SpecialSkill", 36, 1, 20, 0, 7, 220, "macro_shoulders_raised"},
            {"Robin_Ani_Idle_Loop", 20, 1, 0, 0, 8, 280, "macro_neck"},
            {"Robin_Ani_Idle_Loop", 20, 1, 0, 0, 8, -160, "macro_chest_idle"},
            {"Robin_Ani_Idle_Loop", 50, 1, 0, 0, 8, -160, "macro_chest_breathe"},
            {"Robin_Ani_Gal_Happy_Loop", 60, 1, 10, 0, 8, -160, "macro_chest_dance"},
            {"Robin_Ani_HSRTactic_SpecialSkill", 36, 1, 15, 0, 8, -160, "macro_chest_raised"},
            {"Robin_Ani_HSRTactic_SpecialSkill", 10, 1, 15, 0, 8, -160, "macro_chest_skill"},
            {"Robin_Ani_Idle_Loop", 20, 1, 0, 0, 7, 80, "macro_groin_hips"},
            {"Robin_Ani_Idle_Loop", 20, 1, 30, 0, 8, 420, "macro_ankles"},
            {"Robin_Ani_HSRTactic_SpecialSkill", 36, 1, 20, 0, 8, 420, "macro_ankles_skill"},
        };
        for (size_t s = 0; s < sizeof views / sizeof views[0]; s++) {
            draw_gl_set_outfit(gl, views[s].hide, views[s].hide, views[s].hide);
            live_app_play_raw_clip(&app, body_find_clip(&pk, views[s].clip), 1);
            app.raw_clip_t = views[s].frame / 60.0;
            live_app_preset(&app, ROBIN_CAM_FULL);
            /* Camera ease is 0.6 s. Settle fully before orbiting so clothed and bare share one view. */
            for (int k = 0; k < 48; k++) live_app_step(&app, 1.0 / 60.0, 720.0 / 1280.0);
            if (views[s].yaw_px != 0 || views[s].pitch_px != 0)
                live_app_orbit_delta(&app, views[s].yaw_px, views[s].pitch_px);
            if (views[s].zoom != 0) live_app_zoom_delta(&app, views[s].zoom);
            if (views[s].pan_y != 0) live_app_pan_delta(&app, 0, views[s].pan_y, 1280);
            live_app_step(&app, 0.0, 720.0 / 1280.0);
            draw_gl_frame(gl, &pk, &app.fr, &app.view, 1);
            glFinish();
            glReadPixels(0, 0, 720, 1280, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
            char path[512];
            snprintf(path, sizeof path, "%s/%s.ppm", outdir, views[s].name);
            write_ppm(path, 720, 1280, rgba);
            printf("wrote %s\n", path);
        }
    }

    free(rgba); free(look);
    live_app_free(&app);
    draw_gl_destroy(gl);
    body_free(&pk);
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(dpy, ctx);
    eglDestroySurface(dpy, surf);
    eglTerminate(dpy);
    return 0;
}
