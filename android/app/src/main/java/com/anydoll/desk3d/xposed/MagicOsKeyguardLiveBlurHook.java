package com.anydoll.desk3d.xposed;

import android.app.Application;
import android.app.WallpaperInfo;
import android.app.WallpaperManager;
import android.content.Context;
import android.graphics.Outline;
import android.graphics.Rect;
import android.os.SystemClock;
import android.util.Log;
import android.view.View;
import android.view.ViewOutlineProvider;
import android.view.ViewParent;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.util.Collections;
import java.util.Locale;
import java.util.Map;
import java.util.WeakHashMap;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.XC_MethodHook;
import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.XposedHelpers;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

/**
 * LSPosed hook for Honor MagicOS SystemUI (com.android.systemui).
 * 1) Keeps the keyguard & PIN bouncer backdrop transparent so the live 3D DollWallpaperService
 *    renders in real time behind the PIN keypad.
 * 2) Suppresses the dark rectangular button blur / shadow layer on NumPadKey (HnNumberButton /
 *    HnBlurSwitch / DynamicBlurAdapter / ButtonViewModel) and clips each NumPadKey to its
 *    circular getBgRect() outline so no overlapping dark squares appear around digits 0-9.
 */
public final class MagicOsKeyguardLiveBlurHook implements IXposedHookLoadPackage {
    private static final String TAG = "[AnyDoll3D-MagicOSBlur] ";
    private static final String SYSTEMUI_PKG = "com.android.systemui";
    private static final String ANYDOLL_PKG = "com.anydoll.desk3d";
    private static final long ACTIVE_CACHE_MS = 1500L;

    private static final Map<Object, Boolean> sKeypadBlurTargets =
            Collections.synchronizedMap(new WeakHashMap<Object, Boolean>());
    private static final Map<View, Boolean> sClippedKeypadViews =
            Collections.synchronizedMap(new WeakHashMap<View, Boolean>());

    private static volatile Context sCachedContext;
    private static volatile long sLastCheckMs;
    private static volatile boolean sLastAnyDollActive;
    private static volatile boolean sLoggedDiagOnce;

    @Override
    public void handleLoadPackage(XC_LoadPackage.LoadPackageParam lpparam) {
        if (lpparam == null || !SYSTEMUI_PKG.equals(lpparam.packageName)) {
            return;
        }
        ClassLoader cl = lpparam.classLoader;
        int hooked = 0;

        /* 1) KeyguardWallpaper: recognize AnyDoll3D as dynamic lockscreen wallpaper with transparent backdrop */
        Class<?> kgWallpaperCls = XposedHelpers.findClassIfExists(
                "com.hihonor.keyguard.wallpaper.KeyguardWallpaper", cl);
        if (kgWallpaperCls != null) {
            hooked += hookReturnTrueWhenActive(kgWallpaperCls, "isDynamicLockscreenWallpaper");
            hooked += hookReturnTrueWhenActive(kgWallpaperCls, "needTransparentBackground");
        }

        /* 2) BokehDrawable: stop stale static blur bitmap from drawing over live 3D wallpaper on PIN bouncer */
        Class<?> bokehCls = XposedHelpers.findClassIfExists(
                "com.hihonor.keyguard.view.effect.bokeh.BokehDrawable", cl);
        if (bokehCls != null) {
            hooked += hookReturnTrueWhenActive(bokehCls, "isDynamicLockscreenWallpaper");
            hooked += hookSkipWhenActive(bokehCls, "draw");
        }

        /* 3) ButtonViewModel: prevent rectangular blur attachment on PIN keypad views only */
        Class<?> btnVmCls = XposedHelpers.findClassIfExists(
                "com.android.magic.blur.ButtonViewModel", cl);
        if (btnVmCls != null) {
            hooked += hookButtonViewModel(btnVmCls, "turnOnViewBlur");
            hooked += hookButtonViewModel(btnVmCls, "register");
        }

        /* 4) NumPadKey: suppress inner shadow & rectangular HnBlurSwitch, clip to circular getBgRect() */
        Class<?> numPadKeyCls = XposedHelpers.findClassIfExists(
                "com.hihonor.keyguard.NumPadKey", cl);
        if (numPadKeyCls != null) {
            hooked += hookNumPadKey(numPadKeyCls);
        }

        /* 5) HnBlurSwitch & DynamicBlurAdapter: suppress blur ONLY for tracked NumPadKey instances */
        Class<?> blurSwitchCls = XposedHelpers.findClassIfExists(
                "com.hihonor.uikit.hnblurswitch.widget.HnBlurSwitch", cl);
        if (blurSwitchCls != null) {
            hooked += hookBlurHelperClass(blurSwitchCls);
        }
        Class<?> dynamicBlurCls = XposedHelpers.findClassIfExists(
                "com.hihonor.uikit.hnblurswitch.widget.DynamicBlurAdapter", cl);
        if (dynamicBlurCls != null) {
            hooked += hookBlurHelperClass(dynamicBlurCls);
        }

        String loadedMsg = TAG + "Loaded in SystemUI (v3.9.67 keypad circular clip + blur suppress), hooks: " + hooked;
        XposedBridge.log(loadedMsg);
        Log.i("AnyDollBlurHook", loadedMsg);
    }

    private static int hookButtonViewModel(Class<?> btnVmCls, String methodName) {
        try {
            XposedBridge.hookAllMethods(btnVmCls, methodName, new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    if (param.args == null || param.args.length == 0) {
                        return;
                    }
                    Object firstArg = param.args[0];
                    if (!(firstArg instanceof View)) {
                        return;
                    }
                    View v = (View) firstArg;
                    if (isKeypadButtonView(v) && isAnyDollActive(v.getContext())) {
                        param.setResult(null);
                    }
                }
            });
            return 1;
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed hooking " + btnVmCls.getName() + "." + methodName + ": " + t);
            return 0;
        }
    }

    private static int hookNumPadKey(Class<?> numPadKeyCls) {
        int count = 0;

        try {
            XposedBridge.hookAllMethods(numPadKeyCls, "configInnerShadows", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    Context ctx = (param.thisObject instanceof View)
                            ? ((View) param.thisObject).getContext()
                            : extractContext(param.thisObject);
                    if (isAnyDollActive(ctx)) {
                        param.setResult(null);
                    }
                }
            });
            count++;
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed hooking NumPadKey.configInnerShadows: " + t);
        }

        try {
            XposedBridge.hookAllMethods(numPadKeyCls, "createBlurSwitch", new XC_MethodHook() {
                @Override
                protected void afterHookedMethod(MethodHookParam param) {
                    Object blurSwitch = param.getResult();
                    if (blurSwitch == null) {
                        return;
                    }
                    sKeypadBlurTargets.put(blurSwitch, Boolean.TRUE);
                    Context ctx = null;
                    if (param.thisObject instanceof View) {
                        ctx = ((View) param.thisObject).getContext();
                    } else if (param.args != null && param.args.length > 0 && param.args[0] instanceof Context) {
                        ctx = (Context) param.args[0];
                    }
                    if (isAnyDollActive(ctx)) {
                        tryDisableBlurObject(blurSwitch);
                    }
                }
            });
            count++;
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed hooking NumPadKey.createBlurSwitch: " + t);
        }

        XC_MethodHook cleanKeypadViewHook = new XC_MethodHook() {
            @Override
            protected void afterHookedMethod(MethodHookParam param) {
                if (!(param.thisObject instanceof View)) {
                    return;
                }
                View v = (View) param.thisObject;
                trackBlurFields(v);
                boolean active = isAnyDollActive(v.getContext());
                if (active) {
                    disableTrackedBlurFields(v);
                    tryDisableViewBlur(v);
                    ensureCircularClip(v);
                    logKeypadDiagnosticsOnce(v);
                } else if (Boolean.TRUE.equals(sClippedKeypadViews.get(v))) {
                    try {
                        v.setClipToOutline(false);
                    } catch (Throwable ignored) {
                    }
                }
            }
        };

        try {
            XposedBridge.hookAllMethods(numPadKeyCls, "onAttachedToWindow", cleanKeypadViewHook);
            count++;
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed hooking NumPadKey.onAttachedToWindow: " + t);
        }

        try {
            XposedBridge.hookAllMethods(numPadKeyCls, "setNumPadColor", cleanKeypadViewHook);
            count++;
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed hooking NumPadKey.setNumPadColor: " + t);
        }

        return count;
    }

    private static int hookBlurHelperClass(Class<?> cls) {
        int count = 0;
        try {
            Method[] methods = cls.getDeclaredMethods();
            for (Method m : methods) {
                int mods = m.getModifiers();
                if (Modifier.isAbstract(mods) || Modifier.isStatic(mods)) {
                    continue;
                }
                String lower = m.getName().toLowerCase(Locale.ROOT);
                Class<?> ret = m.getReturnType();
                Class<?>[] params = m.getParameterTypes();

                if ((ret == boolean.class || ret == Boolean.class)
                        && (lower.contains("blurenable") || lower.contains("supportblur")
                        || lower.contains("canblur") || lower.equals("isblur")
                        || lower.equals("isenable") || lower.equals("isenabled"))) {
                    XposedBridge.hookMethod(m, new XC_MethodHook() {
                        @Override
                        protected void afterHookedMethod(MethodHookParam param) {
                            if (isTrackedKeypadBlur(param.thisObject) && isAnyDollActive(extractContext(param.thisObject))) {
                                param.setResult(Boolean.FALSE);
                            }
                        }
                    });
                    count++;
                } else if (ret == void.class && params.length == 1
                        && (params[0] == boolean.class || params[0] == Boolean.class)
                        && (lower.contains("blurenable") || lower.contains("enableblur")
                        || lower.equals("setenable") || lower.equals("setenabled")
                        || lower.equals("setblur"))) {
                    XposedBridge.hookMethod(m, new XC_MethodHook() {
                        @Override
                        protected void beforeHookedMethod(MethodHookParam param) {
                            if (isTrackedKeypadBlur(param.thisObject) && isAnyDollActive(extractContext(param.thisObject))) {
                                param.args[0] = Boolean.FALSE;
                            }
                        }
                    });
                    count++;
                } else if (ret == void.class
                        && (lower.startsWith("drawblur") || lower.startsWith("turnon")
                        || lower.startsWith("applyblur") || lower.startsWith("addblur")
                        || lower.startsWith("startblur") || lower.startsWith("updateblur")
                        || lower.equals("enableblur"))) {
                    XposedBridge.hookMethod(m, new XC_MethodHook() {
                        @Override
                        protected void beforeHookedMethod(MethodHookParam param) {
                            if (isTrackedKeypadBlur(param.thisObject) && isAnyDollActive(extractContext(param.thisObject))) {
                                param.setResult(null);
                            }
                        }
                    });
                    count++;
                }
            }
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed scanning blur helper " + cls.getName() + ": " + t);
        }
        return count;
    }

    private static boolean isTrackedKeypadBlur(Object obj) {
        return obj != null && Boolean.TRUE.equals(sKeypadBlurTargets.get(obj));
    }

    private static void trackBlurFields(View v) {
        Class<?> c = v.getClass();
        while (c != null && c != View.class && c != Object.class) {
            try {
                for (Field f : c.getDeclaredFields()) {
                    String typeName = f.getType().getName();
                    if (typeName.contains("BlurSwitch") || typeName.contains("BlurAdapter")
                            || typeName.contains("BlurController")) {
                        f.setAccessible(true);
                        Object val = f.get(v);
                        if (val != null) {
                            sKeypadBlurTargets.put(val, Boolean.TRUE);
                        }
                    }
                }
            } catch (Throwable ignored) {
            }
            c = c.getSuperclass();
        }
    }

    private static void disableTrackedBlurFields(View v) {
        Class<?> c = v.getClass();
        while (c != null && c != View.class && c != Object.class) {
            try {
                for (Field f : c.getDeclaredFields()) {
                    String typeName = f.getType().getName();
                    if (typeName.contains("BlurSwitch") || typeName.contains("BlurAdapter")) {
                        f.setAccessible(true);
                        Object val = f.get(v);
                        if (val != null) {
                            sKeypadBlurTargets.put(val, Boolean.TRUE);
                            tryDisableBlurObject(val);
                        }
                    }
                }
            } catch (Throwable ignored) {
            }
            c = c.getSuperclass();
        }
    }

    private static void tryDisableBlurObject(Object blurObj) {
        if (blurObj == null) {
            return;
        }
        try {
            for (Method m : blurObj.getClass().getMethods()) {
                if (Modifier.isStatic(m.getModifiers())) {
                    continue;
                }
                String lower = m.getName().toLowerCase(Locale.ROOT);
                Class<?>[] params = m.getParameterTypes();
                if (params.length == 1 && params[0] == boolean.class
                        && (lower.contains("blurenable") || lower.contains("enableblur")
                        || lower.equals("setenable") || lower.equals("setenabled")
                        || lower.equals("setblur"))) {
                    try {
                        m.invoke(blurObj, Boolean.FALSE);
                    } catch (Throwable ignored) {
                    }
                } else if (params.length == 0
                        && (lower.equals("disableblur") || lower.equals("clearblur")
                        || lower.equals("turnoffblur") || lower.equals("closeblur"))) {
                    try {
                        m.invoke(blurObj);
                    } catch (Throwable ignored) {
                    }
                }
            }
        } catch (Throwable ignored) {
        }
    }

    private static void tryDisableViewBlur(View v) {
        try {
            for (Method m : v.getClass().getMethods()) {
                if (Modifier.isStatic(m.getModifiers())) {
                    continue;
                }
                String lower = m.getName().toLowerCase(Locale.ROOT);
                Class<?>[] params = m.getParameterTypes();
                if (params.length == 1 && params[0] == boolean.class
                        && (lower.equals("setblurenabled") || lower.equals("setblurenable")
                        || lower.equals("sethwblurenabled") || lower.equals("sethnblurenabled")
                        || lower.equals("setbackdropblurenabled") || lower.equals("setviewblurenabled"))) {
                    try {
                        m.invoke(v, Boolean.FALSE);
                    } catch (Throwable ignored) {
                    }
                }
            }
        } catch (Throwable ignored) {
        }
    }

    private static void ensureCircularClip(View v) {
        if (!Boolean.TRUE.equals(sClippedKeypadViews.get(v))) {
            sClippedKeypadViews.put(v, Boolean.TRUE);
            try {
                v.setOutlineProvider(new ViewOutlineProvider() {
                    @Override
                    public void getOutline(View view, Outline outline) {
                        int w = view.getWidth();
                        int h = view.getHeight();
                        if (w <= 0 || h <= 0) {
                            return;
                        }
                        if (!isAnyDollActive(view.getContext())) {
                            outline.setRect(0, 0, w, h);
                            return;
                        }
                        Rect r = queryBgRect(view);
                        if (r != null && r.width() > 0 && r.height() > 0) {
                            int pad = 3;
                            int l = Math.max(0, r.left - pad);
                            int t = Math.max(0, r.top - pad);
                            int ri = Math.min(w, r.right + pad);
                            int b = Math.min(h, r.bottom + pad);
                            outline.setOval(l, t, ri, b);
                            return;
                        }
                        int bgSize = 0;
                        try {
                            bgSize = XposedHelpers.getIntField(view, "mBackgroundSize");
                        } catch (Throwable ignored) {
                        }
                        int d = (bgSize > 0 && bgSize <= Math.min(w, h)) ? bgSize : Math.min(w, h);
                        int l = (w - d) / 2;
                        int t = (h - d) / 2;
                        outline.setOval(l, t, l + d, t + d);
                    }
                });
            } catch (Throwable ignored) {
            }
        }
        try {
            v.setClipToOutline(true);
            v.invalidateOutline();
        } catch (Throwable ignored) {
        }
    }

    private static Rect queryBgRect(View view) {
        try {
            Method m = view.getClass().getMethod("getBgRect");
            Object res = m.invoke(view);
            if (res instanceof Rect) {
                return (Rect) res;
            }
        } catch (Throwable ignored) {
        }
        try {
            Object f = XposedHelpers.getObjectField(view, "mCurrentRect");
            if (f instanceof Rect) {
                return (Rect) f;
            }
        } catch (Throwable ignored) {
        }
        return null;
    }

    private static boolean isKeypadButtonView(View v) {
        if (v == null) {
            return false;
        }
        String name = v.getClass().getName();
        if (name.contains("NumPadKey") || name.contains("HnNumberButton")) {
            return true;
        }
        ViewParent p = v.getParent();
        int depth = 0;
        while (p != null && depth < 6) {
            String pn = p.getClass().getName();
            if (pn.contains("NumPadKey") || pn.contains("HnNumberButton")
                    || pn.contains("KeyguardPINView") || pn.contains("KeyguardPinBasedInputView")) {
                return true;
            }
            p = p.getParent();
            depth++;
        }
        return false;
    }

    private static void logKeypadDiagnosticsOnce(View v) {
        if (sLoggedDiagOnce) {
            return;
        }
        sLoggedDiagOnce = true;
        try {
            Rect r = queryBgRect(v);
            Object bg = v.getBackground();
            XposedBridge.log(TAG + "NumPadKey diag: size=" + v.getWidth() + "x" + v.getHeight()
                    + ", bgRect=" + r
                    + ", bg=" + (bg != null ? bg.getClass().getName() : "null")
                    + ", trackedBlurCount=" + sKeypadBlurTargets.size());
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
