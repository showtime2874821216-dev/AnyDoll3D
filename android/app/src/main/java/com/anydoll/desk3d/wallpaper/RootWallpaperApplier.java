package com.anydoll.desk3d.wallpaper;

import android.app.WallpaperManager;
import android.content.Context;
import android.graphics.Bitmap;
import android.os.Build;
import android.util.Log;

import java.io.BufferedReader;
import java.io.DataOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;

/**
 * Root-powered full Home + Lockscreen Live Wallpaper applier tailored for Honor MagicOS & Android 14–16.
 * Uses `su` for root-only setup, then `app_process64` -> {@link RootWallpaperHelper} as uid=1000
 * to invoke IWallpaperManager with callingPackage "android",
 * disables MagicOS magazine lockscreen overrides, whitelists the service from PowerGenie/Doze,
 * verifies active bindings via `dumpsys wallpaper`, and supports live 3D frame sync for MagicOS PIN/Lock fallback.
 */
public final class RootWallpaperApplier {
    private static final String TAG = "AnyDollRootWP";

    public static final class Result {
        public final boolean rootAvailable;
        public final boolean homeApplied;
        public final boolean lockLiveApplied;
        public final boolean lockStaticFallbackApplied;
        public final String summary;
        public final String detailLog;

        Result(boolean rootAvailable, boolean homeApplied, boolean lockLiveApplied,
               boolean lockStaticFallbackApplied, String summary, String detailLog) {
            this.rootAvailable = rootAvailable;
            this.homeApplied = homeApplied;
            this.lockLiveApplied = lockLiveApplied;
            this.lockStaticFallbackApplied = lockStaticFallbackApplied;
            this.summary = summary;
            this.detailLog = detailLog;
        }
    }

    private RootWallpaperApplier() {}

    public static boolean hasRootAccess() {
        ShellOut out = runSu("id", 4000);
        return out.exitCode == 0 && out.output.contains("uid=0");
    }

    /**
     * Applies AnyDoll3D live wallpaper directly to BOTH Home and Lock screen via uid=1000 Binder call.
     * If Honor MagicOS's OEM WallpaperManagerService still keeps a static lockscreen layer despite FLAG_LOCK,
     * optionally writes the live 3D Robin snapshot PNG to FLAG_LOCK so lockscreen/PIN never shows the old default wallpaper.
     */
    public static Result applyFullHomeAndLock(Context ctx, Bitmap live3dSnapshot, boolean syncLockStaticIfBlocked) {
        String pkg = ctx.getPackageName();
        String svc = DollWallpaperService.class.getName();
        String apkPath = ctx.getApplicationInfo().sourceDir;

        if (!hasRootAccess()) {
            return new Result(false, false, false, false,
                    "未获取到 Root 权限（请在 Magisk / KernelSU / APatch 中授权 AnyDoll3D）",
                    "su id check failed");
        }

        String snapPath = "";
        if (live3dSnapshot != null && !live3dSnapshot.isRecycled()) {
            try {
                File f = new File(ctx.getCacheDir(), "robin_lock_sync.png");
                try (FileOutputStream fos = new FileOutputStream(f)) {
                    live3dSnapshot.compress(Bitmap.CompressFormat.PNG, 100, fos);
                }
                snapPath = f.getAbsolutePath();
            } catch (Throwable t) {
                Log.w(TAG, "Failed saving 3D lock snapshot", t);
            }
        }

        StringBuilder script = new StringBuilder();
        script.append("set +e\n");
        /* 1) Whitelist AnyDoll3D from Honor PowerGenie / Doze so loop motion & wallpaper never die on screen-off */
        script.append("dumpsys deviceidle whitelist +").append(pkg).append(" >/dev/null 2>&1\n");
        script.append("cmd appops set ").append(pkg).append(" RUN_IN_BACKGROUND allow >/dev/null 2>&1\n");
        script.append("cmd appops set ").append(pkg).append(" RUN_ANY_IN_BACKGROUND allow >/dev/null 2>&1\n");
        /* 2) Disable Honor MagicOS Magazine Lockscreen (杂志锁屏 / 魔法画报) if enabled so it won't hijack lockscreen */
        script.append("for k in magazine_unlock_enabled hw_magazine_unlock_enabled hn_magazine_unlock_enabled lockscreen_magazine_status; do\n");
        script.append("  v=$(settings get system \"$k\" 2>/dev/null)\n");
        script.append("  if [ \"$v\" = \"1\" ] || [ \"$v\" = \"true\" ]; then settings put system \"$k\" 0 2>/dev/null; echo \"MAG_OFF_SYS=$k\"; fi\n");
        script.append("  v=$(settings get secure \"$k\" 2>/dev/null)\n");
        script.append("  if [ \"$v\" = \"1\" ] || [ \"$v\" = \"true\" ]; then settings put secure \"$k\" 0 2>/dev/null; echo \"MAG_OFF_SEC=$k\"; fi\n");
        script.append("  v=$(settings get global \"$k\" 2>/dev/null)\n");
        script.append("  if [ \"$v\" = \"1\" ] || [ \"$v\" = \"true\" ]; then settings put global \"$k\" 0 2>/dev/null; echo \"MAG_OFF_GLB=$k\"; fi\n");
        script.append("done\n");
        /* Clear stale MagicOS static blur wallpaper screenshots so SystemUI never paints an old static frame */
        script.append("rm -f /data/system/users/0/blurWallpaper /data/system/users/0/live_wallpaper_screenshot 2>/dev/null\n");
        /* 3) Root-only setup is done. IWallpaperManager calls must run as uid=1000 so
         * callingPackage "android" passes enforcePackageBelongsToUid. */
        appendSystemHelperLaunch(script, apkPath, "apply_both " + pkg + " " + svc, true);
        script.append("HELPER_RC=$?\n");
        script.append("echo \"HELPER_RC=$HELPER_RC\"\n");
        script.append("sleep 0.35\n");
        /* MagicOS SystemUI keeps drawing FLAG_LOCK ImageWallpaper while this key stays static_wallpaper. */
        script.append("settings put secure lockscreen_wallpaper_type live_wallpaper >/dev/null 2>&1\n");
        script.append("settings put system lockscreen_wallpaper_type live_wallpaper >/dev/null 2>&1\n");
        /* Do NOT overwrite /data/system/users/0/wallpaper_lock* in-place: static lock bitmap residue
         * causes MagicOS 11 Liquid Glass media cards & widgets to display a stale static frame even after uninstall. */
        script.append("echo \"LOCK_TYPE_SEC=$(settings get secure lockscreen_wallpaper_type 2>/dev/null)\"\n");
        script.append("echo \"LOCK_TYPE_SYS=$(settings get system lockscreen_wallpaper_type 2>/dev/null)\"\n");
        script.append("echo \"---DUMPSYS---\"\n");
        script.append("dumpsys wallpaper 2>&1 | head -n 160\n");

        ShellOut out = runSu(script.toString(), 40000);
        String log = out.output;
        Log.i(TAG, "Root apply output:\n" + log);

        boolean helperOk = log.contains("OK_METHOD=");
        String dumpSection = "";
        int di = log.indexOf("---DUMPSYS---");
        if (di >= 0) dumpSection = log.substring(di);

        boolean homeBound = dumpSection.contains(svc) || dumpSection.contains(".wallpaper.DollWallpaperService") || helperOk;
        /* Check if lock screen is also bound to our live wallpaper or sharing system live wallpaper (no ImageWallpaper in lock map) */
        boolean lockHasStaticImage = false;
        boolean lockHasOurService = false;
        String lowerDump = dumpSection.toLowerCase();
        int lockIdx = lowerDump.indexOf("lock wallpaper state");
        if (lockIdx < 0) lockIdx = lowerDump.indexOf("mlockwallpapermap");
        if (lockIdx < 0) lockIdx = lowerDump.indexOf("lock wallpaper");
        if (lockIdx >= 0) {
            String lockPart = dumpSection.substring(lockIdx, Math.min(dumpSection.length(), lockIdx + 1400));
            if (lockPart.contains("DollWallpaperService")) {
                lockHasOurService = true;
            }
            if (lockPart.contains("ImageWallpaper") || lockPart.contains("mBindSource=SET_STATIC")
                    || lockPart.contains("wallpaper_lock")) {
                lockHasStaticImage = true;
            }
        }
        boolean helperLockLive = log.contains("LOCK_LIVE_BOUND=true");
        boolean lockSharedHome = log.contains("LOCK_EXISTS=false") && log.contains("STATIC_SYS=false");
        boolean lockLiveOk = homeBound && (helperLockLive || lockHasOurService || lockSharedHome) && !lockHasStaticImage;

        boolean lockStaticSynced = false;
        if (homeBound && !lockLiveOk && syncLockStaticIfBlocked && live3dSnapshot != null && !live3dSnapshot.isRecycled()) {
            lockStaticSynced = applyLockStaticBitmap(ctx, live3dSnapshot, snapPath);
        }

        String summary;
        if (homeBound && lockLiveOk) {
            summary = "✓ Root 直设成功！已绑定桌面+锁屏动态壁纸并加入后台白名单";
        } else if (homeBound && lockStaticSynced) {
            summary = "✓ 桌面动态壁纸已生效！荣耀锁屏/密码页底图已同步为当前 3D 知更鸟";
        } else if (homeBound) {
            summary = "✓ Root 桌面动态壁纸已强制生效（可点「Root诊断」查看绑定与模糊状态）";
        } else {
            summary = "⚠ Root 执行未确认绑定成功，请点「Root 壁纸诊断」查看荣耀系统接口";
        }
        return new Result(true, homeBound, lockLiveOk, lockStaticSynced, summary, log);
    }

    /**
     * Writes the exact current live 3D Robin frame to FLAG_LOCK so Honor MagicOS's lockscreen & PIN password
     * bouncer display the matching 3D Robin instead of the old default orange/blue wallpaper.
     */
    public static boolean applyLockStaticBitmap(Context ctx, Bitmap bmp, String optionalPngPath) {
        if (bmp == null || bmp.isRecycled()) return false;
        try {
            if (Build.VERSION.SDK_INT >= 24) {
                WallpaperManager wm = WallpaperManager.getInstance(ctx.getApplicationContext());
                wm.setBitmap(bmp, null, true, WallpaperManager.FLAG_LOCK);
                return true;
            }
        } catch (Throwable t) {
            Log.w(TAG, "WallpaperManager.setBitmap(FLAG_LOCK) failed, trying root helper", t);
        }
        if (optionalPngPath != null && !optionalPngPath.isEmpty()) {
            String apkPath = ctx.getApplicationInfo().sourceDir;
            StringBuilder cmd = new StringBuilder();
            appendSystemHelperLaunch(cmd, apkPath, "set_lock_file \"" + optionalPngPath + "\"", false);
            ShellOut out = runSu(cmd.toString(), 10000);
            return out.output.contains("SET_LOCK_FILE=true");
        }
        return false;
    }


    public static final class RepairResult {
        public final boolean ok;
        public final String summary;
        public final String detailLog;

        RepairResult(boolean ok, String summary, String detailLog) {
            this.ok = ok;
            this.summary = summary;
            this.detailLog = detailLog;
        }
    }

    /**
     * Clears any stale static lockscreen wallpaper (FLAG_LOCK) and MagicOS blur caches left over
     * from earlier versions' static lock-bitmap sync, then refreshes SystemUI (without rebooting)
     * when Root is available so media cards / lockscreen widgets immediately drop the stale frame.
     */
    public static RepairResult repairAndClearLockStaticWallpaper(Context ctx) {
        StringBuilder log = new StringBuilder();
        boolean apiCleared = false;
        try {
            if (Build.VERSION.SDK_INT >= 24) {
                WallpaperManager wm = WallpaperManager.getInstance(ctx.getApplicationContext());
                wm.clear(WallpaperManager.FLAG_LOCK);
                apiCleared = true;
                log.append("WallpaperManager.clear(FLAG_LOCK): OK\n");
            }
        } catch (Throwable t) {
            log.append("WallpaperManager.clear(FLAG_LOCK) error: ").append(t).append("\n");
        }
        try {
            File snap = new File(ctx.getCacheDir(), "robin_lock_sync.png");
            if (snap.exists() && snap.delete()) {
                log.append("Deleted app cache robin_lock_sync.png\n");
            }
        } catch (Throwable ignored) {
        }

        boolean rootOk = hasRootAccess();
        if (rootOk) {
            StringBuilder script = new StringBuilder();
            script.append("set +e\n");
            script.append("for f in /data/system/users/0/wallpaper_lock /data/system/users/0/wallpaper_lock_orig ");
            script.append("/data/system/users/0/blurWallpaper /data/system/users/0/blurDarkWallpaper /data/system/users/0/blurLightWallpaper /data/system/users/0/live_wallpaper_screenshot; do\n");
            script.append("  if [ -e \"$f\" ]; then rm -f \"$f\" 2>/dev/null && echo \"REMOVED=$f\"; fi\n");
            script.append("done\n");
            script.append("killall com.android.systemui 2>/dev/null && echo \"SYSTEMUI_REFRESHED=1\"\n");
            ShellOut out = runSu(script.toString(), 15000);
            log.append(out.output);
            return new RepairResult(true,
                    "✓ 已清除锁屏残留静态底图与模糊缓存，并已自动刷新 SystemUI（无需重启）",
                    log.toString());
        } else if (apiCleared) {
            return new RepairResult(true,
                    "✓ 已通过系统接口重置 FLAG_LOCK 锁屏底图（未授 Root，如需立即清内存缓存请切换一次系统壁纸）",
                    log.toString());
        }
        return new RepairResult(false,
                "⚠ 清除锁屏静态底图失败，请授予 Root 权限或在系统设置中重新切换一次锁屏壁纸",
                log.toString());
    }

    /** Runs full Honor MagicOS wallpaper diagnostics via root so exact OEM APIs and lockscreen states are visible. */
    public static String runDiagnostics(Context ctx) {
        if (!hasRootAccess()) {
            return "未获取到 Root 权限（su 检查失败）。请先在 Magisk / KernelSU / APatch 中授予 AnyDoll3D Root 权限。";
        }
        String apkPath = ctx.getApplicationInfo().sourceDir;
        StringBuilder sb = new StringBuilder();
        sb.append("echo '=== DEVICE ==='\n");
        sb.append("getprop ro.product.model; getprop ro.build.version.release; getprop ro.build.display.id; getprop ro.magic.version 2>/dev/null\n");
        sb.append("echo '=== IWallpaperManager APIs ==='\n");
        appendSystemHelperLaunch(sb, apkPath, "inspect", false);
        sb.append("echo '=== DUMPSYS WALLPAPER ==='\n");
        sb.append("dumpsys wallpaper 2>&1 | head -n 180\n");
        sb.append("echo '=== /data/system/users/0/wallpaper* ==='\n");
        sb.append("ls -la /data/system/users/0/wallpaper* 2>&1\n");
        sb.append("echo '=== wallpaper_info.xml (text dump) ==='\n");
        sb.append("(cat /data/system/users/0/wallpaper_info.xml 2>/dev/null | tr -cd '\\11\\12\\15\\40-\\176' | head -c 4000; echo)\n");
        sb.append("echo '=== SETTINGS system (wall/lock/magaz) ==='\n");
        sb.append("settings list system 2>/dev/null | grep -iE 'wall|magaz|keyguard|lock_screen|lockscreen' | head -n 40\n");
        sb.append("echo '=== SETTINGS secure (wall/lock/magaz) ==='\n");
        sb.append("settings list secure 2>/dev/null | grep -iE 'wall|magaz|keyguard|lock_screen|lockscreen' | head -n 40\n");
        sb.append("echo '=== LOCK TYPE ==='\n");
        sb.append("echo \"secure.lockscreen_wallpaper_type=$(settings get secure lockscreen_wallpaper_type 2>/dev/null)\"\n");
        sb.append("echo \"system.lockscreen_wallpaper_type=$(settings get system lockscreen_wallpaper_type 2>/dev/null)\"\n");
        sb.append("echo '=== LAST APPLY LOG ==='\n");
        sb.append("cat /data/local/tmp/anydoll_root_wp.log 2>/dev/null || echo 'no saved apply log'\n");
        ShellOut out = runSu(sb.toString(), 25000);
        return out.output;
    }

    /**
     * Launch RootWallpaperHelper as uid=1000. Root-only commands stay in the outer su shell.
     * Order: su 1000, then su system, then root launch (helper drops to uid=1000 itself).
     */
    private static void appendSystemHelperLaunch(StringBuilder script, String apkPath, String helperArgs, boolean saveLog) {
        String apk = apkPath.replace("'", "'\\''");
        String helper = RootWallpaperHelper.class.getName();
        script.append("AP=/system/bin/app_process64; [ -x \"$AP\" ] || AP=/system/bin/app_process\n");
        script.append("WP_HELPER=\"CLASSPATH='").append(apk).append("' \\\"$AP\\\" /system/bin ")
              .append(helper).append(" ").append(helperArgs).append("\"\n");
        script.append("run_wp_helper() {\n");
        script.append("  echo \"HELPER_LAUNCH=su_1000\"\n");
        script.append("  if su 1000 sh -c \"$WP_HELPER\" || su 1000 -c \"$WP_HELPER\"; then echo HELPER_LAUNCH_OK=su_1000; return 0; fi\n");
        script.append("  echo \"HELPER_LAUNCH=su_system rc=$?\"\n");
        script.append("  if su system sh -c \"$WP_HELPER\" || su system -c \"$WP_HELPER\"; then echo HELPER_LAUNCH_OK=su_system; return 0; fi\n");
        script.append("  echo \"HELPER_LAUNCH=root_drop_1000 rc=$?\"\n");
        script.append("  sh -c \"$WP_HELPER\"\n");
        script.append("}\n");
        if (saveLog) {
            script.append("run_wp_helper 2>&1 | tee /data/local/tmp/anydoll_root_wp.log\n");
            script.append("chmod 644 /data/local/tmp/anydoll_root_wp.log 2>/dev/null\n");
        } else {
            script.append("run_wp_helper 2>&1\n");
        }
    }

    private static final class ShellOut {
        final int exitCode;
        final String output;
        ShellOut(int exitCode, String output) { this.exitCode = exitCode; this.output = output; }
    }

    private static ShellOut runSu(String script, long timeoutMs) {
        Process p = null;
        try {
            ProcessBuilder pb = new ProcessBuilder("su");
            pb.redirectErrorStream(true);
            p = pb.start();
            final Process proc = p;
            try (DataOutputStream os = new DataOutputStream(proc.getOutputStream())) {
                os.write(script.getBytes(StandardCharsets.UTF_8));
                os.writeBytes("\nexit\n");
                os.flush();
            }
            StringBuilder out = new StringBuilder();
            Thread reader = new Thread(() -> {
                try (BufferedReader br = new BufferedReader(new InputStreamReader(proc.getInputStream(), StandardCharsets.UTF_8))) {
                    String line;
                    while ((line = br.readLine()) != null) {
                        out.append(line).append('\n');
                    }
                } catch (Throwable ignored) {}
            });
            reader.start();
            boolean finished = p.waitFor(timeoutMs, java.util.concurrent.TimeUnit.MILLISECONDS);
            if (!finished) {
                p.destroyForcibly();
                reader.join(500);
                return new ShellOut(-1, out + "\n[TIMEOUT]");
            }
            reader.join(1000);
            return new ShellOut(p.exitValue(), out.toString());
        } catch (Throwable t) {
            return new ShellOut(-1, "su exec error: " + t.getMessage());
        } finally {
            if (p != null) {
                try { p.destroy(); } catch (Throwable ignored) {}
            }
        }
    }
}
