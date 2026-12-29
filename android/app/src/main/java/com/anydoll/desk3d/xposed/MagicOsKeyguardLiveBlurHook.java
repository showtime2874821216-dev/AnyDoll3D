package com.anydoll.desk3d.xposed;

import android.app.Application;
import android.app.KeyguardManager;
import android.app.WallpaperInfo;
import android.app.WallpaperManager;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.os.SystemClock;
import android.util.Log;
import android.view.View;
import android.view.ViewParent;

import java.lang.reflect.Method;
import java.util.Collections;
import java.util.Map;
import java.util.Set;
import java.util.WeakHashMap;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.XC_MethodHook;
import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.XposedHelpers;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

/**
 * LSPosed hook for Honor MagicOS 11 SystemUI (com.android.systemui).
 * Uses ONLY XposedBridge.hookAllMethods (100% compatible with LSPosed runtime)
 * and resolves actual declaring classes along inheritance hierarchies so hook
 * counts are exact and inherited methods are never silently missed.
 *
 * Targets:
 * 1) KeyguardWallpaper + BokehDrawable: keep live 3D DollWallpaperService visible.
 * 2) HnBlurView (lockscreen media card Liquid Glass renderer holding mFloatingLightHelper):
 *    skip drawing the frozen/static refracted bitmap on lockscreen when AnyDoll3D is active
 *    and apply a subtle rounded dark translucent scrim so live 3D Robin penetrates cleanly
 *    while white media controls remain legible. Restores original background on unlock.
 * 3) MediaWindowBlurView / ShotBlurView (fallback legacy screenshot blur path): suppress on
 *    lockscreen only when AnyDoll3D is active, preserving original background on unlock.
 */
public final class MagicOsKeyguardLiveBlurHook implements IXposedHookLoadPackage {
    private static final String TAG = "[AnyDoll3D-MagicOSBlur] ";
    private static final String SYSTEMUI_PKG = "com.android.systemui";
    private static final String ANYDOLL_PKG = "com.anydoll.desk3d";
    private static final String HN_BLUR_VIEW_CLS = "com.hihonor.systemui.magic.blur.HnBlurView";
    private static final String MEDIA_BLUR_CLS = "com.android.magic.blur.MediaWindowBlurView";
    private static final long ACTIVE_CACHE_MS = 1500L;

    /* Translucent dark scrim preserving text legibility over live 3D character */
    private static final int MEDIA_SCRIM_ARGB = 0x4D121626;
    private static final float MEDIA_SCRIM_CORNER_PX = 48f;

    private static final Map<View, Drawable> sSavedBackgrounds =
            Collections.synchronizedMap(new WeakHashMap<View, Drawable>());
    private static final Map<View, Boolean> sScrimAppliedViews =
            Collections.synchronizedMap(new WeakHashMap<View, Boolean>());
    private static final Map<View, Drawable> sSavedMediaViewBgs =
            Collections.synchronizedMap(new WeakHashMap<View, Drawable>());

    private static volatile Context sCachedContext;
    private static volatile long sLastCheckMs;
    private static volatile boolean sLastAnyDollActive;
    private static volatile boolean sLoggedHnBlurDiagOnce;
    private static volatile boolean sLoggedMediaDiagOnce;
    private static volatile Class<?> sMediaBlurClassRef;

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
            hooked += hookReturnTrueAlongHierarchy(kgWallpaperCls, "isDynamicLockscreenWallpaper");
            hooked += hookReturnTrueAlongHierarchy(kgWallpaperCls, "needTransparentBackground");
        }

        /* 2) BokehDrawable: stop stale static blur bitmap from covering live 3D wallpaper */
        Class<?> bokehCls = XposedHelpers.findClassIfExists(
                "com.hihonor.keyguard.view.effect.bokeh.BokehDrawable", cl);
        if (bokehCls != null) {
            hooked += hookReturnTrueAlongHierarchy(bokehCls, "isDynamicLockscreenWallpaper");
            hooked += hookSkipAlongHierarchy(bokehCls, "draw");
        }

        /* 3) HnBlurView: REAL MagicOS 11 lockscreen media card Liquid Glass / frozen bitmap renderer */
        Class<?> hnBlurCls = XposedHelpers.findClassIfExists(HN_BLUR_VIEW_CLS, cl);
        if (hnBlurCls != null) {
            hooked += hookHnBlurView(hnBlurCls);
        }

        /* 4) MediaWindowBlurView / ShotBlurView: secondary fallback for legacy screenshot blur path */
        Class<?> mediaBlurCls = XposedHelpers.findClassIfExists(MEDIA_BLUR_CLS, cl);
        sMediaBlurClassRef = mediaBlurCls;
        if (mediaBlurCls != null) {
            hooked += hookMediaWindowBlurView(mediaBlurCls);
        }

        String loadedMsg = TAG + "Loaded in SystemUI (v3.9.70 HnBlurView live media pass-through), exactHooks: " + hooked;
        XposedBridge.log(loadedMsg);
        Log.i("AnyDollBlurHook", loadedMsg);
    }

    private static int hookHnBlurView(Class<?> hnBlurCls) {
        int count = 0;

        count += hookMethodAlongHierarchy(hnBlurCls, "onDraw", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                if (!(param.thisObject instanceof View)) {
                    return;
                }
                View v = (View) param.thisObject;
                if (!HN_BLUR_VIEW_CLS.equals(v.getClass().getName())) {
                    return;
                }
                updateCachedContext(v.getContext());
                boolean isMediaCard = isLockscreenMediaHnBlurView(v);
                boolean active = isAnyDollActive(v.getContext());
                boolean locked = isKeyguardLockedState(v);
                logHnBlurDiagOnce(v, "onDraw", isMediaCard, active, locked);

                if (isMediaCard && active && locked) {
                    applyTranslucentMediaScrim(v);
                    param.setResult(null);
                } else if (Boolean.TRUE.equals(sScrimAppliedViews.get(v))) {
                    restoreOriginalBackground(v);
                }
            }
        });

        count += hookMethodAlongHierarchy(hnBlurCls, "onBlurredBitmapReady", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                if (!(param.thisObject instanceof View)) {
                    return;
                }
                View v = (View) param.thisObject;
                if (!HN_BLUR_VIEW_CLS.equals(v.getClass().getName())) {
                    return;
                }
                updateCachedContext(v.getContext());
                if (isLockscreenMediaHnBlurView(v) && isAnyDollActive(v.getContext()) && isKeyguardLockedState(v)) {
                    applyTranslucentMediaScrim(v);
                    v.invalidate();
                    param.setResult(null);
                }
            }
        });

        count += hookMethodAlongHierarchy(hnBlurCls, "setBlurType", new XC_MethodHook() {
            @Override
            protected void afterHookedMethod(MethodHookParam param) {
                if (!(param.thisObject instanceof View)) {
                    return;
                }
                View v = (View) param.thisObject;
                if (!HN_BLUR_VIEW_CLS.equals(v.getClass().getName())) {
                    return;
                }
                updateCachedContext(v.getContext());
                if (isLockscreenMediaHnBlurView(v) && isAnyDollActive(v.getContext()) && isKeyguardLockedState(v)) {
                    applyTranslucentMediaScrim(v);
                    v.invalidate();
                }
            }
        });

        return count;
    }

    private static int hookMediaWindowBlurView(Class<?> mediaBlurCls) {
        int count = 0;

        count += hookMethodAlongHierarchy(mediaBlurCls, "onShotBlurFinish", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                if (!(param.thisObject instanceof View)) {
                    return;
                }
                View v = (View) param.thisObject;
                if (!isMediaBlurInstance(v)) {
                    return;
                }
                updateCachedContext(v.getContext());
                boolean active = isAnyDollActive(v.getContext());
                boolean locked = isMediaWindowBlurOnLockscreen(v);
                logMediaDiagOnce(v, "onShotBlurFinish", active, locked);
                if (active && locked) {
                    saveAndClearMediaBg(v);
                    v.setAlpha(0f);
                    param.setResult(null);
                } else {
                    restoreMediaBg(v);
                }
            }
        });

        count += hookMethodAlongHierarchy(mediaBlurCls, "refresh", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                if (!(param.thisObject instanceof View)) {
                    return;
                }
                View v = (View) param.thisObject;
                if (!isMediaBlurInstance(v)) {
                    return;
                }
                updateCachedContext(v.getContext());
                if (isAnyDollActive(v.getContext()) && isMediaWindowBlurOnLockscreen(v)) {
                    saveAndClearMediaBg(v);
                    v.setAlpha(0f);
                    param.setResult(null);
                } else {
                    restoreMediaBg(v);
                }
            }
        });

        count += hookMethodAlongHierarchy(mediaBlurCls, "setVisibility", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                if (!(param.thisObject instanceof View) || param.args == null || param.args.length == 0) {
                    return;
                }
                View v = (View) param.thisObject;
                if (!isMediaBlurInstance(v)) {
                    return;
                }
                updateCachedContext(v.getContext());
                if (isAnyDollActive(v.getContext()) && isMediaWindowBlurOnLockscreen(v)) {
                    Object arg0 = param.args[0];
                    if (arg0 instanceof Integer && ((Integer) arg0) == View.VISIBLE) {
                        param.args[0] = Integer.valueOf(View.INVISIBLE);
                    }
                    v.setAlpha(0f);
                } else if (v.getAlpha() == 0f) {
                    restoreMediaBg(v);
                }
            }
        });

        count += hookMethodAlongHierarchy(mediaBlurCls, "onDraw", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                if (!(param.thisObject instanceof View)) {
                    return;
                }
                View v = (View) param.thisObject;
                if (!isMediaBlurInstance(v)) {
                    return;
                }
                if (isAnyDollActive(v.getContext()) && isMediaWindowBlurOnLockscreen(v)) {
                    param.setResult(null);
                }
            }
        });

        return count;
    }

    private static boolean isLockscreenMediaHnBlurView(View v) {
        if (v == null) {
            return false;
        }
        /* Primary ground-truth marker discovered in HONORAAK-AN00 SystemUI.apk */
        try {
            Object helper = XposedHelpers.getObjectField(v, "mFloatingLightHelper");
            if (helper != null) {
                return true;
            }
        } catch (Throwable ignored) {
        }
        /* Secondary fallback: check immediate view hierarchy for lockscreen media player ancestry */
        ViewParent p = v.getParent();
        int depth = 0;
        while (p != null && depth < 8) {
            String pn = p.getClass().getName();
            if (pn.contains("ControlCenter") || pn.contains("QuickSettings")) {
                return false;
            }
            if (pn.contains("Media") && (pn.contains("Card") || pn.contains("Panel")
                    || pn.contains("Player") || pn.contains("Carousel") || pn.contains("Host")
                    || pn.contains("Keyguard"))) {
                return true;
            }
            p = p.getParent();
            depth++;
        }
        return false;
    }

    private static boolean isMediaBlurInstance(View v) {
        Class<?> cls = sMediaBlurClassRef;
        if (cls != null) {
            return cls.isInstance(v);
        }
        return MEDIA_BLUR_CLS.equals(v.getClass().getName());
    }

    private static void applyTranslucentMediaScrim(View v) {
        if (!sSavedBackgrounds.containsKey(v)) {
            sSavedBackgrounds.put(v, v.getBackground());
        }
        if (!Boolean.TRUE.equals(sScrimAppliedViews.get(v))) {
            sScrimAppliedViews.put(v, Boolean.TRUE);
            try {
                GradientDrawable scrim = new GradientDrawable();
                scrim.setColor(MEDIA_SCRIM_ARGB);
                scrim.setCornerRadius(resolveCornerRadiusPx(v));
                v.setBackground(scrim);
            } catch (Throwable ignored) {
                v.setAlpha(0.28f);
            }
        }
    }

    private static float resolveCornerRadiusPx(View v) {
        try {
            Object r = XposedHelpers.getObjectField(v, "mRadius");
            if (r instanceof Number) {
                float val = ((Number) r).floatValue();
                if (val > 4f && val < 200f) {
                    return val;
                }
            }
        } catch (Throwable ignored) {
        }
        return MEDIA_SCRIM_CORNER_PX;
    }

    private static void restoreOriginalBackground(View v) {
        if (Boolean.TRUE.equals(sScrimAppliedViews.get(v))) {
            sScrimAppliedViews.put(v, Boolean.FALSE);
            Drawable orig = sSavedBackgrounds.remove(v);
            try {
                v.setBackground(orig);
                v.setAlpha(1f);
            } catch (Throwable ignored) {
            }
        }
    }

    private static void saveAndClearMediaBg(View v) {
        if (!sSavedMediaViewBgs.containsKey(v)) {
            sSavedMediaViewBgs.put(v, v.getBackground());
        }
        v.setBackground(null);
    }

    private static void restoreMediaBg(View v) {
        if (sSavedMediaViewBgs.containsKey(v)) {
            Drawable orig = sSavedMediaViewBgs.remove(v);
            v.setBackground(orig);
        }
        if (v.getAlpha() == 0f) {
            v.setAlpha(1f);
        }
    }

    private static boolean isMediaWindowBlurOnLockscreen(View v) {
        try {
            int sbState = XposedHelpers.getIntField(v, "mStatusBarState");
            if (sbState == 1) {
                return true;
            }
            if (sbState == 0) {
                return false;
            }
        } catch (Throwable ignored) {
        }
        return isKeyguardLocked(v.getContext());
    }

    private static boolean isKeyguardLockedState(View v) {
        return isKeyguardLocked(v != null ? v.getContext() : null);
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

    private static void logHnBlurDiagOnce(View v, String source, boolean isMedia, boolean active, boolean locked) {
        if (sLoggedHnBlurDiagOnce) {
            return;
        }
        sLoggedHnBlurDiagOnce = true;
        try {
            Object helper = null;
            Object blurType = null;
            Object materialPair = null;
            try {
                helper = XposedHelpers.getObjectField(v, "mFloatingLightHelper");
            } catch (Throwable ignored) {
            }
            try {
                blurType = XposedHelpers.getIntField(v, "mBlurType");
            } catch (Throwable ignored) {
            }
            try {
                materialPair = XposedHelpers.getObjectField(v, "materialPair");
            } catch (Throwable ignored) {
            }
            ViewParent p = v.getParent();
            XposedBridge.log(TAG + "HnBlurView diag (" + source + "): size=" + v.getWidth() + "x" + v.getHeight()
                    + ", isMedia=" + isMedia
                    + ", active=" + active
                    + ", locked=" + locked
                    + ", hasFloatingLight=" + (helper != null)
                    + ", blurType=" + blurType
                    + ", hasMaterialPair=" + (materialPair != null)
                    + ", parent=" + (p != null ? p.getClass().getName() : "null"));
        } catch (Throwable ignored) {
        }
    }

    private static void logMediaDiagOnce(View v, String source, boolean active, boolean locked) {
        if (sLoggedMediaDiagOnce) {
            return;
        }
        sLoggedMediaDiagOnce = true;
        try {
            int sbState = -1;
            try {
                sbState = XposedHelpers.getIntField(v, "mStatusBarState");
            } catch (Throwable ignored) {
            }
            XposedBridge.log(TAG + "MediaWindowBlurView diag (" + source + "): size="
                    + v.getWidth() + "x" + v.getHeight()
                    + ", sbState=" + sbState
                    + ", active=" + active
                    + ", locked=" + locked);
        } catch (Throwable ignored) {
        }
    }

    private static int hookReturnTrueAlongHierarchy(Class<?> cls, final String methodName) {
        return hookMethodAlongHierarchy(cls, methodName, new XC_MethodHook() {
            @Override
            protected void afterHookedMethod(MethodHookParam param) {
                if (isAnyDollActive(extractContext(param.thisObject))) {
                    param.setResult(Boolean.TRUE);
                }
            }
        });
    }

    private static int hookSkipAlongHierarchy(Class<?> cls, final String methodName) {
        return hookMethodAlongHierarchy(cls, methodName, new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                if (isAnyDollActive(extractContext(param.thisObject))) {
                    param.setResult(null);
                }
            }
        });
    }

    /**
     * Walks the class hierarchy to find the class(es) actually declaring methodName,
     * invokes XposedBridge.hookAllMethods on the first declaring class, and returns
     * the exact number of hooked methods (0 if not found — never lies).
     */
    private static int hookMethodAlongHierarchy(Class<?> startCls, String methodName, XC_MethodHook callback) {
        Class<?> c = startCls;
        while (c != null && c != Object.class) {
            try {
                if (declaresMethodNamed(c, methodName)) {
                    Set<?> hooked = XposedBridge.hookAllMethods(c, methodName, callback);
                    return (hooked != null) ? hooked.size() : 0;
                }
            } catch (Throwable t) {
                XposedBridge.log(TAG + "Failed hooking " + c.getName() + "." + methodName + ": " + t);
                return 0;
            }
            c = c.getSuperclass();
        }
        XposedBridge.log(TAG + "Method not found in hierarchy: " + startCls.getName() + "." + methodName);
        return 0;
    }

    private static boolean declaresMethodNamed(Class<?> cls, String methodName) {
        for (Method m : cls.getDeclaredMethods()) {
            if (methodName.equals(m.getName())) {
                return true;
            }
        }
        return false;
    }

    private static void updateCachedContext(Context ctx) {
        if (ctx != null) {
            Context app = ctx.getApplicationContext();
            sCachedContext = (app != null) ? app : ctx;
        }
    }

    private static Context extractContext(Object target) {
        if (target != null) {
            if (target instanceof View) {
                Context vc = ((View) target).getContext();
                if (vc != null) {
                    updateCachedContext(vc);
                    return sCachedContext;
                }
            }
            try {
                Object c = XposedHelpers.getObjectField(target, "mContext");
                if (c instanceof Context) {
                    updateCachedContext((Context) c);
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
                updateCachedContext((Context) app);
                return sCachedContext;
            }
        } catch (Throwable ignored) {
        }
        return null;
    }

    private static boolean isAnyDollActive(Context ctx) {
        Context c = (ctx != null) ? ctx : sCachedContext;
        if (c == null) {
            /* Do NOT latch false into the TTL cache when context is unavailable */
            return sLastAnyDollActive;
        }
        long now = SystemClock.uptimeMillis();
        if (now - sLastCheckMs < ACTIVE_CACHE_MS && sLastCheckMs != 0L) {
            return sLastAnyDollActive;
        }
        boolean active = false;
        try {
            WallpaperManager wm = WallpaperManager.getInstance(c);
            if (wm != null) {
                WallpaperInfo info = wm.getWallpaperInfo();
                active = (info != null && ANYDOLL_PKG.equals(info.getPackageName()));
            }
        } catch (Throwable ignored) {
            return sLastAnyDollActive;
        }
        sLastAnyDollActive = active;
        sLastCheckMs = now;
        return active;
    }
}
