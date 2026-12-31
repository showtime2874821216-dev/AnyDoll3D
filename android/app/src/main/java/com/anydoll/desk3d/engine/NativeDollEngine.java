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
 * Pure-JNI wrapper around libanydoll_core.so (v2.0.0: Robin-in-C ZZZ Native + Universal VRM/GLB/PMX/VMD Engine).
 */
public final class NativeDollEngine {
    private static final String TAG = "AnyDoll3D";
    private static final int MAX_TEX_DIM = 4096;

    public static final int MODE_NONE = 0;
    public static final int MODE_UNIVERSAL = 1;
    public static final int MODE_ROBIN_PACK = 2;

    public static final int ZONE_NONE = 0;
    public static final int ZONE_HEAD = 1;
    public static final int ZONE_FACE = 2;
    public static final int ZONE_TORSO = 3;
    public static final int ZONE_HAND = 4;
    public static final int ZONE_LEGS = 5;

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

    public synchronized String loadVmd(String vmdPath) {
        return handle != 0L ? nativeLoadVmd(handle, vmdPath) : "engine destroyed";
    }

    public synchronized boolean loadMotionLib(String umoPath) {
        return handle != 0L && umoPath != null && !umoPath.isEmpty() && nativeLoadMotionLib(handle, umoPath);
    }

    public synchronized void stopVmd() {
        if (handle != 0L) nativeStopVmd(handle);
    }

    public synchronized boolean hasVmd() {
        return handle != 0L && nativeHasVmd(handle);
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

    public synchronized float[] getCamera() {
        if (handle == 0L) return new float[5];
        float[] c = nativeGetCamera(handle);
        return (c != null && c.length == 5) ? c : new float[5];
    }

    public synchronized void setCamera(float yaw, float pitch, float zoom, float panX, float panY) {
        if (handle != 0L) nativeSetCamera(handle, yaw, pitch, zoom, panX, panY);
    }

    public synchronized int touchAt(float normX, float normY) {
        return handle != 0L ? nativeTouchAt(handle, normX, normY) : ZONE_NONE;
    }

    public synchronized void swipeImpulse(float dx, float dy) {
        if (handle != 0L) nativeSwipeImpulse(handle, dx, dy);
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

    public synchronized void setActionPreset(int preset, boolean loop) {
        if (handle != 0L) nativeSetActionPreset(handle, preset, loop);
    }

    public synchronized int getClipCount() {
        return handle != 0L ? nativeClipCount(handle) : 0;
    }

    public synchronized String getClipName(int idx) {
        return handle != 0L ? nativeClipName(handle, idx) : "";
    }

    public synchronized int getFaceCount() {
        return handle != 0L ? nativeFaceCount(handle) : 0;
    }

    public synchronized String getFaceName(int idx) {
        return handle != 0L ? nativeFaceName(handle, idx) : "";
    }

    public synchronized void playFace(int idx) {
        if (handle != 0L) nativePlayFace(handle, idx);
    }

    public synchronized void setPaused(boolean paused) {
        if (handle != 0L) nativeSetPaused(handle, paused);
    }

    public synchronized void setManualBone(int slot, float yaw, float pitch, float roll) {
        if (handle != 0L) nativeSetManualBone(handle, slot, yaw, pitch, roll);
    }

    public synchronized void setManualExpr(int slot, float weight) {
        if (handle != 0L) nativeSetManualExpr(handle, slot, weight);
    }

    /* v3.9.90 Granular Facial/Eye Gaze, Single-Hand 30-Finger, Single-Foot Toe & L/R Mirror */
    public static final int SIDE_LEFT  = 0;
    public static final int SIDE_RIGHT = 1;
    public static final int SIDE_BOTH  = 2;

    public static final int MIRROR_BODY  = 1;
    public static final int MIRROR_HANDS = 2;
    public static final int MIRROR_TOES  = 4;
    public static final int MIRROR_FACE  = 8;
    public static final int MIRROR_ALL   = 15;

    public synchronized float getManualExpr(int slot) {
        return handle != 0L ? nativeGetManualExpr(handle, slot) : 0.0f;
    }
    public synchronized void resetManualExpr() {
        if (handle != 0L) nativeResetManualExpr(handle);
    }
    public synchronized void setEyeGaze(boolean lock, float yawNorm, float pitchNorm, float headFollow, float converge) {
        if (handle != 0L) nativeSetEyeGaze(handle, lock, yawNorm, pitchNorm, headFollow, converge);
    }
    public synchronized float[] getEyeGaze() {
        if (handle == 0L) return new float[5];
        float[] gz = nativeGetEyeGaze(handle);
        return (gz != null && gz.length == 5) ? gz : new float[5];
    }
    public synchronized void setHandPreset(int side, int presetId) {
        if (handle != 0L) nativeSetHandPreset(handle, side, presetId);
    }
    public synchronized void setHandGrip(int side, float grip, float spread) {
        if (handle != 0L) nativeSetHandGrip(handle, side, grip, spread);
    }
    public synchronized void setFinger(int side, int fingerIdx, float curl, float spread) {
        if (handle != 0L) nativeSetFinger(handle, side, fingerIdx, curl, spread);
    }
    public synchronized void setWrist(int side, float pitchRad, float yawRad, float rollRad) {
        if (handle != 0L) nativeSetWrist(handle, side, pitchRad, yawRad, rollRad);
    }
    public synchronized float[] getHandState(int side) {
        if (handle == 0L) return new float[14];
        float[] st = nativeGetHandState(handle, side);
        return (st != null && st.length == 14) ? st : new float[14];
    }
    public synchronized void resetHand(int side) {
        if (handle != 0L) nativeResetHand(handle, side);
    }
    public synchronized void setToePreset(int side, int presetId) {
        if (handle != 0L) nativeSetToePreset(handle, side, presetId);
    }
    public synchronized void setToe(int side, float curl, float spread, float bigToeCurl, float ballPitch) {
        if (handle != 0L) nativeSetToe(handle, side, curl, spread, bigToeCurl, ballPitch);
    }
    public synchronized float[] getToeState(int side) {
        if (handle == 0L) return new float[5];
        float[] st = nativeGetToeState(handle, side);
        return (st != null && st.length == 5) ? st : new float[5];
    }
    public synchronized void resetToe(int side) {
        if (handle != 0L) nativeResetToe(handle, side);
    }
    public synchronized void mirrorPose(int scopeMask) {
        if (handle != 0L) nativeMirrorPose(handle, scopeMask);
    }

    public synchronized void setManualHipsY(float y) {
        if (handle != 0L) nativeSetManualHipsY(handle, y);
    }

    public synchronized void setPoseLock(boolean lock) {
        if (handle != 0L) nativeSetPoseLock(handle, lock);
    }

    public synchronized void resetManual() {
        if (handle != 0L) nativeResetManual(handle);
    }

    public synchronized void setQuality(int level, float sharpen) {
        if (handle != 0L) nativeSetQuality(handle, level, sharpen);
    }

    public synchronized void setStudioLighting(float azimDeg, float elevDeg, float temp, float bloom, float dof) {
        if (handle != 0L) nativeSetStudioLighting(handle, azimDeg, elevDeg, temp, bloom, dof);
    }

    public synchronized float[] getStudioLighting() {
        if (handle == 0L) return new float[]{28f, 32f, 0f, 0.18f, 0f};
        float[] st = nativeGetStudioLighting(handle);
        return (st != null && st.length == 5) ? st : new float[]{28f, 32f, 0f, 0.18f, 0f};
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

    public synchronized float[] getPoseHandles() {
        return handle != 0L ? nativeGetPoseHandles(handle) : null;
    }
    public static final int DETAIL_FINGERS = 1;
    public static final int DETAIL_TOES    = 2;
    public synchronized float[] getDetailHandles(int group) {
        return handle != 0L ? nativeGetDetailHandles(handle, group) : null;
    }

    public synchronized float[] getGizmoAxes(int handleId) {
        return handle != 0L ? nativeGetGizmoAxes(handle, handleId) : null;
    }

    public synchronized void transformHandle(int handleId, int toolMode, int axis,
                                             float nx, float ny, float dx, float dy) {
        if (handle != 0L) nativeTransformHandle(handle, handleId, toolMode, axis, nx, ny, dx, dy);
    }

    public synchronized void dragHandle(int handleId, float nx, float ny, float dx, float dy) {
        if (handle != 0L) nativeDragHandle(handle, handleId, nx, ny, dx, dy);
    }

    public synchronized void twistHandle(int handleId, float rollRad) {
        if (handle != 0L) nativeTwistHandle(handle, handleId, rollRad);
    }

    public synchronized void clearDirectPose() {
        if (handle != 0L) nativeClearDirectPose(handle);
    }

    public synchronized float[] exportPose() {
        return handle != 0L ? nativeExportPose(handle) : null;
    }

    public synchronized boolean importPose(float[] data) {
        return handle != 0L && data != null && nativeImportPose(handle, data);
    }

    /* Custom Looping Keyframe Animation Studio (.adanim JSON) */
    public synchronized void animClear() {
        if (handle != 0L) nativeAnimClear(handle);
    }
    public synchronized int animCaptureKey(float timeSec, int easing) {
        return handle != 0L ? nativeAnimCaptureKey(handle, timeSec, easing) : -1;
    }
    public synchronized boolean animDeleteKey(int idx) {
        return handle != 0L && nativeAnimDeleteKey(handle, idx);
    }
    public synchronized int animDupKey(int srcIdx, float dstTimeSec) {
        return handle != 0L ? nativeAnimDupKey(handle, srcIdx, dstTimeSec) : -1;
    }
    public synchronized float[] animGetKeyTimes() {
        return handle != 0L ? nativeAnimGetKeyTimes(handle) : new float[0];
    }
    public synchronized void animSeek(float timeSec) {
        if (handle != 0L) nativeAnimSeek(handle, timeSec);
    }
    public synchronized void animSetPlayback(boolean active, boolean playing, int loopMode, float durationSec, float speed) {
        if (handle != 0L) nativeAnimSetPlayback(handle, active, playing, loopMode, durationSec, speed);
    }
    public synchronized float[] animGetState() {
        if (handle == 0L) return new float[6];
        float[] st = nativeAnimGetState(handle);
        return (st != null && st.length == 6) ? st : new float[6];
    }
    public synchronized String animSaveJson(String name) {
        return handle != 0L ? nativeAnimSaveJson(handle, name != null ? name : "Custom Loop") : null;
    }
    public synchronized boolean animLoadJson(String json) {
        return handle != 0L && json != null && !json.isEmpty() && nativeAnimLoadJson(handle, json);
    }
    public synchronized boolean animLoadPreset(int presetId) {
        return handle != 0 && nativeAnimLoadPreset(handle, presetId);
    }

    public synchronized int tearStocking(float nx, float ny, float dx, float dy) {
        return handle != 0 ? nativeTearStocking(handle, nx, ny, dx, dy) : 0;
    }
    public synchronized void clearStockingTears() {
        if (handle != 0) nativeClearStockingTears(handle);
    }
    public synchronized void presetStockingTears(int preset) {
        if (handle != 0) nativePresetStockingTears(handle, preset);
    }
    public synchronized int getStockingTearCount() {
        return handle != 0 ? nativeStockingTearCount(handle) : 0;
    }
    public synchronized void setStockingPhysics(float stiffness, float toughness, float runTendency,
                                                float tension, float adhesion, boolean pullWrinkles) {
        if (handle != 0) nativeSetStockingPhysics(handle, stiffness, toughness, runTendency, tension, adhesion, pullWrinkles);
    }
    public synchronized int stockingGrabBegin(float nx, float ny) {
        return handle != 0 ? nativeStockingGrabBegin(handle, nx, ny) : 0;
    }
    public synchronized int stockingGrabMove(float nx, float ny) {
        return handle != 0 ? nativeStockingGrabMove(handle, nx, ny) : 0;
    }
    public synchronized void stockingGrabEnd() {
        if (handle != 0) nativeStockingGrabEnd(handle);
    }
    public synchronized void setStockingLiquid(float flow, float spread, float viscosity,
                                               float surfaceTension, float absorption, float evaporation,
                                               float r, float g, float b, float opacity) {
        if (handle != 0) nativeSetStockingLiquid(handle, flow, spread, viscosity,
                surfaceTension, absorption, evaporation, r, g, b, opacity);
    }
    public synchronized int stockingSplashAt(float nx, float ny) {
        return handle != 0 ? nativeStockingSplashAt(handle, nx, ny) : 0;
    }
    public synchronized void stockingSplashDemo() {
        if (handle != 0) nativeStockingSplashDemo(handle);
    }
    public synchronized void stockingDryAll() {
        if (handle != 0) nativeStockingDryAll(handle);
    }
    public synchronized float getStockingWetMl() {
        return handle != 0 ? nativeStockingWetMl(handle) : 0f;
    }

    public synchronized void setStockingLiquidModes(boolean rainEnabled, boolean slowMo) {
        if (handle != 0) nativeSetStockingLiquidModes(handle, rainEnabled ? 1 : 0, slowMo ? 1 : 0);
    }

    public synchronized int getStockingActiveDrops() {
        return handle != 0 ? nativeStockingActiveDrops(handle) : 0;
    }
    public synchronized int holdBegin(float nx, float ny) {
        return handle != 0 ? nativeHoldBegin(handle, nx, ny) : 0;
    }
    public synchronized int holdMove(float nx, float ny) {
        return handle != 0 ? nativeHoldMove(handle, nx, ny) : 0;
    }
    public synchronized void holdEnd() {
        if (handle != 0) nativeHoldEnd(handle);
    }
    public synchronized int peelDrag(float nx, float ny, float dx, float dy) {
        return handle != 0 ? nativePeelDrag(handle, nx, ny, dx, dy) : 0;
    }
    public synchronized void setStocking(boolean enabled, float r, float g, float b,
                                         float denier, int style, float leftLvl, float rightLvl) {
        if (handle != 0) nativeSetStocking(handle, enabled, r, g, b, denier, style, leftLvl, rightLvl);
    }
    public synchronized float[] getStocking() {
        return handle != 0 ? nativeGetStocking(handle) : new float[8];
    }
    public synchronized void setGarmentPeel(float outerPeel, float skirtPeel) {
        if (handle != 0) nativeSetGarmentPeel(handle, outerPeel, skirtPeel);
    }
    public synchronized float[] getGarmentPeel() {
        return handle != 0 ? nativeGetGarmentPeel(handle) : new float[2];
    }
    public synchronized int grabDrag(float nx, float ny, float dx, float dy) {
        return handle != 0L ? nativeGrabDrag(handle, nx, ny, dx, dy) : 0;
    }

    public synchronized int getPartCount() {
        return handle != 0L ? nativePartCount(handle) : 0;
    }

    public synchronized String getPartName(int idx) {
        return handle != 0L ? nativePartName(handle, idx) : "";
    }

    public synchronized boolean isPartVisible(int idx) {
        return handle == 0L || nativePartVisible(handle, idx);
    }

    public synchronized void setPartVisible(int idx, boolean visible) {
        if (handle != 0L) nativeSetPartVisible(handle, idx, visible);
    }

    public synchronized void resetParts() {
        if (handle != 0L) nativeResetParts(handle);
    }

    public synchronized int getMode() {
        return handle != 0L ? nativeMode(handle) : MODE_NONE;
    }

    public synchronized String getSummary() {
        return handle != 0L ? nativeSummary(handle) : "";
    }

    /**
     * Decodes all embedded (GLB/VRM) or external (PMX/Robin WebP/PNG/JPG/BMP/TGA) textures
     * using Android's hardware-accelerated BitmapFactory (+ pure-Java TGA fallback) and uploads to GL.
     */
    public synchronized int uploadAllTextures(File modelDir, boolean flipY) {
        if (handle == 0L) return 0;
        int count = nativeTextureCount(handle);
        if (count <= 0) return 0;

        Map<String, File> fileIndex = new HashMap<>();
        if (modelDir != null && modelDir.isDirectory()) {
            File scanRoot = modelDir;
            File p1 = modelDir.getParentFile();
            if (p1 != null && p1.getParentFile() != null && "models".equals(p1.getParentFile().getName())) {
                scanRoot = p1;
            }
            indexFilesRecursive(scanRoot, scanRoot, fileIndex);
            if (scanRoot != modelDir) {
                indexFilesRecursive(modelDir, modelDir, fileIndex);
            }
        }

        int uploaded = 0;
        int missing = 0;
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
                        if (bmp == null) {
                            Log.w(TAG, "Texture decode failed for #" + i + " (" + name + ") -> " + f.getAbsolutePath());
                        }
                    } else {
                        missing++;
                        if (missing <= 12) {
                            Log.w(TAG, "Texture not found #" + i + ": " + name + " (dir=" + modelDir + ")");
                        }
                    }
                }
            }

            if (bmp != null) {
                uploadBitmap(i, bmp, isSrgb, flipY);
                bmp.recycle();
                uploaded++;
            }
        }
        Log.i(TAG, "Uploaded " + uploaded + "/" + count + " textures (missing=" + missing + ", flipY=" + flipY + ")");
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
        Bitmap bmp = BitmapFactory.decodeByteArray(data, 0, data.length, opts);
        if (bmp == null) {
            opts.inPremultiplied = true;
            bmp = BitmapFactory.decodeByteArray(data, 0, data.length, opts);
        }
        return bmp;
    }

    private static Bitmap decodeFileSafe(File file) {
        String lower = file.getName().toLowerCase(Locale.ROOT);
        if (lower.endsWith(".tga")) return decodeTga(file);
        BitmapFactory.Options bounds = new BitmapFactory.Options();
        bounds.inJustDecodeBounds = true;
        BitmapFactory.decodeFile(file.getAbsolutePath(), bounds);
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return decodeTga(file);
        BitmapFactory.Options opts = new BitmapFactory.Options();
        opts.inSampleSize = computeSampleSize(bounds.outWidth, bounds.outHeight);
        opts.inPreferredConfig = Bitmap.Config.ARGB_8888;
        opts.inPremultiplied = false;
        Bitmap bmp = BitmapFactory.decodeFile(file.getAbsolutePath(), opts);
        if (bmp == null) {
            opts.inPremultiplied = true;
            bmp = BitmapFactory.decodeFile(file.getAbsolutePath(), opts);
        }
        return bmp != null ? bmp : decodeTga(file);
    }

    private static int computeSampleSize(int w, int h) {
        int s = 1;
        while ((w / s) > MAX_TEX_DIM || (h / s) > MAX_TEX_DIM) s *= 2;
        return s;
    }

    private static String normTexKey(String s) {
        if (s == null) return "";
        String t = java.text.Normalizer.normalize(s.trim(), java.text.Normalizer.Form.NFC);
        t = t.replace('\\', '/').replace('／', '/');
        while (t.contains("//")) t = t.replace("//", "/");
        return t.toLowerCase(Locale.ROOT);
    }

    private static boolean isBetterTexCandidate(File cand, File existing) {
        if (existing == null) return true;
        String cp = cand.getAbsolutePath().toLowerCase(Locale.ROOT);
        String ep = existing.getAbsolutePath().toLowerCase(Locale.ROOT);
        boolean cTex = cp.contains("/tex/") || cp.contains("/texture");
        boolean eTex = ep.contains("/tex/") || ep.contains("/texture");
        if (cTex && !eTex) return true;
        boolean cAux = cp.contains("/sph/") || cp.contains("/toon/");
        boolean eAux = ep.contains("/sph/") || ep.contains("/toon/");
        if (!cAux && eAux) return true;
        return false;
    }

    private static void putTexKey(Map<String, File> map, String key, File f, boolean overwrite) {
        if (key == null || key.isEmpty()) return;
        File prev = map.get(key);
        if (overwrite || prev == null || isBetterTexCandidate(f, prev)) {
            map.put(key, f);
        }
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
                String normRel = normTexKey(rel);
                putTexKey(map, normRel, f, true);
                /* Index every trailing sub-path (e.g. "wrapper/tex/body.png" -> also "tex/body.png" and "body.png") */
                int sl = normRel.indexOf('/');
                while (sl >= 0 && sl + 1 < normRel.length()) {
                    String sub = normRel.substring(sl + 1);
                    putTexKey(map, sub, f, false);
                    int dotSub = sub.lastIndexOf('.');
                    if (dotSub > 0) {
                        putTexKey(map, "noext:" + sub.substring(0, dotSub), f, false);
                    }
                    sl = normRel.indexOf('/', sl + 1);
                }
                int dotRel = normRel.lastIndexOf('.');
                if (dotRel > 0) {
                    putTexKey(map, "noext:" + normRel.substring(0, dotRel), f, false);
                }
                String base = normTexKey(f.getName());
                putTexKey(map, base, f, false);
                int dot = base.lastIndexOf('.');
                if (dot > 0) {
                    putTexKey(map, "stem:" + base.substring(0, dot), f, false);
                }
            }
        }
    }

    private static File resolveTextureFile(File dir, String rawName, Map<String, File> idx) {
        if (dir == null || rawName == null) return null;
        String norm = rawName.trim().replace('\\', '/').replace('／', '/');
        /* Strip Windows drive letter (e.g. C:/...) if present */
        if (norm.length() >= 2 && norm.charAt(1) == ':') norm = norm.substring(2);
        while (norm.startsWith("./") || norm.startsWith("../") || norm.startsWith("/")) {
            if (norm.startsWith("../")) norm = norm.substring(3);
            else if (norm.startsWith("./")) norm = norm.substring(2);
            else norm = norm.substring(1);
        }

        File direct = new File(dir, norm);
        if (direct.isFile()) return direct;

        String lower = normTexKey(norm);
        File f = idx.get(lower);
        if (f != null) return f;

        /* Try matching trailing sub-paths of rawName (handles absolute/nested PMX paths) */
        int sl = lower.indexOf('/');
        while (sl >= 0 && sl + 1 < lower.length()) {
            String sub = lower.substring(sl + 1);
            f = idx.get(sub);
            if (f != null) return f;
            int dotSub = sub.lastIndexOf('.');
            if (dotSub > 0) {
                f = idx.get("noext:" + sub.substring(0, dotSub));
                if (f != null) return f;
            }
            sl = lower.indexOf('/', sl + 1);
        }

        int dotLower = lower.lastIndexOf('.');
        if (dotLower > 0) {
            f = idx.get("noext:" + lower.substring(0, dotLower));
            if (f != null) return f;
        }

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
            if (imgType != 2 && imgType != 3 && imgType != 10 && imgType != 11) return null;
            int w = (data[12] & 0xFF) | ((data[13] & 0xFF) << 8);
            int h = (data[14] & 0xFF) | ((data[15] & 0xFF) << 8);
            int bpp = data[16] & 0xFF;
            int desc = data[17] & 0xFF;
            boolean gray = (imgType == 3 || imgType == 11);
            if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return null;
            if (gray ? (bpp != 8) : (bpp != 24 && bpp != 32)) return null;
            int bytesPerPx = bpp / 8;
            boolean topDown = (desc & 0x20) != 0;

            int[] pixels = new int[w * h];
            int pos = 18 + idLen;
            int pxIdx = 0;
            int total = w * h;
            if (imgType == 2 || imgType == 3) {
                while (pxIdx < total && pos + bytesPerPx <= read) {
                    int argb;
                    if (gray) {
                        int v = data[pos] & 0xFF;
                        argb = (255 << 24) | (v << 16) | (v << 8) | v;
                    } else {
                        int b = data[pos] & 0xFF, g = data[pos + 1] & 0xFF, r = data[pos + 2] & 0xFF;
                        int a = bytesPerPx == 4 ? (data[pos + 3] & 0xFF) : 255;
                        argb = (a << 24) | (r << 16) | (g << 8) | b;
                    }
                    pos += bytesPerPx;
                    int row = pxIdx / w, col = pxIdx % w;
                    pixels[(topDown ? row : (h - 1 - row)) * w + col] = argb;
                    pxIdx++;
                }
            } else {
                while (pxIdx < total && pos < read) {
                    int hdr = data[pos++] & 0xFF;
                    int cnt = (hdr & 0x7F) + 1;
                    if ((hdr & 0x80) != 0) {
                        if (pos + bytesPerPx > read) break;
                        int argb;
                        if (gray) {
                            int v = data[pos] & 0xFF;
                            argb = (255 << 24) | (v << 16) | (v << 8) | v;
                        } else {
                            int b = data[pos] & 0xFF, g = data[pos + 1] & 0xFF, r = data[pos + 2] & 0xFF;
                            int a = bytesPerPx == 4 ? (data[pos + 3] & 0xFF) : 255;
                            argb = (a << 24) | (r << 16) | (g << 8) | b;
                        }
                        pos += bytesPerPx;
                        for (int k = 0; k < cnt && pxIdx < total; k++, pxIdx++) {
                            int row = pxIdx / w, col = pxIdx % w;
                            pixels[(topDown ? row : (h - 1 - row)) * w + col] = argb;
                        }
                    } else {
                        for (int k = 0; k < cnt && pxIdx < total && pos + bytesPerPx <= read; k++, pxIdx++) {
                            int argb;
                            if (gray) {
                                int v = data[pos] & 0xFF;
                                argb = (255 << 24) | (v << 16) | (v << 8) | v;
                            } else {
                                int b = data[pos] & 0xFF, g = data[pos + 1] & 0xFF, r = data[pos + 2] & 0xFF;
                                int a = bytesPerPx == 4 ? (data[pos + 3] & 0xFF) : 255;
                                argb = (a << 24) | (r << 16) | (g << 8) | b;
                            }
                            pos += bytesPerPx;
                            int row = pxIdx / w, col = pxIdx % w;
                            pixels[(topDown ? row : (h - 1 - row)) * w + col] = argb;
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
    private static native String nativeLoadVmd(long h, String vmdPath);
    private static native boolean nativeLoadMotionLib(long h, String umoPath);
    private static native void nativeStopVmd(long h);
    private static native boolean nativeHasVmd(long h);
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
    private static native float[] nativeGetCamera(long h);
    private static native void nativeSetCamera(long h, float yaw, float pitch, float zoom, float panX, float panY);
    private static native int nativeTouchAt(long h, float nx, float ny);
    private static native void nativeSwipeImpulse(long h, float dx, float dy);
    private static native void nativeTriggerMood(long h, int mood);
    private static native void nativeTriggerGesture(long h, int g);
    private static native void nativeTapReact(long h);
    private static native void nativeSetActionPreset(long h, int preset, boolean loop);
    private static native int nativeClipCount(long h);
    private static native String nativeClipName(long h, int idx);
    private static native int nativeFaceCount(long h);
    private static native String nativeFaceName(long h, int idx);
    private static native void nativePlayFace(long h, int idx);
    private static native void nativeSetPaused(long h, boolean paused);
    private static native void nativeSetManualBone(long h, int slot, float yaw, float pitch, float roll);
    private static native void nativeSetManualExpr(long h, int slot, float weight);
    private static native void nativeSetManualHipsY(long h, float y);
    private static native void nativeSetPoseLock(long h, boolean lock);
    private static native void nativeResetManual(long h);
    private static native void nativeSetQuality(long h, int level, float sharpen);
    private static native void nativeSetGyro(long h, float gx, float gy);
    private static native void nativeSetLook(long h, float yaw, float pitch);
    private static native void nativeSetOptions(long h, int bg, boolean floor, boolean outline,
                                                boolean physics, boolean blink, boolean look);
    private static native float[] nativeGetPoseHandles(long h);
    private static native float[] nativeGetDetailHandles(long h, int group);
    private static native float[] nativeGetGizmoAxes(long h, int hid);
    private static native void nativeTransformHandle(long h, int hid, int toolMode, int axis,
                                                     float nx, float ny, float dx, float dy);
    private static native void nativeDragHandle(long h, int hid, float nx, float ny, float dx, float dy);
    private static native void nativeTwistHandle(long h, int hid, float roll);
    private static native void nativeClearDirectPose(long h);
    private static native float[] nativeExportPose(long h);
    private static native boolean nativeImportPose(long h, float[] data);
    private static native int nativeTearStocking(long h, float nx, float ny, float dx, float dy);
    private static native void nativeClearStockingTears(long h);
    private static native void nativePresetStockingTears(long h, int preset);
    private static native int nativeStockingTearCount(long h);
    private static native void nativeSetStockingPhysics(long h, float stiffness, float toughness,
                                                        float runTendency, float tension,
                                                        float adhesion, boolean pullWrinkles);
    private static native int nativeStockingGrabBegin(long h, float nx, float ny);
    private static native int nativeStockingGrabMove(long h, float nx, float ny);
    private static native void nativeStockingGrabEnd(long h);
    private static native void nativeSetStockingLiquid(long h, float flow, float spread, float viscosity,
                                                       float surfaceTension, float absorption, float evaporation,
                                                       float r, float g, float b, float opacity);
    private static native int nativeStockingSplashAt(long h, float nx, float ny);
    private static native void nativeStockingSplashDemo(long h);
    private static native void nativeStockingDryAll(long h);
    private static native float nativeStockingWetMl(long h);
    private static native void nativeSetStockingLiquidModes(long h, int rainEnabled, int slowMo);
    private static native int nativeStockingActiveDrops(long h);
    private static native int nativeHoldBegin(long h, float nx, float ny);
    private static native int nativeHoldMove(long h, float nx, float ny);
    private static native void nativeHoldEnd(long h);
    private static native int nativePeelDrag(long h, float nx, float ny, float dx, float dy);
    private static native void nativeSetStocking(long h, boolean enabled, float r, float g, float b,
                                                 float denier, int style, float leftLvl, float rightLvl);
    private static native float[] nativeGetStocking(long h);
    private static native void nativeSetGarmentPeel(long h, float outerPeel, float skirtPeel);
    private static native float[] nativeGetGarmentPeel(long h);
    private static native int nativeGrabDrag(long h, float nx, float ny, float dx, float dy);
    private static native int nativePartCount(long h);
    private static native String nativePartName(long h, int idx);
    private static native boolean nativePartVisible(long h, int idx);
    private static native void nativeSetPartVisible(long h, int idx, boolean vis);
    private static native void nativeResetParts(long h);
    private static native void nativeAnimClear(long h);
    private static native int nativeAnimCaptureKey(long h, float timeSec, int easing);
    private static native boolean nativeAnimDeleteKey(long h, int idx);
    private static native int nativeAnimDupKey(long h, int srcIdx, float dstTimeSec);
    private static native float[] nativeAnimGetKeyTimes(long h);
    private static native void nativeAnimSeek(long h, float timeSec);
    private static native void nativeAnimSetPlayback(long h, boolean active, boolean playing,
                                                     int loopMode, float durationSec, float speed);
    private static native float[] nativeAnimGetState(long h);
    private static native String nativeAnimSaveJson(long h, String name);
    private static native boolean nativeAnimLoadJson(long h, String json);
    private static native boolean nativeAnimLoadPreset(long h, int presetId);
    private static native float nativeGetManualExpr(long h, int slot);
    private static native void nativeResetManualExpr(long h);
    private static native void nativeSetEyeGaze(long h, boolean lock, float yawNorm, float pitchNorm, float headFollow, float converge);
    private static native float[] nativeGetEyeGaze(long h);
    private static native void nativeSetHandPreset(long h, int side, int presetId);
    private static native void nativeSetHandGrip(long h, int side, float grip, float spread);
    private static native void nativeSetFinger(long h, int side, int fingerIdx, float curl, float spread);
    private static native void nativeSetWrist(long h, int side, float pitchRad, float yawRad, float rollRad);
    private static native float[] nativeGetHandState(long h, int side);
    private static native void nativeResetHand(long h, int side);
    private static native void nativeSetToePreset(long h, int side, int presetId);
    private static native void nativeSetToe(long h, int side, float curl, float spread, float bigToeCurl, float ballPitch);
    private static native float[] nativeGetToeState(long h, int side);
    private static native void nativeResetToe(long h, int side);
    private static native void nativeMirrorPose(long h, int scopeMask);
    private static native void nativeSetStudioLighting(long h, float azimDeg, float elevDeg,
                                                       float temp, float bloom, float dof);
    private static native float[] nativeGetStudioLighting(long h);
    private static native int nativeMode(long h);
    private static native String nativeSummary(long h);
}
