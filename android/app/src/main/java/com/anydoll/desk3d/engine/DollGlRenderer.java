package com.anydoll.desk3d.engine;

import android.content.Context;
import android.graphics.Bitmap;
import android.opengl.GLES30;
import android.opengl.GLSurfaceView;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

import com.anydoll.desk3d.model.ModelLibraryManager;
import com.anydoll.desk3d.model.ModelLibraryManager.ModelEntry;
import com.anydoll.desk3d.model.ModelLibraryManager.RenderOptions;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/**
 * OpenGL ES 3.0 GLSurfaceView.Renderer driving NativeDollEngine (v2.0.0) inside the interactive studio preview.
 */
public final class DollGlRenderer implements GLSurfaceView.Renderer {
    private static final String TAG = "AnyDollRenderer";

    public interface StatusListener {
        void onStatus(String summary, String error);
    }

    public interface CaptureCallback {
        void onCaptured(Bitmap bitmap);
    }

    private final Context appContext;
    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private final NativeDollEngine engine = new NativeDollEngine();

    private volatile StatusListener listener;
    private volatile CaptureCallback pendingCapture;
    private volatile ModelEntry activeEntry;
    private volatile ModelEntry pendingEntry;
    private volatile RenderOptions activeOptions;
    private volatile boolean optionsDirty = true;
    private volatile String pendingVmdPath = null;
    private volatile boolean stopVmdPending = false;

    private int viewW = 1080, viewH = 1920;
    private long lastNs = 0L;
    private boolean glReady = false;

    public DollGlRenderer(Context ctx) {
        this.appContext = ctx.getApplicationContext();
        String umo = ModelLibraryManager.ensureRobinMotionLib(appContext);
        if (umo != null && !umo.isEmpty()) this.engine.loadMotionLib(umo);
        this.activeEntry = ModelLibraryManager.getActiveModel(appContext);
        this.pendingEntry = this.activeEntry;
        this.activeOptions = ModelLibraryManager.loadOptions(appContext);
    }

    public void setStatusListener(StatusListener l) {
        this.listener = l;
    }

    public void requestCaptureBitmap(CaptureCallback cb) {
        this.pendingCapture = cb;
    }

    public void requestLoadModel(ModelEntry entry) {
        if (entry == null) return;
        this.pendingEntry = entry;
    }

    public void requestUpdateOptions(RenderOptions opts) {
        if (opts == null) return;
        this.activeOptions = opts;
        this.optionsDirty = true;
    }

    public void requestLoadVmd(String path) {
        if (path == null || path.isEmpty()) {
            this.stopVmdPending = true;
            this.pendingVmdPath = null;
        } else {
            this.pendingVmdPath = path;
            this.stopVmdPending = false;
        }
    }

    public void orbit(float dx, float dy) { engine.orbit(dx, dy); }
    public void pan(float dx, float dy) { engine.pan(dx, dy); }
    public void zoom(float delta) { engine.zoom(delta); }
    public void preset(int p) { engine.preset(p); }
    public float[] getCamera() { return engine.getCamera(); }
    public void setCamera(float yaw, float pitch, float zoom, float panX, float panY) {
        engine.setCamera(yaw, pitch, zoom, panX, panY);
    }
    public int touchAt(float nx, float ny) { return engine.touchAt(nx, ny); }
    public void swipeImpulse(float dx, float dy) { engine.swipeImpulse(dx, dy); }
    public void triggerMood(int m) { engine.triggerMood(m); }
    public void triggerGesture(int g) { engine.triggerGesture(g); }
    public void tapReact() { engine.tapReact(); }
    public void setActionPreset(int preset, boolean loop) { engine.setActionPreset(preset, loop); }
    public int getClipCount() { return engine.getClipCount(); }
    public String getClipName(int idx) { return engine.getClipName(idx); }
    public int getFaceCount() { return engine.getFaceCount(); }
    public String getFaceName(int idx) { return engine.getFaceName(idx); }
    public void playFace(int idx) { engine.playFace(idx); }
    public void setPaused(boolean paused) { engine.setPaused(paused); }
    public int getMode() { return engine.getMode(); }
    public boolean hasVmd() { return engine.hasVmd(); }
    public void setManualBone(int slot, float yaw, float pitch, float roll) { engine.setManualBone(slot, yaw, pitch, roll); }
    public void setManualExpr(int slot, float weight) { engine.setManualExpr(slot, weight); }
    public void setManualHipsY(float y) { engine.setManualHipsY(y); }
    public void setPoseLock(boolean lock) { engine.setPoseLock(lock); }
    public void resetManual() { engine.resetManual(); }
    public float[] getPoseHandles() { return engine.getPoseHandles(); }
    public void dragHandle(int id, float nx, float ny, float dx, float dy) { engine.dragHandle(id, nx, ny, dx, dy); }
    public void twistHandle(int id, float roll) { engine.twistHandle(id, roll); }
    public void clearDirectPose() { engine.clearDirectPose(); }
    public int grabDrag(float nx, float ny, float dx, float dy) { return engine.grabDrag(nx, ny, dx, dy); }
    public int getPartCount() { return engine.getPartCount(); }
    public String getPartName(int idx) { return engine.getPartName(idx); }
    public boolean isPartVisible(int idx) { return engine.isPartVisible(idx); }
    public void setPartVisible(int idx, boolean vis) { engine.setPartVisible(idx, vis); }
    public void resetParts() { engine.resetParts(); }
    public int getModularCount() { return engine.getModularCount(); }
    public String getModularName(int idx) { return engine.getModularName(idx); }
    public boolean isModularVisible(int idx) { return engine.isModularVisible(idx); }
    public void setModularVisible(int idx, boolean vis) { engine.setModularVisible(idx, vis); }
    public void resetModular() { engine.resetModular(); }
    public void applyStockingPreset(int preset) { engine.applyStockingPreset(preset); }
    public void setStockings(boolean enabled, int style, float denier, float height,
                             float fresnelPower, float fresnelEdge, float transmission,
                             float tintR, float tintG, float tintB) {
        engine.setStockings(enabled, style, denier, height, fresnelPower, fresnelEdge, transmission, tintR, tintG, tintB);
    }
    public float[] getStockings() { return engine.getStockings(); }
    public void setStockingPull(float leftH, float rightH) { engine.setStockingPull(leftH, rightH); }
    public float[] getStockingPull() { return engine.getStockingPull(); }
    public int stockingHit(float nx, float ny) { return engine.stockingHit(nx, ny); }
    public int stockingDrag(int leg, float dy) { return engine.stockingDrag(leg, dy); }

    public static void applyModularOptions(NativeDollEngine engine, RenderOptions o) {
        if (engine == null || o == null) return;
        int n = engine.getModularCount();
        int mask = o.modularHiddenMask;
        if (o.hideShoes) mask |= 1;
        for (int i = 0; i < n; i++) {
            engine.setModularVisible(i, (mask & (1 << i)) == 0);
        }
        if (o.stockingOn || o.stockingPreset > 0) {
            if (o.stockingPreset > 0 && o.stockingPreset <= 5) engine.applyStockingPreset(o.stockingPreset);
            engine.setStockings(o.stockingOn || o.stockingPreset > 0, o.stockingPreset, o.stockingDenier, o.stockingHeight,
                    o.stockingFresnelPower, o.stockingFresnelEdge, o.stockingTransmission,
                    o.stockingTintR, o.stockingTintG, o.stockingTintB);
            float left = o.stockingHeightL > 0.04f ? o.stockingHeightL : o.stockingHeight;
            float right = o.stockingHeightR > 0.04f ? o.stockingHeightR : o.stockingHeight;
            engine.setStockingPull(left, right);
        } else {
            engine.applyStockingPreset(0);
        }
    }
    public void setGyro(float gx, float gy) { engine.setGyro(gx, gy); }
    public void setLook(float yaw, float pitch) { engine.setLook(yaw, pitch); }
    public String getSummary() { return engine.getSummary(); }

    public void release() {
        engine.destroy();
    }

    /** Applies a serialized Pose Studio JSON object to any NativeDollEngine (used by Preview & Live Wallpaper). */
    public static void applyPoseJson(NativeDollEngine eng, String json) {
        if (eng == null || !eng.isValid()) return;
        eng.resetManual();
        if (json == null || json.isEmpty()) return;
        try {
            JSONObject root = new JSONObject(json);
            eng.setPoseLock(root.optBoolean("lock", false));
            eng.setManualHipsY((float) root.optDouble("hipsY", 0.0));
            JSONObject bones = root.optJSONObject("bones");
            if (bones != null) {
                java.util.Iterator<String> it = bones.keys();
                while (it.hasNext()) {
                    String k = it.next();
                    int slot = Integer.parseInt(k);
                    JSONArray a = bones.optJSONArray(k);
                    if (a != null && a.length() >= 3) {
                        eng.setManualBone(slot, (float) a.optDouble(0), (float) a.optDouble(1), (float) a.optDouble(2));
                    }
                }
            }
            JSONObject exprs = root.optJSONObject("exprs");
            if (exprs != null) {
                java.util.Iterator<String> it = exprs.keys();
                while (it.hasNext()) {
                    String k = it.next();
                    int slot = Integer.parseInt(k);
                    eng.setManualExpr(slot, (float) exprs.optDouble(k, 0.0));
                }
            }
        } catch (Throwable t) {
            Log.w(TAG, "Invalid manual pose JSON", t);
        }
    }

    @Override
    public void onSurfaceCreated(GL10 gl, EGLConfig config) {
        glReady = true;
        lastNs = System.nanoTime();
        if (pendingEntry == null) pendingEntry = activeEntry;
        loadPendingOnGlThread();
    }

    @Override
    public void onSurfaceChanged(GL10 gl, int width, int height) {
        viewW = Math.max(width, 1);
        viewH = Math.max(height, 1);
        engine.glResize(viewW, viewH);
    }

    @Override
    public void onDrawFrame(GL10 gl) {
        if (!glReady || !engine.isValid()) return;
        long frameStart = System.nanoTime();
        if (pendingEntry != null) {
            loadPendingOnGlThread();
        }
        if (optionsDirty) {
            applyOptions();
        }
        if (stopVmdPending) {
            stopVmdPending = false;
            engine.stopVmd();
            notifyStatus(engine.getSummary(), null);
        }
        if (pendingVmdPath != null) {
            String vp = pendingVmdPath;
            pendingVmdPath = null;
            String verr = engine.loadVmd(vp);
            notifyStatus(engine.getSummary(), verr);
        }

        double dt = (lastNs == 0L) ? (1.0 / 60.0) : (frameStart - lastNs) * 1e-9;
        lastNs = frameStart;
        if (dt < 0.0) dt = 0.0;
        if (dt > 0.05) dt = 0.05;
        engine.stepAndRender(dt);

        CaptureCallback capCb = pendingCapture;
        if (capCb != null) {
            pendingCapture = null;
            Bitmap snap = captureCurrentFramebuffer();
            mainHandler.post(() -> capCb.onCaptured(snap));
        }

        int cap = (activeOptions != null && activeOptions.fpsCap >= 24) ? activeOptions.fpsCap : 60;
        long budgetNs = 1_000_000_000L / cap;
        long sleepNs = budgetNs - (System.nanoTime() - frameStart);
        if (sleepNs > 1_500_000L) {
            try { Thread.sleep(sleepNs / 1_000_000L, (int) (sleepNs % 1_000_000L)); }
            catch (InterruptedException ignored) {}
        }
    }

    private Bitmap captureCurrentFramebuffer() {
        try {
            int w = Math.max(viewW, 1), h = Math.max(viewH, 1);
            ByteBuffer buf = ByteBuffer.allocateDirect(w * h * 4).order(ByteOrder.nativeOrder());
            GLES30.glFinish();
            GLES30.glPixelStorei(GLES30.GL_PACK_ALIGNMENT, 1);
            GLES30.glReadPixels(0, 0, w, h, GLES30.GL_RGBA, GLES30.GL_UNSIGNED_BYTE, buf);
            byte[] rgba = new byte[w * h * 4];
            buf.rewind();
            buf.get(rgba);
            int[] pixels = new int[w * h];
            for (int y = 0; y < h; y++) {
                int srcRow = (h - 1 - y) * w * 4;
                int dstRow = y * w;
                for (int x = 0; x < w; x++) {
                    int i = srcRow + x * 4;
                    int r = rgba[i] & 0xFF;
                    int g = rgba[i + 1] & 0xFF;
                    int b = rgba[i + 2] & 0xFF;
                    pixels[dstRow + x] = 0xFF000000 | (r << 16) | (g << 8) | b;
                }
            }
            return Bitmap.createBitmap(pixels, w, h, Bitmap.Config.ARGB_8888);
        } catch (Throwable t) {
            Log.w(TAG, "captureCurrentFramebuffer failed", t);
            return null;
        }
    }

    private void applyOptions() {
        RenderOptions o = activeOptions;
        optionsDirty = false;
        if (o == null) return;
        engine.setOptions(o.bgTheme, o.showFloor, o.showOutline, o.physicsOn, o.autoBlink, o.lookAt);
        engine.setQuality(o.qualityLevel, o.sharpen);
        applyModularOptions(engine, o);
        notifyStatus(engine.getSummary(), null);
    }

    private void loadPendingOnGlThread() {
        ModelEntry target = pendingEntry;
        pendingEntry = null;
        if (target == null) return;
        target = ModelLibraryManager.ensureMaterialized(appContext, target);
        activeEntry = target;

        String err;
        boolean isRobin = ModelEntry.TYPE_ROBIN.equals(target.type);
        if (isRobin) {
            err = engine.loadRobinPack(target.mainPath, target.auxPath);
        } else if (ModelEntry.TYPE_GLB_VRM.equals(target.type)) {
            err = engine.loadGlbVrm(target.mainPath);
        } else if (ModelEntry.TYPE_PMX.equals(target.type)) {
            err = engine.loadPmx(target.mainPath);
        } else {
            err = engine.loadDemo();
        }

        if (err != null) {
            Log.e(TAG, "Model load failed (" + target.name + "): " + err);
            engine.loadDemo();
            String glErr = engine.glInit(viewW, viewH, 0);
            engine.uploadAllTextures(null, false);
            applyOptions();
            notifyStatus(engine.getSummary(), "加载失败，已回退内置角色: " + err + (glErr != null ? " / " + glErr : ""));
            return;
        }

        String glErr = engine.glInit(viewW, viewH, 0);
        if (glErr != null) {
            Log.e(TAG, "GL init failed: " + glErr);
            notifyStatus("", "GLES3 初始化失败: " + glErr);
            return;
        }
        File dir = (target.dirPath != null && !target.dirPath.isEmpty()) ? new File(target.dirPath) : null;
        engine.uploadAllTextures(dir, isRobin);
        applyOptions();

        if (activeOptions != null) {
            if (activeOptions.hasCustomCam) {
                engine.setCamera(activeOptions.camYaw, activeOptions.camPitch, activeOptions.camZoom,
                        activeOptions.camPanX, activeOptions.camPanY);
            } else {
                engine.preset(activeOptions.camPreset);
            }
            if (!isRobin) {
                applyPoseJson(engine, activeOptions.manualPoseJson);
                if (activeOptions.activeVmdPath != null && !activeOptions.activeVmdPath.isEmpty()
                        && new File(activeOptions.activeVmdPath).isFile()) {
                    engine.loadVmd(activeOptions.activeVmdPath);
                } else if (activeOptions.actionPreset >= 0 && (activeOptions.actionLoop || activeOptions.actionPreset > 0)) {
                    engine.setActionPreset(activeOptions.actionPreset, activeOptions.actionLoop);
                }
            } else {
                applyModularOptions(engine, activeOptions);
                if (activeOptions.actionPreset >= 0 && (activeOptions.actionLoop || activeOptions.actionPreset > 0)) {
                    engine.setActionPreset(activeOptions.actionPreset, activeOptions.actionLoop);
                }
            }
        }
        notifyStatus(engine.getSummary(), null);
    }

    private void notifyStatus(final String summary, final String error) {
        final StatusListener l = this.listener;
        if (l != null) {
            mainHandler.post(() -> l.onStatus(summary, error));
        }
    }
}
