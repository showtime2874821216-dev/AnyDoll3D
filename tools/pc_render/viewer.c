/* pc_viewer.c - live interactive desktop viewer for the phone-equivalent AnyDoll3D pipeline. */
#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include "body.h"
#include "live_app.h"
#include "draw_gl.h"

static int RAW_W = 720, RAW_H = 1280;
static int WIN_W = 2800, WIN_H = 1900;
static int TOP_H = 78, BOT_H = 54;
static LiveApp app; static BodyPack pk; static DrawGL *gl; static EGLDisplay dpy; static EGLSurface surf; static EGLContext ctx;
static unsigned char *pix_raw, *pix_orig, *pix_nude;
static int mode = 3; /* 1 original full, 2 nude full, 3 side-by-side */
static int paused = 0, autorot = 0, dragging = 0, panning = 0, lastx = 0, lasty = 0;
static int g_cw = 1080, g_ch = 900; static HWND g_hwnd = NULL;
static int view_yaw_set = 0;
static double g_dt = 1.0 / 60.0;
static LARGE_INTEGER g_qpf; static LARGE_INTEGER g_qpc;
static int g_gesture = -1;
static int g_show_help = 1;
static HFONT g_font = NULL, g_fontb = NULL;
static HDC g_memdc = NULL; static HBITMAP g_membmp = NULL; static void *g_membits = NULL;

static void *getproc(const char *n) { return (void *)(uintptr_t)eglGetProcAddress(n); }
static unsigned char *read_file(const char *p, size_t *len) { FILE *f=fopen(p,"rb"); if(!f) return NULL; fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET); unsigned char*b=malloc(n>0?(size_t)n:1); if(b && n>0 && fread(b,1,(size_t)n,f)!=(size_t)n){free(b);b=NULL;} fclose(f); if(len)*len=(size_t)n; return b; }

static void fail(const wchar_t *msg) { MessageBoxW(NULL, msg, L"AnyDoll3D 本地实时预览 - 启动失败", MB_OK | MB_ICONERROR); }
static void flip_bgra(unsigned char *dst, const unsigned char *src) {
    for (int y=0; y<RAW_H; y++) {
        const unsigned char *s = src + (size_t)(RAW_H-1-y)*RAW_W*4;
        unsigned char *d = dst + (size_t)y*RAW_W*4;
        for (int x=0; x<RAW_W; x++) { d[0]=s[2]; d[1]=s[1]; d[2]=s[0]; d[3]=255; s+=4; d+=4; }
    }
}

static void render_once(void) {
    if (mode == 1) {
        draw_gl_set_outfit(gl,0,0,0);
        draw_gl_frame(gl,&pk,&app.fr,&app.view,1); glFinish();
        glReadPixels(0,0,RAW_W,RAW_H,GL_RGBA,GL_UNSIGNED_BYTE,pix_raw);
        flip_bgra(pix_orig,pix_raw);
    } else if (mode == 2) {
        draw_gl_set_outfit(gl,1,1,1);
        draw_gl_frame(gl,&pk,&app.fr,&app.view,1); glFinish();
        glReadPixels(0,0,RAW_W,RAW_H,GL_RGBA,GL_UNSIGNED_BYTE,pix_raw);
        flip_bgra(pix_nude,pix_raw);
    } else {
        draw_gl_set_outfit(gl,0,0,0);
        draw_gl_frame(gl,&pk,&app.fr,&app.view,1); glFinish();
        glReadPixels(0,0,RAW_W,RAW_H,GL_RGBA,GL_UNSIGNED_BYTE,pix_raw);
        flip_bgra(pix_orig,pix_raw);
        draw_gl_set_outfit(gl,1,1,1);
        draw_gl_frame(gl,&pk,&app.fr,&app.view,1); glFinish();
        glReadPixels(0,0,RAW_W,RAW_H,GL_RGBA,GL_UNSIGNED_BYTE,pix_raw);
        flip_bgra(pix_nude,pix_raw);
    }
}

static void draw_panel(HDC dc, int x, int y, int w, int h, const unsigned char *bg, const wchar_t *label) {
    BITMAPINFO bi; memset(&bi,0,sizeof bi);
    bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth=RAW_W; bi.bmiHeader.biHeight=-RAW_H; bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32; bi.bmiHeader.biCompression=BI_RGB;
    StretchDIBits(dc, x, y, w, h, 0, 0, RAW_W, RAW_H, bg, &bi, DIB_RGB_COLORS, SRCCOPY);
    RECT r={x+10,y+8,x+w-10,y+60}; SetBkMode(dc,TRANSPARENT); SetTextColor(dc,RGB(255,255,255)); HGDIOBJ old=SelectObject(dc,g_fontb); DrawTextW(dc,label,-1,&r,DT_LEFT|DT_TOP|DT_SINGLELINE); SelectObject(dc,old);
    HPEN pen=CreatePen(PS_SOLID,1,RGB(92,96,126)); HGDIOBJ op=SelectObject(dc,pen); HGDIOBJ ob=SelectObject(dc,GetStockObject(NULL_BRUSH)); Rectangle(dc,x-1,y-1,x+w+1,y+h+1); SelectObject(dc,ob); SelectObject(dc,op); DeleteObject(pen);
}

static void draw_ui(HDC wdc) {
    RECT crc; GetClientRect(g_hwnd,&crc); int cw=crc.right, ch=crc.bottom; if(cw<32||ch<32) return;
    HBRUSH bgbr=CreateSolidBrush(RGB(18,19,28)); RECT all={0,0,cw,ch}; FillRect(g_memdc,&all,bgbr); DeleteObject(bgbr);
    SetBkMode(g_memdc,TRANSPARENT); wchar_t title[512];
    swprintf(title,512,L"AnyDoll3D 本地实时预览 v3.9.10 | 左键拖动旋转 · 右键拖动平移 · 滚轮缩放 · 1原版 2裸体 3并排 · 空格暂停 · R重置 · T自动旋转 · G换动作 · ESC退出");
    RECT tr={16,6,cw-16,TOP_H-4}; SetTextColor(g_memdc,RGB(232,234,246)); HGDIOBJ old=SelectObject(g_memdc,g_font); DrawTextW(g_memdc,title,-1,&tr,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    int gap=16, avail_h=ch-TOP_H-BOT_H, avail_w=cw-32; if(avail_h<20)avail_h=20; if(avail_w<20)avail_w=20;
    int ph=avail_h, pw=(int)(ph*(double)RAW_W/RAW_H);
    if(mode==3){ if(pw*2+gap>avail_w){ pw=(avail_w-gap)/2; ph=(int)(pw*(double)RAW_H/RAW_W); } }
    else if(pw>avail_w){ pw=avail_w; ph=(int)(pw*(double)RAW_H/RAW_W); }
    if(pw<10 || ph<10){ BitBlt(wdc,0,0,cw,ch,g_memdc,0,0,SRCCOPY); return; }
    int total=(mode==3)? pw*2+gap : pw; int x0=(cw-total)/2; int y0=TOP_H + (avail_h-ph)/2;
    if(mode==1 || mode==3){ draw_panel(g_memdc,x0,y0,pw,ph,pix_orig,L"原版模型（穿衣）"); if(mode==3) draw_panel(g_memdc,x0+pw+gap,y0,pw,ph,pix_nude,L"裸体 v3.9.10（手指 retarget）"); }
    if(mode==2) draw_panel(g_memdc,x0,y0,pw,ph,pix_nude,L"裸体 v3.9.10（手指 retarget）");
    RECT br={16,ch-BOT_H+2,cw-16,ch-2}; SetTextColor(g_memdc,RGB(165,172,200)); SelectObject(g_memdc,g_font);
    const char *gn=live_app_gesture_count(&app)>0 ? live_app_selected_gesture(&app) : "";
    swprintf(title,512,L"实时渲染（同 draw_gl / 同贴图 / 同状态机）  FPS≈%.0f  %ls  %ls  %hs   %ls", 1.0/g_dt, paused?L"已暂停":L"播放中", autorot?L"自动旋转开":L"自动旋转关", gn, dragging?L"拖动旋转中":(panning?L"平移中":L""));
    DrawTextW(g_memdc,title,-1,&br,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS); SelectObject(g_memdc,old);
    BitBlt(wdc,0,0,cw,ch,g_memdc,0,0,SRCCOPY);
}

static void recreate_backbuffer(HWND hwnd, int w, int h) {
    if(w<32) w=32; if(h<32) h=32;
    HDC wdc=GetDC(hwnd); HDC ndc=CreateCompatibleDC(wdc); HBITMAP nb=CreateCompatibleBitmap(wdc,w,h); ReleaseDC(hwnd,wdc);
    SelectObject(ndc,nb);
    if(g_membmp) DeleteObject(g_membmp); if(g_memdc) DeleteDC(g_memdc);
    g_memdc=ndc; g_membmp=nb; g_cw=w; g_ch=h;
}

static void init_gl(void) {
    dpy=eglGetDisplay(EGL_DEFAULT_DISPLAY); EGLint maj=0,min=0; if(dpy==EGL_NO_DISPLAY||!eglInitialize(dpy,&maj,&min)){fail(L"EGL 初始化失败"); exit(2);} 
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint ca[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};
    EGLConfig cfg; EGLint nc=0; if(!eglChooseConfig(dpy,ca,&cfg,1,&nc)||nc<1){fail(L"EGL config 失败");exit(2);} 
    const EGLint pa[]={EGL_WIDTH,RAW_W,EGL_HEIGHT,RAW_H,EGL_NONE}; surf=eglCreatePbufferSurface(dpy,cfg,pa);
    const EGLint cx[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE}; ctx=eglCreateContext(dpy,cfg,EGL_NO_CONTEXT,cx);
    if(surf==EGL_NO_SURFACE||ctx==EGL_NO_CONTEXT||!eglMakeCurrent(dpy,surf,surf,ctx)){fail(L"EGL 上下文失败");exit(2);} 
}

static void cleanup(void) { if(gl) draw_gl_destroy(gl); if(ctx) eglDestroyContext(dpy,ctx); if(surf) eglDestroySurface(dpy,surf); if(dpy) eglTerminate(dpy); if(g_memdc) DeleteDC(g_memdc); if(g_membmp) DeleteObject(g_membmp); if(g_font) DeleteObject(g_font); if(g_fontb) DeleteObject(g_fontb); }

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch(m) {
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: return 0;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc=BeginPaint(h,&ps); RECT rc; GetClientRect(h,&rc); if(g_memdc) BitBlt(dc,0,0,rc.right,rc.bottom,g_memdc,0,0,SRCCOPY); EndPaint(h,&ps); return 0; }
    case WM_LBUTTONDOWN: dragging=1; lastx=(short)LOWORD(l); lasty=(short)HIWORD(l); SetCapture(h); return 0;
    case WM_LBUTTONUP: if(dragging){dragging=0; if(!panning) ReleaseCapture();} return 0;
    case WM_RBUTTONDOWN: panning=1; lastx=(short)LOWORD(l); lasty=(short)HIWORD(l); SetCapture(h); return 0;
    case WM_RBUTTONUP: if(panning){panning=0; if(!dragging) ReleaseCapture();} return 0;
    case WM_MOUSEMOVE: if(dragging){ int x=(short)LOWORD(l), y=(short)HIWORD(l); live_app_orbit_delta(&app,(float)(x-lastx),(float)(y-lasty)); lastx=x; lasty=y; } else if(panning){ int x=(short)LOWORD(l), y=(short)HIWORD(l); live_app_pan_delta(&app,(float)(x-lastx),(float)(y-lasty),g_ch); lastx=x; lasty=y; } return 0;
    case WM_MOUSEWHEEL: live_app_zoom_delta(&app, (float)GET_WHEEL_DELTA_WPARAM(w)/120.0f); return 0;
    case WM_KEYDOWN:
        if(w==VK_ESCAPE) PostQuitMessage(0);
        else if(w=='1') mode=1; else if(w=='2') mode=2; else if(w=='3') mode=3;
        else if(w==VK_SPACE) paused=!paused;
        else if(w=='R') { live_app_preset(&app,ROBIN_CAM_FULL); }
        else if(w=='T') autorot=!autorot;
        else if(w=='G') { int n=live_app_gesture_count(&app); if(n>0){ g_gesture=(g_gesture+1)%n; live_app_select_gesture(&app,g_gesture); live_app_gesture_play(&app,g_gesture==0); } }
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    } return DefWindowProcW(h,m,w,l);
}

int APIENTRY WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmdline, int nshow) {
    SetProcessDPIAware();
    char dir[1024]="robin_assets";
    int argc=0; LPWSTR *wargv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(wargv && argc>1) { WideCharToMultiByte(CP_UTF8,0,wargv[1],-1,dir,sizeof dir,0,0); }
    if(wargv) LocalFree(wargv);
    char path[1200]; snprintf(path,sizeof path,"%s/robin.pack",dir);
    char err[512]; memset(&pk,0,sizeof pk);
    if(body_load(&pk,path,err,sizeof err)){ wchar_t m[512]; swprintf(m,512,L"读取模型包失败：%hs", path); fail(m); return 1; }
    size_t looklen=0; snprintf(path,sizeof path,"%s/look.side",dir); unsigned char *look=read_file(path,&looklen);
    init_gl();
    gl=draw_gl_create(&pk,look,looklen,RAW_W,RAW_H,ROBIN_GPU_MEDIUM,getproc,err,sizeof err);
    if(!gl){ wchar_t m[512]; swprintf(m,512,L"draw_gl 创建失败：%hs", err); fail(m); return 3; }
    draw_gl_set_background(gl,0.035f,0.052f,0.105f,1.0f,1); draw_gl_set_crispness(gl,1.0f,0.72f);
    if(draw_gl_upload_textures_rtex(gl,&pk,err,sizeof err)){ wchar_t m[512]; swprintf(m,512,L"贴图上传失败：%hs", err); fail(m); return 4; }
    double asp=(double)RAW_W/RAW_H;
    if(live_app_init(&app,&pk,1,1,asp,err,sizeof err)){ wchar_t m[512]; swprintf(m,512,L"LiveApp 初始化失败：%hs", err); fail(m); return 5; }
    for(int i=0;i<120;i++) live_app_step(&app,1.0/60.0,asp);
    pix_raw=malloc((size_t)RAW_W*RAW_H*4); pix_orig=malloc((size_t)RAW_W*RAW_H*4); pix_nude=malloc((size_t)RAW_W*RAW_H*4);
    g_font=CreateFontW(-30,0,0,0,FW_NORMAL,0,0,0,GB2312_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_SWISS,L"Microsoft YaHei");
    g_fontb=CreateFontW(-40,0,0,0,FW_SEMIBOLD,0,0,0,GB2312_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_SWISS,L"Microsoft YaHei");
    WNDCLASSW wc; memset(&wc,0,sizeof wc); wc.style=CS_OWNDC; wc.lpfnWndProc=wndproc; wc.hInstance=hi; wc.hCursor=LoadCursor(NULL,IDC_ARROW); wc.hbrBackground=CreateSolidBrush(RGB(18,19,28)); wc.lpszClassName=L"AnyDollPreviewWnd"; RegisterClassW(&wc);
    RECT wr={0,0,WIN_W,WIN_H}; AdjustWindowRect(&wr,WS_OVERLAPPEDWINDOW,0);
    HWND hwnd=CreateWindowW(wc.lpszClassName,L"AnyDoll3D 本地实时渲染 — 左：原版 / 右：裸体",WS_OVERLAPPEDWINDOW|WS_VISIBLE,260,180,wr.right-wr.left,wr.bottom-wr.top,NULL,NULL,hi,NULL);
    ShowWindow(hwnd,nshow); UpdateWindow(hwnd); SetForegroundWindow(hwnd);
    g_hwnd=hwnd; int mw=GetSystemMetrics(SM_CXSCREEN)+2, mh=GetSystemMetrics(SM_CYSCREEN)+2; HDC sdc=GetDC(NULL); g_memdc=CreateCompatibleDC(sdc); g_membmp=CreateCompatibleBitmap(sdc,mw,mh); SelectObject(g_memdc,g_membmp); ReleaseDC(NULL,sdc); g_cw=mw; g_ch=mh;
    QueryPerformanceFrequency(&g_qpf); QueryPerformanceCounter(&g_qpc);
    MSG msg; int running=1; LARGE_INTEGER prev=g_qpc;
    while(running){ while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){ if(msg.message==WM_QUIT){running=0;break;} TranslateMessage(&msg); DispatchMessageW(&msg); } if(!running)break;
        QueryPerformanceCounter(&g_qpc); double d=(double)(g_qpc.QuadPart-prev.QuadPart)/(double)g_qpf.QuadPart; prev=g_qpc; if(d>0.1)d=0.1; g_dt=d;
        if(!paused){ if(autorot && !dragging && !panning) live_app_orbit_delta(&app,(float)(28.0*d),0.0f); live_app_step(&app,d,asp); }
        render_once(); HDC wdc=GetDC(hwnd); draw_ui(wdc); ReleaseDC(hwnd,wdc);
        if(d<1.0/60.0) Sleep(3);
    }
    cleanup(); return 0; }