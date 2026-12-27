#include "body.h"
#include "live_app.h"
#include "draw_gl.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

static int write_ppm(const char *path, int w, int h, const unsigned char *rgba) {
    FILE *f = fopen(path, "wb"); if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; y--) for (int x = 0; x < w; x++) { const unsigned char *p = rgba + 4 * ((size_t)y*w + x); fputc(p[0], f); fputc(p[1], f); fputc(p[2], f); }
    fclose(f); return 0;
}
static void *getproc(const char *n) { return (void *)(uintptr_t)eglGetProcAddress(n); }
static unsigned char *read_file(const char *p, size_t *len) { FILE *f=fopen(p,"rb"); if(!f) return NULL; fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET); unsigned char*b=malloc(n>0?(size_t)n:1); if(b && n>0 && fread(b,1,(size_t)n,f)!=(size_t)n){free(b);b=NULL;} fclose(f); if(len)*len=(size_t)n; return b; }

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : "robin_assets";
    const char *outdir = argc > 2 ? argv[2] : "pc_compare";
    const int W = 2400, H = 2400; const double asp = (double)W / H;
    char path[1024]; snprintf(path, sizeof path, "%s/robin.pack", dir);
    BodyPack pk; char err[512]; memset(&pk,0,sizeof pk);
    if (body_load(&pk, path, err, sizeof err)) { fprintf(stderr, "pack %s: %s\n", path, err); return 1; }
    size_t looklen=0; snprintf(path,sizeof path,"%s/look.side",dir); unsigned char *look=read_file(path,&looklen);
    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY); EGLint maj=0,min=0;
    if (dpy==EGL_NO_DISPLAY || !eglInitialize(dpy,&maj,&min)) { fprintf(stderr,"egl init failed\n"); return 2; }
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint cfga[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE };
    EGLConfig cfg; EGLint nc=0; if(!eglChooseConfig(dpy,cfga,&cfg,1,&nc)||nc<1){fprintf(stderr,"egl cfg failed\n");return 2;}
    const EGLint pattr[] = { EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE }; EGLSurface surf=eglCreatePbufferSurface(dpy,cfg,pattr);
    const EGLint catt[] = { EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE }; EGLContext ctx=eglCreateContext(dpy,cfg,EGL_NO_CONTEXT,catt);
    if(surf==EGL_NO_SURFACE||ctx==EGL_NO_CONTEXT||!eglMakeCurrent(dpy,surf,surf,ctx)){fprintf(stderr,"egl context failed\n");return 2;}
    printf("GL=%s\n",(const char*)glGetString(GL_VERSION)); printf("RENDERER=%s\n",(const char*)glGetString(GL_RENDERER));
    DrawGL *gl=draw_gl_create(&pk,look,looklen,W,H,ROBIN_GPU_HIGH,getproc,err,sizeof err);
    if(!gl){fprintf(stderr,"draw_gl %s\n",err);return 3;}
    draw_gl_set_background(gl, 0.165f, 0.176f, 0.239f, 1.0f, 0);
    if(draw_gl_upload_textures_rtex(gl,&pk,err,sizeof err)){fprintf(stderr,"tex %s\n",err);return 4;}
    LiveApp app; if(live_app_init(&app,&pk,1,0,asp,err,sizeof err)){fprintf(stderr,"app %s\n",err);return 5;}
    int idlec=body_find_clip(&pk,"Robin_Ani_Idle_Loop"); if(idlec<0) idlec=0;
    live_app_play_raw_clip(&app,idlec,1); app.raw_clip_t=20.0/60.0; live_app_step(&app,0.0,asp);
    float fitc[3]={app.cam.o.center[0],app.cam.o.center[1],app.cam.o.center[2]}; float fitd=app.cam.o.dist_full;
    struct Shot { const char *name; const char *clip; int frame; float yaw,pitch,tx,ty,tz,dist; };
    const struct Shot shots[] = {
      {"idle_breasts_front","idle",20,0.0f,0.0f,0,1.19f,-0.02f,0.47f},
      {"idle_breasts_34L","idle",20,-0.48f,0.04f,0,1.19f,-0.02f,0.47f},
      {"idle_breasts_34R","idle",20,0.48f,0.04f,0,1.19f,-0.02f,0.47f},
      {"idle_neck_front","idle",20,0.0f,-0.16f,0,1.30f,0.0f,0.34f},
      {"idle_neck_34L","idle",20,-0.55f,-0.10f,0,1.30f,0.0f,0.36f},
      {"idle_neck_sideL","idle",20,-1.05f,-0.05f,0,1.30f,0.0f,0.38f},
      {"idle_neck_back","idle",20,2.70f,-0.05f,0,1.30f,0.0f,0.36f},
      {"idle_hand_L_front","idle",20,0.0f,0.0f,-0.447f,0.836f,-0.033f,0.26f},
      {"idle_hand_L_34","idle",20,-0.55f,0.08f,-0.447f,0.836f,-0.033f,0.26f},
      {"idle_hand_R_front","idle",20,0.0f,0.0f,0.447f,0.836f,-0.033f,0.26f},
      {"idle_hand_R_34","idle",20,0.55f,0.08f,0.447f,0.836f,-0.033f,0.26f},
      {"idle_elbow_L","idle",20,0.0f,0.0f,-0.31f,1.02f,-0.02f,0.35f},
      {"idle_elbow_R","idle",20,0.0f,0.0f,0.31f,1.02f,-0.02f,0.35f},
      {"idle_feet_front","idle",20,0.0f,0.02f,0,0.04f,0.03f,0.46f},
      {"idle_feet_34top","idle",20,-0.50f,0.55f,0,0.04f,0.03f,0.48f},
      {"idle_feet_sideL","idle",20,-1.0f,0.08f,0,0.04f,0.03f,0.46f},
      {"idle_lower_front","idle",20,0.0f,0.0f,0,0.93f,-0.02f,0.55f},
      {"idle_lower_34L","idle",20,-0.45f,0.05f,0,0.93f,-0.02f,0.55f},
      {"idle_lower_back","idle",20,3.14159f,0.0f,0,0.93f,0.02f,0.55f},
      {"idle_crotch_under","idle",20,0.0f,-0.65f,0,0.92f,0.0f,0.50f},
      {"idle_crotch_under_back","idle",20,3.14159f,-0.65f,0,0.92f,0.0f,0.50f},
      {"idle_hips_back","idle",20,3.14159f,-0.35f,0,0.95f,0.0f,0.55f},
      {"hs27_full","Robin_Ani_HSRTactic_SpecialSkill",27,0.30f,0.04f,0,0,0,-1},
      {"hs27_upper","Robin_Ani_HSRTactic_SpecialSkill",27,0.30f,0.04f,0,1.20f,0.0f,0.95f},
      {"hs27_elbowR","Robin_Ani_HSRTactic_SpecialSkill",27,0.30f,0.08f,-0.16f,1.345f,-0.199f,0.44f},
      {"hs27_forearmR","Robin_Ani_HSRTactic_SpecialSkill",27,0.30f,0.04f,-0.10f,1.40f,-0.22f,0.55f},
      {"hs81_elbowL","Robin_Ani_HSRTactic_SpecialSkill",81,0.30f,0.04f,0.095f,1.395f,-0.283f,0.44f},
      {"hs81_handL","Robin_Ani_HSRTactic_SpecialSkill",81,0.30f,0.04f,0.077f,1.51f,-0.447f,0.34f},
      {"hs81_elbowR","Robin_Ani_HSRTactic_SpecialSkill",81,0.30f,0.04f,-0.044f,1.153f,0.121f,0.44f},
      {"idle_handL_true","idle",20,0.30f,0.04f,0.33f,0.84f,0.06f,0.36f},
      {"idle_handR_true","idle",20,0.30f,0.04f,-0.311f,0.921f,-0.006f,0.27f},
      {"idle_elbowL_true","idle",20,0.30f,0.04f,0.163f,1.015f,0.121f,0.34f},
      {"idle_elbowR_true","idle",20,0.30f,0.04f,-0.158f,1.020f,0.081f,0.34f},
      {"idle_armL_true","idle",20,0.0f,0.0f,0.22f,1.02f,0.08f,0.62f},
      {"idle_armR_true","idle",20,0.0f,0.0f,-0.22f,1.02f,0.05f,0.62f},
      {"idle_knees_front","idle",20,0.0f,0.0f,0.0f,0.52f,0.0f,0.55f},
      {"idle_kneeL","idle",20,0.30f,0.04f,0.099f,0.491f,0.002f,0.29f},
      {"idle_kneeR","idle",20,0.30f,0.04f,-0.057f,0.478f,0.030f,0.29f},
      {"idle_shoulderL","idle",20,0.25f,0.02f,0.095f,1.225f,0.095f,0.33f},
      {"idle_shoulderR","idle",20,-0.25f,0.02f,-0.085f,1.220f,0.065f,0.33f},
      {"idle_full_front","idle",20,0.0f,0.0f,0,0,0,-1},
      {"idle_full_34","idle",20,0.45f,0.04f,0,0,0,-1},
      {"hs81_full","Robin_Ani_HSRTactic_SpecialSkill",81,0.30f,0.04f,0,0,0,-1}
    };
    printf("base_yaw=%.3f fitc=%.3f %.3f %.3f fitd=%.3f\n",app.cam.o.base_yaw,fitc[0],fitc[1],fitc[2],fitd);
    float bmin[3]={1e9f,1e9f,1e9f}, bmax[3]={-1e9f,-1e9f,-1e9f}; for(uint32_t pi=0; pi<pk.n_points; pi++){ const float *q=app.fr.pos+3*(size_t)pi; for(int k=0;k<3;k++){ if(q[k]<bmin[k])bmin[k]=q[k]; if(q[k]>bmax[k])bmax[k]=q[k]; } } printf("fr bounds x %.3f..%.3f y %.3f..%.3f z %.3f..%.3f\n", bmin[0],bmax[0],bmin[1],bmax[1],bmin[2],bmax[2]);
    unsigned char *rgba=malloc((size_t)W*H*4);
    int maxshots = argc > 3 ? atoi(argv[3]) : (int)(sizeof(shots)/sizeof(shots[0]));
    int startshot = argc > 4 ? atoi(argv[4]) : 0;
    if(maxshots<1||maxshots>(int)(sizeof(shots)/sizeof(shots[0]))) maxshots=(int)(sizeof(shots)/sizeof(shots[0]));
    for (size_t si=(size_t)startshot; si<(size_t)maxshots; si++) {
        const struct Shot *s=&shots[si];
        if(strcmp(s->clip,"idle")==0){ live_app_play_raw_clip(&app,idlec,1); app.raw_clip_t=s->frame/60.0; }
        else { int c=body_find_clip(&pk,s->clip); if(c<0) continue; live_app_play_raw_clip(&app,c,1); app.raw_clip_t=s->frame/60.0; }
        app.cam.easing=0; app.cam.follow=0; app.cam.fo[0]=app.cam.fo[1]=app.cam.fo[2]=0;
        float tx=s->dist<0?fitc[0]:s->tx, ty=s->dist<0?fitc[2]:s->ty, tz=s->dist<0?fitc[1]:s->tz; float dd=s->dist<0?fitd:s->dist;
        /* Shot targets are given as (lateral x, up, depth); D3D world is z-up: (x, depth, up). */
        app.cam.o.center[0]=app.cam.o.face[0]=tx; app.cam.o.center[1]=app.cam.o.face[1]=tz; app.cam.o.center[2]=app.cam.o.face[2]=ty;
        app.cam.o.dist_full=app.cam.o.dist_face=dd; app.cam.o.yaw=s->yaw; app.cam.o.pitch=s->pitch; app.cam.o.zoom=0; app.cam.o.pan[0]=app.cam.o.pan[1]=0;
        live_app_step(&app,0.0,asp);
        printf("shot %s center %.3f %.3f %.3f cam %.3f %.3f %.3f th=%.3f\n", s->name, app.cam.o.center[0],app.cam.o.center[1],app.cam.o.center[2], app.view.cam[12],app.view.cam[13],app.view.cam[14], app.view.tan_half_y);
        draw_gl_set_outfit(gl,1,0,0); /* shoes_hidden only */
        draw_gl_frame(gl,&pk,&app.fr,&app.view,1); glFinish(); glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
        char out[512]; snprintf(out,sizeof out,"%s/%s.ppm",outdir,s->name); write_ppm(out,W,H,rgba); printf("wrote %s\n",out);
    }
    return 0;


}