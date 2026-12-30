package com.anydoll.desk3d.model;

import android.content.Context;
import android.content.SharedPreferences;
import android.net.Uri;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Comparator;
import java.util.List;

/**
 * Local & SAF persistence manager for AnyDoll3D custom looping keyframe animations (.adanim JSON).
 */
public final class CustomAnimStorage {
    private static final String DIR_NAME = "custom_anims";
    private static final String PREFS_NAME = "anydoll_prefs";
    private static final String KEY_WALLPAPER_ANIM = "custom_anim_wallpaper_file";

    private CustomAnimStorage() {}

    public static File getDir(Context ctx) {
        File d = new File(ctx.getFilesDir(), DIR_NAME);
        if (!d.exists()) d.mkdirs();
        return d;
    }

    public static String sanitizeFileName(String name) {
        if (name == null) name = "";
        String clean = name.trim().replaceAll("[\\\\/:*?\"<>|\\s]+", "_");
        if (clean.isEmpty()) clean = "loop_" + (System.currentTimeMillis() / 1000L);
        if (!clean.endsWith(".adanim")) clean = clean + ".adanim";
        return clean;
    }

    public static String saveAnim(Context ctx, String displayName, String json) throws Exception {
        String fname = sanitizeFileName(displayName);
        File f = new File(getDir(ctx), fname);
        try (FileOutputStream fos = new FileOutputStream(f)) {
            fos.write(json.getBytes(StandardCharsets.UTF_8));
        }
        return fname;
    }

    public static String loadAnim(Context ctx, String fileName) throws Exception {
        File f = new File(getDir(ctx), fileName);
        if (!f.exists()) return null;
        try (FileInputStream fis = new FileInputStream(f)) {
            return readAllUtf8(fis);
        }
    }

    public static boolean deleteAnim(Context ctx, String fileName) {
        File f = new File(getDir(ctx), fileName);
        if (fileName != null && fileName.equals(getWallpaperAnimFile(ctx))) {
            setWallpaperAnimFile(ctx, null);
        }
        return f.exists() && f.delete();
    }

    public static List<String> listAnimFiles(Context ctx) {
        File[] files = getDir(ctx).listFiles((dir, name) -> name != null && name.endsWith(".adanim"));
        List<String> out = new ArrayList<>();
        if (files != null) {
            Arrays.sort(files, Comparator.comparingLong(File::lastModified).reversed());
            for (File f : files) out.add(f.getName());
        }
        return out;
    }

    public static void setWallpaperAnimFile(Context ctx, String fileName) {
        SharedPreferences sp = ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        if (fileName == null || fileName.isEmpty()) {
            sp.edit().remove(KEY_WALLPAPER_ANIM).apply();
        } else {
            sp.edit().putString(KEY_WALLPAPER_ANIM, fileName).apply();
        }
    }

    public static String getWallpaperAnimFile(Context ctx) {
        return ctx.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
                .getString(KEY_WALLPAPER_ANIM, null);
    }

    public static String loadWallpaperAnimJson(Context ctx) {
        try {
            String fn = getWallpaperAnimFile(ctx);
            return (fn != null && !fn.isEmpty()) ? loadAnim(ctx, fn) : null;
        } catch (Exception ignored) {
            return null;
        }
    }

    public static String readUriUtf8(Context ctx, Uri uri) throws Exception {
        try (InputStream is = ctx.getContentResolver().openInputStream(uri)) {
            return is != null ? readAllUtf8(is) : null;
        }
    }

    public static void writeUriUtf8(Context ctx, Uri uri, String content) throws Exception {
        try (OutputStream os = ctx.getContentResolver().openOutputStream(uri)) {
            if (os != null) os.write(content.getBytes(StandardCharsets.UTF_8));
        }
    }

    private static String readAllUtf8(InputStream is) throws Exception {
        ByteArrayOutputStream baos = new ByteArrayOutputStream();
        byte[] buf = new byte[4096];
        int n;
        while ((n = is.read(buf)) > 0) baos.write(buf, 0, n);
        return new String(baos.toByteArray(), StandardCharsets.UTF_8);
    }
}
