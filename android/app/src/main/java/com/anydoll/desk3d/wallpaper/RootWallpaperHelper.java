package com.anydoll.desk3d.wallpaper;

import android.content.ComponentName;
import android.os.IBinder;
import android.os.Looper;
import android.os.ParcelFileDescriptor;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.lang.reflect.Constructor;
import java.lang.reflect.Method;
import java.util.Arrays;

/**
 * Executed via `su -c "CLASSPATH=<apk> app_process64 /system/bin com.anydoll.desk3d.wallpaper.RootWallpaperHelper ..."`.
 * Runs as uid=0 (root), which holds SET_WALLPAPER_COMPONENT privilege in WallpaperManagerService,
 * allowing direct binding of DollWallpaperService to BOTH Home (FLAG_SYSTEM=1) and Lockscreen (FLAG_LOCK=2),
 * completely bypassing Honor MagicOS's crippled LiveWallpaperPreview picker.
 *
 * Android 17 / MagicOS 11 IWallpaperManager signature on Honor WIN RT (AAK-AN00):
 *   setWallpaperComponentChecked(WallpaperDescription, String callingPackage, int which, int userId)
 *   setWallpaperComponent(ComponentName)  // home-only on this OEM; never treat as FLAG_BOTH success
 */
public final class RootWallpaperHelper {
    private static final int FLAG_SYSTEM = 1;
    private static final int FLAG_LOCK   = 2;
    private static final int FLAG_BOTH   = FLAG_SYSTEM | FLAG_LOCK;

    public static void main(String[] args) {
        try {
            if (Looper.myLooper() == null) Looper.prepareMainLooper();
        } catch (Throwable ignored) {}

        if (args == null || args.length < 1) {
            System.out.println("ERR=missing_args");
            System.exit(2);
            return;
        }
        String mode = args[0];
        try {
            Object wm = getIWallpaperManager();
            if (wm == null) {
                System.out.println("ERR=no_wallpaper_service");
                System.exit(3);
                return;
            }
            if ("inspect".equals(mode)) {
                dumpMethods(wm);
                dumpLiveState(wm);
                System.exit(0);
                return;
            }
            if ("clear_lock".equals(mode)) {
                boolean ok = tryClearLock(wm);
                System.out.println("CLEAR_LOCK=" + ok);
                System.exit(ok ? 0 : 4);
                return;
            }
            if ("apply_both".equals(mode) && args.length >= 3) {
                ComponentName cn = new ComponentName(args[1], args[2]);
                boolean lockLiveCap = checkLockLiveEnabled(wm);
                System.out.println("LOCK_LIVE_CAP=" + lockLiveCap);
                dumpLiveState(wm);

                /* Bind FLAG_SYSTEM|FLAG_LOCK through the OEM's which-aware API first.
                 * Do not pre-clear FLAG_LOCK: on MagicOS that restores the static ImageWallpaper
                 * instead of sharing the home live engine (mSystemWasBoth stays false). */
                String appliedSig = trySetLiveWallpaper(wm, cn, FLAG_BOTH);
                if (appliedSig == null) {
                    String sysSig = trySetLiveWallpaper(wm, cn, FLAG_SYSTEM);
                    String lockSig = lockLiveCap ? trySetLiveWallpaper(wm, cn, FLAG_LOCK) : null;
                    if (sysSig != null || lockSig != null) {
                        appliedSig = "split(sys=" + sysSig + ",lock=" + lockSig + ")";
                    }
                }

                try { Thread.sleep(180); } catch (InterruptedException ignored) {}
                dumpLiveState(wm);

                if (!lockIsOurLive(wm, cn)) {
                    System.out.println("LOCK_NOT_LIVE_AFTER_BOTH=1");
                    String lockSig = trySetLiveWallpaper(wm, cn, FLAG_LOCK);
                    System.out.println("EXPLICIT_LOCK_BIND=" + lockSig);
                    try { Thread.sleep(120); } catch (InterruptedException ignored) {}
                    dumpLiveState(wm);
                }

                if (!lockIsOurLive(wm, cn)) {
                    /* Last resort: drop the static lock bitmap, then immediately rebind live FLAG_LOCK.
                     * This is a synchronous uid=0 IWallpaperManager call, not WallpaperManager.clear
                     * racing ACTION_CHANGE_LIVE_WALLPAPER. */
                    boolean cleared = tryClearLock(wm);
                    System.out.println("CLEAR_LOCK_THEN_REBIND=" + cleared);
                    try { Thread.sleep(80); } catch (InterruptedException ignored) {}
                    String bothSig = trySetLiveWallpaper(wm, cn, FLAG_BOTH);
                    String lockSig = trySetLiveWallpaper(wm, cn, FLAG_LOCK);
                    System.out.println("REBIND_BOTH=" + bothSig);
                    System.out.println("REBIND_LOCK=" + lockSig);
                    try { Thread.sleep(180); } catch (InterruptedException ignored) {}
                    dumpLiveState(wm);
                }

                boolean lockLive = lockIsOurLive(wm, cn);
                System.out.println("LOCK_LIVE_BOUND=" + lockLive);
                if (appliedSig != null) {
                    System.out.println("OK_METHOD=" + appliedSig);
                    System.exit(0);
                } else {
                    System.out.println("ERR=no_matching_setWallpaperComponent");
                    dumpMethods(wm);
                    System.exit(5);
                }
                return;
            }
            if ("set_lock_file".equals(mode) && args.length >= 2) {
                boolean ok = trySetStaticLockFile(wm, new File(args[1]));
                System.out.println("SET_LOCK_FILE=" + ok);
                System.exit(ok ? 0 : 6);
                return;
            }
            System.out.println("ERR=unknown_mode:" + mode);
            System.exit(2);
        } catch (Throwable t) {
            System.out.println("ERR=" + t.getClass().getSimpleName() + ":" + t.getMessage());
            t.printStackTrace(System.out);
            System.exit(1);
        }
    }

    private static Object getIWallpaperManager() throws Exception {
        Class<?> smCls = Class.forName("android.os.ServiceManager");
        Method getSvc = smCls.getMethod("getService", String.class);
        IBinder binder = (IBinder) getSvc.invoke(null, "wallpaper");
        if (binder == null) return null;
        Class<?> stubCls = Class.forName("android.app.IWallpaperManager$Stub");
        Method asIface = stubCls.getMethod("asInterface", IBinder.class);
        return asIface.invoke(null, binder);
    }

    private static boolean tryClearLock(Object wm) {
        String[] pkgs = {"android", "root"};
        for (String pkg : pkgs) {
            try {
                Method m = wm.getClass().getMethod("clearWallpaper", String.class, int.class, int.class);
                m.invoke(wm, pkg, FLAG_LOCK, 0);
                return true;
            } catch (Throwable ignored) {}
            try {
                Method m = wm.getClass().getMethod("clearWallpaper", String.class, int.class);
                m.invoke(wm, pkg, FLAG_LOCK);
                return true;
            } catch (Throwable ignored) {}
        }
        return false;
    }

    private static boolean checkLockLiveEnabled(Object wm) {
        try {
            Method m = wm.getClass().getMethod("isLockscreenLiveWallpaperEnabled");
            Object res = m.invoke(wm);
            if (res instanceof Boolean) return (Boolean) res;
        } catch (Throwable ignored) {}
        for (Method m : wm.getClass().getMethods()) {
            String nm = m.getName();
            Class<?>[] pt = m.getParameterTypes();
            if ("setWallpaperComponentChecked".equals(nm) && pt.length == 4
                    && pt[0].getName().contains("WallpaperDescription")
                    && pt[1] == String.class && pt[2] == int.class && pt[3] == int.class) {
                return true;
            }
            if (nm.equals("setWallpaperComponentWithFlags") || nm.contains("WallpaperComponentWithDescription")) {
                return true;
            }
        }
        return false;
    }

    private static String tryGetLockComponent(Object wm) {
        try {
            Method m = wm.getClass().getMethod("getWallpaperInfoWithFlags", int.class, int.class);
            Object info = m.invoke(wm, FLAG_LOCK, 0);
            if (info != null) return info.toString();
        } catch (Throwable ignored) {}
        try {
            Method m = wm.getClass().getMethod("getWallpaperInfo", int.class);
            Object info = m.invoke(wm, 0);
            if (info != null) return info.toString();
        } catch (Throwable ignored) {}
        return null;
    }

    private static boolean lockIsOurLive(Object wm, ComponentName cn) {
        String info = tryGetLockComponent(wm);
        if (info != null && info.contains(cn.getClassName())) return true;
        try {
            Method m = wm.getClass().getMethod("isStaticWallpaper", int.class);
            Object st = m.invoke(wm, FLAG_LOCK);
            if (st instanceof Boolean && !((Boolean) st) && info != null && info.contains("DollWallpaperService")) {
                return true;
            }
        } catch (Throwable ignored) {}
        return false;
    }

    private static void dumpLiveState(Object wm) {
        try {
            Method exists = wm.getClass().getMethod("lockScreenWallpaperExists");
            System.out.println("LOCK_EXISTS=" + exists.invoke(wm));
        } catch (Throwable ignored) {}
        try {
            Method st = wm.getClass().getMethod("isStaticWallpaper", int.class);
            System.out.println("STATIC_SYS=" + st.invoke(wm, FLAG_SYSTEM));
            System.out.println("STATIC_LOCK=" + st.invoke(wm, FLAG_LOCK));
        } catch (Throwable ignored) {}
        try {
            Method gi = wm.getClass().getMethod("getWallpaperInfoWithFlags", int.class, int.class);
            System.out.println("INFO_SYS=" + gi.invoke(wm, FLAG_SYSTEM, 0));
            System.out.println("INFO_LOCK=" + gi.invoke(wm, FLAG_LOCK, 0));
        } catch (Throwable t) {
            System.out.println("INFO_LOCK_FALLBACK=" + tryGetLockComponent(wm));
        }
    }

    private static Object buildDescription(ComponentName cn) throws Exception {
        Class<?> builderCls = Class.forName("android.app.wallpaper.WallpaperDescription$Builder");
        Constructor<?> bc = builderCls.getConstructor();
        Object builder = bc.newInstance();
        Method setComp = builderCls.getMethod("setComponent", ComponentName.class);
        setComp.invoke(builder, cn);
        return builderCls.getMethod("build").invoke(builder);
    }

    private static String trySetLiveWallpaper(Object wm, ComponentName cn, int which) {
        Class<?> cls = wm.getClass();
        /* uid=0 AppOpsManager.checkPackage only accepts "android" or "root". */
        String[] callers = {"android", "root"};

        /* 1) Android 17 / MagicOS 11: setWallpaperComponentChecked(WallpaperDescription, String, int which, int userId) */
        try {
            Class<?> wdCls = Class.forName("android.app.wallpaper.WallpaperDescription");
            Object desc = buildDescription(cn);
            for (Method m : cls.getMethods()) {
                Class<?>[] pt = m.getParameterTypes();
                if (pt.length != 4) continue;
                if (!pt[0].isAssignableFrom(wdCls) && !wdCls.isAssignableFrom(pt[0])
                        && !pt[0].getName().contains("WallpaperDescription")) continue;
                if (pt[1] != String.class || pt[2] != int.class || pt[3] != int.class) continue;
                if (!m.getName().toLowerCase().contains("wallpapercomponent")) continue;
                for (String pkg : callers) {
                    try {
                        m.invoke(wm, desc, pkg, which, 0);
                        return m.getName() + "(WallpaperDescription," + pkg + "," + which + ",0)";
                    } catch (Throwable t) {
                        System.out.println("TRY_FAIL " + m.getName() + "(desc," + pkg + "," + which + ",0): " + unwrap(t));
                    }
                }
            }
            for (Method m : cls.getMethods()) {
                if (!m.getName().contains("WallpaperComponentWithDescription")
                        && !m.getName().equals("setWallpaperComponentChecked")) continue;
                Class<?>[] pt = m.getParameterTypes();
                try {
                    if (pt.length == 3 && pt[0].getName().contains("WallpaperDescription")
                            && pt[1] == int.class && pt[2] == int.class) {
                        m.invoke(wm, desc, which, 0);
                        return m.getName() + "(WallpaperDescription," + which + ",0)";
                    }
                } catch (Throwable t) {
                    System.out.println("TRY_FAIL " + m.getName() + ": " + unwrap(t));
                }
            }
        } catch (Throwable t) {
            System.out.println("TRY_FAIL WallpaperDescription: " + unwrap(t));
        }

        /* 2) Android 14/15/16: setWallpaperComponentWithFlags / older ComponentName checked APIs */
        for (Method m : cls.getMethods()) {
            String nm = m.getName();
            if (!nm.equals("setWallpaperComponentWithFlags") && !nm.equals("setWallpaperComponentChecked")) continue;
            Class<?>[] pt = m.getParameterTypes();
            if (pt.length == 3 && pt[0] == ComponentName.class && pt[1] == int.class && pt[2] == int.class) {
                try {
                    m.invoke(wm, cn, which, 0);
                    return nm + "(cn," + which + ",0)";
                } catch (Throwable t) {
                    System.out.println("TRY_FAIL " + nm + "(cn,int,int): " + unwrap(t));
                }
            }
            if (pt.length == 4 && pt[0] == ComponentName.class && pt[1] == String.class && pt[2] == int.class && pt[3] == int.class) {
                for (String pkg : callers) {
                    try {
                        m.invoke(wm, cn, pkg, which, 0);
                        return nm + "(cn," + pkg + "," + which + ",0)";
                    } catch (Throwable t) {
                        System.out.println("TRY_FAIL " + nm + "(cn," + pkg + ",int,int): " + unwrap(t));
                    }
                }
            }
            if (pt.length == 4 && pt[0] == ComponentName.class && pt[1] == int.class && pt[2] == String.class && pt[3] == int.class) {
                for (String pkg : callers) {
                    try {
                        m.invoke(wm, cn, which, pkg, 0);
                        return nm + "(cn," + which + "," + pkg + ",0)";
                    } catch (Throwable t) {
                        System.out.println("TRY_FAIL " + nm + "(cn,int," + pkg + ",int): " + unwrap(t));
                    }
                }
            }
            if (pt.length == 2 && pt[0] == ComponentName.class && pt[1] == int.class) {
                try {
                    m.invoke(wm, cn, which);
                    return nm + "(cn," + which + ")";
                } catch (Throwable t) {
                    System.out.println("TRY_FAIL " + nm + "(cn,int): " + unwrap(t));
                }
            }
        }

        /* 3) Legacy AOSP setWallpaperComponentChecked(ComponentName, String callingPkg, int userId) */
        for (String pkg : callers) {
            try {
                Method m = cls.getMethod("setWallpaperComponentChecked", ComponentName.class, String.class, int.class);
                m.invoke(wm, cn, pkg, 0);
                if ((which & FLAG_LOCK) == 0) {
                    return "setWallpaperComponentChecked(cn," + pkg + ",0)";
                }
                /* This legacy overload cannot target FLAG_LOCK on MagicOS; keep looking. */
                System.out.println("LEGACY_CHECKED_NO_WHICH=" + pkg);
            } catch (Throwable t) {
                System.out.println("TRY_FAIL setWallpaperComponentChecked(" + pkg + "): " + unwrap(t));
            }
        }

        /* 4) Home-only fallback. Never report this as FLAG_LOCK / FLAG_BOTH success. */
        if ((which & FLAG_LOCK) == 0) {
            try {
                Method m = cls.getMethod("setWallpaperComponent", ComponentName.class);
                m.invoke(wm, cn);
                return "setWallpaperComponent(cn)";
            } catch (Throwable t) {
                System.out.println("TRY_FAIL setWallpaperComponent(cn): " + unwrap(t));
            }
        }
        return null;
    }

    private static boolean trySetStaticLockFile(Object wm, File imgFile) {
        if (!imgFile.isFile()) return false;
        try {
            Class<?> cls = wm.getClass();
            for (Method m : cls.getMethods()) {
                if (!"setWallpaper".equals(m.getName())) continue;
                Class<?>[] pt = m.getParameterTypes();
                /* Android 17: setWallpaper(String, String, WallpaperDescription, boolean, Bundle, int, IWallpaperManagerCallback, int) */
                if (pt.length >= 7 && pt[0] == String.class && pt[1] == String.class) {
                    Object[] params = new Object[pt.length];
                    params[0] = "AnyDoll3D_Lock";
                    params[1] = "android";
                    for (int i = 2; i < pt.length; i++) {
                        if (pt[i] == boolean.class) params[i] = Boolean.FALSE;
                        else if (pt[i] == int.class) params[i] = (i == pt.length - 1) ? 0 : FLAG_LOCK;
                        else params[i] = null;
                    }
                    Object res = m.invoke(wm, params);
                    if (res instanceof ParcelFileDescriptor) {
                        ParcelFileDescriptor pfd = (ParcelFileDescriptor) res;
                        try (FileInputStream in = new FileInputStream(imgFile);
                             FileOutputStream out = new FileOutputStream(pfd.getFileDescriptor())) {
                            byte[] buf = new byte[16384];
                            int n;
                            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
                            out.flush();
                        } finally {
                            pfd.close();
                        }
                        return true;
                    }
                }
            }
        } catch (Throwable t) {
            System.out.println("TRY_FAIL setWallpaper(LOCK): " + unwrap(t));
        }
        return false;
    }

    private static void dumpMethods(Object wm) {
        for (Method m : wm.getClass().getMethods()) {
            if (m.getDeclaringClass() == Object.class) continue;
            System.out.println("API: " + m.getName() + Arrays.toString(m.getParameterTypes()));
        }
    }

    private static String unwrap(Throwable t) {
        while (t.getCause() != null) t = t.getCause();
        return t.getClass().getSimpleName() + ": " + t.getMessage();
    }
}
