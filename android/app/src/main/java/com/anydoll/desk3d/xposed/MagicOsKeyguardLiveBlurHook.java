package com.anydoll.desk3d.xposed;

import android.app.Application;
import android.app.KeyguardManager;
import android.app.WallpaperInfo;
import android.app.WallpaperManager;
import android.content.Context;
import android.os.SystemClock;
import android.util.Log;
import android.view.View;
import android.view.ViewParent;

import java.lang.reflect.Method;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.XC_MethodHook;
import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.XposedHelpers;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

/**
 * LSPosed hook for Honor MagicOS SystemUI (com.android.systemui).
 * Uses ONLY XposedBridge.hookAllMethods (100% compatible with LSPosed runtime).
 * 1) KeyguardWallpaper + BokehDrawable: keep live 3D DollWallpaperService visible on lockscreen/bouncer.
 * 2) MediaWindowBlurView (subclass of ShotBlurView): suppress stale screenshot blur bitmap on lockscreen
 *    media player card when AnyDoll3D is active so the live 3D model penetrates cleanly in real time.
 */
public final class MagicOsKeyguardLiveBlurHook implements IXposedHookLoadPackage {
    private static final String TAG = "[AnyDoll3D-MagicOSBlur] ";
    private static final String SYSTEMUI_PKG = "com.android.systemui";
    private static final String ANYDOLL_PKG = "com.anydoll.desk3d";
    private static final String MEDIA_BLUR_CLS = "com.android.magic.blur.MediaWindowBlurView";
    private static final long ACTIVE_CACHE_MS = 1500L;

    private static volatile Context sCachedContext;
    private static volatile long sLastCheckMs;
    private static volatile boolean sLastAnyDollActive;
    private static volatile boolean sLoggedMediaDiagOnce;

    @Override
    public void handleLoadPackage(XC_LoadPackage.LoadPackageParam lpparam) {
        if (lpparam == null || !SYSTEMUI_PKG.equals(lpparam.packageName)) {
            return;
        }
        ClassLoader cl = lpparam.classLoader;
        int hooked = 0;

        /* 1) KeyguardWallpaper: recognize AnyDoll3D as dynamic lockscreen wallpaper */
        Class<?> kgWallpaperCls = XposedHelpers.findClassIfExists(
                "com.hihonor.keyguard.wallpaper.KeyguardWallpaper", cl);
        if (kgWallpaperCls != null) {
            hooked += hookReturnTrueWhenActive(kgWallpaperCls, "isDynamicLockscreenWallpaper");
            hooked += hookReturnTrueWhenActive(kgWallpaperCls, "needTransparentBackground");
        }

        /* 2) BokehDrawable: stop stale static blur bitmap from covering live 3D wallpaper */
        Class<?> bokehCls = XposedHelpers.findClassIfExists(
                "com.hihonor.keyguard.view.effect.bokeh.BokehDrawable", cl);
        if (bokehCls != null) {
            hooked += hookReturnTrueWhenActive(bokehCls, "isDynamicLockscreenWallpaper");
            hooked += hookSkipWhenActive(bokehCls, "draw");
        }

        /* 3) MediaWindowBlurView / ShotBlurView: eliminate stale static screenshot blur on lockscreen media card */
        Class<?> mediaBlurCls = XposedHelpers.findClassIfExists(MEDIA_BLUR_CLS, cl);
        if (mediaBlurCls != null) {
            hooked += hookMediaWindowBlurView(mediaBlurCls);
        }
        Class<?> shotBlurCls = XposedHelpers.findClassIfExists(
                "com.android.magic.blur.ShotBlurView", cl);
        if (shotBlurCls != null) {
            hooked += hookShotBlurViewOnDraw(shotBlurCls);
        }

        String loadedMsg = TAG + "Loaded in SystemUI (v3.9.69 lockscreen media live pass-through), hooks: " + hooked;
        XposedBridge.log(loadedMsg);
        Log.i("AnyDollBlurHook", loadedMsg);
    }

    private static int hookMediaWindowBlurView(Class<?> cls) {
        int count = 0;

        try {
            XposedBridge.hookAllMethods(cls, "onShotBlurFinish", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    if (!(param.thisObject instanceof View)) {
                        return;
                    }
                    View v = (View) param.thisObject;
                    if (shouldPassThroughLockscreenMedia(v)) {
                        v.setAlpha(0f);
                        v.setBackground(null);
                        logMediaDiagnosticsOnce(v, "onShotBlurFinish");
                        param.setResult(null);
                    }
                }
            });
            count++;
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed hooking MediaWindowBlurView.onShotBlurFinish: " + t);
        }

        try {
            XposedBridge.hookAllMethods(cls, "refresh", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    if (!(param.thisObject instanceof View)) {
                        return;
                    }
                    View v = (View) param.thisObject;
                    if (shouldPassThroughLockscreenMedia(v)) {
                        v.setAlpha(0f);
                        v.setBackground(null);
                        logMediaDiagnosticsOnce(v, "refresh");
                        param.setResult(null);
                    } else if (v.getAlpha() == 0f) {
                        v.setAlpha(1f);
                    }
                }
            });
            count++;
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed hooking MediaWindowBlurView.refresh: " + t);
        }

        try {
            XposedBridge.hookAllMethods(cls, "setVisibility", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    if (!(param.thisObject instanceof View) || param.args == null || param.args.length == 0) {
                        return;
                    }
                    View v = (View) param.thisObject;
                    if (shouldPassThroughLockscreenMedia(v)) {
                        Object arg0 = param.args[0];
                        if (arg0 instanceof Integer && ((Integer) arg0) == View.VISIBLE) {
                            param.args[0] = Integer.valueOf(View.INVISIBLE);
                        }
                        v.setAlpha(0f);
                        logMediaDiagnosticsOnce(v, "setVisibility");
                    } else if (v.getAlpha() == 0f) {
                        v.setAlpha(1f);
                    }
                }
            });
            count++;
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed hooking MediaWindowBlurView.setVisibility: " + t);
        }

        return count;
    }

    private static int hookShotBlurViewOnDraw(Class<?> shotBlurCls) {
        try {
            XposedBridge.hookAllMethods(shotBlurCls, "onDraw", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    if (!(param.thisObject instanceof View)) {
                        return;
                    }
                    View v = (View) param.thisObject;
                    if (!MEDIA_BLUR_CLS.equals(v.getClass().getName())) {
                        return;
                    }
                    if (shouldPassThroughLockscreenMedia(v)) {
                        logMediaDiagnosticsOnce(v, "ShotBlurView.onDraw");
                        param.setResult(null);
                    }
                }
            });
            return 1;
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed hooking ShotBlurView.onDraw: " + t);
            return 0;
        }
    }

    private static boolean shouldPassThroughLockscreenMedia(View v) {
        Context ctx = v.getContext();
        if (!isAnyDollActive(ctx)) {
            return false;
        }
        int sbState = -1;
        try {
            sbState = XposedHelpers.getIntField(v, "mStatusBarState");
        } catch (Throwable ignored) {
        }
        if (sbState == 1) {
            return true;
        }
        return isKeyguardLocked(ctx);
    }

    private static boolean isKeyguardLocked(Context ctx) {
        try {
            Context c = (ctx != null) ? ctx : sCachedContext;
            if (c != null) {
                KeyguardManager km = (KeyguardManager) c.getSystemService(Context.KEYGUARD_SERVICE);
                if (km != null) {
                    return km.isKeyguardLocked();
                }
            }
        } catch (Throwable ignored) {
        }
        return false;
    }

    private static void logMediaDiagnosticsOnce(View v, String source) {
        if (sLoggedMediaDiagOnce) {
            return;
        }
        sLoggedMediaDiagOnce = true;
        try {
            int sbState = -1;
            Object rtBlur = null;
            try {
                sbState = XposedHelpers.getIntField(v, "mStatusBarState");
            } catch (Throwable ignored) {
            }
            try {
                rtBlur = XposedHelpers.getObjectField(v, "mRealTimeBlur");
            } catch (Throwable ignored) {
            }
            ViewParent p = v.getParent();
            String parentName = (p != null) ? p.getClass().getName() : "null";
            XposedBridge.log(TAG + "MediaWindowBlurView diag (" + source + "): size="
                    + v.getWidth() + "x" + v.getHeight()
                    + ", statusBarState=" + sbState
                    + ", realTimeBlur=" + (rtBlur != null ? rtBlur.getClass().getName() : "null")
                    + ", parent=" + parentName);
        } catch (Throwable ignored) {
        }
    }

    private static int hookReturnTrueWhenActive(Class<?> cls, String methodName) {
        try {
            XposedBridge.hookAllMethods(cls, methodName, new XC_MethodHook() {
                @Override
                protected void afterHookedMethod(MethodHookParam param) {
                    if (isAnyDollActive(extractContext(param.thisObject))) {
                        param.setResult(Boolean.TRUE);
                    }
                }
            });
            return 1;
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed hooking " + cls.getName() + "." + methodName + ": " + t);
            return 0;
        }
    }

    private static int hookSkipWhenActive(Class<?> cls, String methodName) {
        try {
            XposedBridge.hookAllMethods(cls, methodName, new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    if (isAnyDollActive(extractContext(param.thisObject))) {
                        param.setResult(null);
                    }
                }
            });
            return 1;
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed hooking " + cls.getName() + "." + methodName + ": " + t);
            return 0;
        }
    }

    private static Context extractContext(Object target) {
        if (target != null) {
            if (target instanceof View) {
                Context vc = ((View) target).getContext();
                if (vc != null) {
                    sCachedContext = vc.getApplicationContext();
                    return sCachedContext;
                }
            }
            try {
                Object c = XposedHelpers.getObjectField(target, "mContext");
                if (c instanceof Context) {
                    sCachedContext = ((Context) c).getApplicationContext();
                    return sCachedContext;
                }
            } catch (Throwable ignored) {
            }
        }
        Context cached = sCachedContext;
        if (cached != null) {
            return cached;
        }
        try {
            Class<?> atCls = Class.forName("android.app.ActivityThread");
            Method m = atCls.getDeclaredMethod("currentApplication");
            Object app = m.invoke(null);
            if (app instanceof Application) {
                sCachedContext = ((Application) app).getApplicationContext();
                return sCachedContext;
            }
        } catch (Throwable ignored) {
        }
        return null;
    }

    private static boolean isAnyDollActive(Context ctx) {
        long now = SystemClock.uptimeMillis();
        if (now - sLastCheckMs < ACTIVE_CACHE_MS && sLastCheckMs != 0L) {
            return sLastAnyDollActive;
        }
        boolean active = false;
        try {
            Context c = (ctx != null) ? ctx : sCachedContext;
            if (c != null) {
                WallpaperManager wm = WallpaperManager.getInstance(c);
                if (wm != null) {
                    WallpaperInfo info = wm.getWallpaperInfo();
                    active = (info != null && ANYDOLL_PKG.equals(info.getPackageName()));
                }
            }
        } catch (Throwable ignored) {
            active = sLastAnyDollActive;
        }
        sLastAnyDollActive = active;
        sLastCheckMs = now;
        return active;
    }
}
