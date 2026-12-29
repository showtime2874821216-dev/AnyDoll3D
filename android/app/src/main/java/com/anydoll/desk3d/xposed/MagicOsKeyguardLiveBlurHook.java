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
import java.util.HashSet;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.WeakHashMap;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.XC_MethodHook;
import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.XposedHelpers;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

/**
 * LSPosed hook for Honor MagicOS SystemUI (com.android.systemui).
 * Uses ONLY XposedBridge.hookAllMethods (compatible with LSPosed runtime signatures;
 * avoids XposedBridge.hookMethod Unhook return-type mismatch).
 * 1) Keeps keyguard & PIN bouncer backdrop transparent for live 3D DollWallpaperService.
 * 2) Suppresses dark overlapping rectangular blur/transparency boxes on NumPadKey
 *    (HnNumberButton.onBlur, HnBlurSwitch, DynamicBlurAdapter, mTransEngineAdapter,
 *    ButtonViewModel) and clips each NumPadKey to its circular getBgRect() outline.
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
    private static final Set<String> sHookedHelperClasses =
            Collections.synchronizedSet(new HashSet<String>());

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

        /* 1) KeyguardWallpaper: live dynamic wallpaper with transparent backdrop */
        Class<?> kgWallpaperCls = XposedHelpers.findClassIfExists(
                "com.hihonor.keyguard.wallpaper.KeyguardWallpaper", cl);
        if (kgWallpaperCls != null) {
            hooked += hookReturnTrueWhenActive(kgWallpaperCls, "isDynamicLockscreenWallpaper");
            hooked += hookReturnTrueWhenActive(kgWallpaperCls, "needTransparentBackground");
        }

        /* 2) BokehDrawable: stop stale static blur bitmap from drawing over live 3D wallpaper */
        Class<?> bokehCls = XposedHelpers.findClassIfExists(
                "com.hihonor.keyguard.view.effect.bokeh.BokehDrawable", cl);
        if (bokehCls != null) {
            hooked += hookReturnTrueWhenActive(bokehCls, "isDynamicLockscreenWallpaper");
            hooked += hookSkipWhenActive(bokehCls, "draw");
        }

        /* 3) ButtonViewModel: skip rectangular blur binding on PIN keypad views only */
        Class<?> btnVmCls = XposedHelpers.findClassIfExists(
                "com.android.magic.blur.ButtonViewModel", cl);
        if (btnVmCls != null) {
            hooked += hookButtonViewModel(btnVmCls, "turnOnViewBlur");
            hooked += hookButtonViewModel(btnVmCls, "register");
        }

        /* 4) HnNumberButton: intercept onBlur for NumPadKey instances */
        Class<?> hnNumberBtnCls = XposedHelpers.findClassIfExists(
                "com.hihonor.uikit.hnnumberbutton.HnNumberButton", cl);
        if (hnNumberBtnCls != null) {
            hooked += hookHnNumberButton(hnNumberBtnCls);
        }

        /* 5) NumPadKey: suppress inner shadow, track blur/trans adapters, apply circular clip */
        Class<?> numPadKeyCls = XposedHelpers.findClassIfExists(
                "com.hihonor.keyguard.NumPadKey", cl);
        if (numPadKeyCls != null) {
            hooked += hookNumPadKey(numPadKeyCls);
        }

        /* 6) HnBlurSwitch & DynamicBlurAdapter: hook via hookAllMethods (LSPosed-safe) */
        Class<?> blurSwitchCls = XposedHelpers.findClassIfExists(
                "com.hihonor.uikit.hnblurswitch.widget.HnBlurSwitch", cl);
        if (blurSwitchCls != null) {
            hooked += hookBlurHelperClassSafe(blurSwitchCls);
        }
        Class<?> dynamicBlurCls = XposedHelpers.findClassIfExists(
                "com.hihonor.uikit.hnblurswitch.widget.DynamicBlurAdapter", cl);
        if (dynamicBlurCls != null) {
            hooked += hookBlurHelperClassSafe(dynamicBlurCls);
        }

        String loadedMsg = TAG + "Loaded in SystemUI (v3.9.68 hookAllMethods + HnNumberButton.onBlur + TransEngine), hooks: " + hooked;
        XposedBridge.log(loadedMsg);
        Log.i("AnyDollBlurHook", loadedMsg);
    }

    private static int hookHnNumberButton(Class<?> hnNumberBtnCls) {
        int count = 0;
        try {
            XposedBridge.hookAllMethods(hnNumberBtnCls, "onBlur", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    if (!(param.thisObject instanceof View)) {
                        return;
                    }
                    View v = (View) param.thisObject;
                    if (!isKeypadButtonView(v)) {
                        return;
                    }
                    trackAndHookBlurFields(v);
                    if (isAnyDollActive(v.getContext())) {
                        suppressMethodByReturnType(param);
                    }
                }
            });
            count++;
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed hooking HnNumberButton.onBlur: " + t);
        }
        return count;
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
                    hookBlurHelperClassSafe(blurSwitch.getClass());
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
                final View v = (View) param.thisObject;
                trackAndHookBlurFields(v);
                boolean active = isAnyDollActive(v.getContext());
                if (active) {
                    disableTrackedBlurFields(v);
                    tryDisableViewBlurAndShadows(v);
                    suppressSeparateBlurView(v, true);
                    ensureCircularClip(v);
                    scheduleDiagnosticsOnce(v);
                } else if (Boolean.TRUE.equals(sClippedKeypadViews.get(v))) {
                    try {
                        v.setClipToOutline(false);
                        suppressSeparateBlurView(v, false);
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

    /**
     * Dynamically hooks blur/transparency helper classes using XposedBridge.hookAllMethods
     * (never XposedBridge.hookMethod) so LSPosed runtime never throws NoSuchMethodError.
     */
    private static int hookBlurHelperClassSafe(Class<?> cls) {
        if (cls == null || cls == Object.class) {
            return 0;
        }
        String clsName = cls.getName();
        if (clsName.startsWith("java.") || clsName.startsWith("android.")) {
            return 0;
        }
        if (!sHookedHelperClasses.add(clsName)) {
            return 0;
        }

        int count = 0;
        Set<String> targetMethodNames = new HashSet<String>();
        try {
            for (Method m : cls.getDeclaredMethods()) {
                int mods = m.getModifiers();
                if (Modifier.isAbstract(mods) || Modifier.isStatic(mods)) {
                    continue;
                }
                String name = m.getName();
                String lower = name.toLowerCase(Locale.ROOT);
                if (isDisableOrCleanupName(lower)) {
                    continue;
                }
                if (isBlurOrTransActionName(lower)) {
                    targetMethodNames.add(name);
                }
            }

            for (String methodName : targetMethodNames) {
                try {
                    XposedBridge.hookAllMethods(cls, methodName, new XC_MethodHook() {
                        @Override
                        protected void beforeHookedMethod(MethodHookParam param) {
                            if (!isTrackedKeypadBlur(param.thisObject)) {
                                return;
                            }
                            if (!isAnyDollActive(extractContext(param.thisObject))) {
                                return;
                            }
                            if (!(param.method instanceof Method)) {
                                return;
                            }
                            Method m = (Method) param.method;
                            String lower = m.getName().toLowerCase(Locale.ROOT);
                            Class<?> ret = m.getReturnType();
                            Class<?>[] pTypes = m.getParameterTypes();

                            if (ret == void.class && pTypes.length == 1
                                    && (pTypes[0] == boolean.class || pTypes[0] == Boolean.class)
                                    && (lower.contains("enable") || lower.contains("open")
                                    || lower.contains("show") || lower.contains("blur")
                                    || lower.contains("trans"))) {
                                param.args[0] = Boolean.FALSE;
                                return;
                            }
                            if (ret == boolean.class || ret == Boolean.class) {
                                param.setResult(Boolean.FALSE);
                                return;
                            }
                            if (ret == void.class) {
                                param.setResult(null);
                            }
                        }
                    });
                    count++;
                } catch (Throwable t) {
                    XposedBridge.log(TAG + "Failed hookAllMethods " + clsName + "." + methodName + ": " + t);
                }
            }
        } catch (Throwable t) {
            XposedBridge.log(TAG + "Failed scanning helper " + clsName + ": " + t);
        }

        Class<?> sup = cls.getSuperclass();
        if (sup != null && sup != Object.class
                && !sup.getName().startsWith("java.")
                && !sup.getName().startsWith("android.")) {
            count += hookBlurHelperClassSafe(sup);
        }
        return count;
    }

    private static boolean isDisableOrCleanupName(String lower) {
        return lower.contains("disable") || lower.contains("clear")
                || lower.contains("close") || lower.contains("remove")
                || lower.contains("detach") || lower.contains("destroy")
                || lower.contains("release") || lower.contains("reset")
                || lower.contains("unregister") || lower.contains("turnoff")
                || lower.contains("cancel") || lower.contains("stop");
    }

    private static boolean isBlurOrTransActionName(String lower) {
        return lower.contains("blur") || lower.contains("trans")
                || lower.contains("shadow") || lower.contains("draw")
                || lower.contains("render") || lower.contains("apply")
                || lower.contains("turnon") || lower.contains("enable")
                || lower.contains("open") || lower.contains("show")
                || lower.contains("update") || lower.contains("start");
    }

    private static void suppressMethodByReturnType(XC_MethodHook.MethodHookParam param) {
        if (!(param.method instanceof Method)) {
            param.setResult(null);
            return;
        }
        Class<?> ret = ((Method) param.method).getReturnType();
        if (ret == void.class) {
            param.setResult(null);
        } else if (ret == boolean.class || ret == Boolean.class) {
            param.setResult(Boolean.FALSE);
        }
    }

    private static boolean isTrackedKeypadBlur(Object obj) {
        return obj != null && Boolean.TRUE.equals(sKeypadBlurTargets.get(obj));
    }

    private static void trackAndHookBlurFields(View v) {
        Class<?> c = v.getClass();
        while (c != null && c != View.class && c != Object.class) {
            try {
                for (Field f : c.getDeclaredFields()) {
                    String typeName = f.getType().getName();
                    String fieldName = f.getName();
                    if (typeName.contains("BlurSwitch") || typeName.contains("BlurAdapter")
                            || typeName.contains("BlurController") || typeName.contains("Trans")
                            || fieldName.contains("Blur") || fieldName.contains("TransEngine")) {
                        if (f.getType().isPrimitive() || typeName.startsWith("java.") || typeName.startsWith("android.")) {
                            continue;
                        }
                        f.setAccessible(true);
                        Object val = f.get(v);
                        if (val != null) {
                            sKeypadBlurTargets.put(val, Boolean.TRUE);
                            hookBlurHelperClassSafe(val.getClass());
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
                    String fieldName = f.getName();
                    if (f.getType().isPrimitive() || typeName.startsWith("java.") || typeName.startsWith("android.")) {
                        continue;
                    }
                    if (typeName.contains("BlurSwitch") || typeName.contains("BlurAdapter")
                            || typeName.contains("Trans") || fieldName.contains("Blur")
                            || fieldName.contains("TransEngine")) {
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
                        || lower.contains("transenable") || lower.equals("setenable")
                        || lower.equals("setenabled") || lower.equals("setblur")
                        || lower.equals("setopen"))) {
                    try {
                        m.invoke(blurObj, Boolean.FALSE);
                    } catch (Throwable ignored) {
                    }
                } else if (params.length == 0
                        && (lower.equals("disableblur") || lower.equals("clearblur")
                        || lower.equals("turnoffblur") || lower.equals("closeblur")
                        || lower.equals("clear") || lower.equals("disable"))) {
                    try {
                        m.invoke(blurObj);
                    } catch (Throwable ignored) {
                    }
                }
            }
        } catch (Throwable ignored) {
        }
    }

    private static void tryDisableViewBlurAndShadows(View v) {
        try {
            v.setElevation(0f);
            v.setTranslationZ(0f);
        } catch (Throwable ignored) {
        }
        try {
            Method setRenderEffect = View.class.getMethod("setRenderEffect",
                    Class.forName("android.graphics.RenderEffect"));
            setRenderEffect.invoke(v, new Object[]{null});
        } catch (Throwable ignored) {
        }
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
                        || lower.equals("setbackdropblurenabled") || lower.equals("setviewblurenabled")
                        || lower.equals("settransparentenabled") || lower.equals("settransparencyenabled"))) {
                    try {
                        m.invoke(v, Boolean.FALSE);
                    } catch (Throwable ignored) {
                    }
                }
            }
        } catch (Throwable ignored) {
        }
    }

    private static void suppressSeparateBlurView(View v, boolean suppress) {
        try {
            Method m = v.getClass().getMethod("getBlurView");
            Object res = m.invoke(v);
            if (res instanceof View && res != v) {
                View bv = (View) res;
                bv.setAlpha(suppress ? 0f : 1f);
                bv.setVisibility(suppress ? View.INVISIBLE : View.VISIBLE);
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

    private static void scheduleDiagnosticsOnce(final View v) {
        if (sLoggedDiagOnce) {
            return;
        }
        sLoggedDiagOnce = true;
        try {
            v.post(new Runnable() {
                @Override
                public void run() {
                    try {
                        Rect r = queryBgRect(v);
                        Object bg = v.getBackground();
                        Object trans = null;
                        try {
                            trans = XposedHelpers.getObjectField(v, "mTransEngineAdapter");
                        } catch (Throwable ignored) {
                        }
                        Object bv = null;
                        try {
                            bv = v.getClass().getMethod("getBlurView").invoke(v);
                        } catch (Throwable ignored) {
                        }
                        XposedBridge.log(TAG + "NumPadKey post-layout diag: size=" + v.getWidth() + "x" + v.getHeight()
                                + ", bgRect=" + r
                                + ", bg=" + (bg != null ? bg.getClass().getName() : "null")
                                + ", blurViewSame=" + (bv == v)
                                + ", blurView=" + (bv != null ? bv.getClass().getName() : "null")
                                + ", transAdapter=" + (trans != null ? trans.getClass().getName() : "null")
                                + ", hookedHelpers=" + sHookedHelperClasses.size()
                                + ", trackedTargets=" + sKeypadBlurTargets.size());
                    } catch (Throwable ignored) {
                    }
                }
            });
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
