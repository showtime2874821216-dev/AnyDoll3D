package com.anydoll.desk3d.xposed;

import android.app.Application;
import android.app.WallpaperInfo;
import android.app.WallpaperManager;
import android.content.Context;
import android.os.SystemClock;
import android.util.Log;

import java.lang.reflect.Method;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.XC_MethodHook;
import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.XposedHelpers;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

/**
 * LSPosed hook for Honor MagicOS SystemUI (com.android.systemui).
 * Enables real-time keyguard & PIN bouncer GPU window blur and suppresses the stale
 * static BokehDrawable / blurWallpaper bitmap ONLY while AnyDoll3D is the active live wallpaper.
 */
public final class MagicOsKeyguardLiveBlurHook implements IXposedHookLoadPackage {
    private static final String TAG = "[AnyDoll3D-MagicOSBlur] ";
    private static final String SYSTEMUI_PKG = "com.android.systemui";
    private static final String ANYDOLL_PKG = "com.anydoll.desk3d";
    private static final long ACTIVE_CACHE_MS = 1500L;

    private static volatile Context sCachedContext;
    private static volatile long sLastCheckMs;
    private static volatile boolean sLastAnyDollActive;

    @Override
    public void handleLoadPackage(XC_LoadPackage.LoadPackageParam lpparam) {
        if (lpparam == null || !SYSTEMUI_PKG.equals(lpparam.packageName)) {
            return;
        }
        ClassLoader cl = lpparam.classLoader;
        int hooked = 0;

        /* 1) HnViewBlurControllerImpl: allow real-time keyguard blur and suppress stale blurred bitmap */
        Class<?> viewBlurCls = XposedHelpers.findClassIfExists(
                "com.android.magic.blur.HnViewBlurControllerImpl", cl);
        if (viewBlurCls != null) {
            hooked += hookReturnTrueWhenActive(viewBlurCls, "isSupportRealTimeBlurOnKeyguard");
            hooked += hookReturnTrueWhenActive(viewBlurCls, "isTransparentWallpaper");
            hooked += hookReturnNullWhenActive(viewBlurCls, "getKeyguardBluredBitmap");
        }

        /* 2) KeyguardWallpaper: recognize AnyDoll3D as dynamic lockscreen wallpaper with transparent backdrop */
        Class<?> kgWallpaperCls = XposedHelpers.findClassIfExists(
                "com.hihonor.keyguard.wallpaper.KeyguardWallpaper", cl);
        if (kgWallpaperCls != null) {
            hooked += hookReturnTrueWhenActive(kgWallpaperCls, "isDynamicLockscreenWallpaper");
            hooked += hookReturnTrueWhenActive(kgWallpaperCls, "needTransparentBackground");
        }

        /* 3) BokehDrawable: stop stale static blur bitmap from drawing over live 3D wallpaper on PIN bouncer */
        Class<?> bokehCls = XposedHelpers.findClassIfExists(
                "com.hihonor.keyguard.view.effect.bokeh.BokehDrawable", cl);
        if (bokehCls != null) {
            hooked += hookReturnTrueWhenActive(bokehCls, "isDynamicLockscreenWallpaper");
            hooked += hookReturnNullWhenActive(bokehCls, "getBlurForTextBitmap");
            hooked += hookSkipWhenActive(bokehCls, "draw");
        }

        /* 4) SystemUiUtil: enable real-time keyguard window blur when AnyDoll3D is active */
        Class<?> sysUiUtilCls = XposedHelpers.findClassIfExists(
                "com.android.systemui.utils.SystemUiUtil", cl);
        if (sysUiUtilCls != null) {
            hooked += hookReturnTrueWhenActive(sysUiUtilCls, "isKeyguardWindowBlurEnable");
        }

        String loadedMsg = TAG + "Loaded in SystemUI, hooks installed: " + hooked;
        XposedBridge.log(loadedMsg);
        Log.i("AnyDollBlurHook", loadedMsg);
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

    private static int hookReturnNullWhenActive(Class<?> cls, String methodName) {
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
