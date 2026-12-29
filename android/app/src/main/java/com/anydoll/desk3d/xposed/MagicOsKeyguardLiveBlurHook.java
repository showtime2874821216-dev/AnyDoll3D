package com.anydoll.desk3d.xposed;

import android.app.Application;
import android.app.KeyguardManager;
import android.app.WallpaperInfo;
import android.app.WallpaperManager;
import android.content.Context;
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
import java.util.concurrent.atomic.AtomicBoolean;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.XC_MethodHook;
import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.XposedHelpers;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

/**
 * LSPosed hook for Honor MagicOS 11 SystemUI (com.android.systemui).
 * Uses ONLY XposedBridge.hookAllMethods (100% compatible with LSPosed API 82)
 * and resolves actual declaring classes along inheritance hierarchies so hook
 * counts are exact and inherited methods are never silently missed.
 *
 * Targets (v3.9.72):
 * 1) KeyguardWallpaper + BokehDrawable:
 *    - Recognize AnyDoll3D as dynamic lockscreen wallpaper & transparent bg.
 *    - Cut off frozen static wallpaper blur bitmap at the source
 *      (getCurrentBlurBitmapForBg / getBlurForTextBitmap -> null) when AnyDoll3D
 *      is active so lockscreen media card Liquid Glass renders clear over live 3D.
 * 2) HnViewBlurControllerImpl.blurWallpaperBitmap:
 *    - Skip pushing stale static wallpaper blur bitmaps when AnyDoll3D is active.
 * 3) BlurParametersConfig.initBulrParams + NotificationBackgroundViewModel.turnOnViewBlur:
 *    - Track lockscreen (isKeyguard=true) blur configs; intercept turnOnViewBlur
 *      on lockscreen cards when AnyDoll3D is active.
 * 4) DynamicBlurAdapter + HnBlurSwitch (PIN Keypad 10 overlapping dark squares):
 *    - Intercept setViewBlurEnable(true) -> false, setBlurMaskColorAlpha -> 0f,
 *      and setCustomizeBlurMaskColor -> 0 ONLY on NumPadKey / HnNumberButton views
 *      when AnyDoll3D is active, letting Honor's own DISABLE_HNBLURPARAMETERSEX
 *      path cleanly strip the expanded rectangular hardware blur box while keeping
 *      the crisp circular button rings and digits intact.
 * 5) HnBlurView + MediaWindowBlurView (secondary fallback paths).
 */
public final class MagicOsKeyguardLiveBlurHook implements IXposedHookLoadPackage {
    private static final String TAG = "[AnyDoll3D-MagicOSBlur] ";
    private static final String SYSTEMUI_PKG = "com.android.systemui";
    private static final String ANYDOLL_PKG = "com.anydoll.desk3d";

    private static final String KG_WALLPAPER_CLS = "com.hihonor.keyguard.wallpaper.KeyguardWallpaper";
    private static final String BOKEH_DRAWABLE_CLS = "com.hihonor.keyguard.view.effect.bokeh.BokehDrawable";
    private static final String BPC_CLS = "com.hihonor.systemui.magic.blur.BlurParametersConfig";
    private static final String NBVM_CLS = "com.android.magic.blur.NotificationBackgroundViewModel";
    private static final String VIEW_BLUR_CTRL_IMPL_CLS = "com.hihonor.systemui.magic.blur.HnViewBlurControllerImpl";
    private static final String DYNAMIC_BLUR_ADAPTER_CLS = "com.hihonor.uikit.hnblurswitch.widget.DynamicBlurAdapter";
    private static final String HN_BLUR_SWITCH_CLS = "com.hihonor.uikit.hnblurswitch.widget.HnBlurSwitch";
    private static final String HN_MATERIAL_MANAGER_CLS = "com.hihonor.uikit.hnmagicsystem.graphics.material.HnMaterialManager";
    private static final String HN_BLUR_VIEW_CLS = "com.hihonor.systemui.magic.blur.HnBlurView";
    private static final String MEDIA_BLUR_CLS = "com.android.magic.blur.MediaWindowBlurView";

    private static final long ACTIVE_CACHE_MS = 1500L;

    /* Translucent dark scrim preserving text legibility over live 3D character */
    private static final int MEDIA_SCRIM_ARGB = 0x4D121626;
    private static final float MEDIA_SCRIM_CORNER_PX = 48f;

    private static final Set<Object> sKeyguardBlurConfigs =
            Collections.synchronizedSet(Collections.newSetFromMap(new WeakHashMap<Object, Boolean>()));
    private static final Map<View, Drawable> sSavedBackgrounds =
            Collections.synchronizedMap(new WeakHashMap<View, Drawable>());
    private static final Map<View, Boolean> sScrimAppliedViews =
            Collections.synchronizedMap(new WeakHashMap<View, Boolean>());
    private static final Map<View, Drawable> sSavedMediaViewBgs =
            Collections.synchronizedMap(new WeakHashMap<View, Drawable>());

    private static final AtomicBoolean sKgWallpaperHooked = new AtomicBoolean(false);
    private static final AtomicBoolean sBokehHooked = new AtomicBoolean(false);
    private static final AtomicBoolean sBpcHooked = new AtomicBoolean(false);
    private static final AtomicBoolean sNbvmHooked = new AtomicBoolean(false);
    private static final AtomicBoolean sViewBlurCtrlHooked = new AtomicBoolean(false);
    private static final AtomicBoolean sPinBlurHooked = new AtomicBoolean(false);
    private static final AtomicBoolean sPinMaterialHooked = new AtomicBoolean(false);

    private static volatile Context sCachedContext;
    private static volatile long sLastCheckMs;
    private static volatile boolean sLastAnyDollActive;
    private static volatile Class<?> sHnBlurClassRef;
    private static volatile Class<?> sMediaBlurClassRef;

    private static volatile int sKgBitmapNullLogs;
    private static volatile int sCtrlSkipLogs;
    private static volatile int sBpcDiagLogs;
    private static volatile int sNbvmDiagLogs;
    private static volatile int sPinBlurDiagLogs;
    private static volatile int sPinMatDiagLogs;
    private static volatile int sHnBlurDiagLogs;
    private static volatile boolean sLoggedMediaDiagOnce;

    @Override
    public void handleLoadPackage(XC_LoadPackage.LoadPackageParam lpparam) {
        if (lpparam == null || !SYSTEMUI_PKG.equals(lpparam.packageName)) {
            return;
        }
        ClassLoader cl = lpparam.classLoader;
        int hooked = 0;

        hooked += installKeyguardWallpaperHooks(cl);
        hooked += installBokehHooks(cl);
        hooked += installViewBlurControllerHooks(cl);
        hooked += installBlurParamsConfigHooks(cl);
        hooked += installNotificationBgVmHooks(cl);
        hooked += installPinKeypadBlurHooks(cl);
        hooked += installPinMaterialHooks(cl);

        Class<?> hnBlurCls = loadClassSafe(cl, HN_BLUR_VIEW_CLS);
        sHnBlurClassRef = hnBlurCls;
        if (hnBlurCls != null) {
            hooked += hookHnBlurView(hnBlurCls);
        }

        Class<?> mediaBlurCls = loadClassSafe(cl, MEDIA_BLUR_CLS);
        sMediaBlurClassRef = mediaBlurCls;
        if (mediaBlurCls != null) {
            hooked += hookMediaWindowBlurView(mediaBlurCls);
        }

        String loadedMsg = TAG + "Loaded in SystemUI (v3.9.74 media live glass + PIN HnMaterialManager suppression), exactHooks: " + hooked;
        XposedBridge.log(loadedMsg);
        Log.i("AnyDollBlurHook", loadedMsg);
    }

    private static int installKeyguardWallpaperHooks(ClassLoader cl) {
        Class<?> kgWallpaperCls = loadClassSafe(cl, KG_WALLPAPER_CLS);
        if (kgWallpaperCls == null || !sKgWallpaperHooked.compareAndSet(false, true)) {
            return 0;
        }
        int count = 0;
        count += hookReturnTrueAlongHierarchy(kgWallpaperCls, "isDynamicLockscreenWallpaper");
        count += hookReturnTrueAlongHierarchy(kgWallpaperCls, "needTransparentBackground");
        count += hookMethodAlongHierarchy(kgWallpaperCls, "getCurrentBlurBitmapForBg", new XC_MethodHook() {
            @Override
            protected void afterHookedMethod(MethodHookParam param) {
                try {
                    boolean active = isAnyDollActive(extractContext(param.thisObject));
                    if (active) {
                        Object prev = param.getResult();
                        param.setResult(null);
                        if (sKgBitmapNullLogs < 2) {
                            sKgBitmapNullLogs++;
                            XposedBridge.log(TAG + "KeyguardWallpaper.getCurrentBlurBitmapForBg -> null (was "
                                    + (prev != null ? prev.getClass().getSimpleName() : "null") + ")");
                        }
                    }
                } catch (Throwable ignored) {
                }
            }
        });
        return count;
    }

    private static int installBokehHooks(ClassLoader cl) {
        Class<?> bokehCls = loadClassSafe(cl, BOKEH_DRAWABLE_CLS);
        if (bokehCls == null || !sBokehHooked.compareAndSet(false, true)) {
            return 0;
        }
        int count = 0;
        count += hookReturnTrueAlongHierarchy(bokehCls, "isDynamicLockscreenWallpaper");
        count += hookSkipAlongHierarchy(bokehCls, "draw");
        count += hookMethodAlongHierarchy(bokehCls, "getBlurForTextBitmap", new XC_MethodHook() {
            @Override
            protected void afterHookedMethod(MethodHookParam param) {
                try {
                    if (isAnyDollActive(extractContext(param.thisObject))) {
                        param.setResult(null);
                    }
                } catch (Throwable ignored) {
                }
            }
        });
        return count;
    }

    private static int installViewBlurControllerHooks(ClassLoader cl) {
        Class<?> ctrlCls = loadClassSafe(cl, VIEW_BLUR_CTRL_IMPL_CLS);
        if (ctrlCls == null || !sViewBlurCtrlHooked.compareAndSet(false, true)) {
            return 0;
        }
        return hookMethodAlongHierarchy(ctrlCls, "blurWallpaperBitmap", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                try {
                    Context ctx = null;
                    if (param.args != null && param.args.length > 0 && param.args[0] instanceof Context) {
                        ctx = (Context) param.args[0];
                        updateCachedContext(ctx);
                    }
                    if (isAnyDollActive(ctx != null ? ctx : extractContext(param.thisObject))) {
                        if (sCtrlSkipLogs < 2) {
                            sCtrlSkipLogs++;
                            XposedBridge.log(TAG + "HnViewBlurControllerImpl.blurWallpaperBitmap skipped (AnyDoll3D active)");
                        }
                        param.setResult(null);
                    }
                } catch (Throwable ignored) {
                }
            }
        });
    }

    private static int installBlurParamsConfigHooks(ClassLoader cl) {
        Class<?> bpcCls = loadClassSafe(cl, BPC_CLS);
        if (bpcCls == null || !sBpcHooked.compareAndSet(false, true)) {
            return 0;
        }
        return hookMethodAlongHierarchy(bpcCls, "initBulrParams", new XC_MethodHook() {
            @Override
            protected void afterHookedMethod(MethodHookParam param) {
                try {
                    Object cfg = param.thisObject;
                    if (cfg == null) {
                        return;
                    }
                    ClassLoader appCl = cfg.getClass().getClassLoader();
                    if (appCl != null) {
                        if (!sKgWallpaperHooked.get()) {
                            installKeyguardWallpaperHooks(appCl);
                        }
                        if (!sBokehHooked.get()) {
                            installBokehHooks(appCl);
                        }
                        if (!sViewBlurCtrlHooked.get()) {
                            installViewBlurControllerHooks(appCl);
                        }
                        if (!sNbvmHooked.get()) {
                            installNotificationBgVmHooks(appCl);
                        }
                        if (!sPinBlurHooked.get()) {
                            installPinKeypadBlurHooks(appCl);
                        }
                        if (!sPinMaterialHooked.get()) {
                            installPinMaterialHooks(appCl);
                        }
                    }

                    int caseType = (param.args != null && param.args.length >= 1 && param.args[0] instanceof Integer)
                            ? ((Integer) param.args[0]).intValue() : -1;
                    boolean isKeyguard = (param.args != null && param.args.length >= 3
                            && Boolean.TRUE.equals(param.args[2]));
                    if (isKeyguard) {
                        sKeyguardBlurConfigs.add(cfg);
                    }
                    if (sBpcDiagLogs < 4) {
                        sBpcDiagLogs++;
                        XposedBridge.log(TAG + "initBulrParams diag: case=" + caseType
                                + ", isKg=" + isKeyguard
                                + ", argsLen=" + (param.args != null ? param.args.length : 0));
                    }
                } catch (Throwable ignored) {
                }
            }
        });
    }

    private static int installNotificationBgVmHooks(ClassLoader cl) {
        Class<?> nbvmCls = loadClassSafe(cl, NBVM_CLS);
        if (nbvmCls == null || !sNbvmHooked.compareAndSet(false, true)) {
            return 0;
        }
        return hookMethodAlongHierarchy(nbvmCls, "turnOnViewBlur", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                try {
                    if (param.args == null || param.args.length == 0 || !(param.args[0] instanceof View)) {
                        return;
                    }
                    View v = (View) param.args[0];
                    Object cfg = (param.args.length >= 2) ? param.args[1] : null;
                    updateCachedContext(v.getContext());

                    boolean isKgConfig = (cfg != null && sKeyguardBlurConfigs.contains(cfg));
                    boolean active = isAnyDollActive(v.getContext());
                    boolean locked = isKeyguardLockedState(v);
                    boolean isControlCenter = isControlCenterHierarchy(v);

                    if (sNbvmDiagLogs < 5) {
                        sNbvmDiagLogs++;
                        ViewParent p = v.getParent();
                        XposedBridge.log(TAG + "turnOnViewBlur diag: view=" + v.getClass().getSimpleName()
                                + ", size=" + v.getWidth() + "x" + v.getHeight()
                                + ", isKgCfg=" + isKgConfig
                                + ", active=" + active
                                + ", locked=" + locked
                                + ", cc=" + isControlCenter
                                + ", parent=" + (p != null ? p.getClass().getSimpleName() : "null"));
                    }

                    if (active && !isControlCenter && (isKgConfig || locked)) {
                        applyTranslucentMediaScrim(v);
                        param.setResult(null);
                    } else if (Boolean.TRUE.equals(sScrimAppliedViews.get(v))) {
                        restoreOriginalBackground(v);
                    }
                } catch (Throwable ignored) {
                }
            }
        });
    }

    /**
     * Suppresses the 10 overlapping rectangular hardware blur boxes on MagicOS 11
     * PIN keypad buttons (NumPadKey / HnNumberButton) by forcing DynamicBlurAdapter
     * and HnBlurSwitch to disable blur (applying Honor's DISABLE_HNBLURPARAMETERSEX
     * path) and zeroing blur mask color/alpha ONLY for PIN keypad views when
     * AnyDoll3D is active.
     */
    private static int installPinKeypadBlurHooks(ClassLoader cl) {
        Class<?> adapterCls = loadClassSafe(cl, DYNAMIC_BLUR_ADAPTER_CLS);
        Class<?> switchCls = loadClassSafe(cl, HN_BLUR_SWITCH_CLS);
        if ((adapterCls == null && switchCls == null) || !sPinBlurHooked.compareAndSet(false, true)) {
            return 0;
        }
        int count = 0;

        if (adapterCls != null) {
            count += hookMethodAlongHierarchy(adapterCls, "setViewBlurEnable", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    try {
                        if (param.thisObject == null || param.args == null || param.args.length == 0) {
                            return;
                        }
                        Object targetView = getFieldSafe(param.thisObject, "mBlurView");
                        boolean isPin = isPinKeyView(targetView);
                        Context ctx = extractContext(targetView != null ? targetView : param.thisObject);
                        boolean active = isAnyDollActive(ctx);
                        if (isPin && sPinBlurDiagLogs < 4) {
                            sPinBlurDiagLogs++;
                            XposedBridge.log(TAG + "DynamicBlurAdapter.setViewBlurEnable(" + param.args[0]
                                    + ") on " + (targetView != null ? targetView.getClass().getSimpleName() : "null")
                                    + ", active=" + active);
                        }
                        if (isPin && active && Boolean.TRUE.equals(param.args[0])) {
                            param.args[0] = Boolean.FALSE;
                        }
                    } catch (Throwable ignored) {
                    }
                }
            });
        }

        if (switchCls != null) {
            count += hookMethodAlongHierarchy(switchCls, "setViewBlurEnable", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    try {
                        if (param.thisObject == null || param.args == null || param.args.length == 0) {
                            return;
                        }
                        Object targetView = getFieldSafe(param.thisObject, "mBlurView");
                        boolean isPin = isPinKeyView(targetView);
                        Context ctx = extractContext(targetView != null ? targetView : param.thisObject);
                        boolean active = isAnyDollActive(ctx);
                        if (isPin && sPinBlurDiagLogs < 4) {
                            sPinBlurDiagLogs++;
                            XposedBridge.log(TAG + "HnBlurSwitch.setViewBlurEnable(" + param.args[0]
                                    + ") on " + (targetView != null ? targetView.getClass().getSimpleName() : "null")
                                    + ", active=" + active);
                        }
                        if (isPin && active && Boolean.TRUE.equals(param.args[0])) {
                            param.args[0] = Boolean.FALSE;
                        }
                    } catch (Throwable ignored) {
                    }
                }
            });

            count += hookMethodAlongHierarchy(switchCls, "setBlurMaskColorAlpha", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    try {
                        if (param.thisObject == null || param.args == null || param.args.length == 0) {
                            return;
                        }
                        Object targetView = getFieldSafe(param.thisObject, "mBlurView");
                        if (isPinKeyView(targetView) && isAnyDollActive(extractContext(targetView))) {
                            param.args[0] = Float.valueOf(0f);
                        }
                    } catch (Throwable ignored) {
                    }
                }
            });

            count += hookMethodAlongHierarchy(switchCls, "setCustomizeBlurMaskColor", new XC_MethodHook() {
                @Override
                protected void beforeHookedMethod(MethodHookParam param) {
                    try {
                        if (param.thisObject == null || param.args == null || param.args.length == 0) {
                            return;
                        }
                        Object targetView = getFieldSafe(param.thisObject, "mBlurView");
                        if (isPinKeyView(targetView) && isAnyDollActive(extractContext(targetView))) {
                            param.args[0] = Integer.valueOf(0);
                        }
                    } catch (Throwable ignored) {
                    }
                }
            });
        }

        return count;
    }

    /**
     * Suppresses the 10 overlapping dark rectangular hardware blur/refraction boxes
     * on MagicOS 11 PIN keypad buttons (NumPadKey / HnNumberButton) by intercepting
     * HnMaterialManager.setHnMaterial / setHnMaterials ONLY for PIN keypad views
     * when AnyDoll3D is active. Non-PIN views (clock, weather, media card, Control Center)
     * and static wallpapers are completely untouched.
     */
    private static int installPinMaterialHooks(ClassLoader cl) {
        Class<?> matMgrCls = loadClassSafe(cl, HN_MATERIAL_MANAGER_CLS);
        if (matMgrCls == null || !sPinMaterialHooked.compareAndSet(false, true)) {
            return 0;
        }
        XC_MethodHook hook = new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                try {
                    if (param.args == null || param.args.length < 2 || !(param.args[0] instanceof View)) {
                        return;
                    }
                    View v = (View) param.args[0];
                    if (!isPinKeyView(v)) {
                        return;
                    }
                    updateCachedContext(v.getContext());
                    Object matArg = param.args[1];
                    boolean active = isAnyDollActive(v.getContext());
                    if (sPinMatDiagLogs < 6) {
                        sPinMatDiagLogs++;
                        String methodName = (param.method != null) ? param.method.getName() : "setHnMaterial";
                        XposedBridge.log(TAG + "HnMaterialManager." + methodName
                                + " on " + v.getClass().getSimpleName()
                                + ", mat=" + describeMaterialArg(matArg)
                                + ", active=" + active);
                    }
                    if (active && matArg != null) {
                        param.setResult(null);
                    }
                } catch (Throwable ignored) {
                }
            }
        };
        int count = 0;
        count += hookMethodAlongHierarchy(matMgrCls, "setHnMaterial", hook);
        count += hookMethodAlongHierarchy(matMgrCls, "setHnMaterials", hook);
        return count;
    }

    private static String describeMaterialArg(Object matArg) {
        if (matArg == null) {
            return "null";
        }
        if (matArg.getClass().isArray()) {
            int len = java.lang.reflect.Array.getLength(matArg);
            Object first = (len > 0) ? java.lang.reflect.Array.get(matArg, 0) : null;
            return matArg.getClass().getSimpleName() + "[len=" + len
                    + ",first=" + (first != null ? first.getClass().getSimpleName() : "null") + "]";
        }
        return matArg.getClass().getSimpleName();
    }

    private static boolean isPinKeyView(Object obj) {
        if (obj == null) {
            return false;
        }
        Class<?> c = obj.getClass();
        int depth = 0;
        while (c != null && c != Object.class && depth < 6) {
            String n = c.getName();
            if (n.contains("NumPadKey") || n.contains("HnNumberButton") || n.contains("NumPadButton")) {
                return true;
            }
            c = c.getSuperclass();
            depth++;
        }
        if (obj instanceof View) {
            ViewParent p = ((View) obj).getParent();
            int pDepth = 0;
            while (p != null && pDepth < 6) {
                String pn = p.getClass().getName();
                if (pn.contains("KeyguardPIN") || pn.contains("KeyguardPin") || pn.contains("NumPad")) {
                    return true;
                }
                p = p.getParent();
                pDepth++;
            }
        }
        return false;
    }

    private static Object getFieldSafe(Object obj, String fieldName) {
        if (obj == null) {
            return null;
        }
        try {
            return XposedHelpers.getObjectField(obj, fieldName);
        } catch (Throwable ignored) {
            return null;
        }
    }

    private static int hookHnBlurView(Class<?> hnBlurCls) {
        int count = 0;

        count += hookMethodAlongHierarchy(hnBlurCls, "onDraw", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                try {
                    if (!(param.thisObject instanceof View)) {
                        return;
                    }
                    View v = (View) param.thisObject;
                    if (!isHnBlurInstance(v)) {
                        return;
                    }
                    updateCachedContext(v.getContext());
                    boolean isMediaCard = isLockscreenMediaHnBlurView(v);
                    boolean active = isAnyDollActive(v.getContext());
                    boolean locked = isKeyguardLockedState(v);
                    logHnBlurDiag(v, "onDraw", isMediaCard, active, locked);

                    if (isMediaCard && active && locked) {
                        applyTranslucentMediaScrim(v);
                        param.setResult(null);
                    } else if (Boolean.TRUE.equals(sScrimAppliedViews.get(v))) {
                        restoreOriginalBackground(v);
                    }
                } catch (Throwable ignored) {
                }
            }
        });

        count += hookMethodAlongHierarchy(hnBlurCls, "onBlurredBitmapReady", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                try {
                    if (!(param.thisObject instanceof View)) {
                        return;
                    }
                    View v = (View) param.thisObject;
                    if (!isHnBlurInstance(v)) {
                        return;
                    }
                    updateCachedContext(v.getContext());
                    if (isLockscreenMediaHnBlurView(v) && isAnyDollActive(v.getContext()) && isKeyguardLockedState(v)) {
                        applyTranslucentMediaScrim(v);
                        v.invalidate();
                        param.setResult(null);
                    }
                } catch (Throwable ignored) {
                }
            }
        });

        count += hookMethodAlongHierarchy(hnBlurCls, "setBlurType", new XC_MethodHook() {
            @Override
            protected void afterHookedMethod(MethodHookParam param) {
                try {
                    if (!(param.thisObject instanceof View)) {
                        return;
                    }
                    View v = (View) param.thisObject;
                    if (!isHnBlurInstance(v)) {
                        return;
                    }
                    updateCachedContext(v.getContext());
                    boolean isMediaCard = isLockscreenMediaHnBlurView(v);
                    boolean active = isAnyDollActive(v.getContext());
                    boolean locked = isKeyguardLockedState(v);
                    logHnBlurDiag(v, "setBlurType", isMediaCard, active, locked);
                    if (isMediaCard && active && locked) {
                        applyTranslucentMediaScrim(v);
                        v.invalidate();
                    }
                } catch (Throwable ignored) {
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
                try {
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
                } catch (Throwable ignored) {
                }
            }
        });

        count += hookMethodAlongHierarchy(mediaBlurCls, "refresh", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                try {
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
                } catch (Throwable ignored) {
                }
            }
        });

        count += hookMethodAlongHierarchy(mediaBlurCls, "setVisibility", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                try {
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
                } catch (Throwable ignored) {
                }
            }
        });

        count += hookMethodAlongHierarchy(mediaBlurCls, "onDraw", new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                try {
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
                } catch (Throwable ignored) {
                }
            }
        });

        return count;
    }

    private static boolean isControlCenterHierarchy(View v) {
        ViewParent p = (v != null) ? v.getParent() : null;
        int depth = 0;
        while (p != null && depth < 10) {
            String pn = p.getClass().getName();
            if (pn.contains("ControlCenter") || pn.contains("QuickSettings") || pn.contains("ControllerCenter")) {
                return true;
            }
            p = p.getParent();
            depth++;
        }
        return false;
    }

    private static boolean isLockscreenMediaHnBlurView(View v) {
        if (v == null || isControlCenterHierarchy(v)) {
            return false;
        }
        try {
            Object helper = XposedHelpers.getObjectField(v, "mFloatingLightHelper");
            if (helper != null) {
                return true;
            }
        } catch (Throwable ignored) {
        }
        ViewParent p = v.getParent();
        int depth = 0;
        while (p != null && depth < 8) {
            String pn = p.getClass().getName();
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

    private static boolean isHnBlurInstance(View v) {
        Class<?> cls = sHnBlurClassRef;
        if (cls != null) {
            return cls.isInstance(v);
        }
        return HN_BLUR_VIEW_CLS.equals(v.getClass().getName());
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

    private static void logHnBlurDiag(View v, String source, boolean isMedia, boolean active, boolean locked) {
        if (sHnBlurDiagLogs >= 2) {
            return;
        }
        sHnBlurDiagLogs++;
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
            XposedBridge.log(TAG + "HnBlurView diag (" + source + "): cls=" + v.getClass().getSimpleName()
                    + ", size=" + v.getWidth() + "x" + v.getHeight()
                    + ", isMedia=" + isMedia
                    + ", active=" + active
                    + ", locked=" + locked
                    + ", hasFloatingLight=" + (helper != null)
                    + ", blurType=" + blurType
                    + ", hasMaterialPair=" + (materialPair != null)
                    + ", parent=" + (p != null ? p.getClass().getSimpleName() : "null"));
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

    private static Class<?> loadClassSafe(ClassLoader cl, String className) {
        if (cl != null) {
            try {
                return cl.loadClass(className);
            } catch (Throwable ignored) {
            }
        }
        try {
            return XposedHelpers.findClassIfExists(className, cl);
        } catch (Throwable ignored) {
            return null;
        }
    }

    private static int hookReturnTrueAlongHierarchy(Class<?> cls, final String methodName) {
        return hookMethodAlongHierarchy(cls, methodName, new XC_MethodHook() {
            @Override
            protected void afterHookedMethod(MethodHookParam param) {
                try {
                    if (isAnyDollActive(extractContext(param.thisObject))) {
                        param.setResult(Boolean.TRUE);
                    }
                } catch (Throwable ignored) {
                }
            }
        });
    }

    private static int hookSkipAlongHierarchy(Class<?> cls, final String methodName) {
        return hookMethodAlongHierarchy(cls, methodName, new XC_MethodHook() {
            @Override
            protected void beforeHookedMethod(MethodHookParam param) {
                try {
                    if (isAnyDollActive(extractContext(param.thisObject))) {
                        param.setResult(null);
                    }
                } catch (Throwable ignored) {
                }
            }
        });
    }

    /**
     * Walks the class hierarchy to find the class actually declaring methodName,
     * invokes XposedBridge.hookAllMethods on the first declaring class, and returns
     * the exact number of hooked methods (0 if not found).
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
