/* qa_render_macro.c: headless software rasterizer for modular / stocking QA.
 * Loads real robin.pack + Body_Map1_D (PPM/PNG via ffmpeg-decoded PPM) and writes close-ups. */
#include "body.h"
#include "modular_layers.h"
#include "robin_bare_feet.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Img { int w, h; unsigned char *rgb; } Img;

static int write_ppm(const char *path, const Img *im)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", im->w, im->h);
    fwrite(im->rgb, 1, (size_t)im->w * im->h * 3, f);
    fclose(f);
    return 0;
}

static int load_ppm(const char *path, Img *im)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    char mag[8] = {0}; int maxv = 0;
    if (fscanf(f, "%7s %d %d %d", mag, &im->w, &im->h, &maxv) != 4 || strcmp(mag, "P6") || maxv != 255) {
        fclose(f); return -1;
    }
    fgetc(f);
    im->rgb = (unsigned char *)malloc((size_t)im->w * im->h * 3);
    if (!im->rgb) { fclose(f); return -1; }
    if (fread(im->rgb, 1, (size_t)im->w * im->h * 3, f) != (size_t)im->w * im->h * 3) {
        fclose(f); return -1;
    }
    fclose(f);
    return 0;
}

static void sample_tex(const Img *tex, float u, float v, float out[3])
{
    if (!tex || !tex->rgb) { out[0]=0.92f; out[1]=0.78f; out[2]=0.76f; return; }
    u = u - floorf(u); v = v - floorf(v);
    int x = (int)(u * (tex->w - 1));
    int y = (int)((1.0f - v) * (tex->h - 1));
    const unsigned char *p = tex->rgb + ((size_t)y * tex->w + x) * 3;
    out[0] = p[0] / 255.0f; out[1] = p[1] / 255.0f; out[2] = p[2] / 255.0f;
}

static void putpx(Img *im, float *zbuf, int x, int y, float z, float r, float g, float b)
{
    if (x < 0 || y < 0 || x >= im->w || y >= im->h) return;
    size_t i = (size_t)y * im->w + x;
    if (z >= zbuf[i]) return;
    zbuf[i] = z;
    im->rgb[i*3+0] = (unsigned char)(fminf(fmaxf(r,0),1)*255);
    im->rgb[i*3+1] = (unsigned char)(fminf(fmaxf(g,0),1)*255);
    im->rgb[i*3+2] = (unsigned char)(fminf(fmaxf(b,0),1)*255);
}

static void raster_tri(Img *im, float *zbuf,
                       float x0,float y0,float z0, float x1,float y1,float z1, float x2,float y2,float z2,
                       float u0,float v0, float u1,float v1, float u2,float v2,
                       float ny, const Img *tex, const StockingState *st, float army, float armx, int feet)
{
    int minx = (int)floorf(fminf(x0, fminf(x1, x2)));
    int maxx = (int)ceilf(fmaxf(x0, fmaxf(x1, x2)));
    int miny = (int)floorf(fminf(y0, fminf(y1, y2)));
    int maxy = (int)ceilf(fmaxf(y0, fmaxf(y1, y2)));
    float area = (x1-x0)*(y2-y0) - (x2-x0)*(y1-y0);
    if (fabsf(area) < 1e-6f) return;
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((x1-px)*(y2-py) - (x2-px)*(y1-py)) / area;
            float w1 = ((x2-px)*(y0-py) - (x0-px)*(y2-py)) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            float z = w0*z0 + w1*z1 + w2*z2;
            float u = w0*u0 + w1*u1 + w2*u2;
            float v = w0*v0 + w1*v1 + w2*v2;
            float alb[3]; sample_tex(tex, u, v, alb);
            float ndl = fmaxf(0.15f, ny);
            float r = alb[0] * (0.35f + 0.65f * ndl);
            float g = alb[1] * (0.35f + 0.65f * ndl);
            float b = alb[2] * (0.35f + 0.65f * ndl);
            if (st && st->enabled) {
                /* Skirt hem sits near y=0.80; keep the QA overlay on exposed leg skin only. */
                int left = armx >= 0.0f;
                float cutoff = left ? st->height_l : st->height_r;
                float bunch = modular_stocking_bunch(st, left ? STOCKING_LEG_LEFT : STOCKING_LEG_RIGHT);
                float curve = 0.011f * sinf(armx * 18.0f);
                float local_cut = cutoff + curve;
                int leg = feet || (fabsf(armx) < 0.22f && army < 0.79f);
                float cover = (cutoff > 0.055f && army < local_cut && (feet || army < 0.79f)) ? 1.0f : 0.0f;
                if (leg && cover > 0.0f) {
                    float band = (army > local_cut - 0.055f - 0.07f * bunch) ? 1.0f : 0.0f;
                    float den = st->denier + bunch * band * 42.0f;
                    if (den > 120.0f) den = 120.0f;
                    float alpha = 0.20f + 0.74f * ((den - 15.0f) / 105.0f);
                    r = r * (1.0f - alpha) + st->tint[0] * alpha;
                    g = g * (1.0f - alpha) + st->tint[1] * alpha;
                    b = b * (1.0f - alpha) + st->tint[2] * alpha;
                    if (band > 0.0f) {
                        float wr = 0.62f + 0.18f * sinf(army * 160.0f + armx * 40.0f);
                        r *= wr; g *= wr; b *= wr;
                    }
                    float fres = powf(1.0f - fmaxf(ny, 0.0f), st->fresnel_power);
                    r *= 1.0f - 0.45f * fres * st->fresnel_edge;
                    g *= 1.0f - 0.45f * fres * st->fresnel_edge;
                    b *= 1.0f - 0.45f * fres * st->fresnel_edge;
                }
            }
            putpx(im, zbuf, x, y, z, r, g, b);
        }
    }
}

static void project(float x, float y, float z, int w, int h, float yaw, float pitch, float zoom,
                    float cx, float cy, float cz, float *ox, float *oy, float *oz)
{
    float cyw = cosf(yaw), syw = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    float px = x - cx, py = y - cy, pz = z - cz;
    float rx = cyw * px + syw * pz;
    float rz = -syw * px + cyw * pz;
    float ry = cp * py - sp * rz;
    rz = sp * py + cp * rz;
    float dist = 1.15f / fmaxf(zoom, 0.2f);
    float zz = rz + dist;
    *ox = w * 0.5f + rx * (h * 0.85f) / fmaxf(zz, 0.05f);
    *oy = h * 0.55f - ry * (h * 0.85f) / fmaxf(zz, 0.05f);
    *oz = zz;
}

int main(int argc, char **argv)
{
    const char *pack = argc > 1 ? argv[1] : "/tmp/robin_assets/robin.pack";
    const char *texppm = argc > 2 ? argv[2] : "/tmp/robin_assets/body_d.ppm";
    const char *outdir = argc > 3 ? argv[3] : "/tmp/qa_modular";
    const char *mode = argc > 4 ? argv[4] : "sheer_black";
    BodyPack pk; char err[256] = {0};
    if (body_load(&pk, pack, err, sizeof err)) { fprintf(stderr, "%s\n", err); return 1; }
    BodyFrame fr;
    if (body_frame_init(&fr, &pk)) { fprintf(stderr, "frame init\n"); return 1; }
    body_pose(&pk, &fr);
    body_skin(&pk, &fr);

    ModularManifest man;
    if (modular_manifest_build(&man, &pk)) { fprintf(stderr, "manifest\n"); return 1; }
    int hide_halo = 0, hide_wings = 0, hide_shoes = 0;
    StockingState st; modular_stocking_defaults(&st);
    if (!strcmp(mode, "sheer_black")) modular_stocking_apply_preset(&st, STOCKING_PRESET_SHEER_BLACK);
    else if (!strcmp(mode, "overknee")) modular_stocking_apply_preset(&st, STOCKING_PRESET_OVERKNEE_BLK);
    else if (!strcmp(mode, "sheer_white")) modular_stocking_apply_preset(&st, STOCKING_PRESET_SHEER_WHITE);
    else if (!strcmp(mode, "bare_acc_off")) { hide_halo = hide_wings = 1; }
    else if (!strcmp(mode, "shoes_off")) { hide_shoes = 1; modular_stocking_apply_preset(&st, STOCKING_PRESET_SHEER_BLACK); }
    else if (!strcmp(mode, "asym_pull")) {
        modular_stocking_apply_preset(&st, STOCKING_PRESET_OPAQUE_BLACK);
        modular_stocking_set_leg_height(&st, STOCKING_LEG_LEFT, 0.30f);
        modular_stocking_set_leg_height(&st, STOCKING_LEG_RIGHT, 0.68f);
    }
    else if (!strcmp(mode, "shoes_off_asym")) {
        hide_shoes = 1;
        modular_stocking_apply_preset(&st, STOCKING_PRESET_OPAQUE_BLACK);
        modular_stocking_set_leg_height(&st, STOCKING_LEG_LEFT, 0.18f);
        modular_stocking_set_leg_height(&st, STOCKING_LEG_RIGHT, 0.50f);
    }
    if (hide_halo) modular_set_visible(&man, modular_layer_index_by_id(&man, MODULAR_ID_HALO), 0);
    if (hide_wings) modular_set_visible(&man, modular_layer_index_by_id(&man, MODULAR_ID_WINGS), 0);
    if (hide_shoes) modular_set_visible(&man, modular_layer_index_by_id(&man, MODULAR_ID_SHOES), 0);

    Img tex = {0};
    load_ppm(texppm, &tex);

    const float *uv0 = NULL;
    {
        const BodyAttr *a = body_find_attr(&pk, 0, "UV0");
        if (a) uv0 = (const float *)(pk.attr_data + a->offset);
    }

    struct { const char *name; float yaw, pitch, zoom, cx, cy, cz; } views[] = {
        {"front", 3.14159f, -0.08f, 0.95f, 0.0f, 0.85f, 0.0f},
        {"side", 1.57f, -0.08f, 0.95f, 0.0f, 0.85f, 0.0f},
        {"angle", 2.40f, -0.18f, 1.05f, 0.0f, 0.80f, 0.0f},
        {"bent", 3.14159f, -0.35f, 1.15f, 0.0f, 0.70f, 0.0f},
        {"legs", 3.14159f, -0.08f, 1.55f, 0.0f, 0.22f, 0.0f},
    };

    char cmd[512];
    snprintf(cmd, sizeof cmd, "mkdir -p %s", outdir);
    system(cmd);

    for (int vi = 0; vi < 5; vi++) {
        Img im = {640, 800, NULL};
        im.rgb = (unsigned char *)malloc((size_t)im.w * im.h * 3);
        float *zbuf = (float *)malloc((size_t)im.w * im.h * sizeof(float));
        for (int i = 0; i < im.w * im.h; i++) {
            im.rgb[i*3+0]=18; im.rgb[i*3+1]=22; im.rgb[i*3+2]=32; zbuf[i]=1e9f;
        }
        for (uint32_t m = 0; m < pk.n_meshes; m++) {
            const BodyMesh *me = &pk.meshes[m];
            const float *uv = NULL;
            const BodyAttr *a = body_find_attr(&pk, (int)m, "UV0");
            if (a) uv = (const float *)(pk.attr_data + a->offset);
            for (uint32_t t = 0; t < me->n_tris; t++) {
                uint32_t i0 = me->vert0 + pk.tris[(me->tri0+t)*3+0];
                uint32_t i1 = me->vert0 + pk.tris[(me->tri0+t)*3+1];
                uint32_t i2 = me->vert0 + pk.tris[(me->tri0+t)*3+2];
                int hide = 0;
                uint32_t ids[3] = {i0,i1,i2};
                for (int k=0;k<3;k++) {
                    uint8_t li = man.vert_layer[ids[k]];
                    if (li != MODULAR_LAYER_NONE && li < (uint8_t)man.n_layers &&
                        man.layers[li].category != MODULAR_CAT_OVERLAY && !man.visible[li]) hide = 1;
                }
                if (hide) continue;
                uint32_t p0 = me->point0 + pk.vt_point[i0];
                uint32_t p1 = me->point0 + pk.vt_point[i1];
                uint32_t p2 = me->point0 + pk.vt_point[i2];
                float x0=fr.pos[p0*3], y0=fr.pos[p0*3+1], z0=fr.pos[p0*3+2];
                float x1=fr.pos[p1*3], y1=fr.pos[p1*3+1], z1=fr.pos[p1*3+2];
                float x2=fr.pos[p2*3], y2=fr.pos[p2*3+1], z2=fr.pos[p2*3+2];
                float sx0,sy0,sz0,sx1,sy1,sz1,sx2,sy2,sz2;
                project(x0,y0,z0, im.w,im.h, views[vi].yaw, views[vi].pitch, views[vi].zoom,
                        views[vi].cx, views[vi].cy, views[vi].cz, &sx0,&sy0,&sz0);
                project(x1,y1,z1, im.w,im.h, views[vi].yaw, views[vi].pitch, views[vi].zoom,
                        views[vi].cx, views[vi].cy, views[vi].cz, &sx1,&sy1,&sz1);
                project(x2,y2,z2, im.w,im.h, views[vi].yaw, views[vi].pitch, views[vi].zoom,
                        views[vi].cx, views[vi].cy, views[vi].cz, &sx2,&sy2,&sz2);
                float u0=0,v0=0,u1=0,v1=0,u2=0,v2=0;
                if (uv) {
                    uint32_t lv0 = pk.tris[(me->tri0+t)*3+0];
                    uint32_t lv1 = pk.tris[(me->tri0+t)*3+1];
                    uint32_t lv2 = pk.tris[(me->tri0+t)*3+2];
                    u0=uv[2*lv0]; v0=uv[2*lv0+1]; u1=uv[2*lv1]; v1=uv[2*lv1+1]; u2=uv[2*lv2]; v2=uv[2*lv2+1];
                }
                float ny = 0.55f;
                raster_tri(&im, zbuf, sx0,sy0,sz0, sx1,sy1,sz1, sx2,sy2,sz2, u0,v0,u1,v1,u2,v2,
                           ny, m==0 ? &tex : NULL, m==0 ? &st : NULL, (y0+y1+y2)/3.0f, (x0+x1+x2)/3.0f, 0);
            }
        }
        if (hide_shoes) {
            BareFeetMesh feet;
            if (bare_feet_init(&feet, &pk)==0) {
                bare_feet_skin(&feet, &pk, &fr, NULL);
                for (uint32_t t = 0; t + 2 < feet.n_indices; t += 3) {
                    uint32_t i0=feet.indices[t], i1=feet.indices[t+1], i2=feet.indices[t+2];
                    const float *a=feet.dyn_cpu+13*i0, *b=feet.dyn_cpu+13*i1, *c=feet.dyn_cpu+13*i2;
                    float sx0,sy0,sz0,sx1,sy1,sz1,sx2,sy2,sz2;
                    project(a[0],a[1],a[2], im.w,im.h, views[vi].yaw, views[vi].pitch, views[vi].zoom,
                            views[vi].cx, views[vi].cy, views[vi].cz, &sx0,&sy0,&sz0);
                    project(b[0],b[1],b[2], im.w,im.h, views[vi].yaw, views[vi].pitch, views[vi].zoom,
                            views[vi].cx, views[vi].cy, views[vi].cz, &sx1,&sy1,&sz1);
                    project(c[0],c[1],c[2], im.w,im.h, views[vi].yaw, views[vi].pitch, views[vi].zoom,
                            views[vi].cx, views[vi].cy, views[vi].cz, &sx2,&sy2,&sz2);
                    raster_tri(&im, zbuf, sx0,sy0,sz0, sx1,sy1,sz1, sx2,sy2,sz2,
                               a[9],a[10], b[9],b[10], c[9],c[10], 0.6f, &tex, &st,
                               (a[1]+b[1]+c[1])/3.0f, (a[0]+b[0]+c[0])/3.0f, 1);
                }
                bare_feet_free(&feet);
            }
        }
        char ppm[512], png[512];
        snprintf(ppm, sizeof ppm, "%s/%s_%s.ppm", outdir, mode, views[vi].name);
        snprintf(png, sizeof png, "%s/%s_%s.png", outdir, mode, views[vi].name);
        write_ppm(ppm, &im);
        snprintf(cmd, sizeof cmd, "ffmpeg -y -loglevel error -i %s %s", ppm, png);
        system(cmd);
        free(im.rgb); free(zbuf);
        printf("wrote %s\n", png);
    }
    free(tex.rgb);
    modular_manifest_free(&man);
    body_frame_free(&fr);
    body_free(&pk);
    (void)uv0;
    return 0;
}
