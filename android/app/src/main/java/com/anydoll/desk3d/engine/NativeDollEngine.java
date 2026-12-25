package com.anydoll.desk3d.engine;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.util.Log;

import java.io.File;
import java.io.FileInputStream;
import java.nio.ByteBuffer;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/**
 * Pure-JNI wrapper around libanydoll_core.so (Robin-in-C ZZZ Native + Universal VRM/GLB/PMX Engine).
 */
public final class NativeDollEngine {
    private static final String TAG = "AnyDoll3D";
    private static final int MAX_TEX_DIM = 2048;

    static {
        System.loadLibrary("anydoll_core");
    }

    private long handle;

    public NativeDollEngine() {
        handle = nativeCreate();
    }

    public boolean isValid() {
        return handle != 0L;
    }

    public synchronized void destroy() {
        if (handle != 0L) {
            nativeDestroy(handle);
            handle = 0L;
        }
    }

    public synchronized String loadDemo() {
        return handle != 0L ? nativeLoadDemo(handle) : "engine destroyed";
    }

    public synchronized String loadGlbVrm(String path) {
        return handle != 0L ? nativeLoadGlbVrm(handle, path) : "engine destroyed";
    }

    public synchronized String loadPmx(String path) {
        return handle != 0L ? nativeLoadPmx(handle, path) : "engine destroyed";
    }

    public synchronized String loadRobinPack(String packPath, String lookSidePath) {
        return handle != 0L ? nativeLoadRobinPack(handle, packPath, lookSidePath) : "engine destroyed";
    }

    public synchronized String glInit(int w, int h, int gpuTier) {
        return handle != 0L ? nativeGlInit(handle, w, h, gpuTier) : "engine destroyed";
    }

    public synchronized void glResize(int w, int h) {
        if (handle != 0L) nativeGlResize(handle, w, h);
    }

    public synchronized void glRelease() {
        if (handle != 0L) nativeGlRelease(handle);
    }

    public synchronized void stepAndRender(double dt) {
        if (handle != 0L) nativeStepRender(handle, dt);
    }

    public synchronized void orbit(float dx, float dy) {
        if (handle != 0L) nativeOrbit(handle, dx, dy);
    }

    public synchronized void pan(float dx, float dy) {
        if (handle != 0L) nativePan(handle, dx, dy);
    }

    public synchronized void zoom(float delta) {
        if (handle != 0L) nativeZoom(handle, delta);
    }

    public synchronized void preset(int p) {
        if (handle != 0L) nativePreset(handle, p);
    }

    public synchronized void triggerMood(int mood) {
        if (handle != 0L) nativeTriggerMood(handle, mood);
    }

    public synchronized void triggerGesture(int g) {
        if (handle != 0L) nativeTriggerGesture(handle, g);
    }

    public synchronized void tapReact() {
        if (handle != 0L) nativeTapReact(handle);
    }

    public synchronized void setGyro(float gx, float gy) {
        if (handle != 0L) nativeSetGyro(handle, gx, gy);
    }

    public synchronized void setLook(float yawRad, float pitchRad) {
        if (handle != 0L) nativeSetLook(handle, yawRad, pitchRad);
    }

    public synchronized void setOptions(int bgTheme, boolean floor, boolean outline,
                                        boolean physics, boolean blink, boolean look) {
        if (handle != 0L) nativeSetOptions(handle, bgTheme, floor, outline, physics, blink, look);
    }

    public synchronized String getSummary() {
        return handle != 0L ? nativeSummary(handle) : "";
    }

    /**
     * Decodes all embedded (GLB/VRM) or external (PMX/Robin WebP/PNG/JPG/BMP/TGA) textures
     * using Android's hardware-accelerated BitmapFactory (+ pure-Java TGA fallback) and uploads to GL.
     * Pass flipY=true for Robin-in-C WebP textures (stored top-to-bottom while Robin UVs expect bottom-to-top).
     */
    public synchronized int uploadAllTextures(File modelDir, boolean flipY) {
        if (handle == 0L) return 0;
        int count = nativeTextureCount(handle);
        if (count <= 0) return 0;

        Map<String, File> fileIndex = new HashMap<>();
        if (modelDir != null && modelDir.isDirectory()) {
            indexFilesRecursive(modelDir, modelDir, fileIndex);
        }

        int uploaded = 0;
        for (int i = 0; i < count; i++) {
            boolean isSrgb = nativeTextureIsSrgb(handle, i);
            byte[] embedded = nativeTextureEmbedded(handle, i);
            Bitmap bmp = null;

            if (embedded != null && embedded.length > 0) {
                bmp = decodeBytesSafe(embedded);
            } else {
                String name = nativeTextureName(handle, i);
                if (name != null && !name.isEmpty()) {
                    File f = resolveTextureFile(modelDir, name, fileIndex);
                    if (f != null && f.isFile()) {
                        bmp = decodeFileSafe(f);
                    }
                }
            }

            if (bmp != null) {
                uploadBitmap(i, bmp, isSrgb, flipY);
                bmp.recycle();
                uploaded++;
            }
        }
        Log.i(TAG, "Uploaded " + uploaded + "/" + count + " textures (flipY=" + flipY + ")");
        return uploaded;
    }

    private void uploadBitmap(int idx, Bitmap src, boolean isSrgb, boolean flipY) {
        Bitmap bmp = src;
        if (bmp.getConfig() != Bitmap.Config.ARGB_8888) {
            bmp = bmp.copy(Bitmap.Config.ARGB_8888, false);
        }
        if (bmp == null) return;
        int w = bmp.getWidth();
        int h = bmp.getHeight();
        ByteBuffer bb = ByteBuffer.allocate(w * h * 4);
        bmp.copyPixelsToBuffer(bb);
        byte[] pixels = bb.array();
        if (flipY && h > 1) {
            int rowBytes = w * 4;
            byte[] rowTmp = new byte[rowBytes];
            for (int y = 0; y < h / 2; y++) {
                int top = y * rowBytes;
                int bot = (h - 1 - y) * rowBytes;
                System.arraycopy(pixels, top, rowTmp, 0, rowBytes);
                System.arraycopy(pixels, bot, pixels, top, rowBytes);
                System.arraycopy(rowTmp, 0, pixels, bot, rowBytes);
            }
        }
        nativeUploadTextureRgba(handle, idx, w, h, isSrgb, pixels);
        if (bmp != src) bmp.recycle();
    }

    private static Bitmap decodeBytesSafe(byte[] data) {
        BitmapFactory.Options bounds = new BitmapFactory.Options();
        bounds.inJustDecodeBounds = true;
        BitmapFactory.decodeByteArray(data, 0, data.length, bounds);
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return null;

        BitmapFactory.Options opts = new BitmapFactory.Options();
        opts.inSampleSize = computeSampleSize(bounds.outWidth, bounds.outHeight);
        opts.inPreferredConfig = Bitmap.Config.ARGB_8888;
        opts.inPremultiplied = false;
        return BitmapFactory.decodeByteArray(data, 0, data.length, opts);
    }

    private static Bitmap decodeFileSafe(File file) {
        String lower = file.getName().toLowerCase(Locale.ROOT);
        if (lower.endsWith(".tga")) {
            return decodeTga(file);
        }
        BitmapFactory.Options bounds = new BitmapFactory.Options();
        bounds.inJustDecodeBounds = true;
        BitmapFactory.decodeFile(file.getAbsolutePath(), bounds);
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) {
            return decodeTga(file);
        }
        BitmapFactory.Options opts = new BitmapFactory.Options();
        opts.inSampleSize = computeSampleSize(bounds.outWidth, bounds.outHeight);
        opts.inPreferredConfig = Bitmap.Config.ARGB_8888;
        opts.inPremultiplied = false;
        return BitmapFactory.decodeFile(file.getAbsolutePath(), opts);
    }

    private static int computeSampleSize(int w, int h) {
        int s = 1;
        while ((w / s) > MAX_TEX_DIM || (h / s) > MAX_TEX_DIM) s *= 2;
        return s;
    }

    private static void indexFilesRecursive(File root, File cur, Map<String, File> map) {
        File[] list = cur.listFiles();
        if (list == null) return;
        String rootPath = root.getAbsolutePath();
        for (File f : list) {
            if (f.isDirectory()) {
                indexFilesRecursive(root, f, map);
            } else {
                String rel = f.getAbsolutePath();
                if (rel.startsWith(rootPath)) {
                    rel = rel.substring(rootPath.length());
                    if (rel.startsWith("/")) rel = rel.substring(1);
                }
                String normRel = rel.replace('\\', '/').toLowerCase(Locale.ROOT);
                map.put(normRel, f);
                String base = f.getName().toLowerCase(Locale.ROOT);
                if (!map.containsKey(base)) map.put(base, f);
                int dot = base.lastIndexOf('.');
                if (dot > 0) {
                    String stem = base.substring(0, dot);
                    if (!map.containsKey("stem:" + stem)) map.put("stem:" + stem, f);
                }
            }
        }
    }

    private static File resolveTextureFile(File dir, String rawName, Map<String, File> idx) {
        if (dir == null || rawName == null) return null;
        String norm = rawName.replace('\\', '/');
        while (norm.startsWith("./")) norm = norm.substring(2);
        while (norm.startsWith("/")) norm = norm.substring(1);

        File direct = new File(dir, norm);
        if (direct.isFile()) return direct;

        String lower = norm.toLowerCase(Locale.ROOT);
        File f = idx.get(lower);
        if (f != null) return f;

        /* Robin-in-C pack references textures/*.rtex while web/mobile packs use *.webp or *.png */
        if (lower.endsWith(".rtex")) {
            String baseNoExt = lower.substring(0, lower.length() - 5);
            String[] exts = {".webp", ".png", ".jpg", ".jpeg"};
            for (String e : exts) {
                f = idx.get(baseNoExt + e);
                if (f != null) return f;
            }
        }

        int slash = lower.lastIndexOf('/');
        String base = slash >= 0 ? lower.substring(slash + 1) : lower;
        f = idx.get(base);
        if (f != null) return f;

        int dot = base.lastIndexOf('.');
        String stem = dot > 0 ? base.substring(0, dot) : base;
        return idx.get("stem:" + stem);
    }

    /** Minimal pure-Java uncompressed/RLE 24/32-bit TGA decoder for legacy MMD PMX textures. */
    private static Bitmap decodeTga(File file) {
        try (FileInputStream fis = new FileInputStream(file)) {
            byte[] data = new byte[(int) Math.min(file.length(), 32 * 1024 * 1024)];
            int read = 0;
            while (read < data.length) {
                int r = fis.read(data, read, data.length - read);
                if (r <= 0) break;
                read += r;
            }
            if (read < 18) return null;
            int idLen = data[0] & 0xFF;
            int imgType = data[2] & 0xFF;
            if (imgType != 2 && imgType != 10) return null;
            int w = (data[12] & 0xFF) | ((data[13] & 0xFF) << 8);
            int h = (data[14] & 0xFF) | ((data[15] & 0xFF) << 8);
            int bpp = data[16] & 0xFF;
            int desc = data[17] & 0xFF;
            if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || (bpp != 24 && bpp != 32)) return null;
            int bytesPerPx = bpp / 8;
            boolean topDown = (desc & 0x20) != 0;

            int[] pixels = new int[w * h];
            int pos = 18 + idLen;
            int pxIdx = 0;
            int total = w * h;
            if (imgType == 2) {
                while (pxIdx < total && pos + bytesPerPx <= read) {
                    int b = data[pos] & 0xFF;
                    int g = data[pos + 1] & 0xFF;
                    int r = data[pos + 2] & 0xFF;
                    int a = bytesPerPx == 4 ? (data[pos + 3] & 0xFF) : 255;
                    pos += bytesPerPx;
                    int row = pxIdx / w;
                    int col = pxIdx % w;
                    int dstRow = topDown ? row : (h - 1 - row);
                    pixels[dstRow * w + col] = (a << 24) | (r << 16) | (g << 8) | b;
                    pxIdx++;
                }
            } else {
                while (pxIdx < total && pos < read) {
                    int hdr = data[pos++] & 0xFF;
                    int cnt = (hdr & 0x7F) + 1;
                    if ((hdr & 0x80) != 0) {
                        if (pos + bytesPerPx > read) break;
                        int b = data[pos] & 0xFF, g = data[pos + 1] & 0xFF, r = data[pos + 2] & 0xFF;
                        int a = bytesPerPx == 4 ? (data[pos + 3] & 0xFF) : 255;
                        pos += bytesPerPx;
                        int argb = (a << 24) | (r << 16) | (g << 8) | b;
                        for (int k = 0; k < cnt && pxIdx < total; k++, pxIdx++) {
                            int row = pxIdx / w, col = pxIdx % w;
                            pixels[(topDown ? row : (h - 1 - row)) * w + col] = argb;
                        }
                    } else {
                        for (int k = 0; k < cnt && pxIdx < total && pos + bytesPerPx <= read; k++, pxIdx++) {
                            int b = data[pos] & 0xFF, g = data[pos + 1] & 0xFF, r = data[pos + 2] & 0xFF;
                            int a = bytesPerPx == 4 ? (data[pos + 3] & 0xFF) : 255;
                            pos += bytesPerPx;
                            int row = pxIdx / w, col = pxIdx % w;
                            pixels[(topDown ? row : (h - 1 - row)) * w + col] = (a << 24) | (r << 16) | (g << 8) | b;
                        }
                    }
                }
            }
            return Bitmap.createBitmap(pixels, w, h, Bitmap.Config.ARGB_8888);
        } catch (Throwable t) {
            return null;
        }
    }

    /* Native JNI methods */
    private static native long nativeCreate();
    private static native void nativeDestroy(long h);
    private static native String nativeLoadDemo(long h);
    private static native String nativeLoadGlbVrm(long h, String path);
    private static native String nativeLoadPmx(long h, String path);
    private static native String nativeLoadRobinPack(long h, String packPath, String lookSidePath);
    private static native String nativeGlInit(long h, int w, int hgt, int tier);
    private static native void nativeGlResize(long h, int w, int hgt);
    private static native void nativeGlRelease(long h);
    private static native void nativeStepRender(long h, double dt);
    private static native int nativeTextureCount(long h);
    private static native String nativeTextureName(long h, int idx);
    private static native boolean nativeTextureIsSrgb(long h, int idx);
    private static native byte[] nativeTextureEmbedded(long h, int idx);
    private static native void nativeUploadTextureRgba(long h, int idx, int w, int hgt, boolean srgb, byte[] rgba);
    private static native void nativeOrbit(long h, float dx, float dy);
    private static native void nativePan(long h, float dx, float dy);
    private static native void nativeZoom(long h, float delta);
    private static native void nativePreset(long h, int preset);
    private static native void nativeTriggerMood(long h, int mood);
    private static native void nativeTriggerGesture(long h, int g);
    private static native void nativeTapReact(long h);
    private static native void nativeSetGyro(long h, float gx, float gy);
    private static native void nativeSetLook(long h, float yaw, float pitch);
    private static native void nativeSetOptions(long h, int bg, boolean floor, boolean outline,
                                                boolean physics, boolean blink, boolean look);
    private static native String nativeSummary(long h);
}
