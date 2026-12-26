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
    const int W = 1272, H = 2800; const double asp = (double)W / H;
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
    DrawGL *gl=draw_gl_create(&pk,look,looklen,W,H,ROBIN_GPU_MEDIUM,getproc,err,sizeof err);
    if(!gl){fprintf(stderr,"draw_gl %s\n",err);return 3;}
    draw_gl_set_background(gl, 0.035f, 0.052f, 0.105f, 1.0f, 1);
    draw_gl_set_crispness(gl, 1.0f, 0.72f);
    if(draw_gl_upload_textures_rtex(gl,&pk,err,sizeof err)){fprintf(stderr,"tex %s\n",err);return 4;}
    LiveApp app; if(live_app_init(&app,&pk,1,1,asp,err,sizeof err)){fprintf(stderr,"app %s\n",err);return 5;}
    /* Phone-equivalent state: auto blink + look_at on, MEDIUM tier, theme0 bg+floor, sharpness .72. */
    for(int i=0;i<120;i++) live_app_step(&app,1.0/60.0,asp);
    const struct { const char *name; float yaw, pitch; } views[] = { {"front",0.0f,0.0f}, {"side",1.5707963f,0.0f}, {"top",0.0f,1.45f}, {"back",3.1415927f,0.0f} };
    unsigned char *rgba=malloc((size_t)W*H*4);
    /* all original views first (accurate outfit), then nude */
    for (int pass=0; pass<2; pass++) {
        for (int v=0; v<4; v++) {
            app.cam.easing=0; app.cam.o.yaw=views[v].yaw; app.cam.o.pitch=views[v].pitch; app.cam.o.zoom=0; app.cam.o.pan[0]=app.cam.o.pan[1]=0;
            live_app_step(&app,0.0,asp);
            draw_gl_set_outfit(gl, pass?1:0, pass?1:0, pass?1:0);
            draw_gl_frame(gl,&pk,&app.fr,&app.view,1); glFinish();
            glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
            char out[512]; snprintf(out,sizeof out,"%s/%s_%s.ppm",outdir,views[v].name,pass?"nude":"orig");
            write_ppm(out,W,H,rgba); printf("wrote %s\n",out);
        }
    }
    return 0;

}