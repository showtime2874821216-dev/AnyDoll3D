package com.anydoll.desk3d.wallpaper;

import android.content.ComponentName;
import android.os.IBinder;
import android.os.Looper;
import android.os.ParcelFileDescriptor;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.lang.reflect.Constructor;
import java.lang.reflect.Method;
import java.util.Arrays;

/**
 * Helper launched by app_process64. Binder calls run as uid=1000 (system) so
 * callingPackage "android" passes AOSP enforcePackageBelongsToUid.
 *
 * Honor WIN RT / Android 17 IWallpaperManager:
 *   setWallpaperComponentChecked(WallpaperDescription, String, int which, int userId)
 *   setWallpaperComponent(ComponentName)  // AOSP: system/home only
 *
 * AOSP isWallpaperSupported(callingPackage) throws IllegalArgumentException when
 * callingPackage does not belong to Binder.getCallingUid(). uid=0 with "android"
 * (uid=1000) always fails that check, which is why v3.8.7 fell back to home-only
 * setWallpaperComponent and left the lock screen on ImageWallpaper.
 *
 * AOSP FLAG_BOTH updates mWallpaperMap to mWhich=3 and, on a successful bind,
 * clears the lock bitmap and removes mLockWallpaperMap so one live engine serves
 * both home and the native lock screen.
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
            /* Hidden-API exemption needs uid=0. Drop to system only after that, and
             * before any IWallpaperManager call. */
            exemptHiddenApis();
            dropToSystemUid();
            System.out.println("HELPER_UID=" + android.os.Process.myUid());
            if (android.os.Process.myUid() != 1000) {
                System.out.println("ERR=helper_uid_not_system:" + android.os.Process.myUid());
                System.exit(7);
                return;
            }
            Object wm = getIWallpaperManager();
            if (wm == null) {
                System.out.println("ERR=no_wallpaper_service");
                System.exit(3);
                return;
            }
            logAllowed(wm);
            if ("inspect".equals(mode)) {
                dumpMethods(wm);
                dumpLiveState(wm);
                System.exit(0);
                return;
            }
            if ("clear_lock".equals(mode)) {
                boolean ok = tryClearLock(wm);
                System.out.println("CLEAR_LOCK=" + ok);
                dumpLiveState(wm);
                System.exit(ok ? 0 : 4);
                return;
            }
            if ("apply_both".equals(mode) && args.length >= 3) {
                ComponentName cn = new ComponentName(args[1], args[2]);
                System.out.println("APPLY_TARGET=" + cn.flattenToString());
                dumpLiveState(wm);

                /* uid=1000 + callingPackage "android". FLAG_BOTH updates the system map to
                 * mWhich=3 and, on success, detaches the static lock ImageWallpaper so one
                 * live engine serves home and the native lock screen. */
                String bothSig = trySetLiveWallpaper(wm, cn, FLAG_BOTH);
                System.out.println("BIND_BOTH=" + bothSig);
                sleepMs(250);
                dumpLiveState(wm);

                String lockSig = null;
                if (!lockIsLive(wm, cn)) {
                    System.out.println("LOCK_STILL_STATIC_AFTER_FLAG_BOTH=1");
                    lockSig = trySetLiveWallpaper(wm, cn, FLAG_LOCK);
                    System.out.println("BIND_LOCK=" + lockSig);
                    sleepMs(250);
                    dumpLiveState(wm);
                }

                if (!lockIsLive(wm, cn)) {
                    boolean cleared = tryClearLock(wm);
                    System.out.println("CLEAR_LOCK_TO_SHARE_HOME=" + cleared);
                    sleepMs(250);
                    dumpLiveState(wm);
                    String bothAgain = trySetLiveWallpaper(wm, cn, FLAG_BOTH);
                    System.out.println("REBIND_BOTH=" + bothAgain);
                    sleepMs(250);
                    dumpLiveState(wm);
                    if (bothSig == null) bothSig = bothAgain;
                }

                String sysSig = null;
                String sysInfo = tryGetInfo(wm, FLAG_SYSTEM);
                if (sysInfo == null || !sysInfo.contains(cn.getClassName())) {
                    sysSig = trySetLiveWallpaper(wm, cn, FLAG_SYSTEM);
                    System.out.println("BIND_SYSTEM_FALLBACK=" + sysSig);
                    sleepMs(200);
                    dumpLiveState(wm);
                }

                boolean lockLive = lockIsLive(wm, cn);
                System.out.println("LOCK_LIVE_BOUND=" + lockLive);
                if (bothSig != null || lockSig != null || sysSig != null) {
                    System.out.println("OK_METHOD=both=" + bothSig + ",lock=" + lockSig + ",sys=" + sysSig);
                    System.exit(0);
                }
                System.out.println("ERR=no_matching_setWallpaperComponent");
                dumpMethods(wm);
                System.exit(5);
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

    private static void dropToSystemUid() {
        int uid = android.os.Process.myUid();
        System.out.println("HELPER_UID_BEFORE=" + uid);
        if (uid == 1000) return;
        if (uid != 0) {
            System.out.println("DROP_UID_SKIPPED=not_root");
            return;
        }
        try {
            android.system.Os.setgid(1000);
            android.system.Os.setuid(1000);
            System.out.println("DROP_UID_AFTER=" + android.os.Process.myUid());
        } catch (Throwable t) {
            logFail("Os.setuid(1000)", t);
        }
    }

    private static void exemptHiddenApis() {
        try {
            Class<?> vm = Class.forName("dalvik.system.VMRuntime");
            Method getRuntime = vm.getDeclaredMethod("getRuntime");
            getRuntime.setAccessible(true);
            Object rt = getRuntime.invoke(null);
            Method exempt = vm.getDeclaredMethod("setHiddenApiExemptions", String[].class);
            exempt.setAccessible(true);
            exempt.invoke(rt, new Object[]{new String[]{"L"}});
            System.out.println("HIDDEN_API_EXEMPT=true");
        } catch (Throwable t) {
            logFail("setHiddenApiExemptions", t);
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

    private static void logAllowed(Object wm) {
        for (String pkg : new String[]{"android"}) {
            try {
                Method supported = wm.getClass().getMethod("isWallpaperSupported", String.class);
                Method allowed = wm.getClass().getMethod("isSetWallpaperAllowed", String.class);
                System.out.println("WP_SUPPORTED_" + pkg + "=" + supported.invoke(wm, pkg));
                System.out.println("WP_ALLOWED_" + pkg + "=" + allowed.invoke(wm, pkg));
            } catch (Throwable t) {
                logFail("isSetWallpaperAllowed(" + pkg + ")", t);
            }
        }
    }

    private static boolean tryClearLock(Object wm) {
        String[] pkgs = {"android"};
        for (String pkg : pkgs) {
            try {
                Method m = wm.getClass().getMethod("clearWallpaper", String.class, int.class, int.class);
                System.out.println("CALL clearWallpaper(" + pkg + ",FLAG_LOCK,0)");
                Object ret = m.invoke(wm, pkg, FLAG_LOCK, 0);
                System.out.println("RET clearWallpaper(" + pkg + ")=" + ret);
                return true;
            } catch (Throwable t) {
                logFail("clearWallpaper(" + pkg + ",FLAG_LOCK,0)", t);
            }
            try {
                Method m = wm.getClass().getMethod("clearWallpaper", String.class, int.class);
                System.out.println("CALL clearWallpaper(" + pkg + ",FLAG_LOCK)");
                Object ret = m.invoke(wm, pkg, FLAG_LOCK);
                System.out.println("RET clearWallpaper2(" + pkg + ")=" + ret);
                return true;
            } catch (Throwable t) {
                logFail("clearWallpaper(" + pkg + ",FLAG_LOCK)", t);
            }
        }
        return false;
    }

    private static String tryGetInfo(Object wm, int which) {
        try {
            Method m = wm.getClass().getMethod("getWallpaperInfoWithFlags", int.class, int.class);
            Object info = m.invoke(wm, which, 0);
            return info != null ? info.toString() : null;
        } catch (Throwable t) {
            logFail("getWallpaperInfoWithFlags(" + which + ")", t);
            return null;
        }
    }

    private static Boolean callBool(Object wm, String name, Class<?>[] types, Object... args) {
        try {
            Method m = wm.getClass().getMethod(name, types);
            Object res = m.invoke(wm, args);
            return (res instanceof Boolean) ? (Boolean) res : null;
        } catch (Throwable t) {
            logFail(name, t);
            return null;
        }
    }

    private static boolean lockIsLive(Object wm, ComponentName cn) {
        String lockInfo = tryGetInfo(wm, FLAG_LOCK);
        if (lockInfo != null && lockInfo.contains(cn.getClassName())) return true;
        Boolean lockStatic = callBool(wm, "isStaticWallpaper", new Class<?>[]{int.class}, FLAG_LOCK);
        Boolean lockExists = callBool(wm, "lockScreenWallpaperExists", new Class<?>[0]);
        String sysInfo = tryGetInfo(wm, FLAG_SYSTEM);
        boolean homeLive = sysInfo != null && sysInfo.contains(cn.getClassName());
        /* Shared home+lock live wallpaper: lock has no separate engine, so lock info is null
         * and lockScreenWallpaperExists is false. */
        if (homeLive && Boolean.FALSE.equals(lockExists) && !Boolean.TRUE.equals(lockStatic)) return true;
        if (homeLive && Boolean.FALSE.equals(lockStatic) && lockInfo != null
                && lockInfo.contains(cn.getClassName())) return true;
        return false;
    }

    private static void dumpLiveState(Object wm) {
        try {
            Method exists = wm.getClass().getMethod("lockScreenWallpaperExists");
            System.out.println("LOCK_EXISTS=" + exists.invoke(wm));
        } catch (Throwable t) {
            logFail("lockScreenWallpaperExists", t);
        }
        try {
            Method st = wm.getClass().getMethod("isStaticWallpaper", int.class);
            System.out.println("STATIC_SYS=" + st.invoke(wm, FLAG_SYSTEM));
            System.out.println("STATIC_LOCK=" + st.invoke(wm, FLAG_LOCK));
        } catch (Throwable t) {
            logFail("isStaticWallpaper", t);
        }
        System.out.println("INFO_SYS=" + tryGetInfo(wm, FLAG_SYSTEM));
        System.out.println("INFO_LOCK=" + tryGetInfo(wm, FLAG_LOCK));
        try {
            Method id = wm.getClass().getMethod("getWallpaperIdForUser", int.class, int.class);
            System.out.println("ID_SYS=" + id.invoke(wm, FLAG_SYSTEM, 0));
            System.out.println("ID_LOCK=" + id.invoke(wm, FLAG_LOCK, 0));
        } catch (Throwable t) {
            logFail("getWallpaperIdForUser", t);
        }
    }

    private static Object buildDescription(ComponentName cn) throws Exception {
        Class<?> builderCls = Class.forName("android.app.wallpaper.WallpaperDescription$Builder");
        Constructor<?> bc = builderCls.getDeclaredConstructor();
        bc.setAccessible(true);
        Object builder = bc.newInstance();
        Method setComp;
        try {
            setComp = builderCls.getMethod("setComponent", ComponentName.class);
        } catch (NoSuchMethodException e) {
            setComp = builderCls.getDeclaredMethod("setComponent", ComponentName.class);
        }
        setComp.setAccessible(true);
        Object built = setComp.invoke(builder, cn);
        Method build = builderCls.getMethod("build");
        build.setAccessible(true);
        Object desc = build.invoke(built != null ? built : builder);
        System.out.println("DESC=" + desc);
        if (desc == null) throw new IllegalStateException("WallpaperDescription.build returned null");
        try {
            Method getComp = desc.getClass().getMethod("getComponent");
            getComp.setAccessible(true);
            System.out.println("DESC_COMPONENT=" + getComp.invoke(desc));
        } catch (Throwable t) {
            logFail("WallpaperDescription.getComponent", t);
        }
        return desc;
    }

    private static String trySetLiveWallpaper(Object wm, ComponentName cn, int which) {
        Class<?> cls = wm.getClass();
        String[] callers = {"android"};

        try {
            Object desc = buildDescription(cn);
            Method checked = null;
            for (Method m : cls.getMethods()) {
                if (!"setWallpaperComponentChecked".equals(m.getName())) continue;
                Class<?>[] pt = m.getParameterTypes();
                if (pt.length == 4 && pt[0].getName().contains("WallpaperDescription")
                        && pt[1] == String.class && pt[2] == int.class && pt[3] == int.class) {
                    checked = m;
                    break;
                }
            }
            if (checked == null) {
                System.out.println("TRY_FAIL setWallpaperComponentChecked: method not found");
            } else {
                checked.setAccessible(true);
                for (String pkg : callers) {
                    System.out.println("CALL setWallpaperComponentChecked(desc," + pkg + ",which=" + which + ",user=0)");
                    try {
                        Object ret = checked.invoke(wm, desc, pkg, which, 0);
                        System.out.println("RET setWallpaperComponentChecked(which=" + which + ",pkg=" + pkg + ")=" + ret
                                + " [void method; success means no exception]");
                        sleepMs(120);
                        dumpLiveState(wm);
                        if ((which == FLAG_LOCK || which == FLAG_BOTH) && lockIsLive(wm, cn)) {
                            return "setWallpaperComponentChecked(WallpaperDescription," + pkg + "," + which + ",0)";
                        }
                        if (which == FLAG_SYSTEM) {
                            String sysInfo = tryGetInfo(wm, FLAG_SYSTEM);
                            if (sysInfo != null && sysInfo.contains(cn.getClassName())) {
                                return "setWallpaperComponentChecked(WallpaperDescription," + pkg + "," + which + ",0)";
                            }
                            System.out.println("VERIFY_FAIL system bind which=" + which + " INFO_SYS=" + sysInfo);
                        } else if (which == FLAG_LOCK || which == FLAG_BOTH) {
                            System.out.println("VERIFY_FAIL lock bind which=" + which
                                    + " LOCK_EXISTS=" + callBool(wm, "lockScreenWallpaperExists", new Class<?>[0])
                                    + " INFO_SYS=" + tryGetInfo(wm, FLAG_SYSTEM)
                                    + " INFO_LOCK=" + tryGetInfo(wm, FLAG_LOCK)
                                    + " STATIC_LOCK=" + callBool(wm, "isStaticWallpaper", new Class<?>[]{int.class}, FLAG_LOCK));
                        }
                        /* Call returned without throwing, but the destination did not change.
                         * Keep trying the other calling package, then fall through. */
                    } catch (Throwable t) {
                        logFail("setWallpaperComponentChecked(desc," + pkg + "," + which + ",0)", t);
                    }
                }
            }
        } catch (Throwable t) {
            logFail("WallpaperDescription", t);
        }

        /* Home-only fallback. Never use this for FLAG_LOCK / FLAG_BOTH. */
        if (which == FLAG_SYSTEM) {
            try {
                Method m = cls.getMethod("setWallpaperComponent", ComponentName.class);
                System.out.println("CALL setWallpaperComponent(cn) home-only fallback");
                Object ret = m.invoke(wm, cn);
                System.out.println("RET setWallpaperComponent(cn)=" + ret);
                return "setWallpaperComponent(cn)";
            } catch (Throwable t) {
                logFail("setWallpaperComponent(cn)", t);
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
                if (pt.length >= 7 && pt[0] == String.class && pt[1] == String.class) {
                    Object[] params = new Object[pt.length];
                    params[0] = "AnyDoll3D_Lock";
                    params[1] = "android";
                    for (int i = 2; i < pt.length; i++) {
                        if (pt[i] == boolean.class) params[i] = Boolean.FALSE;
                        else if (pt[i] == int.class) params[i] = (i == pt.length - 1) ? 0 : FLAG_LOCK;
                        else params[i] = null;
                    }
                    System.out.println("CALL setWallpaper static FLAG_LOCK");
                    Object res = m.invoke(wm, params);
                    System.out.println("RET setWallpaper=" + res);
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
            logFail("setWallpaper(LOCK)", t);
        }
        return false;
    }

    private static void dumpMethods(Object wm) {
        for (Method m : wm.getClass().getMethods()) {
            if (m.getDeclaringClass() == Object.class) continue;
            System.out.println("API: " + m.getName() + Arrays.toString(m.getParameterTypes()));
        }
    }

    private static void logFail(String what, Throwable t) {
        Throwable root = t;
        while (root.getCause() != null) root = root.getCause();
        System.out.println("TRY_FAIL " + what + ": " + root.getClass().getName() + ": " + root.getMessage());
        StringWriter sw = new StringWriter();
        t.printStackTrace(new PrintWriter(sw));
        System.out.println(sw.toString());
    }

    private static void sleepMs(long ms) {
        try { Thread.sleep(ms); } catch (InterruptedException ignored) {}
    }
}
